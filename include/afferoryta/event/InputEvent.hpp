#pragma once
// 입력 이벤트 (Event 모듈). 모든 장치 이벤트를 하나의 64 바이트 POD 로 표현한다 — 캐시 라인 하나, 복사 = memcpy,
// 이벤트마다 힙 할당 없음. 큐 · 기록 · 재생 · C ABI 가 같은 표현을 쓴다.
//
//   [ timestamp 8 | sequence 8 | window 4 | device 4 | type 1 | flags 1 | aux 2 | reserved 4 ][ payload 32 ]
//
// - timestamp: 단조 나노초 (core/Time.hpp). 0 이면 InputSystem::post 가 받는 순간으로 채운다.
// - sequence: InputSystem 이 받은 순서대로 붙이는 전역 번호 (1 부터, 빈틈 없음). 같은 timestamp 의 순서를 정한다.
// - 텍스트 (TextInput · Composition*) 는 payload 에 UTF-8 25 바이트까지. 더 긴 문자열은 같은 종류의 이벤트 여러 개로
//   나뉘고 마지막을 뺀 조각에 kFlagTextMore 가 붙는다 (코드 포인트 경계에서만 자른다). TextInput 모듈이 다시 합친다.
//
// ★ EventType 값 · payload 배치는 기록 파일 · C ABI 에 실린다 — 바꾸지 않고 끝에 추가만 한다.

#include <cstring>
#include <string_view>
#include <type_traits>

#include <afferoryta/core/Geometry.hpp>
#include <afferoryta/core/Ids.hpp>
#include <afferoryta/core/Time.hpp>
#include <afferoryta/device/Device.hpp>
#include <afferoryta/gamepad/Gamepad.hpp>
#include <afferoryta/keyboard/Key.hpp>
#include <afferoryta/mouse/Mouse.hpp>
#include <afferoryta/pen/Pen.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

enum class EventType : u8 {
    None = 0,
    // 키보드
    KeyDown,
    KeyUp,
    // 마우스
    MouseMove,       // 창 좌표 이동 (운영체제 가속 · 커서)
    MouseRawMotion,  // 가속 없는 상대 이동 (Raw Input · evdev)
    MouseButtonDown,
    MouseButtonUp,
    MouseWheel,
    MouseEnter,      // 커서가 창 안으로
    MouseLeave,
    // 게임패드
    GamepadButtonDown,
    GamepadButtonUp,
    GamepadAxis,
    GamepadBattery,
    // 터치
    TouchBegin,
    TouchMove,
    TouchEnd,
    TouchCancel,
    // 펜
    PenEnter, // 감지 범위 안으로 (호버 시작)
    PenMove,
    PenDown,  // 접촉
    PenUp,
    PenLeave,
    // 텍스트 · IME (TextInput 모듈)
    TextInput,          // 확정 문자 (IME 조합 없이)
    CompositionStart,
    CompositionUpdate,  // 조합 중인 문자열 전체 (조각일 수 있음) + 커서 · 대상 범위
    CompositionCommit,  // 조합 확정 문자열 — 클라이언트는 조합을 지우고 이 문자열을 넣는다
    CompositionCancel,  // 조합 취소 — 클라이언트는 조합을 지운다 (아무것도 넣지 않는다)
    // 장치 · 창
    DeviceConnected,
    DeviceDisconnected,
    FocusGained,
    FocusLost,
    WindowResized,
    // 기타
    TickBoundary, // 기록 파일의 고정 틱 경계 표시 (Recording)
    Custom,       // 애플리케이션 정의 (payload.custom)
    Count
};

[[nodiscard]] std::string_view eventTypeName(EventType t) noexcept;

// 플래그 (InputEvent::flags)
inline constexpr u8 kFlagRepeat = 1u << 0;       // KeyDown 자동 반복
inline constexpr u8 kFlagSynthetic = 1u << 1;    // 가상 장치 · 주입 (VirtualDevice)
inline constexpr u8 kFlagReplayed = 1u << 2;     // 기록 재생 (Recording)
inline constexpr u8 kFlagImeProcessed = 1u << 3; // IME 가 처리한 키 (VK_PROCESSKEY) — 텍스트 편집기는 무시해야 한다
inline constexpr u8 kFlagTextMore = 1u << 4;     // 텍스트 조각이 다음 이벤트로 이어진다
inline constexpr u8 kFlagConsumed = 1u << 5;     // 구독자가 소비함 (InputSystem 이 붙인다)

inline constexpr usize kEventTextBytes = 25;

struct KeyPayload {
    Key key;
    u8 modifiers;      // Modifiers::bits (이벤트 순간)
    u8 locks;          // LockState::bits
    u32 scancode;      // 운영체제 원값 (진단 · 리맵 UI)
    u32 nativeKey;     // 가상 키 (Win32 VK · X11 keysym · macOS keyCode)
    char32_t logical;  // 현재 자판 배열의 글자 (수정자 없이). 없으면 0
};
struct MouseMovePayload {
    Vec2 position; // 창 논리 좌표
    Vec2 delta;    // 앞 위치와의 차이 (논리)
};
struct MouseRawPayload {
    Vec2 delta; // 장치 카운트
};
struct MouseButtonPayload {
    MouseButton button;
    u8 clicks; // 1 = 단일, 2 = 더블클릭 …
    u8 reserved[2];
    Vec2 position;
};
struct WheelPayload {
    Vec2 delta;    // 칸 (고해상도: 소수)
    Vec2 position;
};
struct GamepadButtonPayload {
    u8 slot;
    GamepadButton button;
};
struct GamepadAxisPayload {
    u8 slot;
    GamepadAxis axis;
    u8 reserved[2];
    f32 value;
};
struct GamepadBatteryPayload {
    u8 slot;
    BatteryLevel level;
    bool charging;
};
struct TouchPayload {
    u64 touchId;
    Vec2 position;
    f32 pressure;
    Vec2 contactSize;
};
struct PenPayload {
    PenSample sample;
};
struct TextPayload {
    i16 cursor;        // 조합 문자열 안 커서 (코드 포인트), −1 = 끝
    u16 targetStart;   // 변환 대상 절 (일본어 · 중국어) 시작 (코드 포인트)
    u16 targetLength;  // 0 = 없음
    u8 length;         // 이 조각의 바이트 수 (≤ 25)
    char bytes[kEventTextBytes];
    [[nodiscard]] std::string_view text() const noexcept { return {bytes, length}; }
};
struct DevicePayload {
    DeviceType type;
    u8 slot;           // 게임패드 슬롯 (0..kMaxGamepads-1), 아니면 0xFF
    GamepadKind kind;
    u8 player;
    u16 vendorId;
    u16 productId;
};
struct ResizePayload {
    Vec2 physicalSize;
    f32 contentScale;
    Vec2 screenOrigin;
};
struct TickPayload {
    u64 tickIndex;
    Timestamp tickEnd;
};
struct CustomPayload {
    u32 code;
    u8 data[28];
};

union EventPayload {
    KeyPayload key;
    MouseMovePayload mouseMove;
    MouseRawPayload mouseRaw;
    MouseButtonPayload mouseButton;
    WheelPayload wheel;
    GamepadButtonPayload gamepadButton;
    GamepadAxisPayload gamepadAxis;
    GamepadBatteryPayload gamepadBattery;
    TouchPayload touch;
    PenPayload pen;
    TextPayload text;
    DevicePayload device;
    ResizePayload resize;
    TickPayload tick;
    CustomPayload custom;
    u8 raw[32];
};

struct InputEvent {
    Timestamp timestamp = 0;
    u64 sequence = 0;
    WindowId window;
    DeviceId device;
    EventType type = EventType::None;
    u8 flags = 0;
    u16 aux = 0;      // 예약 (0)
    u32 reserved = 0; // 예약 (0)
    EventPayload payload{};

    [[nodiscard]] bool has(u8 flag) const noexcept { return (flags & flag) != 0; }
};

static_assert(sizeof(EventPayload) == 32, "payload must stay 32 bytes");
static_assert(sizeof(InputEvent) == 64, "InputEvent must stay one cache line");
static_assert(std::is_trivially_copyable_v<InputEvent>);

// 이벤트 분류
[[nodiscard]] DeviceCategoryMask eventCategory(EventType t) noexcept;
// 버려도 상태가 어긋나지 않는 이벤트 (이동 · 축 · 원 이동) — 큐가 넘칠 때만 버린다
[[nodiscard]] bool isLossyEvent(EventType t) noexcept;
[[nodiscard]] bool isTextEvent(EventType t) noexcept;
[[nodiscard]] constexpr u64 eventTypeBit(EventType t) noexcept { return u64{1} << static_cast<u32>(t); }
static_assert(static_cast<u32>(EventType::Count) <= 64);

// --- 생성 도우미 (플랫폼 어댑터 · 가상 장치 · 테스트) -------------------------
[[nodiscard]] InputEvent makeKeyEvent(bool down, Key key, Timestamp t, Modifiers mods = {}, bool repeat = false,
                                      WindowId window = {}, DeviceId device = {});
[[nodiscard]] InputEvent makeMouseMove(Vec2 position, Vec2 delta, Timestamp t, WindowId window = {}, DeviceId device = {});
[[nodiscard]] InputEvent makeMouseRaw(Vec2 delta, Timestamp t, DeviceId device = {});
[[nodiscard]] InputEvent makeMouseButton(bool down, MouseButton b, Vec2 position, Timestamp t, u8 clicks = 1,
                                         WindowId window = {}, DeviceId device = {});
[[nodiscard]] InputEvent makeWheel(Vec2 delta, Vec2 position, Timestamp t, WindowId window = {}, DeviceId device = {});
[[nodiscard]] InputEvent makeGamepadButton(bool down, u8 slot, GamepadButton b, Timestamp t, DeviceId device = {});
[[nodiscard]] InputEvent makeGamepadAxis(u8 slot, GamepadAxis a, f32 value, Timestamp t, DeviceId device = {});
[[nodiscard]] InputEvent makeTouch(EventType phase, u64 touchId, Vec2 position, Timestamp t, f32 pressure = 1.f,
                                   WindowId window = {}, DeviceId device = {});
[[nodiscard]] InputEvent makePen(EventType type, const PenSample& s, Timestamp t, WindowId window = {}, DeviceId device = {});
[[nodiscard]] InputEvent makeFocus(bool gained, WindowId window, Timestamp t);
[[nodiscard]] InputEvent makeDeviceEvent(bool connected, DeviceId device, DeviceType type, Timestamp t, u8 gamepadSlot = 0xFF,
                                         GamepadKind kind = GamepadKind::Unknown);

// 텍스트를 25 바이트 조각 이벤트로 나눈다 (코드 포인트 경계). out 은 지우지 않고 뒤에 붙인다. 빈 문자열 → 이벤트 1 개 (빈 조각).
// 반환: 만든 이벤트 수
template <class Sink>
usize splitTextEvents(EventType type, std::string_view utf8, Timestamp t, WindowId window, Sink&& sink,
                      i16 cursor = -1, u16 targetStart = 0, u16 targetLength = 0) {
    usize produced = 0;
    usize pos = 0;
    do {
        usize take = utf8.size() - pos;
        if (take > kEventTextBytes) {
            take = kEventTextBytes;
            // 코드 포인트 중간에서 자르지 않는다 (이어지는 바이트 10xxxxxx 앞까지 물린다).
            // 잘못된 UTF-8 (이어지는 바이트만 계속) 이면 그냥 자른다 — 무한 반복 방지
            usize cut = take;
            while (cut > 0 && (static_cast<u8>(utf8[pos + cut]) & 0xC0u) == 0x80u) {
                --cut;
            }
            if (cut > 0) {
                take = cut;
            }
        }
        InputEvent e;
        e.type = type;
        e.timestamp = t;
        e.window = window;
        e.payload.text.cursor = cursor;
        e.payload.text.targetStart = targetStart;
        e.payload.text.targetLength = targetLength;
        e.payload.text.length = static_cast<u8>(take);
        if (take > 0) {
            std::memcpy(e.payload.text.bytes, utf8.data() + pos, take);
        }
        pos += take;
        if (pos < utf8.size()) {
            e.flags |= kFlagTextMore;
        }
        sink(e);
        ++produced;
    } while (pos < utf8.size());
    return produced;
}

} // namespace afferoryta
