#pragma once
// 플랫폼 키 코드 ↔ 물리 키 (Platform 모듈). 순수 표 — 모든 운영체제에서 컴파일되고 테스트된다 (플랫폼 헤더 없음).
//
// 물리 키 (Key) = 키보드 위의 자리 (US 배열 이름). 배열에 따른 문자는 KeyboardLayout · TextInput 이 맡는다.
//   Win32:  스캔 코드 (lParam 16..23 + 확장 비트 24, Raw Input MakeCode + RI_KEY_E0) — 가상 키는 일부 키 (한/영 · 한자 ·
//           Pause · NumLock) 와 스캔 코드가 없는 합성 입력에만 쓴다.
//   Linux:  evdev 코드 (KEY_*, libinput · evdev) / X11 · Wayland(xkb) keycode = evdev + 8.
//   macOS:  NSEvent.keyCode (kVK_*).
//   USB HID: Keyboard 사용 페이지 (0x07) 사용 번호 — SDL3 의 SDL_Scancode 와 같은 값 (SDL 어댑터가 쓴다).
// 출처: Sandbox platform/{windows,linux,macos}/*KeyMap (Afferoryta 로 옮기고 일본어 · 미디어 키를 더했다).

#include <afferoryta/keyboard/Key.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

namespace win32 {
inline constexpr u32 kVkProcessKey = 0xE5; // IME 가 처리 중인 키 (스캔 코드는 여전히 맞다)
// vk 는 0 이어도 된다. 스캔 코드가 0 이면 가상 키로 찾는다.
[[nodiscard]] Key keyFromScancode(u32 scancode, bool extended, u32 vk = 0) noexcept;
[[nodiscard]] Key keyFromVirtualKey(u32 vk) noexcept;
struct Scancode {
    u32 code = 0;
    bool extended = false;
};
[[nodiscard]] Scancode scancodeFromKey(Key key) noexcept;
} // namespace win32

namespace evdev {
inline constexpr u32 kXkbOffset = 8;
[[nodiscard]] Key keyFromCode(u32 evdevCode) noexcept;
[[nodiscard]] u32 codeFromKey(Key key) noexcept;
// X11 · Wayland keycode (evdev + 8)
[[nodiscard]] inline Key keyFromXkbKeycode(u32 keycode) noexcept {
    return keycode < kXkbOffset ? Key::Unknown : keyFromCode(keycode - kXkbOffset);
}
} // namespace evdev

namespace macos {
[[nodiscard]] Key keyFromKeyCode(u32 keyCode) noexcept;
[[nodiscard]] u32 keyCodeFromKey(Key key) noexcept; // 없으면 0xFFFF
} // namespace macos

namespace hid {
[[nodiscard]] Key keyFromUsage(u32 usage) noexcept;
[[nodiscard]] u32 usageFromKey(Key key) noexcept; // 없으면 0
} // namespace hid

} // namespace afferoryta
