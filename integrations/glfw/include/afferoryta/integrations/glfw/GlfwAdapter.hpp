#pragma once
// GLFW 어댑터 (선택 통합, 헤더 전용). GLFW 헤더 · 라이브러리에 의존하지 않는다 — GLFW 콜백이 넘겨주는 정수를 그대로 받는다
// (GLFW 3.3/3.4 의 GLFW_KEY_* · GLFW_PRESS 값은 ABI 상수라 바뀌지 않는다).
//
//   afferoryta::GlfwAdapter glfwInput(input, windowId);
//   glfwSetWindowUserPointer(win, &glfwInput);
//   glfwSetKeyCallback(win, [](GLFWwindow* w, int k, int sc, int a, int m) {
//       static_cast<afferoryta::GlfwAdapter*>(glfwGetWindowUserPointer(w))->onKey(k, sc, a, m); });
//   … onChar · onCursorPos · onMouseButton · onScroll · onFocus · onCursorEnter · onContentScale · onFramebufferSize
//   // 게임패드 (매 프레임): GLFWgamepadstate s; if (glfwGetGamepadState(jid, &s)) glfwInput.pollGamepad(jid, s.buttons, s.axes);
//
// 제한: GLFW 는 IME 조합 문자열을 주지 않는다 (확정 문자만 onChar) → 조합 표시가 필요하면 Win32Backend · SDL3 어댑터를 쓴다.
// 상대 마우스: GLFW_CURSOR_DISABLED + glfwRawMouseMotionSupported 일 때 onCursorPos 의 차이가 원 이동이 된다 (rawMotionFromCursor).

#include <array>

#include <afferoryta/input/InputSystem.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

namespace glfw {

[[nodiscard]] inline Key keyFromGlfw(int k) noexcept {
    if (k >= 65 && k <= 90) {
        return static_cast<Key>(static_cast<int>(Key::A) + (k - 65));
    }
    if (k >= 48 && k <= 57) {
        return static_cast<Key>(static_cast<int>(Key::Digit0) + (k - 48));
    }
    if (k >= 290 && k <= 313) {
        return static_cast<Key>(static_cast<int>(Key::F1) + (k - 290)); // F1..F24
    }
    if (k >= 321 && k <= 329) {
        return static_cast<Key>(static_cast<int>(Key::Kp1) + (k - 321));
    }
    switch (k) {
    case 32: return Key::Space;
    case 39: return Key::Apostrophe;
    case 44: return Key::Comma;
    case 45: return Key::Minus;
    case 46: return Key::Period;
    case 47: return Key::Slash;
    case 59: return Key::Semicolon;
    case 61: return Key::Equal;
    case 91: return Key::LeftBracket;
    case 92: return Key::Backslash;
    case 93: return Key::RightBracket;
    case 96: return Key::Grave;
    case 161: return Key::NonUsBackslash; // WORLD_1
    case 256: return Key::Escape;
    case 257: return Key::Enter;
    case 258: return Key::Tab;
    case 259: return Key::Backspace;
    case 260: return Key::Insert;
    case 261: return Key::Delete;
    case 262: return Key::Right;
    case 263: return Key::Left;
    case 264: return Key::Down;
    case 265: return Key::Up;
    case 266: return Key::PageUp;
    case 267: return Key::PageDown;
    case 268: return Key::Home;
    case 269: return Key::End;
    case 280: return Key::CapsLock;
    case 281: return Key::ScrollLock;
    case 282: return Key::NumLock;
    case 283: return Key::PrintScreen;
    case 284: return Key::Pause;
    case 320: return Key::Kp0;
    case 330: return Key::KpDecimal;
    case 331: return Key::KpDivide;
    case 332: return Key::KpMultiply;
    case 333: return Key::KpSubtract;
    case 334: return Key::KpAdd;
    case 335: return Key::KpEnter;
    case 336: return Key::KpEqual;
    case 340: return Key::LeftShift;
    case 341: return Key::LeftCtrl;
    case 342: return Key::LeftAlt;
    case 343: return Key::LeftSuper;
    case 344: return Key::RightShift;
    case 345: return Key::RightCtrl;
    case 346: return Key::RightAlt;
    case 347: return Key::RightSuper;
    case 348: return Key::Menu;
    default: return Key::Unknown;
    }
}

[[nodiscard]] inline Modifiers modsFromGlfw(int m) noexcept {
    u8 b = 0;
    if (m & 0x1) b |= Modifiers::kShift;
    if (m & 0x2) b |= Modifiers::kCtrl;
    if (m & 0x4) b |= Modifiers::kAlt;
    if (m & 0x8) b |= Modifiers::kSuper;
    return Modifiers{b};
}

[[nodiscard]] inline u8 locksFromGlfw(int m) noexcept {
    u8 b = 0;
    if (m & 0x10) b |= LockState::kCapsLock;
    if (m & 0x20) b |= LockState::kNumLock;
    return b;
}

} // namespace glfw

class GlfwAdapter {
public:
    GlfwAdapter(InputSystem& input, WindowId window) noexcept : m_input(&input), m_window(window) {}
    ~GlfwAdapter() {
        for (auto& p : m_pads) {
            if (p.device.valid()) {
                m_input->disconnectDevice(p.device);
            }
        }
    }
    GlfwAdapter(const GlfwAdapter&) = delete;
    GlfwAdapter& operator=(const GlfwAdapter&) = delete;

    // 상대 마우스 모드 (GLFW_CURSOR_DISABLED) 에서 커서 차이를 MouseRawMotion 으로도 보낸다
    void setRawMotionFromCursor(bool on) noexcept { m_rawFromCursor = on; }
    void setContentScale(f32 s) noexcept { m_scale = s > 0.f ? s : 1.f; }

    void onKey(int key, int scancode, int action, int mods) {
        const Key k = glfw::keyFromGlfw(key);
        if (k == Key::Unknown) {
            return;
        }
        InputEvent e = makeKeyEvent(action != 0, k, 0, glfw::modsFromGlfw(mods), action == 2, m_window);
        e.payload.key.locks = glfw::locksFromGlfw(mods);
        e.payload.key.scancode = static_cast<u32>(scancode);
        e.payload.key.nativeKey = static_cast<u32>(key);
        m_input->post(e);
    }
    void onChar(unsigned int codepoint) {
        if (!m_input->textInputActive() || codepoint < 0x20 || codepoint == 0x7F) {
            return;
        }
        char buf[4];
        usize n = 0;
        const char32_t c = codepoint;
        if (c < 0x80) {
            buf[n++] = static_cast<char>(c);
        } else if (c < 0x800) {
            buf[n++] = static_cast<char>(0xC0 | (c >> 6));
            buf[n++] = static_cast<char>(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            buf[n++] = static_cast<char>(0xE0 | (c >> 12));
            buf[n++] = static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            buf[n++] = static_cast<char>(0x80 | (c & 0x3F));
        } else if (c < 0x110000) {
            buf[n++] = static_cast<char>(0xF0 | (c >> 18));
            buf[n++] = static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            buf[n++] = static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            buf[n++] = static_cast<char>(0x80 | (c & 0x3F));
        }
        m_input->postText(EventType::TextInput, std::string_view(buf, n), m_window);
    }
    // GLFW 커서 좌표 = 창 좌표 (화면 좌표 단위 — 논리)
    void onCursorPos(double x, double y) {
        const Vec2 p{static_cast<f32>(x), static_cast<f32>(y)};
        const Vec2 d = m_hasLast ? p - m_last : Vec2{};
        m_last = p;
        m_hasLast = true;
        m_input->post(makeMouseMove(p, d, 0, m_window));
        if (m_rawFromCursor && (d.x != 0.f || d.y != 0.f)) {
            m_input->post(makeMouseRaw(d, 0));
        }
    }
    void onMouseButton(int button, int action, int mods) {
        (void)mods;
        if (button < 0 || button > 4) {
            return;
        }
        constexpr MouseButton map[] = {MouseButton::Left, MouseButton::Right, MouseButton::Middle, MouseButton::X1, MouseButton::X2};
        const bool down = action != 0;
        u8 clicks = 1;
        if (down) {
            clicks = m_clicks.onPress(map[button], m_last, m_input->now());
        }
        m_input->post(makeMouseButton(down, map[button], m_last, 0, clicks, m_window));
    }
    void onScroll(double dx, double dy) {
        m_input->post(makeWheel({static_cast<f32>(dx), static_cast<f32>(dy)}, m_last, 0, m_window));
    }
    void onFocus(int focused) { m_input->post(makeFocus(focused != 0, m_window, 0)); }
    void onCursorEnter(int entered) {
        InputEvent e{};
        e.type = entered ? EventType::MouseEnter : EventType::MouseLeave;
        e.window = m_window;
        e.payload.mouseMove.position = m_last;
        if (!entered) {
            m_hasLast = false;
        }
        m_input->post(e);
    }
    void onFramebufferSize(int w, int h) {
        InputEvent e{};
        e.type = EventType::WindowResized;
        e.window = m_window;
        e.payload.resize.physicalSize = {static_cast<f32>(w), static_cast<f32>(h)};
        e.payload.resize.contentScale = m_scale;
        m_input->post(e);
    }
    void onContentScale(float xs, float ys) {
        (void)ys;
        m_scale = xs > 0.f ? xs : 1.f;
    }

    // glfwJoystickPresent/glfwJoystickIsGamepad 가 참인 jid 로. buttons[15] · axes[6] (GLFWgamepadstate 배치)
    void pollGamepad(int jid, const unsigned char* buttons, const float* axes, const char* name = nullptr) {
        if (jid < 0 || jid >= static_cast<int>(m_pads.size()) || !buttons || !axes) {
            return;
        }
        Pad& p = m_pads[static_cast<usize>(jid)];
        if (!p.device.valid()) {
            DeviceInfo info;
            info.type = DeviceType::Gamepad;
            info.name = name ? name : "GLFW Gamepad";
            info.persistentKey = "glfw:" + std::to_string(jid);
            info.backend = "glfw";
            info.capabilities = CapabilitySet{Capability::Gamepad, Capability::GamepadHotPlug};
            p.device = m_input->connectDevice(std::move(info));
            p.buttons = {};
            p.axes = {0.f, 0.f, 0.f, 0.f, -1.f, -1.f};
        }
        const u8 slot = m_input->gamepadSlotOf(p.device);
        if (slot == 0xFF) {
            return;
        }
        // GLFW: A B X Y LB RB Back Start Guide LThumb RThumb Up Right Down Left
        constexpr GamepadButton map[15] = {GamepadButton::South,     GamepadButton::East,        GamepadButton::West,
                                           GamepadButton::North,     GamepadButton::LeftShoulder, GamepadButton::RightShoulder,
                                           GamepadButton::Back,      GamepadButton::Start,       GamepadButton::Guide,
                                           GamepadButton::LeftStick, GamepadButton::RightStick,  GamepadButton::DpadUp,
                                           GamepadButton::DpadRight, GamepadButton::DpadDown,    GamepadButton::DpadLeft};
        for (usize i = 0; i < 15; ++i) {
            const bool now = buttons[i] != 0;
            if (now != (p.buttons[i] != 0)) {
                m_input->post(makeGamepadButton(now, slot, map[i], 0, p.device));
                p.buttons[i] = buttons[i];
            }
        }
        // 축: LX LY RX RY LT RT. GLFW 의 Y 는 아래 = 양수, 트리거 −1..1 → Afferoryta: Y 위 = 양수, 트리거 0..1
        for (usize i = 0; i < 6; ++i) {
            if (axes[i] == p.axes[i]) {
                continue;
            }
            p.axes[i] = axes[i];
            f32 v = axes[i];
            if (i == 1 || i == 3) {
                v = -v;
            } else if (i >= 4) {
                v = (v + 1.f) * 0.5f;
            }
            m_input->post(makeGamepadAxis(slot, static_cast<GamepadAxis>(i), v, 0, p.device));
        }
    }
    // GLFW_DISCONNECTED (0x40002) 콜백에서
    void onJoystickDisconnected(int jid) {
        if (jid < 0 || jid >= static_cast<int>(m_pads.size())) {
            return;
        }
        Pad& p = m_pads[static_cast<usize>(jid)];
        if (p.device.valid()) {
            m_input->disconnectDevice(p.device);
        }
        p = Pad{};
    }

private:
    struct Pad {
        DeviceId device;
        std::array<unsigned char, 15> buttons{};
        std::array<f32, 6> axes{};
    };
    InputSystem* m_input;
    WindowId m_window;
    Vec2 m_last;
    bool m_hasLast = false;
    bool m_rawFromCursor = false;
    f32 m_scale = 1.f;
    ClickTracker m_clicks;
    std::array<Pad, 16> m_pads{};
};

} // namespace afferoryta
