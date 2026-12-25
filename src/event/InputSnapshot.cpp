#include <afferoryta/event/InputSnapshot.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

void SnapshotBuilder::beginInterval(u64 index, Timestamp start) noexcept {
    InputSnapshot& s = m_snapshot;
    s.index = index;
    ++s.version;
    s.start = start;
    s.end = start;
    s.keyboard.beginInterval();
    s.mouse.beginInterval();
    for (GamepadState& g : s.gamepads) {
        g.beginInterval();
    }
    s.touch.beginInterval();
    s.pen.beginInterval();
    s.firstSequence = 0;
    s.eventCount = 0;
    s.textEventCount = 0;
    s.overflowed = false;
}

void SnapshotBuilder::releaseAll(Timestamp t) noexcept {
    InputSnapshot& s = m_snapshot;
    s.keyboard.releaseAll(t);
    s.mouse.releaseAll();
    s.mouse.clearMotion();
    for (GamepadState& g : s.gamepads) {
        g.releaseAll();
    }
    s.touch.cancelAll(t);
    s.pen.releaseAll();
}

void SnapshotBuilder::markOverflowed(Timestamp t) noexcept {
    m_snapshot.overflowed = true;
    releaseAll(t);
}

bool SnapshotBuilder::apply(const InputEvent& e) noexcept {
    InputSnapshot& s = m_snapshot;
    if (e.type == EventType::None) {
        return false;
    }
    if (e.sequence != 0) {
        if (e.sequence <= s.lastSequence) {
            return false; // 중복 (이미 적용함)
        }
        s.lastSequence = e.sequence;
        if (s.firstSequence == 0) {
            s.firstSequence = e.sequence;
        }
    }
    if (e.timestamp > s.end) {
        s.end = e.timestamp;
    }
    ++s.eventCount;
    if (e.has(kFlagConsumed)) {
        // 구독자가 소비한 입력: 누름 · 움직임은 적용하지 않는다. 뗌 (Up · End · Cancel) 은 늘 적용 — 눌린 채 고정되지 않게
        switch (e.type) {
        case EventType::KeyDown:
        case EventType::MouseMove:
        case EventType::MouseRawMotion:
        case EventType::MouseButtonDown:
        case EventType::MouseWheel:
        case EventType::GamepadButtonDown:
        case EventType::GamepadAxis:
        case EventType::TouchBegin:
        case EventType::TouchMove:
        case EventType::PenDown:
        case EventType::PenMove:
            return true;
        default:
            break;
        }
    }
    const Timestamp t = e.timestamp;
    const bool padAllowed = s.hasFocus || !m_config.gamepadRequiresFocus;

    switch (e.type) {
    case EventType::KeyDown:
        if (s.hasFocus) {
            s.keyboard.applyDown(e.payload.key.key, e.has(kFlagRepeat), t);
            s.keyboard.setLocks(LockState{e.payload.key.locks});
        }
        break;
    case EventType::KeyUp:
        s.keyboard.applyUp(e.payload.key.key, t);
        break;
    case EventType::MouseMove:
        s.mouse.applyMove(e.window, e.payload.mouseMove.position, e.payload.mouseMove.delta);
        break;
    case EventType::MouseRawMotion:
        if (s.hasFocus) {
            s.mouse.applyRaw(e.payload.mouseRaw.delta);
        }
        break;
    case EventType::MouseButtonDown:
        if (s.hasFocus) {
            s.mouse.applyButton(e.payload.mouseButton.button, true, e.payload.mouseButton.clicks, t);
        }
        break;
    case EventType::MouseButtonUp:
        s.mouse.applyButton(e.payload.mouseButton.button, false, 0, t);
        break;
    case EventType::MouseWheel:
        if (s.hasFocus) {
            s.mouse.applyWheel(e.payload.wheel.delta);
        }
        break;
    case EventType::MouseEnter:
        s.mouse.inside = true;
        s.mouse.window = e.window;
        break;
    case EventType::MouseLeave:
        s.mouse.inside = false;
        break;
    case EventType::GamepadButtonDown:
    case EventType::GamepadButtonUp: {
        const u8 slot = e.payload.gamepadButton.slot;
        if (slot < kMaxGamepads) {
            const bool down = e.type == EventType::GamepadButtonDown;
            if (!down || padAllowed) {
                s.gamepads[slot].applyButton(e.payload.gamepadButton.button, down, t);
            }
        }
        break;
    }
    case EventType::GamepadAxis: {
        const u8 slot = e.payload.gamepadAxis.slot;
        if (slot < kMaxGamepads) {
            s.gamepads[slot].applyAxis(e.payload.gamepadAxis.axis, padAllowed ? e.payload.gamepadAxis.value : 0.f);
        }
        break;
    }
    case EventType::GamepadBattery: {
        const u8 slot = e.payload.gamepadBattery.slot;
        if (slot < kMaxGamepads) {
            s.gamepads[slot].battery = BatteryStatus{e.payload.gamepadBattery.level, e.payload.gamepadBattery.charging};
        }
        break;
    }
    case EventType::TouchBegin:
        if (s.hasFocus) {
            s.touch.applyBegin(e.payload.touch.touchId, e.window, e.payload.touch.position, e.payload.touch.pressure,
                               e.payload.touch.contactSize, t);
        }
        break;
    case EventType::TouchMove:
        s.touch.applyMove(e.payload.touch.touchId, e.payload.touch.position, e.payload.touch.pressure,
                          e.payload.touch.contactSize, t);
        break;
    case EventType::TouchEnd:
    case EventType::TouchCancel:
        s.touch.applyEnd(e.payload.touch.touchId, e.payload.touch.position, e.type == EventType::TouchCancel, t);
        break;
    case EventType::PenEnter:
    case EventType::PenMove:
        s.pen.applySample(e.device, e.window, e.payload.pen.sample, true, s.pen.contact);
        break;
    case EventType::PenDown:
        if (s.hasFocus) {
            s.pen.applySample(e.device, e.window, e.payload.pen.sample, true, true);
        }
        break;
    case EventType::PenUp:
        s.pen.applySample(e.device, e.window, e.payload.pen.sample, true, false);
        break;
    case EventType::PenLeave:
        s.pen.applySample(e.device, e.window, e.payload.pen.sample, false, false);
        break;
    case EventType::TextInput:
    case EventType::CompositionStart:
    case EventType::CompositionUpdate:
    case EventType::CompositionCommit:
    case EventType::CompositionCancel:
        ++s.textEventCount;
        break;
    case EventType::DeviceConnected:
        if (e.payload.device.slot < kMaxGamepads) {
            GamepadState& g = s.gamepads[e.payload.device.slot];
            g = GamepadState{};
            g.connected = true;
            g.device = e.device;
            g.kind = e.payload.device.kind;
            g.player = e.payload.device.player;
        }
        break;
    case EventType::DeviceDisconnected:
        if (e.payload.device.slot < kMaxGamepads) {
            GamepadState& g = s.gamepads[e.payload.device.slot];
            g.releaseAll();
            g.connected = false;
            g.device = kNoDevice;
        }
        break;
    case EventType::FocusGained:
        s.focusWindow = e.window;
        s.hasFocus = true;
        break;
    case EventType::FocusLost:
        if (!s.focusWindow.valid() || s.focusWindow == e.window || !e.window.valid()) {
            s.focusWindow = kNoWindow;
            s.hasFocus = false;
            releaseAll(t);
        }
        break;
    default:
        break;
    }
    return true;
}

} // namespace afferoryta
