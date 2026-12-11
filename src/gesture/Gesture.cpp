#include <afferoryta/gesture/Gesture.hpp>

#include <algorithm>
#include <cmath>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {
constexpr u64 kMousePointerId = ~u64{0};
constexpr f32 kPi = 3.14159265358979f;

f32 wrapAngle(f32 a) noexcept {
    while (a > kPi) {
        a -= 2.f * kPi;
    }
    while (a < -kPi) {
        a += 2.f * kPi;
    }
    return a;
}
} // namespace

std::string_view gestureTypeName(GestureType t) noexcept {
    switch (t) {
    case GestureType::Tap:
        return "Tap";
    case GestureType::DoubleTap:
        return "DoubleTap";
    case GestureType::LongPress:
        return "LongPress";
    case GestureType::Swipe:
        return "Swipe";
    case GestureType::Drag:
        return "Drag";
    case GestureType::Pinch:
        return "Pinch";
    case GestureType::Rotate:
        return "Rotate";
    case GestureType::Pan:
        return "Pan";
    }
    return "Unknown";
}

GestureRecognizer::GestureRecognizer(GestureConfig config) : m_config(config) { m_events.reserve(16); }

GestureRecognizer::Pointer* GestureRecognizer::find(u64 id) noexcept {
    for (Pointer& p : m_pointers) {
        if (p.active && p.id == id) {
            return &p;
        }
    }
    return nullptr;
}

usize GestureRecognizer::activeCount() const noexcept {
    usize n = 0;
    for (const Pointer& p : m_pointers) {
        n += p.active ? 1u : 0u;
    }
    return n;
}

void GestureRecognizer::apply(const InputEvent& e) {
    switch (e.type) {
    case EventType::TouchBegin:
        pointerDown(e.payload.touch.touchId, e.payload.touch.position, e.window, e.timestamp);
        break;
    case EventType::TouchMove:
        pointerMove(e.payload.touch.touchId, e.payload.touch.position, e.timestamp);
        break;
    case EventType::TouchEnd:
    case EventType::TouchCancel:
        pointerUp(e.payload.touch.touchId, e.payload.touch.position, e.timestamp, e.type == EventType::TouchCancel);
        break;
    case EventType::MouseButtonDown:
        if (m_config.mouseAsTouch && e.payload.mouseButton.button == MouseButton::Left) {
            pointerDown(kMousePointerId, e.payload.mouseButton.position, e.window, e.timestamp);
        }
        break;
    case EventType::MouseMove:
        if (m_config.mouseAsTouch) {
            pointerMove(kMousePointerId, e.payload.mouseMove.position, e.timestamp);
        }
        break;
    case EventType::MouseButtonUp:
        if (m_config.mouseAsTouch && e.payload.mouseButton.button == MouseButton::Left) {
            pointerUp(kMousePointerId, e.payload.mouseButton.position, e.timestamp, false);
        }
        break;
    case EventType::FocusLost:
        cancel(e.timestamp);
        break;
    default:
        break;
    }
}

void GestureRecognizer::pointerDown(u64 id, Vec2 pos, WindowId w, Timestamp t) {
    if (find(id) != nullptr) {
        return;
    }
    Pointer* slot = nullptr;
    for (Pointer& p : m_pointers) {
        if (!p.active) {
            slot = &p;
            break;
        }
    }
    if (slot == nullptr) {
        return; // 세 번째 손가락 이상은 무시
    }
    *slot = Pointer{id, true, pos, pos, pos, t, t};
    m_window = w;
    if (activeCount() == 1) {
        m_single = SingleState::Possible;
    } else {
        // 두 번째 손가락: 한 손가락 제스처 취소
        if (m_single == SingleState::Dragging) {
            const Pointer& first = m_pointers[0].active && m_pointers[0].id != id ? m_pointers[0] : m_pointers[1];
            GestureEvent ge;
            ge.type = GestureType::Drag;
            ge.phase = GesturePhase::Cancelled;
            ge.window = m_window;
            ge.time = t;
            ge.position = first.position;
            ge.translation = first.position - first.start;
            emit(ge);
        }
        m_single = SingleState::Cancelled;
        beginTwo(t);
    }
}

void GestureRecognizer::beginTwo(Timestamp t) {
    const Vec2 a = m_pointers[0].position;
    const Vec2 b = m_pointers[1].position;
    const Vec2 d = b - a;
    m_two = true;
    m_twoStartDistance = std::max(d.length(), 1e-3f);
    m_twoStartAngle = std::atan2(d.y, d.x);
    m_twoStartCenter = (a + b) * 0.5f;
    m_twoLastScale = 1.f;
    m_twoLastAngle = 0.f;
    m_twoLastCenter = m_twoStartCenter;
    for (GestureType type : {GestureType::Pinch, GestureType::Rotate, GestureType::Pan}) {
        GestureEvent ge;
        ge.type = type;
        ge.phase = GesturePhase::Began;
        ge.window = m_window;
        ge.time = t;
        ge.position = m_twoStartCenter;
        ge.pointerCount = 2;
        emit(ge);
    }
}

void GestureRecognizer::pointerMove(u64 id, Vec2 pos, Timestamp t) {
    Pointer* p = find(id);
    if (p == nullptr) {
        return;
    }
    p->previous = p->position;
    p->position = pos;
    p->lastTime = t;

    if (m_two && activeCount() == 2) {
        const Vec2 a = m_pointers[0].position;
        const Vec2 b = m_pointers[1].position;
        const Vec2 d = b - a;
        const f32 scale = std::max(d.length(), 1e-3f) / m_twoStartDistance;
        const f32 angle = wrapAngle(std::atan2(d.y, d.x) - m_twoStartAngle);
        const Vec2 center = (a + b) * 0.5f;
        GestureEvent pinch;
        pinch.type = GestureType::Pinch;
        pinch.phase = GesturePhase::Changed;
        pinch.window = m_window;
        pinch.time = t;
        pinch.position = center;
        pinch.scale = scale;
        pinch.scaleDelta = m_twoLastScale > 0.f ? scale / m_twoLastScale : 1.f;
        pinch.pointerCount = 2;
        emit(pinch);
        GestureEvent rot = pinch;
        rot.type = GestureType::Rotate;
        rot.scale = 1.f;
        rot.scaleDelta = 1.f;
        rot.rotation = angle;
        rot.rotationDelta = wrapAngle(angle - m_twoLastAngle);
        emit(rot);
        GestureEvent pan = pinch;
        pan.type = GestureType::Pan;
        pan.scale = 1.f;
        pan.scaleDelta = 1.f;
        pan.delta = center - m_twoLastCenter;
        pan.translation = center - m_twoStartCenter;
        emit(pan);
        m_twoLastScale = scale;
        m_twoLastAngle = angle;
        m_twoLastCenter = center;
        return;
    }

    const f32 moved = (p->position - p->start).length();
    if (m_single == SingleState::Possible && moved > m_config.dragThreshold) {
        m_single = SingleState::Dragging;
        GestureEvent ge;
        ge.type = GestureType::Drag;
        ge.phase = GesturePhase::Began;
        ge.window = m_window;
        ge.time = t;
        ge.position = p->position;
        ge.delta = p->position - p->start;
        ge.translation = ge.delta;
        emit(ge);
    } else if (m_single == SingleState::Dragging) {
        GestureEvent ge;
        ge.type = GestureType::Drag;
        ge.phase = GesturePhase::Changed;
        ge.window = m_window;
        ge.time = t;
        ge.position = p->position;
        ge.delta = p->position - p->previous;
        ge.translation = p->position - p->start;
        emit(ge);
    }
}

void GestureRecognizer::endTwo(Timestamp t, bool cancelled) {
    if (!m_two) {
        return;
    }
    m_two = false;
    for (GestureType type : {GestureType::Pinch, GestureType::Rotate, GestureType::Pan}) {
        GestureEvent ge;
        ge.type = type;
        ge.phase = cancelled ? GesturePhase::Cancelled : GesturePhase::Ended;
        ge.window = m_window;
        ge.time = t;
        ge.position = m_twoLastCenter;
        ge.scale = type == GestureType::Pinch ? m_twoLastScale : 1.f;
        ge.rotation = type == GestureType::Rotate ? m_twoLastAngle : 0.f;
        ge.translation = type == GestureType::Pan ? m_twoLastCenter - m_twoStartCenter : Vec2{};
        ge.pointerCount = 2;
        emit(ge);
    }
}

void GestureRecognizer::pointerUp(u64 id, Vec2 pos, Timestamp t, bool cancelled) {
    Pointer* p = find(id);
    if (p == nullptr) {
        return;
    }
    p->previous = p->position;
    p->position = pos;
    p->lastTime = t;

    if (m_two) {
        endTwo(t, cancelled);
        p->active = false;
        return; // 남은 손가락은 새 제스처를 시작하지 않는다 (모두 뗄 때까지 Cancelled)
    }

    const Pointer up = *p;
    p->active = false;
    if (cancelled) {
        if (m_single == SingleState::Dragging) {
            GestureEvent ge;
            ge.type = GestureType::Drag;
            ge.phase = GesturePhase::Cancelled;
            ge.window = m_window;
            ge.time = t;
            ge.position = pos;
            emit(ge);
        }
        m_single = SingleState::Idle;
        return;
    }

    const Duration held = elapsed(up.startTime, t);
    const Vec2 total = up.position - up.start;
    const f32 distance = total.length();
    const f32 secs = static_cast<f32>(std::max<f64>(toSeconds(held), 1e-3));
    const Vec2 velocity = total / secs;

    if (m_single == SingleState::Dragging) {
        GestureEvent ge;
        ge.type = GestureType::Drag;
        ge.phase = GesturePhase::Ended;
        ge.window = m_window;
        ge.time = t;
        ge.position = up.position;
        ge.translation = total;
        ge.velocity = velocity;
        emit(ge);
    }
    if ((m_single == SingleState::Dragging || m_single == SingleState::Possible) &&
        distance >= m_config.swipeMinDistance && velocity.length() >= m_config.swipeMinVelocity) {
        GestureEvent ge;
        ge.type = GestureType::Swipe;
        ge.phase = GesturePhase::Ended;
        ge.window = m_window;
        ge.time = t;
        ge.position = up.position;
        ge.translation = total;
        ge.velocity = velocity;
        if (std::fabs(total.x) >= std::fabs(total.y)) {
            ge.direction = total.x >= 0.f ? SwipeDirection::Right : SwipeDirection::Left;
        } else {
            ge.direction = total.y >= 0.f ? SwipeDirection::Down : SwipeDirection::Up; // 화면 좌표: y 아래 양수
        }
        emit(ge);
    } else if (m_single == SingleState::Possible && held <= m_config.tapMaxDuration && distance <= m_config.tapMaxMove) {
        const bool isDouble = !m_lastTapWasDouble && m_lastTapTime != 0 &&
                              elapsed(m_lastTapTime, up.startTime) <= m_config.doubleTapMaxInterval &&
                              (up.position - m_lastTapPosition).length() <= m_config.doubleTapMaxDistance;
        GestureEvent ge;
        ge.type = isDouble ? GestureType::DoubleTap : GestureType::Tap;
        ge.phase = GesturePhase::Ended;
        ge.window = m_window;
        ge.time = t;
        ge.position = up.position;
        emit(ge);
        m_lastTapTime = t;
        m_lastTapPosition = up.position;
        m_lastTapWasDouble = isDouble;
    }
    m_single = SingleState::Idle;
}

void GestureRecognizer::update(Timestamp now) {
    if (m_single != SingleState::Possible || m_two) {
        return;
    }
    for (const Pointer& p : m_pointers) {
        if (!p.active) {
            continue;
        }
        if (elapsed(p.startTime, now) >= m_config.longPressDuration &&
            (p.position - p.start).length() <= m_config.tapMaxMove) {
            GestureEvent ge;
            ge.type = GestureType::LongPress;
            ge.phase = GesturePhase::Began;
            ge.window = m_window;
            ge.time = now;
            ge.position = p.position;
            emit(ge);
            m_single = SingleState::LongPressed;
        }
        break;
    }
}

void GestureRecognizer::cancel(Timestamp now) {
    if (m_two) {
        endTwo(now, true);
    } else if (m_single == SingleState::Dragging) {
        GestureEvent ge;
        ge.type = GestureType::Drag;
        ge.phase = GesturePhase::Cancelled;
        ge.window = m_window;
        ge.time = now;
        emit(ge);
    }
    for (Pointer& p : m_pointers) {
        p.active = false;
    }
    m_single = SingleState::Idle;
}

} // namespace afferoryta
