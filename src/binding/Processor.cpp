#include <afferoryta/binding/Processor.hpp>

#include <algorithm>
#include <cmath>

#include "binding/TextUtil.hpp"

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

Processor Processor::deadZone(f32 inner, f32 outer, DeadZoneMode mode) noexcept {
    Processor p;
    p.type = ProcessorType::DeadZone;
    p.deadZoneMode = mode;
    p.v = {inner, outer, 0.f};
    return p;
}
Processor Processor::scale(f32 x, f32 y, f32 z) noexcept {
    Processor p;
    p.type = ProcessorType::Scale;
    p.v = {x, y, z};
    return p;
}
Processor Processor::invert(bool x, bool y, bool z) noexcept {
    Processor p;
    p.type = ProcessorType::Invert;
    p.axes = static_cast<u8>((x ? 1 : 0) | (y ? 2 : 0) | (z ? 4 : 0));
    return p;
}
Processor Processor::normalize() noexcept {
    Processor p;
    p.type = ProcessorType::Normalize;
    return p;
}
Processor Processor::clamp(f32 minValue, f32 maxValue) noexcept {
    Processor p;
    p.type = ProcessorType::Clamp;
    p.v = {minValue, maxValue, 0.f};
    return p;
}
Processor Processor::sensitivity(f32 factor) noexcept {
    Processor p;
    p.type = ProcessorType::Sensitivity;
    p.v = {factor, factor, factor};
    return p;
}
Processor Processor::responseCurve(ResponseCurve c) noexcept {
    Processor p;
    p.type = ProcessorType::ResponseCurve;
    p.curve = c.type;
    p.v = {c.exponent, 0.f, 0.f};
    return p;
}
Processor Processor::smoothing(f32 timeConstantSeconds) noexcept {
    Processor p;
    p.type = ProcessorType::Smoothing;
    p.v = {std::max(timeConstantSeconds, 0.f), 0.f, 0.f};
    return p;
}

namespace {
f32 len(Vec3 v, u8 dim) noexcept {
    const f32 z = dim >= 3 ? v.z : 0.f;
    const f32 y = dim >= 2 ? v.y : 0.f;
    return std::sqrt(v.x * v.x + y * y + z * z);
}
Vec3 mul(Vec3 v, f32 k) noexcept { return {v.x * k, v.y * k, v.z * k}; }
} // namespace

Vec3 applyProcessors(const ProcessorStack& stack, Vec3 value, u8 dimension, f32 dt, ProcessorState* state) noexcept {
    for (u8 i = 0; i < stack.count; ++i) {
        const Processor& p = stack.items[i];
        switch (p.type) {
        case ProcessorType::DeadZone: {
            const DeadZone dz{p.v.x, p.v.y, p.deadZoneMode};
            if (dimension <= 1) {
                value.x = applyDeadZone(value.x, dz);
            } else if (dimension == 2) {
                const Vec2 r = applyDeadZone(Vec2{value.x, value.y}, dz);
                value.x = r.x;
                value.y = r.y;
            } else {
                const f32 m = len(value, 3);
                const f32 out = applyDeadZone(m, DeadZone{dz.inner, dz.outer, DeadZoneMode::ScaledRadial});
                value = m > 0.f ? mul(value, out / m) : Vec3{};
            }
            break;
        }
        case ProcessorType::Scale:
            value = {value.x * p.v.x, value.y * p.v.y, value.z * p.v.z};
            break;
        case ProcessorType::Sensitivity:
            value = mul(value, p.v.x);
            break;
        case ProcessorType::Invert:
            if (p.axes & 1u) {
                value.x = -value.x;
            }
            if (p.axes & 2u) {
                value.y = -value.y;
            }
            if (p.axes & 4u) {
                value.z = -value.z;
            }
            break;
        case ProcessorType::Normalize: {
            const f32 m = len(value, dimension);
            if (dimension <= 1) {
                value.x = value.x > 0.f ? 1.f : (value.x < 0.f ? -1.f : 0.f);
            } else if (m > 0.f) {
                value = mul(value, 1.f / m);
            }
            break;
        }
        case ProcessorType::Clamp:
            value.x = std::clamp(value.x, p.v.x, p.v.y);
            value.y = std::clamp(value.y, p.v.x, p.v.y);
            value.z = std::clamp(value.z, p.v.x, p.v.y);
            break;
        case ProcessorType::ResponseCurve: {
            const ResponseCurve c{p.curve, p.v.x};
            if (dimension <= 1) {
                value.x = applyResponseCurve(value.x, c);
            } else {
                const f32 m = len(value, dimension);
                if (m > 0.f) {
                    value = mul(value, applyResponseCurve(std::min(m, 1.f), c) / m);
                }
            }
            break;
        }
        case ProcessorType::Smoothing: {
            if (state == nullptr || p.v.x <= 0.f) {
                break;
            }
            if (!state->primed) {
                state->smoothed = value;
                state->primed = true;
                break;
            }
            // 지수 이동 평균: alpha = 1 − e^(−dt/τ) — 프레임률과 무관한 같은 반응
            const f32 alpha = 1.f - std::exp(-std::max(dt, 0.f) / p.v.x);
            state->smoothed = {state->smoothed.x + (value.x - state->smoothed.x) * alpha,
                               state->smoothed.y + (value.y - state->smoothed.y) * alpha,
                               state->smoothed.z + (value.z - state->smoothed.z) * alpha};
            value = state->smoothed;
            break;
        }
        }
    }
    return value;
}

std::string processorName(const Processor& p) {
    using detail::formatFloat;
    switch (p.type) {
    case ProcessorType::DeadZone: {
        std::string mode = "scaled";
        if (p.deadZoneMode == DeadZoneMode::Radial) {
            mode = "radial";
        } else if (p.deadZoneMode == DeadZoneMode::Axial) {
            mode = "axial";
        } else if (p.deadZoneMode == DeadZoneMode::None) {
            mode = "none";
        }
        return "DeadZone(" + formatFloat(p.v.x) + "," + formatFloat(p.v.y) + "," + mode + ")";
    }
    case ProcessorType::Scale:
        return "Scale(" + formatFloat(p.v.x) + "," + formatFloat(p.v.y) + "," + formatFloat(p.v.z) + ")";
    case ProcessorType::Invert: {
        std::string axes;
        if (p.axes & 1u) {
            axes += 'x';
        }
        if (p.axes & 2u) {
            axes += 'y';
        }
        if (p.axes & 4u) {
            axes += 'z';
        }
        return "Invert(" + axes + ")";
    }
    case ProcessorType::Normalize:
        return "Normalize";
    case ProcessorType::Clamp:
        return "Clamp(" + formatFloat(p.v.x) + "," + formatFloat(p.v.y) + ")";
    case ProcessorType::Sensitivity:
        return "Sensitivity(" + formatFloat(p.v.x) + ")";
    case ProcessorType::ResponseCurve:
        switch (p.curve) {
        case CurveType::Linear:
            return "Curve(linear)";
        case CurveType::Quadratic:
            return "Curve(quadratic)";
        case CurveType::Cubic:
            return "Curve(cubic)";
        case CurveType::SCurve:
            return "Curve(scurve)";
        case CurveType::Power:
            return "Curve(power," + formatFloat(p.v.x) + ")";
        }
        break;
    case ProcessorType::Smoothing:
        return "Smoothing(" + formatFloat(p.v.x) + ")";
    }
    return "Unknown";
}

Result<Processor> parseProcessor(std::string_view text) {
    detail::Call call;
    if (!detail::parseCall(text, call)) {
        return makeError(ErrorCode::ParseError, "bad processor", std::string(text));
    }
    const auto args = call.hasArgs ? detail::splitTop(call.args, ',') : std::vector<std::string_view>{};
    const auto num = [&](usize i, f32 fallback) -> Result<f32> {
        if (i >= args.size()) {
            return fallback;
        }
        f32 v = 0.f;
        if (!detail::parseFloat(args[i], v) || !std::isfinite(v)) {
            return makeError(ErrorCode::ParseError, "bad processor argument", std::string(args[i]));
        }
        return v;
    };
    const auto bad = [&](const char* why) { return makeError(ErrorCode::ParseError, why, std::string(text)); };

    if (call.name == "DeadZone") {
        auto inner = num(0, 0.15f);
        auto outer = num(1, 1.f);
        if (!inner || !outer) {
            return bad("DeadZone(inner, outer, mode)");
        }
        DeadZoneMode mode = DeadZoneMode::ScaledRadial;
        if (args.size() >= 3) {
            if (args[2] == "radial") {
                mode = DeadZoneMode::Radial;
            } else if (args[2] == "axial") {
                mode = DeadZoneMode::Axial;
            } else if (args[2] == "none") {
                mode = DeadZoneMode::None;
            } else if (args[2] != "scaled") {
                return bad("DeadZone mode must be scaled | radial | axial | none");
            }
        }
        return Processor::deadZone(*inner, *outer, mode);
    }
    if (call.name == "Scale") {
        auto x = num(0, 1.f);
        if (!x) {
            return bad("Scale(x[, y, z])");
        }
        auto y = num(1, args.size() >= 2 ? 1.f : *x);
        auto z = num(2, args.size() >= 2 ? 1.f : *x);
        if (!y || !z) {
            return bad("Scale(x[, y, z])");
        }
        return Processor::scale(*x, *y, *z);
    }
    if (call.name == "Invert") {
        const std::string_view axes = args.empty() ? std::string_view{"x"} : args[0];
        bool x = false;
        bool y = false;
        bool z = false;
        for (char c : axes) {
            if (c == 'x') {
                x = true;
            } else if (c == 'y') {
                y = true;
            } else if (c == 'z') {
                z = true;
            } else {
                return bad("Invert axes: x, y, z");
            }
        }
        return Processor::invert(x, y, z);
    }
    if (call.name == "Normalize") {
        return Processor::normalize();
    }
    if (call.name == "Clamp") {
        auto lo = num(0, -1.f);
        auto hi = num(1, 1.f);
        if (!lo || !hi || *lo > *hi) {
            return bad("Clamp(min, max)");
        }
        return Processor::clamp(*lo, *hi);
    }
    if (call.name == "Sensitivity") {
        auto k = num(0, 1.f);
        if (!k) {
            return bad("Sensitivity(factor)");
        }
        return Processor::sensitivity(*k);
    }
    if (call.name == "Curve") {
        const std::string_view type = args.empty() ? std::string_view{"linear"} : args[0];
        if (type == "linear") {
            return Processor::responseCurve(ResponseCurve::linear());
        }
        if (type == "quadratic") {
            return Processor::responseCurve(ResponseCurve::quadratic());
        }
        if (type == "cubic") {
            return Processor::responseCurve(ResponseCurve::cubic());
        }
        if (type == "scurve") {
            return Processor::responseCurve(ResponseCurve{CurveType::SCurve, 1.f});
        }
        if (type == "power") {
            auto e = num(1, 2.f);
            if (!e || *e <= 0.f) {
                return bad("Curve(power, exponent > 0)");
            }
            return Processor::responseCurve(ResponseCurve::power(*e));
        }
        return bad("Curve type must be linear | quadratic | cubic | scurve | power");
    }
    if (call.name == "Smoothing") {
        auto t = num(0, 0.05f);
        if (!t || *t < 0.f) {
            return bad("Smoothing(seconds >= 0)");
        }
        return Processor::smoothing(*t);
    }
    return bad("unknown processor");
}

} // namespace afferoryta
