namespace AirPodsControl.Core;

public enum NoiseMode : byte
{
    Off = 1,
    NoiseCancellation = 2,
    Transparency = 3,
    Adaptive = 4,
}

/// <summary>제어 채널로 받은 정확한(1% 단위) 배터리.</summary>
public sealed record AapBattery(int? Left, int? Right, int? Case, bool LeftCharging, bool RightCharging, bool CaseCharging);

/// <summary>
/// AirPods 제어 채널(AAP, L2CAP PSM 0x1001)의 패킷 만들기·해석.
/// 모든 명령은 <c>04 00 04 00 [명령] 00 [하위] ...</c> 꼴이다.
/// </summary>
public static class AapProtocol
{
    public static readonly byte[] Handshake =
        [0x00, 0x00, 0x04, 0x00, 0x01, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00];

    /// <summary>적응형 등 확장 기능을 켠다.</summary>
    public static readonly byte[] EnableFeatures =
        [0x04, 0x00, 0x04, 0x00, 0x4D, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00];

    /// <summary>배터리·착용·설정 변경 알림을 요청한다.</summary>
    public static readonly byte[] RequestNotifications =
        [0x04, 0x00, 0x04, 0x00, 0x0F, 0x00, 0xFF, 0xFF, 0xFF, 0xFF];

    const byte CmdBattery = 0x04;
    const byte CmdSetting = 0x09;
    const byte SubNoiseMode = 0x0D;

    public static byte[] SetNoiseMode(NoiseMode mode) =>
        [0x04, 0x00, 0x04, 0x00, CmdSetting, 0x00, SubNoiseMode, (byte)mode, 0x00, 0x00, 0x00];

    static bool IsFrame(ReadOnlySpan<byte> p, byte cmd) =>
        p.Length >= 7 && p[0] == 0x04 && p[2] == 0x04 && p[4] == cmd;

    public static NoiseMode? ParseNoiseMode(ReadOnlySpan<byte> p)
    {
        if (!IsFrame(p, CmdSetting) || p.Length < 8 || p[6] != SubNoiseMode)
            return null;
        return p[7] is >= 1 and <= 4 ? (NoiseMode)p[7] : null;
    }

    /// <summary>
    /// 배터리 알림: <c>[6]</c> 개수, 이어서 5바이트 묶음(종류, -, 잔량, 상태, -).
    /// 묶음 순서는 매번 바뀔 수 있어 종류 바이트로 구분한다.
    /// </summary>
    public static AapBattery? ParseBattery(ReadOnlySpan<byte> p)
    {
        if (!IsFrame(p, CmdBattery))
            return null;

        int count = p[6];
        int? left = null, right = null, pcase = null;
        bool lc = false, rc = false, cc = false;
        bool any = false;

        for (int i = 0; i < count; i++)
        {
            int o = 7 + (i * 5);
            if (o + 4 >= p.Length)
                break;

            byte type = p[o];
            int level = p[o + 2];
            byte status = p[o + 3];
            // 100 초과 값이나 상태 3·4(값 없음/연결 끊김)는 잔량이 아니다.
            int? value = level <= 100 && status is 0x01 or 0x02 ? level : null;
            bool charging = status == 0x01;

            switch (type)
            {
                case 0x01: // 헤드폰처럼 배터리가 하나인 제품
                case 0x04: left = value; lc = charging; any = true; break;
                case 0x02: right = value; rc = charging; any = true; break;
                case 0x08: pcase = value; cc = charging; any = true; break;
            }
        }

        return any ? new AapBattery(left, right, pcase, lc, rc, cc) : null;
    }
}
