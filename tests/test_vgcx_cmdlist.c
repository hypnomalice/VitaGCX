/* SPDX-License-Identifier: MIT */
#ifndef VITAGCX_HOST_ONLY
#define VITAGCX_HOST_ONLY
#endif
#include <vitagcx/vitagcx.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_uninitialized_and_null_guards(void) {
    assert(vgcx_get_ctx() == NULL);
    assert(vgcx_cmdlist_create(NULL, 0u, 0u) == NULL);
    assert(!vgcx_cmdlist_is_valid(NULL));
    assert(vgcx_cmdlist_draw_count(NULL) == 0u);
    assert(vgcx_cmdlist_begin_record(NULL) == VGCX_ERR_NOT_INIT);
    assert(vgcx_cmdlist_end_record(NULL) == VGCX_ERR_NOT_INIT);
    assert(vgcx_cmdlist_execute(NULL, NULL) == VGCX_ERR_NOT_INIT);
    vgcx_cmdlist_reset(NULL);
    vgcx_cmdlist_destroy(NULL);
}

static void test_static_record_and_multiframe_replay(void) {
    VgcxDesc desc;
    vgcx_desc_defaults(&desc);
    assert(vgcx_init(&desc) == VGCX_OK);

    VgcxCtx *ctx = vgcx_get_ctx();
    assert(ctx != NULL);

    VgcxCmdList *cl = vgcx_cmdlist_create(ctx, 256u * 1024u, 64u * 1024u);
    assert(cl != NULL);
    assert(!vgcx_cmdlist_is_valid(cl));
    assert(vgcx_cmdlist_draw_count(cl) == 0u);

    VgcxGpuVertex vbo[4];
    memset(vbo, 0, sizeof(vbo));
    const uint32_t ibo32[6] = { 0u, 1u, 2u, 0u, 2u, 3u };
    const uint16_t ibo16[3] = { 0u, 1u, 2u };

    /* Error paths before begin_record */
    assert(vgcx_cmdlist_end_record(cl) == VGCX_ERR_INVALID_ARG);
    assert(vgcx_cmdlist_submit_indexed_u32(cl, VGCX_TRIANGLES, vbo, 4u, ibo32, 6u, 0u, false) == VGCX_ERR_INVALID_ARG);
    assert(vgcx_cmdlist_execute(ctx, cl) == VGCX_ERR_INVALID_ARG);

    /* Ahead-of-time static recording (outside vgcx_begin_frame) */
    assert(vgcx_cmdlist_begin_record(cl) == VGCX_OK);
    assert(vgcx_cmdlist_begin_record(cl) == VGCX_ERR_INVALID_ARG); /* double begin */
    assert(!vgcx_cmdlist_is_valid(cl));

    /* Argument validation during recording */
    assert(vgcx_cmdlist_submit_indexed_u32(cl, VGCX_TRIANGLES, NULL, 4u, ibo32, 6u, 0u, false) == VGCX_ERR_INVALID_ARG);
    assert(vgcx_cmdlist_submit_indexed_u32(cl, VGCX_TRIANGLES, vbo, 0u, ibo32, 6u, 0u, false) == VGCX_ERR_INVALID_ARG);
    assert(vgcx_cmdlist_submit_indexed_u32(cl, VGCX_TRIANGLES, vbo, 4u, NULL, 6u, 0u, false) == VGCX_ERR_INVALID_ARG);
    assert(vgcx_cmdlist_submit_indexed_u32(cl, VGCX_TRIANGLES, vbo, 4u, ibo32, 0u, 0u, false) == VGCX_ERR_INVALID_ARG);

    /* Record 2 visible draws (1 u32 quad = 2 tris, 1 u16 tri = 1 tri) + 1 CPU-culled draw */
    vgcx_set_cull_mode(VGCX_CULL_BACK);
    assert(vgcx_cmdlist_submit_indexed_u32(cl, VGCX_TRIANGLES, vbo, 4u, ibo32, 6u, 0u, false) == VGCX_OK);
    assert(vgcx_cmdlist_submit_indexed(cl, VGCX_TRIANGLES, vbo, 3u, ibo16, 3u, 0u, true) == VGCX_OK);

    vgcx_set_cull_mode(VGCX_CULL_ALL);
    assert(vgcx_cmdlist_submit_indexed_u32(cl, VGCX_TRIANGLES, vbo, 4u, ibo32, 6u, 0u, false) == VGCX_OK);
    vgcx_set_cull_mode(VGCX_CULL_BACK);

    /* Cannot execute while still recording */
    assert(vgcx_cmdlist_draw_count(cl) == 2u);
    assert(!vgcx_cmdlist_is_valid(cl));

    assert(vgcx_cmdlist_end_record(cl) == VGCX_OK);
    assert(vgcx_cmdlist_is_valid(cl));
    assert(vgcx_cmdlist_draw_count(cl) == 2u);

    /* Cannot execute outside an active frame */
    assert(vgcx_cmdlist_execute(ctx, cl) == VGCX_ERR_INVALID_ARG);

    /* Replay across 2 frames alongside surrounding immediate draws */
    for (int f = 0; f < 2; ++f) {
        assert(vgcx_begin_frame(false, NULL, 1.0f) == VGCX_OK);

        /* Immediate draw before replay */
        vgcx_submit_gpu_indexed_u32(VGCX_TRIANGLES, vbo, 4u, ibo32, 6u, 0u, false);

        /* Single-call command list replay (accepts both explicit ctx and NULL) */
        assert(vgcx_cmdlist_execute(f == 0 ? ctx : NULL, cl) == VGCX_OK);

        /* Immediate draw after replay */
        vgcx_submit_gpu_indexed(VGCX_TRIANGLES, vbo, 3u, ibo16, 3u, 0u, false);

        VgcxStats st;
        vgcx_get_stats(&st);
        /* 1 immediate + 2 cmdlist + 1 immediate = 4 draws; verts = 4 + (4+3) + 3 = 14; tris = 2 + (2+1) + 1 = 6 */
        assert(st.draws_total == 4u);
        assert(st.vertices_submitted == 14u);
        assert(st.triangles_submitted == 6u);

        assert(vgcx_end_frame() == VGCX_OK);
    }

    /* Re-recording resets previous draw count cleanly */
    assert(vgcx_cmdlist_begin_record(cl) == VGCX_OK);
    assert(vgcx_cmdlist_draw_count(cl) == 0u);
    assert(!vgcx_cmdlist_is_valid(cl));
    assert(vgcx_cmdlist_submit_indexed_u32(cl, VGCX_TRIANGLES, vbo, 4u, ibo32, 6u, 0u, false) == VGCX_OK);
    assert(vgcx_cmdlist_end_record(cl) == VGCX_OK);
    assert(vgcx_cmdlist_is_valid(cl));
    assert(vgcx_cmdlist_draw_count(cl) == 1u);

    /* Reset invalidates command list and blocks execution */
    vgcx_cmdlist_reset(cl);
    assert(!vgcx_cmdlist_is_valid(cl));
    assert(vgcx_cmdlist_draw_count(cl) == 0u);

    assert(vgcx_begin_frame(false, NULL, 1.0f) == VGCX_OK);
    assert(vgcx_cmdlist_execute(NULL, cl) == VGCX_ERR_INVALID_ARG);
    assert(vgcx_end_frame() == VGCX_OK);

    /* Destroy while recording must not crash or leak */
    assert(vgcx_cmdlist_begin_record(cl) == VGCX_OK);
    vgcx_cmdlist_destroy(cl);

    vgcx_shutdown();
}

int main(void) {
    test_uninitialized_and_null_guards();
    test_static_record_and_multiframe_replay();
    printf("[PASS] test_vgcx_cmdlist (deferred command list lifecycle, recording, replay, validation)\n");
    return 0;
}
