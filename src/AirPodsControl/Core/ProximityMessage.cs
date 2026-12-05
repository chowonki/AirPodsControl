namespace AirPodsControl.Core;

/// <summary>AirPods가 BLE 광고로 알려 주는 현재 상태.</summary>
public sealed record PodsState(
    ushort ModelId,
    int? Left,
    int? Right,
    int? Case,
    bool LeftCharging,
    bool RightCharging,
    bool CaseCharging,
    bool LeftInEar,
    bool RightInEar,
    bool LidOpen)
{
    public int WornCount => (LeftInEar ? 1 : 0) + (RightInEar ? 1 : 0);

    /// <summary>둘 중 낮은 쪽 배터리(트레이 아이콘에 쓰는 값).</summary>
    public int? LowestPod => (Left, Right) switch
    {
        (int l, int r) => Math.Min(l, r),
        (int l, null) => l,
        (null, int r) => r,
        _ => null,
    };
}

/// <summary>
/// Apple "Proximity Pairing" 광고(제조사 0x004C, 종류 0x07) 해석.
/// <code>
/// [0] 0x07   [1] 남은 길이(0x19)   [2] 접두   [3..4] 모델 ID   [5] 상태
/// [6] 양쪽 배터리(4비트씩)   [7] 충전 플래그(상위) + 케이스 배터리(하위)   [8] 뚜껑   [9] 색
/// </code>
/// 상태의 0x20 비트가 꺼져 있으면 오른쪽 유닛이 보낸 것이라 좌우 값이 뒤바뀌어 있다.
/// </summary>
public static class ProximityMessage
{
    public const ushort AppleCompanyId = 0x004C;

    public static PodsState? Parse(ReadOnlySpan<byte> data)
    {
        // 0x19 길이가 아닌 것은 페어링 모드 등 다른 배치라 읽지 않는다.
        if (data.Length < 10 || data[0] != 0x07 || data[1] != 0x19)
            return null;

        byte status = data[5];
        int low = data[6] & 0x0F;
        int high = data[6] >> 4;
        int charge = data[7] >> 4;
        bool leftPrimary = (status & 0x20) != 0;

        return new PodsState(
            ModelId: (ushort)((data[3] << 8) | data[4]),
            Left: ToPercent(leftPrimary ? low : high),
            Right: ToPercent(leftPrimary ? high : low),
            Case: ToPercent(data[7] & 0x0F),
            LeftCharging: (charge & (leftPrimary ? 0x1 : 0x2)) != 0,
            RightCharging: (charge & (leftPrimary ? 0x2 : 0x1)) != 0,
            CaseCharging: (charge & 0x4) != 0,
            LeftInEar: (status & (leftPrimary ? 0x02 : 0x08)) != 0,
            RightInEar: (status & (leftPrimary ? 0x08 : 0x02)) != 0,
            LidOpen: (data[8] & 0x08) == 0);
    }

    /// <summary>배터리는 0~10 단계(10% 단위)로 오고, 0xF는 "값 없음"이다.</summary>
    static int? ToPercent(int nibble) => nibble <= 10 ? nibble * 10 : null;
}
