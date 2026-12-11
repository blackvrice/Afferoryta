// GLFW 어댑터: GLFW 없이 콜백 정수로 검증 (GLFW_KEY_* · GLFW_PRESS 값은 GLFW 3.x ABI 상수)
#include <doctest/doctest.h>

#include <afferoryta/integrations/glfw/GlfwAdapter.hpp>

#include "../support/TestInput.hpp"

using namespace afferoryta;

TEST_CASE("GLFW adapter: keys, mouse, scroll, focus, gamepad") {
    test::TestInput t;
    const WindowId w = *t.input.registerWindow({.native = {NativeWindowKind::Glfw, nullptr}});
    GlfwAdapter a(t.input, w);
    a.onFocus(1);
    a.onKey(87 /*GLFW_KEY_W*/, 17, 1 /*PRESS*/, 0x1 /*SHIFT*/);
    a.onCursorPos(10.0, 20.0);
    a.onMouseButton(0 /*LEFT*/, 1, 0);
    a.onScroll(0.0, -1.0);
    t.frame();
    const InputSnapshot& s = t.input.frame();
    CHECK(s.keyboard.down(Key::W));
    CHECK(s.mouse.down(MouseButton::Left));
    CHECK(s.mouse.position.x == doctest::Approx(10.0));
    CHECK(s.mouse.wheel.y == doctest::Approx(-1.0));
    CHECK(t.input.focusWindow() == w);
    CHECK(glfw::keyFromGlfw(341) == Key::LeftCtrl);
    CHECK(glfw::keyFromGlfw(290) == Key::F1);

    unsigned char buttons[15] = {1};
    float axes[6] = {0.5f, 1.0f, 0.f, 0.f, 1.f, -1.f};
    a.pollGamepad(0, buttons, axes);
    t.frame();
    const u8 slot = t.input.gamepadSlotOf(t.input.gamepadDevice(0));
    REQUIRE(slot == 0);
    const GamepadState& g = t.input.frame().gamepad(0);
    CHECK(g.down(GamepadButton::South));
    CHECK(g.axes[1] == doctest::Approx(-1.f)); // GLFW 아래 = 양수 → 위 = 양수로 뒤집힘
    CHECK(g.axes[4] == doctest::Approx(1.f));  // 트리거 −1..1 → 0..1
    CHECK(g.axes[5] == doctest::Approx(0.f));
    a.onJoystickDisconnected(0);
    a.onKey(87, 17, 0 /*RELEASE*/, 0);
    t.frame();
    CHECK_FALSE(t.input.frame().gamepad(0).connected);
    CHECK_FALSE(t.input.frame().keyboard.down(Key::W));
}
