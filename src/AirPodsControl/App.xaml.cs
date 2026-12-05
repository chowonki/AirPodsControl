using System.Windows;
using System.Windows.Threading;
using AirPodsControl.Core;
using AirPodsControl.Services;
using AirPodsControl.UI;

namespace AirPodsControl;

public partial class App : Application
{
    static Mutex? _singleInstance;

    readonly EarLogic _ear = new();
    readonly MediaControl _media = new();
    AppSettings _settings = new();
    BleScanner? _scanner;
    AapClient? _aap;
    TrayIcon? _tray;
    PopupWindow? _popup;
    GlobalHotkey? _hotkey;
    DispatcherTimer? _timer;

    PodsState? _state;
    DateTime _stateTime = DateTime.MinValue;
    bool _pcConnected;
    int _tick;
    bool _lowWarned;

    protected override void OnStartup(StartupEventArgs e)
    {
        base.OnStartup(e);

        _singleInstance = new Mutex(true, "AirPodsControl.SingleInstance", out bool first);
        if (!first)
        {
            Shutdown();
            return;
        }

        _settings = AppSettings.Load();

        _popup = new PopupWindow(_settings);
        _popup.ModeRequested += SetMode;
        _popup.SettingsChanged += ApplySettings;

        _tray = new TrayIcon();
        _tray.Clicked += () => _popup.Toggle();
        _tray.ModeRequested += SetMode;
        _tray.ExitRequested += Shutdown;

        _hotkey = new GlobalHotkey();
        _hotkey.Pressed += CycleMode;

        _scanner = new BleScanner();
        _scanner.Received += state => Dispatcher.BeginInvoke(() => OnPods(state));
        _scanner.RunningChanged += () => Dispatcher.BeginInvoke(Refresh);

        _aap = new AapClient();
        _aap.Changed += () => Dispatcher.BeginInvoke(Refresh);

        _timer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
        _timer.Tick += OnTick;
        _timer.Start();

        ApplySettings();
        Refresh();
    }

    void ApplySettings()
    {
        if (_scanner is not null)
            _scanner.RssiThreshold = _settings.RssiThreshold;
        if (_hotkey is not null)
            _hotkey.Enabled = _settings.Hotkey;
    }

    async void OnTick(object? sender, EventArgs e)
    {
        // 연결 여부는 5초마다만 확인한다.
        if (_tick++ % 5 == 0)
            _pcConnected = await PairedDevices.IsConnectedAsync();

        // 한동안 광고가 안 보이면 착용 판단을 처음부터 다시 한다.
        if (_state is not null && Age.TotalSeconds > 30)
            _ear.Reset();

        Refresh();
    }

    TimeSpan Age => DateTime.UtcNow - _stateTime;

    void OnPods(PodsState state)
    {
        _state = state;
        _stateTime = DateTime.UtcNow;

        var action = _ear.Update(state.WornCount);
        bool allowed = !_settings.OnlyWhenConnected || _pcConnected || _aap?.Connected == true;

        if (action == EarAction.Pause && _settings.AutoPause && allowed)
            _ = _media.PauseAsync();
        else if (action == EarAction.Resume && _settings.AutoPause && _settings.AutoResume)
            _ = _media.ResumeAsync();

        WarnLowBattery(state);
        Refresh();
    }

    void WarnLowBattery(PodsState state)
    {
        int? lowest = state.LowestPod;
        if (lowest is null)
            return;

        if (lowest > 30)
        {
            _lowWarned = false;
        }
        else if (lowest <= 20 && !_lowWarned && _settings.LowBatteryAlert
                 && !(state.LeftCharging || state.RightCharging))
        {
            _lowWarned = true;
            _tray?.Notify("AirPods 배터리 부족", $"배터리가 {lowest}% 남았습니다.");
        }
    }

    void SetMode(NoiseMode mode)
    {
        var aap = _aap;
        if (aap is null || !aap.Connected)
            return;
        // 드라이버 쓰기는 잠깐 막힐 수 있어 화면 스레드 밖에서 보낸다.
        Task.Run(() => aap.SetNoiseMode(mode));
    }

    void CycleMode()
    {
        if (_aap is not { Connected: true } aap)
            return;

        var support = _state is null ? NoiseSupport.Adaptive : DeviceCatalog.Resolve(_state.ModelId).Noise;
        if (support == NoiseSupport.None)
            return;

        NoiseMode next = aap.Mode switch
        {
            NoiseMode.Off => NoiseMode.NoiseCancellation,
            NoiseMode.NoiseCancellation => NoiseMode.Transparency,
            NoiseMode.Transparency => support == NoiseSupport.Adaptive ? NoiseMode.Adaptive : NoiseMode.Off,
            NoiseMode.Adaptive => NoiseMode.Off,
            _ => NoiseMode.NoiseCancellation,
        };
        SetMode(next);
    }

    void Refresh()
    {
        if (_tray is null || _popup is null)
            return;

        var view = BuildView();
        _tray.Update(view);
        _popup.Update(view);
    }

    ViewState BuildView()
    {
        var state = _state;
        var aap = _aap;
        bool hasData = state is not null;
        bool stale = hasData && Age.TotalSeconds > 30;
        var model = hasData ? DeviceCatalog.Resolve(state!.ModelId) : null;

        // 제어 채널로 받은 1% 단위 값이 최근 것이면 광고의 10% 단위 값보다 우선한다.
        var exact = aap is { Connected: true, Battery: not null }
                    && (DateTime.UtcNow - aap.BatteryTime).TotalMinutes < 3
            ? aap.Battery
            : null;

        string status;
        if (_scanner is { Running: false })
            status = "블루투스가 꺼져 있거나 사용할 수 없습니다.";
        else if (!hasData)
            status = "AirPods를 찾는 중… 케이스를 열거나 귀에 꽂아 보세요.";
        else if (stale)
            status = "최근 신호 없음 — 마지막으로 확인한 값입니다.";
        else if (_pcConnected || aap?.Connected == true)
            status = "이 PC에 연결됨";
        else
            status = "근처에서 감지됨";

        return new ViewState(
            Title: model?.Name ?? "AirPods",
            Status: status,
            HasData: hasData || exact is not null,
            Stale: stale && exact is null,
            Headphones: model?.Headphones ?? false,
            Left: exact?.Left ?? state?.Left,
            Right: exact?.Right ?? state?.Right,
            Case: exact?.Case ?? state?.Case,
            LeftCharging: exact?.LeftCharging ?? state?.LeftCharging ?? false,
            RightCharging: exact?.RightCharging ?? state?.RightCharging ?? false,
            CaseCharging: exact?.CaseCharging ?? state?.CaseCharging ?? false,
            LeftInEar: !stale && (state?.LeftInEar ?? false),
            RightInEar: !stale && (state?.RightInEar ?? false),
            DriverInstalled: aap?.DriverInstalled ?? false,
            ControlConnected: aap?.Connected ?? false,
            Mode: aap?.Mode,
            Support: model?.Noise ?? NoiseSupport.Adaptive);
    }

    protected override void OnExit(ExitEventArgs e)
    {
        _timer?.Stop();
        _hotkey?.Dispose();
        _scanner?.Dispose();
        _aap?.Dispose();
        _tray?.Dispose();
        base.OnExit(e);
    }
}
