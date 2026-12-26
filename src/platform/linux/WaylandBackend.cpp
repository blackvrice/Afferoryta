// Linux Wayland 네이티브 백엔드 (wl_seat: wl_keyboard, wl_pointer, wl_touch + xkbcommon + 선택적 evdev 게임패드).
// Wayland 보안 모델을 준수하며 root 권한을 요구하지 않는다.
#include <afferoryta/platform/LinuxBackend.hpp>

#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/KeyMaps.hpp>

#if defined(AFFERORYTA_HAVE_WAYLAND)
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>
#endif

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

#if defined(AFFERORYTA_HAVE_WAYLAND)
namespace {

class XkbKeyboardLayout final : public KeyboardLayout {
public:
    void setState(xkb_state* state) noexcept { m_state = state; }
    [[nodiscard]] char32_t character(Key key, Modifiers mods) const noexcept override {
        (void)mods;
        if (!m_state) {
            return 0;
        }
        const u32 evdevCode = evdev::codeFromKey(key);
        if (evdevCode == 0) {
            return 0;
        }
        const xkb_keycode_t kc = evdevCode + 8;
        const uint32_t cp = xkb_state_key_get_utf32(m_state, kc);
        return (cp >= 0x20 && cp != 0x7F) ? static_cast<char32_t>(cp) : 0;
    }
    [[nodiscard]] std::string_view name() const noexcept override { return "wayland-xkb"; }

private:
    xkb_state* m_state = nullptr;
};

MouseButton mapWaylandButton(uint32_t btn) noexcept {
    switch (btn) {
    case 0x110: return MouseButton::Left;   // BTN_LEFT
    case 0x111: return MouseButton::Right;  // BTN_RIGHT
    case 0x112: return MouseButton::Middle; // BTN_MIDDLE
    case 0x113: return MouseButton::X1;     // BTN_SIDE
    case 0x114: return MouseButton::X2;     // BTN_EXTRA
    default:    return MouseButton::Count;
    }
}

} // namespace
#endif

struct WaylandBackend::Impl {
    WaylandBackendOptions opt;
    InputSystem* sys = nullptr;
    std::unique_ptr<EvdevGamepadBackend> evdev;
    std::string diagnostic;

#if defined(AFFERORYTA_HAVE_WAYLAND)
    struct Win {
        WindowId id;
        wl_surface* surface = nullptr;
        CursorMode cursor = CursorMode::Normal;
    };
    wl_display* display = nullptr;
    bool ownsDisplay = false;
    wl_registry* registry = nullptr;
    wl_seat* seat = nullptr;
    wl_keyboard* keyboard = nullptr;
    wl_pointer* pointer = nullptr;
    wl_touch* touch = nullptr;
    xkb_context* xkbCtx = nullptr;
    xkb_keymap* xkbKeymap = nullptr;
    xkb_state* xkbState = nullptr;
    XkbKeyboardLayout layout;
    std::vector<Win> windows;
    WindowId focusedWindow;
    WindowId pointerWindow;
    Vec2 pointerPos{};
    bool hasPointerPos = false;
    Modifiers mods{};

    WindowId findSurface(wl_surface* s) const noexcept {
        for (const Win& w : windows) {
            if (w.surface == s) {
                return w.id;
            }
        }
        return {};
    }

    void updateModifiers() noexcept {
        if (!xkbState) {
            return;
        }
        u8 b = 0;
        if (xkb_state_mod_name_is_active(xkbState, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0) b |= Modifiers::kShift;
        if (xkb_state_mod_name_is_active(xkbState, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0) b |= Modifiers::kCtrl;
        if (xkb_state_mod_name_is_active(xkbState, XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE) > 0) b |= Modifiers::kAlt;
        if (xkb_state_mod_name_is_active(xkbState, XKB_MOD_NAME_LOGO, XKB_STATE_MODS_EFFECTIVE) > 0) b |= Modifiers::kSuper;
        mods = Modifiers{b};
    }

    static void kbKeymap(void* data, wl_keyboard*, uint32_t format, int32_t fd, uint32_t size) {
        auto* d = static_cast<Impl*>(data);
        if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 || !d->xkbCtx) {
            close(fd);
            return;
        }
        void* map = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
        close(fd);
        if (map == MAP_FAILED) {
            return;
        }
        if (d->xkbState) xkb_state_unref(d->xkbState);
        if (d->xkbKeymap) xkb_keymap_unref(d->xkbKeymap);
        d->xkbKeymap = xkb_keymap_new_from_string(d->xkbCtx, static_cast<const char*>(map), XKB_KEYMAP_FORMAT_TEXT_V1,
                                                  XKB_KEYMAP_COMPILE_NO_FLAGS);
        munmap(map, size);
        d->xkbState = d->xkbKeymap ? xkb_state_new(d->xkbKeymap) : nullptr;
        d->layout.setState(d->xkbState);
    }
    static void kbEnter(void* data, wl_keyboard*, uint32_t, wl_surface* surface, wl_array*) {
        auto* d = static_cast<Impl*>(data);
        d->focusedWindow = d->findSurface(surface);
        if (d->sys && d->focusedWindow.valid()) {
            d->sys->post(makeFocus(true, d->focusedWindow, 0));
        }
    }
    static void kbLeave(void* data, wl_keyboard*, uint32_t, wl_surface* surface) {
        auto* d = static_cast<Impl*>(data);
        const WindowId wid = d->findSurface(surface);
        if (d->sys && wid.valid()) {
            d->sys->post(makeFocus(false, wid, 0));
        }
        if (d->focusedWindow == wid) {
            d->focusedWindow = {};
        }
    }
    static void kbKey(void* data, wl_keyboard*, uint32_t, uint32_t, uint32_t key, uint32_t state) {
        auto* d = static_cast<Impl*>(data);
        if (!d->sys) {
            return;
        }
        const bool down = (state == WL_KEYBOARD_KEY_STATE_PRESSED);
        const Key k = evdev::keyFromCode(key);
        InputEvent e = makeKeyEvent(down, k, 0, d->mods, false, d->focusedWindow);
        e.payload.key.scancode = key;
        if (d->xkbState && down) {
            const xkb_keycode_t kc = key + 8;
            const uint32_t cp = xkb_state_key_get_utf32(d->xkbState, kc);
            e.payload.key.logical = (cp >= 0x20 && cp != 0x7F) ? static_cast<char32_t>(cp) : 0;
            char utf8[64]{};
            const int n = xkb_state_key_get_utf8(d->xkbState, kc, utf8, sizeof(utf8));
            d->sys->post(e);
            if (n > 0) {
                const std::string clean = text::stripControl(std::string_view(utf8, static_cast<usize>(n)));
                if (!clean.empty()) {
                    d->sys->postText(EventType::TextInput, clean, d->focusedWindow);
                }
            }
            return;
        }
        d->sys->post(e);
    }
    static void kbModifiers(void* data, wl_keyboard*, uint32_t, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group) {
        auto* d = static_cast<Impl*>(data);
        if (d->xkbState) {
            xkb_state_update_mask(d->xkbState, depressed, latched, locked, 0, 0, group);
            d->updateModifiers();
        }
    }
    static void kbRepeatInfo(void*, wl_keyboard*, int32_t, int32_t) {}

    static void ptrEnter(void* data, wl_pointer*, uint32_t, wl_surface* surface, wl_fixed_t sx, wl_fixed_t sy) {
        auto* d = static_cast<Impl*>(data);
        d->pointerWindow = d->findSurface(surface);
        d->pointerPos = {static_cast<f32>(wl_fixed_to_double(sx)), static_cast<f32>(wl_fixed_to_double(sy))};
        d->hasPointerPos = true;
        if (d->sys && d->pointerWindow.valid()) {
            InputEvent e{};
            e.type = EventType::MouseEnter;
            e.window = d->pointerWindow;
            e.payload.mouseMove.position = d->pointerPos;
            d->sys->post(e);
        }
    }
    static void ptrLeave(void* data, wl_pointer*, uint32_t, wl_surface* surface) {
        auto* d = static_cast<Impl*>(data);
        const WindowId wid = d->findSurface(surface);
        if (d->sys && wid.valid()) {
            InputEvent e{};
            e.type = EventType::MouseLeave;
            e.window = wid;
            d->sys->post(e);
        }
        d->hasPointerPos = false;
        d->pointerWindow = {};
    }
    static void ptrMotion(void* data, wl_pointer*, uint32_t, wl_fixed_t sx, wl_fixed_t sy) {
        auto* d = static_cast<Impl*>(data);
        if (!d->sys) {
            return;
        }
        const Vec2 p{static_cast<f32>(wl_fixed_to_double(sx)), static_cast<f32>(wl_fixed_to_double(sy))};
        const Vec2 delta = d->hasPointerPos ? (p - d->pointerPos) : Vec2{};
        d->pointerPos = p;
        d->hasPointerPos = true;
        d->sys->post(makeMouseMove(p, delta, 0, d->pointerWindow));
    }
    static void ptrButton(void* data, wl_pointer*, uint32_t, uint32_t, uint32_t button, uint32_t state) {
        auto* d = static_cast<Impl*>(data);
        if (!d->sys) {
            return;
        }
        const MouseButton b = mapWaylandButton(button);
        if (b != MouseButton::Count) {
            d->sys->post(makeMouseButton(state == WL_POINTER_BUTTON_STATE_PRESSED, b, d->pointerPos, 0, 1, d->pointerWindow));
        }
    }
    static void ptrAxis(void* data, wl_pointer*, uint32_t, uint32_t axis, wl_fixed_t value) {
        auto* d = static_cast<Impl*>(data);
        if (!d->sys) {
            return;
        }
        const f32 v = static_cast<f32>(-wl_fixed_to_double(value) / 10.0);
        const Vec2 delta = (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL) ? Vec2{v, 0.f} : Vec2{0.f, v};
        d->sys->post(makeWheel(delta, d->pointerPos, 0, d->pointerWindow));
    }
    static void ptrFrame(void*, wl_pointer*) {}
    static void ptrAxisSource(void*, wl_pointer*, uint32_t) {}
    static void ptrAxisStop(void*, wl_pointer*, uint32_t, uint32_t) {}
    static void ptrAxisDiscrete(void*, wl_pointer*, uint32_t, int32_t) {}

    static void touchDown(void* data, wl_touch*, uint32_t, uint32_t, wl_surface* surface, int32_t id, wl_fixed_t x, wl_fixed_t y) {
        auto* d = static_cast<Impl*>(data);
        if (d->sys) {
            d->sys->post(makeTouch(EventType::TouchBegin, static_cast<u64>(id),
                                   {static_cast<f32>(wl_fixed_to_double(x)), static_cast<f32>(wl_fixed_to_double(y))}, 0, 1.f,
                                   d->findSurface(surface)));
        }
    }
    static void touchUp(void* data, wl_touch*, uint32_t, uint32_t, int32_t id) {
        auto* d = static_cast<Impl*>(data);
        if (d->sys) {
            d->sys->post(makeTouch(EventType::TouchEnd, static_cast<u64>(id), {}, 0, 0.f, d->focusedWindow));
        }
    }
    static void touchMotion(void* data, wl_touch*, uint32_t, int32_t id, wl_fixed_t x, wl_fixed_t y) {
        auto* d = static_cast<Impl*>(data);
        if (d->sys) {
            d->sys->post(makeTouch(EventType::TouchMove, static_cast<u64>(id),
                                   {static_cast<f32>(wl_fixed_to_double(x)), static_cast<f32>(wl_fixed_to_double(y))}, 0, 1.f,
                                   d->focusedWindow));
        }
    }
    static void touchFrame(void*, wl_touch*) {}
    static void touchCancel(void* data, wl_touch*) {
        auto* d = static_cast<Impl*>(data);
        if (d->sys) {
            d->sys->post(makeTouch(EventType::TouchCancel, 0, {}, 0, 0.f, d->focusedWindow));
        }
    }

    static constexpr wl_keyboard_listener kKbListener{kbKeymap, kbEnter, kbLeave, kbKey, kbModifiers, kbRepeatInfo};
    // wl_seat 버전 5 까지만 묶으므로 그 뒤에 더해진 콜백 (axis_value120 등, libwayland 버전마다 다르다) 은 비워 둔다
    static constexpr wl_pointer_listener kPtrListener = [] {
        wl_pointer_listener l{};
        l.enter = ptrEnter;
        l.leave = ptrLeave;
        l.motion = ptrMotion;
        l.button = ptrButton;
        l.axis = ptrAxis;
        l.frame = ptrFrame;
        l.axis_source = ptrAxisSource;
        l.axis_stop = ptrAxisStop;
        l.axis_discrete = ptrAxisDiscrete;
        return l;
    }();
    static constexpr wl_touch_listener kTouchListener{touchDown, touchUp, touchMotion, touchFrame, touchCancel, nullptr, nullptr};

    static void seatCaps(void* data, wl_seat* seat, uint32_t caps) {
        auto* d = static_cast<Impl*>(data);
        if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !d->keyboard) {
            d->keyboard = wl_seat_get_keyboard(seat);
            wl_keyboard_add_listener(d->keyboard, &kKbListener, d);
        }
        if ((caps & WL_SEAT_CAPABILITY_POINTER) && !d->pointer) {
            d->pointer = wl_seat_get_pointer(seat);
            wl_pointer_add_listener(d->pointer, &kPtrListener, d);
        }
        if ((caps & WL_SEAT_CAPABILITY_TOUCH) && !d->touch) {
            d->touch = wl_seat_get_touch(seat);
            wl_touch_add_listener(d->touch, &kTouchListener, d);
        }
    }
    static void seatName(void*, wl_seat*, const char*) {}
    static constexpr wl_seat_listener kSeatListener{seatCaps, seatName};

    static void regGlobal(void* data, wl_registry* reg, uint32_t name, const char* iface, uint32_t version) {
        auto* d = static_cast<Impl*>(data);
        if (std::strcmp(iface, wl_seat_interface.name) == 0 && !d->seat) {
            d->seat = static_cast<wl_seat*>(wl_registry_bind(reg, name, &wl_seat_interface, version < 5 ? version : 5));
            wl_seat_add_listener(d->seat, &kSeatListener, d);
        }
    }
    static void regGlobalRemove(void*, wl_registry*, uint32_t) {}
    static constexpr wl_registry_listener kRegListener{regGlobal, regGlobalRemove};

    bool bindDisplay(wl_display* disp, bool own) {
        if (display || !disp) {
            return display != nullptr;
        }
        display = disp;
        ownsDisplay = own;
        xkbCtx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
        registry = wl_display_get_registry(display);
        wl_registry_add_listener(registry, &kRegListener, this);
        wl_display_roundtrip(display);
        diagnostic = "wayland: connected (wl_seat + xkbcommon, non-root)";
        return true;
    }

    void teardownWayland() {
        if (touch) { wl_touch_destroy(touch); touch = nullptr; }
        if (pointer) { wl_pointer_destroy(pointer); pointer = nullptr; }
        if (keyboard) { wl_keyboard_destroy(keyboard); keyboard = nullptr; }
        if (seat) { wl_seat_destroy(seat); seat = nullptr; }
        if (registry) { wl_registry_destroy(registry); registry = nullptr; }
        if (xkbState) { xkb_state_unref(xkbState); xkbState = nullptr; }
        if (xkbKeymap) { xkb_keymap_unref(xkbKeymap); xkbKeymap = nullptr; }
        if (xkbCtx) { xkb_context_unref(xkbCtx); xkbCtx = nullptr; }
        layout.setState(nullptr);
        if (display && ownsDisplay) {
            wl_display_disconnect(display);
        }
        display = nullptr;
        ownsDisplay = false;
    }
#endif
};

WaylandBackend::WaylandBackend(WaylandBackendOptions options) : m_impl(std::make_unique<Impl>()) {
    m_impl->opt = options;
    if (options.enableEvdevGamepads) {
        m_impl->evdev = std::make_unique<EvdevGamepadBackend>(options.evdev);
    }
#if defined(AFFERORYTA_HAVE_WAYLAND)
    m_impl->diagnostic = "wayland: ready (awaiting attach/display)";
#else
    m_impl->diagnostic = "wayland: compiled without wayland-client/xkbcommon development packages";
#endif
}

WaylandBackend::~WaylandBackend() {
    if (m_impl && m_impl->sys) {
        detach();
    }
}

bool WaylandBackend::compiledWithWayland() noexcept {
#if defined(AFFERORYTA_HAVE_WAYLAND)
    return true;
#else
    return false;
#endif
}

CapabilitySet WaylandBackend::capabilities() const noexcept {
    CapabilitySet c;
#if defined(AFFERORYTA_HAVE_WAYLAND)
    c.set(Capability::Keyboard).set(Capability::KeyboardLayout).set(Capability::TextInput);
    c.set(Capability::MouseAbsolute).set(Capability::MouseHighResWheel).set(Capability::MouseHorizontalWheel);
    c.set(Capability::Touch);
#endif
    if (m_impl->evdev) {
        c = c | m_impl->evdev->capabilities();
    }
    return c;
}

bool WaylandBackend::isNativeBackend() const noexcept { return compiledWithWayland(); }
BackendPermissionState WaylandBackend::permissionState() const noexcept { return BackendPermissionState::NotRequired; }
std::string_view WaylandBackend::diagnosticMessage() const noexcept { return m_impl->diagnostic; }

Status WaylandBackend::attach(InputSystem& system) {
    (void)InputBackend::attach(system);
    m_impl->sys = &system;
    if (m_impl->evdev) {
        (void)m_impl->evdev->attach(system);
    }
#if defined(AFFERORYTA_HAVE_WAYLAND)
    if (m_impl->opt.wlDisplay) {
        m_impl->bindDisplay(static_cast<wl_display*>(m_impl->opt.wlDisplay), false);
    } else if (wl_display* disp = wl_display_connect(nullptr)) {
        m_impl->bindDisplay(disp, true);
    } else {
        m_impl->diagnostic = "wayland: wl_display_connect failed (no WAYLAND_DISPLAY compositor)";
        return makeError(ErrorCode::SystemError, m_impl->diagnostic);
    }
    return {};
#else
    return makeError(ErrorCode::Unsupported, m_impl->diagnostic);
#endif
}

void WaylandBackend::detach() {
#if defined(AFFERORYTA_HAVE_WAYLAND)
    m_impl->teardownWayland();
    m_impl->windows.clear();
#endif
    if (m_impl->evdev) {
        m_impl->evdev->detach();
    }
    m_impl->sys = nullptr;
    InputBackend::detach();
}

void WaylandBackend::poll(Timestamp now) {
#if defined(AFFERORYTA_HAVE_WAYLAND)
    if (m_impl->display) {
        wl_display_dispatch_pending(m_impl->display);
        wl_display_flush(m_impl->display);
    }
#endif
    if (m_impl->evdev) {
        m_impl->evdev->poll(now);
    }
}

Status WaylandBackend::registerWindow(WindowId id, const NativeWindow& native) {
#if defined(AFFERORYTA_HAVE_WAYLAND)
    if (native.kind != NativeWindowKind::Wayland || !native.handle) {
        return makeError(ErrorCode::InvalidArgument, "wayland: NativeWindow must provide a valid wl_surface*");
    }
    if (!m_impl->display && native.display) {
        m_impl->bindDisplay(static_cast<wl_display*>(native.display), false);
    }
    m_impl->windows.push_back({id, static_cast<wl_surface*>(native.handle), CursorMode::Normal});
    return {};
#else
    (void)id;
    (void)native;
    return makeError(ErrorCode::Unsupported, m_impl->diagnostic);
#endif
}

void WaylandBackend::unregisterWindow(WindowId id) {
#if defined(AFFERORYTA_HAVE_WAYLAND)
    std::erase_if(m_impl->windows, [&](const Impl::Win& w) { return w.id == id; });
#else
    (void)id;
#endif
}

Status WaylandBackend::setCursorMode(WindowId window, CursorMode mode) {
    (void)window;
    (void)mode;
    return makeError(ErrorCode::Unsupported, "wayland: pointer constraints/relative pointer protocol requires compositor extension binding");
}

Status WaylandBackend::setTextInputEnabled(WindowId window, bool enabled) {
    (void)window;
    (void)enabled;
    return makeError(ErrorCode::Unsupported, "wayland: zwp_text_input_v3 protocol requires compositor extension binding");
}

Status WaylandBackend::setTextInputRect(WindowId window, Rect rect) {
    (void)window;
    (void)rect;
    return makeError(ErrorCode::Unsupported, "wayland: zwp_text_input_v3 protocol requires compositor extension binding");
}

const KeyboardLayout* WaylandBackend::keyboardLayout() const noexcept {
#if defined(AFFERORYTA_HAVE_WAYLAND)
    return &m_impl->layout;
#else
    return nullptr;
#endif
}

CapabilitySet WaylandBackend::hapticCapabilities(u8 slot) const noexcept {
    return m_impl->evdev ? m_impl->evdev->hapticCapabilities(slot) : CapabilitySet{};
}

Status WaylandBackend::setMotors(u8 slot, const HapticEffect& effect) {
    return m_impl->evdev ? m_impl->evdev->setMotors(slot, effect)
                         : makeError(ErrorCode::Unsupported, "wayland: evdev gamepads disabled");
}

} // namespace afferoryta
