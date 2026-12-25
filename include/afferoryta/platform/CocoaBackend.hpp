#pragma once
// macOS 네이티브 입력 백엔드 (Platform 모듈, macOS 전용 Objective-C++ 구현 — 공개 C++ 헤더는 Objective-C 타입에 종속되지 않는다).
//
// 사용 기술:
//   - AppKit (NSEvent, NSWindow, NSCursor, NSTextInputClient 연동)
//   - CoreGraphics (상대 마우스 · 커서 잠금)
//   - GameController.framework (USB/Bluetooth 게임패드, 핫플러그, 배터리)
//
// 규칙:
//   - 창/NSEvent 처리는 macOS 메인 스레드에서 호출해야 한다.
//   - 권한이 필요한 기능은 조용히 실패하지 않고 BackendPermissionState 와 ErrorCode::PermissionDenied/Unsupported 를 반환한다.

#include <memory>
#include <string_view>

#include <afferoryta/input/InputBackend.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct CocoaBackendOptions {
    bool enableGameController = true; // GameController.framework 게임패드 폴링 · 핫플러그
    bool enableTrackpadGestures = true;
};

class CocoaBackend final : public InputBackend {
public:
    explicit CocoaBackend(CocoaBackendOptions options = {});
    ~CocoaBackend() override;

    [[nodiscard]] std::string_view name() const noexcept override { return "cocoa"; }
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
    [[nodiscard]] CapabilitySet hapticCapabilities(u8 slot) const noexcept override;
    Status setMotors(u8 slot, const HapticEffect& effect) override;

    // AppKit NSApplication/NSWindow 이벤트 루프에서 NSEvent* 를 전달한다 (메인 스레드 전용). 처리했으면 true.
    bool handleNSEvent(void* nsEvent, void* nsWindow = nullptr);

    // NSTextInputClient 구현체(NSView) 에서 조합 · 확정 · 취소 콜백을 Afferoryta 로 전달하는 훅
    void handleTextInsert(WindowId window, std::string_view utf8, Timestamp t = 0);
    void handleMarkedText(WindowId window, std::string_view utf8, i16 cursor = -1, u16 targetStart = 0, u16 targetLength = 0,
                          Timestamp t = 0);
    void handleUnmarkText(WindowId window, Timestamp t = 0);

    [[nodiscard]] static bool compiledWithCocoa() noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> m_impl;
};

} // namespace afferoryta
