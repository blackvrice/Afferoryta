#pragma once
// 바인딩 (Binding 모듈): 액션 하나에 연결되는 입력 조합 하나.
//
// 종류                  소스                            의미
//   Single              1                               키 · 버튼 · 축 · 스틱 하나 (+ 키보드 수정자)
//   Chord               2..6                            모두 눌림 (예: Q+E 동시). 마지막에 눌린 것이 가장자리를 만든다
//   Composite1D         2 (negative, positive)          예: Q/E → −1..1
//   Composite2D         4 (up, down, left, right)       예: WASD → (x = right−left, y = up−down), 대각선 길이 1 로 자름
//   Composite3D         6 (up, down, left, right, forward, backward)
//   Sequence            2..6                            순서대로 누름 (각 간격 ≤ sequenceTimeout) — 격투 게임 커맨드
//
// 키보드 수정자: modifiers + modifierMatch
//   Ignore (수정자 없는 바인딩의 기본) — Shift 를 누른 채 W 도 W. 게임 이동에 맞다.
//   Exact  (수정자 있는 바인딩의 기본) — "Ctrl+S" 는 Ctrl+Shift+S 에 켜지지 않는다. 단축키에 맞다. "NoMod+S" = 수정자 없을 때만.
//   AtLeast — 적어도 이 수정자.
// 텍스트 형식: "Space", "Ctrl+S", "NoMod+Delete", "Chord(Q, E)", "Composite2D(W, S, A, D)", "Composite1D(Q, E)",
//   "Sequence(Down, Right, J; 400ms)", "Pad.LeftStick | DeadZone(0.2) | Invert(y)" (| 뒤 = 바인딩 프로세서)
// 스레드 안전: 값 타입.

#include <array>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include <afferoryta/binding/InputSource.hpp>
#include <afferoryta/binding/Processor.hpp>
#include <afferoryta/core/Time.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

enum class BindingKind : u8 { Single = 0, Chord, Composite1D, Composite2D, Composite3D, Sequence };
enum class ModifierMatch : u8 { Ignore = 0, Exact, AtLeast };

struct Binding {
    static constexpr usize kMaxSources = 6;

    BindingKind kind = BindingKind::Single;
    u8 count = 0;
    Modifiers modifiers;
    ModifierMatch modifierMatch = ModifierMatch::Ignore;
    std::array<InputSource, kMaxSources> sources{};
    Duration sequenceTimeout = milliseconds(500);
    ProcessorStack processors;

    [[nodiscard]] static Binding single(InputSource s, Modifiers mods = {}) noexcept;
    [[nodiscard]] static Binding chord(std::initializer_list<InputSource> sources) noexcept;
    [[nodiscard]] static Binding composite1D(InputSource negative, InputSource positive) noexcept;
    [[nodiscard]] static Binding composite2D(InputSource up, InputSource down, InputSource left, InputSource right) noexcept;
    [[nodiscard]] static Binding composite3D(InputSource up, InputSource down, InputSource left, InputSource right,
                                             InputSource forward, InputSource backward) noexcept;
    [[nodiscard]] static Binding sequence(std::initializer_list<InputSource> sources, Duration timeout = milliseconds(500)) noexcept;

    Binding& withProcessor(const Processor& p) noexcept {
        (void)processors.add(p);
        return *this;
    }

    [[nodiscard]] InputSource source(usize i = 0) const noexcept { return i < count ? sources[i] : InputSource{}; }
    // 값 차원: Single = 소스 차원, Composite1D = 1, 2D = 2, 3D = 3, Chord · Sequence = 1
    [[nodiscard]] u8 dimension() const noexcept;
    [[nodiscard]] DeviceGroup group() const noexcept;
    [[nodiscard]] bool usesSource(InputSource s) const noexcept;

    // 같은 입력 (종류 · 소스 · 수정자) — 충돌 검사용 (프로세서 · 시간은 비교하지 않는다)
    [[nodiscard]] bool sameInput(const Binding& o) const noexcept;
    friend bool operator==(const Binding& a, const Binding& b) noexcept;
};

[[nodiscard]] std::string bindingName(const Binding& b);
[[nodiscard]] Result<Binding> parseBinding(std::string_view text);
// "Ctrl+Shift" 순서의 수정자 이름 (Ctrl, Shift, Alt, Super)
[[nodiscard]] std::string modifiersName(Modifiers m);

// 충돌: 서로 다른 액션이 같은 입력을 쓴다 (같은 컨텍스트 · 묶음 안에서만 의미가 있다 — 호출자가 고른 범위로 검사)
struct BindingConflict {
    std::string firstAction;
    std::string secondAction;
    Binding binding;
};

} // namespace afferoryta
