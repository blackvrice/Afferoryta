#pragma once
// 마우스 (Mouse 모듈): 버튼 · 상태 · 커서 모드 · 더블클릭 판정.
//
// 좌표 (core/Geometry.hpp): position = 창 논리 좌표, delta = 이 구간의 position 변화 (논리 단위, 운영체제 가속 포함),
// rawDelta = Raw Input · evdev 의 가속 없는 장치 카운트 (FPS 카메라 · 3D 에디터 회전에 쓴다 — 커서가 화면 끝에 닿아도 계속 온다).
// 휠: 한 칸 = 1.0. 고해상도 휠은 1 칸 미만 값 (WHEEL_DELTA 120 단위 → 0.125 등). y 양수 = 위 (앞), x 양수 = 오른쪽.
//
// 스레드 안전: 값 타입.

#include <array>
#include <optional>
#include <string_view>

#include <afferoryta/core/Geometry.hpp>
#include <afferoryta/core/Ids.hpp>
#include <afferoryta/core/Time.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

// ★ 값 고정 (기록 · 프로파일 · C ABI)
enum class MouseButton : u8 { Left = 0, Right, Middle, X1, X2, Count };
inline constexpr usize kMouseButtonCount = static_cast<usize>(MouseButton::Count);

// "Left", "Right", "Middle", "X1", "X2"
[[nodiscard]] std::string_view mouseButtonName(MouseButton b) noexcept;
[[nodiscard]] std::optional<MouseButton> mouseButtonFromName(std::string_view name) noexcept;

// 커서 모드 (InputSystem::setCursorMode → 백엔드). 지원 여부는 Capability (CursorHide · CursorConfine · CursorLock).
enum class CursorMode : u8 {
    Normal = 0, // 보임 · 자유
    Hidden,     // 창 위에서 숨김 · 자유
    Confined,   // 보임 · 창 안에 가둠
    Locked,     // 상대 모드: 숨김 + 창 중앙 고정 + rawDelta 만 의미 있음 (FPS · 3D 회전)
};

class MouseState {
public:
    WindowId window;     // 마지막으로 위치를 받은 창
    Vec2 position;       // 창 논리 좌표
    Vec2 delta;          // 이 구간 position 변화 (논리)
    Vec2 rawDelta;       // 이 구간 가속 없는 이동 (장치 카운트). 백엔드가 Capability::MouseRaw 를 켤 때만 채워진다
    Vec2 wheel;          // 이 구간 휠 (칸)
    bool inside = false; // 커서가 창 클라이언트 영역 안

    [[nodiscard]] bool down(MouseButton b) const noexcept { return (m_down >> idx(b)) & 1u; }
    [[nodiscard]] bool pressed(MouseButton b) const noexcept { return (m_pressed >> idx(b)) & 1u; }
    [[nodiscard]] bool released(MouseButton b) const noexcept { return (m_released >> idx(b)) & 1u; }
    // 이 구간 마지막 누름의 클릭 수 (2 = 더블클릭, 3 = 세 번)
    [[nodiscard]] u8 clicks(MouseButton b) const noexcept { return m_clicks[idx(b)]; }
    [[nodiscard]] bool doubleClicked(MouseButton b) const noexcept { return pressed(b) && clicks(b) == 2; }
    [[nodiscard]] Timestamp pressTime(MouseButton b) const noexcept { return m_pressTime[idx(b)]; }
    [[nodiscard]] Duration heldFor(MouseButton b, Timestamp now) const noexcept {
        return down(b) ? elapsed(m_pressTime[idx(b)], now) : 0;
    }
    [[nodiscard]] u8 downBits() const noexcept { return m_down; }
    [[nodiscard]] u8 pressedBits() const noexcept { return m_pressed; }
    [[nodiscard]] u8 releasedBits() const noexcept { return m_released; }

    // --- 변경 (SnapshotBuilder · 테스트) ---
    void beginInterval() noexcept;
    void applyMove(WindowId w, Vec2 pos, Vec2 moveDelta) noexcept;
    void applyRaw(Vec2 d) noexcept { rawDelta += d; }
    void applyWheel(Vec2 d) noexcept { wheel += d; }
    void applyButton(MouseButton b, bool isDown, u8 clickCount, Timestamp t) noexcept;
    void releaseAll() noexcept;
    // 소비: 버튼 · 휠 · 이동량을 비운다 (위치는 남긴다 — 호버 표시용)
    void clearButtons(u8 mask) noexcept;
    void clearMotion() noexcept;
    void clearWheel() noexcept { wheel = {}; }

private:
    static constexpr u32 idx(MouseButton b) noexcept { return static_cast<u32>(b); }
    u8 m_down = 0;
    u8 m_pressed = 0;
    u8 m_released = 0;
    std::array<u8, kMouseButtonCount> m_clicks{};
    std::array<Timestamp, kMouseButtonCount> m_pressTime{};
};

// 더블클릭 판정 (운영체제가 클릭 수를 주지 않는 백엔드 · 가상 장치용). Windows 백엔드는 운영체제 설정 (GetDoubleClickTime)
// 으로 이 판정기를 설정한다.
class ClickTracker {
public:
    struct Config {
        Duration maxInterval = milliseconds(500);
        f32 maxDistance = 4.f; // 논리 단위
    };
    ClickTracker() noexcept = default;
    explicit ClickTracker(Config config) noexcept : m_config(config) {}
    void setConfig(Config c) noexcept { m_config = c; }
    [[nodiscard]] const Config& config() const noexcept { return m_config; }
    // 버튼 Down 마다 부른다 → 클릭 수 (1, 2, 3 …)
    u8 onPress(MouseButton b, Vec2 position, Timestamp t) noexcept;
    void reset() noexcept;

private:
    Config m_config;
    MouseButton m_lastButton = MouseButton::Count;
    Vec2 m_lastPosition;
    Timestamp m_lastTime = 0;
    u8 m_count = 0;
};

} // namespace afferoryta
