#include <afferoryta/core/Capability.hpp>

#include <array>
#include <string>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

std::string_view capabilityName(Capability c) noexcept {
    static constexpr std::array<std::string_view, static_cast<usize>(Capability::Count)> kNames = {
        "Keyboard",          "KeyboardLayout",   "TextInput",          "ImeComposition",
        "ImeCandidateWindow", "MouseAbsolute",   "MouseRaw",           "MouseHighResWheel",
        "MouseHorizontalWheel", "CursorHide",    "CursorConfine",      "CursorLock",
        "MultiMouse",        "Gamepad",          "GamepadHotPlug",     "GamepadRumble",
        "GamepadTriggerRumble", "GamepadBattery", "GamepadLight",      "GamepadMotion",
        "Touch",             "TouchPressure",    "Pen",                "PenPressure",
        "PenTilt",           "PenRotation",      "PenEraser",          "PenHover",
        "DeviceEnumeration",
    };
    const auto i = static_cast<usize>(c);
    return i < kNames.size() ? kNames[i] : std::string_view{"Unknown"};
}

Status requireCapability(CapabilitySet available, Capability c, std::string_view what) {
    if (available.has(c)) {
        return {};
    }
    return makeError(ErrorCode::Unsupported, std::string(what) + ": capability " + std::string(capabilityName(c)) +
                                                 " is not supported by this backend/device");
}

} // namespace afferoryta
