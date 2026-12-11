// 3. Input Action Mapping — 장치와 행동 분리. 가상 장치로 키보드 → 패드 전환을 보여 준다 (실제 장치 불필요)
#include <cstdio>

#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

using namespace afferoryta;

int main() {
    InputSystem input;
    ActionMap actions("Gameplay");
    const ActionId jump = actions.addAction("Jump", ActionType::Digital).bind(Key::Space).bind(GamepadButton::South);
    const ActionId move = actions.addAction("Move", ActionType::Axis2D)
                              .bindComposite(Key::W, Key::S, Key::A, Key::D)
                              .bind(GamepadStick::Left, Processor::deadZone(0.15f));
    const ActionId camera = actions.addAction("CameraRotate", ActionType::Axis2D)
                                .bind(MouseAxis::RawDelta, Processor::sensitivity(0.1f))
                                .bind(GamepadStick::Right, Processor::responseCurve(ResponseCurve::quadratic()));
    const ActionId interact = actions.addAction("Interact", ActionType::Digital).bind(Key::E).trigger(TriggerSpec::hold(milliseconds(400)));
    const ContextId ctx = input.contexts().create({.name = "Gameplay"}, std::move(actions));
    input.contexts().push(ctx);
    const ActionState& st = input.contexts().state(ctx);

    ManualClock clock;
    input.setClock([](void* u) noexcept { return static_cast<ManualClock*>(u)->now(); }, &clock);
    VirtualKeyboard kb(input);
    VirtualMouse mouse(input);
    auto frame = [&](const char* label) {
        clock.advance(milliseconds(16));
        input.update(clock.now());
        const Vec2 m = st.axis2D(move);
        const Vec2 c = st.axis2D(camera);
        std::printf("%-28s jump=%d move=(%+.2f,%+.2f) camera=(%+.2f,%+.2f) interact=%d device=%d\n", label, st.pressed(jump), m.x, m.y, c.x, c.y,
                    st.triggered(interact), static_cast<int>(st.activeDeviceGroup()));
    };
    kb.press(Key::W);
    kb.press(Key::D);
    mouse.rawMotion({20, -5});
    frame("W+D, mouse look");
    kb.press(Key::Space);
    frame("Space");
    kb.releaseAll();
    kb.press(Key::E);
    frame("E (hold starts)");
    clock.advance(milliseconds(400));
    frame("E held 400 ms");
    kb.releaseAll();
    VirtualGamepad pad(input);
    pad.setStick(GamepadStick::Left, {0.f, 1.f});
    pad.setStick(GamepadStick::Right, {0.5f, 0.f});
    pad.press(GamepadButton::South);
    frame("gamepad stick + South");
    return 0;
}
