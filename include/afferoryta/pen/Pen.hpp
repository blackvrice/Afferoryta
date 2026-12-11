#pragma once
// 스타일러스 · 태블릿 펜 (Pen 모듈).
//
//   inRange   펜이 감지 범위 안 (호버 포함)      contact   펜 끝이 표면에 닿음
//   pressure  0..1 (접촉 중)                     tilt      X/Y 기울기 (도, −90..90)
//   rotation  펜 축 회전 (도, 0..360)            eraser    지우개 쪽 (뒤집음) 또는 지우개 버튼
//   buttons   배럴 버튼 비트 (1 = 첫 번째, 2 = 두 번째)
// 지원 여부는 장치 · 백엔드 Capability (Pen · PenPressure · PenTilt · PenRotation · PenEraser · PenHover).
// 스레드 안전: 값 타입.

#include <afferoryta/core/Geometry.hpp>
#include <afferoryta/core/Ids.hpp>
#include <afferoryta/core/Time.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct PenSample {
    Vec2 position;
    f32 pressure = 0.f;
    f32 tiltX = 0.f;
    f32 tiltY = 0.f;
    f32 rotation = 0.f;
    u8 buttons = 0;
    bool eraser = false;
};

class PenState {
public:
    DeviceId device;
    WindowId window;
    PenSample sample;
    bool inRange = false;
    bool contact = false;

    [[nodiscard]] bool touched() const noexcept { return m_touched; }    // 이 구간에 접촉 시작
    [[nodiscard]] bool lifted() const noexcept { return m_lifted; }      // 이 구간에 접촉 끝
    [[nodiscard]] u8 buttonsPressed() const noexcept { return m_pressedButtons; }
    [[nodiscard]] Vec2 delta() const noexcept { return m_delta; }

    void beginInterval() noexcept {
        m_touched = false;
        m_lifted = false;
        m_pressedButtons = 0;
        m_delta = {};
    }
    void applySample(DeviceId d, WindowId w, const PenSample& s, bool inRangeNow, bool contactNow) noexcept {
        if (inRange) {
            m_delta += s.position - sample.position;
        }
        m_pressedButtons = static_cast<u8>(m_pressedButtons | (s.buttons & ~sample.buttons));
        if (contactNow && !contact) {
            m_touched = true;
        }
        if (!contactNow && contact) {
            m_lifted = true;
        }
        device = d;
        window = w;
        sample = s;
        inRange = inRangeNow;
        contact = contactNow;
    }
    void releaseAll() noexcept {
        if (contact) {
            m_lifted = true;
        }
        contact = false;
        inRange = false;
        sample.buttons = 0;
        sample.pressure = 0.f;
    }

private:
    bool m_touched = false;
    bool m_lifted = false;
    u8 m_pressedButtons = 0;
    Vec2 m_delta;
};

} // namespace afferoryta
