// C ABI 구현. 모든 함수는 예외를 밖으로 내지 않는다 (guard).
#include <afferoryta/ffi/afferoryta.h>

#include <cstring>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <vector>

#include <afferoryta/core/Version.hpp>
#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/HeadlessBackend.hpp>
#include <afferoryta/platform/Platform.hpp>
#include <afferoryta/recording/Recording.hpp>
#include <afferoryta/serialization/InputProfile.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>
#if defined(_WIN32)
#include <afferoryta/platform/Win32Backend.hpp>
#endif

using namespace afferoryta;

static_assert(sizeof(afferoryta_event) == sizeof(InputEvent), "afferoryta_event must match InputEvent");
static_assert(offsetof(afferoryta_event, payload) == offsetof(InputEvent, payload));
static_assert(offsetof(afferoryta_event, type) == offsetof(InputEvent, type));
static_assert(offsetof(afferoryta_event, flags) == offsetof(InputEvent, flags));
static_assert(sizeof(afferoryta_key_payload) == sizeof(KeyPayload));
static_assert(offsetof(afferoryta_key_payload, scancode) == offsetof(KeyPayload, scancode));
static_assert(offsetof(afferoryta_key_payload, logical) == offsetof(KeyPayload, logical));
static_assert(sizeof(afferoryta_text_payload) == sizeof(TextPayload));
static_assert(offsetof(afferoryta_text_payload, bytes) == offsetof(TextPayload, bytes));

struct afferoryta_context {
    explicit afferoryta_context(InputSystemConfig cfg) : input(std::move(cfg)) {}

    InputSystem input;
    ContextId defaultContext;
    std::string lastError;
    usize eventCursor = 0;
    u32 source = AFFERORYTA_SOURCE_FRAME;
    Timestamp manualTime = 0;
#if defined(_WIN32)
    Win32Backend* win32 = nullptr;
#endif
    std::unique_ptr<VirtualKeyboard> vkb;
    std::unique_ptr<VirtualMouse> vmouse;
    std::vector<std::unique_ptr<VirtualGamepad>> vpads;
    Recorder recorder;
    std::optional<Replayer> replayer;
    afferoryta_event_callback callback = nullptr;
    void* callbackUser = nullptr;
    Subscription callbackSub;

    [[nodiscard]] const InputSnapshot& snap() const noexcept {
        return source == AFFERORYTA_SOURCE_TICK ? input.tick() : input.frame();
    }
    [[nodiscard]] ActionMap& map() { return input.contexts().map(defaultContext); }
    [[nodiscard]] const ActionMap& map() const { return input.contexts().map(defaultContext); }
    [[nodiscard]] const ActionState& state() const { return input.contexts().state(defaultContext); }
};

namespace {

afferoryta_result toResult(ErrorCode c) noexcept {
    switch (c) {
    case ErrorCode::InvalidArgument:
    case ErrorCode::ValidationFailed:
        return AFFERORYTA_ERROR_INVALID_ARGUMENT;
    case ErrorCode::NotFound:
        return AFFERORYTA_ERROR_NOT_FOUND;
    case ErrorCode::Unsupported:
        return AFFERORYTA_ERROR_UNSUPPORTED;
    case ErrorCode::OutOfMemory:
        return AFFERORYTA_ERROR_OUT_OF_MEMORY;
    case ErrorCode::VersionMismatch:
        return AFFERORYTA_ERROR_VERSION_MISMATCH;
    case ErrorCode::ParseError:
        return AFFERORYTA_ERROR_PARSE;
    case ErrorCode::IoError:
    case ErrorCode::PermissionDenied:
        return AFFERORYTA_ERROR_IO;
    case ErrorCode::AlreadyExists:
        return AFFERORYTA_ERROR_ALREADY_EXISTS;
    case ErrorCode::OutOfRange:
        return AFFERORYTA_ERROR_OUT_OF_RANGE;
    default:
        return AFFERORYTA_ERROR_INTERNAL;
    }
}

afferoryta_result fail(afferoryta_context* ctx, afferoryta_result r, std::string_view msg) noexcept {
    if (ctx) {
        try {
            ctx->lastError.assign(msg);
        } catch (...) {
        }
    }
    return r;
}

afferoryta_result fromStatus(afferoryta_context* ctx, const Status& st) noexcept {
    if (st) {
        return AFFERORYTA_OK;
    }
    return fail(ctx, toResult(st.error().code), st.error().message);
}

template <class F>
afferoryta_result guard(afferoryta_context* ctx, F&& f) noexcept {
    if (!ctx) {
        return AFFERORYTA_ERROR_INVALID_ARGUMENT;
    }
    try {
        return f();
    } catch (const std::bad_alloc&) {
        return fail(ctx, AFFERORYTA_ERROR_OUT_OF_MEMORY, "out of memory");
    } catch (const std::exception& e) {
        return fail(ctx, AFFERORYTA_ERROR_INTERNAL, e.what());
    } catch (...) {
        return fail(ctx, AFFERORYTA_ERROR_INTERNAL, "unknown exception");
    }
}

size_t copyOut(std::string_view s, char* buffer, size_t capacity) noexcept {
    if (buffer && capacity > 0) {
        const size_t n = s.size() < capacity - 1 ? s.size() : capacity - 1;
        if (n > 0) { // 빈 string_view 의 data() 는 널일 수 있다 — memcpy 는 길이가 0 이어도 널을 받지 않는다
            std::memcpy(buffer, s.data(), n);
        }
        buffer[n] = '\0';
    }
    return s.size();
}

ActionId actionOf(u32 id) noexcept { return id == 0 ? ActionId{} : ActionId{id - 1}; }

bool validAction(const afferoryta_context* ctx, u32 id) noexcept { return id != 0 && id - 1 < ctx->map().size(); }

Timestamp manualClock(void* user) noexcept { return static_cast<afferoryta_context*>(user)->manualTime; }

afferoryta_event toC(const InputEvent& e) noexcept {
    afferoryta_event c;
    std::memcpy(&c, &e, sizeof(c));
    return c;
}

std::filesystem::path pathFromUtf8(const char* p) {
    return std::filesystem::path(std::u8string_view(reinterpret_cast<const char8_t*>(p)));
}

VirtualGamepad* padAt(afferoryta_context* ctx, u32 slot) noexcept {
    for (auto& p : ctx->vpads) {
        if (p && p->slot() == slot) {
            return p.get();
        }
    }
    return nullptr;
}

} // namespace

extern "C" {

uint32_t afferoryta_get_c_api_version(void) { return AFFERORYTA_C_API_VERSION; }

void afferoryta_get_version(afferoryta_version* out) {
    if (out) {
        out->major = AFFERORYTA_VERSION_MAJOR;
        out->minor = AFFERORYTA_VERSION_MINOR;
        out->patch = AFFERORYTA_VERSION_PATCH;
        out->c_api = AFFERORYTA_C_API_VERSION;
    }
}

const char* afferoryta_result_name(afferoryta_result r) {
    switch (r) {
    case AFFERORYTA_OK:
        return "OK";
    case AFFERORYTA_ERROR_INVALID_ARGUMENT:
        return "InvalidArgument";
    case AFFERORYTA_ERROR_NOT_FOUND:
        return "NotFound";
    case AFFERORYTA_ERROR_UNSUPPORTED:
        return "Unsupported";
    case AFFERORYTA_ERROR_OUT_OF_MEMORY:
        return "OutOfMemory";
    case AFFERORYTA_ERROR_INTERNAL:
        return "Internal";
    case AFFERORYTA_ERROR_VERSION_MISMATCH:
        return "VersionMismatch";
    case AFFERORYTA_ERROR_PARSE:
        return "Parse";
    case AFFERORYTA_ERROR_IO:
        return "IO";
    case AFFERORYTA_ERROR_ALREADY_EXISTS:
        return "AlreadyExists";
    case AFFERORYTA_ERROR_OUT_OF_RANGE:
        return "OutOfRange";
    }
    return "Unknown";
}

size_t afferoryta_last_error(const afferoryta_context* ctx, char* buffer, size_t capacity) {
    return ctx ? copyOut(ctx->lastError, buffer, capacity) : copyOut("", buffer, capacity);
}

afferoryta_result afferoryta_context_create(const afferoryta_context_desc* desc, afferoryta_context** out_ctx) {
    if (!out_ctx) {
        return AFFERORYTA_ERROR_INVALID_ARGUMENT;
    }
    *out_ctx = nullptr;
    if (desc && desc->struct_size < sizeof(uint32_t) * 3) {
        return AFFERORYTA_ERROR_VERSION_MISMATCH;
    }
    try {
        InputSystemConfig cfg;
        if (desc && desc->queue_capacity != 0) {
            cfg.queue.capacity = desc->queue_capacity;
        }
        auto ctx = std::make_unique<afferoryta_context>(std::move(cfg));
        const bool headless = desc && (desc->flags & AFFERORYTA_CONTEXT_HEADLESS);
        std::unique_ptr<InputBackend> backend = headless ? std::make_unique<HeadlessBackend>() : createDefaultBackend();
#if defined(_WIN32)
        if (!headless) {
            ctx->win32 = static_cast<Win32Backend*>(backend.get());
        }
#endif
        if (auto st = ctx->input.setBackend(std::move(backend)); !st) {
            return toResult(st.error().code);
        }
        ctx->defaultContext = ctx->input.contexts().create({.name = "default"}, ActionMap("default"));
        ctx->input.contexts().push(ctx->defaultContext);
        *out_ctx = ctx.release();
        return AFFERORYTA_OK;
    } catch (const std::bad_alloc&) {
        return AFFERORYTA_ERROR_OUT_OF_MEMORY;
    } catch (...) {
        return AFFERORYTA_ERROR_INTERNAL;
    }
}

void afferoryta_context_destroy(afferoryta_context* ctx) {
    if (!ctx) {
        return;
    }
    try {
        ctx->callbackSub.reset();
        ctx->vpads.clear();
        ctx->vkb.reset();
        ctx->vmouse.reset();
        delete ctx;
    } catch (...) {
    }
}

uint64_t afferoryta_now(const afferoryta_context* ctx) { return ctx ? ctx->input.now() : monotonicNow(); }

void afferoryta_set_manual_time(afferoryta_context* ctx, uint64_t now_ns) {
    if (!ctx) {
        return;
    }
    ctx->manualTime = now_ns;
    if (now_ns == 0) {
        ctx->input.setClock(nullptr, nullptr);
    } else {
        ctx->input.setClock(&manualClock, ctx);
    }
}

// --- 창 ---

afferoryta_result afferoryta_window_register(afferoryta_context* ctx, uint32_t kind, void* handle, void* display, float content_scale,
                                             uint32_t* out_window) {
    return guard(ctx, [&] {
        if (!out_window || kind > AFFERORYTA_WINDOW_OTHER) {
            return fail(ctx, AFFERORYTA_ERROR_INVALID_ARGUMENT, "bad window kind or null out_window");
        }
        WindowDesc d;
        d.native.kind = static_cast<NativeWindowKind>(kind);
        d.native.handle = handle;
        d.native.display = display;
        d.metrics.contentScale = content_scale > 0.f ? content_scale : 1.f;
        auto r = ctx->input.registerWindow(d);
        if (!r) {
            return fail(ctx, toResult(r.error().code), r.error().message);
        }
        *out_window = r->value;
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_window_unregister(afferoryta_context* ctx, uint32_t window) {
    return guard(ctx, [&] { return fromStatus(ctx, ctx->input.unregisterWindow(WindowId{window})); });
}

afferoryta_result afferoryta_win32_handle_message(afferoryta_context* ctx, void* hwnd, uint32_t message, uintptr_t wparam,
                                                  intptr_t lparam, afferoryta_bool* out_handled, intptr_t* out_result) {
    return guard(ctx, [&] {
        if (out_handled) {
            *out_handled = 0;
        }
#if defined(_WIN32)
        if (!ctx->win32) {
            return fail(ctx, AFFERORYTA_ERROR_UNSUPPORTED, "context has no Win32 backend");
        }
        const Win32MessageResult r = ctx->win32->handleMessage({hwnd, message, wparam, lparam});
        if (out_handled) {
            *out_handled = r.handled ? 1 : 0;
        }
        if (out_result) {
            *out_result = r.result;
        }
        return AFFERORYTA_OK;
#else
        (void)hwnd;
        (void)message;
        (void)wparam;
        (void)lparam;
        (void)out_result;
        return fail(ctx, AFFERORYTA_ERROR_UNSUPPORTED, "Win32 backend is only available on Windows");
#endif
    });
}

// --- 갱신 ---

afferoryta_result afferoryta_update(afferoryta_context* ctx, uint64_t frame_end_ns) {
    return guard(ctx, [&] {
        ctx->input.update(frame_end_ns);
        ctx->eventCursor = 0;
        if (ctx->recorder.recording()) {
            ctx->recorder.record(std::span<const InputEvent>(ctx->input.frameEvents()));
        }
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_consume_tick(afferoryta_context* ctx, uint64_t tick_end_ns) {
    return guard(ctx, [&] {
        const InputSnapshot& t = ctx->input.consumeTick(tick_end_ns);
        if (ctx->recorder.recording()) {
            ctx->recorder.markTick(t.index, t.end);
        }
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_set_poll_source(afferoryta_context* ctx, uint32_t source) {
    return guard(ctx, [&] {
        if (source > AFFERORYTA_SOURCE_TICK) {
            return fail(ctx, AFFERORYTA_ERROR_INVALID_ARGUMENT, "bad source");
        }
        if (ctx->input.frameIndex() != 0 || ctx->input.tickIndex() != 0) {
            // 갱신 방식은 InputSystem 설정이라 처음에만 바꿀 수 있다
            if (source != ctx->source) {
                return fail(ctx, AFFERORYTA_ERROR_INVALID_ARGUMENT, "poll source must be set before the first update");
            }
        }
        ctx->source = source;
        // 액션 갱신 시점을 맞춘다
        ctx->input.setActionUpdateMode(source == AFFERORYTA_SOURCE_TICK ? ActionUpdateMode::Tick : ActionUpdateMode::Frame);
        return AFFERORYTA_OK;
    });
}

void afferoryta_release_all(afferoryta_context* ctx) {
    if (ctx) {
        try {
            ctx->input.releaseAll();
        } catch (...) {
        }
    }
}

// --- 키 · 마우스 · 패드 ---

uint32_t afferoryta_key_from_name(const char* name) {
    if (!name) {
        return 0u;
    }
    const auto k = keyFromName(name);
    return k ? static_cast<uint32_t>(*k) : 0u;
}

const char* afferoryta_key_name(uint32_t key) {
    if (key >= kKeyCount) {
        return "Unknown";
    }
    return keyName(static_cast<Key>(key)).data(); // 정적 NUL 종료 문자열 (Key.cpp 의 표)
}

afferoryta_bool afferoryta_key_is_down(const afferoryta_context* ctx, uint32_t key) {
    return ctx && key < kKeyCount && ctx->snap().keyboard.down(static_cast<Key>(key));
}
afferoryta_bool afferoryta_key_was_pressed(const afferoryta_context* ctx, uint32_t key) {
    return ctx && key < kKeyCount && ctx->snap().keyboard.pressed(static_cast<Key>(key));
}
afferoryta_bool afferoryta_key_was_released(const afferoryta_context* ctx, uint32_t key) {
    return ctx && key < kKeyCount && ctx->snap().keyboard.released(static_cast<Key>(key));
}
uint32_t afferoryta_key_modifiers(const afferoryta_context* ctx) { return ctx ? ctx->snap().keyboard.modifiers().bits : 0u; }

afferoryta_bool afferoryta_mouse_button_is_down(const afferoryta_context* ctx, uint32_t button) {
    return ctx && button < kMouseButtonCount && ctx->snap().mouse.down(static_cast<MouseButton>(button));
}
afferoryta_bool afferoryta_mouse_button_was_pressed(const afferoryta_context* ctx, uint32_t button) {
    return ctx && button < kMouseButtonCount && ctx->snap().mouse.pressed(static_cast<MouseButton>(button));
}

static void out2(Vec2 v, float* x, float* y) noexcept {
    if (x) {
        *x = v.x;
    }
    if (y) {
        *y = v.y;
    }
}
void afferoryta_mouse_get_position(const afferoryta_context* ctx, float* x, float* y) { out2(ctx ? ctx->snap().mouse.position : Vec2{}, x, y); }
void afferoryta_mouse_get_delta(const afferoryta_context* ctx, float* x, float* y) { out2(ctx ? ctx->snap().mouse.delta : Vec2{}, x, y); }
void afferoryta_mouse_get_raw_delta(const afferoryta_context* ctx, float* x, float* y) {
    out2(ctx ? ctx->snap().mouse.rawDelta : Vec2{}, x, y);
}
void afferoryta_mouse_get_wheel(const afferoryta_context* ctx, float* x, float* y) { out2(ctx ? ctx->snap().mouse.wheel : Vec2{}, x, y); }

afferoryta_result afferoryta_cursor_set_mode(afferoryta_context* ctx, uint32_t window, uint32_t mode) {
    return guard(ctx, [&] {
        if (mode > AFFERORYTA_CURSOR_LOCKED) {
            return fail(ctx, AFFERORYTA_ERROR_INVALID_ARGUMENT, "bad cursor mode");
        }
        return fromStatus(ctx, ctx->input.setCursorMode(WindowId{window}, static_cast<CursorMode>(mode)));
    });
}

afferoryta_bool afferoryta_gamepad_is_connected(const afferoryta_context* ctx, uint32_t slot) {
    return ctx && slot < kMaxGamepads && ctx->snap().gamepads[slot].connected;
}
afferoryta_bool afferoryta_gamepad_button_is_down(const afferoryta_context* ctx, uint32_t slot, uint32_t button) {
    return ctx && slot < kMaxGamepads && button < kGamepadButtonCount && ctx->snap().gamepads[slot].down(static_cast<GamepadButton>(button));
}
afferoryta_bool afferoryta_gamepad_button_was_pressed(const afferoryta_context* ctx, uint32_t slot, uint32_t button) {
    return ctx && slot < kMaxGamepads && button < kGamepadButtonCount &&
           ctx->snap().gamepads[slot].wasPressed(static_cast<GamepadButton>(button));
}
float afferoryta_gamepad_get_axis(const afferoryta_context* ctx, uint32_t slot, uint32_t axis) {
    if (!ctx || slot >= kMaxGamepads || axis >= kGamepadAxisCount) {
        return 0.f;
    }
    return ctx->snap().gamepads[slot].axes[axis];
}

afferoryta_result afferoryta_gamepad_rumble(afferoryta_context* ctx, uint32_t slot, float low, float high, uint32_t duration_ms) {
    return guard(ctx, [&] {
        if (slot >= kMaxGamepads) {
            return fail(ctx, AFFERORYTA_ERROR_OUT_OF_RANGE, "slot out of range");
        }
        const HapticEffect e = HapticEffect::rumble(low, high, milliseconds(duration_ms));
        return fromStatus(ctx, ctx->input.haptics().play(static_cast<u8>(slot), e, ctx->input.now()));
    });
}

// --- 액션 ---

afferoryta_result afferoryta_action_add(afferoryta_context* ctx, const char* name, uint32_t type, uint32_t* out_action) {
    return guard(ctx, [&] {
        if (!name || !*name || type > AFFERORYTA_ACTION_AXIS3D || !out_action) {
            return fail(ctx, AFFERORYTA_ERROR_INVALID_ARGUMENT, "bad action name/type");
        }
        const ActionId id = ctx->map().addAction(name, static_cast<ActionType>(type));
        *out_action = id.value + 1;
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_action_find(const afferoryta_context* ctx, const char* name, uint32_t* out_action) {
    if (!ctx || !name || !out_action) {
        return AFFERORYTA_ERROR_INVALID_ARGUMENT;
    }
    const ActionId id = ctx->map().find(name);
    *out_action = id.valid() ? id.value + 1 : 0;
    return id.valid() ? AFFERORYTA_OK : AFFERORYTA_ERROR_NOT_FOUND;
}

afferoryta_result afferoryta_action_bind(afferoryta_context* ctx, uint32_t action, const char* binding) {
    return guard(ctx, [&] {
        if (!validAction(ctx, action) || !binding) {
            return fail(ctx, AFFERORYTA_ERROR_INVALID_ARGUMENT, "bad action or binding");
        }
        auto b = parseBinding(binding);
        if (!b) {
            return fail(ctx, toResult(b.error().code), b.error().message);
        }
        return fromStatus(ctx, ctx->map().addBinding(actionOf(action), *b));
    });
}

afferoryta_result afferoryta_action_clear_bindings(afferoryta_context* ctx, uint32_t action) {
    return guard(ctx, [&] {
        if (!validAction(ctx, action)) {
            return fail(ctx, AFFERORYTA_ERROR_INVALID_ARGUMENT, "bad action");
        }
        return fromStatus(ctx, ctx->map().setBindings(actionOf(action), {}));
    });
}

afferoryta_bool afferoryta_action_is_down(const afferoryta_context* ctx, uint32_t action) {
    return ctx && action != 0 && ctx->state().down(actionOf(action));
}
afferoryta_bool afferoryta_action_was_pressed(const afferoryta_context* ctx, uint32_t action) {
    return ctx && action != 0 && ctx->state().pressed(actionOf(action));
}
afferoryta_bool afferoryta_action_was_released(const afferoryta_context* ctx, uint32_t action) {
    return ctx && action != 0 && ctx->state().released(actionOf(action));
}
afferoryta_bool afferoryta_action_triggered(const afferoryta_context* ctx, uint32_t action) {
    return ctx && action != 0 && ctx->state().triggered(actionOf(action));
}

afferoryta_result afferoryta_action_get_value(const afferoryta_context* ctx, uint32_t action, float* x, float* y, float* z) {
    if (!ctx || !validAction(ctx, action)) {
        return AFFERORYTA_ERROR_INVALID_ARGUMENT;
    }
    const Vec3 v = ctx->state().value(actionOf(action));
    if (x) {
        *x = v.x;
    }
    if (y) {
        *y = v.y;
    }
    if (z) {
        *z = v.z;
    }
    return AFFERORYTA_OK;
}

size_t afferoryta_profile_save(const afferoryta_context* ctx, afferoryta_bool only_modified, char* buffer, size_t capacity) {
    if (!ctx) {
        return copyOut("", buffer, capacity);
    }
    try {
        const InputProfile p = captureProfile("default", {&ctx->map()}, only_modified != 0);
        return copyOut(writeProfile(p), buffer, capacity);
    } catch (...) {
        return copyOut("", buffer, capacity);
    }
}

afferoryta_result afferoryta_profile_load(afferoryta_context* ctx, const char* text) {
    return guard(ctx, [&] {
        if (!text) {
            return fail(ctx, AFFERORYTA_ERROR_INVALID_ARGUMENT, "null text");
        }
        std::vector<std::string> warnings;
        auto p = parseProfile(text, &warnings);
        if (!p) {
            return fail(ctx, toResult(p.error().code), p.error().message);
        }
        const ProfileApplyReport r = applyProfile(*p, {&ctx->map()});
        if (!r.warnings.empty() || !warnings.empty()) {
            ctx->lastError = !r.warnings.empty() ? r.warnings.front() : warnings.front(); // 경고 — 실패는 아니다
        }
        return AFFERORYTA_OK;
    });
}

void afferoryta_action_save_defaults(afferoryta_context* ctx) {
    if (ctx) {
        ctx->map().saveAsDefaults();
    }
}
void afferoryta_action_reset_defaults(afferoryta_context* ctx) {
    if (ctx) {
        try {
            ctx->map().resetToDefaults();
        } catch (...) {
        }
    }
}

// --- 이벤트 ---

size_t afferoryta_poll_events(afferoryta_context* ctx, afferoryta_event* out, size_t capacity) {
    if (!ctx || !out) {
        return 0;
    }
    const auto& ev = ctx->input.frameEvents();
    size_t n = 0;
    while (n < capacity && ctx->eventCursor < ev.size()) {
        out[n++] = toC(ev[ctx->eventCursor++]);
    }
    return n;
}

afferoryta_result afferoryta_post_event(afferoryta_context* ctx, const afferoryta_event* e, uint64_t* out_sequence) {
    return guard(ctx, [&] {
        if (!e || e->type >= static_cast<u8>(EventType::Count)) {
            return fail(ctx, AFFERORYTA_ERROR_INVALID_ARGUMENT, "bad event");
        }
        InputEvent ie;
        std::memcpy(static_cast<void*>(&ie), e, sizeof(ie));
        ie.sequence = 0;
        const u64 seq = ctx->input.post(ie);
        if (out_sequence) {
            *out_sequence = seq;
        }
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_set_event_callback(afferoryta_context* ctx, afferoryta_event_callback cb, void* user_data) {
    return guard(ctx, [&] {
        ctx->callbackSub.reset();
        ctx->callback = cb;
        ctx->callbackUser = user_data;
        if (cb) {
            ctx->callbackSub = ctx->input.events().subscribe(EventFilter::all(), [ctx](const InputEvent& e) {
                const afferoryta_event c = toC(e);
                ctx->callback(&c, ctx->callbackUser);
                return EventReply{};
            });
        }
        return AFFERORYTA_OK;
    });
}

// --- 텍스트 ---

afferoryta_result afferoryta_text_input_start(afferoryta_context* ctx, uint32_t window) {
    return guard(ctx, [&] { return fromStatus(ctx, ctx->input.startTextInput(WindowId{window})); });
}
void afferoryta_text_input_stop(afferoryta_context* ctx) {
    if (ctx) {
        try {
            ctx->input.stopTextInput();
        } catch (...) {
        }
    }
}
afferoryta_result afferoryta_text_input_set_rect(afferoryta_context* ctx, float x, float y, float w, float h) {
    return guard(ctx, [&] { return fromStatus(ctx, ctx->input.setTextInputRect(Rect{x, y, w, h})); });
}
size_t afferoryta_text_get_frame(const afferoryta_context* ctx, char* buffer, size_t capacity) {
    return copyOut(ctx ? ctx->input.frameText() : std::string_view{}, buffer, capacity);
}
size_t afferoryta_text_get_composition(const afferoryta_context* ctx, char* buffer, size_t capacity, int32_t* out_cursor) {
    if (!ctx || !ctx->input.text().composing()) {
        if (out_cursor) {
            *out_cursor = -1;
        }
        return copyOut("", buffer, capacity);
    }
    const CompositionState& c = ctx->input.text().composition();
    if (out_cursor) {
        *out_cursor = c.cursor;
    }
    return copyOut(c.text, buffer, capacity);
}

// --- 가상 장치 ---

afferoryta_result afferoryta_virtual_key(afferoryta_context* ctx, uint32_t key, afferoryta_bool down) {
    return guard(ctx, [&] {
        if (key == 0 || key >= kKeyCount) {
            return fail(ctx, AFFERORYTA_ERROR_INVALID_ARGUMENT, "bad key");
        }
        if (!ctx->vkb) {
            ctx->vkb = std::make_unique<VirtualKeyboard>(ctx->input);
        }
        if (down) {
            ctx->vkb->press(static_cast<Key>(key));
        } else {
            ctx->vkb->release(static_cast<Key>(key));
        }
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_virtual_text(afferoryta_context* ctx, const char* utf8) {
    return guard(ctx, [&] {
        if (!utf8) {
            return fail(ctx, AFFERORYTA_ERROR_INVALID_ARGUMENT, "null text");
        }
        if (!ctx->vkb) {
            ctx->vkb = std::make_unique<VirtualKeyboard>(ctx->input);
        }
        ctx->vkb->typeText(utf8);
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_virtual_mouse_move(afferoryta_context* ctx, float dx, float dy) {
    return guard(ctx, [&] {
        if (!ctx->vmouse) {
            ctx->vmouse = std::make_unique<VirtualMouse>(ctx->input);
        }
        ctx->vmouse->moveBy({dx, dy});
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_virtual_mouse_button(afferoryta_context* ctx, uint32_t button, afferoryta_bool down) {
    return guard(ctx, [&] {
        if (button >= kMouseButtonCount) {
            return fail(ctx, AFFERORYTA_ERROR_INVALID_ARGUMENT, "bad button");
        }
        if (!ctx->vmouse) {
            ctx->vmouse = std::make_unique<VirtualMouse>(ctx->input);
        }
        if (down) {
            ctx->vmouse->press(static_cast<MouseButton>(button));
        } else {
            ctx->vmouse->release(static_cast<MouseButton>(button));
        }
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_virtual_gamepad_connect(afferoryta_context* ctx, uint32_t* out_slot) {
    return guard(ctx, [&] {
        auto pad = std::make_unique<VirtualGamepad>(ctx->input);
        const u8 slot = pad->slot();
        if (slot == 0xFF) {
            return fail(ctx, AFFERORYTA_ERROR_OUT_OF_RANGE, "all gamepad slots are in use");
        }
        if (out_slot) {
            *out_slot = slot;
        }
        ctx->vpads.push_back(std::move(pad));
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_virtual_gamepad_button(afferoryta_context* ctx, uint32_t slot, uint32_t button, afferoryta_bool down) {
    return guard(ctx, [&] {
        VirtualGamepad* p = padAt(ctx, slot);
        if (!p || button >= kGamepadButtonCount) {
            return fail(ctx, AFFERORYTA_ERROR_NOT_FOUND, "no virtual gamepad in slot or bad button");
        }
        if (down) {
            p->press(static_cast<GamepadButton>(button));
        } else {
            p->release(static_cast<GamepadButton>(button));
        }
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_virtual_gamepad_axis(afferoryta_context* ctx, uint32_t slot, uint32_t axis, float value) {
    return guard(ctx, [&] {
        VirtualGamepad* p = padAt(ctx, slot);
        if (!p || axis >= kGamepadAxisCount) {
            return fail(ctx, AFFERORYTA_ERROR_NOT_FOUND, "no virtual gamepad in slot or bad axis");
        }
        p->setAxis(static_cast<GamepadAxis>(axis), value);
        return AFFERORYTA_OK;
    });
}

// --- 기록 · 재생 ---

afferoryta_result afferoryta_recording_start(afferoryta_context* ctx, const char* application) {
    return guard(ctx, [&] {
        RecordingHeader h;
        h.application = application ? application : "";
        h.startTime = ctx->input.now();
        h.profile = writeProfile(captureProfile("default", {&ctx->map()}, false));
        ctx->recorder.begin(std::move(h));
        for (const DeviceInfo* d : ctx->input.devices().list()) {
            ctx->recorder.addDevice(*d);
        }
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_recording_stop(afferoryta_context* ctx, const char* path) {
    return guard(ctx, [&] {
        Recording r = ctx->recorder.finish();
        if (!path) {
            return AFFERORYTA_OK;
        }
        return fromStatus(ctx, saveRecording(pathFromUtf8(path), r));
    });
}

afferoryta_result afferoryta_replay_load(afferoryta_context* ctx, const char* path) {
    return guard(ctx, [&] {
        if (!path) {
            return fail(ctx, AFFERORYTA_ERROR_INVALID_ARGUMENT, "null path");
        }
        auto r = loadRecording(pathFromUtf8(path));
        if (!r) {
            return fail(ctx, toResult(r.error().code), r.error().message);
        }
        ctx->replayer.emplace(std::move(*r), ReplayTiming::Rebase);
        ctx->replayer->start(ctx->input.now());
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_replay_advance(afferoryta_context* ctx, uint64_t delta_ns, afferoryta_bool* out_done) {
    return guard(ctx, [&] {
        if (!ctx->replayer) {
            return fail(ctx, AFFERORYTA_ERROR_NOT_FOUND, "no replay loaded");
        }
        ctx->replayer->advance(static_cast<Duration>(delta_ns), [&](const InputEvent& e) {
            if (e.type != EventType::TickBoundary && e.type != EventType::DeviceConnected && e.type != EventType::DeviceDisconnected) {
                ctx->input.post(e);
            }
        });
        if (out_done) {
            *out_done = ctx->replayer->done() ? 1 : 0;
        }
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_replay_set_speed(afferoryta_context* ctx, double speed) {
    return guard(ctx, [&] {
        if (!ctx->replayer) {
            return fail(ctx, AFFERORYTA_ERROR_NOT_FOUND, "no replay loaded");
        }
        ctx->replayer->setSpeed(speed);
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_replay_seek(afferoryta_context* ctx, uint64_t offset_ns) {
    return guard(ctx, [&] {
        if (!ctx->replayer) {
            return fail(ctx, AFFERORYTA_ERROR_NOT_FOUND, "no replay loaded");
        }
        ctx->replayer->seek(static_cast<Duration>(offset_ns));
        return AFFERORYTA_OK;
    });
}

afferoryta_result afferoryta_replay_set_paused(afferoryta_context* ctx, afferoryta_bool paused) {
    return guard(ctx, [&] {
        if (!ctx->replayer) {
            return fail(ctx, AFFERORYTA_ERROR_NOT_FOUND, "no replay loaded");
        }
        if (paused) {
            ctx->replayer->pause();
        } else {
            ctx->replayer->resume();
        }
        return AFFERORYTA_OK;
    });
}

// --- v0.2 확장 API ---

afferoryta_result afferoryta_post_events_batch(afferoryta_context* ctx, const afferoryta_event* events, size_t count,
                                               uint64_t* out_last_sequence, size_t* out_queued) {
    if (!ctx || (count > 0 && !events)) {
        return AFFERORYTA_ERROR_INVALID_ARGUMENT;
    }
    try {
        usize queued = 0;
        u64 lastSeq = 0;
        if (count > 0) {
            // afferoryta_event 와 InputEvent 의 크기 · 배치가 동일함을 static_assert 로 보장함
            std::vector<InputEvent> buf(count);
            std::memcpy(static_cast<void*>(buf.data()), events, count * sizeof(InputEvent));
            lastSeq = ctx->input.postBatch(buf, &queued);
        }
        if (out_last_sequence) {
            *out_last_sequence = lastSeq;
        }
        if (out_queued) {
            *out_queued = queued;
        }
        return AFFERORYTA_OK;
    } catch (const std::bad_alloc&) {
        return AFFERORYTA_ERROR_OUT_OF_MEMORY;
    } catch (...) {
        return AFFERORYTA_ERROR_INTERNAL;
    }
}

afferoryta_result afferoryta_backend_get_info(const afferoryta_context* ctx, afferoryta_backend_info* out_info) {
    if (!ctx || !out_info || out_info->struct_size < sizeof(afferoryta_backend_info)) {
        return AFFERORYTA_ERROR_INVALID_ARGUMENT;
    }
    const uint32_t sz = out_info->struct_size;
    std::memset(out_info, 0, sizeof(afferoryta_backend_info));
    out_info->struct_size = sz;
    if (const InputBackend* b = ctx->input.backend()) {
        out_info->is_native = b->isNativeBackend() ? 1 : 0;
        out_info->permission_state = static_cast<uint32_t>(b->permissionState());
        out_info->capabilities = b->capabilities().bits();
        copyOut(b->name(), out_info->name, sizeof(out_info->name));
        copyOut(b->diagnosticMessage(), out_info->diagnostic, sizeof(out_info->diagnostic));
    } else {
        copyOut("none", out_info->name, sizeof(out_info->name));
    }
    return AFFERORYTA_OK;
}

size_t afferoryta_device_count(const afferoryta_context* ctx) {
    return ctx ? ctx->input.devices().count() : 0;
}

afferoryta_result afferoryta_device_get_info(const afferoryta_context* ctx, size_t index, afferoryta_device_info* out_info) {
    if (!ctx || !out_info || out_info->struct_size < sizeof(afferoryta_device_info)) {
        return AFFERORYTA_ERROR_INVALID_ARGUMENT;
    }
    try {
        const auto list = ctx->input.devices().list();
        if (index >= list.size()) {
            return AFFERORYTA_ERROR_OUT_OF_RANGE;
        }
        const DeviceInfo* d = list[index];
        const uint32_t sz = out_info->struct_size;
        std::memset(out_info, 0, sizeof(afferoryta_device_info));
        out_info->struct_size = sz;
        out_info->id = d->id.value;
        out_info->type = static_cast<uint32_t>(d->type);
        out_info->vendor_id = d->vendorId;
        out_info->product_id = d->productId;
        out_info->capabilities = d->capabilities.bits();
        out_info->is_virtual = d->isVirtual ? 1 : 0;
        copyOut(d->name, out_info->name, sizeof(out_info->name));
        copyOut(d->backend, out_info->backend, sizeof(out_info->backend));
        return AFFERORYTA_OK;
    } catch (...) {
        return AFFERORYTA_ERROR_INTERNAL;
    }
}

uint64_t afferoryta_snapshot_version(const afferoryta_context* ctx, uint32_t source) {
    if (!ctx) {
        return 0;
    }
    return source == AFFERORYTA_SOURCE_TICK ? ctx->input.tickSnapshotVersion() : ctx->input.frameSnapshotVersion();
}

afferoryta_result afferoryta_snapshot_read(const afferoryta_context* ctx, uint32_t source, afferoryta_snapshot_info* out_info) {
    if (!ctx || !out_info || out_info->struct_size < sizeof(afferoryta_snapshot_info)) {
        return AFFERORYTA_ERROR_INVALID_ARGUMENT;
    }
    if (source != AFFERORYTA_SOURCE_FRAME && source != AFFERORYTA_SOURCE_TICK) {
        return AFFERORYTA_ERROR_INVALID_ARGUMENT;
    }
    InputSnapshot snap;
    if (source == AFFERORYTA_SOURCE_TICK) {
        ctx->input.readTickSnapshot(snap);
    } else {
        ctx->input.readFrameSnapshot(snap);
    }
    const uint32_t sz = out_info->struct_size;
    std::memset(out_info, 0, sizeof(afferoryta_snapshot_info));
    out_info->struct_size = sz;
    out_info->focus_window = snap.focusWindow.value;
    out_info->index = snap.index;
    out_info->version = snap.version;
    out_info->start_ns = snap.start;
    out_info->end_ns = snap.end;
    out_info->first_sequence = snap.firstSequence;
    out_info->last_sequence = snap.lastSequence;
    out_info->event_count = snap.eventCount;
    out_info->text_event_count = snap.textEventCount;
    out_info->has_focus = snap.hasFocus ? 1 : 0;
    out_info->is_tick = snap.isTick ? 1 : 0;
    out_info->overflowed = snap.overflowed ? 1 : 0;
    return AFFERORYTA_OK;
}

afferoryta_result afferoryta_diagnostics_get(const afferoryta_context* ctx, afferoryta_diagnostics_info* out_info) {
    if (!ctx || !out_info || out_info->struct_size < sizeof(afferoryta_diagnostics_info)) {
        return AFFERORYTA_ERROR_INVALID_ARGUMENT;
    }
    try {
        const InputSystemStats st = ctx->input.stats();
        const uint32_t sz = out_info->struct_size;
        std::memset(out_info, 0, sizeof(afferoryta_diagnostics_info));
        out_info->struct_size = sz;
        out_info->pushed = st.queue.pushed;
        out_info->coalesced = st.queue.coalesced;
        out_info->dropped_lossy = st.queue.droppedLossy;
        out_info->dropped_critical = st.queue.droppedCritical;
        out_info->processed = st.processed;
        out_info->consumed = st.consumed;
        out_info->tick_applied = st.tickApplied;
        out_info->overflow_resets = st.overflowResets;
        out_info->queue_capacity = st.queueCapacity;
        out_info->queue_usage = st.queueUsage;
        out_info->device_count = st.deviceCount;
        out_info->estimated_memory_bytes = st.estimatedMemoryBytes;
        out_info->last_poll_ns = st.lastPollTimeNs;
        out_info->last_update_ns = st.lastUpdateTimeNs;
        out_info->last_snapshot_ns = st.lastSnapshotTimeNs;
        out_info->last_action_eval_ns = st.lastActionEvalTimeNs;
        return AFFERORYTA_OK;
    } catch (...) {
        return AFFERORYTA_ERROR_INTERNAL;
    }
}

} // extern "C"
