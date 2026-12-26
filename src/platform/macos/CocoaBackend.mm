// macOS 네이티브 입력 백엔드 (Objective-C++ 구현: AppKit, CoreGraphics, GameController.framework).
// 공개 헤더 (CocoaBackend.hpp) 는 순수 C++ 이며 Objective-C 타입을 노출하지 않는다.
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <GameController/GameController.h>

#include <afferoryta/platform/CocoaBackend.hpp>

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/KeyMaps.hpp>

// ARC 의 (__bridge T) 는 C 형식 캐스트로만 쓸 수 있다
#pragma clang diagnostic ignored "-Wold-style-cast"

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {

Modifiers modifiersFromFlags(NSEventModifierFlags flags) noexcept {
    u8 b = 0;
    if (flags & NSEventModifierFlagShift) b |= Modifiers::kShift;
    if (flags & NSEventModifierFlagControl) b |= Modifiers::kCtrl;
    if (flags & NSEventModifierFlagOption) b |= Modifiers::kAlt;
    if (flags & NSEventModifierFlagCommand) b |= Modifiers::kSuper;
    return Modifiers{b};
}

u8 locksFromFlags(NSEventModifierFlags flags) noexcept {
    u8 b = 0;
    if (flags & NSEventModifierFlagCapsLock) b |= LockState::kCapsLock;
    return b;
}

MouseButton mouseButtonFromNumber(NSInteger n) noexcept {
    switch (n) {
    case 0: return MouseButton::Left;
    case 1: return MouseButton::Right;
    case 2: return MouseButton::Middle;
    case 3: return MouseButton::X1;
    case 4: return MouseButton::X2;
    default: return MouseButton::Count;
    }
}

} // namespace

struct CocoaBackend::Impl {
    struct Win {
        WindowId id;
        NSWindow* nsWindow = nil;
        CursorMode cursor = CursorMode::Normal;
        Vec2 lastPos{};
        bool hasLast = false;
    };
    struct Pad {
        GCController* controller = nil;
        DeviceId device;
        std::array<bool, static_cast<usize>(GamepadButton::Count)> buttons{};
        std::array<f32, static_cast<usize>(GamepadAxis::Count)> axes{};
    };

    CocoaBackendOptions opt;
    InputSystem* sys = nullptr;
    std::vector<Win> windows;
    std::vector<Pad> pads;
    bool cursorHidden = false;
    bool cursorLocked = false;
    std::string diagnostic = "cocoa: AppKit + GameController ready (main-thread NSEvent pump)";
    BackendPermissionState permState = BackendPermissionState::NotRequired;

    Win* findWindow(NSWindow* w) noexcept {
        for (Win& entry : windows) {
            if (entry.nsWindow == w) {
                return &entry;
            }
        }
        return nullptr;
    }

    Win* findWindow(WindowId id) noexcept {
        for (Win& entry : windows) {
            if (entry.id == id) {
                return &entry;
            }
        }
        return nullptr;
    }

    void syncControllers(Timestamp now) {
        if (!opt.enableGameController || !sys) {
            return;
        }
        NSArray<GCController*>* connected = [GCController controllers];
        // 연결 해제된 패드 제거
        for (usize i = 0; i < pads.size();) {
            if (![connected containsObject:pads[i].controller]) {
                sys->disconnectDevice(pads[i].device, now);
                pads.erase(pads.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
        // 새로 연결된 패드 등록
        for (GCController* ctrl in connected) {
            bool found = false;
            for (const Pad& p : pads) {
                if (p.controller == ctrl) {
                    found = true;
                    break;
                }
            }
            if (found) {
                continue;
            }
            Pad p;
            p.controller = ctrl;
            DeviceInfo info;
            info.type = DeviceType::Gamepad;
            info.name = ctrl.vendorName ? std::string([ctrl.vendorName UTF8String]) : "macOS GameController";
            info.persistentKey = "cocoa.gc:" + info.name + ":" + std::to_string(reinterpret_cast<std::uintptr_t>(ctrl));
            info.backend = "cocoa.gamecontroller";
            info.capabilities = CapabilitySet{Capability::Gamepad, Capability::GamepadHotPlug, Capability::DeviceEnumeration};
            if (ctrl.battery != nil) {
                info.capabilities.set(Capability::GamepadBattery);
            }
            p.device = sys->connectDevice(std::move(info), now);
            pads.push_back(std::move(p));
        }

        // 버튼 · 축 상태 폴링
        for (Pad& p : pads) {
            const u8 slot = sys->gamepadSlotOf(p.device);
            if (slot == 0xFF || !p.controller.extendedGamepad) {
                continue;
            }
            GCExtendedGamepad* gp = p.controller.extendedGamepad;
            auto emitBtn = [&](GamepadButton b, bool down) {
                const usize idx = static_cast<usize>(b);
                if (p.buttons[idx] != down) {
                    p.buttons[idx] = down;
                    sys->post(makeGamepadButton(down, slot, b, now, p.device));
                }
            };
            auto emitAxis = [&](GamepadAxis a, f32 v) {
                const usize idx = static_cast<usize>(a);
                if (p.axes[idx] != v) {
                    p.axes[idx] = v;
                    sys->post(makeGamepadAxis(slot, a, v, now, p.device));
                }
            };
            emitBtn(GamepadButton::South, gp.buttonA.pressed);
            emitBtn(GamepadButton::East, gp.buttonB.pressed);
            emitBtn(GamepadButton::West, gp.buttonX.pressed);
            emitBtn(GamepadButton::North, gp.buttonY.pressed);
            emitBtn(GamepadButton::LeftShoulder, gp.leftShoulder.pressed);
            emitBtn(GamepadButton::RightShoulder, gp.rightShoulder.pressed);
            emitBtn(GamepadButton::Start, gp.buttonMenu.pressed);
            if (gp.buttonOptions) emitBtn(GamepadButton::Back, gp.buttonOptions.pressed);
            if (gp.buttonHome) emitBtn(GamepadButton::Guide, gp.buttonHome.pressed);
            if (gp.leftThumbstickButton) emitBtn(GamepadButton::LeftStick, gp.leftThumbstickButton.pressed);
            if (gp.rightThumbstickButton) emitBtn(GamepadButton::RightStick, gp.rightThumbstickButton.pressed);
            emitBtn(GamepadButton::DpadUp, gp.dpad.up.pressed);
            emitBtn(GamepadButton::DpadDown, gp.dpad.down.pressed);
            emitBtn(GamepadButton::DpadLeft, gp.dpad.left.pressed);
            emitBtn(GamepadButton::DpadRight, gp.dpad.right.pressed);

            emitAxis(GamepadAxis::LeftX, gp.leftThumbstick.xAxis.value);
            emitAxis(GamepadAxis::LeftY, gp.leftThumbstick.yAxis.value);
            emitAxis(GamepadAxis::RightX, gp.rightThumbstick.xAxis.value);
            emitAxis(GamepadAxis::RightY, gp.rightThumbstick.yAxis.value);
            emitAxis(GamepadAxis::LeftTrigger, gp.leftTrigger.value);
            emitAxis(GamepadAxis::RightTrigger, gp.rightTrigger.value);
        }
    }
};

CocoaBackend::CocoaBackend(CocoaBackendOptions options) : m_impl(std::make_unique<Impl>()) { m_impl->opt = options; }

CocoaBackend::~CocoaBackend() {
    if (m_impl && m_impl->sys) {
        detach();
    }
}

bool CocoaBackend::compiledWithCocoa() noexcept { return true; }

CapabilitySet CocoaBackend::capabilities() const noexcept {
    CapabilitySet c{Capability::Keyboard, Capability::TextInput, Capability::ImeComposition,
                    Capability::MouseAbsolute, Capability::MouseRaw, Capability::MouseHighResWheel,
                    Capability::MouseHorizontalWheel, Capability::CursorHide, Capability::CursorLock};
    if (m_impl->opt.enableGameController) {
        c.set(Capability::Gamepad).set(Capability::GamepadHotPlug).set(Capability::DeviceEnumeration);
    }
    return c;
}

bool CocoaBackend::isNativeBackend() const noexcept { return true; }
BackendPermissionState CocoaBackend::permissionState() const noexcept { return m_impl->permState; }
std::string_view CocoaBackend::diagnosticMessage() const noexcept { return m_impl->diagnostic; }

Status CocoaBackend::attach(InputSystem& system) {
    (void)InputBackend::attach(system);
    m_impl->sys = &system;
    if (m_impl->opt.enableGameController) {
        m_impl->syncControllers(system.now());
    }
    return {};
}

void CocoaBackend::detach() {
    if (m_impl->cursorLocked) {
        CGAssociateMouseAndMouseCursorPosition(true);
        m_impl->cursorLocked = false;
    }
    if (m_impl->cursorHidden) {
        [NSCursor unhide];
        m_impl->cursorHidden = false;
    }
    if (m_impl->sys) {
        for (const Impl::Pad& p : m_impl->pads) {
            m_impl->sys->disconnectDevice(p.device);
        }
    }
    m_impl->pads.clear();
    m_impl->windows.clear();
    m_impl->sys = nullptr;
    InputBackend::detach();
}

void CocoaBackend::poll(Timestamp now) { m_impl->syncControllers(now); }

Status CocoaBackend::registerWindow(WindowId id, const NativeWindow& native) {
    if (native.kind != NativeWindowKind::Cocoa || native.handle == nullptr) {
        return makeError(ErrorCode::InvalidArgument, "cocoa: NativeWindow must provide a valid NSWindow*");
    }
    if (![NSThread isMainThread]) {
        return makeError(ErrorCode::PermissionDenied, "cocoa: registerWindow must be called on the macOS main thread");
    }
    NSWindow* nsw = (__bridge NSWindow*)native.handle;
    m_impl->windows.push_back({id, nsw, CursorMode::Normal, {}, false});
    if (m_impl->sys) {
        const CGFloat scale = nsw.backingScaleFactor > 0.0 ? nsw.backingScaleFactor : 1.0;
        const NSRect frame = nsw.contentView ? nsw.contentView.bounds : nsw.frame;
        InputEvent e{};
        e.type = EventType::WindowResized;
        e.window = id;
        e.payload.resize.physicalSize = {static_cast<f32>(frame.size.width * scale), static_cast<f32>(frame.size.height * scale)};
        e.payload.resize.contentScale = static_cast<f32>(scale);
        m_impl->sys->post(e);
        if (nsw.isKeyWindow) {
            m_impl->sys->post(makeFocus(true, id, 0));
        }
    }
    return {};
}

void CocoaBackend::unregisterWindow(WindowId id) {
    std::erase_if(m_impl->windows, [&](const Impl::Win& w) { return w.id == id; });
}

Status CocoaBackend::setCursorMode(WindowId window, CursorMode mode) {
    if (![NSThread isMainThread]) {
        return makeError(ErrorCode::PermissionDenied, "cocoa: setCursorMode must be called on the macOS main thread");
    }
    Impl::Win* w = m_impl->findWindow(window);
    if (!w) {
        return makeError(ErrorCode::NotFound, "cocoa: window not registered");
    }
    if (mode == CursorMode::Confined) {
        return makeError(ErrorCode::Unsupported, "cocoa: CursorMode::Confined is not natively supported by AppKit");
    }
    w->cursor = mode;
    const bool wantHide = (mode == CursorMode::Hidden || mode == CursorMode::Locked);
    const bool wantLock = (mode == CursorMode::Locked);
    if (wantLock != m_impl->cursorLocked) {
        CGAssociateMouseAndMouseCursorPosition(!wantLock);
        m_impl->cursorLocked = wantLock;
    }
    if (wantHide != m_impl->cursorHidden) {
        if (wantHide) {
            [NSCursor hide];
        } else {
            [NSCursor unhide];
        }
        m_impl->cursorHidden = wantHide;
    }
    return {};
}

Status CocoaBackend::setTextInputEnabled(WindowId window, bool enabled) {
    (void)window;
    (void)enabled;
    return {}; // NSTextInputClient 훅을 통해 앱 NSView 와 연동
}

Status CocoaBackend::setTextInputRect(WindowId window, Rect rect) {
    (void)window;
    (void)rect;
    return {};
}

CapabilitySet CocoaBackend::hapticCapabilities(u8 slot) const noexcept {
    (void)slot;
    return {}; // CoreHaptics 확장 시 활성화
}

Status CocoaBackend::setMotors(u8 slot, const HapticEffect& effect) {
    (void)slot;
    (void)effect;
    return makeError(ErrorCode::Unsupported, "cocoa: CoreHaptics gamepad motor playback not yet enabled");
}

bool CocoaBackend::handleNSEvent(void* nsEventPtr, void* nsWindowPtr) {
    if (!m_impl->sys || !nsEventPtr) {
        return false;
    }
    NSEvent* ev = (__bridge NSEvent*)nsEventPtr;
    NSWindow* nsw = nsWindowPtr ? (__bridge NSWindow*)nsWindowPtr : ev.window;
    Impl::Win* w = m_impl->findWindow(nsw);
    const WindowId wid = w ? w->id : WindowId{};
    const Modifiers mods = modifiersFromFlags(ev.modifierFlags);
    const u8 locks = locksFromFlags(ev.modifierFlags);

    switch (ev.type) {
    case NSEventTypeKeyDown:
    case NSEventTypeKeyUp: {
        const bool down = (ev.type == NSEventTypeKeyDown);
        const Key k = macos::keyFromKeyCode(static_cast<u16>(ev.keyCode));
        InputEvent e = makeKeyEvent(down, k, 0, mods, down && ev.isARepeat, wid);
        e.payload.key.scancode = ev.keyCode;
        e.payload.key.nativeKey = ev.keyCode;
        e.payload.key.locks = locks;
        m_impl->sys->post(e);
        return true;
    }
    case NSEventTypeMouseMoved:
    case NSEventTypeLeftMouseDragged:
    case NSEventTypeRightMouseDragged:
    case NSEventTypeOtherMouseDragged: {
        const NSPoint pt = ev.locationInWindow;
        const Vec2 pos{static_cast<f32>(pt.x), static_cast<f32>(pt.y)};
        Vec2 delta{};
        if (w) {
            delta = w->hasLast ? (pos - w->lastPos) : Vec2{};
            w->lastPos = pos;
            w->hasLast = true;
        }
        m_impl->sys->post(makeMouseMove(pos, delta, 0, wid));
        const f32 rdx = static_cast<f32>(ev.deltaX);
        const f32 rdy = static_cast<f32>(ev.deltaY);
        if (rdx != 0.f || rdy != 0.f) {
            m_impl->sys->post(makeMouseRaw({rdx, rdy}, 0));
        }
        return true;
    }
    case NSEventTypeLeftMouseDown:
    case NSEventTypeLeftMouseUp:
    case NSEventTypeRightMouseDown:
    case NSEventTypeRightMouseUp:
    case NSEventTypeOtherMouseDown:
    case NSEventTypeOtherMouseUp: {
        const bool down = (ev.type == NSEventTypeLeftMouseDown || ev.type == NSEventTypeRightMouseDown ||
                           ev.type == NSEventTypeOtherMouseDown);
        const MouseButton b = mouseButtonFromNumber(ev.buttonNumber);
        if (b != MouseButton::Count) {
            const NSPoint pt = ev.locationInWindow;
            m_impl->sys->post(makeMouseButton(down, b, {static_cast<f32>(pt.x), static_cast<f32>(pt.y)}, 0,
                                              static_cast<u8>(std::max<NSInteger>(1, ev.clickCount)), wid));
            return true;
        }
        return false;
    }
    case NSEventTypeScrollWheel: {
        const NSPoint pt = ev.locationInWindow;
        const f32 scale = ev.hasPreciseScrollingDeltas ? 0.1f : 1.0f;
        const Vec2 wheel{static_cast<f32>(ev.scrollingDeltaX) * scale, static_cast<f32>(ev.scrollingDeltaY) * scale};
        m_impl->sys->post(makeWheel(wheel, {static_cast<f32>(pt.x), static_cast<f32>(pt.y)}, 0, wid));
        return true;
    }
    default:
        return false;
    }
}

void CocoaBackend::handleTextInsert(WindowId window, std::string_view utf8, Timestamp t) {
    if (m_impl->sys && !utf8.empty()) {
        m_impl->sys->postText(EventType::TextInput, utf8, window, t);
    }
}

void CocoaBackend::handleMarkedText(WindowId window, std::string_view utf8, i16 cursor, u16 targetStart, u16 targetLength,
                                    Timestamp t) {
    if (m_impl->sys) {
        m_impl->sys->postText(EventType::CompositionUpdate, utf8, window, t, cursor, targetStart, targetLength);
    }
}

void CocoaBackend::handleUnmarkText(WindowId window, Timestamp t) {
    if (m_impl->sys) {
        InputEvent e{};
        e.type = EventType::CompositionCancel;
        e.window = window;
        e.timestamp = t;
        m_impl->sys->post(e);
    }
}

} // namespace afferoryta
