#pragma once
// Linux 네이티브 입력 백엔드 (Platform 모듈, Linux 전용 구현 — 이 헤더는 X11/Wayland/evdev 헤더 없이 어디서나 포함된다).
//
// 구성:
//   - WaylandBackend: wl_seat (wl_keyboard, wl_pointer, wl_touch), xkbcommon, relative-pointer, pointer-constraints,
//                     text-input-v3 기반. root 권한을 요구하지 않는다.
//   - X11Backend:     XInput2 (상대 마우스, 터치), XKB, XIM 기반. 외부 XEvent 펌프 (handleXEvent) 지원.
//   - EvdevGamepadBackend: 사용자 권한으로 접근 가능한 /dev/input/event* 게임패드 열거, 핫플러그(libudev 선택),
//                          버튼/축 매핑, FF_RUMBLE 진동, sysfs 배터리 조회.

#include <memory>
#include <string_view>

#include <afferoryta/input/InputBackend.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct EvdevGamepadOptions {
    bool enableHotplug = true;      // libudev 가 있으면 실시간 핫플러그, 없으면 주기적 스캔
    u32 rescanIntervalMs = 2000;    // libudev 미사용 시 재스캔 간격
    bool enableRumble = true;       // O_RDWR 접근 가능 시 FF_RUMBLE 진동 지원
};

class EvdevGamepadBackend final : public InputBackend {
public:
    explicit EvdevGamepadBackend(EvdevGamepadOptions options = {});
    ~EvdevGamepadBackend() override;

    [[nodiscard]] std::string_view name() const noexcept override { return "evdev"; }
    [[nodiscard]] CapabilitySet capabilities() const noexcept override;
    [[nodiscard]] bool isNativeBackend() const noexcept override;
    [[nodiscard]] BackendPermissionState permissionState() const noexcept override;
    [[nodiscard]] std::string_view diagnosticMessage() const noexcept override;

    Status attach(InputSystem& system) override;
    void detach() override;
    void poll(Timestamp now) override;
    [[nodiscard]] CapabilitySet hapticCapabilities(u8 slot) const noexcept override;
    Status setMotors(u8 slot, const HapticEffect& effect) override;

    struct Impl;

private:
    std::unique_ptr<Impl> m_impl;
};

struct WaylandBackendOptions {
    void* wlDisplay = nullptr; // wl_display* (registerWindow 의 NativeWindow::display 로도 전달 가능)
    bool enableEvdevGamepads = true;
    EvdevGamepadOptions evdev{};
};

class WaylandBackend final : public InputBackend {
public:
    explicit WaylandBackend(WaylandBackendOptions options = {});
    ~WaylandBackend() override;

    [[nodiscard]] std::string_view name() const noexcept override { return "wayland"; }
    [[nodiscard]] CapabilitySet capabilities() const noexcept override;
    [[nodiscard]] bool isNativeBackend() const noexcept override;
    [[nodiscard]] BackendPermissionState permissionState() const noexcept override;
    [[nodiscard]] std::string_view diagnosticMessage() const noexcept override;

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

    // 외부 Wayland 이벤트 루프와 연동할 때 wl_display_dispatch_pending 등을 수동 호출할 수 있다
    [[nodiscard]] static bool compiledWithWayland() noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> m_impl;
};

struct X11BackendOptions {
    void* xDisplay = nullptr; // Display* (registerWindow 의 NativeWindow::display 로도 전달 가능)
    bool enableXInput2 = true;
    bool enableXim = true;
    bool enableEvdevGamepads = true;
    EvdevGamepadOptions evdev{};
};

class X11Backend final : public InputBackend {
public:
    explicit X11Backend(X11BackendOptions options = {});
    ~X11Backend() override;

    [[nodiscard]] std::string_view name() const noexcept override { return "x11"; }
    [[nodiscard]] CapabilitySet capabilities() const noexcept override;
    [[nodiscard]] bool isNativeBackend() const noexcept override;
    [[nodiscard]] BackendPermissionState permissionState() const noexcept override;
    [[nodiscard]] std::string_view diagnosticMessage() const noexcept override;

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

    // 외부 X11 이벤트 루프에서 XEvent* 를 전달한다. 처리했으면 true.
    bool handleXEvent(const void* xevent);
    [[nodiscard]] static bool compiledWithX11() noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> m_impl;
};

} // namespace afferoryta
