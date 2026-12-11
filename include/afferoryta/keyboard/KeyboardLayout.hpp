#pragma once
// 자판 배열 · 논리 키 (Keyboard 모듈).
//
// 물리 Key (위치) 와 논리 키 (그 위치에 인쇄된 글자) 를 구분한다:
//   - 게임 바인딩은 물리 Key 를 쓴다 (WASD 는 AZERTY 에서도 같은 자리).
//   - 단축키 표시 · "Ctrl+Z 는 Z 글자" 같은 논리 단축키는 KeyboardLayout 으로 글자를 얻는다.
//   - 텍스트 입력은 KeyboardLayout 을 쓰지 않는다 (TextInput 모듈 — IME · 데드 키 · 조합은 운영체제가 처리).
//
// 백엔드가 운영체제 배열을 제공하면 (Capability::KeyboardLayout — Windows: ToUnicodeEx) 그것을, 없으면 UsQwertyLayout.
// 스레드 안전: 구현마다 다르다. UsQwertyLayout 은 불변 — 어느 스레드에서나.

#include <string>
#include <string_view>

#include <afferoryta/keyboard/Key.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

class KeyboardLayout {
public:
    virtual ~KeyboardLayout() = default;
    // 키가 만드는 글자 (수정자 Shift 반영). 글자가 없는 키 (F1, 화살표, 수정자) 는 0.
    [[nodiscard]] virtual char32_t character(Key key, Modifiers mods) const noexcept = 0;
    // 배열 식별 ("en-US", "fr-FR", "ko-KR" 또는 운영체제 이름)
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
};

// 미국 QWERTY (운영체제 배열이 없을 때 · 테스트)
class UsQwertyLayout final : public KeyboardLayout {
public:
    [[nodiscard]] char32_t character(Key key, Modifiers mods) const noexcept override;
    [[nodiscard]] std::string_view name() const noexcept override { return "en-US"; }
};

// UI 에 보일 키 이름: 글자가 있는 키는 그 글자 (대문자), 없으면 keyName ("Space", "F1", "LeftCtrl" …)
[[nodiscard]] std::string keyDisplayName(Key key, const KeyboardLayout& layout);

} // namespace afferoryta
