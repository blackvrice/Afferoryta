#pragma once
// Capability (Core 모듈). 백엔드 · 장치가 **실제로** 지원하는 기능의 비트 집합.
//
// 규칙: 백엔드는 구현하고 시험한 기능만 켠다. 꺼진 기능을 요청하면 ErrorCode::Unsupported (성공처럼 처리하지 않는다).
// 스레드 안전: 값 타입.

#include <initializer_list>
#include <string_view>

#include <afferoryta/core/Types.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

// ★ 값은 기록 파일 · C ABI 에 실린다 — 바꾸지 않고 끝에 추가만 한다.
enum class Capability : u8 {
    Keyboard = 0,         // 키 Down/Up (물리 Key)
    KeyboardLayout,       // 물리 Key → 논리 문자 (현재 자판 배열)
    TextInput,            // 확정 문자 (UTF-8)
    ImeComposition,       // IME 조합 시작 · 갱신 · 확정 · 취소 이벤트
    ImeCandidateWindow,   // 후보 창 위치 지정
    MouseAbsolute,        // 창 좌표 이동 · 버튼 · 휠
    MouseRaw,             // 가속 없는 상대 이동 (Raw Input · evdev REL)
    MouseHighResWheel,    // 1 칸 미만 휠 값
    MouseHorizontalWheel, // 가로 휠
    CursorHide,
    CursorConfine,        // 창 안에 가두기
    CursorLock,           // 상대 모드 (중앙 고정 · 숨김)
    MultiMouse,           // 마우스 장치별 구분
    Gamepad,              // 버튼 · 축
    GamepadHotPlug,       // 연결 · 해제 감지
    GamepadRumble,        // 좌우 모터
    GamepadTriggerRumble, // 트리거 모터 (Impulse Trigger)
    GamepadBattery,       // 배터리 상태
    GamepadLight,         // 라이트 바 · LED
    GamepadMotion,        // 자이로 · 가속도
    Touch,                // 멀티터치
    TouchPressure,
    Pen,                  // 스타일러스 위치 · 접촉
    PenPressure,
    PenTilt,
    PenRotation,
    PenEraser,
    PenHover,
    DeviceEnumeration,    // 장치 목록 · 이름 · VID/PID
    Count
};

[[nodiscard]] std::string_view capabilityName(Capability c) noexcept;

class CapabilitySet {
public:
    constexpr CapabilitySet() noexcept = default;
    constexpr CapabilitySet(std::initializer_list<Capability> caps) noexcept {
        for (Capability c : caps) {
            set(c);
        }
    }
    [[nodiscard]] constexpr bool has(Capability c) const noexcept { return (m_bits >> static_cast<u32>(c)) & 1u; }
    constexpr CapabilitySet& set(Capability c, bool on = true) noexcept {
        const u64 bit = u64{1} << static_cast<u32>(c);
        m_bits = on ? (m_bits | bit) : (m_bits & ~bit);
        return *this;
    }
    [[nodiscard]] constexpr u64 bits() const noexcept { return m_bits; }
    [[nodiscard]] static constexpr CapabilitySet fromBits(u64 bits) noexcept {
        CapabilitySet s;
        s.m_bits = bits;
        return s;
    }
    [[nodiscard]] constexpr CapabilitySet operator|(CapabilitySet o) const noexcept { return fromBits(m_bits | o.m_bits); }
    [[nodiscard]] constexpr CapabilitySet operator&(CapabilitySet o) const noexcept { return fromBits(m_bits & o.m_bits); }
    friend constexpr bool operator==(CapabilitySet, CapabilitySet) noexcept = default;

private:
    u64 m_bits = 0;
};

static_assert(static_cast<u32>(Capability::Count) <= 64);

// 꺼진 기능 요청 → Unsupported 오류 (메시지에 기능 이름)
[[nodiscard]] Status requireCapability(CapabilitySet available, Capability c, std::string_view what);

} // namespace afferoryta
