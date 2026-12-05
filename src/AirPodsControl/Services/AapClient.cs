using System.Runtime.InteropServices;
using AirPodsControl.Core;
using Microsoft.Win32;
using Microsoft.Win32.SafeHandles;

namespace AirPodsControl.Services;

/// <summary>
/// AirPods 제어 채널 연결. 윈도우는 일반 앱이 L2CAP 채널을 직접 열 수 없어서,
/// MagicAAP 커널 드라이버가 만들어 주는 장치 인터페이스를 파일처럼 열어 읽고 쓴다.
/// 드라이버가 없으면 조용히 "사용 불가" 상태로 남는다.
/// </summary>
public sealed class AapClient : IDisposable
{
    // NT 경로는 대소문자를 가리므로 반드시 소문자여야 한다.
    const string InterfaceGuid = "{9eec98bb-3c54-45d4-a843-7900c4635e08}";
    const string ClassKey = @"SYSTEM\CurrentControlSet\Control\DeviceClasses\" + InterfaceGuid;

    const uint GenericRead = 0x80000000;
    const uint GenericWrite = 0x40000000;
    const uint ShareReadWrite = 0x3;
    const uint OpenExisting = 3;
    const int ErrorOperationAborted = 995;

    readonly object _io = new();
    readonly Thread _thread;
    volatile bool _stop;
    volatile bool _writePending;
    SafeFileHandle? _handle;

    public bool DriverInstalled { get; private set; }
    public bool Connected { get; private set; }
    public NoiseMode? Mode { get; private set; }
    public AapBattery? Battery { get; private set; }
    public DateTime BatteryTime { get; private set; }

    /// <summary>상태가 바뀔 때마다(백그라운드 스레드에서) 불린다.</summary>
    public event Action? Changed;

    public AapClient()
    {
        _thread = new Thread(Run) { IsBackground = true, Name = "AAP" };
        _thread.Start();
    }

    void Run()
    {
        while (!_stop)
        {
            SafeFileHandle? handle = null;
            try
            {
                handle = Open();
                if (handle is null)
                {
                    Sleep(3000);
                    continue;
                }

                lock (_io)
                    _handle = handle;

                // 드라이버 큐는 한 번에 하나씩만 처리하므로, 읽기를 걸기 전에 초기화 패킷을 모두 보낸다.
                if (WriteRaw(handle, AapProtocol.Handshake))
                {
                    Thread.Sleep(150);
                    WriteRaw(handle, AapProtocol.EnableFeatures);
                    WriteRaw(handle, AapProtocol.RequestNotifications);
                    SetConnected(true);
                    ReadLoop(handle);
                }
            }
            catch
            {
            }
            finally
            {
                lock (_io)
                {
                    _handle = null;
                    handle?.Dispose();
                }
                Mode = null;
                Battery = null;
                SetConnected(false);
            }

            Sleep(2500);
        }
    }

    void Sleep(int ms)
    {
        for (int waited = 0; waited < ms && !_stop; waited += 100)
            Thread.Sleep(100);
    }

    SafeFileHandle? Open()
    {
        var paths = FindDevicePaths();
        bool installed = paths.Count > 0;
        if (installed != DriverInstalled)
        {
            DriverInstalled = installed;
            Changed?.Invoke();
        }

        foreach (string path in paths)
        {
            var handle = CreateFileW(path, GenericRead | GenericWrite, ShareReadWrite, IntPtr.Zero, OpenExisting, 0, IntPtr.Zero);
            if (!handle.IsInvalid)
                return handle;
            handle.Dispose();
        }
        return null;
    }

    /// <summary>
    /// 이 인터페이스는 SetupDi로는 열거되지 않아 레지스트리에서 찾는다.
    /// 하위 키 이름은 장치 경로의 <c>\\?\</c>가 <c>##?#</c>로 바뀐 것이고, 나머지는 그대로 둬야 한다.
    /// </summary>
    static List<string> FindDevicePaths()
    {
        var result = new List<string>();
        try
        {
            using var key = Registry.LocalMachine.OpenSubKey(ClassKey);
            if (key is null)
                return result;

            foreach (string name in key.GetSubKeyNames())
            {
                if (name.StartsWith("##?#", StringComparison.Ordinal))
                    result.Add(@"\\?\" + name[4..]);
            }
        }
        catch
        {
        }
        return result;
    }

    void ReadLoop(SafeFileHandle handle)
    {
        byte[] buffer = new byte[4096];
        int emptyReads = 0;

        while (!_stop)
        {
            if (_writePending)
            {
                Thread.Sleep(5);
                continue;
            }

            bool ok;
            uint read = 0;
            int error = 0;
            lock (_io)
            {
                if (_writePending)
                    continue;
                ok = ReadFile(handle, buffer, (uint)buffer.Length, out read, IntPtr.Zero);
                if (!ok)
                    error = Marshal.GetLastWin32Error();
            }

            if (!ok)
            {
                // 쓰기 쪽에서 읽기를 취소한 것이면 정상이다. 그 밖의 오류는 연결이 끊긴 것.
                if (error == ErrorOperationAborted)
                    continue;
                return;
            }

            if (read == 0)
            {
                if (++emptyReads > 40)
                    return;
                Thread.Sleep(50);
                continue;
            }

            emptyReads = 0;
            HandleFrame(buffer.AsSpan(0, (int)read));
        }
    }

    void HandleFrame(ReadOnlySpan<byte> frame)
    {
        if (AapProtocol.ParseNoiseMode(frame) is { } mode)
        {
            Mode = mode;
            Changed?.Invoke();
        }
        else if (AapProtocol.ParseBattery(frame) is { } battery)
        {
            // 케이스는 값이 자주 빠져서 오므로, 빠진 항목은 마지막으로 받은 값을 유지한다.
            var last = Battery;
            Battery = battery with
            {
                Left = battery.Left ?? last?.Left,
                Right = battery.Right ?? last?.Right,
                Case = battery.Case ?? last?.Case,
            };
            BatteryTime = DateTime.UtcNow;
            Changed?.Invoke();
        }
    }

    void SetConnected(bool value)
    {
        if (Connected == value)
            return;
        Connected = value;
        Changed?.Invoke();
    }

    /// <summary>노이즈 제어 모드를 바꾼다. UI 스레드가 아닌 곳에서 부를 것.</summary>
    public bool SetNoiseMode(NoiseMode mode)
    {
        // 일부 기기는 한 번만 보내면 무시하는 경우가 있어 두 번 보낸다.
        if (!Send(AapProtocol.SetNoiseMode(mode), repeat: 2))
            return false;

        Mode = mode;
        Changed?.Invoke();
        return true;
    }

    bool Send(byte[] data, int repeat)
    {
        var handle = _handle;
        if (handle is null || !Connected)
            return false;

        _writePending = true;
        bool taken = false;
        try
        {
            // 걸려 있는 읽기가 큐를 붙잡고 있으므로 취소해서 쓰기 차례를 만든다.
            for (int i = 0; i < 100 && !taken; i++)
            {
                try
                {
                    CancelIoEx(handle, IntPtr.Zero);
                }
                catch (ObjectDisposedException)
                {
                    return false;
                }
                taken = Monitor.TryEnter(_io, 30);
            }

            if (!taken || !ReferenceEquals(_handle, handle))
                return false;

            bool ok = true;
            for (int i = 0; i < repeat; i++)
            {
                ok &= WriteRaw(handle, data);
                if (i + 1 < repeat)
                    Thread.Sleep(60);
            }
            return ok;
        }
        finally
        {
            if (taken)
                Monitor.Exit(_io);
            _writePending = false;
        }
    }

    static bool WriteRaw(SafeFileHandle handle, byte[] data)
    {
        try
        {
            return WriteFile(handle, data, (uint)data.Length, out uint written, IntPtr.Zero) && written == data.Length;
        }
        catch
        {
            return false;
        }
    }

    public void Dispose()
    {
        _stop = true;
        try
        {
            var handle = _handle;
            if (handle is not null)
                CancelIoEx(handle, IntPtr.Zero);
        }
        catch
        {
        }
    }

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern SafeFileHandle CreateFileW(string fileName, uint access, uint share, IntPtr security,
        uint creation, uint flags, IntPtr template);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    static extern bool ReadFile(SafeFileHandle file, [Out] byte[] buffer, uint toRead, out uint read, IntPtr overlapped);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    static extern bool WriteFile(SafeFileHandle file, byte[] buffer, uint toWrite, out uint written, IntPtr overlapped);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    static extern bool CancelIoEx(SafeFileHandle file, IntPtr overlapped);
}
