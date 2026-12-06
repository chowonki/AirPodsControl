#pragma once
#include "Core.h"

namespace apc
{
    // 화면(트레이·상세 창)에 그릴 내용을 한데 모은 값
    struct ViewState
    {
        std::wstring title{ L"AirPods" };
        std::wstring status;
        bool hasData{};
        bool stale{};
        bool headphones{};
        std::optional<int> left, right, pcase;
        bool leftCharging{}, rightCharging{}, caseCharging{};
        bool leftInEar{}, rightInEar{};
        bool driverInstalled{};
        bool controlConnected{};
        NoiseMode mode{ NoiseMode::Unknown };
        NoiseSupport support{ NoiseSupport::Adaptive };
        // 보여 줄 배터리 칸
        bool showLeft{ true }, showRight{ true }, showCase{ true };
        // 기기가 알려 준 설정값(아직 못 받았으면 비어 있다)
        std::optional<uint8_t> micSide, tapLeft, tapRight;
        // 두 번 탭 설정 줄을 보여 줄지(1·2세대)
        bool showTap{};
        // 기기가 알려 준 그 밖의 설정: (식별자, 현재 선택 번호 또는 -1)
        std::vector<std::pair<uint8_t, int>> extras;

        bool CanControl() const { return controlConnected && support != NoiseSupport::None; }
    };

    inline std::wstring PercentText(std::optional<int> value)
    {
        return value ? std::to_wstring(*value) + L"%" : L"–";
    }
}
