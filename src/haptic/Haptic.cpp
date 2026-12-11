#include <afferoryta/haptic/Haptic.hpp>

#include <algorithm>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {
HapticEffect scaled(const HapticEffect& e, f32 k) noexcept {
    HapticEffect out = e;
    out.lowFrequency = std::clamp(e.lowFrequency * k, 0.f, 1.f);
    out.highFrequency = std::clamp(e.highFrequency * k, 0.f, 1.f);
    out.leftTrigger = std::clamp(e.leftTrigger * k, 0.f, 1.f);
    out.rightTrigger = std::clamp(e.rightTrigger * k, 0.f, 1.f);
    return out;
}
} // namespace

Status HapticController::play(u8 slot, const HapticEffect& effect, Timestamp now) {
    if (slot >= kMaxGamepads) {
        return makeError(ErrorCode::OutOfRange, "haptic: gamepad slot out of range");
    }
    if (m_backend == nullptr) {
        return makeError(ErrorCode::Unsupported, "haptic: no haptic backend");
    }
    const CapabilitySet caps = m_backend->hapticCapabilities(slot);
    if (auto s = requireCapability(caps, Capability::GamepadRumble, "haptic rumble"); !s) {
        return s;
    }
    if (effect.usesTriggers()) {
        if (auto s = requireCapability(caps, Capability::GamepadTriggerRumble, "haptic trigger rumble"); !s) {
            return s;
        }
    }
    if (auto s = m_backend->setMotors(slot, scaled(effect, m_intensity)); !s) {
        return s;
    }
    Active& a = m_active[slot];
    a.effect = effect;
    a.playing = true;
    a.endTime = effect.duration > 0 ? now + static_cast<Timestamp>(effect.duration) : 0;
    return {};
}

Status HapticController::stop(u8 slot) {
    if (slot >= kMaxGamepads) {
        return makeError(ErrorCode::OutOfRange, "haptic: gamepad slot out of range");
    }
    Active& a = m_active[slot];
    const bool was = a.playing;
    a = Active{};
    if (was && m_backend != nullptr) {
        return m_backend->setMotors(slot, HapticEffect{});
    }
    return {};
}

void HapticController::stopAll() {
    for (u8 i = 0; i < kMaxGamepads; ++i) {
        (void)stop(i);
    }
}

void HapticController::update(Timestamp now) {
    for (u8 i = 0; i < kMaxGamepads; ++i) {
        const Active& a = m_active[i];
        if (a.playing && a.endTime != 0 && now >= a.endTime) {
            (void)stop(i);
        }
    }
}

void HapticController::setIntensity(f32 scale) noexcept {
    m_intensity = std::clamp(scale, 0.f, 1.f);
    if (m_backend == nullptr) {
        return;
    }
    for (u8 i = 0; i < kMaxGamepads; ++i) {
        if (m_active[i].playing) {
            (void)m_backend->setMotors(i, scaled(m_active[i].effect, m_intensity));
        }
    }
}

} // namespace afferoryta
