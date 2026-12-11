#pragma once
// 이벤트 큐 (Event 모듈).
//
// EventQueue — 한 스레드용 원형 버퍼. 용량을 생성할 때 한 번 할당하고 (사전 할당) 평상시 push · pop 은 할당이 없다.
//
// ■ 초과 처리 정책 (docs/ARCHITECTURE.md "이벤트 큐")
//   큐가 꽉 찼을 때 들어온 이벤트 e 에 대해, 순서대로:
//   1. coalesce != Never 이고 e 와 큐의 마지막 이벤트가 합칠 수 있는 이동 이벤트 (같은 종류 · 창 · 장치 · 슬롯/축/접촉) 이면
//      합친다 (위치 = 새 값, 이동량 = 합, 축 = 새 값). 손실: 중간 위치 표본만. 누름 · 뗌 · 텍스트는 합치지 않는다.
//   2. e 가 손실 가능 이벤트 (isLossyEvent: 이동 · 원 이동 · 축 · 터치/펜 이동) 이고 overflow == DropNewest 이면 e 를 버린다
//      (droppedLossy 증가). 상태는 다음 이동 이벤트로 회복된다.
//   3. 그 밖 (누름 · 뗌 · 텍스트 · 장치 · 포커스) 은 **버리지 않는다**: 용량을 두 배로 늘린다 (maxCapacity 까지).
//      maxCapacity 에 닿으면 그때만 버리고 droppedCritical 을 센다 — overflowed() 가 true 가 되고 InputSystem 은 다음
//      갱신에서 모든 입력을 떼어 (releaseAll) 키가 눌린 채 고정되지 않게 한다.
//   overflow == Grow 이면 2 단계 없이 손실 가능 이벤트도 늘려서 넣는다.
//   coalesce == Always 이면 꽉 차지 않아도 1 단계를 한다 (8 kHz 마우스의 원 이동을 프레임당 수십 개로 줄인다).
//
// 스레드 안전: 없음. 여러 생산자는 ConcurrentEventQueue 를 쓴다.

#include <vector>

#include <afferoryta/event/InputEvent.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

enum class OverflowPolicy : u8 { DropNewest = 0, Grow };
enum class CoalescePolicy : u8 { Never = 0, WhenFull, Always };

struct EventQueueConfig {
    u32 capacity = 4096;           // 처음 용량 (이벤트 수, 64 바이트씩 → 256 KiB)
    u32 maxCapacity = 1u << 20;    // 늘릴 수 있는 한계 (64 MiB)
    OverflowPolicy overflow = OverflowPolicy::DropNewest;
    CoalescePolicy coalesce = CoalescePolicy::WhenFull;
};

enum class PushResult : u8 { Queued = 0, Coalesced, Grown, DroppedLossy, DroppedCritical };

struct EventQueueStats {
    u64 pushed = 0;
    u64 coalesced = 0;
    u64 droppedLossy = 0;
    u64 droppedCritical = 0;
    u64 grown = 0;
    u32 highWater = 0;
};

class EventQueue {
public:
    explicit EventQueue(EventQueueConfig config = {});

    PushResult push(const InputEvent& e);
    [[nodiscard]] bool pop(InputEvent& out) noexcept;
    [[nodiscard]] const InputEvent& front() const noexcept { return m_buffer[m_head]; }
    [[nodiscard]] const InputEvent& operator[](usize i) const noexcept { return m_buffer[wrap(m_head + i)]; }
    [[nodiscard]] usize size() const noexcept { return m_size; }
    [[nodiscard]] bool empty() const noexcept { return m_size == 0; }
    [[nodiscard]] usize capacity() const noexcept { return m_buffer.size(); }
    void clear() noexcept;

    // 앞에서부터 차례로 f(const InputEvent&) 를 부르고 비운다
    template <class F>
    void drain(F&& f) {
        while (m_size > 0) {
            const InputEvent& e = m_buffer[m_head];
            f(e);
            m_head = wrap(m_head + 1);
            --m_size;
        }
        m_head = 0;
    }

    [[nodiscard]] const EventQueueStats& stats() const noexcept { return m_stats; }
    // droppedCritical 이 있었나 (읽으면 지워진다)
    [[nodiscard]] bool takeOverflowed() noexcept;
    [[nodiscard]] const EventQueueConfig& config() const noexcept { return m_config; }
    void swap(EventQueue& other) noexcept;

private:
    [[nodiscard]] usize wrap(usize i) const noexcept { return i >= m_buffer.size() ? i - m_buffer.size() : i; }
    bool tryCoalesce(const InputEvent& e) noexcept;
    bool grow();
    void pushUnchecked(const InputEvent& e) noexcept;

    EventQueueConfig m_config;
    std::vector<InputEvent> m_buffer;
    usize m_head = 0;
    usize m_size = 0;
    EventQueueStats m_stats;
    bool m_overflowed = false;
};

// 두 이동 이벤트를 합칠 수 있나 (같은 종류 · 창 · 장치 · 대상) — 합치면 into 가 바뀐다
[[nodiscard]] bool coalesceEvents(InputEvent& into, const InputEvent& next) noexcept;

} // namespace afferoryta
