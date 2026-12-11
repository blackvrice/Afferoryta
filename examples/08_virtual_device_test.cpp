// 8. Virtual Device Test — 실제 장치 없이 입력 처리 로직을 자동 검증 (CI). 애플리케이션 내부 가상 입력 — 운영체제 입력 주입이 아니다
#include <cstdio>

#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

using namespace afferoryta;

#define EXPECT(c) do { if (!(c)) { std::printf("FAILED: %s\n", #c); return 1; } } while (0)

int main() {
    InputSystem input;
    ManualClock clock;
    input.setClock([](void* u) noexcept { return static_cast<ManualClock*>(u)->now(); }, &clock);
    ActionMap m("UI");
    const ActionId confirm = m.addAction("Confirm", ActionType::Digital).bind(Key::Enter).bind(GamepadButton::South).bind(MouseButton::Left);
    const ContextId c = input.contexts().create({.name = "UI"}, std::move(m));
    input.contexts().push(c);
    auto step = [&] { clock.advance(milliseconds(16)); input.update(clock.now()); };

    VirtualKeyboard kb(input);
    VirtualMouse mouse(input);
    VirtualGamepad pad(input);
    VirtualTouch touch(input);
    kb.tap(Key::Enter);
    step();
    EXPECT(input.contexts().state(c).pressed(confirm));
    mouse.click(MouseButton::Left);
    step();
    EXPECT(input.contexts().state(c).pressed(confirm));
    pad.press(GamepadButton::South);
    step();
    EXPECT(input.contexts().state(c).down(confirm));
    pad.release(GamepadButton::South);
    touch.begin(1, {10, 10});
    step();
    EXPECT(input.frame().touch.activeCount() == 1);
    for (const InputEvent& e : input.frameEvents()) {
        EXPECT(e.has(kFlagSynthetic) || e.type == EventType::DeviceConnected);
    }
    std::printf("virtual device test OK (%zu devices)\n", input.devices().count());
    return 0;
}
