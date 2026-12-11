#pragma once
// Win32 백엔드 (Platform 모듈, Windows 전용 구현 — 이 헤더는 windows.h 없이 어디서나 포함된다).
//
// 창은 애플리케이션 (또는 Graphics SDK · Genesyra · SDL · GLFW) 이 만든다. 메시지를 넘겨받는 방법은 둘:
//   1) 직접 (External Event Pump): WndProc 에서
//        auto r = backend->handleMessage({hwnd, msg, wParam, lParam});
//        if (r.handled) return r.result;
//        return DefWindowProcW(hwnd, msg, wParam, lParam);
//   2) 자동 (options.subclassWindows = true): registerWindow 때 SetWindowSubclass 로 창 프로시저 앞에 끼어든다.
//
// 실행 모델: 창 메시지를 처리하는 스레드 = InputSystem::update 를 부르는 스레드 (Win32 의 일반적인 구조). 다른 스레드에서
// handleMessage 를 부르면 이벤트는 post 되지만 장치 등록 (Raw Input 장치 · 펜/터치 장치) 은 건너뛴다 (device = 0).
//
// 개인정보: Raw Input 은 RIDEV_INPUTSINK 없이 등록한다 — 창이 포커스를 가진 동안만 받는다 (백그라운드 · 전역 수집 없음).
// 키보드 입력은 WM_KEYDOWN/UP (스캔 코드) · 마우스 위치는 WM_MOUSEMOVE · 상대 이동은 Raw Input · 패드는 XInput.
// 지원하지 않음 (Unsupported): 트리거 진동 (GameInput 필요) · 패드 라이트 · 모션 센서 · XInput 이 아닌 HID 패드
// (DualShock/DualSense/Switch Pro 는 Steam Input · DS4Windows 같은 XInput 래퍼가 없으면 보이지 않는다). ROADMAP 참고.

#include <cstdint>
#include <memory>

#include <afferoryta/input/InputBackend.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct Win32Message {
    void* hwnd = nullptr;
    u32 message = 0;
    std::uintptr_t wParam = 0;
    std::intptr_t lParam = 0;
};

struct Win32MessageResult {
    bool handled = false;     // true 면 result 를 WndProc 의 반환값으로 쓰고 DefWindowProc 을 부르지 않는다
    std::intptr_t result = 0;
};

struct Win32BackendOptions {
    bool rawMouse = true;              // 상대 마우스 (MouseRawMotion) · 다중 마우스 식별
    bool deviceNotifications = true;   // 키보드 · 마우스 연결/해제 (RIDEV_DEVNOTIFY)
    bool xinput = true;                // 게임패드
    bool pointerInput = true;          // WM_POINTER 터치 · 펜 (처리하면 마우스 흉내 메시지가 생기지 않는다)
    bool imeInlineComposition = true;  // 조합 문자열을 앱이 그린다 (시스템 조합 창 숨김). 후보 창은 시스템이 그린다
    bool subclassWindows = false;      // registerWindow 때 창 프로시저를 자동으로 가로챈다
    u32 xinputScanIntervalMs = 1000;   // 비어 있는 XInput 슬롯 확인 간격 (빈 슬롯 조회는 느리다)
};

class Win32Backend final : public InputBackend {
public:
    explicit Win32Backend(Win32BackendOptions options = {});
    ~Win32Backend() override;

    [[nodiscard]] std::string_view name() const noexcept override { return "win32"; }
    [[nodiscard]] CapabilitySet capabilities() const noexcept override;
    Status attach(InputSystem& system) override;
    void detach() override;
    void poll(Timestamp now) override;
    Status registerWindow(WindowId id, const NativeWindow& native) override;
    void unregisterWindow(WindowId id) override;
    Status setCursorMode(WindowId window, CursorMode mode) override;
    Status setTextInputEnabled(WindowId window, bool enabled) override;
    Status setTextInputRect(WindowId window, Rect rect) override;
    [[nodiscard]] const KeyboardLayout* keyboardLayout() const noexcept override;
    [[nodiscard]] CapabilitySet hapticCapabilities(u8 slot) const noexcept override;
    Status setMotors(u8 slot, const HapticEffect& effect) override;

    Win32MessageResult handleMessage(const Win32Message& m);

    struct Impl;

private:
    std::unique_ptr<Impl> m_impl;
};

} // namespace afferoryta
