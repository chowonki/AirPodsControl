#include "pch.h"
#include "Tray.h"

namespace apc
{
    namespace
    {
        const wchar_t* WindowClass = L"AirPodsControl.Tray";
        const wchar_t* ShowMessageName = L"AirPodsControl.ShowWindow";
        constexpr UINT TrayMessage = WM_APP + 1;
        constexpr int HotkeyId = 0x4150;
        constexpr UINT MenuOpen = 1;
        constexpr UINT MenuModeBase = 10;   // + NoiseMode 값
        constexpr UINT MenuExit = 99;

        void CopyText(wchar_t* target, size_t capacity, std::wstring const& text)
        {
            size_t length = std::min(text.size(), capacity - 1);
            std::copy_n(text.data(), length, target);
            target[length] = L'\0';
        }

        // 밝은/어두운 작업 표시줄 어디서나 읽히도록 어두운 바탕을 직접 그린다.
        // 색 비트맵과 1비트 마스크를 따로 그려, 둥근 사각형 바깥은 투명하게 만든다.
        HICON MakeIcon(std::optional<int> percent, bool stale)
        {
            const int size = 32;
            HDC screen = GetDC(nullptr);
            HDC dc = CreateCompatibleDC(screen);

            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = size;
            info.bmiHeader.biHeight = -size;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr;
            HBITMAP color = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
            HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
            HICON result = nullptr;

            if (dc && color && mask)
            {
                RECT full{ 0, 0, size, size };
                RECT body{ 0, 3, size, size - 3 };

                // 색: 바깥은 검정(마스크와 합쳐져 투명), 안쪽은 어두운 둥근 사각형 + 숫자
                HGDIOBJ oldBitmap = SelectObject(dc, color);
                FillRect(dc, &full, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
                HBRUSH back = CreateSolidBrush(stale ? RGB(72, 72, 76) : RGB(28, 28, 30));
                HGDIOBJ oldBrush = SelectObject(dc, back);
                HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
                RoundRect(dc, body.left, body.top, body.right + 1, body.bottom + 1, 12, 12);

                std::wstring text = percent ? std::to_wstring(std::min(*percent, 100)) : L"–";
                COLORREF textColor = (percent && *percent <= 20) ? RGB(255, 69, 58) : RGB(255, 255, 255);
                if (stale)
                    textColor = RGB(170, 170, 175);
                HFONT font = CreateFontW(text.size() >= 3 ? -13 : -18, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                    DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                    DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
                HGDIOBJ oldFont = SelectObject(dc, font);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, textColor);
                DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &body, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                SelectObject(dc, oldFont);
                DeleteObject(font);

                // 마스크: 흰색 = 투명, 검정 = 보임
                SelectObject(dc, mask);
                FillRect(dc, &full, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
                SelectObject(dc, GetStockObject(BLACK_BRUSH));
                RoundRect(dc, body.left, body.top, body.right + 1, body.bottom + 1, 12, 12);

                SelectObject(dc, oldPen);
                SelectObject(dc, oldBrush);
                SelectObject(dc, oldBitmap);
                DeleteObject(back);

                ICONINFO iconInfo{};
                iconInfo.fIcon = TRUE;
                iconInfo.hbmMask = mask;
                iconInfo.hbmColor = color;
                result = CreateIconIndirect(&iconInfo);
            }

            if (color) DeleteObject(color);
            if (mask) DeleteObject(mask);
            if (dc) DeleteDC(dc);
            ReleaseDC(nullptr, screen);
            return result;
        }
    }

    Tray::Tray()
    {
        HINSTANCE instance = GetModuleHandleW(nullptr);
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = WindowProc;
        windowClass.hInstance = instance;
        windowClass.lpszClassName = WindowClass;
        RegisterClassExW(&windowClass);

        // 탐색기가 다시 시작되면 아이콘을 다시 올려야 한다.
        taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
        showMessage = RegisterWindowMessageW(ShowMessageName);

        window = CreateWindowExW(0, WindowClass, L"AirPods Control", WS_OVERLAPPED, 0, 0, 0, 0,
            nullptr, nullptr, instance, this);

        data.cbSize = sizeof(data);
        data.hWnd = window;
        data.uID = 1;
        data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        data.uCallbackMessage = TrayMessage;
        CopyText(data.szTip, std::size(data.szTip), L"AirPods Control");
        Draw(std::nullopt, false);
        AddIcon();
    }

    Tray::~Tray()
    {
        SetHotkey(false);
        Shell_NotifyIconW(NIM_DELETE, &data);
        if (icon)
            DestroyIcon(icon);
        if (window)
            DestroyWindow(window);
    }

    void Tray::AddIcon()
    {
        data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        data.hIcon = icon;
        Shell_NotifyIconW(NIM_ADD, &data);
    }

    LRESULT CALLBACK Tray::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_NCCREATE)
        {
            auto create = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        else if (auto self = reinterpret_cast<Tray*>(GetWindowLongPtrW(window, GWLP_USERDATA)))
        {
            if (self->window == window)
                return self->Handle(message, wParam, lParam);
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    bool Tray::AskRunningInstanceToShow()
    {
        HWND other = FindWindowW(WindowClass, nullptr);
        if (!other)
            return false;
        return PostMessageW(other, RegisterWindowMessageW(ShowMessageName), 0, 0) != FALSE;
    }

    LRESULT Tray::Handle(UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (showMessage && message == showMessage)
        {
            if (ShowRequested) ShowRequested();
            return 0;
        }
        if (message == TrayMessage)
        {
            if (lParam == WM_LBUTTONUP)
            {
                if (Clicked) Clicked();
            }
            else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU)
            {
                ShowMenu();
            }
            return 0;
        }
        if (message == WM_HOTKEY && wParam == HotkeyId)
        {
            if (HotkeyPressed) HotkeyPressed();
            return 0;
        }
        if (taskbarCreated != 0 && message == taskbarCreated)
        {
            AddIcon();
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    void Tray::ShowMenu()
    {
        HMENU menu = CreatePopupMenu();
        if (!menu)
            return;

        AppendMenuW(menu, MF_STRING, MenuOpen, L"열기");
        if (last.CanControl())
        {
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            auto add = [&](NoiseMode mode, const wchar_t* label)
            {
                UINT flags = MF_STRING | (last.mode == mode ? MF_CHECKED : MF_UNCHECKED);
                AppendMenuW(menu, flags, MenuModeBase + static_cast<UINT>(mode), label);
            };
            add(NoiseMode::Off, L"끔");
            add(NoiseMode::NoiseCancellation, L"노이즈 캔슬링");
            add(NoiseMode::Transparency, L"주변음 허용");
            if (last.support == NoiseSupport::Adaptive)
                add(NoiseMode::Adaptive, L"적응형");
        }
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, MenuExit, L"종료");

        POINT cursor{};
        GetCursorPos(&cursor);
        // 메뉴 바깥을 눌렀을 때 닫히려면 우리 창이 앞에 있어야 한다.
        SetForegroundWindow(window);
        UINT command = static_cast<UINT>(TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
            cursor.x, cursor.y, 0, window, nullptr));
        DestroyMenu(menu);
        PostMessageW(window, WM_NULL, 0, 0);

        if (command == MenuOpen)
        {
            if (Clicked) Clicked();
        }
        else if (command == MenuExit)
        {
            if (ExitRequested) ExitRequested();
        }
        else if (command > MenuModeBase && command <= MenuModeBase + 4)
        {
            if (ModeRequested) ModeRequested(static_cast<NoiseMode>(command - MenuModeBase));
        }
    }

    void Tray::Update(ViewState const& view)
    {
        last = view;

        std::optional<int> lowest;
        if (view.left && view.right) lowest = std::min(*view.left, *view.right);
        else lowest = view.left ? view.left : view.right;
        Draw(view.hasData ? lowest : std::nullopt, view.stale);

        std::wstring tip;
        if (!view.hasData)
            tip = L"AirPods Control — 찾는 중";
        else if (view.headphones)
            tip = view.title + L"\n배터리 " + PercentText(view.left);
        else
            tip = view.title + L"\n왼쪽 " + PercentText(view.left) + L" · 오른쪽 " + PercentText(view.right)
                + L" · 케이스 " + PercentText(view.pcase);

        data.uFlags = NIF_ICON | NIF_TIP;
        data.hIcon = icon;
        CopyText(data.szTip, std::size(data.szTip), tip);
        Shell_NotifyIconW(NIM_MODIFY, &data);
    }

    void Tray::Notify(std::wstring const& title, std::wstring const& text)
    {
        NOTIFYICONDATAW balloon = data;
        balloon.uFlags = NIF_INFO;
        balloon.dwInfoFlags = NIIF_INFO;
        CopyText(balloon.szInfoTitle, std::size(balloon.szInfoTitle), title);
        CopyText(balloon.szInfo, std::size(balloon.szInfo), text);
        Shell_NotifyIconW(NIM_MODIFY, &balloon);
    }

    void Tray::SetHotkey(bool enabled)
    {
        if (enabled == hotkeyOn)
            return;
        if (enabled)
            hotkeyOn = RegisterHotKey(window, HotkeyId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'N') != FALSE;
        else
        {
            UnregisterHotKey(window, HotkeyId);
            hotkeyOn = false;
        }
    }

    void Tray::Draw(std::optional<int> percent, bool stale)
    {
        std::wstring key = (percent ? std::to_wstring(*percent) : L"-") + (stale ? L"|s" : L"|f");
        if (key == drawnKey && icon)
            return;
        drawnKey = key;

        HICON next = MakeIcon(percent, stale);
        if (!next)
            return;
        HICON previous = icon;
        icon = next;
        if (previous)
        {
            // 새 아이콘을 먼저 올린 뒤 예전 것을 지운다.
            data.uFlags = NIF_ICON;
            data.hIcon = icon;
            Shell_NotifyIconW(NIM_MODIFY, &data);
            DestroyIcon(previous);
        }
    }
}
