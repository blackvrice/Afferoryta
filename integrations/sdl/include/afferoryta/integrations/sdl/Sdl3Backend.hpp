#pragma once
// SDL3 백엔드 (선택 통합, 헤더 전용). SDL3 를 쓰는 애플리케이션이 SDL 이벤트를 Afferoryta 로 넘긴다 — SDL 이 지원하는
// 모든 운영체제 (Windows · Linux X11/Wayland · macOS) 에서 동작한다. Afferoryta 자체는 SDL 에 의존하지 않는다:
// 이 헤더를 포함하는 애플리케이션이 SDL3 를 링크한다 (<SDL3/SDL.h> 를 먼저 또는 이 헤더가 포함).
//
//   auto sdl = std::make_unique<afferoryta::Sdl3Backend>();
//   auto* sdlBackend = sdl.get();
//   input.setBackend(std::move(sdl));
//   auto win = input.registerWindow({.native = {NativeWindowKind::Sdl, sdlWindow}});
//   SDL_Event ev; while (SDL_PollEvent(&ev)) sdlBackend->handleEvent(ev);
//   input.update();
//
// 구현: 키 (SDL_Scancode = USB HID 사용 번호 → 물리 키), 텍스트 · IME 조합 (TEXT_EDITING → Composition*), 마우스 · 휠 ·
// 상대 마우스, 게임패드 (SDL_Gamepad: 버튼 · 축 · 핫플러그 · 진동 · 트리거 진동 · 배터리), 터치 (FINGER_*), 펜 (PEN_*), 포커스 ·
// 크기 · 배율, 커서 숨김/가두기/잠금 (SDL_SetWindowRelativeMouseMode), 텍스트 입력 영역 (SDL_SetTextInputArea).
// 검증: Windows 에서 SDL 3.5 헤더로 컴파일 확인만 했다 (실제 SDL 실행 · Linux/macOS 실행은 검증하지 않음 — docs/PLATFORM_SUPPORT.md).

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/KeyMaps.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

class Sdl3Backend final : public InputBackend {
public:
    Sdl3Backend() = default;
    ~Sdl3Backend() override {
        for (auto& p : m_pads) {
            if (p.handle) {
                SDL_CloseGamepad(p.handle);
            }
        }
    }

    [[nodiscard]] std::string_view name() const noexcept override { return "sdl3"; }
    [[nodiscard]] CapabilitySet capabilities() const noexcept override {
        return CapabilitySet{Capability::Keyboard,          Capability::TextInput,          Capability::ImeComposition,
                             Capability::ImeCandidateWindow, Capability::MouseAbsolute,      Capability::MouseRaw,
                             Capability::MouseHighResWheel, Capability::MouseHorizontalWheel, Capability::CursorHide,
                             Capability::CursorConfine,     Capability::CursorLock,         Capability::Gamepad,
                             Capability::GamepadHotPlug,    Capability::GamepadRumble,      Capability::GamepadTriggerRumble,
                             Capability::GamepadBattery,    Capability::Touch,              Capability::TouchPressure,
                             Capability::Pen,               Capability::PenPressure,        Capability::PenTilt,
                             Capability::PenRotation,       Capability::PenEraser,          Capability::PenHover};
    }
    Status attach(InputSystem& system) override {
        m_sys = &system;
        return InputBackend::attach(system);
    }
    void detach() override {
        for (auto& p : m_pads) {
            if (p.handle) {
                if (m_sys && p.device.valid()) {
                    m_sys->disconnectDevice(p.device);
                }
                SDL_CloseGamepad(p.handle);
            }
        }
        m_pads.clear();
        m_sys = nullptr;
        InputBackend::detach();
    }
    Status registerWindow(WindowId id, const NativeWindow& native) override {
        if (native.kind != NativeWindowKind::Sdl || !native.handle) {
            return makeError(ErrorCode::InvalidArgument, "sdl3: NativeWindow must be an SDL_Window* (kind Sdl)");
        }
        m_windows.push_back({id, static_cast<SDL_Window*>(native.handle)});
        return {};
    }
    void unregisterWindow(WindowId id) override {
        std::erase_if(m_windows, [&](const Win& w) { return w.id == id; });
    }
    Status setCursorMode(WindowId window, CursorMode mode) override {
        SDL_Window* w = windowOf(window);
        if (!w) {
            return makeError(ErrorCode::NotFound, "sdl3: window not registered");
        }
        SDL_SetWindowRelativeMouseMode(w, mode == CursorMode::Locked);
        SDL_SetWindowMouseGrab(w, mode == CursorMode::Confined || mode == CursorMode::Locked);
        if (mode == CursorMode::Hidden || mode == CursorMode::Locked) {
            SDL_HideCursor();
        } else {
            SDL_ShowCursor();
        }
        return {};
    }
    Status setTextInputEnabled(WindowId window, bool enabled) override {
        for (const Win& w : m_windows) {
            if (window.valid() && w.id != window) {
                continue;
            }
            const bool ok = enabled ? SDL_StartTextInput(w.window) : SDL_StopTextInput(w.window);
            if (!ok) {
                return makeError(ErrorCode::SystemError, SDL_GetError());
            }
        }
        if (!enabled) {
            m_composing = false;
        }
        return {};
    }
    Status setTextInputRect(WindowId window, Rect rect) override {
        SDL_Window* w = windowOf(window);
        if (!w) {
            return makeError(ErrorCode::NotFound, "sdl3: window not registered");
        }
        const SDL_Rect r{static_cast<int>(rect.x), static_cast<int>(rect.y), static_cast<int>(rect.width), static_cast<int>(rect.height)};
        SDL_SetTextInputArea(w, &r, 0);
        return {};
    }
    [[nodiscard]] CapabilitySet hapticCapabilities(u8 slot) const noexcept override {
        for (const Pad& p : m_pads) {
            if (p.handle && m_sys && m_sys->gamepadSlotOf(p.device) == slot) {
                CapabilitySet c;
                const SDL_PropertiesID props = SDL_GetGamepadProperties(p.handle);
                if (SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false)) {
                    c.set(Capability::GamepadRumble);
                }
                if (SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_TRIGGER_RUMBLE_BOOLEAN, false)) {
                    c.set(Capability::GamepadTriggerRumble);
                }
                return c;
            }
        }
        return {};
    }
    Status setMotors(u8 slot, const HapticEffect& e) override {
        for (const Pad& p : m_pads) {
            if (p.handle && m_sys && m_sys->gamepadSlotOf(p.device) == slot) {
                const auto u16of = [](f32 v) { return static_cast<Uint16>(std::clamp(v, 0.f, 1.f) * 65535.f); };
                // 지속 시간은 HapticController 가 관리한다 → 넉넉히 주고 멈출 때 0 을 보낸다
                const Uint32 ms = 10000;
                if (!SDL_RumbleGamepad(p.handle, u16of(e.lowFrequency), u16of(e.highFrequency), ms)) {
                    return makeError(ErrorCode::Unsupported, SDL_GetError());
                }
                // 트리거 진동: 지원하지 않는 패드면 SDL 이 실패를 돌려준다 (HapticController 가 미리 Capability 로 거른다)
                (void)SDL_RumbleGamepadTriggers(p.handle, u16of(e.leftTrigger), u16of(e.rightTrigger), ms);
                return {};
            }
        }
        return makeError(ErrorCode::NotFound, "sdl3: no gamepad in this slot");
    }

    // SDL 이벤트 하나. 처리했으면 true
    bool handleEvent(const SDL_Event& ev) {
        if (!m_sys) {
            return false;
        }
        switch (ev.type) {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            const Key k = hid::keyFromUsage(static_cast<u32>(ev.key.scancode));
            if (k == Key::Unknown) {
                return false;
            }
            InputEvent e = makeKeyEvent(ev.key.down, k, 0, mods(ev.key.mod), ev.key.repeat, windowId(ev.key.windowID));
            e.payload.key.scancode = static_cast<u32>(ev.key.scancode);
            e.payload.key.nativeKey = static_cast<u32>(ev.key.key);
            e.payload.key.locks = static_cast<u8>(((ev.key.mod & SDL_KMOD_CAPS) ? LockState::kCapsLock : 0) |
                                                  ((ev.key.mod & SDL_KMOD_NUM) ? LockState::kNumLock : 0));
            const SDL_Keycode kc = ev.key.key;
            e.payload.key.logical = (kc >= 0x20 && kc < 0x110000 && !(kc & SDLK_SCANCODE_MASK)) ? static_cast<char32_t>(kc) : 0;
            m_sys->post(e);
            return true;
        }
        case SDL_EVENT_TEXT_INPUT: {
            const WindowId w = windowId(ev.text.windowID);
            if (m_composing) {
                m_sys->postText(EventType::CompositionCommit, ev.text.text ? ev.text.text : "", w);
                m_composing = false;
            } else if (ev.text.text && *ev.text.text) {
                m_sys->postText(EventType::TextInput, ev.text.text, w);
            }
            return true;
        }
        case SDL_EVENT_TEXT_EDITING: {
            const WindowId w = windowId(ev.edit.windowID);
            const std::string_view t = ev.edit.text ? ev.edit.text : "";
            if (t.empty()) {
                if (m_composing) {
                    InputEvent c{};
                    c.type = EventType::CompositionCancel;
                    c.window = w;
                    c.payload.text.cursor = -1;
                    m_sys->post(c);
                    m_composing = false;
                }
                return true;
            }
            if (!m_composing) {
                InputEvent s{};
                s.type = EventType::CompositionStart;
                s.window = w;
                s.payload.text.cursor = -1;
                m_sys->post(s);
                m_composing = true;
            }
            const i16 cursor = static_cast<i16>(std::clamp<Sint32>(ev.edit.start, -1, 0x7FFF));
            const u16 len = static_cast<u16>(std::clamp<Sint32>(ev.edit.length, 0, 0xFFFF));
            m_sys->postText(EventType::CompositionUpdate, t, w, 0, cursor, static_cast<u16>(std::max(cursor, i16{0})), len);
            return true;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            const WindowId w = windowId(ev.motion.windowID);
            m_sys->post(makeMouseMove({ev.motion.x, ev.motion.y}, {ev.motion.xrel, ev.motion.yrel}, 0, w, mouseDevice(ev.motion.which)));
            m_sys->post(makeMouseRaw({ev.motion.xrel, ev.motion.yrel}, 0, mouseDevice(ev.motion.which)));
            return true;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            MouseButton b = MouseButton::Left;
            switch (ev.button.button) {
            case SDL_BUTTON_LEFT: b = MouseButton::Left; break;
            case SDL_BUTTON_MIDDLE: b = MouseButton::Middle; break;
            case SDL_BUTTON_RIGHT: b = MouseButton::Right; break;
            case SDL_BUTTON_X1: b = MouseButton::X1; break;
            case SDL_BUTTON_X2: b = MouseButton::X2; break;
            default: return false;
            }
            m_sys->post(makeMouseButton(ev.button.down, b, {ev.button.x, ev.button.y}, 0, ev.button.clicks, windowId(ev.button.windowID),
                                        mouseDevice(ev.button.which)));
            return true;
        }
        case SDL_EVENT_MOUSE_WHEEL: {
            f32 x = ev.wheel.x;
            f32 y = ev.wheel.y;
            if (ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) {
                x = -x;
                y = -y;
            }
            m_sys->post(makeWheel({x, y}, {ev.wheel.mouse_x, ev.wheel.mouse_y}, 0, windowId(ev.wheel.windowID), mouseDevice(ev.wheel.which)));
            return true;
        }
        case SDL_EVENT_GAMEPAD_ADDED:
            addPad(ev.gdevice.which);
            return true;
        case SDL_EVENT_GAMEPAD_REMOVED:
            removePad(ev.gdevice.which);
            return true;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP: {
            Pad* p = pad(ev.gbutton.which);
            const u8 slot = p ? m_sys->gamepadSlotOf(p->device) : u8{0xFF};
            const GamepadButton b = padButton(ev.gbutton.button);
            if (slot == 0xFF || b == GamepadButton::Count) {
                return false;
            }
            m_sys->post(makeGamepadButton(ev.gbutton.down, slot, b, 0, p->device));
            return true;
        }
        case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
            Pad* p = pad(ev.gaxis.which);
            const u8 slot = p ? m_sys->gamepadSlotOf(p->device) : u8{0xFF};
            if (slot == 0xFF || ev.gaxis.axis >= 6) {
                return false;
            }
            f32 v = ev.gaxis.value < 0 ? static_cast<f32>(ev.gaxis.value) / 32768.f : static_cast<f32>(ev.gaxis.value) / 32767.f;
            if (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY || ev.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTY) {
                v = -v; // SDL: 아래 = 양수 → Afferoryta: 위 = 양수
            }
            m_sys->post(makeGamepadAxis(slot, static_cast<GamepadAxis>(ev.gaxis.axis), v, 0, p->device));
            return true;
        }
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED: {
            const EventType t = ev.type == SDL_EVENT_FINGER_DOWN   ? EventType::TouchBegin
                                : ev.type == SDL_EVENT_FINGER_UP   ? EventType::TouchEnd
                                : ev.type == SDL_EVENT_FINGER_MOTION ? EventType::TouchMove
                                                                     : EventType::TouchCancel;
            Vec2 size{1.f, 1.f};
            if (SDL_Window* sw = SDL_GetWindowFromID(ev.tfinger.windowID)) {
                int w = 0;
                int h = 0;
                SDL_GetWindowSize(sw, &w, &h);
                size = {static_cast<f32>(w), static_cast<f32>(h)};
            }
            m_sys->post(makeTouch(t, static_cast<u64>(ev.tfinger.fingerID), {ev.tfinger.x * size.x, ev.tfinger.y * size.y}, 0,
                                  ev.tfinger.pressure, windowId(ev.tfinger.windowID)));
            return true;
        }
        case SDL_EVENT_PEN_PROXIMITY_IN:
            m_pen = {};
            m_sys->post(makePen(EventType::PenEnter, m_pen, 0, windowId(ev.pproximity.windowID)));
            return true;
        case SDL_EVENT_PEN_PROXIMITY_OUT:
            m_sys->post(makePen(EventType::PenLeave, m_pen, 0, windowId(ev.pproximity.windowID)));
            return true;
        case SDL_EVENT_PEN_MOTION:
            m_pen.position = {ev.pmotion.x, ev.pmotion.y};
            m_sys->post(makePen(EventType::PenMove, m_pen, 0, windowId(ev.pmotion.windowID)));
            return true;
        case SDL_EVENT_PEN_DOWN:
        case SDL_EVENT_PEN_UP:
            m_pen.position = {ev.ptouch.x, ev.ptouch.y};
            m_pen.eraser = ev.ptouch.eraser;
            m_sys->post(makePen(ev.ptouch.down ? EventType::PenDown : EventType::PenUp, m_pen, 0, windowId(ev.ptouch.windowID)));
            return true;
        case SDL_EVENT_PEN_BUTTON_DOWN:
        case SDL_EVENT_PEN_BUTTON_UP: {
            const u8 bit = static_cast<u8>(1u << ((ev.pbutton.button > 0 ? ev.pbutton.button - 1 : 0) & 7));
            m_pen.buttons = ev.pbutton.down ? static_cast<u8>(m_pen.buttons | bit) : static_cast<u8>(m_pen.buttons & ~bit);
            m_sys->post(makePen(EventType::PenMove, m_pen, 0, windowId(ev.pbutton.windowID)));
            return true;
        }
        case SDL_EVENT_PEN_AXIS:
            switch (ev.paxis.axis) {
            case SDL_PEN_AXIS_PRESSURE: m_pen.pressure = ev.paxis.value; break;
            case SDL_PEN_AXIS_XTILT: m_pen.tiltX = ev.paxis.value; break;
            case SDL_PEN_AXIS_YTILT: m_pen.tiltY = ev.paxis.value; break;
            case SDL_PEN_AXIS_ROTATION: m_pen.rotation = ev.paxis.value < 0.f ? ev.paxis.value + 360.f : ev.paxis.value; break;
            default: return false;
            }
            m_sys->post(makePen(EventType::PenMove, m_pen, 0, windowId(ev.paxis.windowID)));
            return true;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            m_sys->post(makeFocus(ev.type == SDL_EVENT_WINDOW_FOCUS_GAINED, windowId(ev.window.windowID), 0));
            return true;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: {
            SDL_Window* sw = SDL_GetWindowFromID(ev.window.windowID);
            if (!sw) {
                return false;
            }
            int pw = 0;
            int ph = 0;
            SDL_GetWindowSizeInPixels(sw, &pw, &ph);
            InputEvent e{};
            e.type = EventType::WindowResized;
            e.window = windowId(ev.window.windowID);
            e.payload.resize.physicalSize = {static_cast<f32>(pw), static_cast<f32>(ph)};
            e.payload.resize.contentScale = SDL_GetWindowDisplayScale(sw);
            m_sys->post(e);
            return true;
        }
        default:
            return false;
        }
    }

    // 매 프레임 (선택): 배터리 상태
    void poll(Timestamp now) override {
        if (!m_sys || now < m_nextBattery) {
            return;
        }
        m_nextBattery = now + static_cast<Timestamp>(seconds(5));
        for (Pad& p : m_pads) {
            const u8 slot = m_sys->gamepadSlotOf(p.device);
            if (!p.handle || slot == 0xFF) {
                continue;
            }
            int percent = -1;
            const SDL_PowerState ps = SDL_GetGamepadPowerInfo(p.handle, &percent);
            BatteryStatus b;
            b.charging = ps == SDL_POWERSTATE_CHARGING;
            if (ps == SDL_POWERSTATE_NO_BATTERY) {
                b.level = BatteryLevel::Wired;
            } else if (percent >= 0) {
                b.level = percent <= 5 ? BatteryLevel::Empty : percent <= 30 ? BatteryLevel::Low : percent <= 70 ? BatteryLevel::Medium : BatteryLevel::Full;
            }
            if (!(b == p.battery)) {
                p.battery = b;
                InputEvent e{};
                e.type = EventType::GamepadBattery;
                e.device = p.device;
                e.payload.gamepadBattery.slot = slot;
                e.payload.gamepadBattery.level = b.level;
                e.payload.gamepadBattery.charging = b.charging;
                m_sys->post(e);
            }
        }
    }

private:
    struct Win {
        WindowId id;
        SDL_Window* window = nullptr;
    };
    struct Pad {
        SDL_JoystickID id = 0;
        SDL_Gamepad* handle = nullptr;
        DeviceId device;
        BatteryStatus battery;
    };

    static Modifiers mods(SDL_Keymod m) noexcept {
        u8 b = 0;
        if (m & SDL_KMOD_SHIFT) b |= Modifiers::kShift;
        if (m & SDL_KMOD_CTRL) b |= Modifiers::kCtrl;
        if (m & SDL_KMOD_ALT) b |= Modifiers::kAlt;
        if (m & SDL_KMOD_GUI) b |= Modifiers::kSuper;
        return Modifiers{b};
    }
    static GamepadButton padButton(Uint8 b) noexcept {
        switch (b) {
        case SDL_GAMEPAD_BUTTON_SOUTH: return GamepadButton::South;
        case SDL_GAMEPAD_BUTTON_EAST: return GamepadButton::East;
        case SDL_GAMEPAD_BUTTON_WEST: return GamepadButton::West;
        case SDL_GAMEPAD_BUTTON_NORTH: return GamepadButton::North;
        case SDL_GAMEPAD_BUTTON_BACK: return GamepadButton::Back;
        case SDL_GAMEPAD_BUTTON_GUIDE: return GamepadButton::Guide;
        case SDL_GAMEPAD_BUTTON_START: return GamepadButton::Start;
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: return GamepadButton::LeftStick;
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return GamepadButton::RightStick;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return GamepadButton::LeftShoulder;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return GamepadButton::RightShoulder;
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return GamepadButton::DpadUp;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return GamepadButton::DpadDown;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return GamepadButton::DpadLeft;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return GamepadButton::DpadRight;
        case SDL_GAMEPAD_BUTTON_MISC1: return GamepadButton::Misc1;
        case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1: return GamepadButton::Paddle1;
        case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1: return GamepadButton::Paddle2;
        case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2: return GamepadButton::Paddle3;
        case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2: return GamepadButton::Paddle4;
        case SDL_GAMEPAD_BUTTON_TOUCHPAD: return GamepadButton::Touchpad;
        default: return GamepadButton::Count;
        }
    }
    WindowId windowId(SDL_WindowID id) const noexcept {
        SDL_Window* w = SDL_GetWindowFromID(id);
        for (const Win& x : m_windows) {
            if (x.window == w) {
                return x.id;
            }
        }
        return {};
    }
    SDL_Window* windowOf(WindowId id) const noexcept {
        for (const Win& x : m_windows) {
            if (x.id == id) {
                return x.window;
            }
        }
        return nullptr;
    }
    DeviceId mouseDevice(SDL_MouseID) const noexcept { return {}; } // SDL 의 마우스 ID → 장치 등록은 하지 않는다 (0.1.0)
    Pad* pad(SDL_JoystickID id) noexcept {
        for (Pad& p : m_pads) {
            if (p.id == id) {
                return &p;
            }
        }
        return nullptr;
    }
    void addPad(SDL_JoystickID id) {
        if (pad(id)) {
            return;
        }
        SDL_Gamepad* g = SDL_OpenGamepad(id);
        if (!g) {
            return;
        }
        DeviceInfo info;
        info.type = DeviceType::Gamepad;
        const char* n = SDL_GetGamepadName(g);
        info.name = n ? n : "SDL Gamepad";
        info.backend = "sdl3";
        info.vendorId = SDL_GetGamepadVendor(g);
        info.productId = SDL_GetGamepadProduct(g);
        const char* serial = SDL_GetGamepadSerial(g);
        info.persistentKey = std::string("sdl:") + std::to_string(info.vendorId) + ":" + std::to_string(info.productId) + ":" +
                             (serial ? serial : std::to_string(id));
        info.capabilities = CapabilitySet{Capability::Gamepad, Capability::GamepadHotPlug, Capability::GamepadBattery};
        const SDL_PropertiesID props = SDL_GetGamepadProperties(g);
        if (SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false)) {
            info.capabilities.set(Capability::GamepadRumble);
        }
        if (SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_TRIGGER_RUMBLE_BOOLEAN, false)) {
            info.capabilities.set(Capability::GamepadTriggerRumble);
        }
        m_pads.push_back({id, g, m_sys->connectDevice(std::move(info)), {}});
    }
    void removePad(SDL_JoystickID id) {
        for (auto it = m_pads.begin(); it != m_pads.end(); ++it) {
            if (it->id == id) {
                if (it->device.valid()) {
                    m_sys->disconnectDevice(it->device);
                }
                SDL_CloseGamepad(it->handle);
                m_pads.erase(it);
                return;
            }
        }
    }

    InputSystem* m_sys = nullptr;
    std::vector<Win> m_windows;
    std::vector<Pad> m_pads;
    bool m_composing = false;
    PenSample m_pen;
    Timestamp m_nextBattery = 0;
};

} // namespace afferoryta
