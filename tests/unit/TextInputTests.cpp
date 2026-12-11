// TextInput · IME: 게임 입력과 분리, 한글 조합 (중복 · 유실 · Backspace), 일본어 절, UTF-16 변환
//
// 여기 시퀀스는 Win32Backend 가 Windows IME (Microsoft 한국어 IME, IMM32) 에서 만드는 이벤트 순서를 그대로 옮긴 것이다:
//   WM_IME_STARTCOMPOSITION → CompositionStart
//   WM_IME_COMPOSITION (GCS_COMPSTR) → CompositionUpdate (조합 문자열 전체)
//   WM_IME_COMPOSITION (GCS_RESULTSTR) → CompositionCommit — 같은 메시지에 다음 글자의 COMPSTR 이 있으면 바로 Start/Update
//   WM_IME_ENDCOMPOSITION (확정 없이) → CompositionCancel
// 실제 IME 와의 통합 검증은 docs/MANUAL_VERIFICATION.md (수동 절차) 에 있다.
#include <doctest/doctest.h>

#include <afferoryta/virtual_device/VirtualDevice.hpp>

#include "../support/TestInput.hpp"

using namespace afferoryta;

namespace {
struct ImeFixture {
    test::TestInput t;
    SimpleTextBuffer buffer;
    WindowId win;
    std::unique_ptr<VirtualKeyboard> kb;
    ImeFixture() {
        win = *t.input.registerWindow({});
        t.post(makeFocus(true, win, 0));
        REQUIRE(t.input.startTextInput(win, &buffer));
        kb = std::make_unique<VirtualKeyboard>(t.input);
        kb->setWindow(win);
    }
    void imeKey(Key k) { // IME 가 처리한 키 (VK_PROCESSKEY)
        InputEvent e = makeKeyEvent(true, k, 0, {}, false, win);
        e.flags |= kFlagImeProcessed;
        t.post(e);
        InputEvent u = makeKeyEvent(false, k, 0, {}, false, win);
        u.flags |= kFlagImeProcessed;
        t.post(u);
    }
};
} // namespace

TEST_CASE("IME (Korean): 한글 typed syllable by syllable — no duplication, no loss") {
    ImeFixture f;
    // ㅎ → 하 → 한 → (ㄱ 입력: "한" 확정 + "ㄱ" 새 조합) → 그 → 글 → (Space: "글" 확정)
    f.kb->compositionStart();
    f.kb->compositionUpdate("ㅎ");
    f.kb->compositionUpdate("하");
    f.kb->compositionUpdate("한");
    f.t.frame();
    CHECK(f.buffer.text().empty());
    CHECK(f.buffer.preedit() == "한");
    CHECK(f.buffer.displayText() == "한");
    CHECK(f.t.input.text().composing());

    f.kb->compositionCommit("한");
    f.kb->compositionStart();
    f.kb->compositionUpdate("ㄱ");
    f.kb->compositionUpdate("그");
    f.kb->compositionUpdate("글");
    f.t.frame();
    CHECK(f.buffer.text() == "한");
    CHECK(f.buffer.preedit() == "글");
    CHECK(f.buffer.displayText() == "한글");

    f.kb->compositionCommit("글");
    f.kb->typeText(" ");
    f.t.frame();
    CHECK(f.buffer.text() == "한글 "); // 정확히 한 번씩
    CHECK(f.buffer.preedit().empty());
    CHECK_FALSE(f.t.input.text().composing());
}

TEST_CASE("IME (Korean): commit at the end of composition is not lost (focus change / mode switch)") {
    ImeFixture f;
    f.kb->compositionStart();
    f.kb->compositionUpdate("가");
    f.t.frame();
    // 백엔드: WM_KILLFOCUS 전에 CPS_COMPLETE → 확정 문자열이 먼저 온다, 그 다음 포커스 잃음
    f.kb->compositionCommit("가");
    f.t.post(makeFocus(false, f.win, 0));
    f.t.frame();
    CHECK(f.buffer.text() == "가");
    CHECK(f.buffer.preedit().empty());
}

TEST_CASE("IME (Korean): focus loss with no commit cancels the preedit (no ghost text)") {
    ImeFixture f;
    f.kb->compositionStart();
    f.kb->compositionUpdate("나");
    f.t.frame();
    f.t.post(makeFocus(false, f.win, 0));
    f.t.frame();
    CHECK(f.buffer.text().empty());
    CHECK(f.buffer.preedit().empty());
    CHECK_FALSE(f.t.input.text().composing());
}

TEST_CASE("IME (Korean): Backspace inside composition edits the syllable, not the committed text") {
    ImeFixture f;
    f.kb->typeText("가");
    f.kb->compositionStart();
    f.kb->compositionUpdate("ㄴ");
    f.kb->compositionUpdate("나");
    f.kb->compositionUpdate("낙");
    f.t.frame();
    REQUIRE(f.buffer.displayText() == "가낙");

    // Backspace: IME 가 처리 (VK_PROCESSKEY) → 조합만 "나" 로. 편집기는 이 키를 처리하면 안 된다
    f.imeKey(Key::Backspace);
    f.kb->compositionUpdate("나");
    bool editorWouldHandle = true;
    Subscription sub = f.t.input.events().subscribe(EventFilter::types({EventType::KeyDown}), [&](const InputEvent& e) {
        editorWouldHandle = f.t.input.text().shouldEditorHandleKey(e);
        return EventReply::passed();
    });
    f.t.frame();
    CHECK_FALSE(editorWouldHandle);
    CHECK(f.buffer.text() == "가");
    CHECK(f.buffer.preedit() == "나");

    // Backspace ×2: "ㄴ" → 조합 비움 (IME 는 빈 조합 + ENDCOMPOSITION = 취소)
    f.imeKey(Key::Backspace);
    f.kb->compositionUpdate("ㄴ");
    f.imeKey(Key::Backspace);
    f.kb->compositionCancel();
    f.t.frame();
    CHECK(f.buffer.text() == "가"); // 확정 글자는 지워지지 않았다
    CHECK(f.buffer.preedit().empty());

    // 조합이 없을 때 Backspace 는 편집기가 처리 (IME 플래그 없음)
    f.kb->tap(Key::Backspace);
    f.t.frame();
    CHECK(editorWouldHandle);
    f.buffer.backspace();
    CHECK(f.buffer.text().empty());
}

TEST_CASE("IME: commit without CompositionStart and long commits split across events") {
    ImeFixture f;
    f.kb->compositionCommit("대한민국 만세 — 한국어 입력 테스트"); // > 25 바이트: 여러 이벤트로 나뉜다
    f.t.frame();
    CHECK(f.buffer.text() == "대한민국 만세 — 한국어 입력 테스트");
}

TEST_CASE("IME (Japanese/Chinese): conversion clause and cursor are delivered") {
    ImeFixture f;
    f.kb->compositionStart();
    f.t.input.postText(EventType::CompositionUpdate, "にほんご", f.win, 0, 2, 0, 3);
    f.t.frame();
    const CompositionState& c = f.t.input.text().composition();
    CHECK(c.text == "にほんご");
    CHECK(c.cursor == 2);
    CHECK(c.targetStart == 0);
    CHECK(c.targetLength == 3);
    f.kb->compositionCommit("日本語");
    f.kb->compositionStart();
    f.kb->compositionUpdate("中文");
    f.kb->compositionCommit("中文");
    f.t.frame();
    CHECK(f.buffer.text() == "日本語中文");
}

TEST_CASE("Text input is separate from game input: keys are blocked from the game while typing") {
    test::TestInput t;
    auto win = *t.input.registerWindow({});
    t.post(makeFocus(true, win, 0));
    SimpleTextBuffer buf;
    REQUIRE(t.input.startTextInput(win, &buf));
    t.key(Key::W, true);
    t.input.postText(EventType::TextInput, "w", win);
    t.key(Key::Escape, true); // 통과 키 (기본: Escape)
    t.frame();
    CHECK_FALSE(t.input.frame().keyboard.down(Key::W)); // 캐릭터가 움직이지 않는다
    CHECK(t.input.frame().keyboard.down(Key::Escape));
    CHECK(t.input.frameText() == "w");
    CHECK(buf.text() == "w");

    t.key(Key::W, false);
    t.key(Key::Escape, false);
    t.input.stopTextInput();
    t.key(Key::W, true);
    t.input.postText(EventType::TextInput, "w", win); // 텍스트 입력이 꺼지면 무시
    t.frame();
    CHECK(t.input.frame().keyboard.down(Key::W));
    CHECK(buf.text() == "w");
}

TEST_CASE("Control characters are stripped from text input") {
    ImeFixture f;
    f.t.input.postText(EventType::TextInput, "a\b\x7f" "b\r", f.win);
    f.t.frame();
    CHECK(f.buffer.text() == "ab");
}

TEST_CASE("UTF-16 platform conversion") {
    const std::u16string u16 = u"한글😀";
    const std::string u8 = text::fromUtf16(u16);
    CHECK(u8 == "한글😀");
    CHECK(text::toUtf16(u8) == u16);
    CHECK(text::codepointCount(u8) == 3);
    CHECK(text::codepointIndexFromUtf16(u16, 4) == 3); // 서로게이트 쌍 = 코드 포인트 하나
    CHECK(text::byteOffsetOfCodepoint(u8, 2) == 6);
    // 짝 없는 서로게이트 → U+FFFD (유실 · 깨짐 없이)
    const std::u16string bad{char16_t(0xD800), u'a'};
    CHECK(text::fromUtf16(bad) == "\xEF\xBF\xBD" "a");
}
