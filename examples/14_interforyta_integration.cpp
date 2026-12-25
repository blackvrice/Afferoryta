// 예제 14: Interforyta (GUI 프레임워크) 연동 어댑터 패턴.
//
// 핵심 패턴:
//   - TextBox 가 포커스를 얻으면 ContextPreset::TextEditing + InputSystem::startTextInput() 활성화
//   - IME 조합 중 게임 이동 입력 (WASD) 자동 차단
//   - ModalDialog 컨텍스트 활성화 시 하위 게임/UI 입력 자동 차단
//   - ClipboardProvider 인터페이스를 통한 클립보드 연동
#include <cstdio>
#include <memory>
#include <string>

#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/HeadlessBackend.hpp>
#include <afferoryta/text_input/TextInput.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

using namespace afferoryta;

namespace {

class MemoryClipboard final : public ClipboardProvider {
public:
    Result<std::string> getText() const override { return m_text; }
    Status setText(std::string_view utf8) override {
        m_text.assign(utf8);
        return {};
    }
    bool hasText() const noexcept override { return !m_text.empty(); }

private:
    std::string m_text;
};

} // namespace

int main() {
    ManualClock clock;
    InputSystem input;
    input.setClock([](void* u) noexcept { return static_cast<ManualClock*>(u)->now(); }, &clock);
    (void)input.setBackend(std::make_unique<HeadlessBackend>());
    const WindowId win = *input.registerWindow({.name = "InterforytaMain"});

    // 1) Gameplay 컨텍스트 (우선순위 0)
    ActionMap gameMap("Gameplay");
    const ActionId move = gameMap.addAction("Move", ActionType::Axis2D).bindComposite(Key::W, Key::S, Key::A, Key::D);
    const ContextId gameCtx = input.contexts().create(makeContextConfig(ContextPreset::Gameplay, win), std::move(gameMap));
    input.contexts().push(gameCtx);

    // 2) Interforyta TextEditing 컨텍스트 (우선순위 70, 키보드 차단)
    const ContextId textCtx = input.contexts().create(makeContextConfig(ContextPreset::TextEditing, win));

    // 3) TextBox 클라이언트 + 클립보드
    SimpleTextBuffer textBox;
    MemoryClipboard clipboard;
    (void)clipboard.setText("Interforyta");

    VirtualKeyboard kb(input);
    kb.setWindow(win);
    input.post(makeFocus(true, win, clock.advance(milliseconds(1))));

    // 텍스트 편집 시작: 한글 조합 입력 중 W 키를 눌러도 게임 캐릭터가 움직이면 안 된다
    input.contexts().push(textCtx);
    (void)input.startTextInput(win, &textBox);
    (void)input.setTextInputRect({100.f, 200.f, 2.f, 18.f});

    kb.press(Key::W, clock.advance(milliseconds(1)));
    input.postText(EventType::CompositionUpdate, "\xED\x95\x9C", win, clock.advance(milliseconds(1))); // "한"
    input.postText(EventType::CompositionCommit, "\xED\x95\x9C\xEA\xB8\x80", win, clock.advance(milliseconds(1))); // "한글"
    input.update(clock.advance(milliseconds(16)));

    const Vec2 blockedMove = input.contexts().state(gameCtx).axis2D(move);
    if (blockedMove.y != 0.f || textBox.text() != "\xED\x95\x9C\xEA\xB8\x80") {
        std::puts("Interforyta IME/text isolation failed");
        return 1;
    }

    // 텍스트 편집 종료 후에는 다시 게임 이동 입력이 동작한다
    input.stopTextInput();
    input.contexts().pop(textCtx);
    kb.release(Key::W, clock.advance(milliseconds(1)));
    input.update(clock.advance(milliseconds(16)));

    kb.press(Key::W, clock.advance(milliseconds(1)));
    input.update(clock.advance(milliseconds(16)));
    const Vec2 activeMove = input.contexts().state(gameCtx).axis2D(move);
    std::printf("Interforyta bridge OK: text=\"%s\" clipboard=\"%s\" moveAfterText=(%.1f,%.1f)\n", textBox.text().c_str(),
                clipboard.getText()->c_str(), static_cast<double>(activeMove.x), static_cast<double>(activeMove.y));
    return activeMove.y > 0.5f ? 0 : 1;
}
