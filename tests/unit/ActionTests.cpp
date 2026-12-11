// Action · Binding · Remapping · Context · Fixed Tick
#include <doctest/doctest.h>

#include <afferoryta/action/ActionFrame.hpp>
#include <afferoryta/action/Rebind.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

#include "../support/TestInput.hpp"

using namespace afferoryta;

namespace {
ActionState evalOnce(const ActionMap& map, const InputSnapshot& s) {
    ActionState st;
    st.update(map, s);
    return st;
}
} // namespace

TEST_CASE("Action map: the README example API (Jump + Move)") {
    ActionMap actions("Gameplay");
    const ActionId jump = actions.addAction("Jump", ActionType::Digital).bind(Key::Space).bind(GamepadButton::South);
    const ActionId move = actions.addAction("Move", ActionType::Axis2D)
                              .bindComposite(Key::W, Key::S, Key::A, Key::D)
                              .bind(GamepadStick::Left, Processor::deadZone(0.2f));
    CHECK(actions.find("Jump") == jump);
    CHECK(actions.find("Move") == move);
    CHECK_FALSE(actions.find("Nope").valid());

    test::TestInput t;
    ContextId ctx = t.input.contexts().create({.name = "Gameplay"}, actions);
    t.input.contexts().push(ctx);
    auto pad = std::make_unique<VirtualGamepad>(t.input);
    t.key(Key::W, true);
    t.key(Key::D, true);
    t.frame();
    const ActionState& st = t.input.contexts().state(ctx);
    const Vec2 v = st.axis2D(move);
    CHECK(v.x == doctest::Approx(0.7071f).epsilon(0.01)); // 대각선은 정규화
    CHECK(v.y == doctest::Approx(0.7071f).epsilon(0.01));
    CHECK(st.activeDeviceGroup() == DeviceGroup::KeyboardMouse);

    t.key(Key::W, false);
    t.key(Key::D, false);
    pad->press(GamepadButton::South);
    pad->setStick(GamepadStick::Left, {0.1f, 0.1f}); // 데드존 안
    t.frame();
    CHECK(st.pressed(jump));
    CHECK(st.down(jump));
    CHECK(st.axis2D(move).x == doctest::Approx(0.f));
    CHECK(st.activeDeviceGroup() == DeviceGroup::Gamepad); // 키보드 ↔ 패드 자동 전환 감지
    CHECK(st.deviceGroupChanged());
}

TEST_CASE("Triggers: press, release, hold, tap, double tap, repeat, toggle") {
    test::TestInput t;
    ActionMap m;
    const ActionId press = m.addAction("press", ActionType::Digital).bind(Key::A).trigger(TriggerSpec::press());
    const ActionId release = m.addAction("release", ActionType::Digital).bind(Key::A).trigger(TriggerSpec::release());
    const ActionId hold = m.addAction("hold", ActionType::Digital).bind(Key::A).trigger(TriggerSpec::hold(milliseconds(300)));
    const ActionId tap = m.addAction("tap", ActionType::Digital).bind(Key::A).trigger(TriggerSpec::tap(milliseconds(200)));
    const ActionId dbl = m.addAction("double", ActionType::Digital).bind(Key::A).trigger(TriggerSpec::doubleTap(milliseconds(300)));
    const ActionId rep = m.addAction("repeat", ActionType::Digital).bind(Key::A).trigger(TriggerSpec::repeat(milliseconds(100), milliseconds(200)));
    const ActionId tog = m.addAction("toggle", ActionType::Digital).bind(Key::A).trigger(TriggerSpec::toggle());
    ContextId c = t.input.contexts().create({.name = "c"}, m);
    t.input.contexts().push(c);
    const ActionState& s = t.input.contexts().state(c);

    t.key(Key::A, true);
    t.frame(milliseconds(10));
    CHECK(s.triggered(press));
    CHECK(s.triggered(rep)); // 첫 발동
    CHECK(s.down(tog));
    CHECK_FALSE(s.triggered(hold));

    t.frame(milliseconds(100)); // 110 ms
    CHECK_FALSE(s.triggered(press));
    CHECK_FALSE(s.triggered(rep));
    t.key(Key::A, false);
    t.frame(milliseconds(10)); // 짧게 뗌 → Tap
    CHECK(s.triggered(release));
    CHECK(s.triggered(tap));
    CHECK_FALSE(s.triggered(hold));
    CHECK(s.down(tog)); // 토글 유지

    t.key(Key::A, true); // 두 번째 누름 (300 ms 안) → DoubleTap, Toggle 꺼짐
    t.frame(milliseconds(10));
    CHECK(s.triggered(dbl));
    CHECK_FALSE(s.down(tog));
    t.frame(milliseconds(400)); // 누른 채 400 ms → Hold, Repeat 여러 번
    CHECK(s.triggered(hold));
    CHECK(s.triggerCount(rep) >= 1);
    t.key(Key::A, false);
    t.frame(milliseconds(10));
    CHECK_FALSE(s.triggered(tap)); // 길게 눌렀으면 Tap 아님
}

TEST_CASE("Chord, sequence, modifiers and axis threshold") {
    ActionMap m;
    const ActionId save = m.addAction("Save", ActionType::Digital).bind(Key::S, Modifiers{Modifiers::kCtrl});
    const ActionId plainS = m.addAction("S", ActionType::Digital).bind(Key::S);
    const ActionId chord = m.addAction("Chord", ActionType::Digital).bindChord({Key::Q, Key::E});
    const ActionId combo = m.addAction("Combo", ActionType::Digital)
                               .bindSequence({InputSource::key(Key::Down), InputSource::key(Key::Right), InputSource::key(Key::J)},
                                             milliseconds(500))
                               .trigger(TriggerSpec::press());
    const ActionId zoom = m.addAction("Zoom", ActionType::Axis1D).bind(MouseAxis::WheelY);
    const ActionId fire = m.addAction("Fire", ActionType::Digital).bind(GamepadAxis::RightTrigger).trigger(TriggerSpec::axisThreshold(0.5f));

    test::TestInput t;
    ContextId c = t.input.contexts().create({.name = "c"}, m);
    t.input.contexts().push(c);
    const ActionState& s = t.input.contexts().state(c);
    auto pad = std::make_unique<VirtualGamepad>(t.input);

    t.key(Key::LeftCtrl, true);
    t.key(Key::S, true);
    t.frame();
    CHECK(s.down(save));
    t.key(Key::LeftCtrl, false);
    t.key(Key::S, false);
    t.key(Key::Q, true);
    t.frame();
    CHECK_FALSE(s.down(chord)); // 하나만
    t.key(Key::E, true);
    t.frame();
    CHECK(s.down(chord));
    t.key(Key::Q, false);
    t.key(Key::E, false);
    t.frame();

    for (Key k : {Key::Down, Key::Right, Key::J}) {
        t.key(k, true);
        t.frame(milliseconds(50));
        t.key(k, false);
        t.frame(milliseconds(50));
    }
    // 마지막 누름 프레임에서 발동했는지 (Press 트리거 — 그 프레임만)
    // 다시: 늦게 누르면 (timeout 넘음) 발동하지 않는다
    t.key(Key::Down, true);
    t.frame(milliseconds(10));
    t.key(Key::Down, false);
    t.frame(milliseconds(900));
    t.key(Key::Right, true);
    t.frame(milliseconds(10));
    t.key(Key::Right, false);
    t.key(Key::J, true);
    t.frame(milliseconds(10));
    CHECK_FALSE(s.triggered(combo));
    t.key(Key::J, false);
    t.frame();

    t.post(makeWheel({0, 2.f}, {}, 0));
    pad->setTriggers(0.f, 0.8f);
    t.frame();
    CHECK(s.axis1D(zoom) == doctest::Approx(2.f));
    CHECK(s.triggered(fire));
    (void)plainS;
}

TEST_CASE("Sequence binding fires when inputs arrive within the timeout") {
    ActionMap m;
    const ActionId combo = m.addAction("Combo", ActionType::Digital)
                               .bindSequence({InputSource::key(Key::Down), InputSource::key(Key::Right), InputSource::key(Key::J)},
                                             milliseconds(500));
    test::TestInput t;
    ContextId c = t.input.contexts().create({.name = "c"}, m);
    t.input.contexts().push(c);
    const ActionState& s = t.input.contexts().state(c);
    bool fired = false;
    for (Key k : {Key::Down, Key::Right, Key::J}) {
        t.key(k, true);
        t.frame(milliseconds(50));
        fired = fired || s.down(combo);
        t.key(k, false);
        t.frame(milliseconds(50));
    }
    CHECK(fired);
}

TEST_CASE("Processors: dead zone, scale, invert, clamp, sensitivity, curve") {
    test::TestInput t;
    ActionMap m;
    const ActionId look = m.addAction("Look", ActionType::Axis2D).bind(MouseAxis::RawDelta, Processor::sensitivity(0.5f)).processor(Processor::invert(false, true));
    const ActionId thr = m.addAction("Throttle", ActionType::Axis1D)
                             .bind(GamepadAxis::LeftY, Processor::deadZone(0.25f))
                             .processor(Processor::clamp(0.f, 1.f));
    const ActionId curve = m.addAction("Curve", ActionType::Axis1D).bind(GamepadAxis::RightX, Processor::responseCurve(ResponseCurve::quadratic()));
    ContextId c = t.input.contexts().create({.name = "c"}, m);
    t.input.contexts().push(c);
    const ActionState& s = t.input.contexts().state(c);
    auto pad = std::make_unique<VirtualGamepad>(t.input);

    t.post(makeMouseRaw({10.f, 4.f}, 0));
    pad->setAxis(GamepadAxis::LeftY, -0.8f); // clamp → 0
    pad->setAxis(GamepadAxis::RightX, 0.5f);
    t.frame();
    CHECK(s.axis2D(look).x == doctest::Approx(5.f));
    CHECK(s.axis2D(look).y == doctest::Approx(-2.f));
    CHECK(s.axis1D(thr) == doctest::Approx(0.f));
    CHECK(s.axis1D(curve) == doctest::Approx(0.25f));

    pad->setAxis(GamepadAxis::LeftY, 0.2f); // 데드존 안
    t.frame();
    CHECK(s.axis1D(thr) == doctest::Approx(0.f));
    pad->setAxis(GamepadAxis::LeftY, 1.f);
    t.frame();
    CHECK(s.axis1D(thr) == doctest::Approx(1.f));
}

TEST_CASE("Binding text round trip and parse errors") {
    for (const char* text : {"Space", "Ctrl+S", "Mouse.Left", "Pad.South", "Pad.LeftStick | DeadZone(0.2)", "Chord(Q, E)", "Composite2D(W, S, A, D)", "Sequence(Down, Right, J; 400ms)"}) {
        auto b = parseBinding(text);
        REQUIRE_MESSAGE(b, text);
        auto again = parseBinding(bindingName(*b));
        REQUIRE(again);
        CHECK(again->sameInput(*b));
    }
    CHECK_FALSE(parseBinding("NotAKey"));
    CHECK_FALSE(parseBinding(""));
}

TEST_CASE("Remapping: runtime rebind, conflict policies, reset to defaults") {
    ActionMap m;
    const ActionId jump = m.addAction("Jump", ActionType::Digital).bind(Key::Space);
    const ActionId crouch = m.addAction("Crouch", ActionType::Digital).bind(Key::C);
    m.saveAsDefaults();

    InputSnapshot snap;
    snap.keyboard.applyDown(Key::C, false, 1);

    SUBCASE("Reject leaves both bindings") {
        RebindSession r(m, jump, 0, {}, ConflictPolicy::Reject);
        auto res = r.update(snap);
        REQUIRE(res);
        CHECK(res->status == RebindStatus::Conflict);
        CHECK(res->conflicts == std::vector<ActionId>{crouch});
        CHECK(bindingName(m.action(jump).bindings[0]) == "Space");
    }
    SUBCASE("Swap exchanges bindings") {
        RebindSession r(m, jump, 0, {}, ConflictPolicy::Swap);
        auto res = r.update(snap);
        REQUIRE(res);
        CHECK(res->status == RebindStatus::Applied);
        CHECK(bindingName(m.action(jump).bindings[0]) == "C");
        CHECK(bindingName(m.action(crouch).bindings[0]) == "Space");
        CHECK(m.modifiedActions().size() == 2);
        m.resetToDefaults();
        CHECK(bindingName(m.action(jump).bindings[0]) == "Space");
        CHECK(m.modifiedActions().empty());
    }
    SUBCASE("Unbind removes it from the other action") {
        RebindSession r(m, jump, 0, {}, ConflictPolicy::Unbind);
        auto res = r.update(snap);
        REQUIRE(res);
        CHECK(m.action(crouch).bindings.empty());
    }
    SUBCASE("Escape cancels") {
        InputSnapshot esc;
        esc.keyboard.applyDown(Key::Escape, false, 1);
        RebindSession r(m, jump, 0);
        auto res = r.update(esc);
        REQUIRE(res);
        CHECK(res->status == RebindStatus::Cancelled);
    }
}

TEST_CASE("Conflict detection") {
    ActionMap m;
    m.addAction("A", ActionType::Digital).bind(Key::F);
    m.addAction("B", ActionType::Digital).bind(Key::F);
    m.addAction("C", ActionType::Digital).bind(Key::G);
    const auto c = m.conflicts();
    REQUIRE(c.size() == 1);
}

TEST_CASE("Contexts: priority, consumption, modal, text input context, device filter") {
    test::TestInput t;
    ActionMap game("Gameplay");
    const ActionId fwd = game.addAction("MoveForward", ActionType::Digital).bind(Key::W);
    const ActionId inv = game.addAction("OpenInventory", ActionType::Digital).bind(Key::I);
    const ActionId fire = game.addAction("Attack", ActionType::Digital).bind(MouseButton::Left);
    ActionMap ui("UI");
    const ActionId confirm = ui.addAction("Confirm", ActionType::Digital).bind(MouseButton::Left);
    ActionMap console("Console");

    auto& cs = t.input.contexts();
    ContextId g = cs.create({.name = "Gameplay", .priority = 0}, game);
    ContextId u = cs.create({.name = "UI", .priority = 10}, ui);
    ContextId con = cs.create({.name = "Console", .priority = 100, .textInput = true}, console);
    cs.push(g);
    cs.push(u);

    t.post(makeMouseButton(true, MouseButton::Left, {}, 0));
    t.key(Key::W, true);
    t.frame();
    CHECK(cs.state(u).down(confirm));
    CHECK_FALSE(cs.state(g).down(fire)); // UI 가 소비 — 같은 클릭이 공격하지 않는다
    CHECK(cs.state(g).down(fwd));        // 다른 입력은 내려간다 (Propagation)

    cs.push(con); // 콘솔 열림 → 키보드가 게임에 가지 않는다
    t.key(Key::I, true);
    t.frame();
    CHECK_FALSE(cs.state(g).down(inv));
    CHECK_FALSE(cs.state(g).down(fwd)); // 움직이던 키도 떼어진다 (released 를 한 번 본다)
    CHECK(cs.state(g).released(fwd));

    cs.pop(con);
    t.frame();
    CHECK(cs.state(g).down(inv)); // 아직 눌려 있으면 다시 보인다

    // Modal 팝업: 아래 어떤 컨텍스트에도 입력이 가지 않는다
    ActionMap popup("Popup");
    const ActionId cancel = popup.addAction("Cancel", ActionType::Digital).bind(Key::Escape);
    ContextId p = cs.create({.name = "Popup", .priority = 50, .modal = true}, popup);
    cs.push(p);
    t.key(Key::Escape, true);
    t.frame();
    CHECK(cs.state(p).down(cancel));
    CHECK_FALSE(cs.state(g).down(fwd));
    CHECK_FALSE(cs.state(u).down(confirm));
    CHECK(cs.active(p));
    cs.setEnabled(p, false);
    t.frame();
    CHECK_FALSE(cs.active(p));
    CHECK(cs.state(g).down(fwd));

    // Device filtering: 패드 전용 컨텍스트는 키보드를 보지 않는다
    ActionMap padOnly("PadOnly");
    const ActionId pw = padOnly.addAction("W", ActionType::Digital).bind(Key::W);
    ContextId po = cs.create({.name = "PadOnly", .priority = 1, .devices = categoryBit(DeviceCategory::Gamepad)}, padOnly);
    cs.push(po);
    t.frame();
    CHECK_FALSE(cs.state(po).down(pw));

    bool sawActivated = false;
    for (const auto& tr : cs.transitions()) {
        sawActivated = sawActivated || (tr.id == po && tr.kind == ContextTransitionKind::Activated);
    }
    CHECK(sawActivated);
}

TEST_CASE("Context bound to a window is active only while that window has focus") {
    test::TestInput t;
    auto a = *t.input.registerWindow({});
    auto b = *t.input.registerWindow({});
    ActionMap m;
    const ActionId act = m.addAction("Act", ActionType::Digital).bind(Key::K);
    ContextId c = t.input.contexts().create({.name = "editor", .window = a}, m);
    t.input.contexts().push(c);
    t.post(makeFocus(true, b, 0));
    t.key(Key::K, true);
    t.frame();
    CHECK_FALSE(t.input.contexts().active(c));
    t.post(makeFocus(false, b, 0));
    t.post(makeFocus(true, a, 0));
    t.key(Key::K, true);
    t.frame();
    CHECK(t.input.contexts().active(c));
    CHECK(t.input.contexts().state(c).down(act));
}

TEST_CASE("Action filtering: disabled actions do not fire and release once") {
    test::TestInput t;
    ActionMap m;
    const ActionId a = m.addAction("A", ActionType::Digital).bind(Key::A);
    ContextId c = t.input.contexts().create({.name = "c"}, m);
    t.input.contexts().push(c);
    t.key(Key::A, true);
    t.frame();
    REQUIRE(t.input.contexts().state(c).down(a));
    t.input.contexts().state(c).setActionEnabled(a, false);
    t.frame();
    CHECK_FALSE(t.input.contexts().state(c).down(a));
    CHECK(t.input.contexts().state(c).released(a));
    t.frame();
    CHECK_FALSE(t.input.contexts().state(c).released(a));
}

TEST_CASE("Fixed tick: input consumed independently of frame rate, nothing lost or duplicated") {
    InputSystemConfig cfg;
    cfg.actionUpdate = ActionUpdateMode::Tick;
    test::TestInput t(cfg);
    ActionMap m;
    const ActionId jump = m.addAction("Jump", ActionType::Digital).bind(Key::Space).trigger(TriggerSpec::press());
    ContextId c = t.input.contexts().create({.name = "c"}, m);
    t.input.contexts().push(c);

    const Duration tick = milliseconds(10);
    Timestamp nextTick = t.clock.now() + static_cast<Timestamp>(tick);
    int jumps = 0;
    int pressesSeen = 0;
    // 렌더링 50 ms 한 프레임 동안 짧은 탭 두 번 → 틱 5 개가 각각 소비
    t.key(Key::Space, true);
    t.clock.advance(milliseconds(5));
    t.key(Key::Space, false);
    t.clock.advance(milliseconds(15));
    t.key(Key::Space, true);
    t.clock.advance(milliseconds(5));
    t.key(Key::Space, false);
    t.frame(milliseconds(25)); // 프레임 끝 = 50 ms
    while (nextTick <= t.clock.now()) {
        const InputSnapshot& s = t.input.consumeTick(nextTick);
        pressesSeen += s.keyboard.pressed(Key::Space) ? 1 : 0;
        jumps += t.input.contexts().state(c).triggered(jump) ? 1 : 0;
        nextTick += static_cast<Timestamp>(tick);
    }
    CHECK(pressesSeen == 2); // 두 번 — 프레임 스냅샷에선 한 번으로 합쳐지지만 틱은 둘 다 본다
    CHECK(jumps == 2);
    CHECK(t.input.tick().lastSequence == t.input.frame().lastSequence); // 순서 · 누락 없음

    // 프레임 없이 틱만 더 돌려도 중복이 없다
    const InputSnapshot& again = t.input.consumeTick(nextTick);
    CHECK_FALSE(again.keyboard.pressed(Key::Space));
}

TEST_CASE("Action frame encode/decode and deterministic state hash") {
    ActionMap m;
    const ActionId jump = m.addAction("Jump", ActionType::Digital).bind(Key::Space);
    const ActionId move = m.addAction("Move", ActionType::Axis2D).bindComposite(Key::W, Key::S, Key::A, Key::D);
    InputSnapshot s;
    s.keyboard.applyDown(Key::Space, false, 1);
    s.keyboard.applyDown(Key::D, false, 1);
    const ActionState st = evalOnce(m, s);
    std::vector<u8> bytes;
    encodeActionFrame(m, st, 42, bytes);
    auto d = decodeActionFrame(bytes, m);
    REQUIRE(d);
    CHECK(d->tick == 42);
    CHECK(d->down[jump.value] == 1);
    CHECK(d->values[move.value].x == doctest::Approx(1.f).epsilon(0.001));
    CHECK(actionStateHash(m, st) == actionStateHash(m, evalOnce(m, s)));

    ActionMap other;
    other.addAction("Different", ActionType::Digital);
    CHECK_FALSE(decodeActionFrame(bytes, other)); // 레이아웃 해시가 다르면 거부
    bytes.resize(bytes.size() / 2);
    CHECK_FALSE(decodeActionFrame(bytes, m));
}
