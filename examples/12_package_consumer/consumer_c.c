/* 패키지 소비자 (C): C ABI 헤더 + afferoryta_c 공유 라이브러리만으로 */
#include <afferoryta/ffi/afferoryta.h>

#include <stdio.h>

int main(void) {
    afferoryta_context_desc desc = {sizeof(afferoryta_context_desc), AFFERORYTA_CONTEXT_HEADLESS, 0, 0};
    afferoryta_context* ctx = NULL;
    uint32_t jump = 0;
    int ok;
    if (afferoryta_get_c_api_version() != AFFERORYTA_C_API_VERSION || afferoryta_context_create(&desc, &ctx) != AFFERORYTA_OK) {
        return 1;
    }
    afferoryta_action_add(ctx, "Jump", AFFERORYTA_ACTION_DIGITAL, &jump);
    afferoryta_action_bind(ctx, jump, "Space");
    afferoryta_virtual_key(ctx, afferoryta_key_from_name("Space"), 1);
    afferoryta_update(ctx, 0);
    ok = afferoryta_action_was_pressed(ctx, jump);
    afferoryta_context_destroy(ctx);
    printf("C consumer: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : 1;
}
