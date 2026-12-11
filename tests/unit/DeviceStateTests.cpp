// Keyboard · Mouse · Gamepad · Touch · Pen 상태, 장치 핫플러그, 포커스 잃음, 창 · 커서, 키 맵
#include <doctest/doctest.h>

#include <afferoryta/gamepad/GamepadProcessing.hpp>
#include <afferoryta/platform/KeyMaps.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

#include "../support/TestInput.hpp"

using namespace afferoryta;

TEST_CASE("Keyboard: down / pressed / released / held / repeat / modifiers") {
    test::TestInput t;
    t.key(Key::LeftShift, true);
    t.key(Key::A, true);
    t.frame();
    const KeyboardState* k = &t.input.frame().keyboard;
    CHECK(k->down(Key::A));
    CHECK(k->pressed(Key::A));
    CHECK(k->modifiers().shift());
    CHECK(k->pressModifiers(Key::A).shift());
    CHECK(k->downCount() == 2);

    t.post(makeKeyEvent(true, Key::A, 0, {}, true)); // 자동 반복
    t.frame(milliseconds(500));
    k = &t.input.frame().keyboard;
    CHECK(k->down(Key::A));
    CHECK_FALSE(k->pressed(Key::A)); // 반복은 새 누름이 아니다
    CHECK(k->repeated(Key::A));
    CHECK(k->heldFor(Key::A, t.clock.now()) >= milliseconds(500));

    t.key(Key::A, false);
    t.frame();
    k = &t.input.frame().keyboard;
    CHECK_FALSE(k->down(Key::A));
    CHECK(k->released(Key::A));
}

TEST_CASE("Keyboard: press and release inside one frame is not lost") {
    test::TestInput t;
    t.key(Key::Space, true);
    t.key(Key::Space, false);
    t.frame();
    const KeyboardState& k = t.input.frame().keyboard;
    CHECK(k.pressed(Key::Space));
    CHECK(k.released(Key::Space));
    CHECK_FALSE(k.down(Key::Space));
}

TEST_CASE("Keyboard: duplicate KeyDown without repeat flag does not double-press") {
    test::TestInput t;
    t.key(Key::E, true);
    t.frame();
    t.key(Key::E, true); // 백엔드가 중복으로 보냄
    t.frame();
    CHECK_FALSE(t.input.frame().keyboard.pressed(Key::E));
    CHECK(t.input.frame().keyboard.down(Key::E));
}

TEST_CASE("Focus loss releases every held input (no stuck keys)") {
    test::TestInput t;
    auto win = t.input.registerWindow({});
    REQUIRE(win);
    t.post(makeFocus(true, *win, 0));
    t.key(Key::W, true);
    t.post(makeMouseButton(true, MouseButton::Right, {}, 0));
    t.frame();
    REQUIRE(t.input.frame().keyboard.down(Key::W));
    REQUIRE(t.input.focusWindow() == *win);

    t.post(makeFocus(false, *win, 0)); // Alt+Tab — KeyUp 은 오지 않는다
    t.frame();
    const InputSnapshot& s = t.input.frame();
    CHECK_FALSE(s.keyboard.down(Key::W));
    CHECK(s.keyboard.released(Key::W)); // 게임은 "뗌" 을 본다
    CHECK_FALSE(s.mouse.down(MouseButton::Right));
    CHECK_FALSE(s.hasFocus);
    CHECK_FALSE(t.input.focusWindow().valid());
}

TEST_CASE("Mouse: absolute, delta, raw, wheel, double click") {
    test::TestInput t;
    t.post(makeMouseMove({10, 20}, {10, 20}, 0));
    t.post(makeMouseMove({15, 22}, {5, 2}, 0));
    t.post(makeMouseRaw({3, -4}, 0));
    t.post(makeMouseRaw({1, 1}, 0));
    t.post(makeWheel({0, 0.5f}, {15, 22}, 0));
    t.post(makeWheel({0.25f, 0.5f}, {15, 22}, 0));
    t.post(makeMouseButton(true, MouseButton::Left, {15, 22}, 0, 2));
    t.frame();
    const MouseState& m = t.input.frame().mouse;
    CHECK(m.position.x == doctest::Approx(15));
    CHECK(m.position.y == doctest::Approx(22));
    CHECK(m.delta.x == doctest::Approx(15));
    CHECK(m.rawDelta.x == doctest::Approx(4));
    CHECK(m.rawDelta.y == doctest::Approx(-3));
    CHECK(m.wheel.y == doctest::Approx(1.0)); // 고해상도 휠: 소수 누적
    CHECK(m.wheel.x == doctest::Approx(0.25));
    CHECK(m.doubleClicked(MouseButton::Left));
    t.frame();
    CHECK(t.input.frame().mouse.rawDelta.x == doctest::Approx(0)); // 구간마다 초기화
    CHECK(t.input.frame().mouse.wheel.y == doctest::Approx(0));
}

TEST_CASE("Cursor mode and text input rect reach the backend") {
    test::TestInput t;
    auto win = t.input.registerWindow({});
    REQUIRE(win);
    CHECK(t.input.setCursorMode(*win, CursorMode::Locked));
    CHECK(t.input.cursorMode(*win) == CursorMode::Locked);
    CHECK(t.backend->cursorMode(*win) == CursorMode::Locked);
    CHECK(t.input.startTextInput(*win));
    CHECK(t.backend->textInputEnabled());
    CHECK(t.input.setTextInputRect({1, 2, 3, 4}));
    CHECK(t.backend->textInputRect().width == doctest::Approx(3));
    t.input.stopTextInput();
    CHECK_FALSE(t.backend->textInputEnabled());
    CHECK(t.input.unregisterWindow(*win));
    CHECK_FALSE(t.input.setCursorMode(*win, CursorMode::Hidden)); // 등록 해제된 창
}

TEST_CASE("Multi-window: events carry the window id; focus follows FocusGained") {
    test::TestInput t;
    auto a = t.input.registerWindow({.name = "a"});
    auto b = t.input.registerWindow({.name = "b"});
    REQUIRE(a);
    REQUIRE(b);
    CHECK(*a != *b);
    t.post(makeFocus(true, *a, 0));
    t.frame();
    CHECK(t.input.focusWindow() == *a);
    t.post(makeFocus(false, *a, 0));
    t.post(makeFocus(true, *b, 0));
    t.frame();
    CHECK(t.input.focusWindow() == *b);
    CHECK(t.input.window(*b)->focused);
    CHECK_FALSE(t.input.window(*a)->focused);
}

TEST_CASE("Gamepad: hot plug, slots, buttons, axes, disconnect releases") {
    test::TestInput t;
    auto pad = std::make_unique<VirtualGamepad>(t.input);
    const u8 slot = pad->slot();
    REQUIRE(slot < kMaxGamepads);
    pad->press(GamepadButton::South);
    pad->setStick(GamepadStick::Left, {0.5f, -1.f});
    pad->setTriggers(0.f, 0.75f);
    t.frame();
    const GamepadState& g = t.input.frame().gamepad(slot);
    CHECK(g.connected);
    CHECK(g.down(GamepadButton::South));
    CHECK(g.wasPressed(GamepadButton::South));
    CHECK(g.axes[static_cast<usize>(GamepadAxis::LeftX)] == doctest::Approx(0.5f));
    CHECK(g.axes[static_cast<usize>(GamepadAxis::LeftY)] == doctest::Approx(-1.f));
    CHECK(g.axes[static_cast<usize>(GamepadAxis::RightTrigger)] == doctest::Approx(0.75f));

    auto second = std::make_unique<VirtualGamepad>(t.input, "second");
    CHECK(second->slot() != slot);
    CHECK(t.input.devices().list(DeviceType::Gamepad).size() == 2);

    pad.reset(); // 해제 — 버튼 · 축이 남지 않는다
    t.frame();
    CHECK_FALSE(t.input.frame().gamepad(slot).connected);
    CHECK_FALSE(t.input.frame().gamepad(slot).down(GamepadButton::South));
    CHECK(t.input.gamepadDevice(slot).valid() == false);
}

TEST_CASE("Gamepad processing: normalization, response curve") {
    CHECK(normalizeAxis(32767, -32768, 32767) == doctest::Approx(1.f));
    CHECK(normalizeAxis(-32768, -32768, 32767) == doctest::Approx(-1.f));
    CHECK(normalizeAxis(0, -32768, 32767) == doctest::Approx(0.f).epsilon(0.001));
    CHECK(normalizeTrigger(255, 0, 255) == doctest::Approx(1.f));
    CHECK(applyResponseCurve(0.5f, ResponseCurve::quadratic()) == doctest::Approx(0.25f));
    CHECK(applyResponseCurve(-0.5f, ResponseCurve::quadratic()) == doctest::Approx(-0.25f)); // 부호 유지
    const Vec2 c = clampLength({3.f, 4.f});
    CHECK(c.x == doctest::Approx(0.6f));
    CHECK(c.y == doctest::Approx(0.8f));
}

TEST_CASE("Haptics: unsupported slot fails safely; headless simulation records motors") {
    test::TestInput plain;
    CHECK_FALSE(plain.input.haptics().play(0, HapticEffect::rumble(1.f, 1.f, milliseconds(100)), plain.clock.now()));

    test::TestInput sim({}, {.simulateHaptics = true});
    REQUIRE(sim.input.haptics().play(0, HapticEffect::rumble(0.25f, 0.5f, milliseconds(100)), sim.clock.now()));
    CHECK(sim.backend->lastMotors(0).lowFrequency == doctest::Approx(0.25f));
    sim.frame(milliseconds(150)); // 지속 시간이 지나면 멈춘다
    CHECK_FALSE(sim.input.haptics().playing(0));
    CHECK(sim.backend->lastMotors(0).lowFrequency == doctest::Approx(0.f));
}

TEST_CASE("Touch and pen state") {
    test::TestInput t;
    VirtualTouch touch(t.input);
    touch.begin(1, {10, 10});
    touch.begin(2, {50, 50}, 0.5f);
    t.frame();
    CHECK(t.input.frame().touch.activeCount() == 2);
    touch.end(1, {10, 10});
    touch.cancel(2, {50, 50});
    t.frame();
    CHECK(t.input.frame().touch.activeCount() == 0);

    VirtualPen pen(t.input);
    PenSample s;
    s.position = {5, 6};
    s.pressure = 0.7f;
    s.tiltX = 30.f;
    s.eraser = true;
    pen.enter(s);
    pen.down(s);
    t.frame();
    const PenState& p = t.input.frame().pen;
    CHECK(p.contact);
    CHECK(p.touched());
    CHECK(p.sample.pressure == doctest::Approx(0.7f));
    CHECK(p.sample.eraser);
}

TEST_CASE("Key maps: platform scancodes map to the same physical key") {
    CHECK(win32::keyFromScancode(0x1E, false) == Key::A);
    CHECK(win32::keyFromScancode(0x1D, true) == Key::RightCtrl);
    CHECK(evdev::keyFromCode(30) == Key::A);
    CHECK(evdev::keyFromXkbKeycode(38) == Key::A); // evdev + 8
    CHECK(macos::keyFromKeyCode(0x00) == Key::A);
    CHECK(hid::keyFromUsage(0x04) == Key::A);
    CHECK(hid::usageFromKey(Key::Z) == 0x1D);
    for (Key k : {Key::A, Key::Enter, Key::LeftShift, Key::F12, Key::Kp5, Key::Up}) {
        CHECK(evdev::keyFromCode(evdev::codeFromKey(k)) == k);
        CHECK(macos::keyFromKeyCode(macos::keyCodeFromKey(k)) == k);
        CHECK(hid::keyFromUsage(hid::usageFromKey(k)) == k);
    }
}

TEST_CASE("Keyboard layout: physical key vs logical character") {
    UsQwertyLayout us;
    CHECK(us.character(Key::A, {}) == U'a');
    CHECK(us.character(Key::A, Modifiers{Modifiers::kShift}) == U'A');
    CHECK(us.character(Key::Digit1, Modifiers{Modifiers::kShift}) == U'!');
}
