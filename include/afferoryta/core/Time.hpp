#pragma once
// 입력 시간 (Core 모듈). Timestamp = 단조 시계의 나노초 (u64). 0 = "아직 정하지 않음" (InputSystem 이 받을 때 채운다).
//
// - 모든 이벤트 · 스냅샷 · 틱 경계는 같은 시계 (steady_clock) 를 쓴다. 운영체제 메시지 시각 (GetMessageTime 등) 은
//   밀리초 정밀도 · 다른 기준이라 쓰지 않는다 — 플랫폼 어댑터가 받는 순간 monotonicNow() 로 찍는다.
// - 결정적 처리 (테스트 · 재생) 는 시계를 읽지 않고 호출자가 Timestamp 를 넘긴다 (ManualClock).
//
// 스레드 안전: monotonicNow 는 어느 스레드에서나 부를 수 있다. ManualClock 은 한 스레드가 쓴다.

#include <chrono>

#include <afferoryta/core/Types.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

using Timestamp = u64; // 나노초
using Duration = i64;  // 나노초 (부호 있음)

inline constexpr Timestamp kNoTimestamp = 0;

[[nodiscard]] constexpr Duration nanoseconds(i64 v) noexcept { return v; }
[[nodiscard]] constexpr Duration microseconds(i64 v) noexcept { return v * 1'000; }
[[nodiscard]] constexpr Duration milliseconds(i64 v) noexcept { return v * 1'000'000; }
[[nodiscard]] constexpr Duration seconds(f64 v) noexcept { return static_cast<Duration>(v * 1e9); }
[[nodiscard]] constexpr f64 toSeconds(Duration d) noexcept { return static_cast<f64>(d) * 1e-9; }
[[nodiscard]] constexpr f64 toMilliseconds(Duration d) noexcept { return static_cast<f64>(d) * 1e-6; }

// a - b (부호 있음). 시간 역전 (다른 스레드가 먼저 찍은 이벤트) 에도 넘치지 않는다.
[[nodiscard]] constexpr Duration elapsed(Timestamp from, Timestamp to) noexcept {
    return to >= from ? static_cast<Duration>(to - from) : -static_cast<Duration>(from - to);
}

// 단조 시계 (std::chrono::steady_clock) 의 나노초. 0 이 나오지 않게 1 을 더한다.
[[nodiscard]] inline Timestamp monotonicNow() noexcept {
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    return static_cast<Timestamp>(ns) + 1;
}

// 테스트 · 재생 · 결정적 시뮬레이션용 수동 시계
class ManualClock {
public:
    explicit constexpr ManualClock(Timestamp start = 1'000'000'000) noexcept : m_now(start) {}
    [[nodiscard]] constexpr Timestamp now() const noexcept { return m_now; }
    constexpr Timestamp advance(Duration d) noexcept {
        m_now = d >= 0 ? m_now + static_cast<Timestamp>(d) : m_now - static_cast<Timestamp>(-d);
        return m_now;
    }
    constexpr void set(Timestamp t) noexcept { m_now = t; }

private:
    Timestamp m_now;
};

} // namespace afferoryta
