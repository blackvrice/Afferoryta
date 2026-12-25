#include <afferoryta/event/ConcurrentEventQueue.hpp>
#include <afferoryta/event/EventQueue.hpp>

#include <algorithm>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

bool coalesceEvents(InputEvent& into, const InputEvent& next) noexcept {
    if (into.type != next.type || into.window != next.window || into.device != next.device ||
        into.flags != next.flags) {
        return false;
    }
    switch (next.type) {
    case EventType::MouseMove:
        into.payload.mouseMove.position = next.payload.mouseMove.position;
        into.payload.mouseMove.delta += next.payload.mouseMove.delta;
        break;
    case EventType::MouseRawMotion:
        into.payload.mouseRaw.delta += next.payload.mouseRaw.delta;
        break;
    case EventType::MouseWheel:
        into.payload.wheel.delta += next.payload.wheel.delta;
        into.payload.wheel.position = next.payload.wheel.position;
        break;
    case EventType::GamepadAxis:
        if (into.payload.gamepadAxis.slot != next.payload.gamepadAxis.slot ||
            into.payload.gamepadAxis.axis != next.payload.gamepadAxis.axis) {
            return false;
        }
        into.payload.gamepadAxis.value = next.payload.gamepadAxis.value;
        break;
    case EventType::TouchMove:
        if (into.payload.touch.touchId != next.payload.touch.touchId) {
            return false;
        }
        into.payload.touch = next.payload.touch;
        break;
    case EventType::PenMove:
        into.payload.pen = next.payload.pen;
        break;
    default:
        return false;
    }
    into.timestamp = next.timestamp; // 합친 이벤트의 시각 = 마지막 표본 (순서 보존: 뒤에 다른 이벤트가 없을 때만 합친다)
    into.sequence = next.sequence;
    return true;
}

EventQueue::EventQueue(EventQueueConfig config) : m_config(config) {
    m_config.capacity = std::max<u32>(m_config.capacity, 16);
    m_config.maxCapacity = std::max(m_config.maxCapacity, m_config.capacity);
    m_buffer.resize(m_config.capacity);
}

void EventQueue::pushUnchecked(const InputEvent& e) noexcept {
    m_buffer[wrap(m_head + m_size)] = e;
    ++m_size;
    ++m_stats.pushed;
    m_stats.highWater = std::max(m_stats.highWater, static_cast<u32>(m_size));
}

bool EventQueue::tryCoalesce(const InputEvent& e) noexcept {
    if (m_size == 0) {
        return false;
    }
    InputEvent& back = m_buffer[wrap(m_head + m_size - 1)];
    if (coalesceEvents(back, e)) {
        ++m_stats.coalesced;
        return true;
    }
    return false;
}

bool EventQueue::grow() {
    const usize cap = m_buffer.size();
    if (cap >= m_config.maxCapacity) {
        return false;
    }
    const usize newCap = std::min<usize>(cap * 2, m_config.maxCapacity);
    std::vector<InputEvent> next(newCap);
    for (usize i = 0; i < m_size; ++i) {
        next[i] = m_buffer[wrap(m_head + i)];
    }
    m_buffer.swap(next);
    m_head = 0;
    ++m_stats.grown;
    return true;
}

PushResult EventQueue::push(const InputEvent& e) {
    if (m_config.coalesce == CoalescePolicy::Always && tryCoalesce(e)) {
        return PushResult::Coalesced;
    }
    if (m_size < m_buffer.size()) {
        pushUnchecked(e);
        return PushResult::Queued;
    }
    // 꽉 참
    if (m_config.coalesce != CoalescePolicy::Never && tryCoalesce(e)) {
        return PushResult::Coalesced;
    }
    if (isLossyEvent(e.type) && m_config.overflow == OverflowPolicy::DropNewest) {
        ++m_stats.droppedLossy;
        return PushResult::DroppedLossy;
    }
    if (grow()) {
        pushUnchecked(e);
        return PushResult::Grown;
    }
    if (isLossyEvent(e.type)) {
        ++m_stats.droppedLossy;
        return PushResult::DroppedLossy;
    }
    ++m_stats.droppedCritical;
    m_overflowed = true;
    return PushResult::DroppedCritical;
}

bool EventQueue::pop(InputEvent& out) noexcept {
    if (m_size == 0) {
        return false;
    }
    out = m_buffer[m_head];
    m_head = wrap(m_head + 1);
    --m_size;
    if (m_size == 0) {
        m_head = 0;
    }
    return true;
}

void EventQueue::clear() noexcept {
    m_head = 0;
    m_size = 0;
}

bool EventQueue::takeOverflowed() noexcept {
    const bool v = m_overflowed;
    m_overflowed = false;
    return v;
}

void EventQueue::swap(EventQueue& other) noexcept {
    std::swap(m_config, other.m_config);
    m_buffer.swap(other.m_buffer);
    std::swap(m_head, other.m_head);
    std::swap(m_size, other.m_size);
    std::swap(m_overflowed, other.m_overflowed);
    // 통계는 각자 (누적) — 바꾸지 않는다
}

// --- ConcurrentEventQueue ---------------------------------------------------

ConcurrentEventQueue::ConcurrentEventQueue(EventQueueConfig config) : m_back(config) {}

u64 ConcurrentEventQueue::push(InputEvent e) {
    std::lock_guard lock(m_mutex);
    if (e.timestamp == 0) {
        e.timestamp = m_clock != nullptr ? m_clock(m_clockUser) : monotonicNow();
    }
    e.sequence = m_sequence + 1;
    const PushResult r = m_back.push(e);
    if (r == PushResult::DroppedLossy || r == PushResult::DroppedCritical) {
        return 0;
    }
    ++m_sequence; // 버려진 이벤트는 번호를 쓰지 않는다 → sequence 는 빈틈이 없다 (합친 이벤트는 마지막 번호를 갖는다)
    return e.sequence;
}

u64 ConcurrentEventQueue::pushBatch(std::span<const InputEvent> events, usize* outQueued) {
    if (outQueued != nullptr) {
        *outQueued = 0;
    }
    if (events.empty()) {
        return 0;
    }
    std::lock_guard lock(m_mutex);
    u64 lastSeq = 0;
    usize queued = 0;
    Timestamp cachedNow = 0;
    for (InputEvent e : events) {
        if (e.timestamp == 0) {
            if (cachedNow == 0) {
                cachedNow = m_clock != nullptr ? m_clock(m_clockUser) : monotonicNow();
            }
            e.timestamp = cachedNow;
        }
        e.sequence = m_sequence + 1;
        const PushResult r = m_back.push(e);
        if (r == PushResult::DroppedLossy || r == PushResult::DroppedCritical) {
            continue;
        }
        ++m_sequence;
        lastSeq = e.sequence;
        ++queued;
    }
    if (outQueued != nullptr) {
        *outQueued = queued;
    }
    return lastSeq;
}

void ConcurrentEventQueue::swapOut(EventQueue& front) {
    front.clear();
    (void)front.takeOverflowed();
    std::lock_guard lock(m_mutex);
    // 버퍼 · 넘침 표시가 front 로 간다 (front.takeOverflowed() 로 읽는다). 통계는 각 큐에 남는다.
    m_back.swap(front);
}

EventQueueStats ConcurrentEventQueue::stats() const {
    std::lock_guard lock(m_mutex);
    return m_back.stats();
}

u64 ConcurrentEventQueue::lastSequence() const {
    std::lock_guard lock(m_mutex);
    return m_sequence;
}

usize ConcurrentEventQueue::pending() const {
    std::lock_guard lock(m_mutex);
    return m_back.size();
}

usize ConcurrentEventQueue::capacity() const {
    std::lock_guard lock(m_mutex);
    return m_back.capacity();
}

void ConcurrentEventQueue::setClock(ClockFn fn, void* user) noexcept {
    std::lock_guard lock(m_mutex);
    m_clock = fn;
    m_clockUser = user;
}

} // namespace afferoryta
