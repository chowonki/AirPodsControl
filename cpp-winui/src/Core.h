#pragma once
// 윈도우 API를 쓰지 않는 순수 로직: 광고 해석, 모델 표, AAP 패킷, 착용 판단.
// 표준 C++만 쓰므로 어느 OS에서나 테스트할 수 있다(tests/core_tests.cpp).
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace apc
{
    // ── AirPods가 BLE 광고로 알려 주는 현재 상태 ──
    struct PodsState
    {
        uint16_t modelId{};
        std::optional<int> left, right, pcase;
        bool leftCharging{}, rightCharging{}, caseCharging{};
        bool leftInEar{}, rightInEar{};
        bool lidOpen{};

        int WornCount() const { return (leftInEar ? 1 : 0) + (rightInEar ? 1 : 0); }

        // 둘 중 낮은 쪽 배터리(트레이 아이콘에 쓰는 값)
        std::optional<int> LowestPod() const
        {
            if (left && right) return std::min(*left, *right);
            return left ? left : right;
        }
    };

    // 배터리 칸 중 무엇을 보여 줄지.
    struct Shown
    {
        bool left{ true }, right{ true }, pcase{ true };
    };

    // 귀에 꽂은 채로 케이스 뚜껑을 닫으면 케이스와 케이스 안 유닛의 값은 더 갱신되지 않으므로,
    // 착용한 유닛만 보여 준다. 아무것도 착용하지 않았거나 뚜껑이 열려 있으면 모두 보여 준다.
    inline Shown ShownCells(PodsState const& s)
    {
        if (s.lidOpen || s.WornCount() == 0)
            return {};
        return { s.leftInEar, s.rightInEar, false };
    }

    inline constexpr uint16_t AppleCompanyId = 0x004C;

    // Apple "Proximity Pairing" 광고(제조사 0x004C, 종류 0x07) 해석.
    //   [0] 0x07   [1] 남은 길이(0x19)   [2] 접두   [3..4] 모델 ID   [5] 상태
    //   [6] 양쪽 배터리(4비트씩)   [7] 충전 플래그(상위) + 케이스 배터리(하위)   [8] 뚜껑   [9] 색
    // 상태의 0x20 비트가 꺼져 있으면 오른쪽 유닛이 보낸 것이라 좌우 값이 뒤바뀌어 있다.
    inline std::optional<PodsState> ParseProximity(const uint8_t* data, size_t length)
    {
        // 0x19 길이가 아닌 것은 페어링 모드 등 다른 배치라 읽지 않는다.
        if (!data || length < 10 || data[0] != 0x07 || data[1] != 0x19)
            return std::nullopt;

        // 배터리는 0~10 단계(10% 단위)로 오고, 0xF는 "값 없음"이다.
        auto percent = [](int nibble) -> std::optional<int>
        {
            if (nibble <= 10) return nibble * 10;
            return std::nullopt;
        };

        const uint8_t status = data[5];
        const int low = data[6] & 0x0F;
        const int high = data[6] >> 4;
        const int charge = data[7] >> 4;
        const bool leftPrimary = (status & 0x20) != 0;

        PodsState s;
        s.modelId = static_cast<uint16_t>((data[3] << 8) | data[4]);
        s.left = percent(leftPrimary ? low : high);
        s.right = percent(leftPrimary ? high : low);
        s.pcase = percent(data[7] & 0x0F);
        s.leftCharging = (charge & (leftPrimary ? 0x1 : 0x2)) != 0;
        s.rightCharging = (charge & (leftPrimary ? 0x2 : 0x1)) != 0;
        s.caseCharging = (charge & 0x4) != 0;
        s.leftInEar = (status & (leftPrimary ? 0x02 : 0x08)) != 0;
        s.rightInEar = (status & (leftPrimary ? 0x08 : 0x02)) != 0;
        s.lidOpen = (data[8] & 0x08) == 0;
        return s;
    }

    // ── 모델 표 ──
    enum class NoiseSupport { None, Basic, Adaptive };

    struct DeviceModel
    {
        std::wstring name;
        bool headphones{};
        NoiseSupport noise{ NoiseSupport::None };
        bool doubleTap{};   // 두 번 탭으로 조작하는 모델(1·2세대)
    };

    inline DeviceModel ResolveModel(uint16_t modelId)
    {
        using enum NoiseSupport;
        switch (modelId)
        {
        case 0x0220: return { L"AirPods", false, None, true };
        case 0x0F20: return { L"AirPods 2세대", false, None, true };
        case 0x1320: return { L"AirPods 3세대", false, None };
        case 0x1920: return { L"AirPods 4", false, None };
        case 0x1B20: return { L"AirPods 4 (ANC)", false, Adaptive };
        case 0x0E20: return { L"AirPods Pro", false, Basic };
        case 0x1420: return { L"AirPods Pro 2", false, Adaptive };
        case 0x2420: return { L"AirPods Pro 2 (USB-C)", false, Adaptive };
        case 0x2720: return { L"AirPods Pro 3", false, Adaptive };
        case 0x0A20: return { L"AirPods Max", true, Basic };
        case 0x1F20: return { L"AirPods Max (USB-C)", true, Basic };

        case 0x0320: return { L"Powerbeats3", false, None };
        case 0x0520: return { L"BeatsX", false, None };
        case 0x0D20: return { L"Powerbeats", false, None };
        case 0x1020: return { L"Beats Flex", false, None };
        case 0x0B20: return { L"Powerbeats Pro", false, None };
        case 0x1D20: return { L"Powerbeats Pro 2", false, Basic };
        case 0x1120: return { L"Beats Studio Buds", false, Basic };
        case 0x1220: return { L"Beats Fit Pro", false, Basic };
        case 0x1620: return { L"Beats Studio Buds +", false, Basic };
        case 0x2620: return { L"Beats Solo Buds", false, None };
        case 0x0620: return { L"Beats Solo3", true, None };
        case 0x0920: return { L"Beats Studio3", true, Basic };
        case 0x0C20: return { L"Beats Solo Pro", true, Basic };
        case 0x1720: return { L"Beats Studio Pro", true, Basic };
        case 0x2520: return { L"Beats Solo 4", true, None };
        }

        // 모르는 모델(새 제품)은 기능을 막지 않도록 모든 노이즈 모드를 허용한다.
        static const wchar_t digits[] = L"0123456789ABCDEF";
        std::wstring name = L"Apple 이어폰 (0x";
        for (int shift = 12; shift >= 0; shift -= 4)
            name += digits[(modelId >> shift) & 0xF];
        name += L")";
        return { name, false, Adaptive };
    }

    // ── AAP 제어 채널(L2CAP PSM 0x1001) 패킷 ──
    // 모든 명령은 04 00 04 00 [명령] 00 [하위] ... 꼴이다.
    enum class NoiseMode : uint8_t
    {
        Unknown = 0,
        Off = 1,
        NoiseCancellation = 2,
        Transparency = 3,
        Adaptive = 4,
    };

    // 통화에 쓸 마이크 쪽. 값은 공개 분석 자료(LibrePods 문서)로 확인된 것이다.
    enum class MicSide : uint8_t
    {
        Auto = 0,
        Right = 1,
        Left = 2,
    };

    // 두 번 탭 동작(1·2세대).
    // 식별자 0x04는 공개된 패킷 예시("Button Mode - Siri" = 09 00 04 01, AAP-Protocol-Defintion)에서 가져왔고,
    // AirPods 2세대에서 사용자가 실제로 눌러 보고 정상 동작을 확인했다(2026-12-06).
    // 2세대는 이 설정의 현재 값을 알려 주지 않아서 앱이 마지막으로 보낸 값을 기억해 보여 준다.
    enum class TapAction : uint8_t
    {
        Off = 0,
        Siri = 1,
        PlayPause = 2,
        NextTrack = 3,
        PreviousTrack = 4,
    };

    // 제어 채널로 받은 정확한(1% 단위) 배터리
    struct AapBattery
    {
        std::optional<int> left, right, pcase;
        bool leftCharging{}, rightCharging{}, caseCharging{};
    };

    namespace aap
    {
        using Bytes = std::vector<uint8_t>;

        inline Bytes Handshake()
        {
            return { 0x00, 0x00, 0x04, 0x00, 0x01, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
        }

        // 적응형 등 확장 기능을 켠다.
        inline Bytes EnableFeatures()
        {
            return { 0x04, 0x00, 0x04, 0x00, 0x4D, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
        }

        // 배터리·착용·설정 변경 알림을 요청한다.
        // MagicAAP 드라이버를 만든 쪽(MagicPodsCore)은 값 0xEF로 한 번, 0xFF로 한 번 차례로 보낸다.
        inline Bytes RequestNotifications(uint8_t filter = 0xFF)
        {
            return { 0x04, 0x00, 0x04, 0x00, 0x0F, 0x00, 0xFF, 0xFF, filter, 0xFF };
        }

        // 장치 경로에 들어 있는 제품 ID(…VID&0001004c_PID&200f…)에서 광고의 모델 ID를 얻는다.
        // 제품 ID 0x200F는 광고에서 바이트 순서가 뒤집힌 0x0F20으로 나온다. 못 찾으면 0.
        inline uint16_t ModelFromDevicePath(std::wstring const& path)
        {
            for (size_t i = 0; i + 8 <= path.size(); i++)
            {
                auto lower = [&](size_t k) { wchar_t c = path[i + k]; return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c; };
                if (lower(0) != L'p' || lower(1) != L'i' || lower(2) != L'd' || path[i + 3] != L'&')
                    continue;

                unsigned value = 0;
                for (size_t k = 4; k < 8; k++)
                {
                    wchar_t c = lower(k);
                    unsigned digit = c >= L'0' && c <= L'9' ? c - L'0' : c >= L'a' && c <= L'f' ? c - L'a' + 10 : 16;
                    if (digit > 15)
                        return 0;
                    value = value * 16 + digit;
                }
                return static_cast<uint16_t>(((value & 0xFF) << 8) | (value >> 8));
            }
            return 0;
        }

        inline constexpr uint8_t CmdBattery = 0x04;
        inline constexpr uint8_t CmdSetting = 0x09;
        inline constexpr uint8_t SubNoiseMode = 0x0D;

        inline constexpr uint8_t SubMicSide = 0x01;
        inline constexpr uint8_t SubDoubleTap = 0x04;   // TapAction 설명 참고

        // 설정 명령: 04 00 04 00 09 00 [식별자] [값1] [값2] 00 00
        inline Bytes SetSetting(uint8_t id, uint8_t value1, uint8_t value2 = 0, uint8_t value3 = 0)
        {
            return { 0x04, 0x00, 0x04, 0x00, CmdSetting, 0x00, id, value1, value2, value3, 0x00 };
        }

        inline Bytes SetNoiseMode(NoiseMode mode)
        {
            return SetSetting(SubNoiseMode, static_cast<uint8_t>(mode));
        }

        inline Bytes SetMicSide(MicSide side)
        {
            return SetSetting(SubMicSide, static_cast<uint8_t>(side));
        }

        // 좌우가 따로인 설정은 값1이 오른쪽, 값2가 왼쪽이다(길게 누르기 설정의 배치를 따른 추정).
        inline Bytes SetDoubleTap(TapAction left, TapAction right)
        {
            return SetSetting(SubDoubleTap, static_cast<uint8_t>(right), static_cast<uint8_t>(left));
        }

        inline bool IsFrame(const uint8_t* p, size_t n, uint8_t cmd)
        {
            return p && n >= 7 && p[0] == 0x04 && p[2] == 0x04 && p[4] == cmd;
        }

        // 기기가 알려 준 설정 하나(식별자와 값 4바이트).
        struct Setting
        {
            uint8_t id{};
            uint8_t data[4]{};
        };

        // 설정 알림이 아니면 값이 없다. 짧게 온 경우 모자란 값은 0으로 둔다.
        inline std::optional<Setting> ParseSetting(const uint8_t* p, size_t n)
        {
            if (!IsFrame(p, n, CmdSetting) || n < 8)
                return std::nullopt;
            Setting s;
            s.id = p[6];
            for (size_t i = 0; i < 4 && 7 + i < n; i++)
                s.data[i] = p[7 + i];
            return s;
        }

        // 노이즈 모드 알림이 아니면 Unknown.
        inline NoiseMode ParseNoiseMode(const uint8_t* p, size_t n)
        {
            if (!IsFrame(p, n, CmdSetting) || n < 8 || p[6] != SubNoiseMode)
                return NoiseMode::Unknown;
            return p[7] >= 1 && p[7] <= 4 ? static_cast<NoiseMode>(p[7]) : NoiseMode::Unknown;
        }

        // 배터리 알림: [6] 개수, 이어서 5바이트 묶음(종류, -, 잔량, 상태, -).
        // 묶음 순서는 매번 바뀔 수 있어 종류 바이트로 구분한다.
        inline std::optional<AapBattery> ParseBattery(const uint8_t* p, size_t n)
        {
            if (!IsFrame(p, n, CmdBattery))
                return std::nullopt;

            AapBattery b;
            bool any = false;
            const int count = p[6];
            for (int i = 0; i < count; i++)
            {
                const size_t o = 7 + static_cast<size_t>(i) * 5;
                if (o + 4 >= n)
                    break;

                const uint8_t type = p[o];
                const int level = p[o + 2];
                const uint8_t status = p[o + 3];
                // 100 초과 값이나 상태 3·4(값 없음/연결 끊김)는 잔량이 아니다.
                std::optional<int> value;
                if (level <= 100 && (status == 0x01 || status == 0x02))
                    value = level;
                const bool charging = status == 0x01;

                switch (type)
                {
                case 0x01: // 헤드폰처럼 배터리가 하나인 제품
                case 0x04: b.left = value; b.leftCharging = charging; any = true; break;
                case 0x02: b.right = value; b.rightCharging = charging; any = true; break;
                case 0x08: b.pcase = value; b.caseCharging = charging; any = true; break;
                }
            }
            if (!any)
                return std::nullopt;
            return b;
        }
    }

    // ── 그 밖의 기기 설정 ──
    // 값은 MagicPodsCore(MagicAAP 드라이버를 만든 쪽의 공개 소스)에 있는 것을 따랐다.
    // 모델마다 지원하는 설정이 다른데, 기기는 연결될 때 자기가 가진 설정의 현재 값을 알려 주므로
    // "값을 알려 준 설정만" 화면에 보여 준다. 현재 값을 알려 주지 않는 설정(길게 누르기 동작 등)은 넣지 않았다.
    struct SettingChoice
    {
        const wchar_t* label;
        uint8_t v1{}, v2{}, v3{};
    };

    struct SettingSpec
    {
        uint8_t id;
        const wchar_t* label;
        std::vector<SettingChoice> choices;
        // 값 몇 바이트를 비교해 현재 선택을 찾을지
        int compare{ 1 };
    };

    inline std::vector<SettingSpec> const& ExtraSettings()
    {
        static const std::vector<SettingChoice> onOff = { { L"켬", 0x01 }, { L"끔", 0x02 } };
        static const std::vector<SettingSpec> specs = {
            { 0x28, L"대화 인지", onOff },
            { 0x26, L"개인 맞춤형 음량", onOff },
            { 0x1B, L"한쪽만 착용해도 노이즈 캔슬링", onOff },
            { 0x37, L"큰 소리 줄이기", onOff },
            { 0x35, L"잠들면 재생 멈춤", onOff },
            { 0x3B, L"충전 최적화", onOff },
            { 0x25, L"쓸어서 음량 조절", onOff },
            { 0x23, L"쓸기 인식 간격", { { L"기본", 0x00 }, { L"길게", 0x01 }, { L"가장 길게", 0x02 } } },
            { 0x17, L"누르기 속도", { { L"기본", 0x00 }, { L"느리게", 0x01 }, { L"가장 느리게", 0x02 } } },
            { 0x18, L"길게 누르기 시간", { { L"기본", 0x00 }, { L"짧게", 0x01 }, { L"가장 짧게", 0x02 } } },
            // 통화 종료를 한 번 누르기로 하면 음소거는 두 번 누르기가 되고, 반대도 마찬가지다.
            { 0x24, L"통화 종료", { { L"한 번 누르기", 0x21, 0x22, 0x03 }, { L"두 번 누르기", 0x21, 0x23, 0x02 } }, 3 },
        };
        return specs;
    }

    // 기기가 알려 준 값이 몇 번째 선택인지. 모르는 값이면 -1.
    inline int MatchChoice(SettingSpec const& spec, const uint8_t* data)
    {
        for (size_t i = 0; i < spec.choices.size(); i++)
        {
            auto const& c = spec.choices[i];
            if (data[0] == c.v1 && (spec.compare < 2 || data[1] == c.v2) && (spec.compare < 3 || data[2] == c.v3))
                return static_cast<int>(i);
        }
        return -1;
    }

    // ── 착용 판단 ──
    enum class EarAction { None, Pause, Resume };

    // 착용 개수 변화로 일시정지/다시 재생을 판단한다.
    // 광고는 좌·우 유닛이 번갈아 보내 값이 순간적으로 튈 수 있어, 같은 값이 두 번 연속 와야 받아들인다.
    class EarLogic
    {
    public:
        void Reset()
        {
            stable.reset();
            candidate.reset();
            candidateHits = 0;
            pausedByUs = false;
        }

        EarAction Update(int wornCount)
        {
            if (!stable)
            {
                stable = wornCount;
                return EarAction::None;
            }
            if (wornCount == *stable)
            {
                candidate.reset();
                return EarAction::None;
            }

            if (candidate && *candidate == wornCount)
            {
                candidateHits++;
            }
            else
            {
                candidate = wornCount;
                candidateHits = 1;
            }
            if (candidateHits < 2)
                return EarAction::None;

            const int previous = *stable;
            stable = wornCount;
            candidate.reset();

            if (wornCount < previous)
            {
                if (!pausedByUs)
                {
                    pausedByUs = true;
                    countBeforePause = previous;
                }
                return EarAction::Pause;
            }

            // 뺐던 만큼 다시 꼈을 때만, 그리고 우리가 멈춘 경우에만 다시 재생한다.
            if (pausedByUs && wornCount >= countBeforePause)
            {
                pausedByUs = false;
                return EarAction::Resume;
            }
            return EarAction::None;
        }

    private:
        std::optional<int> stable, candidate;
        int candidateHits{};
        bool pausedByUs{};
        int countBeforePause{};
    };
}
