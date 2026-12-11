#include <afferoryta/action/InputMask.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {

constexpr u8 kAllAxes = static_cast<u8>((1u << kGamepadAxisCount) - 1u);

template <class F>
void eachSlot(u8 slot, F&& f) {
    if (slot == kAnySlot) {
        for (u8 i = 0; i < kMaxGamepads; ++i) {
            f(i);
        }
    } else if (slot < kMaxGamepads) {
        f(slot);
    }
}

} // namespace

void InputMask::add(InputSource s) noexcept {
    switch (s.kind) {
    case SourceKind::Key:
        if (s.asKey() != Key::Unknown && static_cast<usize>(s.code) < kKeyCount) {
            keys.set(s.code);
        }
        break;
    case SourceKind::MouseButton:
        mouseButtons = static_cast<u8>(mouseButtons | (1u << s.code));
        break;
    case SourceKind::MouseAxis:
        switch (s.asMouseAxis()) {
        case MouseAxis::WheelX:
        case MouseAxis::WheelY:
        case MouseAxis::Wheel:
            mouseWheel = true;
            break;
        default:
            mouseMotion = true;
            break;
        }
        break;
    case SourceKind::GamepadButton:
        eachSlot(s.slot, [&](u8 i) { padButtons[i] |= 1u << s.code; });
        break;
    case SourceKind::GamepadAxis:
        eachSlot(s.slot, [&](u8 i) { padAxes[i] = static_cast<u8>(padAxes[i] | (1u << s.code)); });
        break;
    case SourceKind::GamepadStick: {
        const u8 bits = s.asPadStick() == GamepadStick::Left
                            ? static_cast<u8>((1u << static_cast<u32>(GamepadAxis::LeftX)) | (1u << static_cast<u32>(GamepadAxis::LeftY)))
                            : static_cast<u8>((1u << static_cast<u32>(GamepadAxis::RightX)) | (1u << static_cast<u32>(GamepadAxis::RightY)));
        eachSlot(s.slot, [&](u8 i) { padAxes[i] = static_cast<u8>(padAxes[i] | bits); });
        break;
    }
    case SourceKind::None:
        break;
    }
}

void InputMask::add(const Binding& b) noexcept {
    for (u8 i = 0; i < b.count; ++i) {
        add(b.sources[i]);
    }
}

void InputMask::addCategories(DeviceCategoryMask categories) noexcept {
    if (categories & categoryBit(DeviceCategory::Keyboard)) {
        keys.set();
    }
    if (categories & categoryBit(DeviceCategory::Mouse)) {
        mouseButtons = 0xFF;
        mouseMotion = true;
        mouseWheel = true;
    }
    if (categories & categoryBit(DeviceCategory::Gamepad)) {
        padButtons.fill(0xFFFFFFFFu);
        padAxes.fill(kAllAxes);
    }
    if (categories & categoryBit(DeviceCategory::Touch)) {
        touch = true;
    }
    if (categories & categoryBit(DeviceCategory::Pen)) {
        pen = true;
    }
}

void InputMask::merge(const InputMask& o) noexcept {
    keys |= o.keys;
    mouseButtons = static_cast<u8>(mouseButtons | o.mouseButtons);
    mouseMotion = mouseMotion || o.mouseMotion;
    mouseWheel = mouseWheel || o.mouseWheel;
    touch = touch || o.touch;
    pen = pen || o.pen;
    for (usize i = 0; i < kMaxGamepads; ++i) {
        padButtons[i] |= o.padButtons[i];
        padAxes[i] = static_cast<u8>(padAxes[i] | o.padAxes[i]);
    }
}

bool InputMask::empty() const noexcept {
    if (keys.any() || mouseButtons != 0 || mouseMotion || mouseWheel || touch || pen) {
        return false;
    }
    for (usize i = 0; i < kMaxGamepads; ++i) {
        if (padButtons[i] != 0 || padAxes[i] != 0) {
            return false;
        }
    }
    return true;
}

bool InputMask::covers(InputSource s) const noexcept {
    InputMask one;
    one.add(s);
    if ((one.keys & ~keys).any()) {
        return false;
    }
    if ((one.mouseButtons & ~mouseButtons) != 0 || (one.mouseMotion && !mouseMotion) || (one.mouseWheel && !mouseWheel)) {
        return false;
    }
    for (usize i = 0; i < kMaxGamepads; ++i) {
        if ((one.padButtons[i] & ~padButtons[i]) != 0 || (one.padAxes[i] & ~padAxes[i]) != 0) {
            return false;
        }
    }
    return s.kind != SourceKind::None;
}

void InputMask::applyTo(InputSnapshot& s) const noexcept {
    if (keys.any()) {
        s.keyboard.clearKeys(keys);
    }
    if (mouseButtons != 0) {
        s.mouse.clearButtons(mouseButtons);
    }
    if (mouseMotion) {
        s.mouse.clearMotion();
    }
    if (mouseWheel) {
        s.mouse.clearWheel();
    }
    for (usize i = 0; i < kMaxGamepads; ++i) {
        GamepadState& g = s.gamepads[i];
        if (padButtons[i] != 0) {
            g.buttons &= ~padButtons[i];
            g.pressed &= ~padButtons[i];
            g.released &= ~padButtons[i];
        }
        if (padAxes[i] != 0) {
            for (usize a = 0; a < kGamepadAxisCount; ++a) {
                if ((padAxes[i] >> a) & 1u) {
                    g.axes[a] = 0.f;
                }
            }
        }
    }
    if (touch) {
        s.touch.clear();
    }
    if (pen) {
        s.pen = PenState{};
    }
}

} // namespace afferoryta
