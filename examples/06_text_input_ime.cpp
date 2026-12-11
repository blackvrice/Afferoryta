// 6. Text Input and IME — 텍스트 입력 (게임 입력과 분리) · IME 조합 표시 (한글 · 일본어 · 중국어). Windows: IMM32
//   창에 포커스를 두고 한/영 전환 후 입력. 조합 문자열과 확정 문자열이 콘솔에 나온다. Esc 로 종료.
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "common/ExampleWindow.hpp"

#include <afferoryta/virtual_device/VirtualDevice.hpp>

using namespace afferoryta;

namespace {
class PrintingBuffer final : public TextInputClient {
public:
    void insertText(std::string_view s) override { m_buf.insertText(s); show("insert"); }
    void setComposition(const CompositionState& c) override { m_buf.setComposition(c); show("compose"); }
    void commit(std::string_view s) override { m_buf.commit(s); show("commit"); }
    void cancelComposition() override { m_buf.cancelComposition(); show("cancel"); }
    SimpleTextBuffer m_buf;

private:
    void show(const char* what) {
        std::printf("%-8s text=\"%s\" preedit=\"%s\"\n", what, m_buf.text().c_str(), m_buf.preedit().c_str());
    }
};
} // namespace

int main(int argc, char** argv) {
#if defined(_WIN32)
    SetConsoleOutputCP(CP_UTF8);
    double secs = 60.0;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--seconds") == 0) {
            secs = std::atof(argv[i + 1]);
        }
    }
    InputSystem input;
    auto backend = std::make_unique<Win32Backend>();
    Win32Backend* win32 = backend.get();
    (void)input.setBackend(std::move(backend));
    example::ExampleWindow window(*win32, L"Afferoryta — Text Input / IME (type here, Esc quits)");
    const WindowId win = *window.registerWith(input);
    PrintingBuffer buffer;
    (void)input.startTextInput(win, &buffer);
    (void)input.setTextInputRect({40, 40, 2, 24}); // 후보 창 위치 (캐럿)
    const Timestamp end = monotonicNow() + static_cast<Timestamp>(seconds(secs));
    while (window.open() && example::ExampleWindow::pump() && monotonicNow() < end) {
        input.update();
        for (const InputEvent& e : input.frameEvents()) {
            if (e.type == EventType::KeyDown && e.payload.key.key == Key::Backspace && input.text().shouldEditorHandleKey(e)) {
                buffer.m_buf.backspace();
                std::printf("backspace text=\"%s\"\n", buffer.m_buf.text().c_str());
            }
        }
        if (input.frame().keyboard.pressed(Key::Escape)) { // Escape 는 텍스트 입력 중에도 통과 (InputSystemConfig::textInputPassKeys)
            break;
        }
        Sleep(5);
    }
    input.stopTextInput();
#else
    (void)argc;
    (void)argv;
    // 네이티브 IME 백엔드가 없는 OS: 같은 경로를 가상 키보드로 보여 준다
    InputSystem input;
    PrintingBuffer buffer;
    const WindowId win = *input.registerWindow({});
    (void)input.startTextInput(win, &buffer);
    VirtualKeyboard kb(input);
    kb.compositionStart();
    kb.compositionUpdate("ㅎ");
    kb.compositionUpdate("하");
    kb.compositionUpdate("한");
    kb.compositionCommit("한");
    input.update();
#endif
    return 0;
}
