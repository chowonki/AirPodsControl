using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using AirPodsControl.Core;
using AirPodsControl.Services;

namespace AirPodsControl.UI;

/// <summary>화면에 그릴 내용을 한데 모은 값.</summary>
public sealed record ViewState(
    string Title,
    string Status,
    bool HasData,
    bool Stale,
    bool Headphones,
    int? Left,
    int? Right,
    int? Case,
    bool LeftCharging,
    bool RightCharging,
    bool CaseCharging,
    bool LeftInEar,
    bool RightInEar,
    bool DriverInstalled,
    bool ControlConnected,
    NoiseMode? Mode,
    NoiseSupport Support);

public partial class PopupWindow : Window
{
    readonly AppSettings _settings;
    DateTime _hiddenAt = DateTime.MinValue;

    public event Action<NoiseMode>? ModeRequested;
    public event Action? SettingsChanged;

    public PopupWindow(AppSettings settings)
    {
        _settings = settings;
        InitializeComponent();

        AutoPauseCheck.IsChecked = settings.AutoPause;
        AutoResumeCheck.IsChecked = settings.AutoResume;
        OnlyConnectedCheck.IsChecked = settings.OnlyWhenConnected;
        LowBatteryCheck.IsChecked = settings.LowBatteryAlert;
        HotkeyCheck.IsChecked = settings.Hotkey;
        AutoStartCheck.IsChecked = AutoStart.Enabled;

        ModeOff.Tag = NoiseMode.Off;
        ModeAnc.Tag = NoiseMode.NoiseCancellation;
        ModeTransparency.Tag = NoiseMode.Transparency;
        ModeAdaptive.Tag = NoiseMode.Adaptive;

        Deactivated += (_, _) => HidePopup();
        SizeChanged += (_, _) => PlaceNearTray();
    }

    /// <summary>트레이 아이콘을 눌렀을 때: 열려 있으면 닫고, 닫혀 있으면 연다.</summary>
    public void Toggle()
    {
        // 열린 상태에서 트레이를 누르면 포커스를 잃어 먼저 닫히므로, 방금 닫혔으면 다시 열지 않는다.
        if (IsVisible || (DateTime.UtcNow - _hiddenAt).TotalMilliseconds < 250)
        {
            HidePopup();
            return;
        }

        Show();
        PlaceNearTray();
        Activate();
    }

    void HidePopup()
    {
        if (!IsVisible)
            return;
        _hiddenAt = DateTime.UtcNow;
        Hide();
    }

    void PlaceNearTray()
    {
        var area = SystemParameters.WorkArea;
        Left = area.Right - ActualWidth - 2;
        Top = area.Bottom - ActualHeight - 2;
    }

    public void Update(ViewState v)
    {
        TitleText.Text = v.Title;
        StatusText.Text = v.Status;
        BatteryGrid.Opacity = v.Stale ? 0.45 : 1.0;

        // 헤드폰은 배터리가 하나라 왼쪽 칸만 쓴다.
        LeftLabel.Text = v.Headphones ? "배터리" : "왼쪽";
        RightCard.Visibility = v.Headphones ? Visibility.Collapsed : Visibility.Visible;
        CaseCard.Visibility = v.Headphones ? Visibility.Collapsed : Visibility.Visible;
        Grid.SetColumnSpan(LeftCard, v.Headphones ? 3 : 1);

        SetBattery(LeftValue, LeftBar, LeftNote, v.Left, v.LeftCharging, v.HasData && v.LeftInEar);
        SetBattery(RightValue, RightBar, RightNote, v.Right, v.RightCharging, v.HasData && v.RightInEar);
        SetBattery(CaseValue, CaseBar, CaseNote, v.Case, v.CaseCharging, false);

        bool canControl = v.ControlConnected && v.Support != NoiseSupport.None;
        foreach (Button button in ModeGrid.Children)
        {
            var mode = (NoiseMode)button.Tag;
            button.IsEnabled = canControl;
            button.Background = (Brush)FindResource(v.Mode == mode && canControl ? "AccentBrush" : "CardBrush");
        }
        ModeAdaptive.Visibility = v.Support == NoiseSupport.Basic ? Visibility.Collapsed : Visibility.Visible;

        ModeHint.Text = v switch
        {
            { DriverInstalled: false } => "노이즈 제어에는 MagicAAP 드라이버가 필요합니다. 배터리·착용 감지는 드라이버 없이 동작합니다.",
            { ControlConnected: false } => "제어 채널 연결 대기 중 — AirPods를 이 PC에 연결하고 귀에 꽂아 주세요.",
            { Support: NoiseSupport.None } => "이 모델은 노이즈 제어를 지원하지 않습니다.",
            _ => "",
        };
        ModeHint.Visibility = ModeHint.Text.Length == 0 ? Visibility.Collapsed : Visibility.Visible;
    }

    void SetBattery(TextBlock value, Border bar, TextBlock note, int? percent, bool charging, bool inEar)
    {
        value.Text = percent is int p ? $"{p}%" : "–";

        bar.Width = double.NaN;
        bar.HorizontalAlignment = HorizontalAlignment.Stretch;
        bar.RenderTransform = new ScaleTransform((percent ?? 0) / 100.0, 1);
        bar.Background = (Brush)FindResource(percent is <= 20 ? "LowBrush" : "GoodBrush");

        note.Text = (charging, inEar) switch
        {
            (true, _) => "⚡ 충전 중",
            (_, true) => "착용 중",
            _ => " ",
        };
    }

    void OnModeClick(object sender, RoutedEventArgs e)
    {
        if (sender is Button { Tag: NoiseMode mode })
            ModeRequested?.Invoke(mode);
    }

    void OnOptionClick(object sender, RoutedEventArgs e)
    {
        _settings.AutoPause = AutoPauseCheck.IsChecked == true;
        _settings.AutoResume = AutoResumeCheck.IsChecked == true;
        _settings.OnlyWhenConnected = OnlyConnectedCheck.IsChecked == true;
        _settings.LowBatteryAlert = LowBatteryCheck.IsChecked == true;
        _settings.Hotkey = HotkeyCheck.IsChecked == true;
        _settings.Save();

        if (ReferenceEquals(sender, AutoStartCheck))
            AutoStart.Enabled = AutoStartCheck.IsChecked == true;

        SettingsChanged?.Invoke();
    }
}
