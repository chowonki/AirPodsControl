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
        std::function<void(MicSide)> MicRequested;
        // (왼쪽 유닛인지, 동작)
        std::function<void(bool, TapAction)> TapRequested;
        // 그 밖의 기기 설정: (식별자, 고른 값)
        std::function<void(uint8_t, SettingChoice)> ExtraRequested;

        // 열려 있으면 닫고, 닫혀 있으면 연다.
        void Toggle();
        // 잠깐 보여 줬다가 스스로 닫는다(연결됐을 때). 이미 열려 있으면 아무것도 하지 않는다.
        void ShowBriefly();
        // 닫혀 있으면 열고, 열려 있으면 앞으로 가져온다.
        void Open();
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
            winrt::Microsoft::UI::Xaml::FrameworkElement art{ nullptr };
            // 배터리 모양: 잔량만큼 채워지는 막대와 충전 중에 보이는 번개
            winrt::Microsoft::UI::Xaml::Shapes::Rectangle fill{ nullptr };
            winrt::Microsoft::UI::Xaml::Shapes::Polygon bolt{ nullptr };
        };

        struct ModeButton
        {
            NoiseMode mode{};
            ToggleButton button{ nullptr };
        };

        // 여러 값 중 하나를 고르는 버튼 한 줄
        struct ChoiceRow
        {
            TextBlock label{ nullptr };
            Grid grid{ nullptr };
            std::vector<std::pair<uint8_t, ToggleButton>> buttons;
        };
        struct Choice { uint8_t value; const wchar_t* label; };

        void Build();
        ChoiceRow MakeChoices(const wchar_t* label, std::vector<Choice> const& choices, std::function<void(uint8_t)> picked);
        void SyncChoices(ChoiceRow& row, bool visible, bool enabled, std::optional<uint8_t> current);
        void SyncDeviceSettings();
        enum class Art { LeftPod, RightPod, Case };
        Cell MakeCell(const wchar_t* label, int column, Art art);
        void SetCell(Cell& cell, std::optional<int> percent, bool charging, bool inEar);
        CheckBox MakeOption(const wchar_t* label, bool checked);
        void ReadOptions();
        void SyncModeButtons();
        void Place();
        void Show();
        void Hide();
        void OnBriefTick();
        HWND Handle();

        Settings& settings;
        ViewState last;
        std::chrono::steady_clock::time_point hiddenAt{};
        bool visible{};
        bool activatedOnce{};
        bool brief{};   // 잠깐 보여 주는 중(포커스를 잃어도 닫지 않는다)
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer briefTimer{ nullptr };

        winrt::Microsoft::UI::Xaml::Window window{ nullptr };
        winrt::Microsoft::UI::Windowing::AppWindow appWindow{ nullptr };
        StackPanel root{ nullptr };
        TextBlock title{ nullptr }, status{ nullptr }, hint{ nullptr };
        Grid batteryGrid{ nullptr };
        Cell leftCell, rightCell, caseCell;
        std::vector<ModeButton> modeButtons;
        ChoiceRow micRow, tapLeftRow, tapRightRow;
        // ExtraSettings()와 같은 순서
        std::vector<ChoiceRow> extraRows;
        winrt::Microsoft::UI::Xaml::Controls::ScrollViewer scroller{ nullptr };
        TextBlock tapHint{ nullptr };
        CheckBox autoPause{ nullptr }, autoResume{ nullptr }, onlyConnected{ nullptr },
            lowBattery{ nullptr }, hotkey{ nullptr }, showOnConnect{ nullptr }, autoStart{ nullptr };
    };
}
