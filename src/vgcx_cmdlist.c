/* SPDX-License-Identifier: MIT */
#include "vgcx_internal.h"

struct VgcxCmdList {
    bool     recording;
    bool     valid;
    uint32_t draw_count;
    uint32_t recorded_verts;
    uint32_t recorded_tris;
    size_t   cmd_ring_bytes;
    size_t   transient_bytes;
#ifndef VITAGCX_HOST_ONLY
    VgxmDeferredCtx *dctx;
    VgxmCmdList      gxm_cl;
#endif
};

static bool ctx_matches_active(const VgcxCtx *ctx) {
    if (!g_vgcx.initialized) return false;
    return (ctx == NULL || ctx == (const VgcxCtx *)&g_vgcx);
}

VgcxCmdList *vgcx_cmdlist_create(VgcxCtx *ctx, size_t cmd_ring_bytes, size_t transient_bytes) {
    if (!ctx_matches_active(ctx)) return NULL;

    VgcxCmdList *cl = (VgcxCmdList *)calloc(1u, sizeof(VgcxCmdList));
    if (!cl) return NULL;

    cl->cmd_ring_bytes  = cmd_ring_bytes;
    cl->transient_bytes = transient_bytes;

#ifndef VITAGCX_HOST_ONLY
    VgxmDeferredDesc dd;
    vgxm_deferred_desc_defaults(&dd);
    if (cmd_ring_bytes > 0u) {
        size_t vdm  = cmd_ring_bytes / 8u;
        size_t vtx  = (cmd_ring_bytes * 5u) / 8u;
        size_t frag = (cmd_ring_bytes > vdm + vtx) ? (cmd_ring_bytes - vdm - vtx) : 0u;
        if (vdm  < 16u * 1024u) vdm  = 16u * 1024u;
        if (vtx  < 32u * 1024u) vtx  = 32u * 1024u;
        if (frag < 32u * 1024u) frag = 32u * 1024u;
        dd.vdm_bytes      = (uint32_t)vdm;
        dd.vertex_bytes   = (uint32_t)vtx;
        dd.fragment_bytes = (uint32_t)frag;
    }
    /* Static GPU-indexed command lists use caller-owned VBO/IBO memory, so keep the
     * default per-list transient slab compact (64 KiB) unless caller requests more. */
    dd.transient_bytes = (transient_bytes > 0u) ? (uint32_t)transient_bytes : (64u * 1024u);

    cl->dctx = vgxm_deferred_create(&dd);
    if (!cl->dctx) {
        free(cl);
        return NULL;
    }
    vgxm_cmdlist_reset(&cl->gxm_cl);
#endif

    return cl;
}

void vgcx_cmdlist_destroy(VgcxCmdList *cl) {
    if (!cl) return;
#ifndef VITAGCX_HOST_ONLY
    if (cl->dctx) {
        if (cl->recording) {
            VgxmCmdList discard;
            (void)vgxm_cmdlist_end(cl->dctx, &discard);
            cl->recording = false;
        }
        vgxm_deferred_destroy(cl->dctx);
        cl->dctx = NULL;
    }
#endif
    free(cl);
}

VgcxResult vgcx_cmdlist_begin_record(VgcxCmdList *cl) {
    if (!g_vgcx.initialized) return VGCX_ERR_NOT_INIT;
    if (!cl || cl->recording) return VGCX_ERR_INVALID_ARG;

    cl->valid          = false;
    cl->draw_count     = 0u;
    cl->recorded_verts = 0u;
    cl->recorded_tris  = 0u;

#ifndef VITAGCX_HOST_ONLY
    if (!cl->dctx) return VGCX_ERR_INVALID_ARG;
    vgxm_cmdlist_reset(&cl->gxm_cl);
    if (vgxm_cmdlist_begin(cl->dctx) != VGXM_OK) {
        return VGCX_ERR_VGXM;
    }
    /* Deferred contexts do not inherit main-pass viewport/scissor: bind current state immediately. */
    float vx, vy, vw, vh, vnear, vfar;
    uint32_t ux, uy, uw, uh;
    vgcx_compute_viewport_and_scissor(&vx, &vy, &vw, &vh, &vnear, &vfar,
                                      &ux, &uy, &uw, &uh);
    vgxm_dctx_set_viewport(cl->dctx, vx, vy, vw, vh, vnear, vfar);
    vgxm_dctx_set_scissor(cl->dctx, ux, uy, uw, uh);
#endif

    cl->recording = true;
    return VGCX_OK;
}

static VgcxResult cmdlist_submit_indexed_common(VgcxCmdList *cl, VgcxPrimitive prim,
                                                const VgcxGpuVertex *gpu_vbo, uint32_t vert_count,
                                                const void *gpu_ibo, uint32_t index_count,
                                                uint8_t active_mtx, bool cpu_transformed,
                                                bool idx_u32) {
    if (!g_vgcx.initialized) return VGCX_ERR_NOT_INIT;
    if (!cl || !cl->recording || !gpu_vbo || !gpu_ibo || vert_count == 0u || index_count == 0u) {
        return VGCX_ERR_INVALID_ARG;
    }
    if (g_vgcx.cull_mode == VGCX_CULL_ALL) {
        return VGCX_OK;
    }

#ifndef VITAGCX_HOST_ONLY
    if (!cl->dctx) return VGCX_ERR_INVALID_ARG;
    if (!vgcx_render_record_gpu_draw(cl->dctx, prim, gpu_vbo, vert_count,
                                     gpu_ibo, index_count, cpu_transformed,
                                     active_mtx, idx_u32)) {
        return VGCX_ERR_VGXM;
    }
#else
    (void)active_mtx;
    (void)cpu_transformed;
    (void)idx_u32;
#endif

    cl->draw_count++;
    cl->recorded_verts += vert_count;
    if (prim <= VGCX_TRIANGLEFAN) {
        cl->recorded_tris += index_count / 3u;
    }
    return VGCX_OK;
}

VgcxResult vgcx_cmdlist_submit_indexed(VgcxCmdList *cl, VgcxPrimitive prim,
                                       const VgcxGpuVertex *gpu_vbo, uint32_t vert_count,
                                       const uint16_t *gpu_ibo, uint32_t index_count,
                                       uint8_t active_mtx, bool cpu_transformed) {
    return cmdlist_submit_indexed_common(cl, prim, gpu_vbo, vert_count,
                                         gpu_ibo, index_count, active_mtx,
                                         cpu_transformed, false);
}

VgcxResult vgcx_cmdlist_submit_indexed_u32(VgcxCmdList *cl, VgcxPrimitive prim,
                                           const VgcxGpuVertex *gpu_vbo, uint32_t vert_count,
                                           const uint32_t *gpu_ibo, uint32_t index_count,
                                           uint8_t active_mtx, bool cpu_transformed) {
    return cmdlist_submit_indexed_common(cl, prim, gpu_vbo, vert_count,
                                         gpu_ibo, index_count, active_mtx,
                                         cpu_transformed, true);
}

VgcxResult vgcx_cmdlist_end_record(VgcxCmdList *cl) {
    if (!g_vgcx.initialized) return VGCX_ERR_NOT_INIT;
    if (!cl || !cl->recording) return VGCX_ERR_INVALID_ARG;

    cl->recording = false;

#ifndef VITAGCX_HOST_ONLY
    if (!cl->dctx) return VGCX_ERR_INVALID_ARG;
    if (vgxm_cmdlist_end(cl->dctx, &cl->gxm_cl) != VGXM_OK) {
        cl->valid = false;
        return VGCX_ERR_VGXM;
    }
    cl->valid = vgxm_cmdlist_is_valid(&cl->gxm_cl);
    return cl->valid ? VGCX_OK : VGCX_ERR_VGXM;
#else
    cl->valid = true;
    return VGCX_OK;
#endif
}

void vgcx_cmdlist_reset(VgcxCmdList *cl) {
    if (!cl) return;
#ifndef VITAGCX_HOST_ONLY
    if (cl->recording && cl->dctx) {
        VgxmCmdList discard;
        (void)vgxm_cmdlist_end(cl->dctx, &discard);
    }
    vgxm_cmdlist_reset(&cl->gxm_cl);
#endif
    cl->recording      = false;
    cl->valid          = false;
    cl->draw_count     = 0u;
    cl->recorded_verts = 0u;
    cl->recorded_tris  = 0u;
}

VgcxResult vgcx_cmdlist_execute(VgcxCtx *ctx, const VgcxCmdList *cl) {
    if (!g_vgcx.initialized) return VGCX_ERR_NOT_INIT;
    if (!ctx_matches_active(ctx)) return VGCX_ERR_INVALID_ARG;
    if (!g_vgcx.in_frame) return VGCX_ERR_INVALID_ARG;
    if (!cl || !cl->valid || cl->recording) return VGCX_ERR_INVALID_ARG;

#ifndef VITAGCX_HOST_ONLY
    if (!vgxm_cmdlist_is_valid(&cl->gxm_cl)) return VGCX_ERR_INVALID_ARG;
    VgxmResult res = vgxm_cmdlist_execute(&cl->gxm_cl);
    /* Synchronize both VitaGXM and VitaGCX shadow caches so subsequent immediate draws
     * re-emit any state modified by the executed command list. */
    vgxm_flush_state_cache();
    vgcx_invalidate_hw_state_cache();
    vgcx_apply_viewport_and_scissor();
    if (res != VGXM_OK) return VGCX_ERR_VGXM;
#endif

    g_vgcx.stats.draws_total         += cl->draw_count;
    g_vgcx.stats.vertices_submitted  += cl->recorded_verts;
    g_vgcx.stats.triangles_submitted += cl->recorded_tris;
    return VGCX_OK;
}

bool vgcx_cmdlist_is_valid(const VgcxCmdList *cl) {
    if (!cl || !cl->valid || cl->recording) return false;
#ifndef VITAGCX_HOST_ONLY
    return vgxm_cmdlist_is_valid(&cl->gxm_cl);
#else
    return true;
#endif
}

uint32_t vgcx_cmdlist_draw_count(const VgcxCmdList *cl) {
    return cl ? cl->draw_count : 0u;
}
