#pragma once
// 진동 · 햅틱 (Haptic 모듈).
//
//   HapticController haptics(backend);                     // backend = Platform 모듈 (XInput) 또는 테스트 대역
//   auto r = haptics.play(slot, HapticEffect::rumble(0.8f, 0.3f, milliseconds(200)), now);
//   if (!r) { /* ErrorCode::Unsupported — 이 장치 · 백엔드에 모터가 없다 */ }
//   haptics.update(now);                                   // 프레임마다: 끝난 효과를 멈춘다
//
// 효과 하나 = 좌 (저주파) · 우 (고주파) 모터 세기 + 트리거 모터 세기 (0..1) + 지속 시간 (0 = stop 까지 계속).
// 슬롯마다 효과 하나 (새 효과가 이전 것을 바꾼다). 트리거 모터 (Impulse Trigger) 는 XInput 에 없다 — Windows 백엔드는
// GamepadTriggerRumble 을 켜지 않으므로 트리거 값이 0 이 아닌 효과는 Unsupported 를 돌려준다 (모터 부분만 하지 않는다).
// 적응형 트리거 · HD 햅틱 (DualSense) · 파형 재생은 구현되지 않았다 (docs/ROADMAP.md).
// 스레드 안전: 없음 (갱신 스레드).

#include <array>

#include <afferoryta/core/Capability.hpp>
#include <afferoryta/core/Time.hpp>
#include <afferoryta/gamepad/Gamepad.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct HapticEffect {
    f32 lowFrequency = 0.f;  // 왼쪽 (큰) 모터
    f32 highFrequency = 0.f; // 오른쪽 (작은) 모터
    f32 leftTrigger = 0.f;
    f32 rightTrigger = 0.f;
    Duration duration = 0;   // 0 = stop 까지

    [[nodiscard]] static constexpr HapticEffect rumble(f32 low, f32 high, Duration d) noexcept {
        return {low, high, 0.f, 0.f, d};
    }
    [[nodiscard]] bool usesTriggers() const noexcept { return leftTrigger > 0.f || rightTrigger > 0.f; }
};

// 백엔드 (Platform 모듈 · 가상 장치 · 테스트) 가 구현한다
class HapticBackend {
public:
    virtual ~HapticBackend() = default;
    [[nodiscard]] virtual CapabilitySet hapticCapabilities(u8 slot) const noexcept = 0;
    // 값은 0..1 로 잘라서 넘어온다. 모두 0 = 멈춤
    virtual Status setMotors(u8 slot, const HapticEffect& effect) = 0;
};

class HapticController {
public:
    explicit HapticController(HapticBackend* backend = nullptr) noexcept : m_backend(backend) {}
    void setBackend(HapticBackend* backend) noexcept { m_backend = backend; }

    Status play(u8 slot, const HapticEffect& effect, Timestamp now);
    Status stop(u8 slot);
    void stopAll();
    // 지속 시간이 끝난 효과를 멈춘다
    void update(Timestamp now);
    // 전체 세기 배율 (사용자 설정 "진동 세기", 0 = 끔)
    void setIntensity(f32 scale) noexcept;
    [[nodiscard]] f32 intensity() const noexcept { return m_intensity; }
    [[nodiscard]] bool playing(u8 slot) const noexcept { return slot < kMaxGamepads && m_active[slot].playing; }

private:
    struct Active {
        HapticEffect effect;
        Timestamp endTime = 0;
        bool playing = false;
    };
    HapticBackend* m_backend = nullptr;
    std::array<Active, kMaxGamepads> m_active{};
    f32 m_intensity = 1.f;
};

} // namespace afferoryta
