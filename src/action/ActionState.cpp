#include <afferoryta/action/ActionState.hpp>

#include <algorithm>
#include <cmath>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {

struct Sample {
    Vec3 v;
    bool held = false;
    bool pressedIn = false;
    Timestamp pressTime = 0;
};

f32 magnitude(Vec3 v, u8 dim) noexcept {
    if (dim <= 1) {
        return std::fabs(v.x);
    }
    if (dim == 2) {
        return std::sqrt(v.x * v.x + v.y * v.y);
    }
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

bool modsOk(const Binding& b, Modifiers current, InputSource src) noexcept {
    if (b.modifierMatch == ModifierMatch::Ignore) {
        return true;
    }
    u8 cur = current.bits;
    if (src.kind == SourceKind::Key) {
        cur = static_cast<u8>(cur & ~modifierBitOf(src.asKey())); // 수정자 키 자신은 비교에서 뺀다
    }
    if (b.modifierMatch == ModifierMatch::Exact) {
        return cur == b.modifiers.bits;
    }
    return (cur & b.modifiers.bits) == b.modifiers.bits;
}

template <class F>
void forPads(const InputSnapshot& s, u8 slot, F&& f) {
    if (slot != kAnySlot) {
        if (slot < kMaxGamepads && s.gamepads[slot].connected) {
            f(s.gamepads[slot]);
        }
        return;
    }
    for (const GamepadState& g : s.gamepads) {
        if (g.connected) {
            f(g);
        }
    }
}

Sample sample(const InputSnapshot& s, InputSource src) noexcept {
    Sample out;
    switch (src.kind) {
    case SourceKind::Key: {
        const Key k = src.asKey();
        out.held = s.keyboard.down(k);
        out.pressedIn = s.keyboard.pressed(k);
        out.pressTime = s.keyboard.pressTime(k);
        out.v.x = (out.held || out.pressedIn) ? 1.f : 0.f;
        break;
    }
    case SourceKind::MouseButton: {
        const MouseButton b = src.asMouseButton();
        out.held = s.mouse.down(b);
        out.pressedIn = s.mouse.pressed(b);
        out.pressTime = s.mouse.pressTime(b);
        out.v.x = (out.held || out.pressedIn) ? 1.f : 0.f;
        break;
    }
    case SourceKind::MouseAxis: {
        switch (src.asMouseAxis()) {
        case MouseAxis::DeltaX:
            out.v.x = s.mouse.delta.x;
            break;
        case MouseAxis::DeltaY:
            out.v.x = s.mouse.delta.y;
            break;
        case MouseAxis::Delta:
            out.v = {s.mouse.delta.x, s.mouse.delta.y, 0.f};
            break;
        case MouseAxis::WheelX:
            out.v.x = s.mouse.wheel.x;
            break;
        case MouseAxis::WheelY:
            out.v.x = s.mouse.wheel.y;
            break;
        case MouseAxis::Wheel:
            out.v = {s.mouse.wheel.x, s.mouse.wheel.y, 0.f};
            break;
        case MouseAxis::RawDeltaX:
            out.v.x = s.mouse.rawDelta.x;
            break;
        case MouseAxis::RawDeltaY:
            out.v.x = s.mouse.rawDelta.y;
            break;
        case MouseAxis::RawDelta:
            out.v = {s.mouse.rawDelta.x, s.mouse.rawDelta.y, 0.f};
            break;
        case MouseAxis::Count:
            break;
        }
        out.held = out.v.x != 0.f || out.v.y != 0.f;
        break;
    }
    case SourceKind::GamepadButton: {
        const GamepadButton b = src.asPadButton();
        forPads(s, src.slot, [&](const GamepadState& g) {
            const bool held = g.down(b);
            const bool pressedIn = g.wasPressed(b);
            out.held = out.held || held;
            out.pressedIn = out.pressedIn || pressedIn;
            if (pressedIn || held) {
                out.pressTime = std::max(out.pressTime, g.pressTime[static_cast<usize>(b)]);
            }
        });
        out.v.x = (out.held || out.pressedIn) ? 1.f : 0.f;
        break;
    }
    case SourceKind::GamepadAxis: {
        const GamepadAxis a = src.asPadAxis();
        forPads(s, src.slot, [&](const GamepadState& g) {
            const f32 v = g.axis(a);
            if (std::fabs(v) > std::fabs(out.v.x)) {
                out.v.x = v;
            }
        });
        out.held = out.v.x != 0.f;
        break;
    }
    case SourceKind::GamepadStick: {
        const GamepadStick st = src.asPadStick();
        f32 best = 0.f;
        forPads(s, src.slot, [&](const GamepadState& g) {
            const Vec2 v = g.stick(st);
            const f32 m = v.lengthSquared();
            if (m > best) {
                best = m;
                out.v = {v.x, v.y, 0.f};
            }
        });
        out.held = best > 0.f;
        break;
    }
    case SourceKind::None:
        break;
    }
    return out;
}

void releaseRuntime(ActionRuntime& rt, const ActionDefinition& def) noexcept;

Modifiers pressModsOf(const InputSnapshot& s, InputSource src) noexcept {
    if (src.kind == SourceKind::Key) {
        return s.keyboard.pressModifiers(src.asKey());
    }
    return s.keyboard.modifiers();
}

} // namespace

std::string_view actionPhaseName(ActionPhase p) noexcept {
    switch (p) {
    case ActionPhase::Idle:
        return "Idle";
    case ActionPhase::Started:
        return "Started";
    case ActionPhase::Ongoing:
        return "Ongoing";
    case ActionPhase::Triggered:
        return "Triggered";
    case ActionPhase::Completed:
        return "Completed";
    case ActionPhase::Canceled:
        return "Canceled";
    }
    return "Idle";
}

BindingValue evaluateBinding(const Binding& b, const InputSnapshot& s, f32 dt, ProcessorState* state) {
    BindingValue out;
    switch (b.kind) {
    case BindingKind::Single: {
        const InputSource src = b.source(0);
        Sample sm = sample(s, src);
        if (src.isButton() && b.modifierMatch != ModifierMatch::Ignore) {
            sm.held = sm.held && modsOk(b, s.keyboard.modifiers(), src);
            sm.pressedIn = sm.pressedIn && modsOk(b, pressModsOf(s, src), src);
            sm.v.x = (sm.held || sm.pressedIn) ? 1.f : 0.f;
        }
        out.value = sm.v;
        out.held = sm.held;
        out.pressedIn = sm.pressedIn;
        out.pressTime = sm.pressTime;
        break;
    }
    case BindingKind::Chord: {
        bool all = b.count > 0;
        bool anyPressed = false;
        Timestamp latest = 0;
        for (u8 i = 0; i < b.count; ++i) {
            const Sample sm = sample(s, b.sources[i]);
            all = all && (sm.held || sm.pressedIn);
            anyPressed = anyPressed || sm.pressedIn;
            latest = std::max(latest, sm.pressTime);
        }
        bool allHeld = b.count > 0;
        for (u8 i = 0; i < b.count; ++i) {
            allHeld = allHeld && sample(s, b.sources[i]).held;
        }
        out.held = allHeld;
        out.pressedIn = all && anyPressed;
        out.value.x = all ? 1.f : 0.f;
        out.pressTime = latest;
        break;
    }
    case BindingKind::Composite1D:
    case BindingKind::Composite2D:
    case BindingKind::Composite3D: {
        std::array<f32, Binding::kMaxSources> c{};
        for (u8 i = 0; i < b.count; ++i) {
            const Sample sm = sample(s, b.sources[i]);
            c[i] = sm.v.x;
            out.held = out.held || sm.held;
            out.pressedIn = out.pressedIn || sm.pressedIn;
            out.pressTime = std::max(out.pressTime, sm.pressTime);
        }
        if (b.kind == BindingKind::Composite1D) {
            out.value.x = std::clamp(c[1] - c[0], -1.f, 1.f);
        } else {
            Vec3 v{c[3] - c[2], c[0] - c[1], b.kind == BindingKind::Composite3D ? c[4] - c[5] : 0.f};
            const f32 m = magnitude(v, b.kind == BindingKind::Composite3D ? 3 : 2);
            if (m > 1.f) {
                v = {v.x / m, v.y / m, v.z / m}; // 대각선 길이 1
            }
            out.value = v;
        }
        out.held = out.held && magnitude(out.value, b.dimension()) > 0.f;
        break;
    }
    case BindingKind::Sequence: {
        if (b.count < 2) {
            break;
        }
        const Sample last = sample(s, b.sources[b.count - 1]);
        if (!last.pressedIn) {
            break;
        }
        bool ok = true;
        Timestamp prev = 0;
        for (u8 i = 0; i < b.count && ok; ++i) {
            const Sample sm = sample(s, b.sources[i]);
            const Timestamp t = sm.pressTime;
            if (t == 0 || (i > 0 && (t < prev || elapsed(prev, t) > b.sequenceTimeout))) {
                ok = false;
            }
            prev = t;
        }
        if (ok) {
            out.value.x = 1.f;
            out.pressedIn = true;
            out.pressTime = last.pressTime;
        }
        break;
    }
    }
    if (!b.processors.empty()) {
        out.value = applyProcessors(b.processors, out.value, b.dimension(), dt, state);
    }
    return out;
}

void ActionState::reset() noexcept {
    m_rt.clear();
    m_group = DeviceGroup::None;
    m_groupChanged = false;
}

Duration ActionState::heldTime(ActionId id) const noexcept {
    if (!ok(id) || !m_rt[id.value].actuated) {
        return 0;
    }
    return elapsed(m_rt[id.value].actuatedAt, m_now);
}

void ActionState::update(const ActionMap& map, const InputSnapshot& snapshot) {
    if (m_rt.size() != map.size()) {
        m_rt.resize(map.size());
    }
    const Timestamp now = snapshot.end;
    m_now = now;
    const f32 dt = static_cast<f32>(std::max<f64>(toSeconds(snapshot.duration()), 0.0));
    const DeviceGroup previousGroup = m_group;
    m_groupChanged = false;

    const auto& defs = map.actions();
    for (usize i = 0; i < defs.size(); ++i) {
        const ActionDefinition& def = defs[i];
        ActionRuntime& rt = m_rt[i];
        if (!actionEnabled(ActionId{static_cast<u32>(i)})) {
            releaseRuntime(rt, def);
            continue;
        }
        const u8 dim = actionDimension(def.type);
        const bool wasActuated = rt.actuated;
        const bool wasDown = rt.down;

        // 1) 바인딩
        Vec3 best;
        f32 bestMag = 0.f;
        DeviceGroup bestGroup = DeviceGroup::None;
        bool anyOn = false;
        bool anyPressedIn = false;
        Timestamp pressTime = 0;
        u32 active = 0;
        for (usize j = 0; j < def.bindings.size(); ++j) {
            const Binding& b = def.bindings[j];
            ProcessorState* ps = j < rt.bindingProcessorState.size() ? &rt.bindingProcessorState[j] : nullptr;
            const BindingValue bv = evaluateBinding(b, snapshot, dt, ps);
            const f32 mag = magnitude(bv.value, std::max(dim, b.dimension()));
            const bool on = def.type == ActionType::Digital ? (mag >= def.actuation || bv.pressedIn) : (mag > 1e-6f || bv.pressedIn);
            if (on) {
                anyOn = true;
                if (j < 32) {
                    active |= 1u << j;
                }
            }
            if (bv.pressedIn) {
                anyPressedIn = true;
                pressTime = std::max(pressTime, bv.pressTime);
            }
            if (mag > bestMag || (on && bestGroup == DeviceGroup::None)) {
                bestMag = std::max(mag, bestMag);
                best = bv.value;
                bestGroup = b.group();
            }
        }

        // 2) 액션 프로세서 · 형식
        Vec3 value = best;
        if (!def.processors.empty()) {
            value = applyProcessors(def.processors, value, dim, dt, &rt.processorState);
        }
        if (dim == 1) {
            value.y = 0.f;
            value.z = 0.f;
        } else if (dim == 2) {
            value.z = 0.f;
        }
        bool actuated = anyOn;
        if (def.trigger.type == TriggerType::AxisThreshold) {
            actuated = magnitude(value, dim) >= def.trigger.threshold;
        }
        if (def.trigger.type == TriggerType::Chord) {
            const ActionId other = def.trigger.chordAction;
            const bool otherDown = other.valid() && other.value < m_rt.size() && m_rt[other.value].down;
            actuated = actuated && otherDown;
            anyPressedIn = anyPressedIn && otherDown;
        }
        if (def.type == ActionType::Digital) {
            value = {actuated ? 1.f : 0.f, 0.f, 0.f};
        } else if (!actuated) {
            value = {};
        }

        const bool pressEdge = (actuated && !wasActuated) || (actuated && anyPressedIn);
        const bool releaseEdge = !actuated && wasActuated;
        if (actuated && !wasActuated) {
            rt.actuatedAt = pressTime != 0 ? pressTime : now;
        } else if (pressEdge && pressTime != 0) {
            rt.actuatedAt = pressTime;
        }
        const Duration held = actuated ? elapsed(rt.actuatedAt, now) : 0;
        rt.actuated = actuated;
        rt.value = value;
        rt.activeBindings = active;
        rt.triggerCount = 0;
        if (actuated && bestGroup != DeviceGroup::None) {
            rt.group = bestGroup;
            if (pressEdge || def.type != ActionType::Digital) {
                m_group = bestGroup;
            }
        }

        // 3) 트리거
        bool downNow = actuated;
        ActionPhase phase = ActionPhase::Idle;
        switch (def.trigger.type) {
        case TriggerType::Down:
        case TriggerType::Chord:
            if (actuated) {
                rt.triggerCount = 1;
                phase = ActionPhase::Triggered;
            } else if (releaseEdge) {
                phase = ActionPhase::Completed;
            }
            break;
        case TriggerType::Press:
        case TriggerType::AxisThreshold:
            if (pressEdge) {
                rt.triggerCount = 1;
                phase = ActionPhase::Triggered;
            } else if (actuated) {
                phase = ActionPhase::Ongoing;
            } else if (releaseEdge) {
                phase = ActionPhase::Completed;
            }
            break;
        case TriggerType::Release:
            if (releaseEdge) {
                rt.triggerCount = 1;
                phase = ActionPhase::Triggered;
            } else if (pressEdge) {
                phase = ActionPhase::Started;
            } else if (actuated) {
                phase = ActionPhase::Ongoing;
            }
            break;
        case TriggerType::Hold:
            if (pressEdge && !wasActuated) {
                rt.holdFired = false;
            }
            if (actuated) {
                if (!rt.holdFired && held >= def.trigger.time) {
                    rt.holdFired = true;
                    rt.triggerCount = 1;
                    phase = ActionPhase::Triggered;
                } else {
                    phase = rt.holdFired ? ActionPhase::Ongoing : (pressEdge ? ActionPhase::Started : ActionPhase::Ongoing);
                }
            } else if (releaseEdge) {
                phase = rt.holdFired ? ActionPhase::Completed : ActionPhase::Canceled;
                rt.holdFired = false;
            }
            break;
        case TriggerType::Tap:
            if (pressEdge && !wasActuated) {
                rt.holdFired = false; // 여기서는 "시간 초과" 표시
            }
            if (actuated) {
                if (!rt.holdFired && held > def.trigger.time) {
                    rt.holdFired = true;
                    phase = ActionPhase::Canceled;
                } else {
                    phase = pressEdge ? ActionPhase::Started : ActionPhase::Ongoing;
                }
            } else if (releaseEdge) {
                const Duration total = elapsed(rt.actuatedAt, now);
                if (!rt.holdFired && total <= def.trigger.time + static_cast<Duration>(snapshot.duration())) {
                    rt.triggerCount = 1;
                    phase = ActionPhase::Triggered;
                } else if (!rt.holdFired) {
                    phase = ActionPhase::Canceled;
                }
                rt.holdFired = false;
            }
            break;
        case TriggerType::DoubleTap:
            if (pressEdge) {
                const Timestamp t = pressTime != 0 ? pressTime : now;
                if (rt.lastPressAt != 0 && elapsed(rt.lastPressAt, t) <= def.trigger.time && t != rt.lastPressAt) {
                    rt.triggerCount = 1;
                    phase = ActionPhase::Triggered;
                    rt.lastPressAt = 0;
                } else {
                    rt.lastPressAt = t;
                    phase = ActionPhase::Started;
                }
            } else if (actuated) {
                phase = ActionPhase::Ongoing;
            } else if (rt.lastPressAt != 0 && elapsed(rt.lastPressAt, now) > def.trigger.time) {
                rt.lastPressAt = 0;
                phase = ActionPhase::Canceled;
            }
            break;
        case TriggerType::Repeat:
            if (pressEdge && !wasActuated) {
                rt.triggerCount = 1;
                rt.nextRepeatAt = rt.actuatedAt + static_cast<Timestamp>(std::max<Duration>(def.trigger.time2, 0));
            }
            if (actuated && def.trigger.time > 0) {
                u16 guard = 0;
                while (now >= rt.nextRepeatAt && guard < 1000) {
                    ++rt.triggerCount;
                    rt.nextRepeatAt += static_cast<Timestamp>(def.trigger.time);
                    ++guard;
                }
            }
            if (rt.triggerCount > 0) {
                phase = ActionPhase::Triggered;
            } else if (actuated) {
                phase = ActionPhase::Ongoing;
            } else if (releaseEdge) {
                phase = ActionPhase::Completed;
            }
            break;
        case TriggerType::Toggle:
            if (pressEdge) {
                rt.toggled = !rt.toggled;
                rt.triggerCount = 1;
                phase = ActionPhase::Triggered;
            } else {
                phase = rt.toggled ? ActionPhase::Ongoing : ActionPhase::Idle;
            }
            downNow = rt.toggled;
            if (def.type == ActionType::Digital) {
                rt.value = {rt.toggled ? 1.f : 0.f, 0.f, 0.f};
            }
            break;
        }

        rt.phase = phase;
        rt.down = downNow;
        if (def.trigger.type == TriggerType::Toggle) {
            rt.pressed = downNow && !wasDown;
            rt.released = !downNow && wasDown;
        } else {
            rt.pressed = pressEdge;
            rt.released = releaseEdge;
        }
    }
    m_groupChanged = m_group != previousGroup && previousGroup != DeviceGroup::None;
}

namespace {
void releaseRuntime(ActionRuntime& rt, const ActionDefinition& def) noexcept {
    {
        const bool isToggle = def.trigger.type == TriggerType::Toggle;
        rt.pressed = false;
        rt.triggerCount = 0;
        rt.released = rt.actuated && !isToggle;
        if (rt.actuated) {
            rt.phase = def.trigger.type == TriggerType::Hold && !rt.holdFired ? ActionPhase::Canceled
                                                                                              : ActionPhase::Completed;
        } else {
            rt.phase = ActionPhase::Idle;
        }
        rt.actuated = false;
        rt.holdFired = false;
        rt.activeBindings = 0;
        if (!isToggle) {
            rt.down = false;
            rt.value = {};
        }
        rt.processorState = {};
        rt.bindingProcessorState = {};
    }
}
} // namespace

void ActionState::releaseAll(const ActionMap& map, Timestamp now) {
    if (m_rt.size() != map.size()) {
        m_rt.resize(map.size());
    }
    m_now = now;
    for (usize i = 0; i < m_rt.size(); ++i) {
        releaseRuntime(m_rt[i], map.actions()[i]);
    }
}

void ActionState::setActionEnabled(ActionId id, bool enabled) {
    if (!id.valid()) {
        return;
    }
    if (m_disabled.size() <= id.value) {
        if (enabled) {
            return;
        }
        m_disabled.resize(id.value + 1, 0);
    }
    m_disabled[id.value] = enabled ? 0 : 1;
}

void ActionState::collectConsumed(const ActionMap& map, InputMask& mask) const {
    const auto& defs = map.actions();
    for (usize i = 0; i < defs.size() && i < m_rt.size(); ++i) {
        const ActionDefinition& def = defs[i];
        const ActionRuntime& rt = m_rt[i];
        if (!actionEnabled(ActionId{static_cast<u32>(i)})) {
            continue;
        }
        if (!def.consumesInput || rt.activeBindings == 0) {
            continue;
        }
        for (usize j = 0; j < def.bindings.size() && j < 32; ++j) {
            if ((rt.activeBindings >> j) & 1u) {
                mask.add(def.bindings[j]);
            }
        }
    }
}

} // namespace afferoryta
