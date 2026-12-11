#include <afferoryta/keyboard/KeyboardState.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

void KeyboardState::beginInterval() noexcept {
    m_pressed.reset();
    m_released.reset();
    m_repeated.reset();
}

void KeyboardState::applyDown(Key k, bool repeat, Timestamp t) noexcept {
    if (k == Key::Unknown || index(k) >= kKeyCount) {
        return;
    }
    const usize i = index(k);
    if (repeat && m_down.test(i)) {
        m_repeated.set(i);
        return;
    }
    if (m_down.test(i)) {
        return; // 중복 Down (반복 표시 없는) — 무시: 중복 입력 방지
    }
    m_down.set(i);
    m_pressed.set(i);
    m_pressTime[i] = t;
    m_pressMods[i] = m_mods;
    recomputeMods();
}

void KeyboardState::applyUp(Key k, Timestamp t) noexcept {
    (void)t;
    if (k == Key::Unknown || index(k) >= kKeyCount) {
        return;
    }
    const usize i = index(k);
    if (!m_down.test(i)) {
        return; // 짝 없는 Up (포커스 밖에서 눌렀던 키) — 무시
    }
    m_down.reset(i);
    m_released.set(i);
    recomputeMods();
}

void KeyboardState::releaseAll(Timestamp t) noexcept {
    (void)t;
    m_released |= m_down;
    m_down.reset();
    m_mods = 0;
}

void KeyboardState::clearKeys(const KeySet& mask) noexcept {
    const KeySet keep = ~mask;
    m_down &= keep;
    m_pressed &= keep;
    m_released &= keep;
    m_repeated &= keep;
    recomputeMods();
}

void KeyboardState::recomputeMods() noexcept {
    u8 bits = 0;
    constexpr Key kModKeys[] = {Key::LeftShift, Key::RightShift, Key::LeftCtrl, Key::RightCtrl,
                                Key::LeftAlt,   Key::RightAlt,   Key::LeftSuper, Key::RightSuper};
    for (Key k : kModKeys) {
        if (m_down.test(index(k))) {
            bits |= modifierBitOf(k);
        }
    }
    m_mods = bits;
}

} // namespace afferoryta
