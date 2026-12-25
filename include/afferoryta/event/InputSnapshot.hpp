#pragma once
// 입력 스냅샷 · 스냅샷 빌더 (Event 모듈).
//
// InputSnapshot = 한 구간 (렌더 프레임 하나 또는 고정 틱 하나) 의 모든 장치 상태. 고정 크기 값 타입 (~5 KiB, 힙 없음) —
// 이전 · 현재 스냅샷을 복사해 두고 비교할 수 있다. 텍스트는 들어 있지 않다 (TextInput 모듈 — 문자열은 크기가 정해지지 않는다).
//
// SnapshotBuilder:
//   b.beginInterval(index, start);      // 구간 값 (pressed · released · delta · wheel …) 을 지운다. down 은 유지
//   b.apply(e) …                        // sequence 순서대로 이벤트를 적용
//   b.endInterval(end);
//   const InputSnapshot& s = b.snapshot();
// 결정성: 같은 이벤트 열 → 같은 스냅샷 (시계를 읽지 않는다 — 시각은 이벤트 · 인자에서만).
// 중복 방지: 같은 sequence 이하의 이벤트는 다시 적용하지 않는다 (재전송 · 재생 중복). 짝 없는 Up · 중복 Down 은 무시.
// 포커스: FocusLost 가 오면 (마지막 포커스 창을 잃으면) 키 · 버튼 · 패드 (설정) · 터치 · 펜을 모두 뗀다.
//
// 스레드 안전: 값 타입 / 빌더는 한 스레드.

#include <array>

#include <afferoryta/event/InputEvent.hpp>
#include <afferoryta/keyboard/KeyboardState.hpp>
#include <afferoryta/mouse/Mouse.hpp>
#include <afferoryta/pen/Pen.hpp>
#include <afferoryta/touch/Touch.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct InputSnapshot {
    u64 index = 0;              // 프레임 번호 또는 틱 번호
    u64 version = 0;            // 단조 증가하는 스냅샷 게시 버전 (멀티스레드 리더 변경 감지용)
    Timestamp start = 0;        // 구간 시작 (포함하지 않음)
    Timestamp end = 0;          // 구간 끝 (포함)
    KeyboardState keyboard;
    MouseState mouse;
    std::array<GamepadState, kMaxGamepads> gamepads{};
    TouchState touch;
    PenState pen;
    WindowId focusWindow;       // 포커스를 가진 등록 창 (없으면 0)
    bool hasFocus = true;
    bool isTick = false;        // true = 고정 틱 스냅샷, false = 프레임 스냅샷
    u64 firstSequence = 0;      // 이 구간에 적용된 첫 이벤트 (없으면 0)
    u64 lastSequence = 0;       // 마지막으로 적용된 이벤트 (누적)
    u32 eventCount = 0;
    u32 textEventCount = 0;
    bool overflowed = false;    // 이 구간 전에 중요한 이벤트를 잃었다 (EventQueue) — 상태를 모두 떼었다

    [[nodiscard]] const GamepadState& gamepad(usize slot) const noexcept { return gamepads[slot < kMaxGamepads ? slot : 0]; }
    [[nodiscard]] Duration duration() const noexcept { return elapsed(start, end); }
};

struct SnapshotBuilderConfig {
    bool gamepadRequiresFocus = true; // 포커스가 없으면 패드 입력도 막는다 (다른 창을 쓰는 동안 게임이 움직이지 않게)
};

class SnapshotBuilder {
public:
    explicit SnapshotBuilder(SnapshotBuilderConfig config = {}) noexcept : m_config(config) {}

    void beginInterval(u64 index, Timestamp start) noexcept;
    // 적용했으면 true (중복 · 빈 이벤트는 false)
    bool apply(const InputEvent& e) noexcept;
    void endInterval(Timestamp end) noexcept { m_snapshot.end = end; }
    // 모든 입력을 뗀다 (포커스 잃음 · 큐 넘침 · 컨텍스트 전환)
    void releaseAll(Timestamp t) noexcept;
    void markOverflowed(Timestamp t) noexcept;
    void reset() noexcept { m_snapshot = InputSnapshot{}; }

    [[nodiscard]] const InputSnapshot& snapshot() const noexcept { return m_snapshot; }
    [[nodiscard]] InputSnapshot& mutableSnapshot() noexcept { return m_snapshot; }
    [[nodiscard]] const SnapshotBuilderConfig& config() const noexcept { return m_config; }

private:
    SnapshotBuilderConfig m_config;
    InputSnapshot m_snapshot;
};

} // namespace afferoryta
