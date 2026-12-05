#include "pch.h"
#include "PopupWindow.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Windowing;
using winrt::Microsoft::UI::Xaml::Media::SolidColorBrush;
using winrt::Windows::Foundation::IReference;
using winrt::Windows::UI::Color;

namespace apc
{
    namespace
    {
        constexpr double WidthDip = 340;

        Thickness Th(double left, double top, double right, double bottom)
        {
            return Thickness{ left, top, right, bottom };
        }

        TextBlock Text(std::wstring_view value, double size, double opacity = 1.0, bool semibold = false)
        {
            TextBlock block;
            block.Text(value);
            block.FontSize(size);
            block.Opacity(opacity);
            if (semibold)
                block.FontWeight(winrt::Microsoft::UI::Text::FontWeights::SemiBold());
            return block;
        }

        bool IsChecked(CheckBox const& box)
        {
            auto value = box.IsChecked();
            return value && value.Value();
        }
    }

    PopupWindow::PopupWindow(Settings& settings) : settings(settings)
    {
        window = Window();
        window.Title(L"AirPods Control");
        appWindow = window.AppWindow();
        Build();
        window.Content(root);
        window.SystemBackdrop(Media::DesktopAcrylicBackdrop());

        // 제목 표시줄 없는 작은 창. 테두리는 남겨 둬야 윈도우 11의 둥근 모서리와 그림자가 유지된다.
        if (auto presenter = appWindow.Presenter().try_as<OverlappedPresenter>())
        {
            presenter.SetBorderAndTitleBar(true, false);
            presenter.IsResizable(false);
            presenter.IsMaximizable(false);
            presenter.IsMinimizable(false);
            presenter.IsAlwaysOnTop(true);
        }
        appWindow.IsShownInSwitchers(false);

        // 다른 곳을 누르면 닫는다.
        window.Activated([this](auto&&, WindowActivatedEventArgs const& args)
        {
            if (args.WindowActivationState() == WindowActivationState::Deactivated)
                Hide();
        });
        // 닫기(Alt+F4)는 종료가 아니라 숨기기다.
        appWindow.Closing([this](auto&&, AppWindowClosingEventArgs const& args)
        {
            args.Cancel(true);
            Hide();
        });
        // 안내문이 보였다 사라지면 높이가 달라지므로 그때마다 다시 맞춘다.
        root.SizeChanged([this](auto&&, auto&&)
        {
            if (visible)
                Place();
        });
    }

    HWND PopupWindow::Handle()
    {
        return winrt::Microsoft::UI::GetWindowFromWindowId(appWindow.Id());
    }

    void PopupWindow::Build()
    {
        root = StackPanel();
        root.Padding(Th(18, 16, 18, 14));
        root.VerticalAlignment(VerticalAlignment::Top);

        title = Text(L"AirPods", 17, 1.0, true);
        status = Text(L"AirPods를 찾는 중…", 12, 0.65);
        status.TextWrapping(TextWrapping::Wrap);
        status.Margin(Th(0, 2, 0, 12));
        root.Children().Append(title);
        root.Children().Append(status);

        // 배터리
        batteryGrid = Grid();
        batteryGrid.ColumnSpacing(8);
        for (int i = 0; i < 3; i++)
        {
            ColumnDefinition column;
            column.Width(GridLength{ 1, GridUnitType::Star });
            batteryGrid.ColumnDefinitions().Append(column);
        }
        leftCell = MakeCell(L"왼쪽", 0);
        rightCell = MakeCell(L"오른쪽", 1);
        caseCell = MakeCell(L"케이스", 2);
        root.Children().Append(batteryGrid);

        // 노이즈 제어
        auto modeLabel = Text(L"노이즈 제어", 11.5, 0.65);
        modeLabel.Margin(Th(0, 14, 0, 6));
        root.Children().Append(modeLabel);

        Grid modeGrid;
        modeGrid.ColumnSpacing(6);
        struct ModeSpec { NoiseMode mode; const wchar_t* label; };
        const ModeSpec specs[] = {
            { NoiseMode::Off, L"끔" },
            { NoiseMode::NoiseCancellation, L"노이즈 캔슬링" },
            { NoiseMode::Transparency, L"주변음" },
            { NoiseMode::Adaptive, L"적응형" },
        };
        int column = 0;
        for (auto const& spec : specs)
        {
            ColumnDefinition definition;
            definition.Width(GridLength{ 1, GridUnitType::Star });
            modeGrid.ColumnDefinitions().Append(definition);

            Primitives::ToggleButton button;
            button.Content(box_value(hstring{ spec.label }));
            button.FontSize(12);
            button.Padding(Th(2, 7, 2, 7));
            button.HorizontalAlignment(HorizontalAlignment::Stretch);
            NoiseMode mode = spec.mode;
            button.Click([this, mode](auto&&, auto&&)
            {
                if (ModeRequested)
                    ModeRequested(mode);
                // 실제로 바뀌었다는 알림이 올 때까지는 누르기 전 표시를 유지한다.
                SyncModeButtons();
            });
            Grid::SetColumn(button, column++);
            modeGrid.Children().Append(button);
            modeButtons.push_back({ mode, button });
        }
        root.Children().Append(modeGrid);

        hint = Text(L"", 11, 0.65);
        hint.TextWrapping(TextWrapping::Wrap);
        hint.Margin(Th(0, 6, 0, 0));
        root.Children().Append(hint);

        // 설정
        Border line;
        line.Height(1);
        line.Margin(Th(0, 12, 0, 6));
        line.Background(SolidColorBrush(Color{ 0x30, 0x80, 0x80, 0x80 }));
        root.Children().Append(line);

        autoPause = MakeOption(L"이어폰을 빼면 재생 멈춤", settings.autoPause);
        autoResume = MakeOption(L"다시 끼면 이어서 재생", settings.autoResume);
        onlyConnected = MakeOption(L"이 PC에 연결돼 있을 때만 멈춤", settings.onlyWhenConnected);
        lowBattery = MakeOption(L"배터리 부족 알림 (20% 이하)", settings.lowBatteryAlert);
        hotkey = MakeOption(L"Ctrl+Alt+N으로 노이즈 모드 전환", settings.hotkey);
        autoStart = MakeOption(L"윈도우 시작 시 자동 실행", AutoStart::Enabled());
    }

    PopupWindow::Cell PopupWindow::MakeCell(const wchar_t* label, int column)
    {
        Cell cell;
        cell.label = Text(label, 11.5, 0.65);
        cell.label.HorizontalAlignment(HorizontalAlignment::Center);
        cell.value = Text(L"–", 22, 1.0, true);
        cell.value.HorizontalAlignment(HorizontalAlignment::Center);
        cell.bar = ProgressBar();
        cell.bar.Minimum(0);
        cell.bar.Maximum(100);
        cell.bar.Margin(Th(4, 4, 4, 5));
        cell.note = Text(L" ", 11, 0.65);
        cell.note.HorizontalAlignment(HorizontalAlignment::Center);

        StackPanel stack;
        stack.Children().Append(cell.label);
        stack.Children().Append(cell.value);
        stack.Children().Append(cell.bar);
        stack.Children().Append(cell.note);

        cell.card = Border();
        cell.card.CornerRadius(CornerRadius{ 8, 8, 8, 8 });
        cell.card.Padding(Th(8, 10, 8, 10));
        // 밝은/어두운 테마 모두에서 살짝 구분되는 반투명 회색
        cell.card.Background(SolidColorBrush(Color{ 0x1E, 0x80, 0x80, 0x80 }));
        cell.card.Child(stack);
        Grid::SetColumn(cell.card, column);
        batteryGrid.Children().Append(cell.card);
        return cell;
    }

    CheckBox PopupWindow::MakeOption(const wchar_t* label, bool checked)
    {
        CheckBox box;
        box.Content(box_value(hstring{ label }));
        box.FontSize(12.5);
        box.MinHeight(30);
        box.IsChecked(IReference<bool>{ checked });
        box.Click([this](auto&&, auto&&) { ReadOptions(); });
        root.Children().Append(box);
        return box;
    }

    void PopupWindow::ReadOptions()
    {
        settings.autoPause = IsChecked(autoPause);
        settings.autoResume = IsChecked(autoResume);
        settings.onlyWhenConnected = IsChecked(onlyConnected);
        settings.lowBatteryAlert = IsChecked(lowBattery);
        settings.hotkey = IsChecked(hotkey);
        settings.Save();

        bool wantAutoStart = IsChecked(autoStart);
        if (wantAutoStart != AutoStart::Enabled())
            AutoStart::Set(wantAutoStart);

        if (SettingsChanged)
            SettingsChanged();
    }

    void PopupWindow::Toggle()
    {
        // 열린 상태에서 트레이를 누르면 포커스를 잃어 먼저 닫히므로, 방금 닫혔으면 다시 열지 않는다.
        auto sinceHidden = std::chrono::steady_clock::now() - hiddenAt;
        if (visible || sinceHidden < std::chrono::milliseconds(250))
        {
            Hide();
            return;
        }

        visible = true;
        Place();
        if (!activatedOnce)
        {
            activatedOnce = true;
            window.Activate();
        }
        else
        {
            appWindow.Show();
        }
        SetForegroundWindow(Handle());
        Place();
    }

    void PopupWindow::Hide()
    {
        if (!visible)
            return;
        visible = false;
        hiddenAt = std::chrono::steady_clock::now();
        appWindow.Hide();
    }

    // 작업 표시줄 트레이 쪽(주 화면 작업 영역의 오른쪽 아래)에 내용 높이만큼의 크기로 놓는다.
    void PopupWindow::Place()
    {
        try
        {
            double scale = GetDpiForWindow(Handle()) / 96.0;
            if (scale <= 0)
                scale = 1.0;

            root.Measure({ static_cast<float>(WidthDip), std::numeric_limits<float>::infinity() });
            double heightDip = root.DesiredSize().Height;
            if (heightDip < 100)
                heightDip = 540;

            auto area = DisplayArea::Primary().WorkArea();
            int width = static_cast<int>(WidthDip * scale);
            int height = static_cast<int>(heightDip * scale) + 2;
            int margin = static_cast<int>(12 * scale);
            appWindow.MoveAndResize({
                area.X + area.Width - width - margin,
                area.Y + area.Height - height - margin,
                width,
                height });

            // 윈도우 11: 둥근 모서리 (윈도우 10에서는 무시된다)
            int corner = 2; // DWMWCP_ROUND
            DwmSetWindowAttribute(Handle(), 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));
        }
        catch (...)
        {
        }
    }

    void PopupWindow::Update(ViewState const& view)
    {
        last = view;
        title.Text(view.title);
        status.Text(view.status);
        batteryGrid.Opacity(view.stale ? 0.45 : 1.0);

        // 헤드폰은 배터리가 하나라 왼쪽 칸만 넓혀 쓴다.
        leftCell.label.Text(view.headphones ? L"배터리" : L"왼쪽");
        auto others = view.headphones ? Visibility::Collapsed : Visibility::Visible;
        rightCell.card.Visibility(others);
        caseCell.card.Visibility(others);
        Grid::SetColumnSpan(leftCell.card, view.headphones ? 3 : 1);

        SetCell(leftCell, view.left, view.leftCharging, view.hasData && view.leftInEar);
        SetCell(rightCell, view.right, view.rightCharging, view.hasData && view.rightInEar);
        SetCell(caseCell, view.pcase, view.caseCharging, false);

        SyncModeButtons();

        std::wstring message;
        if (!view.driverInstalled)
            message = L"노이즈 제어에는 MagicAAP 드라이버가 필요합니다. 배터리·착용 감지는 드라이버 없이 동작합니다.";
        else if (!view.controlConnected)
            message = L"제어 채널 연결 대기 중 — AirPods를 이 PC에 연결하고 귀에 꽂아 주세요.";
        else if (view.support == NoiseSupport::None)
            message = L"이 모델은 노이즈 제어를 지원하지 않습니다.";
        hint.Text(message);
        hint.Visibility(message.empty() ? Visibility::Collapsed : Visibility::Visible);
    }

    void PopupWindow::SyncModeButtons()
    {
        bool canControl = last.CanControl();
        for (auto& item : modeButtons)
        {
            item.button.IsEnabled(canControl);
            item.button.IsChecked(IReference<bool>{ canControl && last.mode == item.mode });
            if (item.mode == NoiseMode::Adaptive)
                item.button.Visibility(last.support == NoiseSupport::Basic ? Visibility::Collapsed : Visibility::Visible);
        }
    }

    void PopupWindow::SetCell(Cell& cell, std::optional<int> percent, bool charging, bool inEar)
    {
        cell.value.Text(PercentText(percent));
        cell.bar.Value(percent.value_or(0));

        // 20% 이하는 빨간색, 그 밖에는 시스템 강조색
        if (percent && *percent <= 20)
            cell.bar.Foreground(SolidColorBrush(Color{ 0xFF, 0xFF, 0x45, 0x3A }));
        else
            cell.bar.ClearValue(Control::ForegroundProperty());

        cell.note.Text(charging ? L"⚡ 충전 중" : inEar ? L"착용 중" : L" ");
    }
}
