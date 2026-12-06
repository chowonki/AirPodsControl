#pragma once
#include "Core.h"
#include <array>
#include <map>

namespace apc
{
    // ── 설정 (%AppData%\AirPodsControl\settings.json) ──
    struct Settings
    {
        bool autoPause{ true };          // 이어폰을 빼면 재생을 멈춘다
        bool autoResume{ true };         // 다시 끼면 이어서 재생한다
        bool onlyWhenConnected{ true };  // 이 PC에 연결돼 있을 때만 자동 일시정지
        bool lowBatteryAlert{ true };    // 20% 이하 알림
        bool hotkey{ true };             // Ctrl+Alt+N으로 노이즈 모드 순환
        bool showOnConnect{ true };      // AirPods가 연결되면 배터리 창을 잠깐 보여 준다
        // 이 앱에서 마지막으로 보낸 두 번 탭 동작(TapAction 값). 보낸 적이 없으면 -1.
        int tapLeft{ -1 }, tapRight{ -1 };
        int rssiThreshold{ -75 };

        static Settings Load();
        void Save() const;
    };

    // 윈도우 시작 시 자동 실행(현재 사용자 Run 키)
    namespace AutoStart
    {
        bool Enabled();
        void Set(bool enabled);
    }

    // ── BLE 광고 스캔 ──
    // 광고 주소는 수시로 바뀌는 임의 주소라 기기를 특정할 수 없으므로,
    // 신호가 충분히 세고 가장 가까운 것 하나를 "내 AirPods"로 따라간다.
    class BleScanner
    {
    public:
        // 백그라운드 스레드에서 불린다.
        std::function<void(PodsState)> Received;
        // 이 값보다 약한 신호(멀리 있는 남의 AirPods)는 무시한다.
        std::atomic<int> rssiThreshold{ -75 };

        // 블루투스가 나중에 켜지는 경우를 위해 주기적으로 불러 준다.
        void EnsureStarted();
        // 블루투스가 꺼져 있거나 없으면 false.
        bool Running() const;

    private:
        using Watcher = winrt::Windows::Devices::Bluetooth::Advertisement::BluetoothLEAdvertisementWatcher;
        using ReceivedArgs = winrt::Windows::Devices::Bluetooth::Advertisement::BluetoothLEAdvertisementReceivedEventArgs;

        void OnReceived(Watcher const& sender, ReceivedArgs const& args);
        bool Accept(uint64_t address, int rssi);

        Watcher watcher{ nullptr };
        std::mutex gate;
        uint64_t trackedAddress{};
        double trackedRssi{};
        std::chrono::steady_clock::time_point trackedSeen{};
    };

    // ── AAP 제어 채널 ──
    // 윈도우는 일반 앱이 L2CAP 채널을 직접 열 수 없어서, MagicAAP 커널 드라이버가 만들어 주는
    // 장치 인터페이스를 파일처럼 열어 읽고 쓴다. 드라이버가 없으면 조용히 "사용 불가"로 남는다.
    class AapClient
    {
    public:
        AapClient();

        // 상태가 바뀔 때마다 백그라운드 스레드에서 불린다. Start 전에 정해 둔다.
        std::function<void()> Changed;
        void Start();

        bool DriverInstalled() const { return driverInstalled; }
        bool Connected() const { return connected; }
        NoiseMode Mode() const { return static_cast<NoiseMode>(mode.load()); }
        // 최근(3분 안)에 받은 값이 있을 때만 돌려준다.
        std::optional<AapBattery> RecentBattery();

        // 노이즈 제어 모드를 바꾼다. 잠깐 막힐 수 있으니 화면 스레드에서 직접 부르지 말 것.
        bool SetNoiseMode(NoiseMode value);

        // 기기가 알려 준 설정값(식별자별 4바이트). 아직 못 받았으면 비어 있다.
        using SettingValue = std::array<uint8_t, 4>;
        std::optional<SettingValue> Setting(uint8_t id);
        // 설정 하나를 바꾼다. SetNoiseMode처럼 화면 스레드 밖에서 부른다.
        bool SetSetting(uint8_t id, uint8_t value1, uint8_t value2 = 0, uint8_t value3 = 0);

    private:
        void Run();
        void Sleep(int milliseconds);
        HANDLE Open();
        void ReadLoop(HANDLE file);
        void HandleFrame(const uint8_t* data, size_t length);
        void SetConnected(bool value);
        bool Send(aap::Bytes const& data, int repeat);
        static bool WriteRaw(HANDLE file, aap::Bytes const& data);
        static std::vector<std::wstring> FindDevicePaths();
        void Notify() { if (Changed) Changed(); }
        // 주고받은 설정 패킷을 %AppData%\AirPodsControl\aap-log.txt 에 남긴다(문제 확인용).
        void Log(char direction, const uint8_t* data, size_t length);
        void LogText(std::string const& text);
        // 같은 상태가 되풀이될 때 기록이 넘치지 않게, 마지막으로 남긴 상태를 기억한다.
        std::string lastOpenNote;
        // 지금 열려 있는 장치의 모델(장치 경로에서 읽은 것, 모르면 0)
        uint16_t openedModel{};

        std::atomic<bool> driverInstalled{ false };
        std::atomic<bool> connected{ false };
        std::atomic<uint8_t> mode{ 0 };
        std::atomic<bool> writePending{ false };

        // 잠그는 순서: io → handleMutex
        std::timed_mutex io;            // 드라이버에 걸린 읽기/쓰기 한 건을 감싼다
        std::mutex handleMutex;         // handle 값 자체를 지킨다
        HANDLE handle{ INVALID_HANDLE_VALUE };

        std::mutex stateMutex;
        std::optional<AapBattery> battery;
        std::map<uint8_t, SettingValue> settings;
        std::mutex logMutex;
        int logLines{};
        std::chrono::steady_clock::time_point batteryTime{};
    };

    // ── 미디어 제어 ──
    // 재생/정지 토글 키를 누르는 방식이 아니라 "재생 중인 것만 멈추고, 우리가 멈춘 것만 다시 재생"하므로
    // 멈춰 있던 영상이 엉뚱하게 재생되는 일이 없다. 화면 스레드에서만 부른다.
    class MediaControl
    {
    public:
        winrt::fire_and_forget Pause();
        winrt::fire_and_forget Resume();

    private:
        winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager manager{ nullptr };
        std::set<std::wstring> pausedByUs;
    };

    // 이 PC에 AirPods(또는 Beats)가 실제로 연결돼 있는지 본다.
    // 휴대폰으로 듣는 중에 이어폰을 뺐다고 PC의 음악을 건드리지 않기 위한 확인이다.
    winrt::Windows::Foundation::IAsyncOperation<bool> IsAirPodsConnectedAsync();
}
