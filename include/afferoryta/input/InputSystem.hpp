#pragma once
// InputSystem (Input 모듈): 이벤트 받기 → 구독자 → 텍스트 → 스냅샷 (프레임 · 고정 틱) → 컨텍스트 · 액션 의 중심.
//
//   InputSystem input;
//   input.setBackend(createDefaultBackend());           // Platform 모듈 (없으면 이벤트를 직접 post)
//   auto win = input.registerWindow({.native = {NativeWindowKind::Win32, hwnd}, .metrics = metrics});
//   // 프레임마다:
//   input.update();                                     // 이벤트 처리, 프레임 스냅샷 · 컨텍스트 갱신
//   if (input.frame().keyboard.pressed(Key::Space)) …
//   // 고정 틱 (렌더 FPS 와 무관):
//   while (accumulator >= dt) { const InputSnapshot& t = input.consumeTick(tickEnd); … }
//
// 실행 모델 (docs/THREADING.md):
//   - post(): 아무 스레드 (mutex 하나, 짧게). sequence 를 받은 순서로 붙인다 → 이벤트 순서 = sequence 순서.
//   - 그 밖의 모든 함수: 입력 스레드 하나 (update 를 부르는 스레드). 구독 콜백도 그 스레드에서 update 안에서 불린다.
//   - update(frameEnd): 큐를 통째로 바꿔 꺼내 (swap, 복사 없음) 보류 목록에 붙이고, 처음 보는 이벤트를 sequence 순서로
//     구독자 (EventDispatcher) → 텍스트 조립기 → 프레임 스냅샷 에 적용한다. 구독자가 소비하면 kFlagConsumed 가 붙어
//     스냅샷 · 액션에 누름 · 움직임이 들어가지 않는다 (뗌은 들어간다).
//   - consumeTick(tickEnd): 보류 목록에서 timestamp ≤ tickEnd 인 이벤트를 틱 스냅샷에 적용한다. 프레임과 틱은 같은 이벤트를
//     각자 한 번씩 본다 (누락 · 중복 없음, sequence 로 확인). 둘 다 본 이벤트만 보류 목록에서 지운다.
//     틱을 쓰지 않으면 (consumeTick 을 한 번도 안 부르면) 보류 목록은 프레임마다 비워진다.
// 큐 넘침: 손실 가능 이벤트 (이동 · 축) 는 합치거나 버린다. 중요한 이벤트 (키 · 버튼 · 연결) 를 잃으면 모든 입력을 떼고
//   snapshot.overflowed 를 켠다 (stats() 로 손실 수). 자세한 정책: EventQueue.hpp.
// 할당: 등록 · 구독 · 큐 증가 (Grow) · 텍스트 조각 합치기에서만. 평상시 update 는 할당이 없다 (보류 목록은 예약해 둔다).

#include <memory>
#include <span>
#include <string>
#include <vector>

#include <afferoryta/context/InputContext.hpp>
#include <afferoryta/device/Device.hpp>
#include <afferoryta/event/ConcurrentEventQueue.hpp>
#include <afferoryta/event/EventDispatcher.hpp>
#include <afferoryta/event/InputSnapshot.hpp>
#include <afferoryta/event/SnapshotBuffer.hpp>
#include <afferoryta/gamepad/GamepadMapping.hpp>
#include <afferoryta/haptic/Haptic.hpp>
#include <afferoryta/input/InputBackend.hpp>
#include <afferoryta/text_input/TextInput.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

enum class ActionUpdateMode : u8 {
    Frame = 0, // update() 가 컨텍스트 · 액션을 프레임 스냅샷으로 갱신
    Tick,      // consumeTick() 이 틱 스냅샷으로 갱신 (시뮬레이션이 액션을 소비)
    Manual,    // 애플리케이션이 contexts().update(snapshot) 을 직접 부른다
};

struct InputSystemConfig {
    EventQueueConfig queue{};
    SnapshotBuilderConfig snapshot{};
    ActionUpdateMode actionUpdate = ActionUpdateMode::Frame;
    // 텍스트 입력 중에는 키 누름을 게임 (스냅샷 · 액션) 에 보내지 않는다. passKeys 는 예외 (예: Escape 로 콘솔 닫기)
    bool textInputBlocksKeys = true;
    KeySet textInputPassKeys = defaultTextPassKeys();
    usize pendingReserve = 4096;
    // false 로 설정하면 update/poll/action 타이밍 계측 오버헤드를 생략한다
    bool enableDiagnostics = true;

    [[nodiscard]] static KeySet defaultTextPassKeys() noexcept {
        KeySet s;
        s.set(static_cast<usize>(Key::Escape));
        return s;
    }
};

struct WindowDesc {
    NativeWindow native{};
    WindowMetrics metrics{};
    std::string name{};
};

struct WindowInfo {
    WindowId id;
    NativeWindow native{};
    WindowMetrics metrics{};
    std::string name;
    CursorMode cursorMode = CursorMode::Normal;
    bool focused = false;
};

struct InputSystemStats {
    EventQueueStats queue{};
    u64 processed = 0;            // 구독자 · 프레임 스냅샷까지 간 이벤트
    u64 consumed = 0;             // 구독자가 소비한 이벤트
    u64 tickApplied = 0;          // 틱 스냅샷에 적용한 이벤트
    u64 overflowResets = 0;       // 큐 넘침으로 입력을 모두 뗀 횟수
    usize pendingHighWater = 0;
    usize queueCapacity = 0;      // 현재 이벤트 큐 용량 (이벤트 수)
    usize queueUsage = 0;         // 현재 큐에 대기 중인 이벤트 수
    usize deviceCount = 0;        // 현재 연결된 장치 수
    usize estimatedMemoryBytes = 0; // InputSystem 주요 내부 버퍼 추정 메모리 (바이트)
    Duration lastPollTimeNs = 0;        // 마지막 백엔드 poll() 소요 시간 (ns)
    Duration lastUpdateTimeNs = 0;      // 마지막 update() 전체 소요 시간 (ns)
    Duration lastSnapshotTimeNs = 0;    // 마지막 스냅샷 구축 + 게시 소요 시간 (ns)
    Duration lastActionEvalTimeNs = 0;  // 마지막 액션/컨텍스트 평가 소요 시간 (ns)
};

class InputSystem {
public:
    explicit InputSystem(InputSystemConfig config = {});
    ~InputSystem();
    InputSystem(const InputSystem&) = delete;
    InputSystem& operator=(const InputSystem&) = delete;

    // --- 백엔드 ---
    Status setBackend(std::unique_ptr<InputBackend> backend);
    [[nodiscard]] InputBackend* backend() const noexcept { return m_backend.get(); }
    [[nodiscard]] CapabilitySet capabilities() const noexcept;

    // --- 창 (Window Registration) ---
    Result<WindowId> registerWindow(const WindowDesc& desc);
    Status unregisterWindow(WindowId id);
    Status setWindowMetrics(WindowId id, const WindowMetrics& metrics);
    [[nodiscard]] const WindowInfo* window(WindowId id) const noexcept;
    [[nodiscard]] WindowId findWindow(const void* nativeHandle) const noexcept;
    [[nodiscard]] WindowId focusWindow() const noexcept { return m_focus; }
    [[nodiscard]] const std::vector<WindowInfo>& windows() const noexcept { return m_windows; }

    // --- 이벤트 받기 (아무 스레드) ---
    // 반환: 붙은 sequence (버려지면 0). timestamp 가 0 이면 지금 시각 (setClock).
    u64 post(const InputEvent& e);
    // 여러 이벤트를 단일 락으로 한 번에 제출한다 (고빈도 마우스 · 다중 생산자 경합 절감).
    u64 postBatch(std::span<const InputEvent> events, usize* outQueued = nullptr);
    // 텍스트 · 조합 문자열을 조각 이벤트로 나눠 보낸다. 반환: 마지막 sequence
    u64 postText(EventType type, std::string_view utf8, WindowId window, Timestamp t = 0, i16 cursor = -1,
                 u16 targetStart = 0, u16 targetLength = 0);
    using ClockFn = ConcurrentEventQueue::ClockFn;
    void setClock(ClockFn fn, void* user) noexcept;
    [[nodiscard]] Timestamp now() const noexcept;

    // --- 장치 (입력 스레드) ---
    // 등록하고 DeviceConnected 이벤트를 보낸다. 게임패드면 슬롯 (0..7) 과 플레이어 번호를 배정한다.
    DeviceId connectDevice(DeviceInfo info, Timestamp t = 0);
    bool disconnectDevice(DeviceId id, Timestamp t = 0);
    [[nodiscard]] const DeviceRegistry& devices() const noexcept { return m_devices; }
    // 게임패드 슬롯 (없으면 0xFF)
    [[nodiscard]] u8 gamepadSlotOf(DeviceId id) const noexcept;
    [[nodiscard]] DeviceId gamepadDevice(u8 slot) const noexcept { return slot < kMaxGamepads ? m_padSlots[slot] : DeviceId{}; }
    [[nodiscard]] PlayerSlots& players() noexcept { return m_players; }
    [[nodiscard]] GamepadMappingDatabase& gamepadMappings() noexcept { return m_mappings; }

    // --- 갱신 ---
    // frameEnd: 이 프레임에 넣을 마지막 시각 (0 = now()). 그보다 나중 이벤트는 다음 프레임으로.
    void update(Timestamp frameEnd = 0);
    const InputSnapshot& consumeTick(Timestamp tickEnd);
    [[nodiscard]] const InputSnapshot& frame() const noexcept { return m_frame.snapshot(); }
    [[nodiscard]] const InputSnapshot& previousFrame() const noexcept { return m_prevFrame; }
    [[nodiscard]] const InputSnapshot& tick() const noexcept { return m_tick.snapshot(); }
    [[nodiscard]] const InputSnapshot& previousTick() const noexcept { return m_prevTick; }
    [[nodiscard]] u64 frameIndex() const noexcept { return m_frameIndex; }
    [[nodiscard]] u64 tickIndex() const noexcept { return m_tickIndex; }
    // --- 멀티스레드 읽기 안전 스냅샷 조회 (아무 스레드: 렌더 · 시뮬레이션 · UI 스레드) ---
    // update() / consumeTick() 이 게시한 최신 불변 스냅샷을 힙 할당 없이 복사한다.
    u64 readFrameSnapshot(InputSnapshot& out) const noexcept { return m_publishedFrame.read(out); }
    [[nodiscard]] bool readFrameSnapshotIfNewer(u64 lastSeenVersion, InputSnapshot& out) const noexcept {
        return m_publishedFrame.readIfNewer(lastSeenVersion, out);
    }
    [[nodiscard]] u64 frameSnapshotVersion() const noexcept { return m_publishedFrame.version(); }
    u64 readTickSnapshot(InputSnapshot& out) const noexcept { return m_publishedTick.read(out); }
    [[nodiscard]] bool readTickSnapshotIfNewer(u64 lastSeenVersion, InputSnapshot& out) const noexcept {
        return m_publishedTick.readIfNewer(lastSeenVersion, out);
    }
    [[nodiscard]] u64 tickSnapshotVersion() const noexcept { return m_publishedTick.version(); }
    // 모든 입력을 뗀다 (애플리케이션이 일시 정지 · 장면 전환할 때)
    void releaseAll();

    // --- 이벤트 구독 · 컨텍스트 · 액션 ---
    [[nodiscard]] EventDispatcher& events() noexcept { return m_dispatcher; }
    [[nodiscard]] ContextStack& contexts() noexcept { return m_contexts; }
    [[nodiscard]] const ContextStack& contexts() const noexcept { return m_contexts; }
    // 이 프레임에 처리한 이벤트 (구독 대신 훑어보기 — 진단 · 기록용). 다음 update 까지 유효.
    [[nodiscard]] const std::vector<InputEvent>& frameEvents() const noexcept { return m_frameEvents; }

    // --- 텍스트 입력 (게임 입력과 별개) ---
    Status startTextInput(WindowId window, TextInputClient* client = nullptr);
    void stopTextInput();
    Status setTextInputRect(Rect rect);
    [[nodiscard]] bool textInputActive() const noexcept { return m_textActive; }
    [[nodiscard]] WindowId textInputWindow() const noexcept { return m_textWindow; }
    [[nodiscard]] std::string_view frameText() const noexcept { return m_text.frameText(); }
    [[nodiscard]] const TextInputAssembler& text() const noexcept { return m_text; }
    [[nodiscard]] const KeyboardLayout& keyboardLayout() const noexcept;

    // --- 커서 · 햅틱 ---
    Status setCursorMode(WindowId window, CursorMode mode);
    [[nodiscard]] CursorMode cursorMode(WindowId window) const noexcept;
    [[nodiscard]] HapticController& haptics() noexcept { return m_haptics; }

    [[nodiscard]] InputSystemStats stats() const;
    [[nodiscard]] const InputSystemConfig& config() const noexcept { return m_config; }
    // 컨텍스트 · 액션을 어느 스냅샷으로 갱신할지 (다음 update/consumeTick 부터)
    // Tick 이면 지금부터 틱 경로가 이벤트를 보관한다 (첫 consumeTick 전에 처리된 프레임의 이벤트도 틱이 받는다)
    void setActionUpdateMode(ActionUpdateMode mode) noexcept;
    // 틱 경로를 미리 켠다 (ActionUpdateMode 가 Frame 이어도 consumeTick 을 쓸 애플리케이션 — 첫 틱 전 이벤트를 잃지 않는다)
    void enableTicks() noexcept;

private:
    void processNew(InputEvent& e);
    void handleFocus(const InputEvent& e);
    [[nodiscard]] bool blockedByText(const InputEvent& e) const noexcept;
    void compact();
    WindowInfo* windowMut(WindowId id) noexcept;

    InputSystemConfig m_config;
    ConcurrentEventQueue m_queue;
    EventQueue m_front;
    std::vector<InputEvent> m_pending;     // 아직 틱이 보지 않은 이벤트 (틱을 쓸 때)
    std::vector<InputEvent> m_frameEvents; // 이 프레임에 처리한 이벤트
    usize m_tickCursor = 0;
    bool m_tickUsed = false;
    usize m_frameCursor = 0;
    bool m_tickOverflowPending = false;

    SnapshotBuilder m_frame;
    SnapshotBuilder m_tick;
    InputSnapshot m_prevFrame;
    InputSnapshot m_prevTick;
    ImmutableSnapshotBuffer m_publishedFrame;
    ImmutableSnapshotBuffer m_publishedTick;
    u64 m_frameIndex = 0;
    u64 m_tickIndex = 0;
    Timestamp m_lastFrameEnd = 0;
    Timestamp m_lastTickEnd = 0;

    EventDispatcher m_dispatcher;
    ContextStack m_contexts;
    TextInputAssembler m_text;
    bool m_textActive = false;
    WindowId m_textWindow;
    UsQwertyLayout m_defaultLayout;

    std::unique_ptr<InputBackend> m_backend;
    HapticController m_haptics;
    DeviceRegistry m_devices;
    PlayerSlots m_players;
    GamepadMappingDatabase m_mappings;
    std::array<DeviceId, kMaxGamepads> m_padSlots{};

    std::vector<WindowInfo> m_windows;
    u32 m_nextWindow = 1;
    WindowId m_focus;

    ClockFn m_clock = nullptr;
    void* m_clockUser = nullptr;
    InputSystemStats m_stats;
};

} // namespace afferoryta
