#pragma once
// 터치 · 멀티터치 (Touch 모듈).
//
// 접촉점은 운영체제가 준 touchId 로 추적한다 (Began ~ Ended/Cancelled 동안 같다, 그 뒤 재사용될 수 있다).
// TouchState 는 최대 kMaxTouches 개를 고정 배열에 둔다 (할당 없음). 넘치는 접촉은 버리고 dropped 를 센다.
// 이 구간에 끝난 접촉도 한 구간 동안 남는다 (phase = Ended/Cancelled) — 빠른 탭을 잃지 않게. 다음 beginInterval 이 지운다.
// 좌표: 창 논리 좌표. pressure 0..1 (모르면 1), contactSize 논리 단위 (모르면 0).
// 스레드 안전: 값 타입.

#include <array>

#include <afferoryta/core/Geometry.hpp>
#include <afferoryta/core/Ids.hpp>
#include <afferoryta/core/Time.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

inline constexpr usize kMaxTouches = 10;

enum class TouchPhase : u8 { None = 0, Began, Moved, Stationary, Ended, Cancelled };

struct TouchPoint {
    u64 touchId = 0;
    TouchPhase phase = TouchPhase::None;
    WindowId window;
    Vec2 position;
    Vec2 startPosition;
    Vec2 delta;          // 이 구간 이동
    f32 pressure = 1.f;
    Vec2 contactSize;
    Timestamp startTime = 0;
    Timestamp lastTime = 0;

    [[nodiscard]] bool active() const noexcept {
        return phase == TouchPhase::Began || phase == TouchPhase::Moved || phase == TouchPhase::Stationary;
    }
};

class TouchState {
public:
    [[nodiscard]] const std::array<TouchPoint, kMaxTouches>& points() const noexcept { return m_points; }
    [[nodiscard]] usize activeCount() const noexcept;
    [[nodiscard]] const TouchPoint* find(u64 touchId) const noexcept;
    [[nodiscard]] u32 dropped() const noexcept { return m_dropped; }

    void beginInterval() noexcept;
    void applyBegin(u64 id, WindowId w, Vec2 pos, f32 pressure, Vec2 contact, Timestamp t) noexcept;
    void applyMove(u64 id, Vec2 pos, f32 pressure, Vec2 contact, Timestamp t) noexcept;
    void applyEnd(u64 id, Vec2 pos, bool cancelled, Timestamp t) noexcept;
    void cancelAll(Timestamp t) noexcept;
    void clear() noexcept { *this = TouchState{}; }

private:
    TouchPoint* findMutable(u64 id) noexcept;
    std::array<TouchPoint, kMaxTouches> m_points{};
    u32 m_dropped = 0;
};

} // namespace afferoryta
