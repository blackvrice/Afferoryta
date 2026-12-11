// Recording · Replay · VirtualDevice · Serialization (텍스트 프로파일) · Gesture · Diagnostics · Device registry
#include <doctest/doctest.h>

#include <filesystem>

#include <afferoryta/action/ActionFrame.hpp>
#include <afferoryta/diagnostics/Diagnostics.hpp>
#include <afferoryta/gesture/Gesture.hpp>
#include <afferoryta/recording/Recording.hpp>
#include <afferoryta/serialization/InputProfile.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

#include "../support/TestInput.hpp"

using namespace afferoryta;

namespace {
std::filesystem::path tempPath(const char* name) { return std::filesystem::temp_directory_path() / name; }

ActionMap gameplayMap() {
    ActionMap m("Gameplay");
    m.addAction("Jump", ActionType::Digital).bind(Key::Space).bind(GamepadButton::South);
    m.addAction("Move", ActionType::Axis2D).bindComposite(Key::W, Key::S, Key::A, Key::D).bind(GamepadStick::Left);
    m.addAction("Look", ActionType::Axis2D).bind(MouseAxis::RawDelta, Processor::sensitivity(0.1f));
    return m;
}

// 같은 입력을 틱마다 처리해 액션 상태 해시 목록을 만든다
std::vector<u64> runTicks(test::TestInput& t, ContextId c, Timestamp start, int ticks, Duration tick) {
    std::vector<u64> hashes;
    Timestamp next = start;
    for (int i = 0; i < ticks; ++i) {
        next += static_cast<Timestamp>(tick);
        if (t.clock.now() < next) {
            t.clock.set(next);
        }
        t.input.update(next);
        t.input.consumeTick(next);
        hashes.push_back(actionStateHash(t.input.contexts().map(c), t.input.contexts().state(c)));
    }
    return hashes;
}
} // namespace

TEST_CASE("Recording: file round trip keeps every event, header and device table") {
    Recorder rec;
    RecordingHeader h;
    h.application = "tests";
    h.profile = "afferoryta-profile 1\n";
    h.tickPeriod = milliseconds(16);
    h.startTime = 1000;
    rec.begin(h);
    DeviceInfo kb;
    kb.type = DeviceType::Keyboard;
    kb.name = "키보드";
    kb.persistentKey = "virtual:kb";
    rec.addDevice(kb);
    rec.record(makeKeyEvent(true, Key::A, 2000));
    rec.record(makeMouseMove({1.5f, -2.f}, {1.5f, -2.f}, 3000));
    rec.markTick(1, 3500);
    rec.record(makeKeyEvent(false, Key::A, 4000));
    rec.record(makeKeyEvent(false, Key::B, 3999)); // 시간이 거꾸로 → 단조 증가로 고친다
    Recording r = rec.finish();
    REQUIRE(r.events.size() == 5);
    CHECK(r.events[4].timestamp >= r.events[3].timestamp);
    CHECK(r.tickCount() == 1);

    const auto path = tempPath("afferoryta-test.afrc");
    REQUIRE(saveRecording(path, r));
    auto loaded = loadRecording(path);
    REQUIRE(loaded);
    CHECK(loaded->header.application == "tests");
    CHECK(loaded->header.tickPeriod == milliseconds(16));
    REQUIRE(loaded->header.devices.size() == 1);
    CHECK(loaded->header.devices[0].name == "키보드");
    REQUIRE(loaded->events.size() == r.events.size());
    for (usize i = 0; i < r.events.size(); ++i) {
        CHECK(loaded->events[i].type == r.events[i].type);
        CHECK(loaded->events[i].timestamp == r.events[i].timestamp);
        CHECK(std::memcmp(&loaded->events[i].payload, &r.events[i].payload, sizeof(EventPayload)) == 0);
    }
    std::filesystem::remove(path);

    // 손상 · 버전
    std::vector<u8> bytes;
    encodeRecording(r, bytes);
    bytes[bytes.size() / 2] ^= 0x5A;
    CHECK_FALSE(decodeRecording(bytes)); // 체크섬
    std::vector<u8> good;
    encodeRecording(r, good);
    good[4] = 99; // 버전
    CHECK_FALSE(decodeRecording(good));
}

TEST_CASE("Replay: deterministic — recorded and replayed sessions produce identical action states per tick") {
    const Duration tick = milliseconds(10);
    Recording recording;
    std::vector<u64> live;
    {
        test::TestInput t;
        ContextId c = t.input.contexts().create({.name = "g"}, gameplayMap());
        t.input.contexts().push(c);
        t.input.setActionUpdateMode(ActionUpdateMode::Tick);
        Recorder rec;
        rec.begin({.application = "det", .tickPeriod = tick});
        const Timestamp start = t.clock.now();
        VirtualKeyboard kb(t.input);
        VirtualMouse mouse(t.input);
        auto pad = std::make_unique<VirtualGamepad>(t.input);
        // 스크립트 입력
        t.clock.advance(milliseconds(3));
        kb.press(Key::W);
        mouse.rawMotion({5, 0});
        t.clock.advance(milliseconds(12));
        kb.press(Key::Space);
        pad->setStick(GamepadStick::Left, {0.3f, 0.9f});
        t.clock.advance(milliseconds(9));
        kb.release(Key::Space);
        mouse.rawMotion({-2, 7});
        t.clock.advance(milliseconds(20));
        kb.release(Key::W);
        pad->press(GamepadButton::South);
        t.clock.set(start);
        Timestamp next = start;
        for (int i = 0; i < 8; ++i) {
            next += static_cast<Timestamp>(tick);
            t.input.update(next);
            rec.record(std::span<const InputEvent>(t.input.frameEvents()));
            t.input.consumeTick(next);
            rec.markTick(t.input.tickIndex(), next);
            live.push_back(actionStateHash(t.input.contexts().map(c), t.input.contexts().state(c)));
        }
        recording = rec.finish();
    }
    // 파일을 거쳐 재생
    std::vector<u8> bytes;
    encodeRecording(recording, bytes);
    auto decoded = decodeRecording(bytes);
    REQUIRE(decoded);

    test::TestInput t;
    ContextId c = t.input.contexts().create({.name = "g"}, gameplayMap());
    t.input.contexts().push(c);
    t.input.setActionUpdateMode(ActionUpdateMode::Tick);
    Replayer rp(std::move(*decoded), ReplayTiming::Preserve);
    rp.start();
    rp.drainAll([&](const InputEvent& e) {
        if (e.type == EventType::TickBoundary) {
            return;
        }
        t.input.post(e);
    });
    // 재생 시계 = 기록 시계 (Preserve). 같은 틱 경계로 처리
    std::vector<u64> replayed;
    Timestamp next = 0;
    for (const InputEvent& e : recording.events) {
        if (e.type == EventType::TickBoundary) {
            next = e.payload.tick.tickEnd;
            t.input.update(next);
            t.input.consumeTick(next);
            replayed.push_back(actionStateHash(t.input.contexts().map(c), t.input.contexts().state(c)));
        }
    }
    REQUIRE(replayed.size() == live.size());
    CHECK(replayed == live);
}

TEST_CASE("Replay: speed, pause, seek, rebase") {
    Recording r;
    r.header.startTime = 1000;
    for (int i = 1; i <= 10; ++i) {
        r.events.push_back(makeKeyEvent((i & 1) != 0, Key::A, 1000 + static_cast<Timestamp>(milliseconds(10) * i)));
    }
    Replayer rp(r, ReplayTiming::Rebase);
    rp.start(5'000'000'000ull);
    std::vector<InputEvent> out;
    auto sink = [&](const InputEvent& e) { out.push_back(e); };
    rp.advance(milliseconds(25), sink);
    CHECK(out.size() == 2);
    CHECK(out[0].has(kFlagReplayed));
    CHECK(out[0].timestamp >= 5'000'000'000ull); // 지금 시계 기준으로 옮겨졌다
    rp.setSpeed(2.0);
    rp.advance(milliseconds(10), sink); // 2 배속 → 20 ms 진행
    CHECK(out.size() == 4);
    rp.pause();
    rp.advance(milliseconds(100), sink);
    CHECK(out.size() == 4);
    rp.resume();
    rp.seek(milliseconds(80));
    out.clear();
    rp.advance(milliseconds(1), sink);
    CHECK(out.size() == 1); // seek(80 ms) 뒤에는 80 ms 이후의 이벤트부터 (그 앞은 보내지 않는다)
    rp.advance(milliseconds(30), sink);
    CHECK(out.size() == 3);
    CHECK(rp.done());
}

TEST_CASE("Recorder: pause and truncation") {
    Recorder rec({.maxEvents = 3});
    rec.begin({});
    rec.record(makeKeyEvent(true, Key::A, 1));
    rec.pause();
    rec.record(makeKeyEvent(false, Key::A, 2));
    rec.resume();
    for (int i = 0; i < 5; ++i) {
        rec.record(makeKeyEvent(true, Key::B, 3 + static_cast<Timestamp>(i)));
    }
    CHECK(rec.truncated());
    CHECK(rec.finish().events.size() == 3);
}

TEST_CASE("Virtual devices: synthetic flag, registry, CI without hardware") {
    test::TestInput t;
    {
        VirtualKeyboard kb(t.input);
        VirtualMouse mouse(t.input);
        CHECK(t.input.devices().count() == 2);
        const DeviceInfo* info = t.input.devices().find(kb.id());
        REQUIRE(info);
        CHECK(info->isVirtual);
        kb.chord(Modifiers{Modifiers::kCtrl}, Key::C);
        mouse.moveTo({100, 50});
        mouse.click(MouseButton::Left);
        t.frame();
        bool allSynthetic = true;
        for (const InputEvent& e : t.input.frameEvents()) {
            if (e.type == EventType::KeyDown || e.type == EventType::MouseButtonDown) {
                allSynthetic = allSynthetic && e.has(kFlagSynthetic);
            }
        }
        CHECK(allSynthetic);
        CHECK(t.input.frame().keyboard.pressed(Key::C));
        CHECK(t.input.frame().mouse.position.x == doctest::Approx(100));
        kb.press(Key::W);
    }
    // 가상 장치가 사라지면 눌린 키도 떼어진다
    t.frame();
    CHECK(t.input.devices().count() == 0);
    CHECK_FALSE(t.input.frame().keyboard.down(Key::W));
}

TEST_CASE("Device registry: reconnect by persistent key keeps identity") {
    test::TestInput t;
    DeviceInfo info;
    info.type = DeviceType::Gamepad;
    info.name = "pad";
    info.persistentKey = "usb:045e:028e:1";
    const DeviceId a = t.input.connectDevice(info);
    const u64 rev = t.input.devices().revision();
    CHECK(t.input.devices().findByKey("usb:045e:028e:1") == a);
    CHECK(t.input.disconnectDevice(a));
    CHECK(t.input.devices().revision() > rev);
    const DeviceId b = t.input.connectDevice(info);
    CHECK(t.input.devices().connected(b));
    t.frame();
    int connects = 0;
    for (const InputEvent& e : t.input.frameEvents()) {
        connects += e.type == EventType::DeviceConnected ? 1 : 0;
    }
    CHECK(connects == 2);
}

TEST_CASE("Profile: text round trip, only-modified capture, apply with warnings") {
    ActionMap m = gameplayMap();
    m.saveAsDefaults();
    REQUIRE(m.setBindings(m.find("Jump"), {*parseBinding("Ctrl+J"), *parseBinding("Pad.North")}));
    InputProfile p = captureProfile("player1", {&m}, true);
    p.device = DeviceGroup::Mixed;
    p.setSetting("mouse.sensitivity", "1.5");
    const std::string text = writeProfile(p);
    CHECK(text.find("afferoryta-profile 1") == 0);

    std::vector<std::string> warnings;
    auto parsed = parseProfile(text, &warnings);
    REQUIRE(parsed);
    CHECK(warnings.empty());
    CHECK(parsed->name == "player1");
    REQUIRE(parsed->setting("mouse.sensitivity"));
    CHECK(*parsed->setting("mouse.sensitivity") == "1.5");
    REQUIRE(parsed->sections.size() == 1);
    REQUIRE(parsed->sections[0].actions.size() == 1); // 바뀐 것만

    ActionMap fresh = gameplayMap();
    const ProfileApplyReport r = applyProfile(*parsed, {&fresh});
    CHECK(r.applied == 1);
    CHECK(bindingName(fresh.action(fresh.find("Jump")).bindings[0]) == "Ctrl+J");

    auto bad = parseProfile("afferoryta-profile 1\n[Gameplay]\nJump = Space ; NotAKey\nGhost = Space\n", &warnings);
    REQUIRE(bad);
    CHECK_FALSE(warnings.empty());
    ActionMap again = gameplayMap();
    const ProfileApplyReport r2 = applyProfile(*bad, {&again});
    CHECK_FALSE(r2.warnings.empty()); // Ghost: 없는 액션
    CHECK_FALSE(parseProfile("not a profile"));

    const auto path = tempPath("afferoryta-test.profile");
    REQUIRE(saveProfile(path, p));
    auto loaded = loadProfile(path);
    REQUIRE(loaded);
    CHECK(loaded->name == "player1");
    std::filesystem::remove(path);
}

TEST_CASE("Gesture: tap, double tap, long press, swipe, pinch") {
    GestureRecognizer g;
    const Timestamp t0 = 1'000'000'000;
    auto touch = [&](EventType ph, u64 id, Vec2 p, Timestamp t) { g.apply(makeTouch(ph, id, p, t)); };
    auto has = [&](GestureType type) {
        for (const GestureEvent& e : g.events()) {
            if (e.type == type) {
                return true;
            }
        }
        return false;
    };
    touch(EventType::TouchBegin, 1, {100, 100}, t0);
    touch(EventType::TouchEnd, 1, {101, 100}, t0 + static_cast<Timestamp>(milliseconds(80)));
    g.update(t0 + static_cast<Timestamp>(milliseconds(90)));
    CHECK(has(GestureType::Tap));
    touch(EventType::TouchBegin, 1, {102, 101}, t0 + static_cast<Timestamp>(milliseconds(200)));
    touch(EventType::TouchEnd, 1, {102, 101}, t0 + static_cast<Timestamp>(milliseconds(260)));
    CHECK(has(GestureType::DoubleTap));
    g.clearEvents();

    const Timestamp t1 = t0 + static_cast<Timestamp>(seconds(2));
    touch(EventType::TouchBegin, 2, {50, 50}, t1);
    g.update(t1 + static_cast<Timestamp>(milliseconds(600)));
    CHECK(has(GestureType::LongPress));
    touch(EventType::TouchEnd, 2, {50, 50}, t1 + static_cast<Timestamp>(milliseconds(700)));
    g.clearEvents();

    const Timestamp t2 = t1 + static_cast<Timestamp>(seconds(2));
    touch(EventType::TouchBegin, 3, {0, 0}, t2);
    touch(EventType::TouchMove, 3, {100, 0}, t2 + static_cast<Timestamp>(milliseconds(50)));
    touch(EventType::TouchEnd, 3, {200, 0}, t2 + static_cast<Timestamp>(milliseconds(100)));
    bool right = false;
    for (const GestureEvent& e : g.events()) {
        right = right || (e.type == GestureType::Swipe && e.direction == SwipeDirection::Right);
    }
    CHECK(right);
    g.clearEvents();

    const Timestamp t3 = t2 + static_cast<Timestamp>(seconds(2));
    touch(EventType::TouchBegin, 4, {100, 100}, t3);
    touch(EventType::TouchBegin, 5, {200, 100}, t3 + 1);
    touch(EventType::TouchMove, 5, {300, 100}, t3 + static_cast<Timestamp>(milliseconds(50)));
    f32 scale = 1.f;
    for (const GestureEvent& e : g.events()) {
        if (e.type == GestureType::Pinch) {
            scale = e.scale;
        }
    }
    CHECK(scale == doctest::Approx(2.f));
    g.cancel(t3 + static_cast<Timestamp>(milliseconds(60)));
}

TEST_CASE("Diagnostics: event description, latency histogram percentiles") {
    CHECK(describeEvent(makeKeyEvent(true, Key::A, 1)).find("KeyDown") != std::string::npos);
    LatencyHistogram h;
    for (int i = 1; i <= 1000; ++i) {
        h.record(microseconds(i));
    }
    CHECK(h.count() == 1000);
    CHECK(h.min() == microseconds(1));
    CHECK(h.max() == microseconds(1000));
    const Duration p50 = h.percentile(50.0);
    const Duration p99 = h.percentile(99.0);
    CHECK(p50 >= microseconds(450));
    CHECK(p50 <= microseconds(560)); // 버킷 오차 ≤ 9 %
    CHECK(p99 >= microseconds(950));
    CHECK(p99 <= microseconds(1100));

    test::TestInput t;
    InputDiagnostics d;
    t.key(Key::A, true);
    t.frame();
    d.sample(t.input, t.clock.now());
    const std::string rep = d.report(&t.input);
    CHECK_FALSE(rep.empty());
}
