#pragma once
// 텍스트 입력 · IME (TextInput 모듈). 게임 입력 (Key) 과 별개의 시스템이다.
//
//   키 이벤트 (KeyDown/KeyUp)      물리 키. 게임 · 단축키 · 편집 명령 (Backspace · Enter · 화살표) 용.
//   텍스트 이벤트 (TextInput)      확정된 문자 (UTF-8). 문자 삽입용. 제어 문자는 오지 않는다.
//   조합 이벤트 (Composition*)     IME 조합 중인 문자열 (preedit) — 한글 · 일본어 · 중국어.
//
// 텍스트 클라이언트 계약 (TextInputClient — Genesyra TextBox · CodeEditor 등이 구현한다):
//   1. setComposition(s)  조합 표시를 s 로 **바꾼다** (누적하지 않는다 — 매번 전체 문자열이 온다).
//   2. commit(text)       조합 표시를 지우고 text 를 **한 번** 넣는다.
//   3. cancelComposition() 조합 표시를 지운다 (아무것도 넣지 않는다).
//   4. insertText(text)   조합과 무관한 확정 문자.
//   5. 조합 중 (composing() == true) 에 온 KeyDown 중 kFlagImeProcessed 가 붙은 것은 IME 가 쓴 키다 — Backspace 를
//      편집 명령으로 처리하면 안 된다 (IME 가 조합 문자를 지운다). TextInputAssembler::shouldEditorHandleKey 가 판정한다.
// 이 규칙으로 한글 조합의 세 가지 오류를 막는다: 글자 중복 (조합 표시 + 확정이 둘 다 남음), 확정 시 유실 (조합 종료에
// 확정 문자열이 안 옴), Backspace 이중 처리 (IME 와 편집기가 둘 다 지움). tests/unit/test_text_input.cpp, test_ime_hangul.cpp.
//
// 스레드 안전: 없음 (갱신 스레드).

#include <string>
#include <string_view>

#include <afferoryta/core/Geometry.hpp>
#include <afferoryta/event/InputEvent.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct CompositionState {
    std::string text;      // 조합 중인 문자열 (UTF-8)
    i32 cursor = -1;       // 조합 문자열 안 커서 (코드 포인트). −1 = 끝
    u16 targetStart = 0;   // 변환 대상 절 (코드 포인트)
    u16 targetLength = 0;
    bool active = false;
};

struct TextSelectionRange {
    usize start = 0; // UTF-8 바이트 오프셋
    usize end = 0;   // start == end 이면 선택 없음 (캐럿 위치)
    [[nodiscard]] constexpr bool empty() const noexcept { return start == end; }
};

// 클립보드 연동 인터페이스 (Interforyta · 데스크톱 애플리케이션이 구현해 연결)
class ClipboardProvider {
public:
    virtual ~ClipboardProvider() = default;
    [[nodiscard]] virtual Result<std::string> getText() const = 0;
    virtual Status setText(std::string_view utf8) = 0;
    [[nodiscard]] virtual bool hasText() const noexcept { return false; }
};

class TextInputClient {
public:
    virtual ~TextInputClient() = default;
    virtual void insertText(std::string_view utf8) = 0;
    virtual void setComposition(const CompositionState& state) = 0;
    virtual void commit(std::string_view utf8) = 0;
    virtual void cancelComposition() = 0;
    // IME 후보 창을 둘 캐럿 사각형 (창 논리 좌표). 모르면 빈 사각형.
    [[nodiscard]] virtual Rect caretRect() const { return {}; }
    // 현재 텍스트 선택 범위 (UTF-8 바이트 오프셋). 기본은 빈 범위.
    [[nodiscard]] virtual TextSelectionRange selectionRange() const { return {}; }
};

// 텍스트 · 조합 이벤트 → 클라이언트 호출. 조각 (kFlagTextMore) 을 합친다. 이 갱신의 확정 문자열을 모은다.
class TextInputAssembler {
public:
    TextInputAssembler();

    void setClient(TextInputClient* client) noexcept { m_client = client; }
    [[nodiscard]] TextInputClient* client() const noexcept { return m_client; }

    // 텍스트 · 조합 이벤트면 처리하고 true
    bool apply(const InputEvent& e);
    // 이 갱신 (프레임) 에 확정된 문자열 (insertText + commit). beginFrame 이 지운다.
    [[nodiscard]] std::string_view frameText() const noexcept { return m_frameText; }
    void beginFrame() noexcept { m_frameText.clear(); }

    [[nodiscard]] bool composing() const noexcept { return m_composition.active; }
    [[nodiscard]] const CompositionState& composition() const noexcept { return m_composition; }
    // 텍스트 입력이 꺼질 때 (포커스 잃음 · stop): 조합이 남아 있으면 취소한다 (백엔드가 먼저 확정을 보냈으면 남지 않는다)
    void reset();

    // 편집기가 이 키를 편집 명령 (Backspace · Delete · Enter · 화살표) 으로 처리해도 되나
    [[nodiscard]] bool shouldEditorHandleKey(const InputEvent& keyEvent) const noexcept;

private:
    TextInputClient* m_client = nullptr;
    CompositionState m_composition;
    std::string m_pending; // 조각 누적
    EventType m_pendingType = EventType::None;
    std::string m_frameText;
};

// 참조 구현 텍스트 버퍼 (예제 · 테스트 · 통합 검증). UTF-8 내용 + 캐럿 (바이트) + 조합 표시.
class SimpleTextBuffer final : public TextInputClient {
public:
    void insertText(std::string_view utf8) override;
    void setComposition(const CompositionState& state) override;
    void commit(std::string_view utf8) override;
    void cancelComposition() override;
    [[nodiscard]] Rect caretRect() const override { return m_caretRect; }

    // 편집 명령
    void backspace();       // 캐럿 앞 코드 포인트 하나 (조합 중이면 아무것도 안 한다)
    void moveLeft();
    void moveRight();
    void setCaretRect(Rect r) noexcept { m_caretRect = r; }

    [[nodiscard]] const std::string& text() const noexcept { return m_text; }        // 확정 내용
    [[nodiscard]] const std::string& preedit() const noexcept { return m_preedit; }  // 조합 표시
    [[nodiscard]] std::string displayText() const;  // 확정 내용에 조합 표시를 캐럿 자리에 끼운 것
    [[nodiscard]] usize caret() const noexcept { return m_caret; }

private:
    std::string m_text;
    std::string m_preedit;
    usize m_caret = 0;
    Rect m_caretRect;
};

namespace text {
// UTF-16 (Win32 · macOS NSString) ↔ UTF-8. 잘못된 입력은 U+FFFD.
[[nodiscard]] std::string fromUtf16(std::u16string_view s);
[[nodiscard]] std::u16string toUtf16(std::string_view s);
[[nodiscard]] usize codepointCount(std::string_view s) noexcept;
// 코드 포인트 인덱스 → 바이트 오프셋 (넘으면 size)
[[nodiscard]] usize byteOffsetOfCodepoint(std::string_view s, usize codepointIndex) noexcept;
// UTF-16 코드 유닛 인덱스 → 코드 포인트 인덱스 (IME 커서 위치 변환)
[[nodiscard]] usize codepointIndexFromUtf16(std::u16string_view s, usize utf16Index) noexcept;
// 제어 문자 (C0 · DEL · C1) 를 뺀다 — TextInput 이벤트는 제어 문자를 싣지 않는다
[[nodiscard]] std::string stripControl(std::string_view s);
} // namespace text

} // namespace afferoryta
