#pragma once
// 물리 키 · 수정자 (Keyboard 모듈).
//
// Key 는 **물리 키 위치** 다 (USB HID usage · SDL scancode 와 같은 생각). 이름은 미국 QWERTY 배열의 글자를 빌린다:
// 프랑스어 AZERTY 에서 'A' 자리를 눌러도 Key::Q 다 → 게임 바인딩이 자판 배열과 무관하다.
// 자판 배열에 따른 글자 (논리 키) 는 KeyboardLayout · 이벤트의 logical 필드, 텍스트는 TextInput 모듈이 맡는다.
//
// 출처: Sandbox platform/common/Key.hpp 의 열거를 그대로 옮기고 (값 호환 — 마이그레이션) 뒤에 국제 · 미디어 키를 더했다.
// ★ 값은 기록 파일 · 프로파일 · C ABI 에 실린다 — 바꾸지 않고 Count 앞에 추가만 한다.

#include <optional>
#include <string_view>

#include <afferoryta/core/Types.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

// clang-format off
enum class Key : u16 {
    Unknown = 0,
    A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Digit0, Digit1, Digit2, Digit3, Digit4, Digit5, Digit6, Digit7, Digit8, Digit9,
    Enter, Escape, Backspace, Tab, Space, Minus, Equal, LeftBracket, RightBracket, Backslash, Semicolon, Apostrophe,
    Grave, Comma, Period, Slash, CapsLock, NonUsBackslash,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12, F13, F14, F15, F16, F17, F18, F19, F20, F21, F22, F23, F24,
    PrintScreen, ScrollLock, Pause, Insert, Home, PageUp, Delete, End, PageDown,
    Right, Left, Down, Up,
    NumLock, KpDivide, KpMultiply, KpSubtract, KpAdd, KpEnter, Kp1, Kp2, Kp3, Kp4, Kp5, Kp6, Kp7, Kp8, Kp9, Kp0,
    KpDecimal, KpEqual,
    LeftCtrl, LeftShift, LeftAlt, LeftSuper, RightCtrl, RightShift, RightAlt, RightSuper, Menu,
    // 언어 키: Lang1 = 한/영, Lang2 = 한자 (HID LANG1/LANG2) — Sandbox 와 같은 값
    Lang1, Lang2,
    // --- Afferoryta 0.1 에서 추가 ---
    Lang3, Lang4, Lang5,          // 가타카나 · 히라가나 · 반각/전각 (HID LANG3~5)
    IntlRo, IntlYen,              // 일본어 배열 ろ · ¥
    Convert, NonConvert, KanaMode, // 変換 · 無変換 · カナ
    KpComma,
    VolumeMute, VolumeUp, VolumeDown,
    MediaPlayPause, MediaStop, MediaNext, MediaPrevious,
    BrowserBack, BrowserForward,
    Count
};
// clang-format on

inline constexpr usize kKeyCount = static_cast<usize>(Key::Count);

// "W", "Digit1", "LeftCtrl", "Kp0", "Lang1" … 프로파일 · UI 가 쓰는 안정 이름. Unknown → "Unknown".
[[nodiscard]] std::string_view keyName(Key key) noexcept;
// 대소문자 구분. 없으면 nullopt ("Unknown" 도 nullopt — 바인딩할 수 없다).
[[nodiscard]] std::optional<Key> keyFromName(std::string_view name) noexcept;

// 수정자 비트 집합. 좌우를 구분하지 않는다 (바인딩 · 단축키용). 좌우 구분은 Key (LeftShift · RightShift) 로.
struct Modifiers {
    static constexpr u8 kShift = 1u << 0;
    static constexpr u8 kCtrl = 1u << 1;
    static constexpr u8 kAlt = 1u << 2;
    static constexpr u8 kSuper = 1u << 3;
    static constexpr u8 kMask = 0x0F;

    u8 bits = 0;

    [[nodiscard]] constexpr bool shift() const noexcept { return (bits & kShift) != 0; }
    [[nodiscard]] constexpr bool ctrl() const noexcept { return (bits & kCtrl) != 0; }
    [[nodiscard]] constexpr bool alt() const noexcept { return (bits & kAlt) != 0; }
    [[nodiscard]] constexpr bool super() const noexcept { return (bits & kSuper) != 0; }
    [[nodiscard]] constexpr bool none() const noexcept { return bits == 0; }
    [[nodiscard]] constexpr bool contains(Modifiers o) const noexcept { return (bits & o.bits) == o.bits; }

    friend constexpr bool operator==(Modifiers, Modifiers) noexcept = default;
    friend constexpr Modifiers operator|(Modifiers a, Modifiers b) noexcept { return Modifiers{static_cast<u8>(a.bits | b.bits)}; }
};

inline constexpr Modifiers kModShift{Modifiers::kShift};
inline constexpr Modifiers kModCtrl{Modifiers::kCtrl};
inline constexpr Modifiers kModAlt{Modifiers::kAlt};
inline constexpr Modifiers kModSuper{Modifiers::kSuper};

// 잠금 키 상태 (토글)
struct LockState {
    static constexpr u8 kCapsLock = 1u << 0;
    static constexpr u8 kNumLock = 1u << 1;
    static constexpr u8 kScrollLock = 1u << 2;
    u8 bits = 0;
    [[nodiscard]] constexpr bool capsLock() const noexcept { return (bits & kCapsLock) != 0; }
    [[nodiscard]] constexpr bool numLock() const noexcept { return (bits & kNumLock) != 0; }
    [[nodiscard]] constexpr bool scrollLock() const noexcept { return (bits & kScrollLock) != 0; }
    friend constexpr bool operator==(LockState, LockState) noexcept = default;
};

// 수정자 키 자신이 만드는 비트 (LeftShift → kShift). 수정자가 아니면 0.
[[nodiscard]] constexpr u8 modifierBitOf(Key key) noexcept {
    switch (key) {
    case Key::LeftShift:
    case Key::RightShift:
        return Modifiers::kShift;
    case Key::LeftCtrl:
    case Key::RightCtrl:
        return Modifiers::kCtrl;
    case Key::LeftAlt:
    case Key::RightAlt:
        return Modifiers::kAlt;
    case Key::LeftSuper:
    case Key::RightSuper:
        return Modifiers::kSuper;
    default:
        return 0;
    }
}

[[nodiscard]] constexpr bool isModifierKey(Key key) noexcept { return modifierBitOf(key) != 0; }

} // namespace afferoryta
