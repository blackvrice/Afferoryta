/* C ABI 테스트 — 순수 C (C11) 로 컴파일된다: C++ 객체 · STL · 예외가 경계를 넘지 않는지 확인. 공유 라이브러리 afferoryta_c 에 링크. */
#include <afferoryta/ffi/afferoryta.h>

#include <stdio.h>
#include <string.h>

static int g_failures = 0;
#define EXPECT(cond)                                                       \
    do {                                                                   \
        if (!(cond)) {                                                     \
            fprintf(stderr, "%s:%d: EXPECT failed: %s\n", __FILE__, __LINE__, #cond); \
            ++g_failures;                                                  \
        }                                                                  \
    } while (0)

_Static_assert(sizeof(afferoryta_event) == 64, "afferoryta_event must be 64 bytes");

static int g_callbackEvents = 0;
static void on_event(const afferoryta_event* e, void* user) {
    (void)e;
    *(int*)user += 1;
}

int main(void) {
    afferoryta_version v;
    afferoryta_get_version(&v);
    EXPECT(v.c_api == AFFERORYTA_C_API_VERSION);
    EXPECT(afferoryta_get_c_api_version() == AFFERORYTA_C_API_VERSION);
    EXPECT(strcmp(afferoryta_result_name(AFFERORYTA_ERROR_NOT_FOUND), "NotFound") == 0);


    /* 잘못된 인자 — 예외 없이 오류 코드 */
    EXPECT(afferoryta_context_create(NULL, NULL) == AFFERORYTA_ERROR_INVALID_ARGUMENT);
    EXPECT(afferoryta_update(NULL, 0) == AFFERORYTA_ERROR_INVALID_ARGUMENT);
    EXPECT(afferoryta_key_is_down(NULL, 1) == 0);

    afferoryta_context_desc desc;
    memset(&desc, 0, sizeof desc);
    desc.struct_size = (uint32_t)sizeof desc;
    desc.flags = AFFERORYTA_CONTEXT_HEADLESS;
    afferoryta_context* ctx = NULL;
    EXPECT(afferoryta_context_create(&desc, &ctx) == AFFERORYTA_OK);
    if (!ctx) {
        return 1;
    }
    afferoryta_set_manual_time(ctx, 1000000000ull);

    const uint32_t keyW = afferoryta_key_from_name("W");
    const uint32_t keySpace = afferoryta_key_from_name("Space");
    EXPECT(keyW != 0 && keySpace != 0);
    EXPECT(strcmp(afferoryta_key_name(keyW), "W") == 0);
    EXPECT(afferoryta_key_from_name("NoSuchKey") == 0);

    uint32_t jump = 0, move = 0;
    EXPECT(afferoryta_action_add(ctx, "Jump", AFFERORYTA_ACTION_DIGITAL, &jump) == AFFERORYTA_OK);
    EXPECT(afferoryta_action_add(ctx, "Move", AFFERORYTA_ACTION_AXIS2D, &move) == AFFERORYTA_OK);
    EXPECT(afferoryta_action_bind(ctx, jump, "Space") == AFFERORYTA_OK);
    EXPECT(afferoryta_action_bind(ctx, jump, "Pad.South") == AFFERORYTA_OK);
    EXPECT(afferoryta_action_bind(ctx, move, "Composite2D(W, S, A, D)") == AFFERORYTA_OK);
    EXPECT(afferoryta_action_bind(ctx, move, "Pad.LeftStick | DeadZone(0.2)") == AFFERORYTA_OK);
    EXPECT(afferoryta_action_bind(ctx, jump, "Bogus+") != AFFERORYTA_OK);
    {
        char err[128];
        EXPECT(afferoryta_last_error(ctx, err, sizeof err) > 0);
    }
    uint32_t found = 0;
    EXPECT(afferoryta_action_find(ctx, "Jump", &found) == AFFERORYTA_OK && found == jump);
    EXPECT(afferoryta_action_find(ctx, "Nope", &found) == AFFERORYTA_ERROR_NOT_FOUND);
    afferoryta_action_save_defaults(ctx);

    EXPECT(afferoryta_set_event_callback(ctx, on_event, &g_callbackEvents) == AFFERORYTA_OK);

    /* 가상 키보드 · 패드 */
    EXPECT(afferoryta_virtual_key(ctx, keyW, 1) == AFFERORYTA_OK);
    EXPECT(afferoryta_virtual_key(ctx, keySpace, 1) == AFFERORYTA_OK);
    afferoryta_set_manual_time(ctx, 1016000000ull);
    EXPECT(afferoryta_update(ctx, 0) == AFFERORYTA_OK);
    EXPECT(afferoryta_key_is_down(ctx, keyW));
    EXPECT(afferoryta_key_was_pressed(ctx, keySpace));
    EXPECT(afferoryta_action_was_pressed(ctx, jump));
    {
        float x = -1, y = -1, z = -1;
        EXPECT(afferoryta_action_get_value(ctx, move, &x, &y, &z) == AFFERORYTA_OK);
        EXPECT(y > 0.99f && x == 0.0f);
    }
    EXPECT(g_callbackEvents >= 2);
    {
        afferoryta_event evs[8];
        size_t n = afferoryta_poll_events(ctx, evs, 8);
        size_t total = n;
        while (n > 0) {
            n = afferoryta_poll_events(ctx, evs, 8);
            total += n;
        }
        EXPECT(total >= 2);
    }

    uint32_t slot = 99;
    EXPECT(afferoryta_virtual_gamepad_connect(ctx, &slot) == AFFERORYTA_OK && slot == 0);
    EXPECT(afferoryta_virtual_gamepad_axis(ctx, slot, 0 /* LeftX */, 0.75f) == AFFERORYTA_OK);
    EXPECT(afferoryta_virtual_gamepad_button(ctx, 7, 0, 1) == AFFERORYTA_ERROR_NOT_FOUND);
    EXPECT(afferoryta_virtual_key(ctx, keyW, 0) == AFFERORYTA_OK);
    afferoryta_set_manual_time(ctx, 1032000000ull);
    EXPECT(afferoryta_update(ctx, 0) == AFFERORYTA_OK);
    EXPECT(afferoryta_gamepad_is_connected(ctx, slot));
    EXPECT(afferoryta_gamepad_get_axis(ctx, slot, 0) > 0.7f);
    EXPECT(!afferoryta_key_is_down(ctx, keyW));
    EXPECT(afferoryta_gamepad_rumble(ctx, slot, 1.0f, 1.0f, 100) == AFFERORYTA_ERROR_UNSUPPORTED); /* headless: 진동 없음 */

    /* 프로파일 — 크기 질의 후 복사 */
    EXPECT(afferoryta_action_clear_bindings(ctx, jump) == AFFERORYTA_OK);
    EXPECT(afferoryta_action_bind(ctx, jump, "Ctrl+J") == AFFERORYTA_OK);
    {
        char small[8];
        char big[1024];
        size_t need = afferoryta_profile_save(ctx, 1, small, sizeof small);
        EXPECT(need > sizeof small && strlen(small) == sizeof small - 1); /* 잘리고 NUL 종료 */
        EXPECT(need < sizeof big);
        afferoryta_profile_save(ctx, 1, big, sizeof big);
        EXPECT(strstr(big, "Ctrl+J") != NULL);
        afferoryta_action_reset_defaults(ctx);
        EXPECT(afferoryta_profile_load(ctx, big) == AFFERORYTA_OK);
    }

    /* 텍스트 입력 */
    uint32_t win = 0;
    EXPECT(afferoryta_window_register(ctx, AFFERORYTA_WINDOW_OTHER, NULL, NULL, 1.0f, &win) == AFFERORYTA_OK && win != 0);
    EXPECT(afferoryta_text_input_start(ctx, win) == AFFERORYTA_OK);
    EXPECT(afferoryta_virtual_text(ctx, "한글") == AFFERORYTA_OK);
    afferoryta_set_manual_time(ctx, 1048000000ull);
    EXPECT(afferoryta_update(ctx, 0) == AFFERORYTA_OK);
    {
        char text[64];
        EXPECT(afferoryta_text_get_frame(ctx, text, sizeof text) == 6);
        EXPECT(strcmp(text, "한글") == 0);
        int32_t cursor = 0;
        EXPECT(afferoryta_text_get_composition(ctx, text, sizeof text, &cursor) == 0 && cursor == -1);
    }
    afferoryta_text_input_stop(ctx);
    EXPECT(afferoryta_cursor_set_mode(ctx, win, AFFERORYTA_CURSOR_LOCKED) == AFFERORYTA_OK);
    EXPECT(afferoryta_cursor_set_mode(ctx, win, 99) == AFFERORYTA_ERROR_INVALID_ARGUMENT);
    EXPECT(afferoryta_window_unregister(ctx, win) == AFFERORYTA_OK);
    EXPECT(afferoryta_win32_handle_message(ctx, NULL, 0, 0, 0, NULL, NULL) == AFFERORYTA_ERROR_UNSUPPORTED);

    /* v0.2 확장 API · 입력 유효성 검증 */
    {
        afferoryta_backend_info bi;
        memset(&bi, 0, sizeof bi);
        EXPECT(afferoryta_backend_get_info(ctx, &bi) == AFFERORYTA_ERROR_INVALID_ARGUMENT); /* struct_size = 0 거부 */
        bi.struct_size = (uint32_t)sizeof bi;
        EXPECT(afferoryta_backend_get_info(ctx, &bi) == AFFERORYTA_OK);
        EXPECT(strcmp(bi.name, "headless") == 0);
        EXPECT(bi.is_native == 0);

        afferoryta_snapshot_info si;
        memset(&si, 0, sizeof si);
        si.struct_size = (uint32_t)sizeof si;
        EXPECT(afferoryta_snapshot_read(ctx, AFFERORYTA_SOURCE_FRAME, &si) == AFFERORYTA_OK);
        EXPECT(si.version > 0);
        EXPECT(afferoryta_snapshot_version(ctx, AFFERORYTA_SOURCE_FRAME) == si.version);
        EXPECT(afferoryta_snapshot_read(ctx, 99u, &si) == AFFERORYTA_ERROR_INVALID_ARGUMENT);

        afferoryta_diagnostics_info di;
        memset(&di, 0, sizeof di);
        di.struct_size = (uint32_t)sizeof di;
        EXPECT(afferoryta_diagnostics_get(ctx, &di) == AFFERORYTA_OK);
        EXPECT(di.queue_capacity >= 4096);
        EXPECT(di.processed > 0);

        afferoryta_device_info devi;
        memset(&devi, 0, sizeof devi);
        devi.struct_size = (uint32_t)sizeof devi;
        EXPECT(afferoryta_device_get_info(ctx, 9999, &devi) == AFFERORYTA_ERROR_OUT_OF_RANGE);

        afferoryta_event batch[2];
        memset(batch, 0, sizeof batch);
        batch[0].type = 4; /* MouseRawMotion */
        batch[1].type = 4;
        uint64_t seq = 0;
        size_t queued = 0;
        EXPECT(afferoryta_post_events_batch(ctx, batch, 2, &seq, &queued) == AFFERORYTA_OK);
        EXPECT(queued == 2 && seq > 0);
        EXPECT(afferoryta_post_events_batch(ctx, NULL, 2, &seq, &queued) == AFFERORYTA_ERROR_INVALID_ARGUMENT);
    }

    afferoryta_release_all(ctx);
    afferoryta_context_destroy(ctx);
    afferoryta_context_destroy(NULL); /* 안전 */

    if (g_failures == 0) {
        printf("C ABI test OK\n");
    }
    return g_failures == 0 ? 0 : 1;
}
