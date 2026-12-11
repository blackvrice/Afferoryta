#pragma once
// 값 프로세서 (Binding 모듈) — 명세의 "Modifier" (Dead Zone · Scale · Invert · Normalize · Clamp · Sensitivity ·
// Response Curve · Smoothing). 키보드 수정자 (Ctrl/Shift) 와 헷갈리지 않게 Processor 라 부른다.
//
// 바인딩마다 (예: 스틱에만 데드존) 와 액션마다 (예: 카메라 감도) 둘 다 붙일 수 있다. 순서: 바인딩 프로세서 → 합성 →
// 액션 프로세서. 고정 용량 배열 (할당 없음). Smoothing 만 상태가 있다 (ProcessorState — 액션 런타임이 가진다).
//
// 텍스트 형식 (프로파일): "DeadZone(0.2,1,radial)", "Scale(2)", "Scale(1,-1,1)", "Invert(y)", "Invert(xy)", "Normalize",
// "Clamp(-1,1)", "Sensitivity(1.5)", "Curve(quadratic)", "Curve(power,2.5)", "Smoothing(0.05)"  (Smoothing 인자 = 시간 상수 초)
// 스레드 안전: 값 타입.

#include <array>
#include <string>
#include <string_view>

#include <afferoryta/core/Geometry.hpp>
#include <afferoryta/gamepad/GamepadProcessing.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

enum class ProcessorType : u8 { DeadZone = 0, Scale, Invert, Normalize, Clamp, Sensitivity, ResponseCurve, Smoothing };

struct Processor {
    ProcessorType type = ProcessorType::Scale;
    DeadZoneMode deadZoneMode = DeadZoneMode::ScaledRadial;
    CurveType curve = CurveType::Linear;
    u8 axes = 0x7; // Invert: 비트 0 = x, 1 = y, 2 = z
    Vec3 v{1.f, 1.f, 1.f}; // 인자 (Scale: x,y,z · DeadZone: inner,outer · Clamp: min,max · Sensitivity · Curve 지수 · Smoothing 시간)

    [[nodiscard]] static Processor deadZone(f32 inner, f32 outer = 1.f, DeadZoneMode mode = DeadZoneMode::ScaledRadial) noexcept;
    [[nodiscard]] static Processor scale(f32 x, f32 y = 1.f, f32 z = 1.f) noexcept;
    [[nodiscard]] static Processor invert(bool x, bool y = false, bool z = false) noexcept;
    [[nodiscard]] static Processor normalize() noexcept;
    [[nodiscard]] static Processor clamp(f32 minValue, f32 maxValue) noexcept;
    [[nodiscard]] static Processor sensitivity(f32 factor) noexcept;
    [[nodiscard]] static Processor responseCurve(ResponseCurve c) noexcept;
    [[nodiscard]] static Processor smoothing(f32 timeConstantSeconds) noexcept;
};

struct ProcessorStack {
    static constexpr usize kCapacity = 6;
    std::array<Processor, kCapacity> items{};
    u8 count = 0;
    // 꽉 차면 false
    bool add(const Processor& p) noexcept {
        if (count >= kCapacity) {
            return false;
        }
        items[count++] = p;
        return true;
    }
    [[nodiscard]] bool empty() const noexcept { return count == 0; }
};

struct ProcessorState {
    Vec3 smoothed;
    bool primed = false;
};

// dimension: 1 · 2 · 3 (DeadZone · Normalize · Curve 가 벡터 길이를 쓴다). dt = 초 (Smoothing).
[[nodiscard]] Vec3 applyProcessors(const ProcessorStack& stack, Vec3 value, u8 dimension, f32 dt, ProcessorState* state) noexcept;

[[nodiscard]] std::string processorName(const Processor& p);
[[nodiscard]] Result<Processor> parseProcessor(std::string_view text);

} // namespace afferoryta
