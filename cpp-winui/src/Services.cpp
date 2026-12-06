#include "pch.h"
#include "Services.h"
#include <cstdio>

using namespace winrt;
using namespace winrt::Windows::Devices::Bluetooth;
using namespace winrt::Windows::Devices::Bluetooth::Advertisement;
using namespace winrt::Windows::Devices::Enumeration;
using namespace winrt::Windows::Media::Control;
using winrt::Windows::Data::Json::JsonObject;
using winrt::Windows::Data::Json::JsonValue;

namespace apc
{
    // ───────────────────────── 설정 ─────────────────────────

    namespace
    {
        std::filesystem::path SettingsPath()
        {
            wchar_t buffer[MAX_PATH]{};
            DWORD length = GetEnvironmentVariableW(L"APPDATA", buffer, MAX_PATH);
            std::filesystem::path base = (length > 0 && length < MAX_PATH) ? buffer : L".";
            return base / L"AirPodsControl" / L"settings.json";
        }
    }

    Settings Settings::Load()
    {
        Settings s;
        try
        {
            std::ifstream file(SettingsPath(), std::ios::binary);
            if (!file)
                return s;
            std::stringstream text;
            text << file.rdbuf();

            JsonObject json{ nullptr };
            if (!JsonObject::TryParse(to_hstring(text.str()), json))
                return s;

            s.autoPause = json.GetNamedBoolean(L"AutoPause", s.autoPause);
            s.autoResume = json.GetNamedBoolean(L"AutoResume", s.autoResume);
            s.onlyWhenConnected = json.GetNamedBoolean(L"OnlyWhenConnected", s.onlyWhenConnected);
            s.lowBatteryAlert = json.GetNamedBoolean(L"LowBatteryAlert", s.lowBatteryAlert);
            s.hotkey = json.GetNamedBoolean(L"Hotkey", s.hotkey);
            s.showOnConnect = json.GetNamedBoolean(L"ShowOnConnect", s.showOnConnect);
            s.tapLeft = static_cast<int>(json.GetNamedNumber(L"TapLeft", s.tapLeft));
            s.tapRight = static_cast<int>(json.GetNamedNumber(L"TapRight", s.tapRight));
            s.rssiThreshold = static_cast<int>(json.GetNamedNumber(L"RssiThreshold", s.rssiThreshold));
        }
        catch (...)
        {
        }
        return s;
    }

    void Settings::Save() const
    {
        try
        {
            JsonObject json;
            json.SetNamedValue(L"AutoPause", JsonValue::CreateBooleanValue(autoPause));
            json.SetNamedValue(L"AutoResume", JsonValue::CreateBooleanValue(autoResume));
            json.SetNamedValue(L"OnlyWhenConnected", JsonValue::CreateBooleanValue(onlyWhenConnected));
            json.SetNamedValue(L"LowBatteryAlert", JsonValue::CreateBooleanValue(lowBatteryAlert));
            json.SetNamedValue(L"Hotkey", JsonValue::CreateBooleanValue(hotkey));
            json.SetNamedValue(L"ShowOnConnect", JsonValue::CreateBooleanValue(showOnConnect));
            json.SetNamedValue(L"TapLeft", JsonValue::CreateNumberValue(tapLeft));
            json.SetNamedValue(L"TapRight", JsonValue::CreateNumberValue(tapRight));
            json.SetNamedValue(L"RssiThreshold", JsonValue::CreateNumberValue(rssiThreshold));

            auto path = SettingsPath();
            std::error_code ignored;
            std::filesystem::create_directories(path.parent_path(), ignored);
            std::ofstream file(path, std::ios::binary | std::ios::trunc);
            file << to_string(json.Stringify());
        }
        catch (...)
        {
        }
    }

    namespace AutoStart
    {
        static const wchar_t* RunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
        static const wchar_t* ValueName = L"AirPodsControl";

        bool Enabled()
        {
            HKEY key{};
            if (RegOpenKeyExW(HKEY_CURRENT_USER, RunKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
                return false;
            bool found = RegQueryValueExW(key, ValueName, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
            RegCloseKey(key);
            return found;
        }

        void Set(bool enabled)
        {
            HKEY key{};
            if (RegCreateKeyExW(HKEY_CURRENT_USER, RunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
                return;

            if (enabled)
            {
                wchar_t exe[MAX_PATH]{};
                DWORD length = GetModuleFileNameW(nullptr, exe, MAX_PATH);
                if (length > 0 && length < MAX_PATH)
                {
                    // 로그인할 때마다 창이 뜨지 않게, 자동 실행은 조용히 시작한다.
                    std::wstring value = L"\"" + std::wstring(exe) + L"\" --background";
                    RegSetValueExW(key, ValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                        static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
                }
            }
            else
            {
                RegDeleteValueW(key, ValueName);
            }
            RegCloseKey(key);
        }
    }

    // ───────────────────────── BLE 스캔 ─────────────────────────

    bool BleScanner::Running() const
    {
        try
        {
            return watcher && watcher.Status() == BluetoothLEAdvertisementWatcherStatus::Started;
        }
        catch (...)
        {
            return false;
        }
    }

    void BleScanner::EnsureStarted()
    {
        if (Running())
            return;

        try
        {
            Watcher next;
            next.ScanningMode(BluetoothLEScanningMode::Passive);
            BluetoothLEManufacturerData apple;
            apple.CompanyId(AppleCompanyId);
            next.AdvertisementFilter().Advertisement().ManufacturerData().Append(apple);
            next.Received({ this, &BleScanner::OnReceived });
            next.Start();
            watcher = next;
        }
        catch (...)
        {
            watcher = nullptr;
        }
    }

    void BleScanner::OnReceived(Watcher const&, ReceivedArgs const& args)
    {
        try
        {
            for (auto const& item : args.Advertisement().ManufacturerData())
            {
                if (item.CompanyId() != AppleCompanyId)
                    continue;

                auto buffer = item.Data();
                auto state = ParseProximity(buffer.data(), buffer.Length());
                if (!state || !Accept(args.BluetoothAddress(), args.RawSignalStrengthInDBm()))
                    continue;

                if (Received)
                    Received(*state);
                return;
            }
        }
        catch (...)
        {
            // 깨진 광고 하나 때문에 스캔이 멈추면 안 된다.
        }
    }

    bool BleScanner::Accept(uint64_t address, int rssi)
    {
        if (rssi < rssiThreshold)
            return false;

        std::lock_guard lock(gate);
        auto now = std::chrono::steady_clock::now();
        bool fresh = trackedAddress != 0 && now - trackedSeen < std::chrono::seconds(6);

        if (address == trackedAddress && fresh)
        {
            trackedRssi = trackedRssi * 0.7 + rssi * 0.3;
            trackedSeen = now;
            return true;
        }

        // 따라가던 기기가 아직 보이는 동안에는 확실히 더 가까운 기기만 새로 받아들인다.
        if (fresh && rssi < trackedRssi + 8)
            return false;

        trackedAddress = address;
        trackedRssi = rssi;
        trackedSeen = now;
        return true;
    }

    // ───────────────────────── AAP 제어 채널 ─────────────────────────

    namespace
    {
        // NT 경로는 대소문자를 가리므로 반드시 소문자여야 한다.
        const wchar_t* DeviceClassKey =
            L"SYSTEM\\CurrentControlSet\\Control\\DeviceClasses\\{9eec98bb-3c54-45d4-a843-7900c4635e08}";
    }

    AapClient::AapClient() = default;

    void AapClient::Start()
    {
        // 프로세스가 끝날 때까지 도는 스레드라 떼어 놓는다(이 객체는 파괴하지 않는다).
        std::thread([this] { Run(); }).detach();
    }

    void AapClient::Sleep(int milliseconds)
    {
        ::Sleep(static_cast<DWORD>(milliseconds));
    }

    void AapClient::Run()
    {
        for (;;)
        {
            HANDLE file = Open();
            if (file == INVALID_HANDLE_VALUE)
            {
                Sleep(3000);
                continue;
            }

            {
                std::lock_guard lock(handleMutex);
                handle = file;
            }

            // 드라이버 큐는 한 번에 하나씩만 처리하므로, 읽기를 걸기 전에 초기화 패킷을 모두 보낸다.
            // 순서와 내용은 드라이버를 만든 쪽(MagicPodsCore)을 따른다: 인사 → 알림 요청 두 번 → (지원 모델만) 확장 기능.
            // 확장 기능 패킷은 적응형을 지원하는 모델에만 보낸다. (예전에는 모든 모델에 알림 요청보다 먼저 보냈는데, 2세대에서 배터리 알림이 오지 않았다. 이것이 원인인지는 미확인.)
            bool hello = WriteRaw(file, aap::Handshake());
            LogText(hello ? "handshake sent" : "handshake write failed, error " + std::to_string(GetLastError()));
            if (hello)
            {
                Sleep(150);
                bool first = WriteRaw(file, aap::RequestNotifications(0xEF));
                bool second = WriteRaw(file, aap::RequestNotifications(0xFF));
                bool extended = openedModel != 0 && ResolveModel(openedModel).noise == NoiseSupport::Adaptive;
                bool features = extended && WriteRaw(file, aap::EnableFeatures());
                char model[8]{};
                snprintf(model, sizeof(model), "%04X", openedModel);
                LogText(std::string("model ") + model
                    + ", notifications " + (first ? "ok" : "failed") + "/" + (second ? "ok" : "failed")
                    + ", features " + (!extended ? "skipped" : features ? "ok" : "failed"));
                SetConnected(true);
                ReadLoop(file);
                LogText("disconnected");
                lastOpenNote.clear();
            }

            {
                std::lock_guard ioLock(io);
                std::lock_guard lock(handleMutex);
                handle = INVALID_HANDLE_VALUE;
                CloseHandle(file);
            }
            mode = 0;
            {
                std::lock_guard lock(stateMutex);
                battery.reset();
                settings.clear();
            }
            SetConnected(false);
            Sleep(2500);
        }
    }

    HANDLE AapClient::Open()
    {
        auto paths = FindDevicePaths();
        bool installed = !paths.empty();
        if (driverInstalled.exchange(installed) != installed)
            Notify();

        std::string note = "driver interfaces " + std::to_string(paths.size());
        HANDLE opened = INVALID_HANDLE_VALUE;
        for (auto const& path : paths)
        {
            HANDLE file = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr, OPEN_EXISTING, 0, nullptr);
            if (file != INVALID_HANDLE_VALUE)
            {
                opened = file;
                openedModel = aap::ModelFromDevicePath(path);
                note += ", opened";
                break;
            }
            note += ", open error " + std::to_string(GetLastError());
        }
        // 3초마다 다시 시도하므로, 결과가 달라졌을 때만 남긴다.
        if (note != lastOpenNote)
        {
            lastOpenNote = note;
            LogText(note);
        }
        return opened;
    }

    // 이 인터페이스는 SetupDi로는 열거되지 않아 레지스트리에서 찾는다.
    // 하위 키 이름은 장치 경로의 \\?\ 가 ##?# 로 바뀐 것이고, 나머지는 그대로 둬야 한다.
    std::vector<std::wstring> AapClient::FindDevicePaths()
    {
        std::vector<std::wstring> result;
        HKEY key{};
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, DeviceClassKey, 0, KEY_READ, &key) != ERROR_SUCCESS)
            return result;

        for (DWORD index = 0;; index++)
        {
            wchar_t name[1024]{};
            DWORD length = static_cast<DWORD>(std::size(name));
            if (RegEnumKeyExW(key, index, name, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
                break;

            std::wstring_view view(name, length);
            if (view.starts_with(L"##?#"))
                result.push_back(L"\\\\?\\" + std::wstring(view.substr(4)));
        }
        RegCloseKey(key);
        return result;
    }

    void AapClient::ReadLoop(HANDLE file)
    {
        std::vector<uint8_t> buffer(4096);
        int emptyReads = 0;

        for (;;)
        {
            if (writePending)
            {
                Sleep(5);
                continue;
            }

            BOOL ok = FALSE;
            DWORD read = 0;
            DWORD error = 0;
            {
                std::lock_guard lock(io);
                if (writePending)
                    continue;
                ok = ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr);
                if (!ok)
                    error = GetLastError();
            }

            if (!ok)
            {
                // 쓰기 쪽에서 읽기를 취소한 것이면 정상이다. 그 밖의 오류는 연결이 끊긴 것.
                if (error == ERROR_OPERATION_ABORTED)
                    continue;
                LogText("read failed, error " + std::to_string(error));
                return;
            }

            if (read == 0)
            {
                if (++emptyReads > 40)
                {
                    LogText("read returned no data 40 times");
                    return;
                }
                Sleep(50);
                continue;
            }

            emptyReads = 0;
            HandleFrame(buffer.data(), read);
        }
    }

    void AapClient::HandleFrame(const uint8_t* data, size_t length)
    {
        // 설정 알림은 아래에서 따로 남기고, 그 밖의 패킷(배터리 등)은 여기서 남긴다.
        if (!aap::IsFrame(data, length, aap::CmdSetting))
            Log('<', data, length);
        if (auto setting = aap::ParseSetting(data, length))
        {
            {
                std::lock_guard lock(stateMutex);
                settings[setting->id] = { setting->data[0], setting->data[1], setting->data[2], setting->data[3] };
            }
            Log('<', data, length);
            if (auto value = aap::ParseNoiseMode(data, length); value != NoiseMode::Unknown)
                mode = static_cast<uint8_t>(value);
            Notify();
        }
        else if (auto parsed = aap::ParseBattery(data, length))
        {
            {
                // 케이스는 값이 자주 빠져서 오므로, 빠진 항목은 마지막으로 받은 값을 유지한다.
                std::lock_guard lock(stateMutex);
                if (battery)
                {
                    if (!parsed->left) parsed->left = battery->left;
                    if (!parsed->right) parsed->right = battery->right;
                    if (!parsed->pcase) parsed->pcase = battery->pcase;
                }
                battery = parsed;
                batteryTime = std::chrono::steady_clock::now();
            }
            Notify();
        }
    }

    std::optional<AapBattery> AapClient::RecentBattery()
    {
        std::lock_guard lock(stateMutex);
        if (!connected || !battery || std::chrono::steady_clock::now() - batteryTime > std::chrono::minutes(3))
            return std::nullopt;
        return battery;
    }

    void AapClient::SetConnected(bool value)
    {
        if (connected.exchange(value) != value)
            Notify();
    }

    bool AapClient::SetNoiseMode(NoiseMode value)
    {
        // 일부 기기는 한 번만 보내면 무시하는 경우가 있어 두 번 보낸다.
        if (!Send(aap::SetNoiseMode(value), 2))
            return false;

        mode = static_cast<uint8_t>(value);
        Notify();
        return true;
    }

    std::optional<AapClient::SettingValue> AapClient::Setting(uint8_t id)
    {
        std::lock_guard lock(stateMutex);
        if (auto found = settings.find(id); connected && found != settings.end())
            return found->second;
        return std::nullopt;
    }

    bool AapClient::SetSetting(uint8_t id, uint8_t value1, uint8_t value2, uint8_t value3)
    {
        auto packet = aap::SetSetting(id, value1, value2, value3);
        bool ok = Send(packet, 1);
        Log(ok ? '>' : '!', packet.data(), packet.size());
        if (!ok)
            return false;

        {
            std::lock_guard lock(stateMutex);
            settings[id] = { value1, value2, value3, 0 };
        }
        Notify();
        return true;
    }

    void AapClient::LogText(std::string const& text)
    {
        Log('#', reinterpret_cast<const uint8_t*>(text.data()), text.size());
    }

    // 한 줄: 시각, 방향(< 받음, > 보냄, ! 보내기 실패, # 상태 설명), 바이트(16진수).
    void AapClient::Log(char direction, const uint8_t* data, size_t length)
    {
        try
        {
            std::lock_guard lock(logMutex);
            // 실행할 때마다 새로 쓰고, 끝없이 커지지 않게 줄 수를 제한한다.
            if (logLines >= 2000)
                return;

            auto path = SettingsPath().parent_path() / L"aap-log.txt";
            std::error_code ignored;
            std::filesystem::create_directories(path.parent_path(), ignored);
            std::ofstream file(path, logLines == 0 ? std::ios::trunc : std::ios::app);
            logLines++;

            SYSTEMTIME now{};
            GetLocalTime(&now);
            char line[64]{};
            snprintf(line, sizeof(line), "%02d:%02d:%02d %c", now.wHour, now.wMinute, now.wSecond, direction);
            file << line;
            if (direction == '#')
                file << ' ' << std::string(reinterpret_cast<const char*>(data), length);
            if (direction != '#')
                file << " [" << length << "]";
            for (size_t i = 0; direction != '#' && i < length && i < 160; i++)
            {
                snprintf(line, sizeof(line), " %02X", data[i]);
                file << line;
            }
            file << "\n";
        }
        catch (...)
        {
        }
    }

    bool AapClient::Send(aap::Bytes const& data, int repeat)
    {
        if (!connected)
            return false;

        writePending = true;
        bool taken = false;
        // 걸려 있는 읽기가 큐를 붙잡고 있으므로 취소해서 쓰기 차례를 만든다.
        for (int i = 0; i < 100 && !taken; i++)
        {
            {
                std::lock_guard lock(handleMutex);
                if (handle == INVALID_HANDLE_VALUE)
                    break;
                CancelIoEx(handle, nullptr);
            }
            taken = io.try_lock_for(std::chrono::milliseconds(30));
        }

        bool ok = false;
        if (taken)
        {
            HANDLE file;
            {
                std::lock_guard lock(handleMutex);
                file = handle;
            }
            if (file != INVALID_HANDLE_VALUE)
            {
                ok = true;
                for (int i = 0; i < repeat; i++)
                {
                    ok = WriteRaw(file, data) && ok;
                    if (i + 1 < repeat)
                        Sleep(60);
                }
            }
            io.unlock();
        }
        writePending = false;
        return ok;
    }

    bool AapClient::WriteRaw(HANDLE file, aap::Bytes const& data)
    {
        DWORD written = 0;
        return WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr)
            && written == data.size();
    }

    // ───────────────────────── 미디어 제어 ─────────────────────────

    winrt::fire_and_forget MediaControl::Pause()
    {
        try
        {
            if (!manager)
                manager = co_await GlobalSystemMediaTransportControlsSessionManager::RequestAsync();

            auto sessions = manager.GetSessions();
            for (uint32_t i = 0; i < sessions.Size(); i++)
            {
                auto session = sessions.GetAt(i);
                auto info = session.GetPlaybackInfo();
                if (!info || info.PlaybackStatus() != GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing)
                    continue;

                std::wstring id{ session.SourceAppUserModelId() };
                if (co_await session.TryPauseAsync())
                    pausedByUs.insert(id);
            }
        }
        catch (...)
        {
        }
    }

    winrt::fire_and_forget MediaControl::Resume()
    {
        // 다시 재생할 목록은 한 번만 쓴다.
        auto targets = std::exchange(pausedByUs, {});
        try
        {
            if (!manager)
                manager = co_await GlobalSystemMediaTransportControlsSessionManager::RequestAsync();

            auto sessions = manager.GetSessions();
            for (uint32_t i = 0; i < sessions.Size(); i++)
            {
                auto session = sessions.GetAt(i);
                if (!targets.contains(std::wstring{ session.SourceAppUserModelId() }))
                    continue;

                auto info = session.GetPlaybackInfo();
                if (info && info.PlaybackStatus() == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Paused)
                    co_await session.TryPlayAsync();
            }
        }
        catch (...)
        {
        }
    }

    // ───────────────────────── 연결 확인 ─────────────────────────

    winrt::Windows::Foundation::IAsyncOperation<bool> IsAirPodsConnectedAsync()
    {
        try
        {
            auto selector = BluetoothDevice::GetDeviceSelectorFromConnectionStatus(BluetoothConnectionStatus::Connected);
            auto devices = co_await DeviceInformation::FindAllAsync(selector);
            for (uint32_t i = 0; i < devices.Size(); i++)
            {
                std::wstring name{ devices.GetAt(i).Name() };
                std::transform(name.begin(), name.end(), name.begin(),
                    [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
                if (name.find(L"airpods") != std::wstring::npos
                    || name.find(L"beats") != std::wstring::npos
                    || name.find(L"에어팟") != std::wstring::npos)
                    co_return true;
            }
        }
        catch (...)
        {
        }
        co_return false;
    }
}
