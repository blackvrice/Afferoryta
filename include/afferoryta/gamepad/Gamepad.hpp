#pragma once
// 게임패드 (Gamepad 모듈): 표준 버튼 · 축 · 상태 · 장치 종류 · Capability.
//
// 표준 배치 (Xbox 배치 기준 — SDL GameController · W3C Standard Gamepad 와 같은 생각). 버튼은 **위치** 이름이다:
//   South = Xbox A · PlayStation Cross · Switch B,  East = B · Circle · A,  West = X · Square · Y,  North = Y · Triangle · X
// → "점프 = South" 바인딩이 제조사와 무관하다. 표시용 라벨은 gamepadButtonLabel(kind, button).
// 축: 스틱 −1..1 (y 위 = 양수), 트리거 0..1. 데드존 · 곡선 적용 전 (원값을 정규화만 한 것) 이 상태에 들어간다 —
// 데드존 · 응답 곡선은 Action 의 프로세서 또는 GamepadProcessing 함수로 적용한다 (한 번만 적용되도록 위치를 정했다).
//
// 지원하지 않는 기능 (진동 · 배터리 · 트리거 진동 · 라이트) 은 capabilities 가 꺼져 있고, 요청하면 Unsupported 다.
// 스레드 안전: 값 타입.

#include <array>
#include <optional>
#include <string_view>

#include <afferoryta/core/Capability.hpp>
#include <afferoryta/core/Geometry.hpp>
#include <afferoryta/core/Ids.hpp>
#include <afferoryta/core/Time.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

inline constexpr usize kMaxGamepads = 8; // 동시에 추적하는 패드 슬롯 (플레이어 1~8)

// ★ 값 고정 (기록 · 프로파일 · C ABI). Sandbox GamepadButton 의 앞부분과 같은 값.
enum class GamepadButton : u8 {
    South = 0,
    East,
    West,
    North,
    LeftShoulder,
    RightShoulder,
    Back,
    Start,
    Guide,
    LeftStick,
    RightStick,
    DpadUp,
    DpadDown,
    DpadLeft,
    DpadRight,
    // --- Afferoryta 0.1 ---
    Misc1,    // Xbox Share · PS 마이크 · Switch 캡처
    Paddle1,  // Elite · DualSense Edge 뒷면 버튼
    Paddle2,
    Paddle3,
    Paddle4,
    Touchpad, // PS 터치패드 클릭
    Count
};
inline constexpr usize kGamepadButtonCount = static_cast<usize>(GamepadButton::Count);

enum class GamepadAxis : u8 { LeftX = 0, LeftY, RightX, RightY, LeftTrigger, RightTrigger, Count };
inline constexpr usize kGamepadAxisCount = static_cast<usize>(GamepadAxis::Count);

// 2D 스틱 (액션 바인딩용 묶음)
enum class GamepadStick : u8 { Left = 0, Right };

enum class GamepadKind : u8 {
    Unknown = 0,
    Xbox,
    PlayStation,
    NintendoSwitch,
    Generic,       // 표준 배치로 매핑된 일반 HID 패드
    Joystick,
    SteeringWheel,
    FlightStick,
    Virtual,
};

[[nodiscard]] std::string_view gamepadButtonName(GamepadButton b) noexcept;   // "South", "DpadUp" …
[[nodiscard]] std::optional<GamepadButton> gamepadButtonFromName(std::string_view name) noexcept;
[[nodiscard]] std::string_view gamepadAxisName(GamepadAxis a) noexcept;       // "LeftX", "RightTrigger" …
[[nodiscard]] std::optional<GamepadAxis> gamepadAxisFromName(std::string_view name) noexcept;
[[nodiscard]] std::string_view gamepadKindName(GamepadKind k) noexcept;
// 제조사 라벨 (Xbox: "A", PlayStation: "Cross", Switch: "B" …)
[[nodiscard]] std::string_view gamepadButtonLabel(GamepadKind kind, GamepadButton b) noexcept;
// VID → 종류 추정 (Microsoft 0x045E → Xbox, Sony 0x054C → PlayStation, Nintendo 0x057E → Switch)
[[nodiscard]] GamepadKind gamepadKindFromVendor(u16 vendorId) noexcept;

enum class BatteryLevel : u8 { Unknown = 0, Empty, Low, Medium, Full, Wired };

struct BatteryStatus {
    BatteryLevel level = BatteryLevel::Unknown;
    bool charging = false;
    friend constexpr bool operator==(BatteryStatus, BatteryStatus) noexcept = default;
};

struct GamepadState {
    bool connected = false;
    DeviceId device;
    GamepadKind kind = GamepadKind::Unknown;
    u8 player = 0;     // 플레이어 번호 1~8 (0 = 미배정)
    u32 buttons = 0;   // 1 << GamepadButton (지금 눌림)
    u32 pressed = 0;   // 이 구간에 새로 눌림
    u32 released = 0;  // 이 구간에 뗌
    std::array<f32, kGamepadAxisCount> axes{};
    std::array<Timestamp, kGamepadButtonCount> pressTime{};
    BatteryStatus battery;
    CapabilitySet capabilities;

    [[nodiscard]] bool down(GamepadButton b) const noexcept { return (buttons >> static_cast<u32>(b)) & 1u; }
    [[nodiscard]] bool wasPressed(GamepadButton b) const noexcept { return (pressed >> static_cast<u32>(b)) & 1u; }
    [[nodiscard]] bool wasReleased(GamepadButton b) const noexcept { return (released >> static_cast<u32>(b)) & 1u; }
    [[nodiscard]] f32 axis(GamepadAxis a) const noexcept { return axes[static_cast<usize>(a)]; }
    [[nodiscard]] Vec2 stick(GamepadStick s) const noexcept {
        return s == GamepadStick::Left ? Vec2{axis(GamepadAxis::LeftX), axis(GamepadAxis::LeftY)}
                                       : Vec2{axis(GamepadAxis::RightX), axis(GamepadAxis::RightY)};
    }

    // --- 변경 (SnapshotBuilder) ---
    void beginInterval() noexcept {
        pressed = 0;
        released = 0;
    }
    void applyButton(GamepadButton b, bool isDown, Timestamp t) noexcept;
    void applyAxis(GamepadAxis a, f32 value) noexcept;
    void releaseAll() noexcept; // 버튼을 떼고 축을 0 으로 (포커스 잃음 · 연결 해제)
};

} // namespace afferoryta
