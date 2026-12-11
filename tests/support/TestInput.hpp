#pragma once
// 테스트 공용: 수동 시계 + Headless 백엔드를 가진 InputSystem. 실제 장치 · 창 없이 CI 에서 돈다.
#include <memory>

#include <afferoryta/core/Time.hpp>
#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/HeadlessBackend.hpp>

namespace afferoryta::test {

struct TestInput {
    explicit TestInput(InputSystemConfig cfg = {}, HeadlessBackend::Options opts = {}) : input(std::move(cfg)) {
        input.setClock(&clockFn, this);
        auto b = std::make_unique<HeadlessBackend>(opts);
        backend = b.get();
        (void)input.setBackend(std::move(b));
    }
    static Timestamp clockFn(void* u) noexcept { return static_cast<TestInput*>(u)->clock.now(); }

    // 시계를 d 만큼 옮기고 프레임 갱신
    void frame(Duration d = milliseconds(16)) {
        clock.advance(d);
        input.update(clock.now());
    }
    // 이벤트를 지금 시각으로 넣고 시계를 1 µs 옮긴다 (순서 · 시간 구분)
    u64 post(InputEvent e) {
        if (e.timestamp == 0) {
            e.timestamp = clock.now();
        }
        const u64 s = input.post(e);
        clock.advance(microseconds(1));
        return s;
    }
    void key(Key k, bool down) { post(makeKeyEvent(down, k, 0)); }

    ManualClock clock;
    InputSystem input;
    HeadlessBackend* backend = nullptr;
};

} // namespace afferoryta::test
