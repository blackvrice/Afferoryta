/*
 * Afferoryta C ABI (FFI 모듈) — C · Nova · C# · Rust · Python · Lua 에서 쓰는 안정 경계.
 *
 * 규칙
 *   - C++ 객체 · STL · 예외는 이 경계를 넘지 않는다. 모든 함수는 noexcept (내부 예외는 AFFERORYTA_ERROR_INTERNAL 로 바뀐다).
 *   - 자료형: 고정 폭 정수, IEEE float, afferoryta_bool = uint8_t (0/1), 문자열 = UTF-8 NUL 종료 (입력) /
 *     호출자 버퍼 + 길이 (출력: 필요한 바이트 수를 돌려주고, 버퍼가 작으면 잘라서 NUL 을 붙인다).
 *   - 핸들: afferoryta_context* (불투명). 창 · 액션 · 장치는 uint32_t ID (0 = 없음).
 *   - 수명: afferoryta_context_create 로 만들고 afferoryta_context_destroy 로 없앤다. 컨텍스트가 돌려준 포인터
 *     (afferoryta_key_name 등의 정적 문자열 제외) 는 없다.
 *   - 스레드: 컨텍스트 하나는 스레드 하나 (만든 스레드 = update 를 부르는 스레드). 예외: afferoryta_post_event 는 아무 스레드.
 *     서로 다른 컨텍스트는 서로 다른 스레드에서 써도 된다.
 *   - 버전: AFFERORYTA_C_API_VERSION 은 이 헤더의 버전. 실행 중 라이브러리의 값은 afferoryta_get_c_api_version().
 *     같은 메이저 안에서는 함수 · 열거값을 끝에 더하기만 한다 (기존 값 · 구조체 배치는 바꾸지 않는다).
 *     구조체 입력은 struct_size 를 첫 필드로 둔다 (뒤에 필드가 더해져도 옛 호출자가 동작).
 */
#ifndef AFFERORYTA_FFI_AFFERORYTA_H
#define AFFERORYTA_FFI_AFFERORYTA_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#if defined(AFFERORYTA_C_BUILDING)
#define AFFERORYTA_C_API __declspec(dllexport)
#elif defined(AFFERORYTA_C_SHARED)
#define AFFERORYTA_C_API __declspec(dllimport)
#else
#define AFFERORYTA_C_API
#endif
#else
#if defined(AFFERORYTA_C_BUILDING)
#define AFFERORYTA_C_API __attribute__((visibility("default")))
#else
#define AFFERORYTA_C_API
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define AFFERORYTA_C_API_VERSION 2u

typedef uint8_t afferoryta_bool;
typedef struct afferoryta_context afferoryta_context;

typedef enum afferoryta_result {
    AFFERORYTA_OK = 0,
    AFFERORYTA_ERROR_INVALID_ARGUMENT = 1,
    AFFERORYTA_ERROR_NOT_FOUND = 2,
    AFFERORYTA_ERROR_UNSUPPORTED = 3,
    AFFERORYTA_ERROR_OUT_OF_MEMORY = 4,
    AFFERORYTA_ERROR_INTERNAL = 5,
    AFFERORYTA_ERROR_VERSION_MISMATCH = 6,
    AFFERORYTA_ERROR_PARSE = 7,
    AFFERORYTA_ERROR_IO = 8,
    AFFERORYTA_ERROR_ALREADY_EXISTS = 9,
    AFFERORYTA_ERROR_OUT_OF_RANGE = 10
} afferoryta_result;

typedef struct afferoryta_version {
    uint32_t major;
    uint32_t minor;
    uint32_t patch;
    uint32_t c_api;
} afferoryta_version;

/* ------------------------------------------------------------ 버전 · 오류 */
AFFERORYTA_C_API uint32_t afferoryta_get_c_api_version(void);
AFFERORYTA_C_API void afferoryta_get_version(afferoryta_version* out);
AFFERORYTA_C_API const char* afferoryta_result_name(afferoryta_result r); /* 정적 문자열 */
/* 이 컨텍스트에서 마지막으로 실패한 호출의 설명. 반환 = 필요한 바이트 (NUL 제외) */
AFFERORYTA_C_API size_t afferoryta_last_error(const afferoryta_context* ctx, char* buffer, size_t capacity);

/* ------------------------------------------------------------ 컨텍스트 */
#define AFFERORYTA_CONTEXT_HEADLESS 0x1u /* 운영체제 백엔드 없이 (CI · 가상 장치 · 외부 어댑터) */

typedef struct afferoryta_context_desc {
    uint32_t struct_size;    /* sizeof(afferoryta_context_desc) */
    uint32_t flags;          /* AFFERORYTA_CONTEXT_* */
    uint32_t queue_capacity; /* 0 = 기본 (4096) */
    uint32_t reserved;
} afferoryta_context_desc;

/* desc 는 NULL 이어도 된다 (기본값) */
AFFERORYTA_C_API afferoryta_result afferoryta_context_create(const afferoryta_context_desc* desc, afferoryta_context** out_ctx);
AFFERORYTA_C_API void afferoryta_context_destroy(afferoryta_context* ctx);
AFFERORYTA_C_API uint64_t afferoryta_now(const afferoryta_context* ctx); /* ns (단조 시계) */
/* 테스트 · 결정적 재생용 고정 시계. 0 = 실제 시계로 되돌림 */
AFFERORYTA_C_API void afferoryta_set_manual_time(afferoryta_context* ctx, uint64_t now_ns);

/* ------------------------------------------------------------ 창 */
#define AFFERORYTA_WINDOW_NONE 0u
#define AFFERORYTA_WINDOW_WIN32 1u
#define AFFERORYTA_WINDOW_X11 2u
#define AFFERORYTA_WINDOW_WAYLAND 3u
#define AFFERORYTA_WINDOW_COCOA 4u
#define AFFERORYTA_WINDOW_SDL 5u
#define AFFERORYTA_WINDOW_GLFW 6u
#define AFFERORYTA_WINDOW_OTHER 7u

AFFERORYTA_C_API afferoryta_result afferoryta_window_register(afferoryta_context* ctx, uint32_t kind, void* handle, void* display,
                                                              float content_scale, uint32_t* out_window);
AFFERORYTA_C_API afferoryta_result afferoryta_window_unregister(afferoryta_context* ctx, uint32_t window);
/* Win32 WndProc 에서: handled 가 1 이면 out_result 를 돌려주고 DefWindowProc 을 부르지 않는다. Windows 가 아니면 UNSUPPORTED */
AFFERORYTA_C_API afferoryta_result afferoryta_win32_handle_message(afferoryta_context* ctx, void* hwnd, uint32_t message,
                                                                   uintptr_t wparam, intptr_t lparam, afferoryta_bool* out_handled,
                                                                   intptr_t* out_result);

/* ------------------------------------------------------------ 갱신 */
AFFERORYTA_C_API afferoryta_result afferoryta_update(afferoryta_context* ctx, uint64_t frame_end_ns /* 0 = 지금 */);
AFFERORYTA_C_API afferoryta_result afferoryta_consume_tick(afferoryta_context* ctx, uint64_t tick_end_ns);
#define AFFERORYTA_SOURCE_FRAME 0u
#define AFFERORYTA_SOURCE_TICK 1u
/* 조회 함수가 읽을 스냅샷 (기본 FRAME). 액션은 SOURCE 와 같은 스냅샷으로 갱신된다 */
AFFERORYTA_C_API afferoryta_result afferoryta_set_poll_source(afferoryta_context* ctx, uint32_t source);
AFFERORYTA_C_API void afferoryta_release_all(afferoryta_context* ctx);

/* ------------------------------------------------------------ 조회 (물리 키 = afferoryta::Key 값) */
AFFERORYTA_C_API uint32_t afferoryta_key_from_name(const char* name); /* "Space", "A", "LeftCtrl" … 없으면 0 */
AFFERORYTA_C_API const char* afferoryta_key_name(uint32_t key);       /* 정적 문자열 */
AFFERORYTA_C_API afferoryta_bool afferoryta_key_is_down(const afferoryta_context* ctx, uint32_t key);
AFFERORYTA_C_API afferoryta_bool afferoryta_key_was_pressed(const afferoryta_context* ctx, uint32_t key);
AFFERORYTA_C_API afferoryta_bool afferoryta_key_was_released(const afferoryta_context* ctx, uint32_t key);
AFFERORYTA_C_API uint32_t afferoryta_key_modifiers(const afferoryta_context* ctx); /* 1 Shift · 2 Ctrl · 4 Alt · 8 Super */

#define AFFERORYTA_MOUSE_LEFT 0u
#define AFFERORYTA_MOUSE_RIGHT 1u
#define AFFERORYTA_MOUSE_MIDDLE 2u
#define AFFERORYTA_MOUSE_X1 3u
#define AFFERORYTA_MOUSE_X2 4u
AFFERORYTA_C_API afferoryta_bool afferoryta_mouse_button_is_down(const afferoryta_context* ctx, uint32_t button);
AFFERORYTA_C_API afferoryta_bool afferoryta_mouse_button_was_pressed(const afferoryta_context* ctx, uint32_t button);
/* 창 논리 좌표 */
AFFERORYTA_C_API void afferoryta_mouse_get_position(const afferoryta_context* ctx, float* out_x, float* out_y);
AFFERORYTA_C_API void afferoryta_mouse_get_delta(const afferoryta_context* ctx, float* out_x, float* out_y);
AFFERORYTA_C_API void afferoryta_mouse_get_raw_delta(const afferoryta_context* ctx, float* out_x, float* out_y);
AFFERORYTA_C_API void afferoryta_mouse_get_wheel(const afferoryta_context* ctx, float* out_x, float* out_y);
#define AFFERORYTA_CURSOR_NORMAL 0u
#define AFFERORYTA_CURSOR_HIDDEN 1u
#define AFFERORYTA_CURSOR_CONFINED 2u
#define AFFERORYTA_CURSOR_LOCKED 3u
AFFERORYTA_C_API afferoryta_result afferoryta_cursor_set_mode(afferoryta_context* ctx, uint32_t window, uint32_t mode);

/* 게임패드: slot 0..7. 버튼 · 축 = afferoryta::GamepadButton · GamepadAxis 값 (South=0 … / LeftX=0, LeftY, RightX, RightY, LT, RT) */
AFFERORYTA_C_API afferoryta_bool afferoryta_gamepad_is_connected(const afferoryta_context* ctx, uint32_t slot);
AFFERORYTA_C_API afferoryta_bool afferoryta_gamepad_button_is_down(const afferoryta_context* ctx, uint32_t slot, uint32_t button);
AFFERORYTA_C_API afferoryta_bool afferoryta_gamepad_button_was_pressed(const afferoryta_context* ctx, uint32_t slot, uint32_t button);
AFFERORYTA_C_API float afferoryta_gamepad_get_axis(const afferoryta_context* ctx, uint32_t slot, uint32_t axis);
/* 지원하지 않는 패드 · 백엔드면 UNSUPPORTED */
AFFERORYTA_C_API afferoryta_result afferoryta_gamepad_rumble(afferoryta_context* ctx, uint32_t slot, float low, float high,
                                                             uint32_t duration_ms);

/* ------------------------------------------------------------ 액션 (기본 컨텍스트 "default" 의 맵) */
#define AFFERORYTA_ACTION_DIGITAL 0u
#define AFFERORYTA_ACTION_AXIS1D 1u
#define AFFERORYTA_ACTION_AXIS2D 2u
#define AFFERORYTA_ACTION_AXIS3D 3u
/* 같은 이름이 있으면 그 ID. out_action 은 0 이 아닌 ID (= 내부 인덱스 + 1) */
AFFERORYTA_C_API afferoryta_result afferoryta_action_add(afferoryta_context* ctx, const char* name, uint32_t type, uint32_t* out_action);
AFFERORYTA_C_API afferoryta_result afferoryta_action_find(const afferoryta_context* ctx, const char* name, uint32_t* out_action);
/* binding 은 텍스트 형식: "Space", "Ctrl+S", "Pad.South", "Composite2D(W, S, A, D)", "Pad.LeftStick | DeadZone(0.2)" … */
AFFERORYTA_C_API afferoryta_result afferoryta_action_bind(afferoryta_context* ctx, uint32_t action, const char* binding);
AFFERORYTA_C_API afferoryta_result afferoryta_action_clear_bindings(afferoryta_context* ctx, uint32_t action);
AFFERORYTA_C_API afferoryta_bool afferoryta_action_is_down(const afferoryta_context* ctx, uint32_t action);
AFFERORYTA_C_API afferoryta_bool afferoryta_action_was_pressed(const afferoryta_context* ctx, uint32_t action);
AFFERORYTA_C_API afferoryta_bool afferoryta_action_was_released(const afferoryta_context* ctx, uint32_t action);
AFFERORYTA_C_API afferoryta_bool afferoryta_action_triggered(const afferoryta_context* ctx, uint32_t action);
AFFERORYTA_C_API afferoryta_result afferoryta_action_get_value(const afferoryta_context* ctx, uint32_t action, float* out_x,
                                                               float* out_y, float* out_z);
/* 프로파일 텍스트 (Serialization 형식). 반환 = 필요한 바이트 (NUL 제외) */
AFFERORYTA_C_API size_t afferoryta_profile_save(const afferoryta_context* ctx, afferoryta_bool only_modified, char* buffer,
                                                size_t capacity);
AFFERORYTA_C_API afferoryta_result afferoryta_profile_load(afferoryta_context* ctx, const char* text);
AFFERORYTA_C_API void afferoryta_action_save_defaults(afferoryta_context* ctx);
AFFERORYTA_C_API void afferoryta_action_reset_defaults(afferoryta_context* ctx);

/* ------------------------------------------------------------ 이벤트 */
/* 64 바이트, InputEvent 와 같은 의미 (payload 배치는 아래 구조체 · docs/C_API.md) */
typedef struct afferoryta_event {
    uint64_t timestamp_ns;
    uint64_t sequence;
    uint32_t window;
    uint32_t device;
    uint8_t type;   /* afferoryta::EventType 값 */
    uint8_t flags;  /* 1 repeat · 2 synthetic · 4 replayed · 8 ime-processed · 16 text-more · 32 consumed */
    uint16_t reserved0;
    uint32_t reserved1;
    uint8_t payload[32];
} afferoryta_event;

typedef struct afferoryta_key_payload {
    uint16_t key;
    uint8_t modifiers;
    uint8_t locks;
    uint32_t scancode;
    uint32_t native_key;
    uint32_t logical; /* 유니코드 코드 포인트 (없으면 0) */
} afferoryta_key_payload;

typedef struct afferoryta_text_payload {
    int16_t cursor;
    uint16_t target_start;
    uint16_t target_length;
    uint8_t length; /* bytes 의 앞 length 바이트가 UTF-8 조각 (flags 16 = 다음 조각이 이어짐) */
    char bytes[25];
} afferoryta_text_payload;

/* 마지막 update (또는 consume_tick 의 프레임) 에서 처리한 이벤트를 차례로 복사한다. 반환 = 복사한 수 (0 = 끝) */
AFFERORYTA_C_API size_t afferoryta_poll_events(afferoryta_context* ctx, afferoryta_event* out, size_t capacity);
/* 아무 스레드. 반환한 sequence (버려지면 0) 를 out_sequence 에 */
AFFERORYTA_C_API afferoryta_result afferoryta_post_event(afferoryta_context* ctx, const afferoryta_event* e, uint64_t* out_sequence);
typedef void (*afferoryta_event_callback)(const afferoryta_event* e, void* user_data);
/* update 안에서 처리되는 이벤트마다 (입력 스레드). NULL = 해제 */
AFFERORYTA_C_API afferoryta_result afferoryta_set_event_callback(afferoryta_context* ctx, afferoryta_event_callback cb, void* user_data);

/* ------------------------------------------------------------ 텍스트 입력 · IME */
AFFERORYTA_C_API afferoryta_result afferoryta_text_input_start(afferoryta_context* ctx, uint32_t window);
AFFERORYTA_C_API void afferoryta_text_input_stop(afferoryta_context* ctx);
AFFERORYTA_C_API afferoryta_result afferoryta_text_input_set_rect(afferoryta_context* ctx, float x, float y, float w, float h);
/* 이 프레임에 확정된 문자열. 반환 = 필요한 바이트 */
AFFERORYTA_C_API size_t afferoryta_text_get_frame(const afferoryta_context* ctx, char* buffer, size_t capacity);
/* 조합 중인 문자열 (조합 중이 아니면 0 을 돌려주고 빈 문자열). cursor = 코드 포인트, −1 = 끝 */
AFFERORYTA_C_API size_t afferoryta_text_get_composition(const afferoryta_context* ctx, char* buffer, size_t capacity,
                                                        int32_t* out_cursor);

/* ------------------------------------------------------------ 가상 장치 (애플리케이션 내부 — 운영체제 입력 주입 아님) */
AFFERORYTA_C_API afferoryta_result afferoryta_virtual_key(afferoryta_context* ctx, uint32_t key, afferoryta_bool down);
AFFERORYTA_C_API afferoryta_result afferoryta_virtual_text(afferoryta_context* ctx, const char* utf8);
AFFERORYTA_C_API afferoryta_result afferoryta_virtual_mouse_move(afferoryta_context* ctx, float dx, float dy);
AFFERORYTA_C_API afferoryta_result afferoryta_virtual_mouse_button(afferoryta_context* ctx, uint32_t button, afferoryta_bool down);
AFFERORYTA_C_API afferoryta_result afferoryta_virtual_gamepad_connect(afferoryta_context* ctx, uint32_t* out_slot);
AFFERORYTA_C_API afferoryta_result afferoryta_virtual_gamepad_button(afferoryta_context* ctx, uint32_t slot, uint32_t button,
                                                                     afferoryta_bool down);
AFFERORYTA_C_API afferoryta_result afferoryta_virtual_gamepad_axis(afferoryta_context* ctx, uint32_t slot, uint32_t axis, float value);

/* ------------------------------------------------------------ 기록 · 재생 */
AFFERORYTA_C_API afferoryta_result afferoryta_recording_start(afferoryta_context* ctx, const char* application);
/* 기록을 멈추고 파일로 (UTF-8 경로) */
AFFERORYTA_C_API afferoryta_result afferoryta_recording_stop(afferoryta_context* ctx, const char* path);
AFFERORYTA_C_API afferoryta_result afferoryta_replay_load(afferoryta_context* ctx, const char* path);
/* 재생 위치를 delta_ns × speed 만큼 옮기고 이벤트를 큐에 넣는다. out_done = 끝났나 */
AFFERORYTA_C_API afferoryta_result afferoryta_replay_advance(afferoryta_context* ctx, uint64_t delta_ns, afferoryta_bool* out_done);
AFFERORYTA_C_API afferoryta_result afferoryta_replay_set_speed(afferoryta_context* ctx, double speed);
AFFERORYTA_C_API afferoryta_result afferoryta_replay_seek(afferoryta_context* ctx, uint64_t offset_ns);
AFFERORYTA_C_API afferoryta_result afferoryta_replay_set_paused(afferoryta_context* ctx, afferoryta_bool paused);

/* ------------------------------------------------------------ v0.2 확장 (C API v2, 하위 호환) */

/* 여러 이벤트를 단일 락 획득으로 한 번에 제출한다 (아무 스레드). */
AFFERORYTA_C_API afferoryta_result afferoryta_post_events_batch(afferoryta_context* ctx, const afferoryta_event* events,
                                                                size_t count, uint64_t* out_last_sequence, size_t* out_queued);

/* 백엔드 정보 조회 */
typedef struct afferoryta_backend_info {
    uint32_t struct_size;      /* sizeof(afferoryta_backend_info) */
    uint32_t permission_state; /* afferoryta::BackendPermissionState */
    uint64_t capabilities;     /* CapabilitySet 비트 마스크 */
    afferoryta_bool is_native;
    uint8_t reserved[7];
    char name[32];
    char diagnostic[128];
} afferoryta_backend_info;

AFFERORYTA_C_API afferoryta_result afferoryta_backend_get_info(const afferoryta_context* ctx, afferoryta_backend_info* out_info);

/* 장치 열거 */
typedef struct afferoryta_device_info {
    uint32_t struct_size; /* sizeof(afferoryta_device_info) */
    uint32_t id;
    uint32_t type;        /* afferoryta::DeviceType */
    uint16_t vendor_id;
    uint16_t product_id;
    uint64_t capabilities;
    afferoryta_bool is_virtual;
    uint8_t reserved[7];
    char name[64];
    char backend[32];
} afferoryta_device_info;

AFFERORYTA_C_API size_t afferoryta_device_count(const afferoryta_context* ctx);
AFFERORYTA_C_API afferoryta_result afferoryta_device_get_info(const afferoryta_context* ctx, size_t index,
                                                              afferoryta_device_info* out_info);

/* 멀티스레드 읽기 안전 스냅샷 요약 (아무 스레드에서 호출 가능) */
typedef struct afferoryta_snapshot_info {
    uint32_t struct_size; /* sizeof(afferoryta_snapshot_info) */
    uint32_t focus_window;
    uint64_t index;
    uint64_t version;
    uint64_t start_ns;
    uint64_t end_ns;
    uint64_t first_sequence;
    uint64_t last_sequence;
    uint32_t event_count;
    uint32_t text_event_count;
    afferoryta_bool has_focus;
    afferoryta_bool is_tick;
    afferoryta_bool overflowed;
    uint8_t reserved[5];
} afferoryta_snapshot_info;

AFFERORYTA_C_API uint64_t afferoryta_snapshot_version(const afferoryta_context* ctx, uint32_t source);
AFFERORYTA_C_API afferoryta_result afferoryta_snapshot_read(const afferoryta_context* ctx, uint32_t source,
                                                            afferoryta_snapshot_info* out_info);

/* 진단 통계 조회 */
typedef struct afferoryta_diagnostics_info {
    uint32_t struct_size; /* sizeof(afferoryta_diagnostics_info) */
    uint32_t reserved;
    uint64_t pushed;
    uint64_t coalesced;
    uint64_t dropped_lossy;
    uint64_t dropped_critical;
    uint64_t processed;
    uint64_t consumed;
    uint64_t tick_applied;
    uint64_t overflow_resets;
    uint64_t queue_capacity;
    uint64_t queue_usage;
    uint64_t device_count;
    uint64_t estimated_memory_bytes;
    int64_t last_poll_ns;
    int64_t last_update_ns;
    int64_t last_snapshot_ns;
    int64_t last_action_eval_ns;
} afferoryta_diagnostics_info;

AFFERORYTA_C_API afferoryta_result afferoryta_diagnostics_get(const afferoryta_context* ctx,
                                                              afferoryta_diagnostics_info* out_info);

#ifdef __cplusplus
}
#endif

#endif /* AFFERORYTA_FFI_AFFERORYTA_H */
