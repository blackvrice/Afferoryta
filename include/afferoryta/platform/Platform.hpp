#pragma once
// 플랫폼 백엔드 선택 및 조회 시스템 (Platform 모듈).
//
//   auto res = createBackend({.kind = BackendKind::Auto});
//   if (res.fellBackToHeadless) { /* res.diagnostic 에 원인 기록 */ }
//   input.setBackend(std::move(res.backend));
//
// 백엔드 구분:
//   - 창 입력 백엔드: Win32, Wayland, X11, Cocoa, SDL3(통합), GLFW(통합)
//   - 장치 백엔드:    GameInput(Windows, 동적 로드), XInput(Windows), evdev(Linux), GameController(macOS)
//   - HeadlessBackend 는 운영체제 입력을 받지 않는다 (CI · 서버 · 가상 장치 전용) — 실제 OS 지원 완료로 간주하지 않는다.

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <afferoryta/input/InputBackend.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

enum class BackendKind : u8 {
    Auto = 0,
    Default = Auto, // 0.1.0 호환 별칭
    Headless = 1,
    Win32 = 2,
    GameInput = 3,
    X11 = 4,
    Wayland = 5,
    Cocoa = 6,
    Sdl3 = 7,
    Glfw = 8,
    Custom = 9,
};

enum class BackendRole : u8 {
    Combined = 0, // 창 + 장치 통합 백엔드
    Window,       // 창/포커스/키보드/마우스/IME 백엔드
    Device,       // 게임패드/HID 등 장치 전용 백엔드
};

struct BackendDescriptor {
    BackendKind kind = BackendKind::Headless;
    BackendRole role = BackendRole::Combined;
    std::string_view name;
    bool available = false;
    bool isNative = false;
    CapabilitySet capabilities;
    BackendPermissionState permission = BackendPermissionState::NotRequired;
    std::string_view unavailableReason;
};

struct BackendOptions {
    BackendKind kind = BackendKind::Auto;
    bool allowHeadlessFallback = true; // 요청한 네이티브 백엔드를 열 수 없을 때 Headless 로 대체할지 여부
    bool enableGameInput = true;       // Windows: GameInput.dll 동적 로드 시도 (실패 시 XInput 폴백)
    bool enableEvdevGamepads = true;   // Linux: /dev/input/event* 사용자 권한 게임패드 폴링
};

struct BackendCreationResult {
    std::unique_ptr<InputBackend> backend;
    BackendKind requested = BackendKind::Auto;
    BackendKind actual = BackendKind::Headless;
    bool fellBackToHeadless = false;
    std::string diagnostic;
};

[[nodiscard]] std::string_view backendKindName(BackendKind kind) noexcept;
// 현재 플랫폼과 빌드에서 조회 가능한 모든 백엔드 목록 · 지원 여부 · Capability · 권한 상태
[[nodiscard]] std::vector<BackendDescriptor> availableBackends();
// 백엔드를 생성하고 실제 활성화된 종류 · Headless 폴백 여부 · 진단 메시지를 함께 돌려준다
[[nodiscard]] BackendCreationResult createBackend(const BackendOptions& options = {});
// 0.1.0 호환 진입점: Default/Auto = 플랫폼 기본 네이티브 백엔드 (없으면 Headless).
[[nodiscard]] std::unique_ptr<InputBackend> createDefaultBackend(const BackendOptions& options = {});
// 이 빌드에 네이티브 입력 백엔드가 포함되어 있나 (Headless 제외)
[[nodiscard]] bool hasNativeBackend() noexcept;
[[nodiscard]] std::string_view platformName() noexcept; // "windows" · "linux" · "macos" · "unknown"

} // namespace afferoryta
