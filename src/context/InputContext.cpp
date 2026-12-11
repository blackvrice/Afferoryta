#include <afferoryta/context/InputContext.hpp>

#include <algorithm>
#include <stdexcept>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

void filterDevices(InputSnapshot& s, DeviceCategoryMask keep) noexcept {
    const DeviceCategoryMask drop = static_cast<DeviceCategoryMask>(kAllDeviceCategories & ~keep);
    if (drop == 0) {
        return;
    }
    InputMask m;
    m.addCategories(drop);
    m.applyTo(s);
}

ContextStack::Entry& ContextStack::entry(ContextId id) {
    if (!id.valid() || id.value > m_entries.size() || !m_entries[id.value - 1].alive) {
        throw std::out_of_range("afferoryta: invalid ContextId");
    }
    return m_entries[id.value - 1];
}

const ContextStack::Entry& ContextStack::entry(ContextId id) const {
    if (!id.valid() || id.value > m_entries.size() || !m_entries[id.value - 1].alive) {
        throw std::out_of_range("afferoryta: invalid ContextId");
    }
    return m_entries[id.value - 1];
}

ContextId ContextStack::create(ContextConfig config, ActionMap map) {
    if (config.textInput) {
        config.blockCategories = static_cast<DeviceCategoryMask>(config.blockCategories | categoryBit(DeviceCategory::Keyboard));
    }
    for (usize i = 0; i < m_entries.size(); ++i) {
        if (!m_entries[i].alive) {
            m_entries[i] = Entry{};
            m_entries[i].alive = true;
            m_entries[i].config = std::move(config);
            m_entries[i].map = std::move(map);
            return ContextId{static_cast<u32>(i + 1)};
        }
    }
    Entry e;
    e.alive = true;
    e.config = std::move(config);
    e.map = std::move(map);
    m_entries.push_back(std::move(e));
    return ContextId{static_cast<u32>(m_entries.size())};
}

void ContextStack::destroy(ContextId id) {
    Entry& e = entry(id);
    e = Entry{};
    m_orderDirty = true;
}

void ContextStack::push(ContextId id) {
    Entry& e = entry(id);
    e.pushSerial = ++m_serial; // 이미 있으면 맨 위로
    m_orderDirty = true;
}

void ContextStack::pop(ContextId id) {
    Entry& e = entry(id);
    e.pushSerial = 0;
    m_orderDirty = true;
}

bool ContextStack::inStack(ContextId id) const noexcept {
    return id.valid() && id.value <= m_entries.size() && m_entries[id.value - 1].alive && m_entries[id.value - 1].pushSerial != 0;
}

void ContextStack::setEnabled(ContextId id, bool on) {
    entry(id).enabled = on;
    m_orderDirty = true;
}

bool ContextStack::enabled(ContextId id) const noexcept {
    return id.valid() && id.value <= m_entries.size() && m_entries[id.value - 1].alive && m_entries[id.value - 1].enabled;
}

void ContextStack::setPriority(ContextId id, i32 priority) {
    entry(id).config.priority = priority;
    m_orderDirty = true;
}

bool ContextStack::active(ContextId id) const noexcept {
    return id.valid() && id.value <= m_entries.size() && m_entries[id.value - 1].alive && m_entries[id.value - 1].wasActive;
}

bool ContextStack::eligible(const Entry& e) const noexcept {
    if (!e.alive || !e.enabled || e.pushSerial == 0) {
        return false;
    }
    return !e.config.window.valid() || e.config.window == m_focus;
}

void ContextStack::rebuildOrder() {
    m_order.clear();
    for (usize i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].alive && m_entries[i].pushSerial != 0) {
            m_order.push_back(ContextId{static_cast<u32>(i + 1)});
        }
    }
    std::stable_sort(m_order.begin(), m_order.end(), [&](ContextId a, ContextId b) {
        const Entry& ea = m_entries[a.value - 1];
        const Entry& eb = m_entries[b.value - 1];
        if (ea.config.priority != eb.config.priority) {
            return ea.config.priority > eb.config.priority;
        }
        return ea.pushSerial > eb.pushSerial;
    });
    m_orderDirty = false;
}

void ContextStack::update(const InputSnapshot& snapshot) {
    if (m_orderDirty) {
        rebuildOrder();
    }
    m_transitions.clear();
    m_work = snapshot;
    bool blockedAll = false;
    InputMask accumulated;

    // 스택에 없는 컨텍스트 (pop 됨) 의 비활성 전환
    for (usize i = 0; i < m_entries.size(); ++i) {
        Entry& e = m_entries[i];
        if (e.alive && e.pushSerial == 0 && e.wasActive) {
            e.state.releaseAll(e.map, snapshot.end);
            e.wasActive = false;
            m_transitions.push_back({ContextId{static_cast<u32>(i + 1)}, ContextTransitionKind::Deactivated});
        }
    }

    for (ContextId id : m_order) {
        Entry& e = m_entries[id.value - 1];
        const bool isActive = !blockedAll && eligible(e);
        if (!isActive) {
            if (e.wasActive) {
                e.state.releaseAll(e.map, snapshot.end);
                m_transitions.push_back({id, ContextTransitionKind::Deactivated});
            } else {
                // 비활성 동안에도 released 같은 한 번짜리 값이 남지 않게
                e.state.releaseAll(e.map, snapshot.end);
            }
            e.wasActive = false;
            e.maskBelow = accumulated;
            continue;
        }
        if (!e.wasActive) {
            m_transitions.push_back({id, ContextTransitionKind::Activated});
        }
        e.wasActive = true;

        const InputSnapshot* view = &m_work;
        if ((e.config.devices & kAllDeviceCategories) != kAllDeviceCategories) {
            m_filtered = m_work;
            filterDevices(m_filtered, e.config.devices);
            view = &m_filtered;
        }
        e.state.update(e.map, *view);

        InputMask mask;
        if (e.config.consumeBoundInput) {
            e.state.collectConsumed(e.map, mask);
        }
        if (e.config.blockCategories != 0) {
            mask.addCategories(e.config.blockCategories);
        }
        if (e.config.modal) {
            blockedAll = true;
        }
        if (!mask.empty()) {
            mask.applyTo(m_work);
            accumulated.merge(mask);
        }
        e.maskBelow = accumulated;
        if (blockedAll) {
            e.maskBelow.addCategories(kAllDeviceCategories);
        }
    }
}

void ContextStack::releaseAll(Timestamp now) {
    for (Entry& e : m_entries) {
        if (e.alive) {
            e.state.releaseAll(e.map, now);
        }
    }
}

ActionMap& ContextStack::map(ContextId id) { return entry(id).map; }
const ActionMap& ContextStack::map(ContextId id) const { return entry(id).map; }
ActionState& ContextStack::state(ContextId id) { return entry(id).state; }
const ActionState& ContextStack::state(ContextId id) const { return entry(id).state; }
const ContextConfig& ContextStack::config(ContextId id) const { return entry(id).config; }
const InputMask& ContextStack::maskBelow(ContextId id) const { return entry(id).maskBelow; }

ContextId ContextStack::find(std::string_view name) const noexcept {
    for (usize i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].alive && m_entries[i].config.name == name) {
            return ContextId{static_cast<u32>(i + 1)};
        }
    }
    return {};
}

} // namespace afferoryta
