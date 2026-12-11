// 1. Basic Keyboard and Mouse — 창 하나, 키 · 마우스 상태를 폴링 (Windows: 실제 Win32 입력, 그 밖: 가상 장치로 흉내)
//   afferoryta_example_basic [--seconds N]
#include <cstdio>
#include <cstring>
#include <string>

#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/Platform.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

#include "common/ExampleWindow.hpp"

using namespace afferoryta;

int main(int argc, char** argv) {
    double seconds = 30.0;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--seconds") == 0) {
            seconds = std::atof(argv[i + 1]);
        }
    }
    InputSystem input;
#if defined(_WIN32)
    auto backend = std::make_unique<Win32Backend>();
    Win32Backend* win32 = backend.get();
    (void)input.setBackend(std::move(backend));
    example::ExampleWindow window(*win32, L"Afferoryta — Basic Keyboard and Mouse (Esc: quit, L: lock cursor)");
    const WindowId win = *window.registerWith(input);
    std::printf("backend: %s. Type, move the mouse, click. Esc quits, L toggles relative mouse mode.\n", std::string(input.backend()->name()).c_str());
    const Timestamp end = monotonicNow() + static_cast<Timestamp>(afferoryta::seconds(seconds));
    bool locked = false;
    while (window.open() && example::ExampleWindow::pump() && monotonicNow() < end) {
        input.update();
        const InputSnapshot& s = input.frame();
        for (usize k = 1; k < kKeyCount; ++k) {
            const Key key = static_cast<Key>(k);
            if (s.keyboard.pressed(key)) {
                std::printf("pressed  %-12s mods=%s\n", std::string(keyName(key)).c_str(), modifiersName(s.keyboard.pressModifiers(key)).c_str());
            }
            if (s.keyboard.released(key)) {
                std::printf("released %-12s held %.0f ms\n", std::string(keyName(key)).c_str(), toMilliseconds(s.keyboard.heldFor(key, s.end)));
            }
        }
        for (usize b = 0; b < kMouseButtonCount; ++b) {
            if (s.mouse.pressed(static_cast<MouseButton>(b))) {
                std::printf("mouse %s at (%.0f, %.0f) clicks=%u\n", std::string(mouseButtonName(static_cast<MouseButton>(b))).c_str(), s.mouse.position.x,
                            s.mouse.position.y, s.mouse.clicks(static_cast<MouseButton>(b)));
            }
        }
        if (s.mouse.wheel.y != 0.f || s.mouse.wheel.x != 0.f) {
            std::printf("wheel (%.2f, %.2f)\n", s.mouse.wheel.x, s.mouse.wheel.y);
        }
        if (locked && (s.mouse.rawDelta.x != 0.f || s.mouse.rawDelta.y != 0.f)) {
            std::printf("raw delta (%.0f, %.0f)\n", s.mouse.rawDelta.x, s.mouse.rawDelta.y);
        }
        if (s.keyboard.pressed(Key::L)) {
            locked = !locked;
            (void)input.setCursorMode(win, locked ? CursorMode::Locked : CursorMode::Normal);
        }
        if (s.keyboard.pressed(Key::Escape)) {
            break;
        }
        Sleep(1);
    }
#else
    (void)seconds;
    std::printf("No native backend on this OS in Afferoryta 0.1.0 — simulating with virtual devices.\n");
    VirtualKeyboard kb(input);
    VirtualMouse mouse(input);
    kb.chord(Modifiers{Modifiers::kCtrl}, Key::S);
    mouse.moveTo({120, 80});
    mouse.click(MouseButton::Left, 0, 2);
    input.update();
    std::printf("Ctrl+S pressed: %d, double click: %d\n", input.frame().keyboard.pressed(Key::S), input.frame().mouse.doubleClicked(MouseButton::Left));
#endif
    return 0;
}
