#include <afferoryta/keyboard/Key.hpp>

#include <array>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {

// clang-format off
constexpr std::array<std::string_view, kKeyCount> kKeyNames = {
    "Unknown",
    "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W",
    "X", "Y", "Z",
    "Digit0", "Digit1", "Digit2", "Digit3", "Digit4", "Digit5", "Digit6", "Digit7", "Digit8", "Digit9",
    "Enter", "Escape", "Backspace", "Tab", "Space", "Minus", "Equal", "LeftBracket", "RightBracket", "Backslash",
    "Semicolon", "Apostrophe", "Grave", "Comma", "Period", "Slash", "CapsLock", "NonUsBackslash",
    "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12", "F13", "F14", "F15", "F16", "F17", "F18",
    "F19", "F20", "F21", "F22", "F23", "F24",
    "PrintScreen", "ScrollLock", "Pause", "Insert", "Home", "PageUp", "Delete", "End", "PageDown",
    "Right", "Left", "Down", "Up",
    "NumLock", "KpDivide", "KpMultiply", "KpSubtract", "KpAdd", "KpEnter", "Kp1", "Kp2", "Kp3", "Kp4", "Kp5", "Kp6",
    "Kp7", "Kp8", "Kp9", "Kp0", "KpDecimal", "KpEqual",
    "LeftCtrl", "LeftShift", "LeftAlt", "LeftSuper", "RightCtrl", "RightShift", "RightAlt", "RightSuper", "Menu",
    "Lang1", "Lang2",
    "Lang3", "Lang4", "Lang5", "IntlRo", "IntlYen", "Convert", "NonConvert", "KanaMode", "KpComma",
    "VolumeMute", "VolumeUp", "VolumeDown", "MediaPlayPause", "MediaStop", "MediaNext", "MediaPrevious",
    "BrowserBack", "BrowserForward",
};
// clang-format on

static_assert(kKeyNames.back() == "BrowserForward", "key name table out of sync with enum Key");

} // namespace

std::string_view keyName(Key key) noexcept {
    const auto i = static_cast<usize>(key);
    return i < kKeyCount ? kKeyNames[i] : kKeyNames[0];
}

std::optional<Key> keyFromName(std::string_view name) noexcept {
    for (usize i = 1; i < kKeyCount; ++i) {
        if (kKeyNames[i] == name) {
            return static_cast<Key>(i);
        }
    }
    return std::nullopt;
}

} // namespace afferoryta
