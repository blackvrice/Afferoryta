/* 11. C ABI Example — C 에서 afferoryta_c 공유 라이브러리를 쓴다 (Nova · C# · Rust · Python · Lua FFI 의 기준) */
#include <afferoryta/ffi/afferoryta.h>

#include <stdio.h>

int main(void) {
    afferoryta_context_desc desc = {sizeof(afferoryta_context_desc), AFFERORYTA_CONTEXT_HEADLESS, 0, 0};
    afferoryta_context* ctx = NULL;
    afferoryta_result r = afferoryta_context_create(&desc, &ctx);
    uint32_t jump = 0, move = 0;
    afferoryta_version v;
    if (r != AFFERORYTA_OK) {
        printf("create failed: %s\n", afferoryta_result_name(r));
        return 1;
    }
    afferoryta_get_version(&v);
    printf("Afferoryta %u.%u.%u (C API %u)\n", v.major, v.minor, v.patch, v.c_api);

    afferoryta_action_add(ctx, "Jump", AFFERORYTA_ACTION_DIGITAL, &jump);
    afferoryta_action_bind(ctx, jump, "Space");
    afferoryta_action_bind(ctx, jump, "Pad.South");
    afferoryta_action_add(ctx, "Move", AFFERORYTA_ACTION_AXIS2D, &move);
    afferoryta_action_bind(ctx, move, "Composite2D(W, S, A, D)");

    afferoryta_virtual_key(ctx, afferoryta_key_from_name("Space"), 1);
    afferoryta_virtual_key(ctx, afferoryta_key_from_name("D"), 1);
    afferoryta_update(ctx, 0);
    {
        float x = 0, y = 0;
        afferoryta_action_get_value(ctx, move, &x, &y, NULL);
        printf("Jump pressed: %d, Move = (%.2f, %.2f)\n", afferoryta_action_was_pressed(ctx, jump), x, y);
    }
    afferoryta_context_destroy(ctx);
    return 0;
}
