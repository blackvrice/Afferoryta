#include <afferoryta/device/Device.hpp>

#include <array>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

std::string_view deviceTypeName(DeviceType t) noexcept {
    static constexpr std::array<std::string_view, static_cast<usize>(DeviceType::Count)> kNames = {
        "Unknown", "Keyboard", "Mouse", "Gamepad", "Joystick", "SteeringWheel", "FlightStick",
        "Touchscreen", "Touchpad", "Pen", "Other"};
    const auto i = static_cast<usize>(t);
    return i < kNames.size() ? kNames[i] : std::string_view{"Unknown"};
}

DeviceCategoryMask categoryOf(DeviceType t) noexcept {
    switch (t) {
    case DeviceType::Keyboard:
        return categoryBit(DeviceCategory::Keyboard);
    case DeviceType::Mouse:
    case DeviceType::Touchpad:
        return categoryBit(DeviceCategory::Mouse);
    case DeviceType::Gamepad:
    case DeviceType::Joystick:
    case DeviceType::SteeringWheel:
    case DeviceType::FlightStick:
        return categoryBit(DeviceCategory::Gamepad);
    case DeviceType::Touchscreen:
        return categoryBit(DeviceCategory::Touch);
    case DeviceType::Pen:
        return categoryBit(DeviceCategory::Pen);
    default:
        return 0;
    }
}

DeviceId DeviceRegistry::connect(DeviceInfo info, Timestamp now) {
    u32 slot = 0;
    if (!m_free.empty()) {
        slot = m_free.back();
        m_free.pop_back();
    } else {
        if (m_slots.size() + 1 >= kMaxDevices) {
            return kNoDevice;
        }
        m_slots.emplace_back();
        slot = static_cast<u32>(m_slots.size()); // 슬롯 0 은 쓰지 않는다 (DeviceId 0 = 무효)
    }
    Slot& s = m_slots[slot - 1];
    s.generation = (s.generation + 1) & 0xFFFu;
    if (s.generation == 0) {
        s.generation = 1;
    }
    s.used = true;
    s.info = std::move(info);
    s.info.id = DeviceId{(s.generation << 20) | slot};
    if (now != 0) {
        s.info.connectedAt = now;
    }
    ++m_count;
    ++m_revision;
    return s.info.id;
}

bool DeviceRegistry::disconnect(DeviceId id) {
    if (find(id) == nullptr) {
        return false;
    }
    Slot& s = m_slots[id.slot() - 1];
    s.used = false;
    s.info = DeviceInfo{};
    m_free.push_back(id.slot());
    --m_count;
    ++m_revision;
    return true;
}

const DeviceInfo* DeviceRegistry::find(DeviceId id) const noexcept {
    const u32 slot = id.slot();
    if (slot == 0 || slot > m_slots.size()) {
        return nullptr;
    }
    const Slot& s = m_slots[slot - 1];
    if (!s.used || s.generation != id.generation()) {
        return nullptr;
    }
    return &s.info;
}

DeviceId DeviceRegistry::findByKey(std::string_view persistentKey) const noexcept {
    if (persistentKey.empty()) {
        return kNoDevice;
    }
    for (const Slot& s : m_slots) {
        if (s.used && s.info.persistentKey == persistentKey) {
            return s.info.id;
        }
    }
    return kNoDevice;
}

std::vector<const DeviceInfo*> DeviceRegistry::list() const {
    std::vector<const DeviceInfo*> out;
    out.reserve(m_count);
    for (const Slot& s : m_slots) {
        if (s.used) {
            out.push_back(&s.info);
        }
    }
    return out;
}

std::vector<const DeviceInfo*> DeviceRegistry::list(DeviceType type) const {
    std::vector<const DeviceInfo*> out;
    for (const Slot& s : m_slots) {
        if (s.used && s.info.type == type) {
            out.push_back(&s.info);
        }
    }
    return out;
}

} // namespace afferoryta
