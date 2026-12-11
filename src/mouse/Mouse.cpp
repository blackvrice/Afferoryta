#include <afferoryta/mouse/Mouse.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

namespace {
constexpr std::string_view kButtonNames[kMouseButtonCount] = {"Left", "Right", "Middle", "X1", "X2"};
}

std::string_view mouseButtonName(MouseButton b) noexcept {
    const auto i = static_cast<usize>(b);
    return i < kMouseButtonCount ? kButtonNames[i] : std::string_view{"Unknown"};
}

std::optional<MouseButton> mouseButtonFromName(std::string_view name) noexcept {
    for (usize i = 0; i < kMouseButtonCount; ++i) {
        if (kButtonNames[i] == name) {
            return static_cast<MouseButton>(i);
        }
    }
    return std::nullopt;
}

void MouseState::beginInterval() noexcept {
    delta = {};
    rawDelta = {};
    wheel = {};
    m_pressed = 0;
    m_released = 0;
}

void MouseState::applyMove(WindowId w, Vec2 pos, Vec2 moveDelta) noexcept {
    window = w;
    position = pos;
    delta += moveDelta;
    inside = true;
}

void MouseState::applyButton(MouseButton b, bool isDown, u8 clickCount, Timestamp t) noexcept {
    const u32 i = idx(b);
    if (i >= kMouseButtonCount) {
        return;
    }
    const u8 bit = static_cast<u8>(1u << i);
    if (isDown) {
        if ((m_down & bit) != 0) {
            return; // 중복 Down
        }
        m_down = static_cast<u8>(m_down | bit);
        m_pressed = static_cast<u8>(m_pressed | bit);
        m_clicks[i] = clickCount == 0 ? 1 : clickCount;
        m_pressTime[i] = t;
    } else {
        if ((m_down & bit) == 0) {
            return; // 짝 없는 Up
        }
        m_down = static_cast<u8>(m_down & ~bit);
        m_released = static_cast<u8>(m_released | bit);
    }
}

void MouseState::releaseAll() noexcept {
    m_released = static_cast<u8>(m_released | m_down);
    m_down = 0;
}

void MouseState::clearButtons(u8 mask) noexcept {
    const u8 keep = static_cast<u8>(~mask);
    m_down &= keep;
    m_pressed &= keep;
    m_released &= keep;
}

void MouseState::clearMotion() noexcept {
    delta = {};
    rawDelta = {};
}

u8 ClickTracker::onPress(MouseButton b, Vec2 position, Timestamp t) noexcept {
    const bool sameButton = b == m_lastButton;
    const bool inTime = m_lastTime != 0 && elapsed(m_lastTime, t) <= m_config.maxInterval && t >= m_lastTime;
    const Vec2 d = position - m_lastPosition;
    const bool near = d.lengthSquared() <= m_config.maxDistance * m_config.maxDistance;
    if (sameButton && inTime && near && m_count < 255) {
        ++m_count;
    } else {
        m_count = 1;
    }
    m_lastButton = b;
    m_lastPosition = position;
    m_lastTime = t;
    return m_count;
}

void ClickTracker::reset() noexcept {
    m_lastButton = MouseButton::Count;
    m_lastTime = 0;
    m_count = 0;
}

} // namespace afferoryta
