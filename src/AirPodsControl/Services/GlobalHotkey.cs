using System.Runtime.InteropServices;
using System.Windows.Interop;

namespace AirPodsControl.Services;

/// <summary>전역 단축키 Ctrl+Alt+N.</summary>
public sealed class GlobalHotkey : IDisposable
{
    const int Id = 0x4150;
    const int WmHotkey = 0x0312;
    const uint ModAlt = 0x1, ModControl = 0x2, ModNoRepeat = 0x4000;
    const uint KeyN = 0x4E;

    readonly HwndSource _source;
    bool _registered;

    public event Action? Pressed;

    public GlobalHotkey()
    {
        // 화면에 보이지 않는 메시지 전용 창으로 단축키 알림을 받는다.
        var parameters = new HwndSourceParameters("AirPodsControlHotkey")
        {
            ParentWindow = new IntPtr(-3),
            WindowStyle = 0,
        };
        _source = new HwndSource(parameters);
        _source.AddHook(Hook);
    }

    public bool Enabled
    {
        get => _registered;
        set
        {
            if (value == _registered)
                return;
            if (value)
                _registered = RegisterHotKey(_source.Handle, Id, ModControl | ModAlt | ModNoRepeat, KeyN);
            else
            {
                UnregisterHotKey(_source.Handle, Id);
                _registered = false;
            }
        }
    }

    IntPtr Hook(IntPtr hwnd, int msg, IntPtr wParam, IntPtr lParam, ref bool handled)
    {
        if (msg == WmHotkey && wParam.ToInt32() == Id)
        {
            handled = true;
            Pressed?.Invoke();
        }
        return IntPtr.Zero;
    }

    public void Dispose()
    {
        Enabled = false;
        _source.Dispose();
    }

    [DllImport("user32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    static extern bool RegisterHotKey(IntPtr hwnd, int id, uint modifiers, uint key);

    [DllImport("user32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    static extern bool UnregisterHotKey(IntPtr hwnd, int id);
}
