#pragma once
// 예제용 최소 Win32 창 (Windows 전용). Afferoryta 는 창을 만들지 않는다 — 애플리케이션 (여기서는 이 도우미) 이 만들고,
// 창 프로시저가 메시지를 Win32Backend::handleMessage 로 넘긴다. GUI 프레임워크 의존 없음.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/Win32Backend.hpp>

namespace example {

class ExampleWindow {
public:
    ExampleWindow(afferoryta::Win32Backend& backend, const wchar_t* title, int x = CW_USEDEFAULT, int y = CW_USEDEFAULT) : m_backend(&backend) {
        static bool registered = false;
        HINSTANCE inst = GetModuleHandleW(nullptr);
        if (!registered) {
            WNDCLASSEXW wc{};
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = &ExampleWindow::proc;
            wc.hInstance = inst;
            wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
            wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
            wc.lpszClassName = L"AfferorytaExample";
            RegisterClassExW(&wc);
            registered = true;
        }
        m_hwnd = CreateWindowExW(0, L"AfferorytaExample", title, WS_OVERLAPPEDWINDOW | WS_VISIBLE, x, y, 800, 600, nullptr, nullptr, inst, this);
    }
    ~ExampleWindow() {
        if (m_hwnd) {
            DestroyWindow(m_hwnd);
        }
    }
    ExampleWindow(const ExampleWindow&) = delete;
    ExampleWindow& operator=(const ExampleWindow&) = delete;

    [[nodiscard]] HWND hwnd() const noexcept { return m_hwnd; }
    [[nodiscard]] bool open() const noexcept { return m_hwnd != nullptr && !m_closed; }
    void setTitle(const wchar_t* t) { SetWindowTextW(m_hwnd, t); }

    // Afferoryta 에 등록 (창 크기 · DPI 배율)
    afferoryta::Result<afferoryta::WindowId> registerWith(afferoryta::InputSystem& input) {
        afferoryta::WindowDesc d;
        d.native = {afferoryta::NativeWindowKind::Win32, m_hwnd};
        const UINT dpi = GetDpiForWindow(m_hwnd);
        d.metrics.contentScale = dpi ? static_cast<float>(dpi) / 96.f : 1.f;
        return input.registerWindow(d);
    }

    // 메시지 펌프 (외부 이벤트 펌프 — 애플리케이션이 돌린다). false = 종료
    static bool pump() {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                return false;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return true;
    }

private:
    static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        }
        auto* self = reinterpret_cast<ExampleWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self != nullptr && self->m_backend != nullptr) {
            const afferoryta::Win32MessageResult r = self->m_backend->handleMessage({hwnd, msg, static_cast<std::uintptr_t>(wp), static_cast<std::intptr_t>(lp)});
            if (r.handled) {
                return static_cast<LRESULT>(r.result);
            }
        }
        if (msg == WM_CLOSE && self != nullptr) {
            self->m_closed = true;
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    afferoryta::Win32Backend* m_backend;
    HWND m_hwnd = nullptr;
    bool m_closed = false;
};

} // namespace example
#endif
