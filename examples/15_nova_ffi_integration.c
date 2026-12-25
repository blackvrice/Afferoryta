/*
 * 예제 15: Nova 언어 FFI 연동 (C ABI v2 — Afferoryta::C 공유 라이브러리).
 *
 * Nova 측 extern 선언 예시:
 *   extern "C" library("afferoryta_c") {
 *       fn afferoryta_get_c_api_version() -> u32;
 *       fn afferoryta_context_create(desc: *const ContextDesc, out: **Context) -> i32;
 *       fn afferoryta_post_events_batch(ctx: *Context, evs: *const Event, count: usize,
 *                                       out_seq: *u64, out_queued: *usize) -> i32;
 *       fn afferoryta_snapshot_read(ctx: *const Context, source: u32, out: *SnapshotInfo) -> i32;
 *       fn afferoryta_diagnostics_get(ctx: *const Context, out: *DiagnosticsInfo) -> i32;
 *   }
 */
#include <afferoryta/ffi/afferoryta.h>

#include <stdio.h>
#include <string.h>

int main(void) {
    afferoryta_context_desc desc;
    memset(&desc, 0, sizeof(desc));
    desc.struct_size = (uint32_t)sizeof(desc);
    desc.flags = AFFERORYTA_CONTEXT_HEADLESS;

    afferoryta_context* ctx = NULL;
    if (afferoryta_context_create(&desc, &ctx) != AFFERORYTA_OK || !ctx) {
        puts("failed to create context");
        return 1;
    }

    afferoryta_set_manual_time(ctx, 1000000000ULL);

    afferoryta_backend_info binfo;
    memset(&binfo, 0, sizeof(binfo));
    binfo.struct_size = (uint32_t)sizeof(binfo);
    if (afferoryta_backend_get_info(ctx, &binfo) != AFFERORYTA_OK) {
        puts("backend_get_info failed");
        afferoryta_context_destroy(ctx);
        return 1;
    }

    /* 배치 이벤트 제출 (KeyDown Space + KeyUp Space 는 아니므로 누름만) */
    afferoryta_event batch[2];
    memset(batch, 0, sizeof(batch));
    uint32_t key_space = afferoryta_key_from_name("Space");
    batch[0].type = 1; /* KeyDown */
    batch[0].timestamp_ns = 1001000000ULL;
    afferoryta_key_payload kp;
    memset(&kp, 0, sizeof(kp));
    kp.key = (uint16_t)key_space;
    memcpy(batch[0].payload, &kp, sizeof(kp));

    batch[1].type = 4; /* MouseRawMotion */
    batch[1].timestamp_ns = 1002000000ULL;
    float raw_delta[2] = {5.0f, -2.5f};
    memcpy(batch[1].payload, raw_delta, sizeof(raw_delta));

    uint64_t last_seq = 0;
    size_t queued = 0;
    if (afferoryta_post_events_batch(ctx, batch, 2, &last_seq, &queued) != AFFERORYTA_OK || queued != 2) {
        puts("post_events_batch failed");
        afferoryta_context_destroy(ctx);
        return 1;
    }

    afferoryta_update(ctx, 1016000000ULL);

    afferoryta_snapshot_info sinfo;
    memset(&sinfo, 0, sizeof(sinfo));
    sinfo.struct_size = (uint32_t)sizeof(sinfo);
    if (afferoryta_snapshot_read(ctx, AFFERORYTA_SOURCE_FRAME, &sinfo) != AFFERORYTA_OK || sinfo.version == 0) {
        puts("snapshot_read failed");
        afferoryta_context_destroy(ctx);
        return 1;
    }

    afferoryta_diagnostics_info dinfo;
    memset(&dinfo, 0, sizeof(dinfo));
    dinfo.struct_size = (uint32_t)sizeof(dinfo);
    if (afferoryta_diagnostics_get(ctx, &dinfo) != AFFERORYTA_OK) {
        puts("diagnostics_get failed");
        afferoryta_context_destroy(ctx);
        return 1;
    }

    printf("Nova FFI OK: c_api=%u backend=%s native=%u snap_ver=%llu processed=%llu space_down=%u\n",
           afferoryta_get_c_api_version(), binfo.name, (unsigned)binfo.is_native,
           (unsigned long long)sinfo.version, (unsigned long long)dinfo.processed,
           (unsigned)afferoryta_key_is_down(ctx, key_space));

    int ok = afferoryta_key_is_down(ctx, key_space) == 1 && dinfo.processed >= 2;
    afferoryta_context_destroy(ctx);
    return ok ? 0 : 1;
}
