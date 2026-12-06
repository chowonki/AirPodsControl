#pragma once
#include "View.h"

namespace apc
{
    // 작업 표시줄 트레이 아이콘과 전역 단축키. 양쪽 중 낮은 배터리를 숫자로 그려 보여 준다.
    // 보이지 않는 창 하나가 트레이 알림과 단축키 메시지를 받는다. 화면 스레드에서만 쓴다.
    class Tray
    {
    public:
        Tray();
        ~Tray();
        Tray(Tray const&) = delete;
        Tray& operator=(Tray const&) = delete;

        std::function<void()> Clicked;
        // 앱을 한 번 더 실행했을 때(이미 켜져 있으니 창을 열어 달라는 신호)
        std::function<void()> ShowRequested;
        // 이미 실행 중인 앱에 창을 열어 달라고 알린다. 받을 앱이 없으면 false.
        static bool AskRunningInstanceToShow();
        std::function<void()> ExitRequested;
        std::function<void()> HotkeyPressed;
        std::function<void(NoiseMode)> ModeRequested;

        void Update(ViewState const& view);
        void Notify(std::wstring const& title, std::wstring const& text);
        // Ctrl+Alt+N
        void SetHotkey(bool enabled);

    private:
        static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
        LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam);
        void ShowMenu();
        void Draw(std::optional<int> percent, bool stale);
        void AddIcon();

        HWND window{};
        NOTIFYICONDATAW data{};
        HICON icon{};
        UINT taskbarCreated{};
        UINT showMessage{};
        std::wstring drawnKey;
        ViewState last;
        bool hotkeyOn{};
    };
}
