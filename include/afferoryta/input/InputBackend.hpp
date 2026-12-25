#pragma once
// 입력 백엔드 인터페이스 (Input 모듈): 운영체제 · 가상 장치 · 외부 라이브러리 (SDL · GLFW) 와 InputSystem 사이의 경계.
//
// Afferoryta 는 창을 만들지 않는다. 애플리케이션 (또는 Graphics SDK · Genesyra) 이 만든 창의 네이티브 핸들을 넘겨받고,
// 백엔드는 그 창의 플랫폼 메시지를 이벤트로 바꿔 InputSystem::post 로 보낸다 (External Event Pump: 애플리케이션이 메시지를
// 넘겨주는 방식 · Win32 는 adapter 의 handleMessage).
// 공개 헤더에 플랫폼 헤더 · 네이티브 자료형이 없다: 핸들은 void* (HWND · Window · wl_surface* · NSWindow*).
// 지원 안 하는 기능은 ErrorCode::Unsupported 를 돌려준다 (capabilities() 로 미리 물을 수 있다).
// 스레드: 백엔드의 모든 호출은 입력 스레드 (InputSystem::update 를 부르는 스레드) 에서 온다. post 만 아무 스레드나.

#include <string_view>

#include <afferoryta/core/Capability.hpp>
#include <afferoryta/core/Geometry.hpp>
#include <afferoryta/core/Ids.hpp>
#include <afferoryta/haptic/Haptic.hpp>
#include <afferoryta/keyboard/KeyboardLayout.hpp>
#include <afferoryta/mouse/Mouse.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

class InputSystem;

enum class NativeWindowKind : u8 { None = 0, Win32, X11, Wayland, Cocoa, Sdl, Glfw, Other };

// 운영체제 입력 권한 상태 (macOS Input Monitoring/Accessibility, Linux evdev 접근 권한 등)
enum class BackendPermissionState : u8 {
    Unknown = 0,
    NotRequired,
    Granted,
    Denied,
    Restricted,
};

struct NativeWindow {
    NativeWindowKind kind = NativeWindowKind::None;
    void* handle = nullptr;  // HWND · X11 Window (정수를 포인터로) · wl_surface* · NSWindow* · SDL_Window* · GLFWwindow*
    void* display = nullptr; // X11 Display* · wl_display* (필요할 때)
};

class InputBackend : public HapticBackend {
public:
    ~InputBackend() override = default;

    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    // 이 백엔드가 실제로 구현한 기능 (스텁 · 미구현은 넣지 않는다)
    [[nodiscard]] virtual CapabilitySet capabilities() const noexcept = 0;
    // 실제 OS 네이티브 백엔드 여부 (Headless 나 테스트용 스텁은 false)
    [[nodiscard]] virtual bool isNativeBackend() const noexcept { return false; }
    // OS 권한 상태 조회
    [[nodiscard]] virtual BackendPermissionState permissionState() const noexcept { return BackendPermissionState::NotRequired; }
    // 백엔드 초기화 · 폴백 · 장치 제한 등에 대한 진단 메시지
    [[nodiscard]] virtual std::string_view diagnosticMessage() const noexcept { return {}; }

    // InputSystem::setBackend 가 부른다. 장치 등록 (connectDevice) 은 여기서 하거나 poll 에서 한다.
    virtual Status attach(InputSystem& system) {
        m_system = &system;
        return {};
    }
    virtual void detach() { m_system = nullptr; }
    // InputSystem::update 가 이벤트를 꺼내기 전에 부른다 (게임패드 폴링 · 핫플러그 확인)
    virtual void poll(Timestamp now) { (void)now; }

    virtual Status registerWindow(WindowId id, const NativeWindow& native) {
        (void)id;
        (void)native;
        return {};
    }
    virtual void unregisterWindow(WindowId id) { (void)id; }

    virtual Status setCursorMode(WindowId window, CursorMode mode) {
        (void)window;
        (void)mode;
        return makeError(ErrorCode::Unsupported, "cursor mode not supported by this backend");
    }
    virtual Status setTextInputEnabled(WindowId window, bool enabled) {
        (void)window;
        (void)enabled;
        return makeError(ErrorCode::Unsupported, "text input not supported by this backend");
    }
    // IME 후보 창 위치 (창 논리 좌표)
    virtual Status setTextInputRect(WindowId window, Rect rect) {
        (void)window;
        (void)rect;
        return makeError(ErrorCode::Unsupported, "IME candidate position not supported by this backend");
    }
    // 현재 키보드 배치 (없으면 nullptr → InputSystem 이 US QWERTY 를 쓴다)
    [[nodiscard]] virtual const KeyboardLayout* keyboardLayout() const noexcept { return nullptr; }

    // HapticBackend 기본: 진동 없음
    [[nodiscard]] CapabilitySet hapticCapabilities(u8 slot) const noexcept override {
        (void)slot;
        return {};
    }
    Status setMotors(u8 slot, const HapticEffect& effect) override {
        (void)slot;
        (void)effect;
        return makeError(ErrorCode::Unsupported, "haptics not supported by this backend");
    }

protected:
    [[nodiscard]] InputSystem* system() const noexcept { return m_system; }

private:
    InputSystem* m_system = nullptr;
};

} // namespace afferoryta
