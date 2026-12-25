#include <afferoryta/input/InputSystem.hpp>

#include <algorithm>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {

bool isGamepadType(DeviceType t) noexcept {
    return t == DeviceType::Gamepad || t == DeviceType::Joystick || t == DeviceType::SteeringWheel || t == DeviceType::FlightStick;
}

} // namespace

InputSystem::InputSystem(InputSystemConfig config)
    : m_config(std::move(config)), m_queue(m_config.queue), m_front(m_config.queue), m_frame(m_config.snapshot),
      m_tick(m_config.snapshot) {
    m_pending.reserve(m_config.pendingReserve);
    m_frameEvents.reserve(m_config.pendingReserve);
    m_tick.mutableSnapshot().isTick = true;
    if (m_config.actionUpdate == ActionUpdateMode::Tick) {
        enableTicks();
    }
}

void InputSystem::setActionUpdateMode(ActionUpdateMode mode) noexcept {
    m_config.actionUpdate = mode;
    if (mode == ActionUpdateMode::Tick) {
        enableTicks();
    }
}

void InputSystem::enableTicks() noexcept {
    if (m_tickUsed) {
        return;
    }
    m_tickUsed = true;
    m_tickCursor = m_frameCursor; // 아직 프레임이 처리하지 않은 이벤트부터 (이미 지나간 이벤트는 compact 가 버렸다)
    m_lastTickEnd = m_lastFrameEnd;
}

InputSystem::~InputSystem() {
    if (m_backend) {
        m_haptics.stopAll();
        for (const WindowInfo& w : m_windows) {
            m_backend->unregisterWindow(w.id);
        }
        m_backend->detach();
    }
}

// --- 백엔드 ---

Status InputSystem::setBackend(std::unique_ptr<InputBackend> backend) {
    if (m_backend) {
        m_haptics.stopAll();
        for (const WindowInfo& w : m_windows) {
            m_backend->unregisterWindow(w.id);
        }
        m_backend->detach();
        m_haptics.setBackend(nullptr);
        m_backend.reset();
    }
    if (!backend) {
        return {};
    }
    if (auto st = backend->attach(*this); !st) {
        return st;
    }
    for (const WindowInfo& w : m_windows) {
        if (auto st = backend->registerWindow(w.id, w.native); !st) {
            backend->detach();
            return st;
        }
    }
    m_backend = std::move(backend);
    m_haptics.setBackend(m_backend.get());
    return {};
}

CapabilitySet InputSystem::capabilities() const noexcept { return m_backend ? m_backend->capabilities() : CapabilitySet{}; }

// --- 창 ---

Result<WindowId> InputSystem::registerWindow(const WindowDesc& desc) {
    WindowInfo info;
    info.id = WindowId{m_nextWindow++};
    info.native = desc.native;
    info.metrics = desc.metrics;
    info.name = desc.name;
    if (m_backend) {
        if (auto st = m_backend->registerWindow(info.id, info.native); !st) {
            return std::unexpected(st.error());
        }
    }
    m_windows.push_back(std::move(info));
    return m_windows.back().id;
}

Status InputSystem::unregisterWindow(WindowId id) {
    auto it = std::find_if(m_windows.begin(), m_windows.end(), [&](const WindowInfo& w) { return w.id == id; });
    if (it == m_windows.end()) {
        return makeError(ErrorCode::NotFound, "window not registered");
    }
    if (m_textActive && m_textWindow == id) {
        stopTextInput();
    }
    if (m_backend) {
        m_backend->unregisterWindow(id);
    }
    m_windows.erase(it);
    if (m_focus == id) {
        // 포커스 창이 사라짐 = 포커스 잃음 (눌린 키가 고정되지 않게)
        post(makeFocus(false, id, 0));
    }
    return {};
}

WindowInfo* InputSystem::windowMut(WindowId id) noexcept {
    for (WindowInfo& w : m_windows) {
        if (w.id == id) {
            return &w;
        }
    }
    return nullptr;
}

const WindowInfo* InputSystem::window(WindowId id) const noexcept {
    for (const WindowInfo& w : m_windows) {
        if (w.id == id) {
            return &w;
        }
    }
    return nullptr;
}

Status InputSystem::setWindowMetrics(WindowId id, const WindowMetrics& metrics) {
    WindowInfo* w = windowMut(id);
    if (!w) {
        return makeError(ErrorCode::NotFound, "window not registered");
    }
    w->metrics = metrics;
    return {};
}

WindowId InputSystem::findWindow(const void* nativeHandle) const noexcept {
    for (const WindowInfo& w : m_windows) {
        if (w.native.handle == nativeHandle) {
            return w.id;
        }
    }
    return {};
}

// --- 받기 ---

u64 InputSystem::post(const InputEvent& e) { return m_queue.push(e); }

u64 InputSystem::postBatch(std::span<const InputEvent> events, usize* outQueued) {
    return m_queue.pushBatch(events, outQueued);
}

u64 InputSystem::postText(EventType type, std::string_view utf8, WindowId window, Timestamp t, i16 cursor, u16 targetStart,
                          u16 targetLength) {
    if (t == 0) {
        t = now();
    }
    u64 last = 0;
    splitTextEvents(
        type, utf8, t, window, [&](const InputEvent& e) { last = m_queue.push(e); }, cursor, targetStart, targetLength);
    return last;
}

void InputSystem::setClock(ClockFn fn, void* user) noexcept {
    m_clock = fn;
    m_clockUser = user;
    m_queue.setClock(fn, user);
}

Timestamp InputSystem::now() const noexcept { return m_clock ? m_clock(m_clockUser) : monotonicNow(); }

// --- 장치 ---

DeviceId InputSystem::connectDevice(DeviceInfo info, Timestamp t) {
    if (t == 0) {
        t = now();
    }
    const DeviceType type = info.type;
    const std::string key = info.persistentKey;
    const u16 vendor = info.vendorId;
    const DeviceId id = m_devices.connect(std::move(info), t);
    if (!id.valid()) {
        return id;
    }
    u8 slot = 0xFF;
    u8 player = 0;
    GamepadKind kind = GamepadKind::Unknown;
    if (isGamepadType(type)) {
        for (u8 i = 0; i < kMaxGamepads; ++i) {
            if (!m_padSlots[i].valid()) {
                slot = i;
                m_padSlots[i] = id;
                break;
            }
        }
        if (slot != 0xFF) {
            player = m_players.assign(id, key);
        }
        kind = gamepadKindFromVendor(vendor);
    }
    InputEvent e = makeDeviceEvent(true, id, type, t, slot, kind);
    e.payload.device.player = player;
    m_queue.push(e);
    return id;
}

bool InputSystem::disconnectDevice(DeviceId id, Timestamp t) {
    const DeviceInfo* info = m_devices.find(id);
    if (!info) {
        return false;
    }
    if (t == 0) {
        t = now();
    }
    const u8 slot = gamepadSlotOf(id);
    InputEvent e = makeDeviceEvent(false, id, info->type, t, slot);
    if (slot != 0xFF) {
        (void)m_haptics.stop(slot);
        m_padSlots[slot] = DeviceId{};
    }
    m_players.release(id);
    m_devices.disconnect(id);
    m_queue.push(e);
    return true;
}

u8 InputSystem::gamepadSlotOf(DeviceId id) const noexcept {
    if (!id.valid()) {
        return 0xFF;
    }
    for (u8 i = 0; i < kMaxGamepads; ++i) {
        if (m_padSlots[i] == id) {
            return i;
        }
    }
    return 0xFF;
}

// --- 갱신 ---

bool InputSystem::blockedByText(const InputEvent& e) const noexcept {
    if (!m_textActive || !m_config.textInputBlocksKeys || e.type != EventType::KeyDown) {
        return false;
    }
    const usize k = static_cast<usize>(e.payload.key.key);
    return k >= kKeyCount || !m_config.textInputPassKeys.test(k);
}

void InputSystem::handleFocus(const InputEvent& e) {
    if (e.type == EventType::FocusGained) {
        if (WindowInfo* old = windowMut(m_focus)) {
            old->focused = false;
        }
        m_focus = e.window;
        if (WindowInfo* w = windowMut(e.window)) {
            w->focused = true;
        }
    } else if (e.type == EventType::FocusLost) {
        if (!e.window.valid() || e.window == m_focus) {
            if (WindowInfo* w = windowMut(m_focus)) {
                w->focused = false;
            }
            m_focus = WindowId{};
            // 조합 중이던 문자열: 백엔드가 확정 (CPS_COMPLETE) 을 먼저 보냈으면 남지 않는다. 남았으면 취소.
            if (m_textActive) {
                m_text.reset();
            }
            m_haptics.stopAll(); // 백그라운드에서 진동이 계속되지 않게
        }
    } else if (e.type == EventType::WindowResized) {
        if (WindowInfo* w = windowMut(e.window)) {
            w->metrics.physicalSize = e.payload.resize.physicalSize;
            if (e.payload.resize.contentScale > 0.f) {
                w->metrics.contentScale = e.payload.resize.contentScale;
            }
            w->metrics.screenOrigin = e.payload.resize.screenOrigin;
        }
    }
}

void InputSystem::processNew(InputEvent& e) {
    // 1) 구독자 (UI 위젯 · 편집기 · 디버그 콘솔 …) — 소비하면 게임 (스냅샷 · 액션) 에 누름이 들어가지 않는다
    if (m_dispatcher.dispatch(e)) {
        e.flags = static_cast<u8>(e.flags | kFlagConsumed);
        ++m_stats.consumed;
    }
    // 2) 텍스트 입력 중 키 누름은 게임에 보내지 않는다 (구독자 · 편집기는 위에서 이미 봤다)
    if (blockedByText(e)) {
        e.flags = static_cast<u8>(e.flags | kFlagConsumed);
    }
    // 3) 텍스트 · 조합
    if (isTextEvent(e.type)) {
        if (m_textActive && (!m_textWindow.valid() || !e.window.valid() || e.window == m_textWindow)) {
            m_text.apply(e);
        }
    }
    handleFocus(e);
    m_frame.apply(e);
    m_frameEvents.push_back(e);
    ++m_stats.processed;
}

void InputSystem::update(Timestamp frameEnd) {
    const bool diag = m_config.enableDiagnostics;
    const Timestamp tUpdateStart = diag ? monotonicNow() : 0;
    if (frameEnd == 0) {
        frameEnd = now();
    }
    if (m_backend) {
        const Timestamp tPollStart = diag ? monotonicNow() : 0;
        m_backend->poll(frameEnd);
        if (diag) {
            m_stats.lastPollTimeNs = elapsed(tPollStart, monotonicNow());
        }
    } else if (diag) {
        m_stats.lastPollTimeNs = 0;
    }
    m_haptics.update(frameEnd);

    const Timestamp tSnapStart = diag ? monotonicNow() : 0;
    m_queue.swapOut(m_front);
    const bool overflowed = m_front.takeOverflowed();
    m_front.drain([&](const InputEvent& e) { m_pending.push_back(e); });
    m_stats.pendingHighWater = std::max(m_stats.pendingHighWater, m_pending.size());

    m_prevFrame = m_frame.snapshot();
    m_frame.beginInterval(++m_frameIndex, m_lastFrameEnd);
    m_frame.mutableSnapshot().isTick = false;
    m_text.beginFrame();
    m_frameEvents.clear();
    if (overflowed) {
        // 중요한 이벤트 (Up 등) 를 잃었다 — 눌린 채 고정되지 않게 모두 뗀다
        m_frame.markOverflowed(frameEnd);
        m_tickOverflowPending = true;
        ++m_stats.overflowResets;
    }

    while (m_frameCursor < m_pending.size()) {
        InputEvent& e = m_pending[m_frameCursor];
        if (e.timestamp > frameEnd) {
            break; // 다음 프레임 (순서를 지키기 위해 여기서 멈춘다)
        }
        processNew(e);
        ++m_frameCursor;
    }
    m_frame.endInterval(std::max(frameEnd, m_frame.snapshot().end));
    m_lastFrameEnd = m_frame.snapshot().end;
    m_publishedFrame.publish(m_frame.snapshot());
    if (diag) {
        m_stats.lastSnapshotTimeNs = elapsed(tSnapStart, monotonicNow());
    }

    if (m_config.actionUpdate == ActionUpdateMode::Frame) {
        const Timestamp tActStart = diag ? monotonicNow() : 0;
        m_contexts.setFocusWindow(m_focus);
        m_contexts.update(m_frame.snapshot());
        if (diag) {
            m_stats.lastActionEvalTimeNs = elapsed(tActStart, monotonicNow());
        }
    }
    compact();
    if (diag) {
        m_stats.lastUpdateTimeNs = elapsed(tUpdateStart, monotonicNow());
    }
}

const InputSnapshot& InputSystem::consumeTick(Timestamp tickEnd) {
    enableTicks(); // 처음 부르면 지금부터 (그 전 이벤트는 이미 버렸다 — 미리 켜려면 enableTicks)
    m_prevTick = m_tick.snapshot();
    m_tick.beginInterval(++m_tickIndex, m_lastTickEnd);
    m_tick.mutableSnapshot().isTick = true;
    if (m_tickOverflowPending) {
        m_tick.markOverflowed(tickEnd);
        m_tickOverflowPending = false;
    }
    // 프레임 경로 (구독자 · 소비) 를 이미 지난 이벤트만 틱에 들어간다
    while (m_tickCursor < m_frameCursor) {
        const InputEvent& e = m_pending[m_tickCursor];
        if (e.timestamp > tickEnd) {
            break;
        }
        m_tick.apply(e);
        ++m_tickCursor;
        ++m_stats.tickApplied;
    }
    m_tick.endInterval(tickEnd);
    m_lastTickEnd = tickEnd;
    m_publishedTick.publish(m_tick.snapshot());
    if (m_config.actionUpdate == ActionUpdateMode::Tick) {
        const bool diag = m_config.enableDiagnostics;
        const Timestamp tActStart = diag ? monotonicNow() : 0;
        m_contexts.setFocusWindow(m_focus);
        m_contexts.update(m_tick.snapshot());
        if (diag) {
            m_stats.lastActionEvalTimeNs = elapsed(tActStart, monotonicNow());
        }
    }
    compact();
    return m_tick.snapshot();
}

void InputSystem::compact() {
    usize done = m_tickUsed ? std::min(m_frameCursor, m_tickCursor) : m_frameCursor;
    // 틱이 멈춘 채로 (시뮬레이션 일시 정지) 보류 목록이 끝없이 자라지 않게: 한도를 넘으면 틱 쪽을 넘침으로 처리
    const usize limit = std::max<usize>(m_config.queue.maxCapacity, 1024);
    if (m_tickUsed && m_pending.size() > limit && m_tickCursor < m_frameCursor) {
        m_tickCursor = m_frameCursor;
        m_tickOverflowPending = true;
        done = std::min(m_frameCursor, m_tickCursor);
    }
    if (done == 0) {
        return;
    }
    m_pending.erase(m_pending.begin(), m_pending.begin() + static_cast<std::ptrdiff_t>(done));
    m_frameCursor -= done;
    if (m_tickUsed) {
        m_tickCursor -= done;
    }
}

void InputSystem::releaseAll() {
    const Timestamp t = now();
    m_frame.releaseAll(t);
    m_tick.releaseAll(t);
    m_publishedFrame.publish(m_frame.snapshot());
    m_publishedTick.publish(m_tick.snapshot());
    m_contexts.releaseAll(t);
    m_haptics.stopAll();
}

// --- 텍스트 입력 ---

Status InputSystem::startTextInput(WindowId window, TextInputClient* client) {
    if (window.valid() && !this->window(window)) {
        return makeError(ErrorCode::NotFound, "window not registered");
    }
    if (m_backend) {
        auto st = m_backend->setTextInputEnabled(window, true);
        if (!st && st.error().code != ErrorCode::Unsupported) {
            return st;
        }
    }
    if (m_textActive && m_textWindow != window) {
        m_text.reset();
    }
    m_text.setClient(client);
    m_textActive = true;
    m_textWindow = window;
    return {};
}

void InputSystem::stopTextInput() {
    if (!m_textActive) {
        return;
    }
    if (m_backend) {
        (void)m_backend->setTextInputEnabled(m_textWindow, false);
    }
    m_text.reset();
    m_text.setClient(nullptr);
    m_textActive = false;
    m_textWindow = WindowId{};
}

Status InputSystem::setTextInputRect(Rect rect) {
    if (!m_textActive) {
        return makeError(ErrorCode::InvalidArgument, "text input is not active");
    }
    if (!m_backend) {
        return makeError(ErrorCode::Unsupported, "no backend");
    }
    return m_backend->setTextInputRect(m_textWindow, rect);
}

const KeyboardLayout& InputSystem::keyboardLayout() const noexcept {
    if (m_backend) {
        if (const KeyboardLayout* l = m_backend->keyboardLayout()) {
            return *l;
        }
    }
    return m_defaultLayout;
}

// --- 커서 ---

Status InputSystem::setCursorMode(WindowId id, CursorMode mode) {
    WindowInfo* w = windowMut(id);
    if (!w) {
        return makeError(ErrorCode::NotFound, "window not registered");
    }
    if (!m_backend) {
        return makeError(ErrorCode::Unsupported, "no backend");
    }
    if (auto st = m_backend->setCursorMode(id, mode); !st) {
        return st;
    }
    w->cursorMode = mode;
    return {};
}

CursorMode InputSystem::cursorMode(WindowId id) const noexcept {
    const WindowInfo* w = window(id);
    return w ? w->cursorMode : CursorMode::Normal;
}

InputSystemStats InputSystem::stats() const {
    InputSystemStats s = m_stats;
    s.queue = m_queue.stats();
    s.queueCapacity = m_queue.capacity();
    s.queueUsage = m_queue.pending();
    s.deviceCount = m_devices.count();
    s.estimatedMemoryBytes = sizeof(InputSystem) + (s.queueCapacity + m_front.capacity()) * sizeof(InputEvent) +
                             (m_pending.capacity() + m_frameEvents.capacity()) * sizeof(InputEvent);
    return s;
}

} // namespace afferoryta
