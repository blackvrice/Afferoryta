#pragma once
// 게임패드 축 처리 (Gamepad 모듈): 정규화 · 데드존 (축별 · 원형) · 감도 · 응답 곡선.
//
//   f32 x = normalizeAxis(raw, -32768, 32767);                     // −1..1
//   Vec2 s = applyDeadZone({lx, ly}, {.inner = 0.24f, .outer = 0.98f, .mode = DeadZoneMode::Radial});
//   s = applyResponseCurve(s, ResponseCurve::quadratic());
//
// 데드존 모드
//   Axial        축마다 따로: |x| < inner 면 0. 스틱을 대각선으로 밀 때 축에 "달라붙는" 느낌이 남는다.
//   Radial       벡터 길이 < inner 면 0, 아니면 그대로 (방향 보존). 경계에서 값이 inner 로 점프한다.
//   ScaledRadial 길이 < inner 면 0, 아니면 inner..outer 를 0..1 로 다시 늘린다 (방향 보존, 연속) — 권장 기본값.
// 순수 함수 · 할당 없음 · 스레드 안전.

#include <afferoryta/core/Geometry.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

enum class DeadZoneMode : u8 { None = 0, Axial, Radial, ScaledRadial };

struct DeadZone {
    f32 inner = 0.15f; // 0..1
    f32 outer = 1.0f;  // 이 길이 이상은 1 (스틱이 원 끝까지 안 가는 패드 보정)
    DeadZoneMode mode = DeadZoneMode::ScaledRadial;
};

enum class CurveType : u8 { Linear = 0, Quadratic, Cubic, Power, SCurve };

// 출력 = sign(x) * f(|x|). Power: |x|^exponent. SCurve: 3t²−2t³ (smoothstep).
struct ResponseCurve {
    CurveType type = CurveType::Linear;
    f32 exponent = 1.f;
    [[nodiscard]] static constexpr ResponseCurve linear() noexcept { return {CurveType::Linear, 1.f}; }
    [[nodiscard]] static constexpr ResponseCurve quadratic() noexcept { return {CurveType::Quadratic, 2.f}; }
    [[nodiscard]] static constexpr ResponseCurve cubic() noexcept { return {CurveType::Cubic, 3.f}; }
    [[nodiscard]] static constexpr ResponseCurve power(f32 e) noexcept { return {CurveType::Power, e}; }
};

// 정수 원값 → −1..1 (min..max 를 대칭으로). min == max 면 0.
[[nodiscard]] f32 normalizeAxis(i32 raw, i32 minValue, i32 maxValue) noexcept;
// 정수 원값 → 0..1 (트리거)
[[nodiscard]] f32 normalizeTrigger(i32 raw, i32 minValue, i32 maxValue) noexcept;

[[nodiscard]] f32 applyDeadZone(f32 value, const DeadZone& dz) noexcept; // 1D (트리거 · 단일 축)
[[nodiscard]] Vec2 applyDeadZone(Vec2 value, const DeadZone& dz) noexcept;
[[nodiscard]] f32 applyResponseCurve(f32 value, const ResponseCurve& curve) noexcept;
// 2D: 방향을 보존하고 길이에 곡선을 적용한다
[[nodiscard]] Vec2 applyResponseCurve(Vec2 value, const ResponseCurve& curve) noexcept;
// 길이가 1 을 넘으면 1 로 (사각형 게이트 패드의 대각선 √2 보정)
[[nodiscard]] Vec2 clampLength(Vec2 value, f32 maxLength = 1.f) noexcept;

} // namespace afferoryta
