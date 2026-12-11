#pragma once
// 플랫폼 백엔드 (Platform 모듈).
//
//   input.setBackend(createDefaultBackend());
//
// 실제로 구현된 네이티브 백엔드 (0.1.0):
//   Windows  Win32Backend — Win32 메시지 (키 · 마우스 · 휠 · 포커스 · 크기), Raw Input (상대 마우스 · 다중 마우스 식별 ·
//            키보드/마우스 연결 감지), XInput (게임패드 · 진동 · 배터리 · 핫플러그), IMM32 (IME 조합 · 후보 창 위치),
//            WM_POINTER (터치 · 펜), 커서 숨김 · 가두기 · 잠금, ToUnicodeEx 자판 배열.
//   Linux    네이티브 백엔드 없음 → HeadlessBackend (키맵 표 · SDL/GLFW 어댑터로 입력을 넣을 수 있다). ROADMAP 0.7.0.
//   macOS    네이티브 백엔드 없음 → HeadlessBackend (키맵 표 · SDL/GLFW 어댑터). ROADMAP 0.7.0.
// HeadlessBackend 는 운영체제 입력을 받지 않는다 (CI · 서버 · 가상 장치 전용) — 실제 운영체제 기능 구현으로 세지 않는다.

#include <memory>
#include <string_view>

#include <afferoryta/input/InputBackend.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

enum class BackendKind : u8 { Default = 0, Headless, Win32 };

struct BackendOptions {
    BackendKind kind = BackendKind::Default;
};

// Default: Windows = Win32Backend, 그 밖 = HeadlessBackend. 이 플랫폼에서 만들 수 없는 종류면 nullptr.
[[nodiscard]] std::unique_ptr<InputBackend> createDefaultBackend(const BackendOptions& options = {});
// 이 빌드에 네이티브 입력 백엔드가 있나 (없으면 Default 가 Headless)
[[nodiscard]] bool hasNativeBackend() noexcept;
[[nodiscard]] std::string_view platformName() noexcept; // "windows" · "linux" · "macos" · "unknown"

} // namespace afferoryta
