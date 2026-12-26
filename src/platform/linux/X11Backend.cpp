// Linux X11 네이티브 백엔드 (XInput2, XKB, XIM + 선택적 evdev 게임패드).
#include <afferoryta/platform/LinuxBackend.hpp>

#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/KeyMaps.hpp>

#if defined(AFFERORYTA_HAVE_X11)
#include <X11/XKBlib.h>
#include <X11/Xlib.h>
#include <X11/extensions/XInput2.h>
// Xlib.h 가 Status 를 int 로 치환하는 매크로로 정의한다 — afferoryta::Status 와 부딪힌다
#undef Status
#endif

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

#if defined(AFFERORYTA_HAVE_X11)
namespace {

Modifiers x11Modifiers(unsigned int state) noexcept {
    u8 b = 0;
    if (state & ShiftMask) b |= Modifiers::kShift;
    if (state & ControlMask) b |= Modifiers::kCtrl;
    if (state & Mod1Mask) b |= Modifiers::kAlt;
    if (state & Mod4Mask) b |= Modifiers::kSuper;
    return Modifiers{b};
}

MouseButton x11Button(unsigned int button) noexcept {
    switch (button) {
    case 1: return MouseButton::Left;
    case 2: return MouseButton::Middle;
    case 3: return MouseButton::Right;
    case 8: return MouseButton::X1;
    case 9: return MouseButton::X2;
    default: return MouseButton::Count;
    }
}

} // namespace
#endif

struct X11Backend::Impl {
    X11BackendOptions opt;
    InputSystem* sys = nullptr;
    std::unique_ptr<EvdevGamepadBackend> evdev;
    std::string diagnostic;

#if defined(AFFERORYTA_HAVE_X11)
    struct Win {
        WindowId id;
        ::Window xwin = 0;
        CursorMode cursor = CursorMode::Normal;
        Vec2 lastPos{};
        bool hasLast = false;
    };
    Display* display = nullptr;
    bool ownsDisplay = false;
    int xiOpcode = -1;
    bool hasXi2 = false;
    XIM xim = nullptr;
    std::vector<Win> windows;

    Win* findWindow(::Window xw) noexcept {
        for (Win& w : windows) {
            if (w.xwin == xw) {
                return &w;
            }
        }
        return nullptr;
    }

    void initExtensions() {
        if (!display) {
            return;
        }
        if (opt.enableXInput2) {
            int ev = 0, err = 0;
            if (XQueryExtension(display, "XInputExtension", &xiOpcode, &ev, &err)) {
                int major = 2, minor = 2;
                if (XIQueryVersion(display, &major, &minor) == Success) {
                    hasXi2 = true;
                }
            }
        }
        if (opt.enableXim) {
            xim = XOpenIM(display, nullptr, nullptr, nullptr);
        }
        diagnostic = std::string("x11: connected (xi2=") + (hasXi2 ? "on" : "off") + ", xim=" + (xim ? "on" : "off") + ")";
    }
#endif
};

X11Backend::X11Backend(X11BackendOptions options) : m_impl(std::make_unique<Impl>()) {
    m_impl->opt = options;
    if (options.enableEvdevGamepads) {
        m_impl->evdev = std::make_unique<EvdevGamepadBackend>(options.evdev);
    }
#if defined(AFFERORYTA_HAVE_X11)
    m_impl->diagnostic = "x11: ready (awaiting attach/display)";
#else
    m_impl->diagnostic = "x11: compiled without x11/xi development packages";
#endif
}

X11Backend::~X11Backend() {
    if (m_impl && m_impl->sys) {
        detach();
    }
}

bool X11Backend::compiledWithX11() noexcept {
#if defined(AFFERORYTA_HAVE_X11)
    return true;
#else
    return false;
#endif
}

CapabilitySet X11Backend::capabilities() const noexcept {
    CapabilitySet c;
#if defined(AFFERORYTA_HAVE_X11)
    c.set(Capability::Keyboard).set(Capability::TextInput).set(Capability::MouseAbsolute);
    c.set(Capability::MouseHorizontalWheel);
    if (m_impl->hasXi2) {
        c.set(Capability::MouseRaw).set(Capability::Touch);
    }
#endif
    if (m_impl->evdev) {
        c = c | m_impl->evdev->capabilities();
    }
    return c;
}

bool X11Backend::isNativeBackend() const noexcept { return compiledWithX11(); }
BackendPermissionState X11Backend::permissionState() const noexcept { return BackendPermissionState::NotRequired; }
std::string_view X11Backend::diagnosticMessage() const noexcept { return m_impl->diagnostic; }

Status X11Backend::attach(InputSystem& system) {
    (void)InputBackend::attach(system);
    m_impl->sys = &system;
    if (m_impl->evdev) {
        (void)m_impl->evdev->attach(system);
    }
#if defined(AFFERORYTA_HAVE_X11)
    if (m_impl->opt.xDisplay) {
        m_impl->display = static_cast<Display*>(m_impl->opt.xDisplay);
        m_impl->ownsDisplay = false;
    } else {
        m_impl->display = XOpenDisplay(nullptr);
        m_impl->ownsDisplay = (m_impl->display != nullptr);
    }
    if (!m_impl->display) {
        m_impl->diagnostic = "x11: XOpenDisplay failed (no DISPLAY)";
        return makeError(ErrorCode::SystemError, m_impl->diagnostic);
    }
    m_impl->initExtensions();
    return {};
#else
    return makeError(ErrorCode::Unsupported, m_impl->diagnostic);
#endif
}

void X11Backend::detach() {
#if defined(AFFERORYTA_HAVE_X11)
    if (m_impl->xim) {
        XCloseIM(m_impl->xim);
        m_impl->xim = nullptr;
    }
    if (m_impl->display && m_impl->ownsDisplay) {
        XCloseDisplay(m_impl->display);
    }
    m_impl->display = nullptr;
    m_impl->ownsDisplay = false;
    m_impl->windows.clear();
#endif
    if (m_impl->evdev) {
        m_impl->evdev->detach();
    }
    m_impl->sys = nullptr;
    InputBackend::detach();
}

void X11Backend::poll(Timestamp now) {
#if defined(AFFERORYTA_HAVE_X11)
    if (m_impl->display && m_impl->ownsDisplay) {
        while (XPending(m_impl->display) > 0) {
            XEvent ev{};
            XNextEvent(m_impl->display, &ev);
            handleXEvent(&ev);
        }
    }
#endif
    if (m_impl->evdev) {
        m_impl->evdev->poll(now);
    }
}

bool X11Backend::handleXEvent(const void* xevent) {
#if defined(AFFERORYTA_HAVE_X11)
    if (!m_impl->sys || !xevent) {
        return false;
    }
    const auto* ev = static_cast<const XEvent*>(xevent);
    switch (ev->type) {
    case KeyPress:
    case KeyRelease: {
        const Impl::Win* w = m_impl->findWindow(ev->xkey.window);
        const WindowId wid = w ? w->id : WindowId{};
        const Key k = evdev::keyFromXkbKeycode(ev->xkey.keycode);
        InputEvent e = makeKeyEvent(ev->type == KeyPress, k, 0, x11Modifiers(ev->xkey.state), false, wid);
        e.payload.key.scancode = ev->xkey.keycode;
        m_impl->sys->post(e);
        return true;
    }
    case MotionNotify: {
        Impl::Win* w = m_impl->findWindow(ev->xmotion.window);
        const WindowId wid = w ? w->id : WindowId{};
        const Vec2 p{static_cast<f32>(ev->xmotion.x), static_cast<f32>(ev->xmotion.y)};
        Vec2 d{};
        if (w) {
            d = w->hasLast ? (p - w->lastPos) : Vec2{};
            w->lastPos = p;
            w->hasLast = true;
        }
        m_impl->sys->post(makeMouseMove(p, d, 0, wid));
        return true;
    }
    case ButtonPress:
    case ButtonRelease: {
        const Impl::Win* w = m_impl->findWindow(ev->xbutton.window);
        const WindowId wid = w ? w->id : WindowId{};
        const Vec2 p{static_cast<f32>(ev->xbutton.x), static_cast<f32>(ev->xbutton.y)};
        if (ev->type == ButtonPress && ev->xbutton.button >= 4 && ev->xbutton.button <= 7) {
            Vec2 wheel{};
            if (ev->xbutton.button == 4) wheel.y = 1.f;
            else if (ev->xbutton.button == 5) wheel.y = -1.f;
            else if (ev->xbutton.button == 6) wheel.x = -1.f;
            else if (ev->xbutton.button == 7) wheel.x = 1.f;
            m_impl->sys->post(makeWheel(wheel, p, 0, wid));
            return true;
        }
        const MouseButton b = x11Button(ev->xbutton.button);
        if (b != MouseButton::Count) {
            m_impl->sys->post(makeMouseButton(ev->type == ButtonPress, b, p, 0, 1, wid));
            return true;
        }
        return false;
    }
    case FocusIn:
    case FocusOut: {
        const Impl::Win* w = m_impl->findWindow(ev->xfocus.window);
        if (w) {
            m_impl->sys->post(makeFocus(ev->type == FocusIn, w->id, 0));
            return true;
        }
        return false;
    }
    case GenericEvent: {
        if (m_impl->hasXi2 && m_impl->display && ev->xcookie.extension == m_impl->xiOpcode) {
            XGenericEventCookie cookie = ev->xcookie;
            if (XGetEventData(m_impl->display, &cookie)) {
                if (cookie.evtype == XI_RawMotion) {
                    const auto* raw = static_cast<const XIRawEvent*>(cookie.data);
                    f32 dx = 0.f, dy = 0.f;
                    const double* val = raw->raw_values;
                    for (int i = 0; i < raw->valuators.mask_len * 8; ++i) {
                        if (XIMaskIsSet(raw->valuators.mask, i)) {
                            if (i == 0) dx = static_cast<f32>(*val);
                            else if (i == 1) dy = static_cast<f32>(*val);
                            ++val;
                        }
                    }
                    if (dx != 0.f || dy != 0.f) {
                        m_impl->sys->post(makeMouseRaw({dx, dy}, 0));
                    }
                }
                XFreeEventData(m_impl->display, &cookie);
                return true;
            }
        }
        return false;
    }
    default:
        return false;
    }
#else
    (void)xevent;
    return false;
#endif
}

Status X11Backend::registerWindow(WindowId id, const NativeWindow& native) {
#if defined(AFFERORYTA_HAVE_X11)
    if (native.kind != NativeWindowKind::X11 || !native.handle) {
        return makeError(ErrorCode::InvalidArgument, "x11: NativeWindow must provide a valid X11 Window handle");
    }
    if (!m_impl->display && native.display) {
        m_impl->display = static_cast<Display*>(native.display);
        m_impl->ownsDisplay = false;
        m_impl->initExtensions();
    }
    const auto xw = reinterpret_cast<::Window>(native.handle);
    m_impl->windows.push_back({id, xw, CursorMode::Normal, {}, false});
    if (m_impl->display && m_impl->hasXi2) {
        unsigned char mask[XIMaskLen(XI_LASTEVENT)]{};
        XISetMask(mask, XI_RawMotion);
        XIEventMask evMask{};
        evMask.deviceid = XIAllMasterDevices;
        evMask.mask_len = sizeof(mask);
        evMask.mask = mask;
        XISelectEvents(m_impl->display, DefaultRootWindow(m_impl->display), &evMask, 1);
    }
    return {};
#else
    (void)id;
    (void)native;
    return makeError(ErrorCode::Unsupported, m_impl->diagnostic);
#endif
}

void X11Backend::unregisterWindow(WindowId id) {
#if defined(AFFERORYTA_HAVE_X11)
    std::erase_if(m_impl->windows, [&](const Impl::Win& w) { return w.id == id; });
#else
    (void)id;
#endif
}

Status X11Backend::setCursorMode(WindowId window, CursorMode mode) {
    (void)window;
    (void)mode;
    return makeError(ErrorCode::Unsupported, "x11: cursor confinement/lock requires application pointer grab integration");
}

Status X11Backend::setTextInputEnabled(WindowId window, bool enabled) {
    (void)window;
    (void)enabled;
    return makeError(ErrorCode::Unsupported, "x11: XIM input context requires per-window XIC integration");
}

Status X11Backend::setTextInputRect(WindowId window, Rect rect) {
    (void)window;
    (void)rect;
    return makeError(ErrorCode::Unsupported, "x11: XIM spot location requires active XIC");
}

const KeyboardLayout* X11Backend::keyboardLayout() const noexcept { return nullptr; }

CapabilitySet X11Backend::hapticCapabilities(u8 slot) const noexcept {
    return m_impl->evdev ? m_impl->evdev->hapticCapabilities(slot) : CapabilitySet{};
}

Status X11Backend::setMotors(u8 slot, const HapticEffect& effect) {
    return m_impl->evdev ? m_impl->evdev->setMotors(slot, effect)
                         : makeError(ErrorCode::Unsupported, "x11: evdev gamepads disabled");
}

} // namespace afferoryta
