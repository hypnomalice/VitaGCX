/* SPDX-License-Identifier: MIT */
#include "vgcx_internal.h"

void vgcx_set_efb_size(uint32_t width, uint32_t height) {
    if (width > 0u)  g_vgcx.efb_w = width;
    if (height > 0u) g_vgcx.efb_h = height;
    vgcx_apply_viewport_and_scissor();
}

void vgcx_set_aspect_mode(VgcxAspectMode mode) {
    g_vgcx.aspect_mode = mode;
    vgcx_apply_viewport_and_scissor();
}

void vgcx_set_shader_tier(VgcxShaderTier tier) {
    if (g_vgcx.shader_tier_override != tier) {
        g_vgcx.shader_tier_override = tier;
#ifndef VITAGCX_HOST_ONLY
        g_vgcx.shader_state_dirty = true;
        g_vgcx.pipe_state_dirty   = true;
#endif
    }
}

void vgcx_get_stats(VgcxStats *out_stats) {
    if (!out_stats) return;
    *out_stats = g_vgcx.stats;
}

VgcxCtx *vgcx_get_ctx(void) {
    return g_vgcx.initialized ? (VgcxCtx *)&g_vgcx : NULL;
}

#ifdef VITAGCX_HOST_ONLY

VgcxResult vgcx_init(const VgcxDesc *desc) {
    if (g_vgcx.initialized) return VGCX_ERR_ALREADY_INIT;
    memset(&g_vgcx, 0, sizeof(g_vgcx));
    if (desc) g_vgcx.desc = *desc;
    else      vgcx_desc_defaults(&g_vgcx.desc);
    vgcx_state_reset_defaults(&g_vgcx);
    g_vgcx.imm_capacity = g_vgcx.desc.imm_vertex_capacity ? g_vgcx.desc.imm_vertex_capacity : 8192u;
    g_vgcx.imm_verts    = (VgcxVertex *)malloc((size_t)g_vgcx.imm_capacity * sizeof(VgcxVertex));
    if (!g_vgcx.imm_verts) return VGCX_ERR_OUT_OF_MEMORY;
    g_vgcx.initialized = true;
    return VGCX_OK;
}

void vgcx_shutdown(void) {
    free(g_vgcx.imm_verts);
    memset(&g_vgcx, 0, sizeof(g_vgcx));
}

VgcxResult vgcx_begin_frame(bool manage_pass, const VgcxColor *clear_color, float clear_depth) {
    (void)manage_pass; (void)clear_color; (void)clear_depth;
    if (!g_vgcx.initialized) return VGCX_ERR_NOT_INIT;
    memset(&g_vgcx.stats, 0, sizeof(g_vgcx.stats));
    g_vgcx.in_frame = true;
    g_vgcx.frame_counter++;
    return VGCX_OK;
}

VgcxResult vgcx_end_frame(void) {
    if (!g_vgcx.initialized) return VGCX_ERR_NOT_INIT;
    g_vgcx.in_frame = false;
    return VGCX_OK;
}

void vgcx_apply_viewport_and_scissor(void) {}
void vgcx_clear_efb(bool clear_color, bool clear_depth) { (void)clear_color; (void)clear_depth; }
void vgcx_invalidate_tex_all(void) {}
void vgcx_invalidate_dl_cache(void) {}
VgcxResult vgcx_shadergen_load_bank_file(const char *path) { (void)path; return VGCX_OK; }
VgcxResult vgcx_shadergen_load_bank_mem(const void *data, size_t bytes) { (void)data; (void)bytes; return VGCX_OK; }
void vgcx_shadergen_unload_bank(void) {}
void vgcx_shadergen_enable_miss_dump(const char *dump_dir) { (void)dump_dir; }
void vgcx_shadergen_enable_runtime_cg(const char *cache_dir) { (void)cache_dir; }
void vgcx_shadergen_set_miss_callback(VgcxShaderMissFn fn, void *user) { (void)fn; (void)user; }
void vgcx_copy_tex(void *dest_key, bool clear) { (void)dest_key; (void)clear; g_vgcx.stats.efb_copies++; }
VgcxResult vgcx_begin_subtarget(void *dest_key, uint16_t width, uint16_t height, bool cc, bool cd) {
    (void)dest_key; (void)width; (void)height; (void)cc; (void)cd; return VGCX_OK;
}
VgcxResult vgcx_end_subtarget(void) { return VGCX_OK; }

void vgcx_submit_primitive(VgcxPrimitive prim, const VgcxVertex *verts, uint32_t vert_count,
                          const uint16_t *indices, uint32_t index_count) {
    (void)prim; (void)verts; (void)indices;
    if (g_vgcx.cull_mode == VGCX_CULL_ALL) {
        g_vgcx.stats.draws_culled_cpu++;
        return;
    }
    g_vgcx.stats.draws_total++;
    g_vgcx.stats.vertices_submitted += vert_count;
    if (prim <= VGCX_TRIANGLEFAN) g_vgcx.stats.triangles_submitted += index_count / 3u;
}

void vgcx_submit_indexed(VgcxPrimitive prim, const VgcxVertex *verts, uint32_t vert_count,
                         const uint16_t *indices, uint32_t index_count) {
    if (!g_vgcx.initialized || !g_vgcx.in_frame || !verts || vert_count == 0u) return;
    uint32_t ic = indices ? index_count : vert_count;
    if (!indices && prim == VGCX_TRIANGLESTRIP) {
        if (vert_count < 3u) return;
        ic = (vert_count - 2u) * 3u;
    }
    vgcx_submit_primitive(prim, verts, vert_count, indices, ic);
}

void vgcx_submit_gpu_indexed(VgcxPrimitive prim, const VgcxGpuVertex *gpu_vbo, uint32_t vert_count,
                             const uint16_t *gpu_ibo, uint32_t index_count,
                             uint8_t active_mtx, bool cpu_transformed) {
    (void)gpu_vbo; (void)gpu_ibo; (void)active_mtx; (void)cpu_transformed;
    if (!g_vgcx.initialized || !g_vgcx.in_frame || index_count == 0u) return;
    if (g_vgcx.cull_mode == VGCX_CULL_ALL) { g_vgcx.stats.draws_culled_cpu++; return; }
    g_vgcx.stats.draws_total++;
    g_vgcx.stats.vertices_submitted += vert_count;
    if (prim <= VGCX_TRIANGLEFAN) g_vgcx.stats.triangles_submitted += index_count / 3u;
}

void vgcx_submit_gpu_indexed_u32(VgcxPrimitive prim, const VgcxGpuVertex *gpu_vbo, uint32_t vert_count,
                                 const uint32_t *gpu_ibo, uint32_t index_count,
                                 uint8_t active_mtx, bool cpu_transformed) {
    (void)gpu_vbo; (void)gpu_ibo; (void)active_mtx; (void)cpu_transformed;
    if (!g_vgcx.initialized || !g_vgcx.in_frame || index_count == 0u) return;
    if (g_vgcx.cull_mode == VGCX_CULL_ALL) { g_vgcx.stats.draws_culled_cpu++; return; }
    g_vgcx.stats.draws_total++;
    g_vgcx.stats.vertices_submitted += vert_count;
    if (prim <= VGCX_TRIANGLEFAN) g_vgcx.stats.triangles_submitted += index_count / 3u;
}

static void host_dl_cb(VgcxPrimitive prim, const VgcxVertex *verts, uint32_t vert_count,
                       const uint16_t *indices, uint32_t index_count, void *ud) {
    (void)ud;
    vgcx_submit_primitive(prim, verts, vert_count, indices, index_count);
}

void vgcx_call_display_list(const void *list, uint32_t nbytes) {
    if (!list || nbytes == 0u) return;
    g_vgcx.stats.dl_cache_misses++;
    vgcx_dl_parse(list, nbytes, &g_vgcx.layout, host_dl_cb, NULL);
}

#else /* PS Vita VitaGXM backend */

VgcxResult vgcx_init(const VgcxDesc *desc) {
    if (g_vgcx.initialized) return VGCX_ERR_ALREADY_INIT;
    memset(&g_vgcx, 0, sizeof(g_vgcx));
    if (desc) g_vgcx.desc = *desc;
    else      vgcx_desc_defaults(&g_vgcx.desc);

    vgcx_state_reset_defaults(&g_vgcx);
    g_vgcx.active_subtarget = -1;

    g_vgcx.imm_capacity = g_vgcx.desc.imm_vertex_capacity ? g_vgcx.desc.imm_vertex_capacity : 8192u;
    g_vgcx.imm_verts    = (VgcxVertex *)malloc((size_t)g_vgcx.imm_capacity * sizeof(VgcxVertex));
    if (!g_vgcx.imm_verts) return VGCX_ERR_OUT_OF_MEMORY;

    VgcxResult res = vgcx_render_init();
    if (res != VGCX_OK) {
        free(g_vgcx.imm_verts);
        memset(&g_vgcx, 0, sizeof(g_vgcx));
        return res;
    }
    g_vgcx.initialized = true;
    return VGCX_OK;
}

void vgcx_shutdown(void) {
    if (!g_vgcx.initialized) return;
    vgcx_render_shutdown();
    for (uint32_t i = 0; i < VGCX_MAX_SUBTARGETS; ++i) {
        if (g_vgcx.subtargets[i].in_use && g_vgcx.subtargets[i].target) {
            vgxm_target_destroy(g_vgcx.subtargets[i].target);
        }
    }
    free(g_vgcx.imm_verts);
    memset(&g_vgcx, 0, sizeof(g_vgcx));
}

static void get_active_target_size(uint32_t *out_w, uint32_t *out_h) {
    if (g_vgcx.active_subtarget >= 0 && g_vgcx.active_subtarget < (int32_t)VGCX_MAX_SUBTARGETS) {
        VgcxSubtargetEntry *st = &g_vgcx.subtargets[g_vgcx.active_subtarget];
        if (st->in_use) {
            *out_w = st->width;
            *out_h = st->height;
            return;
        }
    }
    vgxm_get_render_resolution(out_w, out_h);
}

static void map_efb_rect(float rx, float ry, float rw, float rh,
                         float *ox, float *oy, float *ow, float *oh) {
    uint32_t tw = VGXM_DISPLAY_WIDTH, th = VGXM_DISPLAY_HEIGHT;
    get_active_target_size(&tw, &th);

    if (g_vgcx.active_subtarget >= 0 || g_vgcx.aspect_mode == VGCX_ASPECT_NATIVE_1TO1) {
        /* Subtargets or 1:1 native mode map directly (scaled if EFB > subtarget) */
        if (g_vgcx.active_subtarget >= 0 && g_vgcx.efb_w > 0u && g_vgcx.efb_h > 0u) {
            float sx = (float)tw / (float)g_vgcx.efb_w;
            float sy = (float)th / (float)g_vgcx.efb_h;
            *ox = rx * sx;
            *oy = ry * sy;
            *ow = rw * sx;
            *oh = rh * sy;
        } else {
            *ox = rx; *oy = ry; *ow = rw; *oh = rh;
        }
        return;
    }

    float efb_w = (float)(g_vgcx.efb_w ? g_vgcx.efb_w : VGCX_DEFAULT_EFB_WIDTH);
    float efb_h = (float)(g_vgcx.efb_h ? g_vgcx.efb_h : VGCX_DEFAULT_EFB_HEIGHT);

    if (g_vgcx.aspect_mode == VGCX_ASPECT_4_3_PILLARBOX) {
        float target_w = (float)th * (4.0f / 3.0f);
        if (target_w > (float)tw) target_w = (float)tw;
        float x_pad = ((float)tw - target_w) * 0.5f;
        float sx = target_w / efb_w;
        float sy = (float)th / efb_h;
        *ox = x_pad + rx * sx;
        *oy = ry * sy;
        *ow = rw * sx;
        *oh = rh * sy;
    } else {
        float sx = (float)tw / efb_w;
        float sy = (float)th / efb_h;
        *ox = rx * sx;
        *oy = ry * sy;
        *ow = rw * sx;
        *oh = rh * sy;
    }
}

void vgcx_compute_viewport_and_scissor(float *out_vx, float *out_vy,
                                       float *out_vw, float *out_vh,
                                       float *out_near, float *out_far,
                                       uint32_t *out_sx, uint32_t *out_sy,
                                       uint32_t *out_sw, uint32_t *out_sh) {
    float vx, vy, vw, vh;
    map_efb_rect(g_vgcx.vp_x, g_vgcx.vp_y, g_vgcx.vp_w, g_vgcx.vp_h, &vx, &vy, &vw, &vh);
    if (vw < 1.0f) vw = 1.0f;
    if (vh < 1.0f) vh = 1.0f;

    uint32_t tw = VGXM_DISPLAY_WIDTH, th = VGXM_DISPLAY_HEIGHT;
    get_active_target_size(&tw, &th);

    float sx, sy, sw, sh;
    float src_x = (float)((int32_t)g_vgcx.sc_x - g_vgcx.sc_ox);
    float src_y = (float)((int32_t)g_vgcx.sc_y - g_vgcx.sc_oy);
    map_efb_rect(src_x, src_y, (float)g_vgcx.sc_w, (float)g_vgcx.sc_h, &sx, &sy, &sw, &sh);

    if (sx < 0.0f) { sw += sx; sx = 0.0f; }
    if (sy < 0.0f) { sh += sy; sy = 0.0f; }
    uint32_t ux = (uint32_t)sx;
    uint32_t uy = (uint32_t)sy;
    uint32_t uw = (sw > 1.0f) ? (uint32_t)(sw + 0.5f) : 1u;
    uint32_t uh = (sh > 1.0f) ? (uint32_t)(sh + 0.5f) : 1u;
    if (ux >= tw) ux = tw - 1u;
    if (uy >= th) uy = th - 1u;
    if (ux + uw > tw) uw = tw - ux;
    if (uy + uh > th) uh = th - uy;
    if (uw == 0u) uw = 1u;
    if (uh == 0u) uh = 1u;

    if (out_vx)   *out_vx   = vx;
    if (out_vy)   *out_vy   = vy;
    if (out_vw)   *out_vw   = vw;
    if (out_vh)   *out_vh   = vh;
    if (out_near) *out_near = g_vgcx.vp_near;
    if (out_far)  *out_far  = g_vgcx.vp_far;
    if (out_sx)   *out_sx   = ux;
    if (out_sy)   *out_sy   = uy;
    if (out_sw)   *out_sw   = uw;
    if (out_sh)   *out_sh   = uh;
}

void vgcx_invalidate_hw_state_cache(void) {
    g_vgcx.last_bound_pipe = NULL;
    g_vgcx.hw_state_valid  = false;
    g_vgcx.last_bound_vbo  = NULL;
    memset(g_vgcx.last_bound_tex, 0, sizeof(g_vgcx.last_bound_tex));
}

void vgcx_apply_viewport_and_scissor(void) {
    if (!g_vgcx.initialized || !g_vgcx.in_frame) return;

    float vx, vy, vw, vh, vnear, vfar;
    uint32_t ux, uy, uw, uh;
    vgcx_compute_viewport_and_scissor(&vx, &vy, &vw, &vh, &vnear, &vfar,
                                      &ux, &uy, &uw, &uh);
    vgxm_set_viewport(vx, vy, vw, vh, vnear, vfar);
    vgxm_set_scissor(ux, uy, uw, uh);
}

VgcxResult vgcx_begin_frame(bool manage_pass, const VgcxColor *clear_color, float clear_depth) {
    if (!g_vgcx.initialized) return VGCX_ERR_NOT_INIT;

    memset(&g_vgcx.stats, 0, sizeof(g_vgcx.stats));
    g_vgcx.stats.pipeline_cache_size = g_vgcx.pipe_count;
    for (uint32_t i = 0; i < g_vgcx.tex_cap; ++i) {
        if (g_vgcx.tex_cache && g_vgcx.tex_cache[i].in_use) g_vgcx.stats.tex_cache_resident++;
    }

    g_vgcx.frame_counter++;
    g_vgcx.managed_pass = manage_pass;
    g_vgcx.active_subtarget = -1;

    if (manage_pass) {
        VgxmClear clr;
        memset(&clr, 0, sizeof(clr));
        if (clear_color) {
            clr.clear_color = true;
            clr.r = (float)clear_color->r * (1.0f / 255.0f);
            clr.g = (float)clear_color->g * (1.0f / 255.0f);
            clr.b = (float)clear_color->b * (1.0f / 255.0f);
            clr.a = (float)clear_color->a * (1.0f / 255.0f);
        }
        if (clear_depth >= 0.0f) {
            clr.clear_depth = true;
            clr.depth       = clear_depth;
        }
        if (vgxm_begin_pass(NULL, (clr.clear_color || clr.clear_depth) ? &clr : NULL) != VGXM_OK) {
            return VGCX_ERR_VGXM;
        }
    }

    g_vgcx.in_frame = true;
    g_vgcx.last_bound_pipe = NULL;
    g_vgcx.hw_state_valid  = false;
    g_vgcx.last_bound_vbo  = NULL;
    memset(g_vgcx.last_bound_tex, 0, sizeof(g_vgcx.last_bound_tex));
    vgcx_apply_viewport_and_scissor();
    return VGCX_OK;
}

VgcxResult vgcx_end_frame(void) {
    if (!g_vgcx.initialized) return VGCX_ERR_NOT_INIT;
    if (g_vgcx.active_subtarget >= 0) {
        vgcx_end_subtarget();
    }
    if (g_vgcx.managed_pass) {
        if (vgxm_end_pass() != VGXM_OK) {
            g_vgcx.in_frame = false;
            g_vgcx.managed_pass = false;
            return VGCX_ERR_VGXM;
        }
    }
    g_vgcx.in_frame = false;
    g_vgcx.managed_pass = false;
    return VGCX_OK;
}

void vgcx_clear_efb(bool clear_color, bool clear_depth) {
    if (!g_vgcx.initialized || !g_vgcx.in_frame) return;
    if (!clear_color && !clear_depth) return;
    VgxmClear clr;
    memset(&clr, 0, sizeof(clr));
    clr.clear_color = clear_color;
    clr.r = (float)g_vgcx.clear_color.r * (1.0f / 255.0f);
    clr.g = (float)g_vgcx.clear_color.g * (1.0f / 255.0f);
    clr.b = (float)g_vgcx.clear_color.b * (1.0f / 255.0f);
    clr.a = (float)g_vgcx.clear_color.a * (1.0f / 255.0f);
    clr.clear_depth = clear_depth;
    clr.depth       = (float)g_vgcx.clear_z / 16777215.0f;
    vgxm_clear(&clr);
    g_vgcx.last_bound_pipe = NULL;
    g_vgcx.hw_state_valid  = false;
    g_vgcx.last_bound_vbo  = NULL;
    memset(g_vgcx.last_bound_tex, 0, sizeof(g_vgcx.last_bound_tex));
}

uint32_t vgcx_register_external_texture(const VgxmTexture *tex) {
    if (!g_vgcx.initialized || !tex) return 0u;
    for (uint32_t i = 0; i < VGCX_MAX_EXTERNAL_TEX; ++i) {
        if (!g_vgcx.external_tex[i]) {
            g_vgcx.external_tex[i] = tex;
            return i + 1u;
        }
    }
    return 0u;
}

void vgcx_unregister_external_texture(uint32_t external_id) {
    if (!g_vgcx.initialized || external_id == 0u || external_id > VGCX_MAX_EXTERNAL_TEX) return;
    g_vgcx.external_tex[external_id - 1u] = NULL;
}

static int32_t find_or_create_subtarget(void *dest_key, uint16_t width, uint16_t height) {
    if (!dest_key || width == 0u || height == 0u) return -1;
    /* Align to SGX543 tile/transfer friendly multiples (min 16x16, stride multiple of 8) */
    uint16_t aw = (uint16_t)((width  + 7u) & ~7u);
    uint16_t ah = (uint16_t)((height + 7u) & ~7u);
    if (aw < 16u) aw = 16u;
    if (ah < 16u) ah = 16u;

    int32_t free_slot = -1;
    for (int32_t i = 0; i < (int32_t)VGCX_MAX_SUBTARGETS; ++i) {
        VgcxSubtargetEntry *e = &g_vgcx.subtargets[i];
        if (e->in_use && e->dest_key == dest_key) {
            if (e->width == aw && e->height == ah) return i;
            if (e->target) vgxm_target_destroy(e->target);
            e->target = NULL;
            e->in_use = false;
            free_slot = i;
            break;
        }
        if (!e->in_use && free_slot < 0) free_slot = i;
    }
    if (free_slot < 0) return -1;

    VgxmTargetDesc td;
    vgxm_target_desc_defaults(&td, aw, ah);
    td.with_depth       = true;
    td.swizzled         = false;
    td.scenes_per_frame = 2u;
    VgxmTarget *tgt = vgxm_target_create(&td);
    if (!tgt) return -1;

    g_vgcx.subtargets[free_slot].dest_key = dest_key;
    g_vgcx.subtargets[free_slot].width    = aw;
    g_vgcx.subtargets[free_slot].height   = ah;
    g_vgcx.subtargets[free_slot].target   = tgt;
    g_vgcx.subtargets[free_slot].in_use   = true;
    return free_slot;
}

VgcxResult vgcx_begin_subtarget(void *dest_key, uint16_t width, uint16_t height,
                              bool clear_color, bool clear_depth) {
    if (!g_vgcx.initialized) return VGCX_ERR_NOT_INIT;
    if (g_vgcx.active_subtarget >= 0) return VGCX_ERR_INVALID_ARG;

    int32_t slot = find_or_create_subtarget(dest_key, width, height);
    if (slot < 0) return VGCX_ERR_OUT_OF_MEMORY;

    /* Pause an active managed main pass so VitaGXM never sees nested passes */
    bool paused_main = false;
    if (g_vgcx.managed_pass && g_vgcx.in_frame) {
        if (vgxm_end_pass() != VGXM_OK) {
            return VGCX_ERR_VGXM;
        }
        paused_main = true;
    }

    VgxmClear clr;
    memset(&clr, 0, sizeof(clr));
    clr.clear_color = clear_color;
    clr.r = (float)g_vgcx.clear_color.r * (1.0f / 255.0f);
    clr.g = (float)g_vgcx.clear_color.g * (1.0f / 255.0f);
    clr.b = (float)g_vgcx.clear_color.b * (1.0f / 255.0f);
    clr.a = (float)g_vgcx.clear_color.a * (1.0f / 255.0f);
    clr.clear_depth = clear_depth;
    clr.depth       = (float)g_vgcx.clear_z / 16777215.0f;

    if (vgxm_begin_pass(g_vgcx.subtargets[slot].target,
                        (clear_color || clear_depth) ? &clr : NULL) != VGXM_OK) {
        if (paused_main) {
            vgxm_begin_pass(NULL, NULL);
        }
        return VGCX_ERR_VGXM;
    }
    g_vgcx.subtarget_paused_main_pass = paused_main;
    g_vgcx.active_subtarget = slot;
    g_vgcx.in_frame         = true;
    g_vgcx.last_bound_pipe  = NULL;
    g_vgcx.hw_state_valid   = false;
    g_vgcx.last_bound_vbo   = NULL;
    memset(g_vgcx.last_bound_tex, 0, sizeof(g_vgcx.last_bound_tex));
    vgcx_apply_viewport_and_scissor();
    return VGCX_OK;
}

VgcxResult vgcx_end_subtarget(void) {
    if (!g_vgcx.initialized || g_vgcx.active_subtarget < 0) return VGCX_ERR_INVALID_ARG;
    VgxmResult mr = vgxm_end_pass();
    bool resume_main = g_vgcx.subtarget_paused_main_pass;
    g_vgcx.subtarget_paused_main_pass = false;
    g_vgcx.active_subtarget = -1;
    g_vgcx.last_bound_pipe  = NULL;
    g_vgcx.hw_state_valid   = false;
    g_vgcx.last_bound_vbo   = NULL;
    memset(g_vgcx.last_bound_tex, 0, sizeof(g_vgcx.last_bound_tex));
    g_vgcx.stats.efb_copies++;
    if (resume_main) {
        VgxmResult rr = vgxm_begin_pass(NULL, NULL);
        if (rr == VGXM_OK) {
            vgcx_apply_viewport_and_scissor();
        } else if (mr == VGXM_OK) {
            mr = rr;
        }
    }
    return (mr == VGXM_OK) ? VGCX_OK : VGCX_ERR_VGXM;
}

void vgcx_copy_tex(void *dest_key, bool clear) {
    if (!g_vgcx.initialized) return;
    g_vgcx.stats.efb_copies++;
    /* If currently inside a dedicated subtarget for `dest_key`, the offscreen VgxmTarget
     * already holds the rendered pixels directly with zero main-framebuffer ForceStore! */
    if (g_vgcx.active_subtarget >= 0 &&
        g_vgcx.subtargets[g_vgcx.active_subtarget].dest_key == dest_key) {
        if (clear) vgcx_clear_efb(true, true);
        return;
    }
    /* Otherwise perform the optional EFB scissored clear requested by the game.
     * Callers needing zero-stall offscreen EFB captures should wrap the sub-pass in
     * vgcx_begin_subtarget(dest_key, w, h, ...) / vgcx_end_subtarget(). */
    if (clear) {
        vgcx_clear_efb(true, true);
    }
}

void vgcx_invalidate_tex_all(void) {
    if (!g_vgcx.initialized) return;
    vgcx_tex_cache_invalidate_all();
}

void vgcx_invalidate_dl_cache(void) {
    if (!g_vgcx.initialized) return;
    vgcx_dl_cache_invalidate_all();
}

#endif /* VITAGCX_HOST_ONLY */
