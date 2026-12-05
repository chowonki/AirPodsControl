namespace AirPodsControl.Core;

public enum NoiseSupport { None, Basic, Adaptive }

public sealed record DeviceModel(string Name, bool Headphones = false, NoiseSupport Noise = NoiseSupport.None);

/// <summary>광고에 실려 오는 모델 ID별 제품 정보.</summary>
public static class DeviceCatalog
{
    static readonly Dictionary<ushort, DeviceModel> Models = new()
    {
        [0x0220] = new("AirPods"),
        [0x0F20] = new("AirPods 2세대"),
        [0x1320] = new("AirPods 3세대"),
        [0x1920] = new("AirPods 4"),
        [0x1B20] = new("AirPods 4 (ANC)", Noise: NoiseSupport.Adaptive),
        [0x0E20] = new("AirPods Pro", Noise: NoiseSupport.Basic),
        [0x1420] = new("AirPods Pro 2", Noise: NoiseSupport.Adaptive),
        [0x2420] = new("AirPods Pro 2 (USB-C)", Noise: NoiseSupport.Adaptive),
        [0x2720] = new("AirPods Pro 3", Noise: NoiseSupport.Adaptive),
        [0x0A20] = new("AirPods Max", Headphones: true, Noise: NoiseSupport.Basic),
        [0x1F20] = new("AirPods Max (USB-C)", Headphones: true, Noise: NoiseSupport.Basic),

        [0x0320] = new("Powerbeats3"),
        [0x0520] = new("BeatsX"),
        [0x0D20] = new("Powerbeats"),
        [0x1020] = new("Beats Flex"),
        [0x0B20] = new("Powerbeats Pro"),
        [0x1D20] = new("Powerbeats Pro 2", Noise: NoiseSupport.Basic),
        [0x1120] = new("Beats Studio Buds", Noise: NoiseSupport.Basic),
        [0x1220] = new("Beats Fit Pro", Noise: NoiseSupport.Basic),
        [0x1620] = new("Beats Studio Buds +", Noise: NoiseSupport.Basic),
        [0x2620] = new("Beats Solo Buds"),
        [0x0620] = new("Beats Solo3", Headphones: true),
        [0x0920] = new("Beats Studio3", Headphones: true, Noise: NoiseSupport.Basic),
        [0x0C20] = new("Beats Solo Pro", Headphones: true, Noise: NoiseSupport.Basic),
        [0x1720] = new("Beats Studio Pro", Headphones: true, Noise: NoiseSupport.Basic),
        [0x2520] = new("Beats Solo 4", Headphones: true),
    };

    /// <summary>모르는 모델(새 제품)은 기능을 막지 않도록 모든 노이즈 모드를 허용한다.</summary>
    public static DeviceModel Resolve(ushort modelId) =>
        Models.TryGetValue(modelId, out var m)
            ? m
            : new DeviceModel($"Apple 이어폰 (0x{modelId:X4})", Noise: NoiseSupport.Adaptive);
}
