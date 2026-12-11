#include <afferoryta/touch/Touch.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

usize TouchState::activeCount() const noexcept {
    usize n = 0;
    for (const TouchPoint& p : m_points) {
        n += p.active() ? 1u : 0u;
    }
    return n;
}

const TouchPoint* TouchState::find(u64 touchId) const noexcept {
    for (const TouchPoint& p : m_points) {
        if (p.phase != TouchPhase::None && p.touchId == touchId) {
            return &p;
        }
    }
    return nullptr;
}

TouchPoint* TouchState::findMutable(u64 id) noexcept {
    for (TouchPoint& p : m_points) {
        if (p.active() && p.touchId == id) {
            return &p;
        }
    }
    return nullptr;
}

void TouchState::beginInterval() noexcept {
    for (TouchPoint& p : m_points) {
        if (p.phase == TouchPhase::Ended || p.phase == TouchPhase::Cancelled) {
            p = TouchPoint{};
        } else if (p.phase == TouchPhase::Began || p.phase == TouchPhase::Moved) {
            p.phase = TouchPhase::Stationary;
            p.delta = {};
        }
    }
}

void TouchState::applyBegin(u64 id, WindowId w, Vec2 pos, f32 pressure, Vec2 contact, Timestamp t) noexcept {
    if (TouchPoint* existing = findMutable(id)) {
        // 같은 id 의 Begin 이 다시 옴 (Up 을 잃었다) — 이어서 쓴다
        existing->position = pos;
        existing->pressure = pressure;
        existing->lastTime = t;
        return;
    }
    for (TouchPoint& p : m_points) {
        if (p.phase == TouchPhase::None) {
            p = TouchPoint{id, TouchPhase::Began, w, pos, pos, {}, pressure, contact, t, t};
            return;
        }
    }
    ++m_dropped;
}

void TouchState::applyMove(u64 id, Vec2 pos, f32 pressure, Vec2 contact, Timestamp t) noexcept {
    TouchPoint* p = findMutable(id);
    if (p == nullptr) {
        return;
    }
    p->delta += pos - p->position;
    p->position = pos;
    p->pressure = pressure;
    p->contactSize = contact;
    p->lastTime = t;
    if (p->phase != TouchPhase::Began) {
        p->phase = TouchPhase::Moved;
    }
}

void TouchState::applyEnd(u64 id, Vec2 pos, bool cancelled, Timestamp t) noexcept {
    TouchPoint* p = findMutable(id);
    if (p == nullptr) {
        return;
    }
    p->delta += pos - p->position;
    p->position = pos;
    p->lastTime = t;
    p->phase = cancelled ? TouchPhase::Cancelled : TouchPhase::Ended;
}

void TouchState::cancelAll(Timestamp t) noexcept {
    for (TouchPoint& p : m_points) {
        if (p.active()) {
            p.phase = TouchPhase::Cancelled;
            p.lastTime = t;
        }
    }
}

} // namespace afferoryta
