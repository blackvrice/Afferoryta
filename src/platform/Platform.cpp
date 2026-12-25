#include <afferoryta/platform/Platform.hpp>

#include <cstdlib>

#include <afferoryta/platform/HeadlessBackend.hpp>
#if defined(_WIN32)
#include <afferoryta/platform/Win32Backend.hpp>
#elif defined(__APPLE__)
#include <afferoryta/platform/CocoaBackend.hpp>
#elif defined(__linux__)
#include <afferoryta/platform/LinuxBackend.hpp>
#endif

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

std::string_view backendKindName(BackendKind kind) noexcept {
    switch (kind) {
    case BackendKind::Auto:      return "auto";
    case BackendKind::Headless:  return "headless";
    case BackendKind::Win32:     return "win32";
    case BackendKind::GameInput: return "gameinput";
    case BackendKind::X11:       return "x11";
    case BackendKind::Wayland:   return "wayland";
    case BackendKind::Cocoa:     return "cocoa";
    case BackendKind::Sdl3:      return "sdl3";
    case BackendKind::Glfw:      return "glfw";
    case BackendKind::Custom:    return "custom";
    }
    return "unknown";
}

std::vector<BackendDescriptor> availableBackends() {
    std::vector<BackendDescriptor> out;

#if defined(_WIN32)
    {
        Win32Backend probe;
        out.push_back({.kind = BackendKind::Win32,
                       .role = BackendRole::Combined,
                       .name = "win32",
                       .available = true,
                       .isNative = true,
                       .capabilities = probe.capabilities(),
                       .permission = BackendPermissionState::NotRequired,
                       .unavailableReason = {}});
        out.push_back({.kind = BackendKind::GameInput,
                       .role = BackendRole::Device,
                       .name = "gameinput",
                       .available = true,
                       .isNative = true,
                       .capabilities = CapabilitySet{Capability::Gamepad, Capability::GamepadHotPlug, Capability::GamepadRumble},
                       .permission = BackendPermissionState::NotRequired,
                       .unavailableReason = "Dynamic GameInput.dll probe at attach; falls back to XInput if absent"});
    }
#elif defined(__APPLE__)
    {
        CocoaBackend probe;
        out.push_back({.kind = BackendKind::Cocoa,
                       .role = BackendRole::Combined,
                       .name = "cocoa",
                       .available = CocoaBackend::compiledWithCocoa(),
                       .isNative = true,
                       .capabilities = probe.capabilities(),
                       .permission = probe.permissionState(),
                       .unavailableReason = {}});
    }
#elif defined(__linux__)
    {
        WaylandBackend wl;
        out.push_back({.kind = BackendKind::Wayland,
                       .role = BackendRole::Combined,
                       .name = "wayland",
                       .available = WaylandBackend::compiledWithWayland() && (std::getenv("WAYLAND_DISPLAY") != nullptr),
                       .isNative = true,
                       .capabilities = wl.capabilities(),
                       .permission = wl.permissionState(),
                       .unavailableReason = WaylandBackend::compiledWithWayland()
                                                ? (std::getenv("WAYLAND_DISPLAY") ? std::string_view{}
                                                                                  : std::string_view{"WAYLAND_DISPLAY is not set"})
                                                : std::string_view{"built without wayland-client/xkbcommon"}});
        X11Backend x11;
        out.push_back({.kind = BackendKind::X11,
                       .role = BackendRole::Combined,
                       .name = "x11",
                       .available = X11Backend::compiledWithX11() && (std::getenv("DISPLAY") != nullptr),
                       .isNative = true,
                       .capabilities = x11.capabilities(),
                       .permission = x11.permissionState(),
                       .unavailableReason = X11Backend::compiledWithX11()
                                                ? (std::getenv("DISPLAY") ? std::string_view{}
                                                                          : std::string_view{"DISPLAY is not set"})
                                                : std::string_view{"built without x11/xi"}});
    }
#endif

    out.push_back({.kind = BackendKind::Headless,
                   .role = BackendRole::Combined,
                   .name = "headless",
                   .available = true,
                   .isNative = false,
                   .capabilities = {},
                   .permission = BackendPermissionState::NotRequired,
                   .unavailableReason = {}});
    out.push_back({.kind = BackendKind::Sdl3,
                   .role = BackendRole::Combined,
                   .name = "sdl3",
                   .available = false,
                   .isNative = false,
                   .capabilities = {},
                   .permission = BackendPermissionState::NotRequired,
                   .unavailableReason = "Optional integration header (afferoryta/integrations/sdl/Sdl3Backend.hpp)"});
    out.push_back({.kind = BackendKind::Glfw,
                   .role = BackendRole::Window,
                   .name = "glfw",
                   .available = false,
                   .isNative = false,
                   .capabilities = {},
                   .permission = BackendPermissionState::NotRequired,
                   .unavailableReason = "Optional integration adapter (afferoryta/integrations/glfw/GlfwAdapter.hpp)"});
    return out;
}

BackendCreationResult createBackend(const BackendOptions& options) {
    BackendCreationResult res;
    res.requested = options.kind;

    auto makeFallback = [&](std::string reason) {
        res.diagnostic = std::move(reason);
        if (options.allowHeadlessFallback) {
            res.backend = std::make_unique<HeadlessBackend>();
            res.actual = BackendKind::Headless;
            res.fellBackToHeadless = true;
        }
        return std::move(res);
    };

    if (options.kind == BackendKind::Headless) {
        res.backend = std::make_unique<HeadlessBackend>();
        res.actual = BackendKind::Headless;
        res.fellBackToHeadless = false;
        res.diagnostic = "headless backend explicitly requested";
        return res;
    }

    if (options.kind == BackendKind::Sdl3 || options.kind == BackendKind::Glfw || options.kind == BackendKind::Custom) {
        return makeFallback(std::string("backend '") + std::string(backendKindName(options.kind)) +
                            "' must be instantiated directly via its integration header or custom InputBackend");
    }

#if defined(_WIN32)
    if (options.kind == BackendKind::Auto || options.kind == BackendKind::Win32 || options.kind == BackendKind::GameInput) {
        Win32BackendOptions wopt;
        wopt.enableGameInput = options.enableGameInput || (options.kind == BackendKind::GameInput);
        res.backend = std::make_unique<Win32Backend>(wopt);
        res.actual = (options.kind == BackendKind::GameInput) ? BackendKind::GameInput : BackendKind::Win32;
        res.diagnostic = "win32 native backend created (GameInput dynamic probe + XInput fallback)";
        return res;
    }
    return makeFallback(std::string("backend '") + std::string(backendKindName(options.kind)) + "' is not available on Windows");
#elif defined(__APPLE__)
    if (options.kind == BackendKind::Auto || options.kind == BackendKind::Cocoa) {
        res.backend = std::make_unique<CocoaBackend>();
        res.actual = BackendKind::Cocoa;
        res.diagnostic = "cocoa native backend created";
        return res;
    }
    return makeFallback(std::string("backend '") + std::string(backendKindName(options.kind)) + "' is not available on macOS");
#elif defined(__linux__)
    const bool hasWlEnv = (std::getenv("WAYLAND_DISPLAY") != nullptr);
    const bool hasX11Env = (std::getenv("DISPLAY") != nullptr);

    if (options.kind == BackendKind::Wayland || (options.kind == BackendKind::Auto && hasWlEnv && WaylandBackend::compiledWithWayland())) {
        if (WaylandBackend::compiledWithWayland()) {
            WaylandBackendOptions wopt;
            wopt.enableEvdevGamepads = options.enableEvdevGamepads;
            res.backend = std::make_unique<WaylandBackend>(wopt);
            res.actual = BackendKind::Wayland;
            res.diagnostic = "wayland native backend created";
            return res;
        }
        return makeFallback("wayland backend requested but built without wayland-client/xkbcommon");
    }
    if (options.kind == BackendKind::X11 || (options.kind == BackendKind::Auto && hasX11Env && X11Backend::compiledWithX11())) {
        if (X11Backend::compiledWithX11()) {
            X11BackendOptions xopt;
            xopt.enableEvdevGamepads = options.enableEvdevGamepads;
            res.backend = std::make_unique<X11Backend>(xopt);
            res.actual = BackendKind::X11;
            res.diagnostic = "x11 native backend created";
            return res;
        }
        return makeFallback("x11 backend requested but built without x11/xi");
    }
    if (options.kind == BackendKind::Auto) {
        return makeFallback("linux: no active WAYLAND_DISPLAY or DISPLAY session (or native libs not installed); falling back to Headless");
    }
    return makeFallback(std::string("backend '") + std::string(backendKindName(options.kind)) + "' is not available on Linux");
#else
    return makeFallback("no native input backend on this platform");
#endif
}

std::unique_ptr<InputBackend> createDefaultBackend(const BackendOptions& options) {
    BackendOptions opts = options;
    if (options.kind != BackendKind::Auto && options.kind != BackendKind::Headless) {
        // 0.1.0 호환: 특정 플랫폼 백엔드를 요청했는데 이 OS 에서 지원하지 않으면 nullptr 반환
        opts.allowHeadlessFallback = false;
    }
    return createBackend(opts).backend;
}

bool hasNativeBackend() noexcept {
#if defined(_WIN32)
    return true;
#elif defined(__APPLE__)
    return CocoaBackend::compiledWithCocoa();
#elif defined(__linux__)
    return WaylandBackend::compiledWithWayland() || X11Backend::compiledWithX11();
#else
    return false;
#endif
}

std::string_view platformName() noexcept {
#if defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#elif defined(__linux__)
    return "linux";
#else
    return "unknown";
#endif
}

} // namespace afferoryta
