#include <afferoryta/platform/HeadlessBackend.hpp>

#include <algorithm>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

Status HeadlessBackend::registerWindow(WindowId id, const NativeWindow& native) {
    (void)native;
    m_windows.push_back({id, CursorMode::Normal});
    return {};
}

void HeadlessBackend::unregisterWindow(WindowId id) {
    std::erase_if(m_windows, [&](const Win& w) { return w.id == id; });
}

Status HeadlessBackend::setCursorMode(WindowId window, CursorMode mode) {
    for (Win& w : m_windows) {
        if (w.id == window) {
            w.cursor = mode;
            return {};
        }
    }
    return makeError(ErrorCode::NotFound, "headless: window not registered");
}

CursorMode HeadlessBackend::cursorMode(WindowId window) const noexcept {
    for (const Win& w : m_windows) {
        if (w.id == window) {
            return w.cursor;
        }
    }
    return CursorMode::Normal;
}

Status HeadlessBackend::setTextInputEnabled(WindowId window, bool enabled) {
    (void)window;
    m_textEnabled = enabled;
    return {};
}

Status HeadlessBackend::setTextInputRect(WindowId window, Rect rect) {
    (void)window;
    m_textRect = rect;
    return {};
}

CapabilitySet HeadlessBackend::hapticCapabilities(u8 slot) const noexcept {
    if (!m_options.simulateHaptics || slot >= kMaxGamepads) {
        return {};
    }
    return CapabilitySet{Capability::GamepadRumble};
}

Status HeadlessBackend::setMotors(u8 slot, const HapticEffect& effect) {
    if (!m_options.simulateHaptics) {
        return makeError(ErrorCode::Unsupported, "headless: no haptics");
    }
    if (slot >= kMaxGamepads) {
        return makeError(ErrorCode::OutOfRange, "headless: bad slot");
    }
    m_motors[slot] = effect;
    return {};
}

} // namespace afferoryta
