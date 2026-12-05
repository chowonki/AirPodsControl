#pragma once
#include "Services.h"
#include "View.h"

namespace apc
{
    // 트레이 아이콘을 눌렀을 때 뜨는 상세 창. WinUI 3 컨트롤을 모두 코드로 만든다.
    class PopupWindow
    {
    public:
        explicit PopupWindow(Settings& settings);

        std::function<void(NoiseMode)> ModeRequested;
        std::function<void()> SettingsChanged;

        // 열려 있으면 닫고, 닫혀 있으면 연다.
        void Toggle();
        void Update(ViewState const& view);

    private:
        using TextBlock = winrt::Microsoft::UI::Xaml::Controls::TextBlock;
        using Border = winrt::Microsoft::UI::Xaml::Controls::Border;
        using Grid = winrt::Microsoft::UI::Xaml::Controls::Grid;
        using StackPanel = winrt::Microsoft::UI::Xaml::Controls::StackPanel;
        using CheckBox = winrt::Microsoft::UI::Xaml::Controls::CheckBox;
        using ProgressBar = winrt::Microsoft::UI::Xaml::Controls::ProgressBar;
        using ToggleButton = winrt::Microsoft::UI::Xaml::Controls::Primitives::ToggleButton;

        // 배터리 칸 하나(왼쪽·오른쪽·케이스)
        struct Cell
        {
            Border card{ nullptr };
            TextBlock label{ nullptr }, value{ nullptr }, note{ nullptr };
            ProgressBar bar{ nullptr };
        };

        struct ModeButton
        {
            NoiseMode mode{};
            ToggleButton button{ nullptr };
        };

        void Build();
        Cell MakeCell(const wchar_t* label, int column);
        void SetCell(Cell& cell, std::optional<int> percent, bool charging, bool inEar);
        CheckBox MakeOption(const wchar_t* label, bool checked);
        void ReadOptions();
        void SyncModeButtons();
        void Place();
        void Hide();
        HWND Handle();

        Settings& settings;
        ViewState last;
        std::chrono::steady_clock::time_point hiddenAt{};
        bool visible{};
        bool activatedOnce{};

        winrt::Microsoft::UI::Xaml::Window window{ nullptr };
        winrt::Microsoft::UI::Windowing::AppWindow appWindow{ nullptr };
        StackPanel root{ nullptr };
        TextBlock title{ nullptr }, status{ nullptr }, hint{ nullptr };
        Grid batteryGrid{ nullptr };
        Cell leftCell, rightCell, caseCell;
        std::vector<ModeButton> modeButtons;
        CheckBox autoPause{ nullptr }, autoResume{ nullptr }, onlyConnected{ nullptr },
            lowBattery{ nullptr }, hotkey{ nullptr }, autoStart{ nullptr };
    };
}
