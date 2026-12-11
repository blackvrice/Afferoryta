#pragma once
// 가상 입력 장치 (VirtualDevice 모듈): 실제 장치 없이 애플리케이션 안에서 입력을 만든다 — 자동화 테스트 · CI · 데모 · 봇.
//
//   VirtualKeyboard kb(input);           // DeviceRegistry 에 isVirtual 장치로 등록 (소멸 시 해제)
//   kb.tap(Key::Space);
//   kb.typeText("안녕");                  // TextInput 이벤트 (IME 없이 확정 문자열)
//   VirtualGamepad pad(input);           // 빈 게임패드 슬롯을 받는다
//   pad.setStick(GamepadStick::Left, {0.f, 1.f});
//   input.update();
//
// 애플리케이션 내부 전용: 이벤트는 InputSystem 의 큐로만 간다 (kFlagSynthetic). 운영체제 전역 입력 주입 (SendInput · uinput ·
// CGEventPost) 은 하지 않는다 — 다른 프로그램에 입력을 보내지 않고, 특별한 권한도 필요 없다.
// 시각: t = 0 이면 InputSystem::now() (테스트는 setClock 으로 고정). 스레드: InputSystem::post 와 같다 (아무 스레드) —
// 단, 생성 · 소멸 (장치 등록) 은 입력 스레드.

#include <string>

#include <afferoryta/input/InputSystem.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

class VirtualDevice {
public:
    VirtualDevice(InputSystem& system, DeviceType type, std::string name, CapabilitySet caps = {});
    virtual ~VirtualDevice();
    VirtualDevice(const VirtualDevice&) = delete;
    VirtualDevice& operator=(const VirtualDevice&) = delete;

    [[nodiscard]] DeviceId id() const noexcept { return m_id; }
    [[nodiscard]] bool connected() const noexcept { return m_id.valid(); }
    void disconnect(Timestamp t = 0);
    // 이 장치의 이벤트로 보낸다 (device · kFlagSynthetic 을 붙인다). 사용자 정의 장치 (Custom) 는 이것만 써도 된다.
    u64 inject(InputEvent e);
    // 대상 창 (0 = 포커스 창 / 지정 없음)
    void setWindow(WindowId w) noexcept { m_window = w; }
    [[nodiscard]] WindowId window() const noexcept { return m_window; }

protected:
    [[nodiscard]] Timestamp stamp(Timestamp t) const noexcept { return t != 0 ? t : m_system->now(); }
    InputSystem* m_system;
    DeviceId m_id;
    WindowId m_window;
};

class VirtualKeyboard final : public VirtualDevice {
public:
    explicit VirtualKeyboard(InputSystem& system, std::string name = "Virtual Keyboard");
    ~VirtualKeyboard() override;
    void press(Key k, Timestamp t = 0);
    void release(Key k, Timestamp t = 0);
    void repeat(Key k, Timestamp t = 0);
    void tap(Key k, Timestamp t = 0, Duration hold = milliseconds(1));
    // 수정자와 함께 (Ctrl+S): 수정자 누름 → 키 탭 → 수정자 뗌
    void chord(Modifiers mods, Key k, Timestamp t = 0);
    // 확정 텍스트 (TextInput 이벤트). 게임 키 이벤트는 만들지 않는다.
    void typeText(std::string_view utf8, Timestamp t = 0);
    // IME 조합 흉내 (테스트용): Start · Update · Commit · Cancel
    void compositionStart(Timestamp t = 0);
    void compositionUpdate(std::string_view utf8, i16 cursor = -1, Timestamp t = 0);
    void compositionCommit(std::string_view utf8, Timestamp t = 0);
    void compositionCancel(Timestamp t = 0);
    void releaseAll(Timestamp t = 0);
    [[nodiscard]] Modifiers modifiers() const noexcept { return m_mods; }

private:
    KeySet m_down;
    Modifiers m_mods;
};

class VirtualMouse final : public VirtualDevice {
public:
    explicit VirtualMouse(InputSystem& system, std::string name = "Virtual Mouse");
    ~VirtualMouse() override;
    void moveTo(Vec2 position, Timestamp t = 0);
    void moveBy(Vec2 delta, Timestamp t = 0); // 위치 이동 + 원 이동 (상대 마우스) 둘 다
    void rawMotion(Vec2 delta, Timestamp t = 0);
    void press(MouseButton b, Timestamp t = 0);
    void release(MouseButton b, Timestamp t = 0);
    void click(MouseButton b, Timestamp t = 0, u8 clicks = 1);
    void scroll(Vec2 delta, Timestamp t = 0);
    [[nodiscard]] Vec2 position() const noexcept { return m_pos; }

private:
    Vec2 m_pos;
    u8 m_buttons = 0;
};

class VirtualGamepad final : public VirtualDevice {
public:
    explicit VirtualGamepad(InputSystem& system, std::string name = "Virtual Gamepad", GamepadKind kind = GamepadKind::Xbox);
    [[nodiscard]] u8 slot() const noexcept;
    void press(GamepadButton b, Timestamp t = 0);
    void release(GamepadButton b, Timestamp t = 0);
    void tap(GamepadButton b, Timestamp t = 0, Duration hold = milliseconds(1));
    void setAxis(GamepadAxis a, f32 value, Timestamp t = 0);
    void setStick(GamepadStick s, Vec2 value, Timestamp t = 0);
    void setTriggers(f32 left, f32 right, Timestamp t = 0);
    void setBattery(BatteryStatus status, Timestamp t = 0);
};

class VirtualTouch final : public VirtualDevice {
public:
    explicit VirtualTouch(InputSystem& system, std::string name = "Virtual Touchscreen");
    void begin(u64 touchId, Vec2 position, f32 pressure = 1.f, Timestamp t = 0);
    void move(u64 touchId, Vec2 position, f32 pressure = 1.f, Timestamp t = 0);
    void end(u64 touchId, Vec2 position, Timestamp t = 0);
    void cancel(u64 touchId, Vec2 position, Timestamp t = 0);
};

class VirtualPen final : public VirtualDevice {
public:
    explicit VirtualPen(InputSystem& system, std::string name = "Virtual Pen");
    void enter(const PenSample& s, Timestamp t = 0);
    void move(const PenSample& s, Timestamp t = 0);
    void down(const PenSample& s, Timestamp t = 0);
    void up(const PenSample& s, Timestamp t = 0);
    void leave(Timestamp t = 0);
};

} // namespace afferoryta
