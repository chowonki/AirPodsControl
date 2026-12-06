// Core.h 단위 테스트. 표준 C++만 쓰므로 어느 OS에서나 돌릴 수 있다.
//   clang++ -std=c++20 -I ../src core_tests.cpp -o core_tests && ./core_tests
//   cl /std:c++20 /utf-8 /EHsc /I ..\src core_tests.cpp && core_tests.exe
#include "Core.h"
#include <cstdio>

using namespace apc;

static int failures = 0;
static int checks = 0;

#define CHECK(condition) \
    do { \
        checks++; \
        if (!(condition)) { failures++; std::printf("실패 %s:%d  %s\n", __FILE__, __LINE__, #condition); } \
    } while (0)

// 07 19 01 | 모델 0E20 | 상태 | 배터리 | 충전+케이스 | 뚜껑 | 색 | 나머지
static std::vector<uint8_t> Packet(uint8_t status, uint8_t batteries, uint8_t flags, uint8_t lid = 0x00)
{
    std::vector<uint8_t> d(27, 0);
    d[0] = 0x07; d[1] = 0x19; d[2] = 0x01;
    d[3] = 0x0E; d[4] = 0x20;
    d[5] = status; d[6] = batteries; d[7] = flags; d[8] = lid;
    return d;
}

static EarAction Feed(EarLogic& logic, int worn, int times = 2)
{
    auto last = EarAction::None;
    for (int i = 0; i < times; i++)
        last = logic.Update(worn);
    return last;
}

static void ProximityTests()
{
    // 왼쪽이 보냄(0x20), 왼쪽 착용(0x02). 배터리 하위=왼쪽 8, 상위=오른쪽 6. 충전: 오른쪽(0x2), 케이스 5.
    {
        auto p = Packet(0x22, 0x68, 0x25);
        auto s = ParseProximity(p.data(), p.size());
        CHECK(s.has_value());
        CHECK(s->modelId == 0x0E20);
        CHECK(s->left == 80);
        CHECK(s->right == 60);
        CHECK(s->pcase == 50);
        CHECK(s->leftInEar && !s->rightInEar);
        CHECK(!s->leftCharging && s->rightCharging);
        CHECK(s->lidOpen);
        CHECK(s->WornCount() == 1);
    }
    // 같은 실제 상태를 오른쪽 유닛이 보낸 경우: 좌우 필드가 모두 뒤바뀌어 온다.
    {
        auto p = Packet(0x08, 0x86, 0x15);
        auto s = ParseProximity(p.data(), p.size());
        CHECK(s.has_value());
        CHECK(s->left == 80);
        CHECK(s->right == 60);
        CHECK(s->leftInEar && !s->rightInEar);
        CHECK(!s->leftCharging && s->rightCharging);
    }
    // 값 없음(0xF)
    {
        auto p = Packet(0x20, 0xFA, 0x0F, 0x08);
        auto s = ParseProximity(p.data(), p.size());
        CHECK(s.has_value());
        CHECK(s->left == 100);
        CHECK(!s->right.has_value());
        CHECK(!s->pcase.has_value());
        CHECK(!s->lidOpen);
        CHECK(s->LowestPod() == 100);
    }
    // 다른 종류의 광고는 거른다.
    {
        std::vector<uint8_t> other{ 0x10, 0x05, 0x01, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
        std::vector<uint8_t> tooShort{ 0x07, 0x19, 0x01 };
        CHECK(!ParseProximity(other.data(), other.size()));
        CHECK(!ParseProximity(tooShort.data(), tooShort.size()));
        CHECK(!ParseProximity(nullptr, 0));
    }
}

static void ModelTests()
{
    CHECK(ResolveModel(0x2720).name == L"AirPods Pro 3");
    CHECK(ResolveModel(0x2720).noise == NoiseSupport::Adaptive);
    CHECK(ResolveModel(0x0A20).headphones);
    CHECK(ResolveModel(0x0220).noise == NoiseSupport::None);
    CHECK(ResolveModel(0xAB12).name == L"Apple 이어폰 (0xAB12)");
    CHECK(ResolveModel(0xAB12).noise == NoiseSupport::Adaptive);
}

static void AapTests()
{
    CHECK((aap::SetNoiseMode(NoiseMode::Transparency)
        == aap::Bytes{ 0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x0D, 0x03, 0x00, 0x00, 0x00 }));

    aap::Bytes anc{ 0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x0D, 0x02, 0x00, 0x00, 0x00 };
    aap::Bytes otherSetting{ 0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x28, 0x01, 0x00, 0x00, 0x00 };
    aap::Bytes outOfRange{ 0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x0D, 0x09, 0x00, 0x00, 0x00 };
    CHECK(aap::ParseNoiseMode(anc.data(), anc.size()) == NoiseMode::NoiseCancellation);
    CHECK(aap::ParseNoiseMode(otherSetting.data(), otherSetting.size()) == NoiseMode::Unknown);
    CHECK(aap::ParseNoiseMode(outOfRange.data(), outOfRange.size()) == NoiseMode::Unknown);

    aap::Bytes battery{
        0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x03,
        0x02, 0x01, 99, 0x02, 0x01,   // 오른쪽 99%, 충전 안 함
        0x04, 0x01, 96, 0x01, 0x01,   // 왼쪽 96%, 충전 중
        0x08, 0x01, 0, 0x04, 0x01,    // 케이스 연결 끊김 → 값 없음
    };
    auto b = aap::ParseBattery(battery.data(), battery.size());
    CHECK(b.has_value());
    CHECK(b->left == 96);
    CHECK(b->right == 99);
    CHECK(!b->pcase.has_value());
    CHECK(b->leftCharging && !b->rightCharging);

    aap::Bytes sentinel{ 0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x01, 0x04, 0x01, 0xFF, 0x02, 0x01 };
    auto unknown = aap::ParseBattery(sentinel.data(), sentinel.size());
    CHECK(unknown.has_value() && !unknown->left.has_value());

    // 배터리 프레임이 아닌 것, 잘린 프레임
    CHECK(!aap::ParseBattery(anc.data(), anc.size()));
    aap::Bytes truncated{ 0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x02, 0x04, 0x01 };
    CHECK(!aap::ParseBattery(truncated.data(), truncated.size()));
}

static void EarTests()
{
    {   // 빼면 멈추고, 다시 끼면 이어서 재생
        EarLogic logic;
        Feed(logic, 2);
        CHECK(Feed(logic, 1) == EarAction::Pause);
        CHECK(Feed(logic, 2) == EarAction::Resume);
    }
    {   // 한 번 튄 값은 무시
        EarLogic logic;
        Feed(logic, 2);
        CHECK(logic.Update(1) == EarAction::None);
        CHECK(logic.Update(2) == EarAction::None);
        CHECK(logic.Update(1) == EarAction::None);
        CHECK(logic.Update(2) == EarAction::None);
    }
    {   // 모두 다시 낄 때까지는 재생하지 않음
        EarLogic logic;
        Feed(logic, 2);
        CHECK(Feed(logic, 0) == EarAction::Pause);
        CHECK(Feed(logic, 1) == EarAction::None);
        CHECK(Feed(logic, 2) == EarAction::Resume);
    }
    {   // 처음 끼는 것은 "다시 재생"이 아님
        EarLogic logic;
        Feed(logic, 0);
        CHECK(Feed(logic, 2) == EarAction::None);
    }
    {   // Reset 뒤에는 처음부터 다시 판단
        EarLogic logic;
        Feed(logic, 2);
        Feed(logic, 1);
        logic.Reset();
        CHECK(Feed(logic, 2) == EarAction::None);
    }
}

static void TestSettings()
{
    using namespace apc;
    // 마이크: 04 00 04 00 09 00 01 [0 자동 | 1 오른쪽 | 2 왼쪽] 00 00 00
    const aap::Bytes micLeft = { 0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x01, 0x02, 0x00, 0x00, 0x00 };
    CHECK(aap::SetMicSide(MicSide::Left) == micLeft);
    CHECK(aap::SetMicSide(MicSide::Auto)[7] == 0x00);
    CHECK(aap::SetMicSide(MicSide::Right)[7] == 0x01);

    // 두 번 탭: 값1이 오른쪽, 값2가 왼쪽
    auto tap = aap::SetDoubleTap(TapAction::Siri, TapAction::NextTrack);
    CHECK(tap.size() == 11 && tap[6] == aap::SubDoubleTap);
    CHECK(tap[7] == 0x03 && tap[8] == 0x01);

    // 노이즈 모드 패킷은 전과 같아야 한다.
    const aap::Bytes anc = { 0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x0D, 0x02, 0x00, 0x00, 0x00 };
    CHECK(aap::SetNoiseMode(NoiseMode::NoiseCancellation) == anc);

    auto parsed = aap::ParseSetting(micLeft.data(), micLeft.size());
    CHECK(parsed && parsed->id == 0x01 && parsed->data[0] == 0x02 && parsed->data[1] == 0x00);
    // 짧게 온 알림은 모자란 값을 0으로 둔다.
    const uint8_t shortFrame[] = { 0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x0C, 0x02 };
    auto shortParsed = aap::ParseSetting(shortFrame, sizeof(shortFrame));
    CHECK(shortParsed && shortParsed->id == 0x0C && shortParsed->data[0] == 0x02 && shortParsed->data[3] == 0x00);
    // 배터리 알림은 설정이 아니다.
    const uint8_t battery[] = { 0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x01, 0x02, 0x01, 0x50, 0x02, 0x01 };
    CHECK(!aap::ParseSetting(battery, sizeof(battery)));

    CHECK(ResolveModel(0x0F20).doubleTap);
    CHECK(!ResolveModel(0x1420).doubleTap);
}

static void TestShownCells()
{
    using namespace apc;
    PodsState s;
    s.leftInEar = true;
    s.lidOpen = false;
    // 한쪽만 끼고 뚜껑을 닫으면 그 유닛만
    auto shown = ShownCells(s);
    CHECK(shown.left && !shown.right && !shown.pcase);
    // 양쪽 다 끼면 양쪽, 케이스는 숨김
    s.rightInEar = true;
    shown = ShownCells(s);
    CHECK(shown.left && shown.right && !shown.pcase);
    // 뚜껑이 열려 있으면 전부
    s.lidOpen = true;
    shown = ShownCells(s);
    CHECK(shown.left && shown.right && shown.pcase);
    // 아무것도 안 끼면 뚜껑이 닫혀 있어도 전부
    s = {};
    shown = ShownCells(s);
    CHECK(shown.left && shown.right && shown.pcase);
}

static void TestExtraSettings()
{
    using namespace apc;
    // 식별자가 겹치지 않아야 하고, 직접 다루는 설정(마이크·두 번 탭·노이즈 모드)과도 겹치면 안 된다.
    auto const& specs = ExtraSettings();
    for (size_t i = 0; i < specs.size(); i++)
    {
        CHECK(specs[i].id != aap::SubMicSide && specs[i].id != aap::SubDoubleTap && specs[i].id != aap::SubNoiseMode);
        CHECK(specs[i].choices.size() >= 2);
        for (size_t j = i + 1; j < specs.size(); j++)
            CHECK(specs[i].id != specs[j].id);
    }

    const SettingSpec* awareness = nullptr;
    const SettingSpec* endCall = nullptr;
    for (auto const& spec : specs)
    {
        if (spec.id == 0x28) awareness = &spec;
        if (spec.id == 0x24) endCall = &spec;
    }
    CHECK(awareness && endCall);

    const uint8_t on[] = { 0x01, 0, 0, 0 }, off[] = { 0x02, 0, 0, 0 }, odd[] = { 0x07, 0, 0, 0 };
    CHECK(MatchChoice(*awareness, on) == 0);
    CHECK(MatchChoice(*awareness, off) == 1);
    CHECK(MatchChoice(*awareness, odd) == -1);

    // 통화 종료는 세 바이트를 모두 비교한다.
    const uint8_t single[] = { 0x21, 0x22, 0x03, 0 }, twice[] = { 0x21, 0x23, 0x02, 0 }, mixed[] = { 0x21, 0x22, 0x02, 0 };
    CHECK(MatchChoice(*endCall, single) == 0);
    CHECK(MatchChoice(*endCall, twice) == 1);
    CHECK(MatchChoice(*endCall, mixed) == -1);

    const aap::Bytes packet = { 0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x24, 0x21, 0x23, 0x02, 0x00 };
    CHECK(aap::SetSetting(0x24, 0x21, 0x23, 0x02) == packet);
}

static void TestDevicePath()
{
    using namespace apc;
    const std::wstring path = L"\\\\?\\BTHENUM#{74ec2172-0bad-4d01-8f77-997b2be0722a}_VID&0001004c_PID&200f#8&230cedbd&0&1C0EC2E05C7D_C00000000#{9eec98bb-3c54-45d4-a843-7900c4635e08}";
    CHECK(aap::ModelFromDevicePath(path) == 0x0F20);
    CHECK(aap::ModelFromDevicePath(L"x_vid&0001004c_pid&2014#y") == 0x1420);
    CHECK(aap::ModelFromDevicePath(L"no product id here") == 0);
    CHECK(aap::ModelFromDevicePath(L"PID&20") == 0);
    CHECK(aap::ModelFromDevicePath(L"PID&20zz#") == 0);

    // 알림 요청은 값만 다른 두 가지
    const aap::Bytes ef = { 0x04, 0x00, 0x04, 0x00, 0x0F, 0x00, 0xFF, 0xFF, 0xEF, 0xFF };
    CHECK(aap::RequestNotifications(0xEF) == ef);
    CHECK(aap::RequestNotifications()[8] == 0xFF);
}

int main()
{
    TestSettings();
    TestShownCells();
    TestExtraSettings();
    TestDevicePath();
    ProximityTests();
    ModelTests();
    AapTests();
    EarTests();
    std::printf("%d개 검사, 실패 %d개\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
