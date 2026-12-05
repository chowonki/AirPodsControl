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

        bool CanControl() const { return controlConnected && support != NoiseSupport::None; }
    };

    inline std::wstring PercentText(std::optional<int> value)
    {
        return value ? std::to_wstring(*value) + L"%" : L"–";
    }
}
