#include <afferoryta/virtual_device/VirtualDevice.hpp>

#include <algorithm>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

VirtualDevice::VirtualDevice(InputSystem& system, DeviceType type, std::string name, CapabilitySet caps) : m_system(&system) {
    DeviceInfo info;
    info.type = type;
    info.name = std::move(name);
    info.backend = "virtual";
    info.isVirtual = true;
    info.capabilities = caps;
    m_id = system.connectDevice(std::move(info));
}

VirtualDevice::~VirtualDevice() { disconnect(); }

void VirtualDevice::disconnect(Timestamp t) {
    if (m_id.valid()) {
        m_system->disconnectDevice(m_id, t);
        m_id = DeviceId{};
    }
}

u64 VirtualDevice::inject(InputEvent e) {
    if (!m_id.valid()) {
        return 0;
    }
    e.device = m_id;
    if (!e.window.valid()) {
        e.window = m_window;
    }
    e.flags = static_cast<u8>(e.flags | kFlagSynthetic);
    return m_system->post(e);
}

// --- Keyboard ---

VirtualKeyboard::VirtualKeyboard(InputSystem& system, std::string name)
    : VirtualDevice(system, DeviceType::Keyboard, std::move(name), CapabilitySet{Capability::Keyboard, Capability::TextInput}) {}

// 사라질 때 눌린 키를 뗀다 (장치 해제 이벤트보다 먼저)
VirtualKeyboard::~VirtualKeyboard() { releaseAll(); }

void VirtualKeyboard::press(Key k, Timestamp t) {
    const usize i = static_cast<usize>(k);
    if (k == Key::Unknown || i >= kKeyCount) {
        return;
    }
    const bool wasDown = m_down.test(i);
    m_down.set(i);
    m_mods = Modifiers{static_cast<u8>(m_mods.bits | modifierBitOf(k))};
    inject(makeKeyEvent(true, k, stamp(t), m_mods, wasDown, m_window));
}

void VirtualKeyboard::release(Key k, Timestamp t) {
    const usize i = static_cast<usize>(k);
    if (k == Key::Unknown || i >= kKeyCount || !m_down.test(i)) {
        return;
    }
    m_down.reset(i);
    // 같은 수정자의 다른 쪽 키 (LeftShift · RightShift) 가 아직 눌려 있으면 비트를 남긴다
    u8 mods = 0;
    for (usize j = 1; j < kKeyCount; ++j) {
        if (m_down.test(j)) {
            mods = static_cast<u8>(mods | modifierBitOf(static_cast<Key>(j)));
        }
    }
    m_mods = Modifiers{mods};
    inject(makeKeyEvent(false, k, stamp(t), m_mods, false, m_window));
}

void VirtualKeyboard::repeat(Key k, Timestamp t) {
    if (m_down.test(static_cast<usize>(k))) {
        inject(makeKeyEvent(true, k, stamp(t), m_mods, true, m_window));
    }
}

void VirtualKeyboard::tap(Key k, Timestamp t, Duration hold) {
    const Timestamp t0 = stamp(t);
    press(k, t0);
    release(k, t0 + static_cast<Timestamp>(std::max<Duration>(hold, 0)));
}

void VirtualKeyboard::chord(Modifiers mods, Key k, Timestamp t) {
    Timestamp tt = stamp(t);
    const Key order[] = {Key::LeftCtrl, Key::LeftShift, Key::LeftAlt, Key::LeftSuper};
    const u8 bits[] = {kModCtrl.bits, kModShift.bits, kModAlt.bits, kModSuper.bits};
    for (usize i = 0; i < 4; ++i) {
        if (mods.bits & bits[i]) {
            press(order[i], tt++);
        }
    }
    press(k, tt++);
    release(k, tt++);
    for (usize i = 4; i-- > 0;) {
        if (mods.bits & bits[i]) {
            release(order[i], tt++);
        }
    }
}

void VirtualKeyboard::typeText(std::string_view utf8, Timestamp t) {
    if (!m_id.valid()) {
        return;
    }
    splitTextEvents(EventType::TextInput, utf8, stamp(t), m_window, [&](const InputEvent& e) { inject(e); });
}

void VirtualKeyboard::compositionStart(Timestamp t) {
    InputEvent e;
    e.type = EventType::CompositionStart;
    e.timestamp = stamp(t);
    e.payload.text.cursor = -1;
    inject(e);
}

void VirtualKeyboard::compositionUpdate(std::string_view utf8, i16 cursor, Timestamp t) {
    splitTextEvents(EventType::CompositionUpdate, utf8, stamp(t), m_window, [&](const InputEvent& e) { inject(e); }, cursor);
}

void VirtualKeyboard::compositionCommit(std::string_view utf8, Timestamp t) {
    splitTextEvents(EventType::CompositionCommit, utf8, stamp(t), m_window, [&](const InputEvent& e) { inject(e); });
}

void VirtualKeyboard::compositionCancel(Timestamp t) {
    InputEvent e;
    e.type = EventType::CompositionCancel;
    e.timestamp = stamp(t);
    e.payload.text.cursor = -1;
    inject(e);
}

void VirtualKeyboard::releaseAll(Timestamp t) {
    const Timestamp tt = stamp(t);
    for (usize i = 1; i < kKeyCount; ++i) {
        if (m_down.test(i)) {
            release(static_cast<Key>(i), tt);
        }
    }
}

// --- Mouse ---

VirtualMouse::VirtualMouse(InputSystem& system, std::string name)
    : VirtualDevice(system, DeviceType::Mouse, std::move(name),
                    CapabilitySet{Capability::MouseAbsolute, Capability::MouseRaw, Capability::MouseHighResWheel,
                                  Capability::MouseHorizontalWheel}) {}

void VirtualMouse::moveTo(Vec2 position, Timestamp t) {
    const Vec2 d = position - m_pos;
    m_pos = position;
    inject(makeMouseMove(m_pos, d, stamp(t), m_window));
}

void VirtualMouse::moveBy(Vec2 delta, Timestamp t) {
    const Timestamp tt = stamp(t);
    m_pos += delta;
    inject(makeMouseMove(m_pos, delta, tt, m_window));
    inject(makeMouseRaw(delta, tt));
}

void VirtualMouse::rawMotion(Vec2 delta, Timestamp t) { inject(makeMouseRaw(delta, stamp(t))); }

void VirtualMouse::press(MouseButton b, Timestamp t) {
    m_buttons = static_cast<u8>(m_buttons | (1u << static_cast<u32>(b)));
    inject(makeMouseButton(true, b, m_pos, stamp(t), 1, m_window));
}

void VirtualMouse::release(MouseButton b, Timestamp t) {
    m_buttons = static_cast<u8>(m_buttons & ~(1u << static_cast<u32>(b)));
    inject(makeMouseButton(false, b, m_pos, stamp(t), 1, m_window));
}

// 사라질 때 눌린 버튼을 뗀다 (장치 해제 이벤트보다 먼저 — 눌린 채 고정되지 않게)
VirtualMouse::~VirtualMouse() {
    for (u32 i = 0; i < kMouseButtonCount; ++i) {
        if (m_buttons & (1u << i)) {
            release(static_cast<MouseButton>(i));
        }
    }
}

void VirtualMouse::click(MouseButton b, Timestamp t, u8 clicks) {
    const Timestamp tt = stamp(t);
    inject(makeMouseButton(true, b, m_pos, tt, clicks, m_window));
    inject(makeMouseButton(false, b, m_pos, tt + 1, clicks, m_window));
}

void VirtualMouse::scroll(Vec2 delta, Timestamp t) { inject(makeWheel(delta, m_pos, stamp(t), m_window)); }

// --- Gamepad ---

VirtualGamepad::VirtualGamepad(InputSystem& system, std::string name, GamepadKind kind)
    : VirtualDevice(system, DeviceType::Gamepad, std::move(name), CapabilitySet{Capability::Gamepad, Capability::GamepadBattery}) {
    (void)kind;
}

u8 VirtualGamepad::slot() const noexcept { return m_system->gamepadSlotOf(m_id); }

void VirtualGamepad::press(GamepadButton b, Timestamp t) {
    if (slot() != 0xFF) {
        inject(makeGamepadButton(true, slot(), b, stamp(t)));
    }
}

void VirtualGamepad::release(GamepadButton b, Timestamp t) {
    if (slot() != 0xFF) {
        inject(makeGamepadButton(false, slot(), b, stamp(t)));
    }
}

void VirtualGamepad::tap(GamepadButton b, Timestamp t, Duration hold) {
    const Timestamp t0 = stamp(t);
    press(b, t0);
    release(b, t0 + static_cast<Timestamp>(std::max<Duration>(hold, 0)));
}

void VirtualGamepad::setAxis(GamepadAxis a, f32 value, Timestamp t) {
    if (slot() != 0xFF) {
        inject(makeGamepadAxis(slot(), a, value, stamp(t)));
    }
}

void VirtualGamepad::setStick(GamepadStick s, Vec2 value, Timestamp t) {
    const Timestamp tt = stamp(t);
    if (s == GamepadStick::Left) {
        setAxis(GamepadAxis::LeftX, value.x, tt);
        setAxis(GamepadAxis::LeftY, value.y, tt);
    } else {
        setAxis(GamepadAxis::RightX, value.x, tt);
        setAxis(GamepadAxis::RightY, value.y, tt);
    }
}

void VirtualGamepad::setTriggers(f32 left, f32 right, Timestamp t) {
    const Timestamp tt = stamp(t);
    setAxis(GamepadAxis::LeftTrigger, left, tt);
    setAxis(GamepadAxis::RightTrigger, right, tt);
}

void VirtualGamepad::setBattery(BatteryStatus status, Timestamp t) {
    if (slot() == 0xFF) {
        return;
    }
    InputEvent e;
    e.type = EventType::GamepadBattery;
    e.timestamp = stamp(t);
    e.payload.gamepadBattery.slot = slot();
    e.payload.gamepadBattery.level = status.level;
    e.payload.gamepadBattery.charging = status.charging;
    inject(e);
}

// --- Touch ---

VirtualTouch::VirtualTouch(InputSystem& system, std::string name)
    : VirtualDevice(system, DeviceType::Touchscreen, std::move(name), CapabilitySet{Capability::Touch, Capability::TouchPressure}) {}

void VirtualTouch::begin(u64 id, Vec2 p, f32 pressure, Timestamp t) {
    inject(makeTouch(EventType::TouchBegin, id, p, stamp(t), pressure, m_window));
}
void VirtualTouch::move(u64 id, Vec2 p, f32 pressure, Timestamp t) {
    inject(makeTouch(EventType::TouchMove, id, p, stamp(t), pressure, m_window));
}
void VirtualTouch::end(u64 id, Vec2 p, Timestamp t) { inject(makeTouch(EventType::TouchEnd, id, p, stamp(t), 0.f, m_window)); }
void VirtualTouch::cancel(u64 id, Vec2 p, Timestamp t) {
    inject(makeTouch(EventType::TouchCancel, id, p, stamp(t), 0.f, m_window));
}

// --- Pen ---

VirtualPen::VirtualPen(InputSystem& system, std::string name)
    : VirtualDevice(system, DeviceType::Pen, std::move(name),
                    CapabilitySet{Capability::Pen, Capability::PenPressure, Capability::PenTilt, Capability::PenRotation,
                                  Capability::PenEraser, Capability::PenHover}) {}

void VirtualPen::enter(const PenSample& s, Timestamp t) { inject(makePen(EventType::PenEnter, s, stamp(t), m_window)); }
void VirtualPen::move(const PenSample& s, Timestamp t) { inject(makePen(EventType::PenMove, s, stamp(t), m_window)); }
void VirtualPen::down(const PenSample& s, Timestamp t) { inject(makePen(EventType::PenDown, s, stamp(t), m_window)); }
void VirtualPen::up(const PenSample& s, Timestamp t) { inject(makePen(EventType::PenUp, s, stamp(t), m_window)); }
void VirtualPen::leave(Timestamp t) { inject(makePen(EventType::PenLeave, PenSample{}, stamp(t), m_window)); }

} // namespace afferoryta
