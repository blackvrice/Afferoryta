#pragma once
// 제스처 인식 (Gesture 모듈): 탭 · 더블탭 · 롱프레스 · 스와이프 · 드래그 · 핀치 · 회전 · 팬.
//
//   GestureRecognizer g;                       // 터치 (+ 선택: 마우스 왼쪽 버튼을 손가락 하나로)
//   for (const InputEvent& e : events) g.apply(e);
//   g.update(now);                             // 롱프레스 타이머
//   for (const GestureEvent& ge : g.events()) { ... }  g.clearEvents();
//
// 한 손가락: Tap · DoubleTap · LongPress · Drag (Began/Changed/Ended) · Swipe (뗄 때 거리 · 속도 판정).
// 두 손가락: Pinch (scale) · Rotate (rotation, 라디안) · Pan (translation) — 셋 다 Began/Changed/Ended 로 같이 온다.
//   두 번째 손가락이 닿으면 한 손가락 제스처는 취소된다 (Drag 이면 Cancelled).
// 결정적: 시계를 읽지 않는다 (이벤트 시각 · update 인자만). 좌표 = 창 논리 단위. 출력 버퍼는 재사용 (할당은 첫 사용 때만).
// 스레드 안전: 없음.

#include <array>
#include <vector>

#include <afferoryta/core/Geometry.hpp>
#include <afferoryta/core/Ids.hpp>
#include <afferoryta/core/Time.hpp>
#include <afferoryta/event/InputEvent.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

enum class GestureType : u8 { Tap = 0, DoubleTap, LongPress, Swipe, Drag, Pinch, Rotate, Pan };
enum class GesturePhase : u8 { Began = 0, Changed, Ended, Cancelled };
enum class SwipeDirection : u8 { None = 0, Left, Right, Up, Down };

[[nodiscard]] std::string_view gestureTypeName(GestureType t) noexcept;

struct GestureEvent {
    GestureType type = GestureType::Tap;
    GesturePhase phase = GesturePhase::Ended;
    WindowId window;
    Timestamp time = 0;
    Vec2 position;        // 제스처 중심 (한 손가락 = 그 위치, 두 손가락 = 중점)
    Vec2 delta;           // 이번 변화 (Drag · Pan)
    Vec2 translation;     // 시작부터 누적 (Drag · Pan)
    Vec2 velocity;        // 논리 단위/초 (Swipe · Drag 끝)
    f32 scale = 1.f;      // Pinch: 시작 대비 누적 배율
    f32 scaleDelta = 1.f; // Pinch: 이번 배율
    f32 rotation = 0.f;   // Rotate: 시작 대비 누적 (라디안, 반시계 양수)
    f32 rotationDelta = 0.f;
    SwipeDirection direction = SwipeDirection::None;
    u8 pointerCount = 1;
};

struct GestureConfig {
    Duration tapMaxDuration = milliseconds(300);
    f32 tapMaxMove = 10.f;
    Duration doubleTapMaxInterval = milliseconds(350);
    f32 doubleTapMaxDistance = 24.f;
    Duration longPressDuration = milliseconds(500);
    f32 dragThreshold = 10.f;
    f32 swipeMinDistance = 60.f;
    f32 swipeMinVelocity = 400.f; // 논리 단위/초
    bool mouseAsTouch = false;    // 마우스 왼쪽 버튼 = 손가락 하나 (데스크톱 테스트 · 펜 없는 편집기)
};

class GestureRecognizer {
public:
    explicit GestureRecognizer(GestureConfig config = {});
    void setConfig(const GestureConfig& c) noexcept { m_config = c; }

    void apply(const InputEvent& e);
    void update(Timestamp now);
    void cancel(Timestamp now); // 포커스 잃음 · 컨텍스트 전환

    [[nodiscard]] const std::vector<GestureEvent>& events() const noexcept { return m_events; }
    void clearEvents() noexcept { m_events.clear(); }

private:
    struct Pointer {
        u64 id = 0;
        bool active = false;
        Vec2 start;
        Vec2 position;
        Vec2 previous;
        Timestamp startTime = 0;
        Timestamp lastTime = 0;
    };
    enum class SingleState : u8 { Idle, Possible, Dragging, LongPressed, Cancelled };

    void pointerDown(u64 id, Vec2 pos, WindowId w, Timestamp t);
    void pointerMove(u64 id, Vec2 pos, Timestamp t);
    void pointerUp(u64 id, Vec2 pos, Timestamp t, bool cancelled);
    Pointer* find(u64 id) noexcept;
    usize activeCount() const noexcept;
    void beginTwo(Timestamp t);
    void endTwo(Timestamp t, bool cancelled);
    void emit(GestureEvent e) { m_events.push_back(e); }

    GestureConfig m_config;
    std::array<Pointer, 2> m_pointers{};
    WindowId m_window;
    SingleState m_single = SingleState::Idle;
    bool m_two = false;
    f32 m_twoStartDistance = 1.f;
    f32 m_twoStartAngle = 0.f;
    Vec2 m_twoStartCenter;
    f32 m_twoLastScale = 1.f;
    f32 m_twoLastAngle = 0.f;
    Vec2 m_twoLastCenter;
    Timestamp m_lastTapTime = 0;
    Vec2 m_lastTapPosition;
    bool m_lastTapWasDouble = false;
    std::vector<GestureEvent> m_events;
};

} // namespace afferoryta
