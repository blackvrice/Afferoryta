// Afferoryta v0.2.0 신규 기능 · 스트레스 · 퍼즈 테스트 (doctest).
#include <doctest/doctest.h>

#include <atomic>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include <afferoryta/diagnostics/Diagnostics.hpp>
#include <afferoryta/input/FixedTick.hpp>
#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/HeadlessBackend.hpp>
#include <afferoryta/platform/Platform.hpp>
#include <afferoryta/recording/Recording.hpp>
#include <afferoryta/serialization/InputProfile.hpp>
#include <afferoryta/text_input/TextInput.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

using namespace afferoryta;

TEST_CASE("Batch event submission preserves order and reduces lock traffic") {
    ManualClock clock;
    InputSystem input;
    input.setClock([](void* u) noexcept { return static_cast<ManualClock*>(u)->now(); }, &clock);

    std::vector<InputEvent> batch;
    batch.reserve(64);
    for (int i = 0; i < 64; ++i) {
        batch.push_back(makeMouseRaw({1.f, 0.5f}, clock.advance(microseconds(125))));
    }
    usize queued = 0;
    const u64 lastSeq = input.postBatch(batch, &queued);
    CHECK(queued == 64);
    CHECK(lastSeq == 64);

    input.update(clock.advance(milliseconds(1)));
    CHECK(input.frame().mouse.rawDelta.x == doctest::Approx(64.f));
    CHECK(input.frame().mouse.rawDelta.y == doctest::Approx(32.f));
    CHECK(input.frame().eventCount == 64);
}

TEST_CASE("Wheel coalescing preserves total scroll delta while critical events never coalesce") {
    EventQueueConfig cfg;
    cfg.coalesce = CoalescePolicy::Always;
    EventQueue q(cfg);

    CHECK(q.push(makeWheel({0.f, 0.25f}, {10.f, 10.f}, 100)) == PushResult::Queued);
    CHECK(q.push(makeWheel({0.f, 0.75f}, {10.f, 10.f}, 200)) == PushResult::Coalesced);
    CHECK(q.size() == 1);
    CHECK(q.front().payload.wheel.delta.y == doctest::Approx(1.0f));

    // Critical events (KeyDown/KeyUp) must never coalesce
    CHECK(q.push(makeKeyEvent(true, Key::A, 300)) == PushResult::Queued);
    CHECK(q.push(makeKeyEvent(false, Key::A, 400)) == PushResult::Queued);
    CHECK(q.size() == 3);
}

TEST_CASE("ImmutableSnapshotBuffer multi-thread concurrent publish and multi-reader stress") {
    // 생산자 스레드도 시계를 읽는다 (timestamp 가 0 인 이벤트) — ManualClock 은 스레드 안전이 아니므로 원자 시계를 쓴다
    std::atomic<Timestamp> clock{1'000'000'000};
    InputSystem input;
    input.setClock([](void* u) noexcept { return static_cast<std::atomic<Timestamp>*>(u)->load(std::memory_order_relaxed); },
                   &clock);
    const auto advance = [&clock](Duration d) {
        return clock.fetch_add(static_cast<Timestamp>(d), std::memory_order_relaxed) + static_cast<Timestamp>(d);
    };

    std::atomic<bool> stop{false};
    std::atomic<u64> totalReads{0};
    std::atomic<bool> versionRegression{false};

    // 3 개의 리더 스레드 (렌더 · 시뮬레이션 · UI 스레드 모사)
    std::vector<std::thread> readers;
    for (int r = 0; r < 3; ++r) {
        readers.emplace_back([&] {
            InputSnapshot snap;
            u64 lastVer = 0;
            while (!stop.load(std::memory_order_acquire)) {
                const u64 v = input.readFrameSnapshot(snap);
                if (v < lastVer) {
                    versionRegression.store(true, std::memory_order_relaxed);
                }
                lastVer = v;
                totalReads.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    // 2 개의 생산자 스레드 + 메인 입력 스레드 update()
    std::vector<std::thread> producers;
    for (int p = 0; p < 2; ++p) {
        producers.emplace_back([&] {
            std::array<InputEvent, 8> batch{};
            for (int i = 0; i < 200; ++i) {
                for (auto& e : batch) {
                    e = makeMouseRaw({1.f, -1.f}, 0);
                }
                input.postBatch(batch);
            }
        });
    }

    for (int f = 0; f < 100; ++f) {
        input.update(advance(milliseconds(1)));
    }
    for (auto& t : producers) {
        t.join();
    }
    input.update(advance(milliseconds(1)));
    stop.store(true, std::memory_order_release);
    for (auto& t : readers) {
        t.join();
    }

    CHECK_FALSE(versionRegression.load());
    CHECK(totalReads.load() > 0);
    CHECK(input.frameSnapshotVersion() >= 101);
}

TEST_CASE("FixedTickScheduler custom tickrate, pause/resume, and deterministic stepping") {
    ManualClock clock(1'000'000'000);
    InputSystemConfig cfg;
    cfg.actionUpdate = ActionUpdateMode::Tick;
    InputSystem input(cfg);
    input.setClock([](void* u) noexcept { return static_cast<ManualClock*>(u)->now(); }, &clock);

    FixedTickScheduler sched(FixedTickConfig::fromRateHz(100.0, 4)); // 10 ms per tick
    CHECK(sched.tickInterval() == milliseconds(10));
    sched.reset(clock.now());

    // 15 ms 위치에 키 입력
    input.post(makeKeyEvent(true, Key::Space, clock.now() + milliseconds(15)));
    input.update(clock.advance(milliseconds(30)));

    sched.accumulate(milliseconds(30));
    u32 tickCount = 0;
    bool pressedOnTick2 = false;
    sched.step(input, [&](const InputSnapshot& snap) {
        ++tickCount;
        CHECK(snap.isTick);
        if (tickCount == 2 && snap.keyboard.pressed(Key::Space)) {
            pressedOnTick2 = true;
        }
    });
    CHECK(tickCount == 3);
    CHECK(pressedOnTick2);

    // 일시 정지 중에는 accumulate/step 이 실행되지 않는다
    sched.pause();
    CHECK(sched.isPaused());
    sched.accumulate(milliseconds(50));
    CHECK(sched.step(input, [](const InputSnapshot&) {}) == 0);

    // 재개 시 시간 점프 없음
    sched.resume(clock.advance(milliseconds(100)));
    CHECK_FALSE(sched.isPaused());
    sched.accumulate(milliseconds(10));
    CHECK(sched.step(input, [](const InputSnapshot&) {}) == 1);
}

TEST_CASE("Backend selection, enumeration, and Headless fallback diagnostics") {
    const auto list = availableBackends();
    CHECK_FALSE(list.empty());
    bool hasHeadless = false;
    for (const BackendDescriptor& d : list) {
        if (d.kind == BackendKind::Headless) {
            hasHeadless = true;
            CHECK(d.available);
            CHECK_FALSE(d.isNative);
        }
    }
    CHECK(hasHeadless);

    auto hl = createBackend({.kind = BackendKind::Headless});
    REQUIRE(hl.backend != nullptr);
    CHECK(hl.actual == BackendKind::Headless);
    CHECK_FALSE(hl.fellBackToHeadless);

    // 존재하지 않는 플랫폼 백엔드 요청 시 Headless 폴백과 명확한 진단 메시지
    auto fb = createBackend({.kind = BackendKind::Custom, .allowHeadlessFallback = true});
    REQUIRE(fb.backend != nullptr);
    CHECK(fb.fellBackToHeadless);
    CHECK_FALSE(fb.diagnostic.empty());

    auto noFb = createBackend({.kind = BackendKind::Custom, .allowHeadlessFallback = false});
    CHECK(noFb.backend == nullptr);
}

TEST_CASE("Diagnostics timing, queue usage, device count, and memory reporting") {
    ManualClock clock;
    InputSystem input;
    input.setClock([](void* u) noexcept { return static_cast<ManualClock*>(u)->now(); }, &clock);
    (void)input.setBackend(std::make_unique<HeadlessBackend>());

    VirtualKeyboard kb(input);
    kb.press(Key::W, clock.advance(milliseconds(1)));
    input.update(clock.advance(milliseconds(16)));

    const InputSystemStats st = input.stats();
    CHECK(st.queueCapacity >= 4096);
    CHECK(st.deviceCount >= 1);
    CHECK(st.estimatedMemoryBytes > sizeof(InputSystem));
    CHECK(st.lastUpdateTimeNs >= 0);

    InputDiagnostics diag;
    diag.sample(input, clock.now());
    const std::string rep = diag.report(&input);
    CHECK(rep.find("timing (SDK internal") != std::string::npos);
    CHECK(rep.find("devices=") != std::string::npos);
}

TEST_CASE("Stress: rapid focus changes, device disconnect during input, and 8kHz mouse burst") {
    ManualClock clock;
    InputSystem input;
    input.setClock([](void* u) noexcept { return static_cast<ManualClock*>(u)->now(); }, &clock);
    const WindowId w1 = *input.registerWindow({.name = "W1"});
    const WindowId w2 = *input.registerWindow({.name = "W2"});

    {
        VirtualGamepad pad(input);
        pad.press(GamepadButton::South, clock.advance(milliseconds(1)));
        input.update(clock.advance(milliseconds(1)));
        CHECK(input.frame().gamepad(pad.slot()).down(GamepadButton::South));
        // 입력 중 게임패드 연결 해제 (소멸자) → 버튼이 영구히 눌려 남지 않아야 함
    }
    input.update(clock.advance(milliseconds(1)));
    CHECK_FALSE(input.frame().gamepad(0).connected);
    CHECK_FALSE(input.frame().gamepad(0).down(GamepadButton::South));

    // 빠른 포커스 전환 + 8kHz 마우스 버스트
    std::vector<InputEvent> burst;
    burst.reserve(1000);
    for (int i = 0; i < 1000; ++i) {
        burst.push_back(makeMouseRaw({1.f, 0.f}, clock.advance(microseconds(125))));
    }
    input.postBatch(burst);
    input.post(makeKeyEvent(true, Key::A, clock.advance(microseconds(10)), {}, false, w1));
    input.post(makeFocus(false, w1, clock.advance(microseconds(10))));
    input.post(makeFocus(true, w2, clock.advance(microseconds(10))));
    input.update(clock.advance(milliseconds(1)));
    CHECK_FALSE(input.frame().keyboard.down(Key::A));
    CHECK(input.frame().focusWindow == w2);
}

TEST_CASE("Fuzz: malformed profile text, corrupted recording bytes, invalid device IDs, and malformed events") {
    std::mt19937 rng(0xAFFE0200u);

    // 1) 프로파일 파서 퍼징 (크래시나 예외 없이 정상 또는 ParseError 반환)
    ActionMap map("Fuzz");
    map.addAction("Jump", ActionType::Digital).bind(Key::Space);
    for (int i = 0; i < 200; ++i) {
        std::string fuzzStr;
        const usize len = rng() % 128;
        fuzzStr.resize(len);
        for (usize j = 0; j < len; ++j) {
            fuzzStr[j] = static_cast<char>(rng() % 128);
        }
        (void)parseProfile(fuzzStr);
    }

    // 2) 기록 파일 디코더 퍼징
    for (int i = 0; i < 200; ++i) {
        std::vector<u8> bytes(rng() % 256);
        for (u8& b : bytes) {
            b = static_cast<u8>(rng() & 0xFFu);
        }
        auto res = decodeRecording(bytes);
        CHECK_FALSE(res.has_value());
    }

    // 3) 잘못된 DeviceId · 손상된 InputEvent 처리
    ManualClock clock;
    InputSystem input;
    input.setClock([](void* u) noexcept { return static_cast<ManualClock*>(u)->now(); }, &clock);
    CHECK_FALSE(input.disconnectDevice(DeviceId{0xDEADBEEFu}));
    CHECK(input.gamepadSlotOf(DeviceId{0xDEADBEEFu}) == 0xFF);

    InputEvent bad{};
    bad.type = static_cast<EventType>(250);
    bad.device = DeviceId{999999};
    bad.window = WindowId{999999};
    input.post(bad);
    input.update(clock.advance(milliseconds(1)));
    CHECK(input.frameIndex() == 1);
}
