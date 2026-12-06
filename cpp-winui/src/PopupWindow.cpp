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

        // ── 배터리 칸에 넣는 작은 그림 ──
        // 흰 이어폰은 밝은 배경에서 안 보이므로, 같은 모양을 1픽셀 크게 회색으로 먼저 깔아 테두리를 만든다.
        constexpr double ArtWidth = 46, ArtHeight = 50;

        void AddRound(Canvas const& canvas, double x, double y, double w, double h, double radius, Color color)
        {
            Shapes::Rectangle shape;
            shape.Width(w);
            shape.Height(h);
            shape.RadiusX(radius);
            shape.RadiusY(radius);
            shape.Fill(SolidColorBrush(color));
            Canvas::SetLeft(shape, x);
            Canvas::SetTop(shape, y);
            canvas.Children().Append(shape);
        }

        // 이어폰 한 짝: 둥근 머리와 아래로 뻗은 기둥. mirror면 오른쪽 유닛.
        void AddPod(Canvas const& canvas, bool mirror, double grow, Color color)
        {
            auto place = [&](double x, double w) { return mirror ? ArtWidth - x - w : x; };
            const double head = 25, stemW = 10, stemH = 36;
            AddRound(canvas, place(7 - grow, head + grow * 2), 3 - grow, head + grow * 2, head + grow * 2,
                (head + grow * 2) / 2, color);
            AddRound(canvas, place(25 - grow, stemW + grow * 2), 11 - grow, stemW + grow * 2, stemH + grow * 2,
                (stemW + grow * 2) / 2, color);
        }

        FrameworkElement MakeArt(bool pod, bool mirror)
        {
            const Color outline{ 0x66, 0x80, 0x80, 0x80 };
            const Color body{ 0xFF, 0xF7, 0xF7, 0xFA };

            Canvas canvas;
            canvas.Width(ArtWidth);
            canvas.Height(ArtHeight);
            canvas.HorizontalAlignment(HorizontalAlignment::Center);
            canvas.Margin(Th(0, 2, 0, 6));

            if (pod)
            {
                AddPod(canvas, mirror, 1, outline);
                AddPod(canvas, mirror, 0, body);
            }
            else
            {
                // 충전 케이스: 둥근 상자, 뚜껑 선, 상태 표시등
                AddRound(canvas, 0, 7, 46, 38, 13, outline);
                AddRound(canvas, 1, 8, 44, 36, 12, body);
                AddRound(canvas, 1, 20, 44, 1.2, 0, Color{ 0x55, 0x80, 0x80, 0x80 });
                AddRound(canvas, 21, 27, 4, 4, 2, Color{ 0xFF, 0x34, 0xC7, 0x59 });
            }
            return canvas;
        }

        // ── 배터리 모양 ──
        constexpr double BatteryWidth = 40, BatteryHeight = 18;
        constexpr double FillLeft = 2.5, FillTop = 2.5, FillMax = 31, FillHeight = 13;
        const Color Green{ 0xFF, 0x34, 0xC7, 0x59 };
        const Color Red{ 0xFF, 0xFF, 0x45, 0x3A };

        // 몸통 테두리와 꼭지를 그리고, 채움 막대와 번개를 만들어 돌려준다.
        Canvas MakeBattery(Shapes::Rectangle& fill, Shapes::Polygon& bolt)
        {
            const Color frame{ 0xB0, 0x8A, 0x8A, 0x8E };

            Canvas canvas;
            canvas.Width(BatteryWidth);
            canvas.Height(BatteryHeight);
            canvas.HorizontalAlignment(HorizontalAlignment::Center);
            canvas.Margin(Th(0, 5, 0, 5));

            Shapes::Rectangle body;
            body.Width(36);
            body.Height(BatteryHeight);
            body.RadiusX(5);
            body.RadiusY(5);
            body.Stroke(SolidColorBrush(frame));
            body.StrokeThickness(1.5);
            canvas.Children().Append(body);
            AddRound(canvas, 37.5, 6, 2.5, 6, 1.2, frame);

            fill = Shapes::Rectangle();
            fill.Height(FillHeight);
            fill.Width(0);
            fill.RadiusX(3);
            fill.RadiusY(3);
            fill.Fill(SolidColorBrush(Green));
            Canvas::SetLeft(fill, FillLeft);
            Canvas::SetTop(fill, FillTop);
            canvas.Children().Append(fill);

            // 번개: 채워진 부분과 빈 부분 어디에 걸쳐도 보이게 흰색에 어두운 테두리
            bolt = Shapes::Polygon();
            const winrt::Windows::Foundation::Point points[] = {
                { 20.5f, 1.5f }, { 13.0f, 10.0f }, { 17.3f, 10.0f }, { 15.5f, 16.5f }, { 23.0f, 8.0f }, { 18.7f, 8.0f } };
            for (auto const& point : points)
                bolt.Points().Append(point);
            bolt.Fill(SolidColorBrush(Color{ 0xFF, 0xFF, 0xFF, 0xFF }));
            bolt.Stroke(SolidColorBrush(Color{ 0xFF, 0x1C, 0x1C, 0x1E }));
            bolt.StrokeThickness(0.8);
            bolt.Visibility(Visibility::Collapsed);
            canvas.Children().Append(bolt);
            return canvas;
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
        // 설정 줄이 많은 모델에서는 화면보다 길어질 수 있어 스크롤로 감싼다.
        scroller = ScrollViewer();
        scroller.VerticalScrollBarVisibility(ScrollBarVisibility::Auto);
        scroller.HorizontalScrollBarVisibility(ScrollBarVisibility::Disabled);
        scroller.Content(root);
        window.Content(scroller);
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
            if (args.WindowActivationState() != WindowActivationState::Deactivated)
            {
                // 잠깐 보여 주던 창을 사용자가 눌렀으면 그때부터는 보통 창처럼 다룬다.
                if (brief && GetForegroundWindow() == Handle() && (GetAsyncKeyState(VK_LBUTTON) & 0x8000))
                {
                    brief = false;
                    if (briefTimer)
                        briefTimer.Stop();
                }
            }
            else if (!brief)
            {
                Hide();
            }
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
        leftCell = MakeCell(L"왼쪽", 0, Art::LeftPod);
        rightCell = MakeCell(L"오른쪽", 1, Art::RightPod);
        caseCell = MakeCell(L"케이스", 2, Art::Case);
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

        // AirPods 자체 설정 (제어 채널로 바꾼다)
        micRow = MakeChoices(L"마이크", {
            { static_cast<uint8_t>(MicSide::Auto), L"자동" },
            { static_cast<uint8_t>(MicSide::Left), L"항상 왼쪽" },
            { static_cast<uint8_t>(MicSide::Right), L"항상 오른쪽" },
        }, [this](uint8_t value) { if (MicRequested) MicRequested(static_cast<MicSide>(value)); });

        const std::vector<Choice> tapChoices = {
            { static_cast<uint8_t>(TapAction::Off), L"끔" },
            { static_cast<uint8_t>(TapAction::Siri), L"Siri" },
            { static_cast<uint8_t>(TapAction::PlayPause), L"재생" },
            { static_cast<uint8_t>(TapAction::NextTrack), L"다음" },
            { static_cast<uint8_t>(TapAction::PreviousTrack), L"이전" },
        };
        tapLeftRow = MakeChoices(L"두 번 탭 — 왼쪽", tapChoices,
            [this](uint8_t value) { if (TapRequested) TapRequested(true, static_cast<TapAction>(value)); });
        tapRightRow = MakeChoices(L"두 번 탭 — 오른쪽", tapChoices,
            [this](uint8_t value) { if (TapRequested) TapRequested(false, static_cast<TapAction>(value)); });

        tapHint = Text(L"", 11, 0.65);
        tapHint.TextWrapping(TextWrapping::Wrap);
        tapHint.Margin(Th(0, 6, 0, 0));
        root.Children().Append(tapHint);

        for (auto const& spec : ExtraSettings())
        {
            std::vector<Choice> choices;
            for (size_t i = 0; i < spec.choices.size(); i++)
                choices.push_back({ static_cast<uint8_t>(i), spec.choices[i].label });
            uint8_t id = spec.id;
            extraRows.push_back(MakeChoices(spec.label, choices, [this, id](uint8_t index)
            {
                for (auto const& candidate : ExtraSettings())
                {
                    if (candidate.id == id && index < candidate.choices.size() && ExtraRequested)
                        ExtraRequested(id, candidate.choices[index]);
                }
            }));
        }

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
        showOnConnect = MakeOption(L"AirPods가 연결되면 이 창 잠깐 표시", settings.showOnConnect);
        autoStart = MakeOption(L"윈도우 시작 시 자동 실행", AutoStart::Enabled());
    }

    PopupWindow::Cell PopupWindow::MakeCell(const wchar_t* label, int column, Art art)
    {
        Cell cell;
        cell.art = MakeArt(art != Art::Case, art == Art::RightPod);
        cell.label = Text(label, 11.5, 0.65);
        cell.label.HorizontalAlignment(HorizontalAlignment::Center);
        cell.value = Text(L"–", 22, 1.0, true);
        cell.value.HorizontalAlignment(HorizontalAlignment::Center);
        auto battery = MakeBattery(cell.fill, cell.bolt);
        cell.note = Text(L" ", 11, 0.65);
        cell.note.HorizontalAlignment(HorizontalAlignment::Center);

        StackPanel stack;
        stack.Children().Append(cell.art);
        stack.Children().Append(cell.label);
        stack.Children().Append(cell.value);
        stack.Children().Append(battery);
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

    PopupWindow::ChoiceRow PopupWindow::MakeChoices(const wchar_t* label, std::vector<Choice> const& choices,
        std::function<void(uint8_t)> picked)
    {
        ChoiceRow row;
        row.label = Text(label, 11.5, 0.65);
        row.label.Margin(Th(0, 12, 0, 6));
        root.Children().Append(row.label);

        row.grid = Grid();
        row.grid.ColumnSpacing(6);
        int column = 0;
        for (auto const& choice : choices)
        {
            ColumnDefinition definition;
            definition.Width(GridLength{ 1, GridUnitType::Star });
            row.grid.ColumnDefinitions().Append(definition);

            Primitives::ToggleButton button;
            button.Content(box_value(hstring{ choice.label }));
            button.FontSize(12);
            button.Padding(Th(2, 7, 2, 7));
            button.HorizontalAlignment(HorizontalAlignment::Stretch);
            uint8_t value = choice.value;
            button.Click([this, value, picked](auto&&, auto&&)
            {
                picked(value);
                // 보낸 값이 반영될 때까지는 누르기 전 표시를 유지한다.
                SyncDeviceSettings();
            });
            Grid::SetColumn(button, column++);
            row.grid.Children().Append(button);
            row.buttons.emplace_back(value, button);
        }
        root.Children().Append(row.grid);
        return row;
    }

    void PopupWindow::SyncChoices(ChoiceRow& row, bool visible, bool enabled, std::optional<uint8_t> current)
    {
        auto visibility = visible ? Visibility::Visible : Visibility::Collapsed;
        row.label.Visibility(visibility);
        row.grid.Visibility(visibility);
        for (auto& [value, button] : row.buttons)
        {
            button.IsEnabled(enabled);
            button.IsChecked(IReference<bool>{ current && *current == value });
        }
    }

    void PopupWindow::SyncDeviceSettings()
    {
        bool connected = last.controlConnected;
        // 마이크 설정은 드라이버가 있을 때만 의미가 있어 그때만 보여 준다.
        SyncChoices(micRow, last.driverInstalled, connected, last.micSide);

        // 두 번 탭은 기기가 현재 값을 알려 준 경우에만 바꿀 수 있다(값 배치가 추정이라서).
        bool tapKnown = last.tapLeft && last.tapRight;
        bool showTap = last.driverInstalled && last.showTap;
        SyncChoices(tapLeftRow, showTap, connected && tapKnown, last.tapLeft);
        SyncChoices(tapRightRow, showTap, connected && tapKnown, last.tapRight);

        // 그 밖의 설정은 기기가 값을 알려 준 것만 보여 준다.
        auto const& specs = ExtraSettings();
        for (size_t i = 0; i < specs.size() && i < extraRows.size(); i++)
        {
            bool reported = false;
            std::optional<uint8_t> current;
            for (auto const& [id, index] : last.extras)
            {
                if (id != specs[i].id)
                    continue;
                reported = true;
                if (index >= 0)
                    current = static_cast<uint8_t>(index);
            }
            SyncChoices(extraRows[i], reported, connected, current);
        }

        std::wstring message;
        if (showTap && connected && !tapKnown)
            message = L"AirPods가 두 번 탭 설정값을 알려 주지 않아 바꿀 수 없습니다.";
        tapHint.Text(message);
        tapHint.Visibility(message.empty() ? Visibility::Collapsed : Visibility::Visible);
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
        settings.showOnConnect = IsChecked(showOnConnect);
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

        Show();
    }

    void PopupWindow::Show()
    {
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

    void PopupWindow::Open()
    {
        if (briefTimer)
            briefTimer.Stop();
        brief = false;
        if (visible)
            SetForegroundWindow(Handle());
        else
            Show();
    }

    void PopupWindow::ShowBriefly()
    {
        if (visible)
            return;

        // 하던 일을 방해하지 않게, 창을 띄운 뒤 포커스는 원래 창에 돌려준다.
        HWND previous = GetForegroundWindow();
        brief = true;
        Show();
        if (previous && previous != Handle())
            SetForegroundWindow(previous);

        if (!briefTimer)
        {
            briefTimer = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread().CreateTimer();
            briefTimer.Tick([this](auto&&, auto&&) { OnBriefTick(); });
        }
        briefTimer.Interval(std::chrono::seconds(6));
        briefTimer.Start();
    }

    // 마우스가 창 위에 있으면(보고 있거나 누르려는 중이면) 닫지 않고 조금 더 기다린다.
    void PopupWindow::OnBriefTick()
    {
        if (visible)
        {
            POINT cursor{};
            RECT bounds{};
            if (GetCursorPos(&cursor) && GetWindowRect(Handle(), &bounds) && PtInRect(&bounds, cursor))
            {
                briefTimer.Interval(std::chrono::seconds(2));
                return;
            }
        }
        briefTimer.Stop();
        Hide();
    }

    void PopupWindow::Hide()
    {
        if (briefTimer)
            briefTimer.Stop();
        brief = false;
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
            // 화면보다 길면 화면 높이에 맞추고 나머지는 스크롤한다.
            height = std::min(height, area.Height - margin * 2);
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

        // 보여 줄 칸만 남기고 그 칸들이 폭을 나눠 갖는다.
        // (헤드폰은 배터리가 하나이고, 착용 중 뚜껑을 닫으면 착용한 유닛만 남는다.)
        leftCell.label.Text(view.headphones ? L"배터리" : L"왼쪽");
        // 헤드폰에는 이어폰 그림이 맞지 않아 숨긴다.
        leftCell.art.Visibility(view.headphones ? Visibility::Collapsed : Visibility::Visible);
        const bool shown[] = { view.showLeft, view.showRight, view.showCase };
        Cell* cells[] = { &leftCell, &rightCell, &caseCell };
        int shownCount = 0;
        for (bool value : shown)
            shownCount += value ? 1 : 0;
        for (uint32_t i = 0; i < 3; i++)
        {
            // 모두 숨기게 되는 경우는 없지만, 그렇더라도 빈 화면이 되지 않게 전부 보여 준다.
            bool show = shown[i] || shownCount == 0;
            cells[i]->card.Visibility(show ? Visibility::Visible : Visibility::Collapsed);
            batteryGrid.ColumnDefinitions().GetAt(i).Width(
                show ? GridLength{ 1, GridUnitType::Star } : GridLength{ 0, GridUnitType::Pixel });
        }
        batteryGrid.ColumnSpacing(shownCount == 3 || shownCount == 0 ? 8 : 4);

        SetCell(leftCell, view.left, view.leftCharging, view.hasData && view.leftInEar);
        SetCell(rightCell, view.right, view.rightCharging, view.hasData && view.rightInEar);
        SetCell(caseCell, view.pcase, view.caseCharging, false);

        SyncModeButtons();
        SyncDeviceSettings();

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
        // 값이 없는 칸은 그림을 흐리게 한다.
        cell.art.Opacity(percent ? 1.0 : 0.35);
        // 잔량만큼 채운다. 1%라도 보이도록 최소 폭을 둔다.
        double width = percent ? std::max(3.0, FillMax * std::clamp(*percent, 0, 100) / 100.0) : 0.0;
        cell.fill.Width(width);
        // 평소와 충전 중에는 초록색, 충전 중이 아닌데 20% 이하면 빨간색
        bool low = percent && *percent <= 20 && !charging;
        cell.fill.Fill(SolidColorBrush(low ? Red : Green));
        cell.bolt.Visibility(charging ? Visibility::Visible : Visibility::Collapsed);

        cell.note.Text(charging ? L"⚡ 충전 중" : inEar ? L"착용 중" : L" ");
    }
}
