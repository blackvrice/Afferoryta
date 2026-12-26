#include <afferoryta/action/Rebind.hpp>

#include <algorithm>
#include <cmath>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

std::optional<Binding> captureBinding(const InputSnapshot& s, const CaptureOptions& o) {
    const bool kbm = o.group == DeviceGroup::KeyboardMouse || o.group == DeviceGroup::Mixed;
    const bool pad = o.group == DeviceGroup::Gamepad || o.group == DeviceGroup::Mixed;
    if (kbm) {
        for (usize i = 1; i < kKeyCount; ++i) {
            const Key k = static_cast<Key>(i);
            if (!s.keyboard.pressed(k) || isModifierKey(k)) {
                continue;
            }
            const Modifiers mods = o.allowModifiers ? s.keyboard.pressModifiers(k) : Modifiers{};
            return Binding::single(InputSource::key(k), mods);
        }
        for (u8 b = 0; b < kMouseButtonCount; ++b) {
            const MouseButton mb = static_cast<MouseButton>(b);
            if (s.mouse.pressed(mb)) {
                const Modifiers mods = o.allowModifiers ? s.keyboard.modifiers() : Modifiers{};
                return Binding::single(InputSource::mouse(mb), mods);
            }
        }
    }
    if (pad) {
        for (u8 slot = 0; slot < kMaxGamepads; ++slot) {
            const GamepadState& g = s.gamepads[slot];
            if (!g.connected) {
                continue;
            }
            for (u8 b = 0; b < kGamepadButtonCount; ++b) {
                if (g.wasPressed(static_cast<GamepadButton>(b))) {
                    return Binding::single(InputSource::pad(static_cast<GamepadButton>(b)));
                }
            }
            if (o.captureAxes) {
                for (u8 a = 0; a < kGamepadAxisCount; ++a) {
                    if (std::fabs(g.axes[a]) >= o.axisThreshold) {
                        return Binding::single(InputSource::padAxis(static_cast<GamepadAxis>(a)));
                    }
                }
            }
        }
    }
    return std::nullopt;
}

RebindSession::RebindSession(ActionMap& map, ActionId action, usize bindingIndex, CaptureOptions options, ConflictPolicy policy)
    : m_map(&map), m_action(action), m_index(bindingIndex), m_options(options), m_policy(policy) {}

std::optional<RebindResult> RebindSession::update(const InputSnapshot& s) {
    if (m_finished || m_pending) {
        return std::nullopt;
    }
    if (m_options.cancelKey != Key::Unknown && s.keyboard.pressed(m_options.cancelKey)) {
        m_finished = true;
        return RebindResult{RebindStatus::Cancelled, {}, {}};
    }
    auto b = captureBinding(s, m_options);
    if (!b) {
        return std::nullopt;
    }
    // 기존 바인딩의 프로세서는 유지한다 (감도 · 데드존 설정이 사라지지 않게)
    const ActionDefinition& def = m_map->action(m_action);
    if (m_index < def.bindings.size()) {
        b->processors = def.bindings[m_index].processors;
    }
    auto users = m_map->actionsUsing(*b, m_action);
    if (!users.empty() && m_policy == ConflictPolicy::Reject) {
        m_pending = *b;
        return RebindResult{RebindStatus::Conflict, *b, std::move(users)};
    }
    return apply(*b, m_policy);
}

RebindResult RebindSession::confirm(ConflictPolicy policy) {
    if (!m_pending) {
        return {RebindStatus::Rejected, {}, {}};
    }
    const Binding b = *m_pending;
    m_pending.reset();
    if (policy == ConflictPolicy::Reject) {
        m_finished = true;
        return {RebindStatus::Rejected, b, m_map->actionsUsing(b, m_action)};
    }
    return apply(b, policy);
}

RebindResult RebindSession::apply(const Binding& b, ConflictPolicy policy) {
    RebindResult r;
    r.binding = b;
    r.conflicts = m_map->actionsUsing(b, m_action);
    const ActionDefinition& def = m_map->action(m_action);
    const std::optional<Binding> old = m_index < def.bindings.size() ? std::optional<Binding>(def.bindings[m_index]) : std::nullopt;

    if (policy == ConflictPolicy::Reject && !r.conflicts.empty()) {
        r.status = RebindStatus::Conflict;
        return r;
    }
    if (policy == ConflictPolicy::Unbind || policy == ConflictPolicy::Swap) {
        for (ActionId other : r.conflicts) {
            const auto& ob = m_map->action(other).bindings;
            for (usize j = ob.size(); j-- > 0;) {
                if (!ob[j].sameInput(b)) {
                    continue;
                }
                if (policy == ConflictPolicy::Swap && old) {
                    Binding swapped = *old;
                    swapped.processors = ob[j].processors;
                    (void)m_map->replaceBinding(other, j, swapped);
                } else {
                    (void)m_map->removeBinding(other, j);
                }
            }
        }
    }
    const usize idx = std::min(m_index, m_map->action(m_action).bindings.size());
    if (!m_map->replaceBinding(m_action, idx, b)) {
        r.status = RebindStatus::Rejected;
    } else {
        r.status = RebindStatus::Applied;
    }
    m_finished = true;
    return r;
}

} // namespace afferoryta
