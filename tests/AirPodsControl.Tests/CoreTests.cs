using AirPodsControl.Core;

namespace AirPodsControl.Tests;

public class ProximityMessageTests
{
    // 07 19 01 | 모델 0E20 | 상태 | 배터리 | 충전+케이스 | 뚜껑 | 색 | 나머지
    static byte[] Packet(byte status, byte batteries, byte flags, byte lid = 0x00)
    {
        var data = new byte[27];
        data[0] = 0x07; data[1] = 0x19; data[2] = 0x01;
        data[3] = 0x0E; data[4] = 0x20;
        data[5] = status; data[6] = batteries; data[7] = flags; data[8] = lid;
        return data;
    }

    [Fact]
    public void LeftPrimary_ReadsFieldsAsIs()
    {
        // 왼쪽이 보냄(0x20), 왼쪽 착용(0x02). 배터리 하위=왼쪽 8, 상위=오른쪽 6. 충전: 오른쪽(0x2), 케이스 5.
        var s = ProximityMessage.Parse(Packet(0x22, 0x68, 0x25))!;
        Assert.Equal(0x0E20, s.ModelId);
        Assert.Equal(80, s.Left);
        Assert.Equal(60, s.Right);
        Assert.Equal(50, s.Case);
        Assert.True(s.LeftInEar);
        Assert.False(s.RightInEar);
        Assert.False(s.LeftCharging);
        Assert.True(s.RightCharging);
        Assert.True(s.LidOpen);
    }

    [Fact]
    public void RightPrimary_SwapsLeftAndRight()
    {
        // 같은 실제 상태를 오른쪽 유닛이 보낸 경우: 좌우 필드가 모두 뒤바뀌어 온다.
        var s = ProximityMessage.Parse(Packet(0x08, 0x86, 0x15))!;
        Assert.Equal(80, s.Left);
        Assert.Equal(60, s.Right);
        Assert.True(s.LeftInEar);
        Assert.False(s.RightInEar);
        Assert.False(s.LeftCharging);
        Assert.True(s.RightCharging);
    }

    [Fact]
    public void UnknownBattery_IsNull()
    {
        var s = ProximityMessage.Parse(Packet(0x20, 0xFA, 0x0F, 0x08))!;
        Assert.Equal(100, s.Left);
        Assert.Null(s.Right);
        Assert.Null(s.Case);
        Assert.False(s.LidOpen);
        Assert.Equal(100, s.LowestPod);
    }

    [Fact]
    public void RejectsOtherMessages()
    {
        Assert.Null(ProximityMessage.Parse([0x10, 0x05, 0x01, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00]));
        Assert.Null(ProximityMessage.Parse([0x07, 0x19, 0x01]));
    }
}

public class AapProtocolTests
{
    [Fact]
    public void BuildsNoiseModePacket()
    {
        Assert.Equal(
            new byte[] { 0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x0D, 0x03, 0x00, 0x00, 0x00 },
            AapProtocol.SetNoiseMode(NoiseMode.Transparency));
    }

    [Fact]
    public void ParsesNoiseMode()
    {
        Assert.Equal(NoiseMode.NoiseCancellation,
            AapProtocol.ParseNoiseMode([0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x0D, 0x02, 0x00, 0x00, 0x00]));
        // 다른 설정(0x28)이나 범위를 벗어난 값은 무시한다.
        Assert.Null(AapProtocol.ParseNoiseMode([0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x28, 0x01, 0x00, 0x00, 0x00]));
        Assert.Null(AapProtocol.ParseNoiseMode([0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x0D, 0x09, 0x00, 0x00, 0x00]));
    }

    [Fact]
    public void ParsesBatteryInAnyOrder()
    {
        byte[] frame =
        [
            0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x03,
            0x02, 0x01, 99, 0x02, 0x01,   // 오른쪽 99%, 충전 안 함
            0x04, 0x01, 96, 0x01, 0x01,   // 왼쪽 96%, 충전 중
            0x08, 0x01, 0, 0x04, 0x01,    // 케이스 연결 끊김 → 값 없음
        ];
        var b = AapProtocol.ParseBattery(frame)!;
        Assert.Equal(96, b.Left);
        Assert.Equal(99, b.Right);
        Assert.Null(b.Case);
        Assert.True(b.LeftCharging);
        Assert.False(b.RightCharging);
    }

    [Fact]
    public void BatteryAbove100_IsUnknown()
    {
        byte[] frame = [0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x01, 0x04, 0x01, 0xFF, 0x02, 0x01];
        Assert.Null(AapProtocol.ParseBattery(frame)!.Left);
    }
}

public class EarLogicTests
{
    static EarAction Feed(EarLogic logic, int worn, int times = 2)
    {
        var last = EarAction.None;
        for (int i = 0; i < times; i++)
            last = logic.Update(worn);
        return last;
    }

    [Fact]
    public void PausesOnRemove_ResumesWhenBackIn()
    {
        var logic = new EarLogic();
        Feed(logic, 2);
        Assert.Equal(EarAction.Pause, Feed(logic, 1));
        Assert.Equal(EarAction.Resume, Feed(logic, 2));
    }

    [Fact]
    public void SingleGlitchIsIgnored()
    {
        var logic = new EarLogic();
        Feed(logic, 2);
        Assert.Equal(EarAction.None, logic.Update(1));
        Assert.Equal(EarAction.None, logic.Update(2));
        Assert.Equal(EarAction.None, logic.Update(1));
        Assert.Equal(EarAction.None, logic.Update(2));
    }

    [Fact]
    public void DoesNotResumeUntilAllBackIn()
    {
        var logic = new EarLogic();
        Feed(logic, 2);
        Assert.Equal(EarAction.Pause, Feed(logic, 0));
        Assert.Equal(EarAction.None, Feed(logic, 1));
        Assert.Equal(EarAction.Resume, Feed(logic, 2));
    }

    [Fact]
    public void PuttingOnFirstTimeDoesNotResume()
    {
        var logic = new EarLogic();
        Feed(logic, 0);
        Assert.Equal(EarAction.None, Feed(logic, 2));
    }
}
