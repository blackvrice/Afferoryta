#pragma once
// 헤드리스 백엔드 (Platform 모듈): 운영체제 입력이 없는 환경 (CI · 서버 · 테스트). 입력은 가상 장치 · post · 어댑터로만 들어온다.
// 커서 · 텍스트 입력 · IME 위치 요청은 상태만 기억한다 (테스트가 확인). 진동은 simulateHaptics 일 때만 기록한다 (하드웨어 아님).
// capabilities() 는 비어 있다 — 실제 운영체제 기능을 제공하지 않으므로.

#include <array>
#include <vector>

#include <afferoryta/input/InputBackend.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

class HeadlessBackend final : public InputBackend {
public:
    struct Options {
        bool simulateHaptics = false; // true: 모든 슬롯이 진동 (저 · 고주파) 을 지원하는 척하고 마지막 값을 기록
    };
    HeadlessBackend() = default;
    explicit HeadlessBackend(Options o) : m_options(o) {}

    [[nodiscard]] std::string_view name() const noexcept override { return "headless"; }
    [[nodiscard]] CapabilitySet capabilities() const noexcept override { return {}; }
    void poll(Timestamp now) override {
        (void)now;
        ++m_polls;
    }
    Status registerWindow(WindowId id, const NativeWindow& native) override;
    void unregisterWindow(WindowId id) override;
    Status setCursorMode(WindowId window, CursorMode mode) override;
    Status setTextInputEnabled(WindowId window, bool enabled) override;
    Status setTextInputRect(WindowId window, Rect rect) override;
    [[nodiscard]] CapabilitySet hapticCapabilities(u8 slot) const noexcept override;
    Status setMotors(u8 slot, const HapticEffect& effect) override;

    // --- 테스트 확인용 ---
    [[nodiscard]] CursorMode cursorMode(WindowId w) const noexcept;
    [[nodiscard]] bool textInputEnabled() const noexcept { return m_textEnabled; }
    [[nodiscard]] Rect textInputRect() const noexcept { return m_textRect; }
    [[nodiscard]] const HapticEffect& lastMotors(u8 slot) const noexcept { return m_motors[slot < kMaxGamepads ? slot : 0]; }
    [[nodiscard]] u64 polls() const noexcept { return m_polls; }
    [[nodiscard]] usize windowCount() const noexcept { return m_windows.size(); }

private:
    struct Win {
        WindowId id;
        CursorMode cursor = CursorMode::Normal;
    };
    Options m_options;
    std::vector<Win> m_windows;
    bool m_textEnabled = false;
    Rect m_textRect;
    std::array<HapticEffect, kMaxGamepads> m_motors{};
    u64 m_polls = 0;
};

} // namespace afferoryta
