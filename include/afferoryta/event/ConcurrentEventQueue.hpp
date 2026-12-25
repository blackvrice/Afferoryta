#pragma once
// 여러 스레드가 이벤트를 넣는 큐 (Event 모듈) — InputSystem 의 입구.
//
// 실행 모델 (docs/THREADING.md):
//   생산자 (어느 스레드든: 창 메시지 펌프 · Raw Input 스레드 · 게임패드 폴링 스레드 · 가상 장치) → push()
//   소비자 (갱신 스레드 하나: InputSystem::update) → swapOut(front)
// push 는 짧은 뮤텍스 구간에서 sequence 를 붙이고 뒤 버퍼에 넣는다 → 모든 이벤트가 하나의 전역 순서를 갖는다 (sequence 순 =
// 받은 순). swapOut 은 잠금 안에서 앞 · 뒤 버퍼를 바꾸기만 한다 (O(1)) — 소비자가 처리하는 동안 생산자를 막지 않는다.
// 잠금 없는 (lock-free) 구조는 쓰지 않았다: 벤치마크 (docs/BENCHMARKS.md) 에서 8 kHz 마우스 + 패드 4 개의 경합이
// 측정상 문제가 되지 않았다. 측정 결과가 바뀌면 다시 검토한다.
//
// 스레드 안전: push · stats 는 어느 스레드에서나. swapOut 은 한 소비자 스레드에서만.

#include <mutex>
#include <span>

#include <afferoryta/event/EventQueue.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324) // alignas(64) 캐시 라인 패딩은 의도적 (False Sharing 방지)
#endif

class ConcurrentEventQueue {
public:
    explicit ConcurrentEventQueue(EventQueueConfig config = {});

    // timestamp 가 0 이면 지금 시각을 넣는다. 반환: 붙인 sequence (버려졌으면 0)
    u64 push(InputEvent e);
    // 여러 이벤트를 단일 락 획득으로 한 번에 넣는다 (고빈도 마우스 · 다중 생산자 경합 절감).
    // 반환: 마지막으로 붙인 sequence (모두 버려졌거나 비어 있으면 0). outQueued 에 실제 적재/합치기 수를 기록한다.
    u64 pushBatch(std::span<const InputEvent> events, usize* outQueued = nullptr);
    // 쌓인 이벤트를 front 로 옮긴다 (front 는 비어 있어야 한다 — 비어 있지 않으면 먼저 비운다).
    void swapOut(EventQueue& front);
    [[nodiscard]] EventQueueStats stats() const;
    [[nodiscard]] u64 lastSequence() const;
    [[nodiscard]] usize pending() const;
    [[nodiscard]] usize capacity() const;
    // 받은 순서대로 sequence 를 붙이는 기준 시계 (테스트 · 재생: ManualClock 처럼 고정). nullptr = monotonicNow
    using ClockFn = Timestamp (*)(void* user) noexcept;
    void setClock(ClockFn fn, void* user) noexcept;

private:
    // 캐시 라인 경계 정렬로 인접 멤버와의 False Sharing 방지
    alignas(64) mutable std::mutex m_mutex;
    EventQueue m_back;
    u64 m_sequence = 0;
    ClockFn m_clock = nullptr;
    void* m_clockUser = nullptr;
};

#if defined(_MSC_VER)
#pragma warning(pop)
#endif

} // namespace afferoryta
