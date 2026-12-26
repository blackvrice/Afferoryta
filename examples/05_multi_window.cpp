// 5. Multi-Window Input — 창 두 개. 이벤트는 창 ID 를 갖고, 컨텍스트는 포커스 창에 묶인다 (Windows 전용 — 그 밖은 안내만)
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "common/ExampleWindow.hpp"

#if defined(_WIN32)
using namespace afferoryta;
#endif

int main(int argc, char** argv) {
#if defined(_WIN32)
    double secs = 30.0;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--seconds") == 0) {
            secs = std::atof(argv[i + 1]);
        }
    }
    InputSystem input;
    auto backend = std::make_unique<Win32Backend>();
    Win32Backend* win32 = backend.get();
    (void)input.setBackend(std::move(backend));
    example::ExampleWindow editor(*win32, L"Editor (Ctrl+S = Save)", 80, 80);
    example::ExampleWindow viewport(*win32, L"Viewport (WASD = Move)", 900, 80);
    const WindowId ew = *editor.registerWith(input);
    const WindowId vw = *viewport.registerWith(input);

    ActionMap editorMap("Editor");
    const ActionId save = editorMap.addAction("Save", ActionType::Digital).bind(Key::S, Modifiers{Modifiers::kCtrl}).trigger(TriggerSpec::press());
    ActionMap viewMap("Viewport");
    const ActionId move = viewMap.addAction("Move", ActionType::Axis2D).bindComposite(Key::W, Key::S, Key::A, Key::D);
    auto& cs = input.contexts();
    const ContextId ec = cs.create({.name = "Editor", .window = ew}, std::move(editorMap));
    const ContextId vc = cs.create({.name = "Viewport", .window = vw}, std::move(viewMap));
    cs.push(ec);
    cs.push(vc);
    std::printf("Click a window to focus it. Editor: Ctrl+S, Viewport: WASD.\n");
    const Timestamp end = monotonicNow() + static_cast<Timestamp>(seconds(secs));
    while ((editor.open() || viewport.open()) && example::ExampleWindow::pump() && monotonicNow() < end) {
        input.update();
        for (const ContextTransition& t : cs.transitions()) {
            std::printf("context %s %s\n", cs.config(t.id).name.c_str(), t.kind == ContextTransitionKind::Activated ? "activated" : "deactivated");
        }
        if (cs.state(ec).triggered(save)) {
            std::printf("[Editor] Save\n");
        }
        const Vec2 m = cs.state(vc).axis2D(move);
        if (cs.state(vc).down(move) || m.x != 0.f || m.y != 0.f) {
            std::printf("[Viewport] move (%+.2f, %+.2f)\n", m.x, m.y);
        }
        Sleep(10);
    }
#else
    (void)argc;
    (void)argv;
    std::printf("Multi-window example needs a native backend (Windows in 0.1.0). See tests (ActionTests: window-bound context).\n");
#endif
    return 0;
}
