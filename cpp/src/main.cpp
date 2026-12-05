#include "pch.h"
#include "PopupWindow.h"
#include "Services.h"
#include "Tray.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using winrt::Microsoft::UI::Dispatching::DispatcherQueue;
using winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer;

namespace apc
{
    // 서비스와 화면을 잇는 본체. 화면 스레드에서 만들어지고 프로세스가 끝날 때까지 산다.
    class Controller
    {
    public:
        Controller()
        {
            queue = DispatcherQueue::GetForCurrentThread();
            settings = Settings::Load();

            popup = std::make_unique<PopupWindow>(settings);
            popup->ModeRequested = [this](NoiseMode mode) { SetMode(mode); };
            popup->SettingsChanged = [this] { ApplySettings(); };

            tray = std::make_unique<Tray>();
            tray->Clicked = [this] { popup->Toggle(); };
            tray->ModeRequested = [this](NoiseMode mode) { SetMode(mode); };
            tray->HotkeyPressed = [this] { CycleMode(); };
            tray->ExitRequested = [this] { Exit(); };

            // 서비스의 알림은 백그라운드 스레드에서 오므로 화면 스레드로 넘긴다.
            scanner.Received = [this](PodsState state)
            {
                queue.TryEnqueue([this, state] { OnPods(state); });
            };
            aap.Changed = [this]
            {
                queue.TryEnqueue([this] { Refresh(); });
            };
            aap.Start();

            timer = queue.CreateTimer();
            timer.Interval(std::chrono::seconds(1));
            timer.Tick([this](auto&&, auto&&) { OnTick(); });
            timer.Start();

            ApplySettings();
            scanner.EnsureStarted();
            Refresh();
        }

    private:
        void ApplySettings()
        {
            scanner.rssiThreshold = settings.rssiThreshold;
            tray->SetHotkey(settings.hotkey);
        }

        double AgeSeconds() const
        {
            return std::chrono::duration<double>(std::chrono::steady_clock::now() - stateTime).count();
        }

        void OnTick()
        {
            // 블루투스 재시작과 연결 여부는 5초마다만 확인한다.
            if (tick++ % 5 == 0)
            {
                scanner.EnsureStarted();
                CheckConnected();
            }

            // 한동안 광고가 안 보이면 착용 판단을 처음부터 다시 한다.
            if (state && AgeSeconds() > 30)
                ear.Reset();

            Refresh();
        }

        winrt::fire_and_forget CheckConnected()
        {
            try
            {
                pcConnected = co_await IsAirPodsConnectedAsync();
            }
            catch (...)
            {
            }
        }

        void OnPods(PodsState const& next)
        {
            state = next;
            stateTime = std::chrono::steady_clock::now();

            auto action = ear.Update(next.WornCount());
            bool allowed = !settings.onlyWhenConnected || pcConnected || aap.Connected();

            if (action == EarAction::Pause && settings.autoPause && allowed)
                media.Pause();
            else if (action == EarAction::Resume && settings.autoPause && settings.autoResume)
                media.Resume();

            WarnLowBattery(next);
            Refresh();
        }

        void WarnLowBattery(PodsState const& current)
        {
            auto lowest = current.LowestPod();
            if (!lowest)
                return;

            if (*lowest > 30)
            {
                lowWarned = false;
            }
            else if (*lowest <= 20 && !lowWarned && settings.lowBatteryAlert
                && !(current.leftCharging || current.rightCharging))
            {
                lowWarned = true;
                tray->Notify(L"AirPods 배터리 부족", L"배터리가 " + std::to_wstring(*lowest) + L"% 남았습니다.");
            }
        }

        void SetMode(NoiseMode mode)
        {
            if (!aap.Connected())
                return;
            // 드라이버 쓰기는 잠깐 막힐 수 있어 화면 스레드 밖에서 보낸다.
            std::thread([this, mode] { aap.SetNoiseMode(mode); }).detach();
        }

        void CycleMode()
        {
            if (!aap.Connected())
                return;

            auto support = state ? ResolveModel(state->modelId).noise : NoiseSupport::Adaptive;
            if (support == NoiseSupport::None)
                return;

            NoiseMode next = NoiseMode::NoiseCancellation;
            switch (aap.Mode())
            {
            case NoiseMode::Off: next = NoiseMode::NoiseCancellation; break;
            case NoiseMode::NoiseCancellation: next = NoiseMode::Transparency; break;
            case NoiseMode::Transparency: next = support == NoiseSupport::Adaptive ? NoiseMode::Adaptive : NoiseMode::Off; break;
            case NoiseMode::Adaptive: next = NoiseMode::Off; break;
            default: break;
            }
            SetMode(next);
        }

        void Refresh()
        {
            auto view = BuildView();
            tray->Update(view);
            popup->Update(view);
        }

        ViewState BuildView()
        {
            ViewState view;
            bool hasData = state.has_value();
            bool stale = hasData && AgeSeconds() > 30;
            bool controlConnected = aap.Connected();
            // 제어 채널로 받은 1% 단위 값이 최근 것이면 광고의 10% 단위 값보다 우선한다.
            auto exact = aap.RecentBattery();

            if (hasData)
            {
                auto model = ResolveModel(state->modelId);
                view.title = model.name;
                view.headphones = model.headphones;
                view.support = model.noise;
                view.left = state->left;
                view.right = state->right;
                view.pcase = state->pcase;
                view.leftCharging = state->leftCharging;
                view.rightCharging = state->rightCharging;
                view.caseCharging = state->caseCharging;
                view.leftInEar = !stale && state->leftInEar;
                view.rightInEar = !stale && state->rightInEar;
            }
            if (exact)
            {
                if (exact->left) view.left = exact->left;
                if (exact->right) view.right = exact->right;
                if (exact->pcase) view.pcase = exact->pcase;
                view.leftCharging = exact->leftCharging;
                view.rightCharging = exact->rightCharging;
                view.caseCharging = exact->caseCharging;
            }

            if (!scanner.Running())
                view.status = L"블루투스가 꺼져 있거나 사용할 수 없습니다.";
            else if (!hasData)
                view.status = L"AirPods를 찾는 중… 케이스를 열거나 귀에 꽂아 보세요.";
            else if (stale)
                view.status = L"최근 신호 없음 — 마지막으로 확인한 값입니다.";
            else if (pcConnected || controlConnected)
                view.status = L"이 PC에 연결됨";
            else
                view.status = L"근처에서 감지됨";

            view.hasData = hasData || exact.has_value();
            view.stale = stale && !exact;
            view.driverInstalled = aap.DriverInstalled();
            view.controlConnected = controlConnected;
            view.mode = aap.Mode();
            return view;
        }

        void Exit()
        {
            // 트레이 아이콘을 지운 뒤 바로 끝낸다. 백그라운드 스레드는 프로세스와 함께 끝난다.
            timer.Stop();
            tray.reset();
            ExitProcess(0);
        }

        DispatcherQueue queue{ nullptr };
        DispatcherQueueTimer timer{ nullptr };
        Settings settings;
        EarLogic ear;
        MediaControl media;
        BleScanner scanner;
        AapClient aap;
        std::unique_ptr<Tray> tray;
        std::unique_ptr<PopupWindow> popup;

        std::optional<PodsState> state;
        std::chrono::steady_clock::time_point stateTime{};
        bool pcConnected{};
        bool lowWarned{};
        int tick{};
    };
}

namespace
{
    // XAML 파일 없이 만드는 앱. WinUI 컨트롤의 형식 정보는 XamlControlsXamlMetaDataProvider에 맡긴다.
    struct App : ApplicationT<App, Markup::IXamlMetadataProvider>
    {
        void OnLaunched(LaunchActivatedEventArgs const&)
        {
            try
            {
                Resources().MergedDictionaries().Append(XamlControlsResources());
                // 창을 띄우지 않고 트레이에만 머문다. 본체는 프로세스가 끝날 때까지 유지한다.
                controller = new apc::Controller();
            }
            catch (hresult_error const& error)
            {
                MessageBoxW(nullptr, error.message().c_str(), L"AirPods Control", MB_ICONERROR);
                ExitProcess(1);
            }
        }

        Markup::IXamlType GetXamlType(Windows::UI::Xaml::Interop::TypeName const& type) { return provider.GetXamlType(type); }
        Markup::IXamlType GetXamlType(hstring const& name) { return provider.GetXamlType(name); }
        com_array<Markup::XmlnsDefinition> GetXmlnsDefinitions() { return provider.GetXmlnsDefinitions(); }

        XamlTypeInfo::XamlControlsXamlMetaDataProvider provider;
        apc::Controller* controller{};
    };
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    // 이미 실행 중이면 조용히 끝낸다.
    HANDLE single = CreateMutexW(nullptr, TRUE, L"AirPodsControl.SingleInstance");
    if (single && GetLastError() == ERROR_ALREADY_EXISTS)
        return 0;

    init_apartment(apartment_type::single_threaded);
    Application::Start([](auto&&) { make<App>(); });
    return 0;
}
