#include <afferoryta/action/ActionFrame.hpp>

#include <algorithm>
#include <cmath>

#include <axiontela/serialization/ByteStream.hpp>
#include <axiontela/utility/Fnv1a.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {

constexpr u64 kFormat = 1;
constexpr f32 kScale = 32767.f;

i64 quantize(f32 v) noexcept {
    const f32 c = std::clamp(v, -1.f, 1.f);
    return static_cast<i64>(std::lround(c * kScale));
}

f32 dequantize(i64 q) noexcept { return static_cast<f32>(q) / kScale; }

f32 component(Vec3 v, u8 i) noexcept { return i == 0 ? v.x : (i == 1 ? v.y : v.z); }

} // namespace

u64 actionMapLayoutHash(const ActionMap& map) noexcept {
    axiontela::Fnv1a64 h;
    for (const ActionDefinition& d : map.actions()) {
        h.string(d.name);
        h.byte(0);
        h.byte(static_cast<u8>(d.type));
    }
    return h.value();
}

void encodeActionFrame(const ActionMap& map, const ActionState& state, u64 tick, std::vector<u8>& out) {
    out.clear();
    axiontela::ByteWriter w(out);
    const usize n = map.size();
    w.varU(kFormat);
    w.varU(tick);
    w.varU(n);
    w.varU(actionMapLayoutHash(map));
    const usize bytes = (n + 7) / 8;
    for (int pass = 0; pass < 2; ++pass) {
        for (usize b = 0; b < bytes; ++b) {
            u8 v = 0;
            for (usize k = 0; k < 8 && b * 8 + k < n; ++k) {
                const ActionId id{static_cast<u32>(b * 8 + k)};
                const bool bit = pass == 0 ? state.down(id) : state.pressed(id);
                v = static_cast<u8>(v | (bit ? (1u << k) : 0u));
            }
            w.u8v(v);
        }
    }
    for (usize i = 0; i < n; ++i) {
        const ActionDefinition& d = map.actions()[i];
        if (d.type == ActionType::Digital) {
            continue;
        }
        const Vec3 v = state.value(ActionId{static_cast<u32>(i)});
        for (u8 c = 0; c < actionDimension(d.type); ++c) {
            w.varI(quantize(component(v, c)));
        }
    }
}

Result<DecodedActionFrame> decodeActionFrame(std::span<const u8> bytes, const ActionMap& map) {
    axiontela::ByteReader r(bytes);
    if (r.varU() != kFormat || r.error()) {
        return makeError(ErrorCode::ParseError, "action frame: unknown format");
    }
    DecodedActionFrame f;
    f.tick = r.varU();
    const u64 n = r.varU();
    const u64 hash = r.varU();
    if (r.error() || n != map.size() || hash != actionMapLayoutHash(map)) {
        return makeError(ErrorCode::InvalidArgument, "action frame: action map mismatch");
    }
    const usize count = static_cast<usize>(n);
    f.down.assign(count, 0);
    f.pressed.assign(count, 0);
    f.values.assign(count, Vec3{});
    const usize nbytes = (count + 7) / 8;
    for (int pass = 0; pass < 2; ++pass) {
        for (usize b = 0; b < nbytes; ++b) {
            const u8 v = r.u8v();
            for (usize k = 0; k < 8 && b * 8 + k < count; ++k) {
                auto& dst = pass == 0 ? f.down : f.pressed;
                dst[b * 8 + k] = static_cast<u8>((v >> k) & 1u);
            }
        }
    }
    for (usize i = 0; i < count; ++i) {
        const ActionDefinition& d = map.actions()[i];
        if (d.type == ActionType::Digital) {
            f.values[i] = {f.down[i] ? 1.f : 0.f, 0.f, 0.f};
            continue;
        }
        Vec3 v;
        const u8 dim = actionDimension(d.type);
        if (dim >= 1) {
            v.x = dequantize(r.varI());
        }
        if (dim >= 2) {
            v.y = dequantize(r.varI());
        }
        if (dim >= 3) {
            v.z = dequantize(r.varI());
        }
        f.values[i] = v;
    }
    if (r.error() || !r.atEnd()) {
        return makeError(ErrorCode::ParseError, "action frame: truncated or trailing bytes");
    }
    return f;
}

u64 actionStateHash(const ActionMap& map, const ActionState& state) noexcept {
    axiontela::Fnv1a64 h;
    for (usize i = 0; i < map.size(); ++i) {
        const ActionId id{static_cast<u32>(i)};
        h.byte(static_cast<u8>((state.down(id) ? 1 : 0) | (state.pressed(id) ? 2 : 0) | (state.released(id) ? 4 : 0)));
        h.u64le(state.triggerCount(id));
        const Vec3 v = state.value(id);
        h.i64le(quantize(v.x));
        h.i64le(quantize(v.y));
        h.i64le(quantize(v.z));
    }
    return h.value();
}

} // namespace afferoryta
