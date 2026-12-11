#pragma once
// 키보드 상태 (Keyboard 모듈). 이벤트를 적용해 만드는 프레임 · 틱 단위 상태.
//
//   down      지금 눌림                    pressed   이 구간에 새로 눌림 (자동 반복 제외)
//   released  이 구간에 뗌                 repeated  이 구간에 자동 반복이 왔음
// 한 구간 안에 눌렀다 떼면 pressed 와 released 가 함께 켜지고 down 은 꺼진다 (빠른 탭을 잃지 않는다).
// pressTime: 마지막으로 눌린 시각 — 누른 시간 (Hold) · 시퀀스 순서 판정에 쓴다.
// pressModifiers: 눌린 순간의 수정자 — 한 구간 안에 Ctrl↓ Q↓ Ctrl↑ Q↑ 가 다 와도 Ctrl+Q 를 알아본다.
//
// 메모리: 비트셋 4 개 (각 ~24 바이트) + 키별 시각 · 수정자 — 힙 할당 없음 (고정 크기, 복사 가능).
// 스레드 안전: 값 타입.

#include <array>
#include <bitset>

#include <afferoryta/core/Time.hpp>
#include <afferoryta/keyboard/Key.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

using KeySet = std::bitset<kKeyCount>;

class KeyboardState {
public:
    [[nodiscard]] bool down(Key k) const noexcept { return k != Key::Unknown && m_down.test(index(k)); }
    [[nodiscard]] bool pressed(Key k) const noexcept { return k != Key::Unknown && m_pressed.test(index(k)); }
    [[nodiscard]] bool released(Key k) const noexcept { return k != Key::Unknown && m_released.test(index(k)); }
    [[nodiscard]] bool repeated(Key k) const noexcept { return k != Key::Unknown && m_repeated.test(index(k)); }
    [[nodiscard]] Timestamp pressTime(Key k) const noexcept { return m_pressTime[index(k)]; }
    [[nodiscard]] Modifiers pressModifiers(Key k) const noexcept { return Modifiers{m_pressMods[index(k)]}; }
    // 누르고 있는 시간 (안 눌렸으면 0)
    [[nodiscard]] Duration heldFor(Key k, Timestamp now) const noexcept {
        return down(k) ? elapsed(m_pressTime[index(k)], now) : 0;
    }

    // 지금 눌린 수정자 키로부터 (좌우 구분 없음)
    [[nodiscard]] Modifiers modifiers() const noexcept { return Modifiers{m_mods}; }
    [[nodiscard]] LockState locks() const noexcept { return m_locks; }
    [[nodiscard]] bool anyDown() const noexcept { return m_down.any(); }
    [[nodiscard]] usize downCount() const noexcept { return m_down.count(); }

    [[nodiscard]] const KeySet& downSet() const noexcept { return m_down; }
    [[nodiscard]] const KeySet& pressedSet() const noexcept { return m_pressed; }
    [[nodiscard]] const KeySet& releasedSet() const noexcept { return m_released; }

    // --- 변경 (SnapshotBuilder · 테스트) ---
    // 구간 시작: pressed · released · repeated 를 지운다. down 은 유지.
    void beginInterval() noexcept;
    void applyDown(Key k, bool repeat, Timestamp t) noexcept;
    void applyUp(Key k, Timestamp t) noexcept;
    void setLocks(LockState locks) noexcept { m_locks = locks; }
    // 포커스 잃음 · 컨텍스트 차단: 눌린 키를 모두 뗀다 (released 가 켜진다 — 키가 눌린 채 고정되지 않는다).
    void releaseAll(Timestamp t) noexcept;
    // 소비 (컨텍스트): mask 에 있는 키를 "입력 없음" 으로 만든다 (down · pressed · released · repeated 모두 끈다)
    void clearKeys(const KeySet& mask) noexcept;
    void clear() noexcept { *this = KeyboardState{}; }

private:
    static constexpr usize index(Key k) noexcept { return static_cast<usize>(k); }
    void recomputeMods() noexcept;

    KeySet m_down;
    KeySet m_pressed;
    KeySet m_released;
    KeySet m_repeated;
    std::array<Timestamp, kKeyCount> m_pressTime{};
    std::array<u8, kKeyCount> m_pressMods{};
    u8 m_mods = 0;
    LockState m_locks;
};

} // namespace afferoryta
