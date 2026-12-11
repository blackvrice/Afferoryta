#include <afferoryta/gamepad/Gamepad.hpp>
#include <afferoryta/gamepad/GamepadProcessing.hpp>

#include <algorithm>
#include <cmath>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {

constexpr std::string_view kButtonNames[kGamepadButtonCount] = {
    "South", "East", "West", "North", "LeftShoulder", "RightShoulder", "Back", "Start", "Guide", "LeftStick",
    "RightStick", "DpadUp", "DpadDown", "DpadLeft", "DpadRight", "Misc1", "Paddle1", "Paddle2", "Paddle3", "Paddle4",
    "Touchpad"};
constexpr std::string_view kAxisNames[kGamepadAxisCount] = {"LeftX", "LeftY", "RightX", "RightY", "LeftTrigger",
                                                            "RightTrigger"};

} // namespace

std::string_view gamepadButtonName(GamepadButton b) noexcept {
    const auto i = static_cast<usize>(b);
    return i < kGamepadButtonCount ? kButtonNames[i] : std::string_view{"Unknown"};
}

std::optional<GamepadButton> gamepadButtonFromName(std::string_view name) noexcept {
    for (usize i = 0; i < kGamepadButtonCount; ++i) {
        if (kButtonNames[i] == name) {
            return static_cast<GamepadButton>(i);
        }
    }
    return std::nullopt;
}

std::string_view gamepadAxisName(GamepadAxis a) noexcept {
    const auto i = static_cast<usize>(a);
    return i < kGamepadAxisCount ? kAxisNames[i] : std::string_view{"Unknown"};
}

std::optional<GamepadAxis> gamepadAxisFromName(std::string_view name) noexcept {
    for (usize i = 0; i < kGamepadAxisCount; ++i) {
        if (kAxisNames[i] == name) {
            return static_cast<GamepadAxis>(i);
        }
    }
    return std::nullopt;
}

std::string_view gamepadKindName(GamepadKind k) noexcept {
    switch (k) {
    case GamepadKind::Xbox:
        return "Xbox";
    case GamepadKind::PlayStation:
        return "PlayStation";
    case GamepadKind::NintendoSwitch:
        return "NintendoSwitch";
    case GamepadKind::Generic:
        return "Generic";
    case GamepadKind::Joystick:
        return "Joystick";
    case GamepadKind::SteeringWheel:
        return "SteeringWheel";
    case GamepadKind::FlightStick:
        return "FlightStick";
    case GamepadKind::Virtual:
        return "Virtual";
    default:
        return "Unknown";
    }
}

std::string_view gamepadButtonLabel(GamepadKind kind, GamepadButton b) noexcept {
    switch (kind) {
    case GamepadKind::PlayStation:
        switch (b) {
        case GamepadButton::South:
            return "Cross";
        case GamepadButton::East:
            return "Circle";
        case GamepadButton::West:
            return "Square";
        case GamepadButton::North:
            return "Triangle";
        case GamepadButton::LeftShoulder:
            return "L1";
        case GamepadButton::RightShoulder:
            return "R1";
        case GamepadButton::Back:
            return "Share";
        case GamepadButton::Start:
            return "Options";
        case GamepadButton::Guide:
            return "PS";
        case GamepadButton::LeftStick:
            return "L3";
        case GamepadButton::RightStick:
            return "R3";
        default:
            break;
        }
        break;
    case GamepadKind::NintendoSwitch:
        switch (b) {
        case GamepadButton::South:
            return "B";
        case GamepadButton::East:
            return "A";
        case GamepadButton::West:
            return "Y";
        case GamepadButton::North:
            return "X";
        case GamepadButton::LeftShoulder:
            return "L";
        case GamepadButton::RightShoulder:
            return "R";
        case GamepadButton::Back:
            return "-";
        case GamepadButton::Start:
            return "+";
        case GamepadButton::Guide:
            return "Home";
        case GamepadButton::Misc1:
            return "Capture";
        default:
            break;
        }
        break;
    default: // Xbox · 일반
        switch (b) {
        case GamepadButton::South:
            return "A";
        case GamepadButton::East:
            return "B";
        case GamepadButton::West:
            return "X";
        case GamepadButton::North:
            return "Y";
        case GamepadButton::LeftShoulder:
            return "LB";
        case GamepadButton::RightShoulder:
            return "RB";
        case GamepadButton::Back:
            return "View";
        case GamepadButton::Start:
            return "Menu";
        case GamepadButton::Guide:
            return "Xbox";
        case GamepadButton::LeftStick:
            return "LS";
        case GamepadButton::RightStick:
            return "RS";
        case GamepadButton::Misc1:
            return "Share";
        default:
            break;
        }
        break;
    }
    return gamepadButtonName(b);
}

GamepadKind gamepadKindFromVendor(u16 vendorId) noexcept {
    switch (vendorId) {
    case 0x045E:
        return GamepadKind::Xbox;
    case 0x054C:
        return GamepadKind::PlayStation;
    case 0x057E:
        return GamepadKind::NintendoSwitch;
    default:
        return GamepadKind::Generic;
    }
}

void GamepadState::applyButton(GamepadButton b, bool isDown, Timestamp t) noexcept {
    const auto i = static_cast<u32>(b);
    if (i >= kGamepadButtonCount) {
        return;
    }
    const u32 bit = 1u << i;
    if (isDown) {
        if ((buttons & bit) == 0) {
            buttons |= bit;
            pressed |= bit;
            pressTime[i] = t;
        }
    } else if ((buttons & bit) != 0) {
        buttons &= ~bit;
        released |= bit;
    }
}

void GamepadState::applyAxis(GamepadAxis a, f32 value) noexcept {
    const auto i = static_cast<usize>(a);
    if (i >= kGamepadAxisCount || !std::isfinite(value)) {
        return;
    }
    const bool trigger = a == GamepadAxis::LeftTrigger || a == GamepadAxis::RightTrigger;
    axes[i] = std::clamp(value, trigger ? 0.f : -1.f, 1.f);
}

void GamepadState::releaseAll() noexcept {
    released |= buttons;
    buttons = 0;
    axes = {};
}

// --- 처리 -------------------------------------------------------------------

f32 normalizeAxis(i32 raw, i32 minValue, i32 maxValue) noexcept {
    if (maxValue <= minValue) {
        return 0.f;
    }
    const f64 center = (static_cast<f64>(minValue) + static_cast<f64>(maxValue)) * 0.5;
    const f64 half = (static_cast<f64>(maxValue) - static_cast<f64>(minValue)) * 0.5;
    const f64 v = (static_cast<f64>(raw) - center) / half;
    return static_cast<f32>(std::clamp(v, -1.0, 1.0));
}

f32 normalizeTrigger(i32 raw, i32 minValue, i32 maxValue) noexcept {
    if (maxValue <= minValue) {
        return 0.f;
    }
    const f64 v = (static_cast<f64>(raw) - minValue) / (static_cast<f64>(maxValue) - minValue);
    return static_cast<f32>(std::clamp(v, 0.0, 1.0));
}

namespace {
f32 rescale(f32 magnitude, f32 inner, f32 outer) noexcept {
    if (magnitude <= inner) {
        return 0.f;
    }
    if (outer <= inner) {
        return 1.f;
    }
    return std::clamp((magnitude - inner) / (outer - inner), 0.f, 1.f);
}
} // namespace

f32 applyDeadZone(f32 value, const DeadZone& dz) noexcept {
    if (dz.mode == DeadZoneMode::None) {
        return value;
    }
    const f32 m = std::fabs(value);
    if (dz.mode == DeadZoneMode::Radial || dz.mode == DeadZoneMode::Axial) {
        return m < dz.inner ? 0.f : std::copysign(std::min(m, 1.f), value);
    }
    return std::copysign(rescale(m, dz.inner, dz.outer), value);
}

Vec2 applyDeadZone(Vec2 value, const DeadZone& dz) noexcept {
    switch (dz.mode) {
    case DeadZoneMode::None:
        return value;
    case DeadZoneMode::Axial:
        return {applyDeadZone(value.x, DeadZone{dz.inner, dz.outer, DeadZoneMode::ScaledRadial}),
                applyDeadZone(value.y, DeadZone{dz.inner, dz.outer, DeadZoneMode::ScaledRadial})};
    case DeadZoneMode::Radial: {
        const f32 m = value.length();
        return m < dz.inner ? Vec2{} : clampLength(value);
    }
    case DeadZoneMode::ScaledRadial: {
        const f32 m = value.length();
        if (m <= dz.inner || m <= 0.f) {
            return {};
        }
        const f32 scaled = rescale(m, dz.inner, dz.outer);
        return value * (scaled / m);
    }
    }
    return value;
}

f32 applyResponseCurve(f32 value, const ResponseCurve& curve) noexcept {
    const f32 m = std::min(std::fabs(value), 1.f);
    f32 out = m;
    switch (curve.type) {
    case CurveType::Linear:
        break;
    case CurveType::Quadratic:
        out = m * m;
        break;
    case CurveType::Cubic:
        out = m * m * m;
        break;
    case CurveType::Power:
        out = curve.exponent > 0.f ? std::pow(m, curve.exponent) : m;
        break;
    case CurveType::SCurve:
        out = m * m * (3.f - 2.f * m);
        break;
    }
    return std::copysign(out, value);
}

Vec2 applyResponseCurve(Vec2 value, const ResponseCurve& curve) noexcept {
    const f32 m = value.length();
    if (m <= 0.f) {
        return {};
    }
    const f32 shaped = applyResponseCurve(std::min(m, 1.f), curve);
    return value * (shaped / m);
}

Vec2 clampLength(Vec2 value, f32 maxLength) noexcept {
    const f32 m = value.length();
    if (m <= maxLength || m <= 0.f) {
        return value;
    }
    return value * (maxLength / m);
}

} // namespace afferoryta
