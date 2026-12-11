# C ABI (`afferoryta.h`, `afferoryta_c`)

- 헤더: `include/afferoryta/ffi/afferoryta.h`(C99/C11, C++ 헤더 불필요)
- 라이브러리: `afferoryta_c.dll`/`.so`/`.dylib`, CMake 타깃 `Afferoryta::C`. Axiontela와 C++ 모듈이 정적으로 들어 있으며, 내보내는 것은 `afferoryta_*` C 심볼뿐입니다.
- 버전: 헤더의 `AFFERORYTA_C_API_VERSION`(현재 1)과 실행 중인 라이브러리의 `afferoryta_get_c_api_version()`을 비교하세요.

## 규칙

| 규칙 | 내용 |
|---|---|
| 핸들 | `afferoryta_context*`는 불투명합니다. `afferoryta_context_create`로 만들고 `afferoryta_context_destroy`로 해제합니다(NULL도 안전) |
| 오류 | 대부분 `afferoryta_result`를 돌려줍니다(`AFFERORYTA_OK` = 0). 자세한 메시지는 `afferoryta_last_error(ctx, buf, cap)`로 얻으며, 컨텍스트마다 따로 저장됩니다 |
| 예외 | 경계를 넘지 않습니다. 모든 함수가 C++ 예외를 잡아 `INTERNAL`이나 `OUT_OF_MEMORY`로 바꿉니다 |
| 문자열 출력 | `size_t f(…, char* buf, size_t cap)`는 필요한 바이트 수(NUL 제외)를 돌려주고, `cap`에 맞게 잘라 NUL로 끝냅니다. `buf`가 NULL이면 크기만 알려 줍니다 |
| 문자열 입력 | UTF-8, NUL로 끝나는 문자열. 호출이 끝나면 라이브러리는 포인터를 보관하지 않습니다 |
| 구조체 확장 | 설정 구조체 맨 앞에 `struct_size`가 있습니다. 앞으로 필드를 덧붙여도 기존 바이너리가 계속 동작합니다 |
| ID | 액션 ID는 0이 아닌 `uint32_t`이며 0은 없음을 뜻합니다. 창 ID도 0이 아닙니다. 키, 버튼, 축 번호는 C++ 열거값과 같습니다(`afferoryta_key_from_name`으로 얻을 수 있음) |
| 스레드 | `afferoryta_post_event`만 아무 스레드에서 호출할 수 있습니다. 나머지는 컨텍스트를 만든 스레드에서 호출하세요(docs/THREADING.md) |
| 이벤트 | `afferoryta_event`는 64바이트이며 C++ `InputEvent`와 배치가 같습니다(`static_assert`로 확인). payload는 `afferoryta_key_payload`, `afferoryta_text_payload` 등으로 해석합니다 |
| 콜백 | `afferoryta_set_event_callback`은 `afferoryta_update` 안에서, 같은 스레드에서 호출됩니다. 콜백 안에서 컨텍스트를 해제하면 안 됩니다 |

## 함수 목록 (요약)

- **버전과 오류**: `get_c_api_version`, `get_version`, `result_name`, `last_error`
- **컨텍스트**: `context_create`(`AFFERORYTA_CONTEXT_HEADLESS` 플래그), `context_destroy`, `now`, `set_manual_time`
- **창**: `window_register(kind, handle, display, scale, &id)`, `window_unregister`, `win32_handle_message`(Windows. 다른 OS에서는 `UNSUPPORTED`)
- **갱신**: `update(frame_end_ns)`, `consume_tick(tick_end_ns)`, `set_poll_source(FRAME|TICK)`, `release_all`
- **폴링**: `key_*`, `mouse_*`, `cursor_set_mode`, `gamepad_*`, `gamepad_rumble`
- **액션**: `action_add`, `action_find`, `action_bind`(텍스트 바인딩), `action_clear_bindings`, `action_is_down`, `was_pressed`, `was_released`, `triggered`, `get_value`, `profile_save`, `profile_load`, `action_save_defaults`, `action_reset_defaults`
- **이벤트**: `poll_events`, `post_event`, `set_event_callback`
- **텍스트**: `text_input_start`, `stop`, `set_rect`, `text_get_frame`, `text_get_composition`
- **가상 장치**: `virtual_key`, `virtual_text`, `virtual_mouse_move`, `virtual_mouse_button`, `virtual_gamepad_connect`, `button`, `axis`
- **기록**: `recording_start`, `recording_stop(path)`, `replay_load`, `replay_advance`, `replay_set_speed`

검증: `tests/unit/CApiTest.c`(순수 C11, `/W4 /WX` 또는 `-Wall -Wextra -Werror -pedantic`), `examples/11_c_abi_example.c`.

## 외부 언어

| 언어 | 방법 | 상태 |
|---|---|---|
| C | 헤더 + `Afferoryta::C` | ✅ 테스트함 |
| C# | `[DllImport("afferoryta_c")]`, `afferoryta_context*`는 `IntPtr`, `afferoryta_event`는 `[StructLayout(Sequential, Size=64)]` | ⬜ 바인딩 미작성 |
| Rust | `bindgen`으로 `afferoryta.h` 변환, `Drop`에서 `context_destroy` | ⬜ 미작성 |
| Python | `ctypes.CDLL("afferoryta_c")`, 출력 문자열은 `ctypes.create_string_buffer` | ⬜ 미작성 |
| Lua | LuaJIT FFI `ffi.cdef`(헤더의 선언부)로 사용 | ⬜ 미작성 |
| Nova | 아래 참고 | ⬜ 통합 요구사항으로 정리 |

## Nova 연동 요구사항

이 개발 환경에는 Nova 저장소 체크아웃이 없습니다. 분석 당시 GitHub의 Nova FFI 관련 문서는 **초안(Draft)** 상태였고, 실제로 동작하는 FFI 구현은 확인하지 못했습니다.
그래서 Nova 바인딩은 작성하지 않았고, Nova FFI가 갖춰야 할 기능을 아래 요구사항으로 남깁니다.

1. C 공유 라이브러리를 이름으로 불러오기(`afferoryta_c`)와 심볼 찾기
2. C 기본 타입 대응: `uint8/16/32/64_t`, `int16/32_t`, `float`, `double`, `size_t`, `const char*`(UTF-8), 불투명 포인터
3. 출력 인자: `T*`(호출자가 할당한 스칼라), `char* buf + size_t cap`(호출자 버퍼)
4. 값 구조체 배치: `afferoryta_event`(64바이트, 자연 정렬), `afferoryta_version`, `afferoryta_context_desc`
5. 콜백(`afferoryta_event_callback`): Nova 함수를 C 함수 포인터로 넘기기. 콜백이 같은 스레드에서 동기 호출되므로 GC 고정만 있으면 됩니다. 이 기능이 없으면 `poll_events` 폴링만으로도 모든 기능을 쓸 수 있습니다
6. 소멸자 또는 RAII 대응으로 `context_destroy`를 보장하기
7. 표준 라이브러리 계층: `Input` 모듈이 `afferoryta_result`를 Nova 오류 타입으로 바꾸고, 액션 ID를 타입 있는 핸들로 감쌉니다
