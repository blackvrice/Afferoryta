// Event 모듈: 큐 크기 · 넘침 정책 · 합치기 · sequence · 디스패처 · 멀티스레드 post
#include <doctest/doctest.h>

#include <atomic>
#include <thread>
#include <vector>

#include <afferoryta/event/ConcurrentEventQueue.hpp>
#include <afferoryta/event/EventDispatcher.hpp>
#include <afferoryta/event/EventQueue.hpp>

#include "../support/TestInput.hpp"

using namespace afferoryta;

TEST_CASE("EventQueue: capacity floor and FIFO order") {
    EventQueue q({.capacity = 4});
    CHECK(q.capacity() == 16); // 최소 16
    for (int i = 0; i < 10; ++i) {
        InputEvent e = makeKeyEvent(true, Key::A, static_cast<Timestamp>(i + 1));
        CHECK(q.push(e) == PushResult::Queued);
    }
    InputEvent out;
    Timestamp prev = 0;
    while (q.pop(out)) {
        CHECK(out.timestamp > prev);
        prev = out.timestamp;
    }
    CHECK(q.empty());
}

TEST_CASE("EventQueue: DropNewest drops lossy events but grows for critical ones") {
    EventQueue q({.capacity = 16, .maxCapacity = 32, .overflow = OverflowPolicy::DropNewest, .coalesce = CoalescePolicy::Never});
    for (int i = 0; i < 16; ++i) {
        REQUIRE(q.push(makeKeyEvent(true, Key::A, 1)) == PushResult::Queued);
    }
    // 꽉 참: 마우스 이동 (lossy) 은 버린다
    CHECK(q.push(makeMouseMove({1, 1}, {1, 1}, 2)) == PushResult::DroppedLossy);
    CHECK(q.stats().droppedLossy == 1);
    // 키 (critical) 는 maxCapacity 까지 늘린다
    CHECK(q.push(makeKeyEvent(false, Key::A, 3)) == PushResult::Grown);
    CHECK(q.capacity() == 32);
    for (int i = 0; i < 15; ++i) {
        REQUIRE(q.push(makeKeyEvent(true, Key::B, 4)) == PushResult::Queued);
    }
    // 한계: critical 도 잃는다 → overflow 표시 (InputSystem 이 모든 입력을 뗀다)
    CHECK(q.push(makeKeyEvent(false, Key::B, 5)) == PushResult::DroppedCritical);
    CHECK(q.stats().droppedCritical == 1);
    CHECK(q.takeOverflowed());
    CHECK_FALSE(q.takeOverflowed()); // 한 번만
}

TEST_CASE("EventQueue: WhenFull coalesces consecutive mouse motion") {
    EventQueue q({.capacity = 16, .maxCapacity = 16, .coalesce = CoalescePolicy::WhenFull});
    for (int i = 0; i < 16; ++i) {
        REQUIRE(q.push(makeMouseMove({float(i), 0}, {1, 0}, 1)) == PushResult::Queued);
    }
    CHECK(q.push(makeMouseMove({100, 0}, {1, 0}, 2)) == PushResult::Coalesced);
    const InputEvent& last = q[q.size() - 1];
    CHECK(last.payload.mouseMove.position.x == doctest::Approx(100.f));
    CHECK(last.payload.mouseMove.delta.x == doctest::Approx(2.f)); // 이동량은 더해진다 (잃지 않는다)
}

TEST_CASE("splitTextEvents never splits a UTF-8 sequence") {
    const std::string s = "가나다라마바사아자차카타파하"; // 14 × 3 바이트 = 42
    std::vector<InputEvent> parts;
    splitTextEvents(EventType::TextInput, s, 1, {}, [&](const InputEvent& e) { parts.push_back(e); });
    REQUIRE(parts.size() == 2);
    CHECK(parts[0].has(kFlagTextMore));
    CHECK_FALSE(parts[1].has(kFlagTextMore));
    CHECK(parts[0].payload.text.length % 3 == 0);
    CHECK(std::string(parts[0].payload.text.text()) + std::string(parts[1].payload.text.text()) == s);
}

TEST_CASE("ConcurrentEventQueue: gap-free sequence and multithreaded producers") {
    ConcurrentEventQueue q({.capacity = 1024, .maxCapacity = 1u << 16});
    constexpr int kThreads = 4;
    constexpr int kPerThread = 5000;
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&q, t] {
            for (int i = 0; i < kPerThread; ++i) {
                InputEvent e = makeKeyEvent((i & 1) == 0, static_cast<Key>(static_cast<int>(Key::A) + t), static_cast<Timestamp>(i + 1));
                (void)q.push(e);
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }
    EventQueue front;
    q.swapOut(front);
    REQUIRE(front.size() == kThreads * kPerThread);
    u64 expected = 1;
    std::array<Timestamp, kThreads> lastPerThread{};
    bool orderOk = true;
    front.drain([&](const InputEvent& e) {
        if (e.sequence != expected++) {
            orderOk = false;
        }
        const usize t = static_cast<usize>(e.payload.key.key) - static_cast<usize>(Key::A);
        if (e.timestamp <= lastPerThread[t]) {
            orderOk = false; // 한 스레드 안의 순서는 보존된다
        }
        lastPerThread[t] = e.timestamp;
    });
    CHECK(orderOk);
    CHECK(q.lastSequence() == kThreads * kPerThread);
}

TEST_CASE("EventDispatcher: priority, consumption and RAII unsubscription") {
    EventDispatcher d;
    std::vector<int> order;
    Subscription low = d.subscribe(EventFilter::all(), [&](const InputEvent&) {
        order.push_back(0);
        return EventReply::passed();
    }, 0);
    Subscription high = d.subscribe(EventFilter::types({EventType::KeyDown}), [&](const InputEvent&) {
        order.push_back(10);
        return EventReply::consumed();
    }, 10);
    CHECK(d.dispatch(makeKeyEvent(true, Key::A, 1)));
    CHECK(order == std::vector<int>{10}); // 소비되면 아래로 가지 않는다
    order.clear();
    CHECK_FALSE(d.dispatch(makeKeyEvent(false, Key::A, 2))); // KeyUp 은 high 필터에 안 맞는다
    CHECK(order == std::vector<int>{0});
    high.reset();
    CHECK(d.subscriberCount() == 1);
    {
        Subscription tmp = d.subscribe(EventFilter::all(), [](const InputEvent&) { return EventReply{}; });
        CHECK(d.subscriberCount() == 2);
    }
    CHECK(d.subscriberCount() == 1);
}

TEST_CASE("InputSystem: thread-safe post from many threads, every event processed in order") {
    test::TestInput t;
    constexpr int kThreads = 4;
    constexpr int kPerThread = 2000;
    std::atomic<bool> go{false};
    std::vector<std::thread> threads;
    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&] {
            while (!go.load()) {
            }
            for (int k = 0; k < kPerThread; ++k) {
                InputEvent e = makeMouseRaw({1.f, 0.f}, 0);
                t.input.post(e);
            }
        });
    }
    go = true;
    for (auto& th : threads) {
        th.join();
    }
    t.frame();
    const InputSnapshot& s = t.input.frame();
    // 큐가 넘치지 않았다면 (기본 4096 + 늘림) 모든 원 이동이 더해진다 (합치기도 이동량을 보존한다)
    CHECK(s.mouse.rawDelta.x == doctest::Approx(float(kThreads * kPerThread)));
    CHECK_FALSE(s.overflowed);
}

TEST_CASE("InputSystem: queue overflow releases held input instead of leaving it stuck") {
    InputSystemConfig cfg;
    cfg.queue = {.capacity = 16, .maxCapacity = 16, .overflow = OverflowPolicy::DropNewest, .coalesce = CoalescePolicy::Never};
    test::TestInput t(cfg);
    t.key(Key::W, true);
    t.frame();
    REQUIRE(t.input.frame().keyboard.down(Key::W));
    for (int i = 0; i < 16; ++i) {
        t.key(Key::A, (i & 1) == 0);
    }
    t.key(Key::W, false); // 잃어버린다
    t.frame();
    CHECK(t.input.frame().overflowed);
    CHECK_FALSE(t.input.frame().keyboard.down(Key::W)); // 눌린 채 고정되지 않는다
    CHECK(t.input.stats().overflowResets == 1);
}
