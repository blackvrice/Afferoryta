#include <afferoryta/action/Action.hpp>

#include <algorithm>
#include <tuple>

#include <axiontela/utility/Fnv1a.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

std::string_view actionTypeName(ActionType t) noexcept {
    switch (t) {
    case ActionType::Digital:
        return "Digital";
    case ActionType::Axis1D:
        return "Axis1D";
    case ActionType::Axis2D:
        return "Axis2D";
    case ActionType::Axis3D:
        return "Axis3D";
    }
    return "Digital";
}

std::string triggerName(const TriggerSpec& t, const ActionMap* map) {
    const auto ms = [](Duration d) { return std::to_string(d / milliseconds(1)) + "ms"; };
    switch (t.type) {
    case TriggerType::Down:
        return "Down";
    case TriggerType::Press:
        return "Press";
    case TriggerType::Release:
        return "Release";
    case TriggerType::Hold:
        return "Hold(" + ms(t.time) + ")";
    case TriggerType::Tap:
        return "Tap(" + ms(t.time) + ")";
    case TriggerType::DoubleTap:
        return "DoubleTap(" + ms(t.time) + ")";
    case TriggerType::Repeat:
        return "Repeat(" + ms(t.time) + "," + ms(t.time2) + ")";
    case TriggerType::Toggle:
        return "Toggle";
    case TriggerType::Chord:
        if (map != nullptr && t.chordAction.valid() && t.chordAction.value < map->size()) {
            return "Chord(" + map->action(t.chordAction).name + ")";
        }
        return "Chord(?)";
    case TriggerType::AxisThreshold: {
        std::string v = std::to_string(t.threshold);
        while (v.size() > 1 && v.back() == '0') {
            v.pop_back();
        }
        if (!v.empty() && v.back() == '.') {
            v.pop_back();
        }
        return "AxisThreshold(" + v + ")";
    }
    }
    return "Down";
}

// --- ActionBuilder ----------------------------------------------------------

ActionDefinition& ActionBuilder::def() { return m_map->mutableAction(m_id); }

ActionBuilder& ActionBuilder::bind(Key key, Modifiers mods) {
    def().bindings.push_back(Binding::single(InputSource::key(key), mods));
    return *this;
}
ActionBuilder& ActionBuilder::bind(MouseButton button, Modifiers mods) {
    def().bindings.push_back(Binding::single(InputSource::mouse(button), mods));
    return *this;
}
ActionBuilder& ActionBuilder::bind(MouseAxis axis, const Processor& p0) {
    Binding b = Binding::single(InputSource::mouseAxis(axis));
    if (!(p0.type == ProcessorType::Scale && p0.v == Vec3{1.f, 1.f, 1.f})) {
        b.withProcessor(p0);
    }
    def().bindings.push_back(b);
    return *this;
}
ActionBuilder& ActionBuilder::bind(GamepadButton button, u8 slot) {
    def().bindings.push_back(Binding::single(InputSource::pad(button, slot)));
    return *this;
}
ActionBuilder& ActionBuilder::bind(GamepadAxis axis, const Processor& p0, u8 slot) {
    Binding b = Binding::single(InputSource::padAxis(axis, slot));
    if (!(p0.type == ProcessorType::Scale && p0.v == Vec3{1.f, 1.f, 1.f})) {
        b.withProcessor(p0);
    }
    def().bindings.push_back(b);
    return *this;
}
ActionBuilder& ActionBuilder::bind(GamepadStick stick, const Processor& p0, u8 slot) {
    Binding b = Binding::single(InputSource::padStick(stick, slot));
    if (!(p0.type == ProcessorType::Scale && p0.v == Vec3{1.f, 1.f, 1.f})) {
        b.withProcessor(p0);
    }
    def().bindings.push_back(b);
    return *this;
}
ActionBuilder& ActionBuilder::bind(const Binding& binding) {
    def().bindings.push_back(binding);
    return *this;
}
ActionBuilder& ActionBuilder::bindComposite(Key up, Key down, Key left, Key right) {
    def().bindings.push_back(Binding::composite2D(InputSource::key(up), InputSource::key(down), InputSource::key(left),
                                                  InputSource::key(right)));
    return *this;
}
ActionBuilder& ActionBuilder::bindComposite(Key negative, Key positive) {
    def().bindings.push_back(Binding::composite1D(InputSource::key(negative), InputSource::key(positive)));
    return *this;
}
ActionBuilder& ActionBuilder::bindChord(std::initializer_list<Key> keys) {
    Binding b;
    b.kind = BindingKind::Chord;
    for (Key k : keys) {
        if (b.count < Binding::kMaxSources) {
            b.sources[b.count++] = InputSource::key(k);
        }
    }
    def().bindings.push_back(b);
    return *this;
}
ActionBuilder& ActionBuilder::bindSequence(std::initializer_list<InputSource> sources, Duration timeout) {
    def().bindings.push_back(Binding::sequence(sources, timeout));
    return *this;
}
ActionBuilder& ActionBuilder::processor(const Processor& p) {
    (void)def().processors.add(p);
    return *this;
}
ActionBuilder& ActionBuilder::trigger(const TriggerSpec& t) {
    def().trigger = t;
    return *this;
}
ActionBuilder& ActionBuilder::actuation(f32 threshold) {
    def().actuation = threshold;
    return *this;
}
ActionBuilder& ActionBuilder::consumes(bool consume) {
    def().consumesInput = consume;
    return *this;
}
ActionBuilder& ActionBuilder::category(std::string_view c) {
    def().category = std::string(c);
    return *this;
}

// --- ActionMap --------------------------------------------------------------

ActionBuilder ActionMap::addAction(std::string_view name, ActionType type) {
    if (const ActionId existing = find(name); existing.valid()) {
        m_actions[existing.value].type = type;
        ++m_revision;
        return ActionBuilder(*this, existing);
    }
    ActionDefinition d;
    d.name = std::string(name);
    d.nameHash = axiontela::fnv1a64(name);
    d.type = type;
    const auto id = static_cast<u32>(m_actions.size());
    m_actions.push_back(std::move(d));
    m_byHash.emplace(m_actions.back().nameHash, id); // 해시 충돌이면 emplace 가 무시 — find 가 선형 검색으로 대체
    ++m_revision;
    return ActionBuilder(*this, ActionId{id});
}

ActionId ActionMap::find(std::string_view name) const noexcept {
    const u64 h = axiontela::fnv1a64(name);
    if (auto it = m_byHash.find(h); it != m_byHash.end() && m_actions[it->second].name == name) {
        return ActionId{it->second};
    }
    for (u32 i = 0; i < m_actions.size(); ++i) { // 해시 충돌 (드묾)
        if (m_actions[i].nameHash == h && m_actions[i].name == name) {
            return ActionId{i};
        }
    }
    return {};
}

Status ActionMap::setBindings(ActionId id, std::vector<Binding> bindings) {
    if (id.value >= m_actions.size()) {
        return makeError(ErrorCode::NotFound, "action not found");
    }
    m_actions[id.value].bindings = std::move(bindings);
    ++m_revision;
    return {};
}

Status ActionMap::addBinding(ActionId id, const Binding& b) {
    if (id.value >= m_actions.size()) {
        return makeError(ErrorCode::NotFound, "action not found");
    }
    m_actions[id.value].bindings.push_back(b);
    ++m_revision;
    return {};
}

Status ActionMap::replaceBinding(ActionId id, usize index, const Binding& b) {
    if (id.value >= m_actions.size()) {
        return makeError(ErrorCode::NotFound, "action not found");
    }
    auto& list = m_actions[id.value].bindings;
    if (index > list.size()) {
        return makeError(ErrorCode::OutOfRange, "binding index out of range");
    }
    if (index == list.size()) {
        list.push_back(b);
    } else {
        list[index] = b;
    }
    ++m_revision;
    return {};
}

Status ActionMap::removeBinding(ActionId id, usize index) {
    if (id.value >= m_actions.size()) {
        return makeError(ErrorCode::NotFound, "action not found");
    }
    auto& list = m_actions[id.value].bindings;
    if (index >= list.size()) {
        return makeError(ErrorCode::OutOfRange, "binding index out of range");
    }
    list.erase(list.begin() + static_cast<std::ptrdiff_t>(index));
    ++m_revision;
    return {};
}

void ActionMap::saveAsDefaults() {
    for (ActionDefinition& d : m_actions) {
        d.defaults = d.bindings;
    }
}

void ActionMap::resetToDefaults() {
    for (ActionDefinition& d : m_actions) {
        d.bindings = d.defaults;
    }
    ++m_revision;
}

Status ActionMap::resetToDefaults(ActionId id) {
    if (id.value >= m_actions.size()) {
        return makeError(ErrorCode::NotFound, "action not found");
    }
    m_actions[id.value].bindings = m_actions[id.value].defaults;
    ++m_revision;
    return {};
}

std::vector<ActionId> ActionMap::modifiedActions() const {
    std::vector<ActionId> out;
    for (u32 i = 0; i < m_actions.size(); ++i) {
        if (m_actions[i].bindings != m_actions[i].defaults) {
            out.push_back(ActionId{i});
        }
    }
    return out;
}

std::vector<BindingConflict> ActionMap::conflicts() const {
    std::vector<BindingConflict> out;
    for (u32 a = 0; a < m_actions.size(); ++a) {
        for (u32 b = a + 1; b < m_actions.size(); ++b) {
            for (const Binding& x : m_actions[a].bindings) {
                for (const Binding& y : m_actions[b].bindings) {
                    if (x.sameInput(y)) {
                        const bool order = m_actions[a].name < m_actions[b].name;
                        out.push_back({order ? m_actions[a].name : m_actions[b].name,
                                       order ? m_actions[b].name : m_actions[a].name, x});
                    }
                }
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const BindingConflict& l, const BindingConflict& r) {
        return std::tie(l.firstAction, l.secondAction) < std::tie(r.firstAction, r.secondAction);
    });
    return out;
}

std::vector<ActionId> ActionMap::actionsUsing(const Binding& b, ActionId except) const {
    std::vector<ActionId> out;
    for (u32 i = 0; i < m_actions.size(); ++i) {
        if (ActionId{i} == except) {
            continue;
        }
        for (const Binding& x : m_actions[i].bindings) {
            if (x.sameInput(b)) {
                out.push_back(ActionId{i});
                break;
            }
        }
    }
    return out;
}

} // namespace afferoryta
