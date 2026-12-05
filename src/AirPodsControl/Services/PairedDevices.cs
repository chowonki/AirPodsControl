using Windows.Devices.Bluetooth;
using Windows.Devices.Enumeration;

namespace AirPodsControl.Services;

public static class PairedDevices
{
    static readonly string[] Keywords = ["AirPods", "Beats", "에어팟"];

    /// <summary>
    /// 이 PC에 AirPods(또는 Beats)가 실제로 연결돼 있는지 본다.
    /// 휴대폰으로 듣는 중에 이어폰을 뺐다고 PC의 음악을 건드리지 않기 위한 확인이다.
    /// </summary>
    public static async Task<bool> IsConnectedAsync()
    {
        try
        {
            string selector = BluetoothDevice.GetDeviceSelectorFromConnectionStatus(BluetoothConnectionStatus.Connected);
            var devices = await DeviceInformation.FindAllAsync(selector);
            return devices.Any(d => Keywords.Any(k => d.Name.Contains(k, StringComparison.OrdinalIgnoreCase)));
        }
        catch
        {
            return false;
        }
    }
}
