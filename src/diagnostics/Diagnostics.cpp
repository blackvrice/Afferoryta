#include <afferoryta/diagnostics/Diagnostics.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {

std::string fmt(const char* format, auto... args) {
    char buf[256];
    const int n = std::snprintf(buf, sizeof(buf), format, args...);
    return std::string(buf, n > 0 ? std::min<usize>(static_cast<usize>(n), sizeof(buf) - 1) : 0);
}

std::string textOf(const InputEvent& e) {
    const u8 len = std::min<u8>(e.payload.text.length, static_cast<u8>(kEventTextBytes));
    return std::string(e.payload.text.bytes, len);
}

} // namespace

std::string describeEvent(const InputEvent& e) {
    std::string s = fmt("#%llu t=%.3fms %.*s", static_cast<unsigned long long>(e.sequence), toMilliseconds(static_cast<Duration>(e.timestamp)),
                        static_cast<int>(eventTypeName(e.type).size()), eventTypeName(e.type).data());
    if (e.window.valid()) {
        s += fmt(" win=%u", e.window.value);
    }
    if (e.device.valid()) {
        s += fmt(" dev=%u", e.device.value);
    }
    switch (e.type) {
    case EventType::KeyDown:
    case EventType::KeyUp: {
        const auto n = keyName(e.payload.key.key);
        s += fmt(" key=%.*s mods=0x%x scan=0x%x", static_cast<int>(n.size()), n.data(), e.payload.key.modifiers,
                 e.payload.key.scancode);
        break;
    }
    case EventType::MouseMove:
        s += fmt(" pos=(%.1f,%.1f) d=(%.1f,%.1f)", static_cast<f64>(e.payload.mouseMove.position.x),
                 static_cast<f64>(e.payload.mouseMove.position.y), static_cast<f64>(e.payload.mouseMove.delta.x),
                 static_cast<f64>(e.payload.mouseMove.delta.y));
        break;
    case EventType::MouseRawMotion:
        s += fmt(" d=(%.1f,%.1f)", static_cast<f64>(e.payload.mouseRaw.delta.x), static_cast<f64>(e.payload.mouseRaw.delta.y));
        break;
    case EventType::MouseButtonDown:
    case EventType::MouseButtonUp: {
        const auto n = mouseButtonName(e.payload.mouseButton.button);
        s += fmt(" button=%.*s clicks=%u", static_cast<int>(n.size()), n.data(), e.payload.mouseButton.clicks);
        break;
    }
    case EventType::MouseWheel:
        s += fmt(" wheel=(%.2f,%.2f)", static_cast<f64>(e.payload.wheel.delta.x), static_cast<f64>(e.payload.wheel.delta.y));
        break;
    case EventType::GamepadButtonDown:
    case EventType::GamepadButtonUp: {
        const auto n = gamepadButtonName(e.payload.gamepadButton.button);
        s += fmt(" slot=%u button=%.*s", e.payload.gamepadButton.slot, static_cast<int>(n.size()), n.data());
        break;
    }
    case EventType::GamepadAxis: {
        const auto n = gamepadAxisName(e.payload.gamepadAxis.axis);
        s += fmt(" slot=%u axis=%.*s value=%.3f", e.payload.gamepadAxis.slot, static_cast<int>(n.size()), n.data(),
                 static_cast<f64>(e.payload.gamepadAxis.value));
        break;
    }
    case EventType::TouchBegin:
    case EventType::TouchMove:
    case EventType::TouchEnd:
    case EventType::TouchCancel:
        s += fmt(" id=%llu pos=(%.1f,%.1f) p=%.2f", static_cast<unsigned long long>(e.payload.touch.touchId),
                 static_cast<f64>(e.payload.touch.position.x), static_cast<f64>(e.payload.touch.position.y),
                 static_cast<f64>(e.payload.touch.pressure));
        break;
    case EventType::TextInput:
    case EventType::CompositionUpdate:
    case EventType::CompositionCommit:
        s += " text=\"" + textOf(e) + "\"";
        if (e.has(kFlagTextMore)) {
            s += " (more)";
        }
        break;
    case EventType::DeviceConnected:
    case EventType::DeviceDisconnected: {
        const auto n = deviceTypeName(e.payload.device.type);
        s += fmt(" type=%.*s slot=%u player=%u", static_cast<int>(n.size()), n.data(), e.payload.device.slot, e.payload.device.player);
        break;
    }
    default:
        break;
    }
    if (e.has(kFlagSynthetic)) {
        s += " [synthetic]";
    }
    if (e.has(kFlagReplayed)) {
        s += " [replayed]";
    }
    if (e.has(kFlagConsumed)) {
        s += " [consumed]";
    }
    return s;
}

std::string describeSnapshot(const InputSnapshot& s) {
    std::string out = fmt("snapshot #%llu (%.3f ms, %u events%s)\n  keys:", static_cast<unsigned long long>(s.index),
                          toMilliseconds(s.duration()), s.eventCount, s.overflowed ? ", OVERFLOWED" : "");
    for (usize i = 1; i < kKeyCount; ++i) {
        const Key k = static_cast<Key>(i);
        if (s.keyboard.down(k)) {
            out += " ";
            out += keyName(k);
        }
    }
    out += fmt("\n  mouse: pos=(%.1f,%.1f) delta=(%.1f,%.1f) raw=(%.1f,%.1f) wheel=(%.2f,%.2f) buttons:",
               static_cast<f64>(s.mouse.position.x), static_cast<f64>(s.mouse.position.y), static_cast<f64>(s.mouse.delta.x),
               static_cast<f64>(s.mouse.delta.y), static_cast<f64>(s.mouse.rawDelta.x), static_cast<f64>(s.mouse.rawDelta.y),
               static_cast<f64>(s.mouse.wheel.x), static_cast<f64>(s.mouse.wheel.y));
    for (u8 b = 0; b < kMouseButtonCount; ++b) {
        if (s.mouse.down(static_cast<MouseButton>(b))) {
            out += " ";
            out += mouseButtonName(static_cast<MouseButton>(b));
        }
    }
    for (usize i = 0; i < kMaxGamepads; ++i) {
        const GamepadState& g = s.gamepads[i];
        if (!g.connected) {
            continue;
        }
        out += fmt("\n  pad%zu (player %u): LS=(%.2f,%.2f) RS=(%.2f,%.2f) LT=%.2f RT=%.2f buttons:", i, g.player,
                   static_cast<f64>(g.axes[0]), static_cast<f64>(g.axes[1]), static_cast<f64>(g.axes[2]),
                   static_cast<f64>(g.axes[3]), static_cast<f64>(g.axes[4]), static_cast<f64>(g.axes[5]));
        for (u8 b = 0; b < kGamepadButtonCount; ++b) {
            if (g.down(static_cast<GamepadButton>(b))) {
                out += " ";
                out += gamepadButtonName(static_cast<GamepadButton>(b));
            }
        }
    }
    out += fmt("\n  touches=%zu focus=%s\n", s.touch.activeCount(), s.hasFocus ? "yes" : "no");
    return out;
}

std::string describeDevice(const DeviceInfo& d) {
    const auto t = deviceTypeName(d.type);
    return fmt("dev=%u %.*s \"%s\" backend=%s vid=%04x pid=%04x%s caps=0x%llx", d.id.value, static_cast<int>(t.size()), t.data(),
               d.name.c_str(), d.backend.c_str(), d.vendorId, d.productId, d.isVirtual ? " virtual" : "",
               static_cast<unsigned long long>(d.capabilities.bits()));
}

// --- LatencyHistogram ---

namespace {
constexpr f64 kBase = 100.0;  // ns
constexpr f64 kGrowth = 1.09; // 버킷 폭
} // namespace

usize LatencyHistogram::bucketOf(Duration d) noexcept {
    if (d <= static_cast<Duration>(kBase)) {
        return 0;
    }
    const f64 b = std::log(static_cast<f64>(d) / kBase) / std::log(kGrowth);
    const usize i = static_cast<usize>(b) + 1;
    return std::min(i, kBuckets - 1);
}

Duration LatencyHistogram::upperBound(usize bucket) noexcept {
    return static_cast<Duration>(kBase * std::pow(kGrowth, static_cast<f64>(bucket)));
}

void LatencyHistogram::record(Duration d) noexcept {
    d = std::max<Duration>(d, 0);
    ++m_buckets[bucketOf(d)];
    if (m_count == 0 || d < m_min) {
        m_min = d;
    }
    m_max = std::max(m_max, d);
    ++m_count;
    m_sum += d;
}

Duration LatencyHistogram::percentile(f64 p) const noexcept {
    if (m_count == 0) {
        return 0;
    }
    const f64 target = std::clamp(p, 0.0, 100.0) / 100.0 * static_cast<f64>(m_count);
    u64 acc = 0;
    for (usize i = 0; i < kBuckets; ++i) {
        acc += m_buckets[i];
        if (static_cast<f64>(acc) >= target && acc > 0) {
            return std::clamp(upperBound(i), m_min, m_max);
        }
    }
    return m_max;
}

// --- InputDiagnostics ---

void InputDiagnostics::sample(const InputSystem& input, Timestamp now) {
    const auto& events = input.frameEvents();
    for (const InputEvent& e : events) {
        if (e.timestamp != 0 && e.timestamp <= now) {
            m_latency.record(elapsed(e.timestamp, now));
        }
        ++m_counts[static_cast<usize>(e.type) < m_counts.size() ? static_cast<usize>(e.type) : 0];
    }
    m_total += events.size();
    m_maxPerFrame = std::max<u64>(m_maxPerFrame, events.size());
    if (m_frames == 0) {
        m_first = now;
    }
    m_last = now;
    ++m_frames;
}

void InputDiagnostics::reset() { *this = InputDiagnostics{}; }

f64 InputDiagnostics::eventsPerSecond() const noexcept {
    const f64 s = toSeconds(elapsed(m_first, m_last));
    return s > 0.0 ? static_cast<f64>(m_total) / s : 0.0;
}

std::string InputDiagnostics::report(const InputSystem* input) const {
    std::string out = fmt("frames=%llu events=%llu (%.1f/s, max %llu/frame)\n", static_cast<unsigned long long>(m_frames),
                          static_cast<unsigned long long>(m_total), eventsPerSecond(), static_cast<unsigned long long>(m_maxPerFrame));
    out += fmt("event age at processing: mean=%.3fms p50=%.3fms p95=%.3fms p99=%.3fms max=%.3fms (n=%llu)\n",
               m_latency.mean() / 1e6, toMilliseconds(m_latency.percentile(50)), toMilliseconds(m_latency.percentile(95)),
               toMilliseconds(m_latency.percentile(99)), toMilliseconds(m_latency.max()),
               static_cast<unsigned long long>(m_latency.count()));
    for (usize i = 0; i < m_counts.size(); ++i) {
        if (m_counts[i] != 0) {
            const auto n = eventTypeName(static_cast<EventType>(i));
            out += fmt("  %-20.*s %llu\n", static_cast<int>(n.size()), n.data(), static_cast<unsigned long long>(m_counts[i]));
        }
    }
    if (input) {
        const InputSystemStats st = input->stats();
        out += fmt("queue: cap=%zu usage=%zu pushed=%llu coalesced=%llu droppedLossy=%llu droppedCritical=%llu grown=%llu highWater=%zu\n",
                   st.queueCapacity, st.queueUsage, static_cast<unsigned long long>(st.queue.pushed),
                   static_cast<unsigned long long>(st.queue.coalesced), static_cast<unsigned long long>(st.queue.droppedLossy),
                   static_cast<unsigned long long>(st.queue.droppedCritical), static_cast<unsigned long long>(st.queue.grown),
                   static_cast<usize>(st.queue.highWater));
        out += fmt("system: processed=%llu consumed=%llu tickApplied=%llu overflowResets=%llu devices=%zu mem=%zu B\n",
                   static_cast<unsigned long long>(st.processed), static_cast<unsigned long long>(st.consumed),
                   static_cast<unsigned long long>(st.tickApplied), static_cast<unsigned long long>(st.overflowResets),
                   st.deviceCount, st.estimatedMemoryBytes);
        out += fmt("timing (SDK internal, monotonic): poll=%.3fms snapshot=%.3fms action=%.3fms update=%.3fms\n",
                   toMilliseconds(st.lastPollTimeNs), toMilliseconds(st.lastSnapshotTimeNs),
                   toMilliseconds(st.lastActionEvalTimeNs), toMilliseconds(st.lastUpdateTimeNs));
        for (const DeviceInfo* d : input->devices().list()) {
            out += "  " + describeDevice(*d) + "\n";
        }
    }
    return out;
}

} // namespace afferoryta
