#include <afferoryta/binding/InputSource.hpp>

#include <array>
#include <charconv>

#include "binding/TextUtil.hpp"

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {

constexpr std::array<std::string_view, static_cast<usize>(MouseAxis::Count)> kMouseAxisNames = {
    "DeltaX", "DeltaY", "Delta", "WheelX", "WheelY", "Wheel", "RawDeltaX", "RawDeltaY", "RawDelta"};

// Sandbox ActionMap 의 패드 이름 (마이그레이션)
struct LegacyPad {
    std::string_view name;
    GamepadButton button;
};
constexpr LegacyPad kLegacyPad[] = {
    {"A", GamepadButton::South},          {"B", GamepadButton::East},          {"X", GamepadButton::West},
    {"Y", GamepadButton::North},          {"LB", GamepadButton::LeftShoulder}, {"RB", GamepadButton::RightShoulder},
    {"Back", GamepadButton::Back},        {"LS", GamepadButton::LeftStick},    {"RS", GamepadButton::RightStick},
    {"Up", GamepadButton::DpadUp},        {"Down", GamepadButton::DpadDown},   {"Left", GamepadButton::DpadLeft},
    {"Right", GamepadButton::DpadRight},
};

} // namespace

u8 InputSource::dimension() const noexcept {
    if (kind == SourceKind::GamepadStick) {
        return 2;
    }
    if (kind == SourceKind::MouseAxis) {
        const auto a = asMouseAxis();
        return (a == MouseAxis::Delta || a == MouseAxis::Wheel || a == MouseAxis::RawDelta) ? 2 : 1;
    }
    return 1;
}

DeviceGroup InputSource::group() const noexcept {
    switch (kind) {
    case SourceKind::Key:
    case SourceKind::MouseButton:
    case SourceKind::MouseAxis:
        return DeviceGroup::KeyboardMouse;
    case SourceKind::GamepadButton:
    case SourceKind::GamepadAxis:
    case SourceKind::GamepadStick:
        return DeviceGroup::Gamepad;
    default:
        return DeviceGroup::None;
    }
}

std::string_view mouseAxisName(MouseAxis a) noexcept {
    const auto i = static_cast<usize>(a);
    return i < kMouseAxisNames.size() ? kMouseAxisNames[i] : std::string_view{"Unknown"};
}

std::string sourceName(InputSource s) {
    const auto padPrefix = [&]() {
        return s.slot == kAnySlot ? std::string("Pad.") : "Pad" + std::to_string(s.slot + 1) + ".";
    };
    switch (s.kind) {
    case SourceKind::Key:
        return std::string(keyName(s.asKey()));
    case SourceKind::MouseButton:
        return "Mouse." + std::string(mouseButtonName(s.asMouseButton()));
    case SourceKind::MouseAxis:
        return "Mouse." + std::string(mouseAxisName(s.asMouseAxis()));
    case SourceKind::GamepadButton:
        return padPrefix() + std::string(gamepadButtonName(s.asPadButton()));
    case SourceKind::GamepadAxis:
        return padPrefix() + std::string(gamepadAxisName(s.asPadAxis()));
    case SourceKind::GamepadStick:
        return padPrefix() + (s.asPadStick() == GamepadStick::Left ? "LeftStick" : "RightStick");
    case SourceKind::None:
        break;
    }
    return "None";
}

Result<InputSource> parseSource(std::string_view text) {
    text = detail::trim(text);
    if (text.empty()) {
        return makeError(ErrorCode::ParseError, "empty input source");
    }
    if (text.starts_with("Mouse.")) {
        const std::string_view rest = text.substr(6);
        if (auto b = mouseButtonFromName(rest)) {
            return InputSource::mouse(*b);
        }
        for (usize i = 0; i < kMouseAxisNames.size(); ++i) {
            if (kMouseAxisNames[i] == rest) {
                return InputSource::mouseAxis(static_cast<MouseAxis>(i));
            }
        }
        return makeError(ErrorCode::ParseError, "unknown mouse source", std::string(text));
    }
    if (text.starts_with("Mouse") && text.size() > 5) { // Sandbox: "MouseLeft"
        if (auto b = mouseButtonFromName(text.substr(5))) {
            return InputSource::mouse(*b);
        }
    }
    if (text.starts_with("Pad")) {
        const auto dot = text.find('.');
        if (dot == std::string_view::npos) {
            return makeError(ErrorCode::ParseError, "gamepad source needs 'Pad.<name>'", std::string(text));
        }
        u8 slot = kAnySlot;
        const std::string_view num = text.substr(3, dot - 3);
        if (!num.empty()) {
            unsigned n = 0;
            const auto r = std::from_chars(num.data(), num.data() + num.size(), n);
            if (r.ec != std::errc{} || r.ptr != num.data() + num.size() || n == 0 || n > kMaxGamepads) {
                return makeError(ErrorCode::ParseError, "bad gamepad number (1..8)", std::string(text));
            }
            slot = static_cast<u8>(n - 1);
        }
        const std::string_view rest = text.substr(dot + 1);
        if (rest == "LeftStick") {
            return InputSource::padStick(GamepadStick::Left, slot);
        }
        if (rest == "RightStick") {
            return InputSource::padStick(GamepadStick::Right, slot);
        }
        if (auto b = gamepadButtonFromName(rest)) {
            return InputSource::pad(*b, slot);
        }
        if (auto a = gamepadAxisFromName(rest)) {
            return InputSource::padAxis(*a, slot);
        }
        for (const LegacyPad& lp : kLegacyPad) {
            if (lp.name == rest) {
                return InputSource::pad(lp.button, slot);
            }
        }
        return makeError(ErrorCode::ParseError, "unknown gamepad source", std::string(text));
    }
    if (text.starts_with("Key.")) {
        text.remove_prefix(4);
    }
    if (auto k = keyFromName(text)) {
        return InputSource::key(*k);
    }
    return makeError(ErrorCode::ParseError, "unknown input source", std::string(text));
}

} // namespace afferoryta
