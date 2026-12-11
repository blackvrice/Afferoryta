#include <afferoryta/event/InputEvent.hpp>

#include <array>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

std::string_view eventTypeName(EventType t) noexcept {
    static constexpr std::array<std::string_view, static_cast<usize>(EventType::Count)> kNames = {
        "None",
        "KeyDown",
        "KeyUp",
        "MouseMove",
        "MouseRawMotion",
        "MouseButtonDown",
        "MouseButtonUp",
        "MouseWheel",
        "MouseEnter",
        "MouseLeave",
        "GamepadButtonDown",
        "GamepadButtonUp",
        "GamepadAxis",
        "GamepadBattery",
        "TouchBegin",
        "TouchMove",
        "TouchEnd",
        "TouchCancel",
        "PenEnter",
        "PenMove",
        "PenDown",
        "PenUp",
        "PenLeave",
        "TextInput",
        "CompositionStart",
        "CompositionUpdate",
        "CompositionCommit",
        "CompositionCancel",
        "DeviceConnected",
        "DeviceDisconnected",
        "FocusGained",
        "FocusLost",
        "WindowResized",
        "TickBoundary",
        "Custom",
    };
    static_assert(kNames.back() == "Custom", "event name table out of sync");
    const auto i = static_cast<usize>(t);
    return i < kNames.size() ? kNames[i] : std::string_view{"Unknown"};
}

DeviceCategoryMask eventCategory(EventType t) noexcept {
    switch (t) {
    case EventType::KeyDown:
    case EventType::KeyUp:
        return categoryBit(DeviceCategory::Keyboard);
    case EventType::MouseMove:
    case EventType::MouseRawMotion:
    case EventType::MouseButtonDown:
    case EventType::MouseButtonUp:
    case EventType::MouseWheel:
    case EventType::MouseEnter:
    case EventType::MouseLeave:
        return categoryBit(DeviceCategory::Mouse);
    case EventType::GamepadButtonDown:
    case EventType::GamepadButtonUp:
    case EventType::GamepadAxis:
    case EventType::GamepadBattery:
        return categoryBit(DeviceCategory::Gamepad);
    case EventType::TouchBegin:
    case EventType::TouchMove:
    case EventType::TouchEnd:
    case EventType::TouchCancel:
        return categoryBit(DeviceCategory::Touch);
    case EventType::PenEnter:
    case EventType::PenMove:
    case EventType::PenDown:
    case EventType::PenUp:
    case EventType::PenLeave:
        return categoryBit(DeviceCategory::Pen);
    case EventType::TextInput:
    case EventType::CompositionStart:
    case EventType::CompositionUpdate:
    case EventType::CompositionCommit:
    case EventType::CompositionCancel:
        return categoryBit(DeviceCategory::Keyboard);
    default:
        return 0;
    }
}

bool isLossyEvent(EventType t) noexcept {
    switch (t) {
    case EventType::MouseMove:
    case EventType::MouseRawMotion:
    case EventType::GamepadAxis:
    case EventType::TouchMove:
    case EventType::PenMove:
    case EventType::GamepadBattery:
        return true;
    default:
        return false;
    }
}

bool isTextEvent(EventType t) noexcept {
    return t == EventType::TextInput || t == EventType::CompositionStart || t == EventType::CompositionUpdate ||
           t == EventType::CompositionCommit || t == EventType::CompositionCancel;
}

InputEvent makeKeyEvent(bool down, Key key, Timestamp t, Modifiers mods, bool repeat, WindowId window, DeviceId device) {
    InputEvent e;
    e.type = down ? EventType::KeyDown : EventType::KeyUp;
    e.timestamp = t;
    e.window = window;
    e.device = device;
    e.flags = repeat && down ? kFlagRepeat : u8{0};
    e.payload.key = KeyPayload{key, mods.bits, 0, 0, 0, 0};
    return e;
}

InputEvent makeMouseMove(Vec2 position, Vec2 delta, Timestamp t, WindowId window, DeviceId device) {
    InputEvent e;
    e.type = EventType::MouseMove;
    e.timestamp = t;
    e.window = window;
    e.device = device;
    e.payload.mouseMove = MouseMovePayload{position, delta};
    return e;
}

InputEvent makeMouseRaw(Vec2 delta, Timestamp t, DeviceId device) {
    InputEvent e;
    e.type = EventType::MouseRawMotion;
    e.timestamp = t;
    e.device = device;
    e.payload.mouseRaw = MouseRawPayload{delta};
    return e;
}

InputEvent makeMouseButton(bool down, MouseButton b, Vec2 position, Timestamp t, u8 clicks, WindowId window,
                           DeviceId device) {
    InputEvent e;
    e.type = down ? EventType::MouseButtonDown : EventType::MouseButtonUp;
    e.timestamp = t;
    e.window = window;
    e.device = device;
    e.payload.mouseButton = MouseButtonPayload{b, clicks, {0, 0}, position};
    return e;
}

InputEvent makeWheel(Vec2 delta, Vec2 position, Timestamp t, WindowId window, DeviceId device) {
    InputEvent e;
    e.type = EventType::MouseWheel;
    e.timestamp = t;
    e.window = window;
    e.device = device;
    e.payload.wheel = WheelPayload{delta, position};
    return e;
}

InputEvent makeGamepadButton(bool down, u8 slot, GamepadButton b, Timestamp t, DeviceId device) {
    InputEvent e;
    e.type = down ? EventType::GamepadButtonDown : EventType::GamepadButtonUp;
    e.timestamp = t;
    e.device = device;
    e.payload.gamepadButton = GamepadButtonPayload{slot, b};
    return e;
}

InputEvent makeGamepadAxis(u8 slot, GamepadAxis a, f32 value, Timestamp t, DeviceId device) {
    InputEvent e;
    e.type = EventType::GamepadAxis;
    e.timestamp = t;
    e.device = device;
    e.payload.gamepadAxis = GamepadAxisPayload{slot, a, {0, 0}, value};
    return e;
}

InputEvent makeTouch(EventType phase, u64 touchId, Vec2 position, Timestamp t, f32 pressure, WindowId window,
                     DeviceId device) {
    InputEvent e;
    e.type = phase;
    e.timestamp = t;
    e.window = window;
    e.device = device;
    e.payload.touch = TouchPayload{touchId, position, pressure, {}};
    return e;
}

InputEvent makePen(EventType type, const PenSample& s, Timestamp t, WindowId window, DeviceId device) {
    InputEvent e;
    e.type = type;
    e.timestamp = t;
    e.window = window;
    e.device = device;
    e.payload.pen = PenPayload{s};
    return e;
}

InputEvent makeFocus(bool gained, WindowId window, Timestamp t) {
    InputEvent e;
    e.type = gained ? EventType::FocusGained : EventType::FocusLost;
    e.timestamp = t;
    e.window = window;
    return e;
}

InputEvent makeDeviceEvent(bool connected, DeviceId device, DeviceType type, Timestamp t, u8 gamepadSlot,
                           GamepadKind kind) {
    InputEvent e;
    e.type = connected ? EventType::DeviceConnected : EventType::DeviceDisconnected;
    e.timestamp = t;
    e.device = device;
    e.payload.device = DevicePayload{type, gamepadSlot, kind, 0, 0, 0};
    return e;
}

} // namespace afferoryta
