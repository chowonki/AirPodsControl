using AirPodsControl.Core;
using Windows.Devices.Bluetooth.Advertisement;
using Windows.Security.Cryptography;

namespace AirPodsControl.Services;

/// <summary>
/// 주변 AirPods의 BLE 광고를 듣는다. 광고 주소는 수시로 바뀌는 임의 주소라 기기를 특정할 수 없으므로,
/// 신호가 충분히 세고 가장 가까운 것 하나를 "내 AirPods"로 따라간다.
/// </summary>
public sealed class BleScanner : IDisposable
{
    readonly object _gate = new();
    readonly System.Threading.Timer _watchdog;
    BluetoothLEAdvertisementWatcher? _watcher;
    ulong _trackedAddress;
    double _trackedRssi;
    DateTime _trackedSeen = DateTime.MinValue;
    bool _disposed;

    /// <summary>이 값보다 약한 신호(멀리 있는 남의 AirPods)는 무시한다.</summary>
    public int RssiThreshold { get; set; } = -75;

    /// <summary>블루투스가 꺼져 있거나 없으면 false.</summary>
    public bool Running { get; private set; }

    public event Action<PodsState>? Received;
    public event Action? RunningChanged;

    public BleScanner()
    {
        // 블루투스가 나중에 켜지는 경우를 위해 주기적으로 다시 시작을 시도한다.
        _watchdog = new System.Threading.Timer(_ => EnsureStarted(), null, 0, 5000);
    }

    void EnsureStarted()
    {
        lock (_gate)
        {
            if (_disposed)
                return;
            if (_watcher?.Status == BluetoothLEAdvertisementWatcherStatus.Started)
                return;

            try
            {
                if (_watcher is not null)
                {
                    _watcher.Received -= OnReceived;
                    _watcher.Stopped -= OnStopped;
                }

                var watcher = new BluetoothLEAdvertisementWatcher { ScanningMode = BluetoothLEScanningMode.Passive };
                watcher.AdvertisementFilter.Advertisement.ManufacturerData.Add(
                    new BluetoothLEManufacturerData { CompanyId = ProximityMessage.AppleCompanyId });
                watcher.Received += OnReceived;
                watcher.Stopped += OnStopped;
                watcher.Start();
                _watcher = watcher;
                SetRunning(true);
            }
            catch
            {
                _watcher = null;
                SetRunning(false);
            }
        }
    }

    void OnStopped(BluetoothLEAdvertisementWatcher sender, BluetoothLEAdvertisementWatcherStoppedEventArgs args)
    {
        SetRunning(false);
    }

    void SetRunning(bool value)
    {
        if (Running == value)
            return;
        Running = value;
        RunningChanged?.Invoke();
    }

    void OnReceived(BluetoothLEAdvertisementWatcher sender, BluetoothLEAdvertisementReceivedEventArgs args)
    {
        try
        {
            foreach (var item in args.Advertisement.ManufacturerData)
            {
                if (item.CompanyId != ProximityMessage.AppleCompanyId)
                    continue;

                CryptographicBuffer.CopyToByteArray(item.Data, out byte[] bytes);
                var state = ProximityMessage.Parse(bytes);
                if (state is null || !Accept(args.BluetoothAddress, args.RawSignalStrengthInDBm))
                    continue;

                Received?.Invoke(state);
                return;
            }
        }
        catch
        {
            // 깨진 광고 하나 때문에 스캔이 멈추면 안 된다.
        }
    }

    bool Accept(ulong address, short rssi)
    {
        if (rssi < RssiThreshold)
            return false;

        lock (_gate)
        {
            var now = DateTime.UtcNow;
            bool fresh = (now - _trackedSeen).TotalSeconds < 6;

            if (address == _trackedAddress && fresh)
            {
                _trackedRssi = (_trackedRssi * 0.7) + (rssi * 0.3);
                _trackedSeen = now;
                return true;
            }

            // 따라가던 기기가 아직 보이는 동안에는 확실히 더 가까운 기기만 새로 받아들인다.
            if (fresh && rssi < _trackedRssi + 8)
                return false;

            _trackedAddress = address;
            _trackedRssi = rssi;
            _trackedSeen = now;
            return true;
        }
    }

    public void Dispose()
    {
        lock (_gate)
        {
            _disposed = true;
            _watchdog.Dispose();
            try
            {
                if (_watcher is not null)
                {
                    _watcher.Received -= OnReceived;
                    _watcher.Stopped -= OnStopped;
                    _watcher.Stop();
                }
            }
            catch
            {
            }
            _watcher = null;
        }
    }
}
