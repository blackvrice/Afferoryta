#pragma once
// 입력 소스 (Binding 모듈): 바인딩이 가리키는 장치 입력 하나. 8 바이트 POD — 핫 경로에서 문자열 비교가 없다.
//
//   InputSource::key(Key::Space)                 키
//   InputSource::mouse(MouseButton::Left)        마우스 버튼
//   InputSource::mouseAxis(MouseAxis::Delta)     마우스 이동 (2D) · DeltaX · WheelY …
//   InputSource::pad(GamepadButton::South)       아무 패드의 버튼 (slot = kAnySlot)
//   InputSource::pad(GamepadButton::South, 1)    슬롯 1 (두 번째 패드) 만
//   InputSource::padAxis(GamepadAxis::LeftTrigger)
//   InputSource::padStick(GamepadStick::Left)    2D
//
// 텍스트 이름 (프로파일 · UI): "Space", "Mouse.Left", "Mouse.Delta", "Mouse.WheelY", "Pad.South", "Pad2.South",
// "Pad.LeftTrigger", "Pad.LeftStick". 키 이름은 Key.hpp 의 keyName. 숫자 슬롯은 1 부터 (Pad1 = 슬롯 0).
// Sandbox 형식도 읽는다 (마이그레이션): "MouseLeft", "Pad.A", "Pad.LB", "Pad.Up" …

#include <optional>
#include <string>
#include <string_view>

#include <afferoryta/gamepad/Gamepad.hpp>
#include <afferoryta/keyboard/Key.hpp>
#include <afferoryta/mouse/Mouse.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

// ★ 값 고정 (프로파일 · C ABI)
enum class SourceKind : u8 { None = 0, Key, MouseButton, MouseAxis, GamepadButton, GamepadAxis, GamepadStick };
enum class MouseAxis : u8 { DeltaX = 0, DeltaY, Delta, WheelX, WheelY, Wheel, RawDeltaX, RawDeltaY, RawDelta, Count };

inline constexpr u8 kAnySlot = 0xFF;

// 장치 묶음 (키보드+마우스 ↔ 게임패드 자동 전환 감지 · 장치별 프로파일)
enum class DeviceGroup : u8 { None = 0, KeyboardMouse = 1, Gamepad = 2, Mixed = 3 };

struct InputSource {
    SourceKind kind = SourceKind::None;
    u8 slot = kAnySlot; // 게임패드 슬롯
    u16 code = 0;       // Key · MouseButton · MouseAxis · GamepadButton · GamepadAxis · GamepadStick 값

    [[nodiscard]] static constexpr InputSource key(Key k) noexcept { return {SourceKind::Key, kAnySlot, static_cast<u16>(k)}; }
    [[nodiscard]] static constexpr InputSource mouse(MouseButton b) noexcept {
        return {SourceKind::MouseButton, kAnySlot, static_cast<u16>(b)};
    }
    [[nodiscard]] static constexpr InputSource mouseAxis(MouseAxis a) noexcept {
        return {SourceKind::MouseAxis, kAnySlot, static_cast<u16>(a)};
    }
    [[nodiscard]] static constexpr InputSource pad(GamepadButton b, u8 slot = kAnySlot) noexcept {
        return {SourceKind::GamepadButton, slot, static_cast<u16>(b)};
    }
    [[nodiscard]] static constexpr InputSource padAxis(GamepadAxis a, u8 slot = kAnySlot) noexcept {
        return {SourceKind::GamepadAxis, slot, static_cast<u16>(a)};
    }
    [[nodiscard]] static constexpr InputSource padStick(GamepadStick s, u8 slot = kAnySlot) noexcept {
        return {SourceKind::GamepadStick, slot, static_cast<u16>(s)};
    }

    [[nodiscard]] constexpr bool valid() const noexcept { return kind != SourceKind::None; }
    [[nodiscard]] constexpr Key asKey() const noexcept { return static_cast<Key>(code); }
    [[nodiscard]] constexpr MouseButton asMouseButton() const noexcept { return static_cast<MouseButton>(code); }
    [[nodiscard]] constexpr MouseAxis asMouseAxis() const noexcept { return static_cast<MouseAxis>(code); }
    [[nodiscard]] constexpr GamepadButton asPadButton() const noexcept { return static_cast<GamepadButton>(code); }
    [[nodiscard]] constexpr GamepadAxis asPadAxis() const noexcept { return static_cast<GamepadAxis>(code); }
    [[nodiscard]] constexpr GamepadStick asPadStick() const noexcept { return static_cast<GamepadStick>(code); }

    // 1 = 버튼 · 축, 2 = 스틱 · 마우스 Delta/Wheel/RawDelta
    [[nodiscard]] u8 dimension() const noexcept;
    // 누름/뗌이 있는 디지털 입력 (키 · 버튼)
    [[nodiscard]] constexpr bool isButton() const noexcept {
        return kind == SourceKind::Key || kind == SourceKind::MouseButton || kind == SourceKind::GamepadButton;
    }
    [[nodiscard]] DeviceGroup group() const noexcept;

    friend constexpr bool operator==(InputSource, InputSource) noexcept = default;
};

static_assert(sizeof(InputSource) == 4);

[[nodiscard]] std::string_view mouseAxisName(MouseAxis a) noexcept;
[[nodiscard]] std::string sourceName(InputSource s);
[[nodiscard]] Result<InputSource> parseSource(std::string_view text);

} // namespace afferoryta
