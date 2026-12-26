/* SPDX-License-Identifier: MIT */
#include "vgx_internal.h"

void vgx_set_efb_size(uint32_t width, uint32_t height) {
    if (width > 0u)  g_vgx.efb_w = width;
    if (height > 0u) g_vgx.efb_h = height;
    vgx_apply_viewport_and_scissor();
}

void vgx_set_aspect_mode(VgxAspectMode mode) {
    g_vgx.aspect_mode = mode;
    vgx_apply_viewport_and_scissor();
}

void vgx_set_shader_tier(VgxShaderTier tier) {
    g_vgx.shader_tier_override = tier;
}

void vgx_get_stats(VgxStats *out_stats) {
    if (!out_stats) return;
    *out_stats = g_vgx.stats;
}

#ifdef VITAGX_HOST_ONLY

VgxResult vgx_init(const VgxDesc *desc) {
    if (g_vgx.initialized) return VGX_ERR_ALREADY_INIT;
    memset(&g_vgx, 0, sizeof(g_vgx));
    if (desc) g_vgx.desc = *desc;
    else      vgx_desc_defaults(&g_vgx.desc);
    vgx_state_reset_defaults(&g_vgx);
    g_vgx.imm_capacity = g_vgx.desc.imm_vertex_capacity ? g_vgx.desc.imm_vertex_capacity : 8192u;
    g_vgx.imm_verts    = (VgxVertex *)malloc((size_t)g_vgx.imm_capacity * sizeof(VgxVertex));
    if (!g_vgx.imm_verts) return VGX_ERR_OUT_OF_MEMORY;
    g_vgx.initialized = true;
    return VGX_OK;
}

void vgx_shutdown(void) {
    free(g_vgx.imm_verts);
    memset(&g_vgx, 0, sizeof(g_vgx));
}

VgxResult vgx_begin_frame(bool manage_pass, const VgxColor *clear_color, float clear_depth) {
    (void)manage_pass; (void)clear_color; (void)clear_depth;
    if (!g_vgx.initialized) return VGX_ERR_NOT_INIT;
    memset(&g_vgx.stats, 0, sizeof(g_vgx.stats));
    g_vgx.in_frame = true;
    g_vgx.frame_counter++;
    return VGX_OK;
}

VgxResult vgx_end_frame(void) {
    if (!g_vgx.initialized) return VGX_ERR_NOT_INIT;
    g_vgx.in_frame = false;
    return VGX_OK;
}

void vgx_apply_viewport_and_scissor(void) {}
void vgx_clear_efb(bool clear_color, bool clear_depth) { (void)clear_color; (void)clear_depth; }
void vgx_invalidate_tex_all(void) {}
void vgx_invalidate_dl_cache(void) {}
VgxResult vgx_shadergen_load_bank_file(const char *path) { (void)path; return VGX_OK; }
VgxResult vgx_shadergen_load_bank_mem(const void *data, size_t bytes) { (void)data; (void)bytes; return VGX_OK; }
void vgx_shadergen_unload_bank(void) {}
void vgx_shadergen_enable_miss_dump(const char *dump_dir) { (void)dump_dir; }
void vgx_shadergen_enable_runtime_cg(const char *cache_dir) { (void)cache_dir; }
void vgx_copy_tex(void *dest_key, bool clear) { (void)dest_key; (void)clear; g_vgx.stats.efb_copies++; }
VgxResult vgx_begin_subtarget(void *dest_key, uint16_t width, uint16_t height, bool cc, bool cd) {
    (void)dest_key; (void)width; (void)height; (void)cc; (void)cd; return VGX_OK;
}
VgxResult vgx_end_subtarget(void) { return VGX_OK; }

void vgx_submit_primitive(VgxPrimitive prim, const VgxVertex *verts, uint32_t vert_count,
                          const uint16_t *indices, uint32_t index_count) {
    (void)prim; (void)verts; (void)indices;
    if (g_vgx.cull_mode == VGX_CULL_ALL) {
        g_vgx.stats.draws_culled_cpu++;
        return;
    }
    g_vgx.stats.draws_total++;
    g_vgx.stats.vertices_submitted += vert_count;
    if (prim <= VGX_TRIANGLEFAN) g_vgx.stats.triangles_submitted += index_count / 3u;
}

static void host_dl_cb(VgxPrimitive prim, const VgxVertex *verts, uint32_t vert_count,
                       const uint16_t *indices, uint32_t index_count, void *ud) {
    (void)ud;
    vgx_submit_primitive(prim, verts, vert_count, indices, index_count);
}

void vgx_call_display_list(const void *list, uint32_t nbytes) {
    if (!list || nbytes == 0u) return;
    g_vgx.stats.dl_cache_misses++;
    vgx_dl_parse(list, nbytes, &g_vgx.layout, host_dl_cb, NULL);
}

#else /* PS Vita VitaGXM backend */

VgxResult vgx_init(const VgxDesc *desc) {
    if (g_vgx.initialized) return VGX_ERR_ALREADY_INIT;
    memset(&g_vgx, 0, sizeof(g_vgx));
    if (desc) g_vgx.desc = *desc;
    else      vgx_desc_defaults(&g_vgx.desc);

    vgx_state_reset_defaults(&g_vgx);
    g_vgx.active_subtarget = -1;

    g_vgx.imm_capacity = g_vgx.desc.imm_vertex_capacity ? g_vgx.desc.imm_vertex_capacity : 8192u;
    g_vgx.imm_verts    = (VgxVertex *)malloc((size_t)g_vgx.imm_capacity * sizeof(VgxVertex));
    if (!g_vgx.imm_verts) return VGX_ERR_OUT_OF_MEMORY;

    VgxResult res = vgx_render_init();
    if (res != VGX_OK) {
        free(g_vgx.imm_verts);
        memset(&g_vgx, 0, sizeof(g_vgx));
        return res;
    }
    g_vgx.initialized = true;
    return VGX_OK;
}

void vgx_shutdown(void) {
    if (!g_vgx.initialized) return;
    vgx_render_shutdown();
    for (uint32_t i = 0; i < VGX_MAX_SUBTARGETS; ++i) {
        if (g_vgx.subtargets[i].in_use && g_vgx.subtargets[i].target) {
            vgxm_target_destroy(g_vgx.subtargets[i].target);
        }
    }
    free(g_vgx.imm_verts);
    memset(&g_vgx, 0, sizeof(g_vgx));
}

static void get_active_target_size(uint32_t *out_w, uint32_t *out_h) {
    if (g_vgx.active_subtarget >= 0 && g_vgx.active_subtarget < (int32_t)VGX_MAX_SUBTARGETS) {
        VgxSubtargetEntry *st = &g_vgx.subtargets[g_vgx.active_subtarget];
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

    if (g_vgx.active_subtarget >= 0 || g_vgx.aspect_mode == VGX_ASPECT_NATIVE_1TO1) {
        /* Subtargets or 1:1 native mode map directly (scaled if EFB > subtarget) */
        if (g_vgx.active_subtarget >= 0 && g_vgx.efb_w > 0u && g_vgx.efb_h > 0u) {
            float sx = (float)tw / (float)g_vgx.efb_w;
            float sy = (float)th / (float)g_vgx.efb_h;
            *ox = rx * sx;
            *oy = ry * sy;
            *ow = rw * sx;
            *oh = rh * sy;
        } else {
            *ox = rx; *oy = ry; *ow = rw; *oh = rh;
        }
        return;
    }

    float efb_w = (float)(g_vgx.efb_w ? g_vgx.efb_w : VGX_DEFAULT_EFB_WIDTH);
    float efb_h = (float)(g_vgx.efb_h ? g_vgx.efb_h : VGX_DEFAULT_EFB_HEIGHT);

    if (g_vgx.aspect_mode == VGX_ASPECT_4_3_PILLARBOX) {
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

void vgx_apply_viewport_and_scissor(void) {
    if (!g_vgx.initialized || !g_vgx.in_frame) return;

    float vx, vy, vw, vh;
    map_efb_rect(g_vgx.vp_x, g_vgx.vp_y, g_vgx.vp_w, g_vgx.vp_h, &vx, &vy, &vw, &vh);
    if (vw < 1.0f) vw = 1.0f;
    if (vh < 1.0f) vh = 1.0f;
    vgxm_set_viewport(vx, vy, vw, vh, g_vgx.vp_near, g_vgx.vp_far);

    uint32_t tw = VGXM_DISPLAY_WIDTH, th = VGXM_DISPLAY_HEIGHT;
    get_active_target_size(&tw, &th);

    float sx, sy, sw, sh;
    float src_x = (float)((int32_t)g_vgx.sc_x - g_vgx.sc_ox);
    float src_y = (float)((int32_t)g_vgx.sc_y - g_vgx.sc_oy);
    map_efb_rect(src_x, src_y, (float)g_vgx.sc_w, (float)g_vgx.sc_h, &sx, &sy, &sw, &sh);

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
    vgxm_set_scissor(ux, uy, uw, uh);
}

VgxResult vgx_begin_frame(bool manage_pass, const VgxColor *clear_color, float clear_depth) {
    if (!g_vgx.initialized) return VGX_ERR_NOT_INIT;

    memset(&g_vgx.stats, 0, sizeof(g_vgx.stats));
    g_vgx.stats.pipeline_cache_size = g_vgx.pipe_count;
    for (uint32_t i = 0; i < g_vgx.tex_cap; ++i) {
        if (g_vgx.tex_cache && g_vgx.tex_cache[i].in_use) g_vgx.stats.tex_cache_resident++;
    }

    g_vgx.frame_counter++;
    g_vgx.managed_pass = manage_pass;
    g_vgx.active_subtarget = -1;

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
            return VGX_ERR_VGXM;
        }
    }

    g_vgx.in_frame = true;
    vgx_apply_viewport_and_scissor();
    return VGX_OK;
}

VgxResult vgx_end_frame(void) {
    if (!g_vgx.initialized) return VGX_ERR_NOT_INIT;
    if (g_vgx.active_subtarget >= 0) {
        vgx_end_subtarget();
    }
    if (g_vgx.managed_pass) {
        if (vgxm_end_pass() != VGXM_OK) {
            g_vgx.in_frame = false;
            g_vgx.managed_pass = false;
            return VGX_ERR_VGXM;
        }
    }
    g_vgx.in_frame = false;
    g_vgx.managed_pass = false;
    return VGX_OK;
}

void vgx_clear_efb(bool clear_color, bool clear_depth) {
    if (!g_vgx.initialized || !g_vgx.in_frame) return;
    if (!clear_color && !clear_depth) return;
    VgxmClear clr;
    memset(&clr, 0, sizeof(clr));
    clr.clear_color = clear_color;
    clr.r = (float)g_vgx.clear_color.r * (1.0f / 255.0f);
    clr.g = (float)g_vgx.clear_color.g * (1.0f / 255.0f);
    clr.b = (float)g_vgx.clear_color.b * (1.0f / 255.0f);
    clr.a = (float)g_vgx.clear_color.a * (1.0f / 255.0f);
    clr.clear_depth = clear_depth;
    clr.depth       = (float)g_vgx.clear_z / 16777215.0f;
    vgxm_clear(&clr);
}

uint32_t vgx_register_external_texture(const VgxmTexture *tex) {
    if (!g_vgx.initialized || !tex) return 0u;
    for (uint32_t i = 0; i < VGX_MAX_EXTERNAL_TEX; ++i) {
        if (!g_vgx.external_tex[i]) {
            g_vgx.external_tex[i] = tex;
            return i + 1u;
        }
    }
    return 0u;
}

void vgx_unregister_external_texture(uint32_t external_id) {
    if (!g_vgx.initialized || external_id == 0u || external_id > VGX_MAX_EXTERNAL_TEX) return;
    g_vgx.external_tex[external_id - 1u] = NULL;
}

static int32_t find_or_create_subtarget(void *dest_key, uint16_t width, uint16_t height) {
    if (!dest_key || width == 0u || height == 0u) return -1;
    /* Align to SGX543 tile/transfer friendly multiples (min 16x16, stride multiple of 8) */
    uint16_t aw = (uint16_t)((width  + 7u) & ~7u);
    uint16_t ah = (uint16_t)((height + 7u) & ~7u);
    if (aw < 16u) aw = 16u;
    if (ah < 16u) ah = 16u;

    int32_t free_slot = -1;
    for (int32_t i = 0; i < (int32_t)VGX_MAX_SUBTARGETS; ++i) {
        VgxSubtargetEntry *e = &g_vgx.subtargets[i];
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

    g_vgx.subtargets[free_slot].dest_key = dest_key;
    g_vgx.subtargets[free_slot].width    = aw;
    g_vgx.subtargets[free_slot].height   = ah;
    g_vgx.subtargets[free_slot].target   = tgt;
    g_vgx.subtargets[free_slot].in_use   = true;
    return free_slot;
}

VgxResult vgx_begin_subtarget(void *dest_key, uint16_t width, uint16_t height,
                              bool clear_color, bool clear_depth) {
    if (!g_vgx.initialized) return VGX_ERR_NOT_INIT;
    if (g_vgx.active_subtarget >= 0) return VGX_ERR_INVALID_ARG;

    int32_t slot = find_or_create_subtarget(dest_key, width, height);
    if (slot < 0) return VGX_ERR_OUT_OF_MEMORY;

    VgxmClear clr;
    memset(&clr, 0, sizeof(clr));
    clr.clear_color = clear_color;
    clr.r = (float)g_vgx.clear_color.r * (1.0f / 255.0f);
    clr.g = (float)g_vgx.clear_color.g * (1.0f / 255.0f);
    clr.b = (float)g_vgx.clear_color.b * (1.0f / 255.0f);
    clr.a = (float)g_vgx.clear_color.a * (1.0f / 255.0f);
    clr.clear_depth = clear_depth;
    clr.depth       = (float)g_vgx.clear_z / 16777215.0f;

    if (vgxm_begin_pass(g_vgx.subtargets[slot].target,
                        (clear_color || clear_depth) ? &clr : NULL) != VGXM_OK) {
        return VGX_ERR_VGXM;
    }
    g_vgx.active_subtarget = slot;
    g_vgx.in_frame         = true;
    vgx_apply_viewport_and_scissor();
    return VGX_OK;
}

VgxResult vgx_end_subtarget(void) {
    if (!g_vgx.initialized || g_vgx.active_subtarget < 0) return VGX_ERR_INVALID_ARG;
    VgxmResult mr = vgxm_end_pass();
    g_vgx.active_subtarget = -1;
    g_vgx.stats.efb_copies++;
    return (mr == VGXM_OK) ? VGX_OK : VGX_ERR_VGXM;
}

void vgx_copy_tex(void *dest_key, bool clear) {
    if (!g_vgx.initialized) return;
    g_vgx.stats.efb_copies++;
    /* If currently inside a dedicated subtarget for `dest_key`, the offscreen VgxmTarget
     * already holds the rendered pixels directly with zero main-framebuffer ForceStore! */
    if (g_vgx.active_subtarget >= 0 &&
        g_vgx.subtargets[g_vgx.active_subtarget].dest_key == dest_key) {
        if (clear) vgx_clear_efb(true, true);
        return;
    }
    /* Otherwise perform the optional EFB scissored clear requested by the game.
     * Callers needing zero-stall offscreen EFB captures should wrap the sub-pass in
     * vgx_begin_subtarget(dest_key, w, h, ...) / vgx_end_subtarget(). */
    if (clear) {
        vgx_clear_efb(true, true);
    }
}

void vgx_invalidate_tex_all(void) {
    if (!g_vgx.initialized) return;
    vgx_tex_cache_invalidate_all();
}

void vgx_invalidate_dl_cache(void) {
    if (!g_vgx.initialized) return;
    vgx_dl_cache_invalidate_all();
}

#endif /* VITAGX_HOST_ONLY */
