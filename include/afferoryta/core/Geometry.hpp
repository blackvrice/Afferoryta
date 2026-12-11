#pragma once
// 좌표 · 벡터 · 좌표계 변환 (Core 모듈).
//
// 좌표계 (docs/ARCHITECTURE.md "좌표계")
//   Screen          가상 데스크톱의 물리 픽셀. 원점 = 주 모니터 왼쪽 위 (운영체제 기준). 다중 모니터에서 음수 가능.
//   WindowPhysical  창 클라이언트 영역의 물리 픽셀. 원점 = 클라이언트 왼쪽 위.
//   WindowLogical   WindowPhysical ÷ contentScale (DPI 배율). UI 배치 단위. **이벤트 · MouseState 의 기본 좌표**.
// 상대 이동 (MouseState::rawDelta) 은 좌표계가 없는 장치 카운트 (가속 없음) 다 — 배율을 곱하지 않는다.
//
// 스레드 안전: 값 타입.

#include <cmath>

#include <afferoryta/core/Types.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct Vec2 {
    f32 x = 0.f;
    f32 y = 0.f;

    friend constexpr Vec2 operator+(Vec2 a, Vec2 b) noexcept { return {a.x + b.x, a.y + b.y}; }
    friend constexpr Vec2 operator-(Vec2 a, Vec2 b) noexcept { return {a.x - b.x, a.y - b.y}; }
    friend constexpr Vec2 operator*(Vec2 a, f32 s) noexcept { return {a.x * s, a.y * s}; }
    friend constexpr Vec2 operator/(Vec2 a, f32 s) noexcept { return {a.x / s, a.y / s}; }
    constexpr Vec2& operator+=(Vec2 b) noexcept {
        x += b.x;
        y += b.y;
        return *this;
    }
    friend constexpr bool operator==(Vec2, Vec2) noexcept = default;
    [[nodiscard]] f32 length() const noexcept { return std::sqrt(x * x + y * y); }
    [[nodiscard]] constexpr f32 lengthSquared() const noexcept { return x * x + y * y; }
};

struct Vec3 {
    f32 x = 0.f;
    f32 y = 0.f;
    f32 z = 0.f;
    friend constexpr bool operator==(Vec3, Vec3) noexcept = default;
    [[nodiscard]] f32 length() const noexcept { return std::sqrt(x * x + y * y + z * z); }
};

enum class CoordinateSpace : u8 { WindowLogical = 0, WindowPhysical, Screen };

// 창 하나의 좌표 변환. 호스트 (창을 만든 쪽) 가 크기 · DPI · 위치가 바뀔 때 InputSystem::setWindowMetrics 로 알린다.
struct WindowMetrics {
    Vec2 screenOrigin;        // 클라이언트 영역 왼쪽 위의 Screen 좌표 (물리 픽셀)
    Vec2 physicalSize;        // 클라이언트 영역 크기 (물리 픽셀)
    f32 contentScale = 1.f;   // 물리 ÷ 논리 (96 DPI = 1.0, 144 DPI = 1.5)

    [[nodiscard]] constexpr Vec2 logicalSize() const noexcept { return physicalSize / contentScale; }
    [[nodiscard]] constexpr Vec2 physicalToLogical(Vec2 p) const noexcept { return p / contentScale; }
    [[nodiscard]] constexpr Vec2 logicalToPhysical(Vec2 p) const noexcept { return p * contentScale; }
    [[nodiscard]] constexpr Vec2 screenToPhysical(Vec2 s) const noexcept { return s - screenOrigin; }
    [[nodiscard]] constexpr Vec2 physicalToScreen(Vec2 p) const noexcept { return p + screenOrigin; }
    [[nodiscard]] constexpr Vec2 screenToLogical(Vec2 s) const noexcept { return physicalToLogical(screenToPhysical(s)); }
    [[nodiscard]] constexpr Vec2 logicalToScreen(Vec2 l) const noexcept { return physicalToScreen(logicalToPhysical(l)); }
    [[nodiscard]] constexpr Vec2 convert(Vec2 p, CoordinateSpace from, CoordinateSpace to) const noexcept {
        Vec2 physical = p;
        switch (from) {
        case CoordinateSpace::WindowLogical:
            physical = logicalToPhysical(p);
            break;
        case CoordinateSpace::Screen:
            physical = screenToPhysical(p);
            break;
        case CoordinateSpace::WindowPhysical:
            break;
        }
        switch (to) {
        case CoordinateSpace::WindowLogical:
            return physicalToLogical(physical);
        case CoordinateSpace::Screen:
            return physicalToScreen(physical);
        case CoordinateSpace::WindowPhysical:
            break;
        }
        return physical;
    }
};

// 텍스트 입력 위치 (IME 후보 창). 창 논리 좌표.
struct Rect {
    f32 x = 0.f;
    f32 y = 0.f;
    f32 width = 0.f;
    f32 height = 0.f;
    friend constexpr bool operator==(Rect, Rect) noexcept = default;
};

} // namespace afferoryta
