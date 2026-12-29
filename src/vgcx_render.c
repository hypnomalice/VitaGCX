/* SPDX-License-Identifier: MIT */
#ifndef VITAGCX_HOST_ONLY

#include "vgcx_internal.h"
#include "vgcx_shader_bank_data.h"
#include <stdio.h>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

static void resolve_vert_uniforms(VgcxShaderProgram *p, const VgxmShader *vs) {
    p->u_proj       = vgxm_shader_uniform(vs, "u_proj");
    p->u_mv         = vgxm_shader_uniform(vs, "u_mv");
    p->u_mvp        = vgxm_shader_uniform(vs, "u_mvp");
    p->u_nrm_mtx    = vgxm_shader_uniform(vs, "u_nrm_mtx");
    p->u_chan_ctrl  = vgxm_shader_uniform(vs, "u_chan_ctrl");
    p->u_chan_mat   = vgxm_shader_uniform(vs, "u_chan_mat");
    p->u_chan_amb   = vgxm_shader_uniform(vs, "u_chan_amb");
    p->u_light_pos  = vgxm_shader_uniform(vs, "u_light_pos");
    p->u_light_dir  = vgxm_shader_uniform(vs, "u_light_dir");
    p->u_light_col   = vgxm_shader_uniform(vs, "u_light_col");
    p->u_light_attn  = vgxm_shader_uniform(vs, "u_light_attn");
    p->u_light_attn2 = vgxm_shader_uniform(vs, "u_light_attn2");
    p->u_texgen_cfg  = vgxm_shader_uniform(vs, "u_texgen_cfg");
    p->u_texmtx      = vgxm_shader_uniform(vs, "u_texmtx");
    p->u_postmtx     = vgxm_shader_uniform(vs, "u_postmtx");
    p->u_fog_params  = vgxm_shader_uniform(vs, "u_fog_params");
}

static void resolve_frag_uniforms(VgcxShaderProgram *p, const VgxmShader *fs) {
    p->u_tev_meta     = vgxm_shader_uniform(fs, "u_tev_meta");
    p->u_tev_order    = vgxm_shader_uniform(fs, "u_tev_order");
    p->u_tev_cin      = vgxm_shader_uniform(fs, "u_tev_cin");
    p->u_tev_cop      = vgxm_shader_uniform(fs, "u_tev_cop");
    p->u_tev_ain      = vgxm_shader_uniform(fs, "u_tev_ain");
    p->u_tev_aop      = vgxm_shader_uniform(fs, "u_tev_aop");
    p->u_tev_reg_init = vgxm_shader_uniform(fs, "u_tev_reg_init");
    p->u_tev_kcolor   = vgxm_shader_uniform(fs, "u_tev_kcolor");
    p->u_tev_swap     = vgxm_shader_uniform(fs, "u_tev_swap");
    p->u_alpha_cfg    = vgxm_shader_uniform(fs, "u_alpha_cfg");
    p->u_fog_color    = vgxm_shader_uniform(fs, "u_fog_color");
    p->u_ztex_cfg     = vgxm_shader_uniform(fs, "u_ztex_cfg");
    p->has_frag_uniforms = p->u_tev_meta.param || p->u_tev_order.param || p->u_tev_cin.param ||
                           p->u_tev_cop.param || p->u_tev_ain.param || p->u_tev_aop.param ||
                           p->u_tev_reg_init.param || p->u_tev_kcolor.param || p->u_tev_swap.param ||
                           p->u_alpha_cfg.param || p->u_fog_color.param || p->u_ztex_cfg.param;
}

static bool load_program_slot(VgxmBank *bank, VgcxShaderProgram *p,
                              const char *vname, const char *fname) {
    memset(p, 0, sizeof(*p));
    p->vshader = vgxm_bank_get_shader(bank, vname, VGXM_STAGE_VERTEX);
    p->fshader = vgxm_bank_get_shader(bank, fname, VGXM_STAGE_FRAGMENT);
    if (!p->vshader || !p->fshader) return false;
    resolve_vert_uniforms(p, p->vshader);
    resolve_frag_uniforms(p, p->fshader);
    return true;
}

VgcxResult vgcx_render_init(void) {
    g_vgcx.shader_bank = vgxm_bank_load_mem(kVgcxShaderBankGxb, sizeof(kVgcxShaderBankGxb));
    if (!g_vgcx.shader_bank) return VGCX_ERR_SHADER;

    if (!load_program_slot(g_vgcx.shader_bank, &g_vgcx.progs[0], "vgcx_fast_v", "vgcx_fast_f") ||
        !load_program_slot(g_vgcx.shader_bank, &g_vgcx.progs[1], "vgcx_std_v",  "vgcx_std_f")  ||
        !load_program_slot(g_vgcx.shader_bank, &g_vgcx.progs[2], "vgcx_full_v", "vgcx_full_f") ||
        !load_program_slot(g_vgcx.shader_bank, &g_vgcx.progs[3], "vgcx_fast_v", "vgcx_ztex_f")) {
        vgcx_render_shutdown();
        return VGCX_ERR_SHADER;
    }

    /* 1x1 white fallback texture so unbound TEXUNITs always sample cleanly */
    uint32_t white_px = 0xFFFFFFFFu;
    VgxmTextureDesc td;
    memset(&td, 0, sizeof(td));
    td.width        = 1u;
    td.height       = 1u;
    td.mip_levels   = 1u;
    td.format       = VGXM_TEX_RGBA8;
    td.domain       = VGXM_MEM_CDRAM;
    td.swizzled     = false;
    td.min_filter   = VGXM_FILTER_NEAREST;
    td.mag_filter   = VGXM_FILTER_NEAREST;
    td.wrap_u       = VGXM_WRAP_CLAMP;
    td.wrap_v       = VGXM_WRAP_CLAMP;
    td.initial_data = &white_px;
    g_vgcx.white_tex = vgxm_texture_create(&td);
    if (!g_vgcx.white_tex) {
        vgcx_render_shutdown();
        return VGCX_ERR_OUT_OF_MEMORY;
    }

    g_vgcx.pipe_cap = g_vgcx.desc.pipeline_cache_capacity ? g_vgcx.desc.pipeline_cache_capacity : 512u;
    if (g_vgcx.pipe_cap > 768u) g_vgcx.pipe_cap = 768u; /* Keep load <= 75% of fixed pipe_hash_tab[1024] */
    g_vgcx.tex_cap  = g_vgcx.desc.tex_cache_capacity      ? g_vgcx.desc.tex_cache_capacity      : 256u;
    g_vgcx.dl_cap   = g_vgcx.desc.dl_cache_capacity       ? g_vgcx.desc.dl_cache_capacity       : 256u;

    uint32_t th_size = 512u;
    while (th_size < g_vgcx.tex_cap * 2u && th_size < (1u << 20)) th_size <<= 1u;

    g_vgcx.pipe_cache   = (VgcxPipelineEntry *)calloc(g_vgcx.pipe_cap, sizeof(VgcxPipelineEntry));
    g_vgcx.tex_cache    = (VgcxTexCacheEntry *)calloc(g_vgcx.tex_cap,  sizeof(VgcxTexCacheEntry));
    g_vgcx.tex_hash_tab = (int32_t *)malloc((size_t)th_size * sizeof(int32_t));
    g_vgcx.dl_cache     = (VgcxDlCacheEntry  *)calloc(g_vgcx.dl_cap,   sizeof(VgcxDlCacheEntry));
    if (!g_vgcx.pipe_cache || !g_vgcx.tex_cache || !g_vgcx.tex_hash_tab || !g_vgcx.dl_cache) {
        vgcx_render_shutdown();
        return VGCX_ERR_OUT_OF_MEMORY;
    }

    g_vgcx.tex_hash_mask = th_size - 1u;
    g_vgcx.tex_inval_gen = 1u;
    memset(g_vgcx.tex_hash_tab, -1, (size_t)th_size * sizeof(int32_t));
    memset(g_vgcx.spec_vhash_tab, -1, sizeof(g_vgcx.spec_vhash_tab));
    memset(g_vgcx.spec_fhash_tab, -1, sizeof(g_vgcx.spec_fhash_tab));
    memset(g_vgcx.pipe_hash_tab,  -1, sizeof(g_vgcx.pipe_hash_tab));

    return VGCX_OK;
}

void vgcx_tex_cache_invalidate_all(void) {
    g_vgcx.tex_inval_gen++;
    if (g_vgcx.tex_inval_gen == 0u) g_vgcx.tex_inval_gen = 1u;
    if (g_vgcx.tex_hash_tab) {
        memset(g_vgcx.tex_hash_tab, -1, (size_t)(g_vgcx.tex_hash_mask + 1u) * sizeof(int32_t));
    }
    if (!g_vgcx.tex_cache) return;
    for (uint32_t i = 0; i < g_vgcx.tex_cap; ++i) {
        if (g_vgcx.tex_cache[i].in_use && g_vgcx.tex_cache[i].tex) {
            vgxm_texture_destroy(g_vgcx.tex_cache[i].tex);
        }
        g_vgcx.tex_cache[i].in_use = false;
        g_vgcx.tex_cache[i].tex    = NULL;
    }
}

void vgcx_dl_cache_invalidate_all(void) {
    if (!g_vgcx.dl_cache) return;
    for (uint32_t i = 0; i < g_vgcx.dl_cap; ++i) {
        if (g_vgcx.dl_cache[i].in_use) {
            if (g_vgcx.dl_cache[i].vbo) vgxm_buffer_destroy(g_vgcx.dl_cache[i].vbo);
            if (g_vgcx.dl_cache[i].ibo) vgxm_buffer_destroy(g_vgcx.dl_cache[i].ibo);
            g_vgcx.dl_cache[i].in_use = false;
            g_vgcx.dl_cache[i].vbo    = NULL;
            g_vgcx.dl_cache[i].ibo    = NULL;
        }
    }
}

static uint32_t hash_pipe_key(const VgcxPipelineKey *k) {
    uint64_t h = k->vhash ^ (k->fhash * 0x9E3779B97F4A7C15ULL);
    uint64_t meta = ((uint64_t)k->tier) | ((uint64_t)k->blend_mode << 8) |
                    ((uint64_t)k->blend_src << 16) | ((uint64_t)k->blend_dst << 24) |
                    ((uint64_t)k->logic_op << 32) | ((uint64_t)k->color_mask << 40) |
                    ((uint64_t)k->prim_kind << 48) | ((uint64_t)k->idx_u32 << 56);
    h ^= meta * 0xBF58476D1CE4E5B9ULL;
    h ^= h >> 30;
    h *= 0x94D049BB133111EBULL;
    return (uint32_t)(h ^ (h >> 31));
}

static void pipe_hash_rebuild(void) {
    memset(g_vgcx.pipe_hash_tab, -1, sizeof(g_vgcx.pipe_hash_tab));
    for (uint32_t i = 0; i < g_vgcx.pipe_count; ++i) {
        uint32_t slot = hash_pipe_key(&g_vgcx.pipe_cache[i].key) & 1023u;
        for (uint32_t p = 0; p < 1024u; ++p) {
            if (g_vgcx.pipe_hash_tab[slot] < 0) {
                g_vgcx.pipe_hash_tab[slot] = (int16_t)i;
                break;
            }
            slot = (slot + 1u) & 1023u;
        }
    }
}

static void clear_spec_miss_cache(void) {
    /* Compact out negative-cached entries so newly registered lookup/miss/Cg backends are queried */
    uint32_t nv = 0u;
    memset(g_vgcx.spec_vhash_tab, -1, sizeof(g_vgcx.spec_vhash_tab));
    for (uint32_t i = 0; i < g_vgcx.spec_vcount; ++i) {
        if (!g_vgcx.spec_vcache[i].miss_cached && g_vgcx.spec_vcache[i].shader) {
            if (nv != i) g_vgcx.spec_vcache[nv] = g_vgcx.spec_vcache[i];
            uint32_t hslot = (uint32_t)((g_vgcx.spec_vcache[nv].hash ^ (g_vgcx.spec_vcache[nv].hash >> 32)) & 511u);
            while (g_vgcx.spec_vhash_tab[hslot] >= 0) hslot = (hslot + 1u) & 511u;
            g_vgcx.spec_vhash_tab[hslot] = (int16_t)nv;
            nv++;
        }
    }
    if (nv < g_vgcx.spec_vcount) {
        memset(&g_vgcx.spec_vcache[nv], 0, (size_t)(g_vgcx.spec_vcount - nv) * sizeof(VgcxSpecShaderEntry));
    }
    g_vgcx.spec_vcount = nv;

    uint32_t nf = 0u;
    memset(g_vgcx.spec_fhash_tab, -1, sizeof(g_vgcx.spec_fhash_tab));
    for (uint32_t i = 0; i < g_vgcx.spec_fcount; ++i) {
        if (!g_vgcx.spec_fcache[i].miss_cached && g_vgcx.spec_fcache[i].shader) {
            if (nf != i) g_vgcx.spec_fcache[nf] = g_vgcx.spec_fcache[i];
            uint32_t hslot = (uint32_t)((g_vgcx.spec_fcache[nf].hash ^ (g_vgcx.spec_fcache[nf].hash >> 32)) & 511u);
            while (g_vgcx.spec_fhash_tab[hslot] >= 0) hslot = (hslot + 1u) & 511u;
            g_vgcx.spec_fhash_tab[hslot] = (int16_t)nf;
            nf++;
        }
    }
    if (nf < g_vgcx.spec_fcount) {
        memset(&g_vgcx.spec_fcache[nf], 0, (size_t)(g_vgcx.spec_fcount - nf) * sizeof(VgcxSpecShaderEntry));
    }
    g_vgcx.spec_fcount = nf;
}

void vgcx_shadergen_unload_bank(void) {
    if (!g_vgcx.initialized && !g_vgcx.spec_bank) return;
    /* Purge specialized pipelines from pipe_cache first */
    if (g_vgcx.pipe_cache) {
        uint32_t dst = 0u;
        for (uint32_t i = 0; i < g_vgcx.pipe_count; ++i) {
            if (g_vgcx.pipe_cache[i].key.tier == 4u) {
                if (g_vgcx.pipe_cache[i].pipe) vgxm_pipeline_destroy(g_vgcx.pipe_cache[i].pipe);
            } else {
                if (dst != i) g_vgcx.pipe_cache[dst] = g_vgcx.pipe_cache[i];
                dst++;
            }
        }
        g_vgcx.pipe_count = dst;
        pipe_hash_rebuild();
    }
    for (uint32_t i = 0; i < VGCX_SPEC_CACHE_CAP; ++i) {
        if (g_vgcx.spec_vcache[i].shader && g_vgcx.spec_vcache[i].owned) vgxm_shader_destroy(g_vgcx.spec_vcache[i].shader);
        if (g_vgcx.spec_fcache[i].shader && g_vgcx.spec_fcache[i].owned) vgxm_shader_destroy(g_vgcx.spec_fcache[i].shader);
    }
    memset(g_vgcx.spec_vcache, 0, sizeof(g_vgcx.spec_vcache));
    memset(g_vgcx.spec_fcache, 0, sizeof(g_vgcx.spec_fcache));
    memset(g_vgcx.spec_vhash_tab, -1, sizeof(g_vgcx.spec_vhash_tab));
    memset(g_vgcx.spec_fhash_tab, -1, sizeof(g_vgcx.spec_fhash_tab));
    g_vgcx.spec_vcount = 0u;
    g_vgcx.spec_fcount = 0u;
    if (g_vgcx.spec_bank) {
        vgxm_bank_destroy(g_vgcx.spec_bank);
        g_vgcx.spec_bank = NULL;
    }
    g_vgcx.shader_state_dirty = true;
    g_vgcx.pipe_state_dirty   = true;
    g_vgcx.cached_active_prog = NULL;
    g_vgcx.cached_pipe        = NULL;
    g_vgcx.last_bound_pipe    = NULL;
}

VgcxResult vgcx_shadergen_load_bank_file(const char *path) {
    if (!g_vgcx.initialized || !path) return VGCX_ERR_INVALID_ARG;
    VgxmBank *b = vgxm_bank_load_file(path);
    if (!b) return VGCX_ERR_SHADER;
    vgcx_shadergen_unload_bank();
    g_vgcx.spec_bank = b;
    return VGCX_OK;
}

VgcxResult vgcx_shadergen_load_bank_mem(const void *data, size_t bytes) {
    if (!g_vgcx.initialized || !data || bytes == 0u) return VGCX_ERR_INVALID_ARG;
    VgxmBank *b = vgxm_bank_load_mem(data, bytes);
    if (!b) return VGCX_ERR_SHADER;
    vgcx_shadergen_unload_bank();
    g_vgcx.spec_bank = b;
    return VGCX_OK;
}

void vgcx_shadergen_enable_miss_dump(const char *dump_dir) {
    if (!dump_dir || !dump_dir[0]) {
        g_vgcx.miss_dump_dir[0] = '\0';
        return;
    }
    snprintf(g_vgcx.miss_dump_dir, sizeof(g_vgcx.miss_dump_dir), "%s", dump_dir);
    g_vgcx.dumped_count = 0u;
    clear_spec_miss_cache();
    g_vgcx.shader_state_dirty = true;
    g_vgcx.pipe_state_dirty   = true;
}

void vgcx_shadergen_enable_runtime_cg(const char *cache_dir) {
    if (!cache_dir || !cache_dir[0]) {
        g_vgcx.runtime_cg_dir[0] = '\0';
        return;
    }
    snprintf(g_vgcx.runtime_cg_dir, sizeof(g_vgcx.runtime_cg_dir), "%s", cache_dir);
    clear_spec_miss_cache();
    g_vgcx.shader_state_dirty = true;
    g_vgcx.pipe_state_dirty   = true;
}

void vgcx_shadergen_set_miss_callback(VgcxShaderMissFn fn, void *user) {
    g_vgcx.spec_miss_cb   = fn;
    g_vgcx.spec_miss_user = user;
    clear_spec_miss_cache();
    g_vgcx.shader_state_dirty = true;
    g_vgcx.pipe_state_dirty   = true;
}

void vgcx_shadergen_set_lookup_callback(VgcxShaderLookupFn fn, void *user) {
    g_vgcx.spec_lookup_cb   = fn;
    g_vgcx.spec_lookup_user = user;
    clear_spec_miss_cache();
    g_vgcx.shader_state_dirty = true;
    g_vgcx.pipe_state_dirty   = true;
}

void vgcx_render_shutdown(void) {
    vgcx_shadergen_unload_bank();
    vgcx_tex_cache_invalidate_all();
    vgcx_dl_cache_invalidate_all();

    if (g_vgcx.pipe_cache) {
        for (uint32_t i = 0; i < g_vgcx.pipe_count; ++i) {
            if (g_vgcx.pipe_cache[i].pipe) vgxm_pipeline_destroy(g_vgcx.pipe_cache[i].pipe);
        }
    }
    free(g_vgcx.pipe_cache);   g_vgcx.pipe_cache   = NULL; g_vgcx.pipe_count = 0u;
    free(g_vgcx.tex_cache);    g_vgcx.tex_cache    = NULL;
    free(g_vgcx.tex_hash_tab); g_vgcx.tex_hash_tab = NULL; g_vgcx.tex_hash_mask = 0u;
    free(g_vgcx.tex_scratch);  g_vgcx.tex_scratch  = NULL; g_vgcx.tex_scratch_cap = 0u;
    free(g_vgcx.dl_cache);     g_vgcx.dl_cache     = NULL;

    if (g_vgcx.white_tex) { vgxm_texture_destroy(g_vgcx.white_tex); g_vgcx.white_tex = NULL; }

    for (uint32_t i = 0; i < 4u; ++i) {
        if (g_vgcx.progs[i].vshader) { vgxm_shader_destroy(g_vgcx.progs[i].vshader); g_vgcx.progs[i].vshader = NULL; }
        if (g_vgcx.progs[i].fshader) { vgxm_shader_destroy(g_vgcx.progs[i].fshader); g_vgcx.progs[i].fshader = NULL; }
    }
    if (g_vgcx.shader_bank) { vgxm_bank_destroy(g_vgcx.shader_bank); g_vgcx.shader_bank = NULL; }
}

/* =========================================================================
 * GX -> VitaGXM Enum Translations & Pipeline Cache
 * ========================================================================= */

static SceGxmBlendFactor to_gxm_blend_factor(VgcxBlendFactor f, bool is_src) {
    switch (f) {
    case VGCX_BL_ZERO:        return SCE_GXM_BLEND_FACTOR_ZERO;
    case VGCX_BL_ONE:         return SCE_GXM_BLEND_FACTOR_ONE;
    case VGCX_BL_SRCCLR:      return is_src ? SCE_GXM_BLEND_FACTOR_DST_COLOR     : SCE_GXM_BLEND_FACTOR_SRC_COLOR;
    case VGCX_BL_INVSRCCLR:   return is_src ? SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_COLOR : SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case VGCX_BL_SRCALPHA:    return SCE_GXM_BLEND_FACTOR_SRC_ALPHA;
    case VGCX_BL_INVSRCALPHA: return SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case VGCX_BL_DSTALPHA:    return SCE_GXM_BLEND_FACTOR_DST_ALPHA;
    case VGCX_BL_INVDSTALPHA: return SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    default:                 return SCE_GXM_BLEND_FACTOR_ONE;
    }
}

static VgxmDepthFunc to_vgxm_depth_func(VgcxCompare cmp) {
    switch (cmp) {
    case VGCX_NEVER:   return VGXM_DEPTH_NEVER;
    case VGCX_LESS:    return VGXM_DEPTH_LESS;
    case VGCX_EQUAL:   return VGXM_DEPTH_EQUAL;
    case VGCX_LEQUAL:  return VGXM_DEPTH_LEQUAL;
    case VGCX_GREATER: return VGXM_DEPTH_GREATER;
    case VGCX_NEQUAL:  return VGXM_DEPTH_NOTEQUAL;
    case VGCX_GEQUAL:  return VGXM_DEPTH_GEQUAL;
    case VGCX_ALWAYS:
    default:          return VGXM_DEPTH_ALWAYS;
    }
}

static VgxmCullMode to_vgxm_cull(VgcxCullMode c) {
    switch (c) {
    case VGCX_CULL_FRONT: return VGXM_CULL_CW;
    case VGCX_CULL_BACK:  return VGXM_CULL_CCW;
    case VGCX_CULL_NONE:
    default:             return VGXM_CULL_NONE;
    }
}

static VgxmWrap to_vgxm_wrap(VgcxTexWrapMode w) {
    switch (w) {
    case VGCX_REPEAT: return VGXM_WRAP_REPEAT;
    case VGCX_MIRROR: return VGXM_WRAP_MIRROR;
    case VGCX_CLAMP:
    default:         return VGXM_WRAP_CLAMP;
    }
}

static VgxmFilter to_vgxm_filter(VgcxTexFilter f) {
    switch (f) {
    case VGCX_NEAR:
    case VGCX_NEAR_MIP_NEAR:
    case VGCX_NEAR_MIP_LIN:
        return VGXM_FILTER_NEAREST;
    default:
        return VGXM_FILTER_LINEAR;
    }
}

static VgxmPipeline *get_or_create_pipeline(const VgcxPipelineKey *key,
                                            const VgcxShaderProgram *prog_override) {
    uint32_t hslot = hash_pipe_key(key) & 1023u;
    for (uint32_t probe = 0; probe < 1024u; ++probe) {
        int16_t idx = g_vgcx.pipe_hash_tab[hslot];
        if (idx < 0) break;
        if (memcmp(&g_vgcx.pipe_cache[idx].key, key, sizeof(*key)) == 0) {
            return g_vgcx.pipe_cache[idx].pipe;
        }
        hslot = (hslot + 1u) & 1023u;
    }

    const VgcxShaderProgram *prog = prog_override ? prog_override
                                                 : &g_vgcx.progs[key->tier < 4u ? key->tier : 0u];
    VgxmPipelineDesc pd;
    vgxm_pipeline_desc_defaults(&pd);
    pd.vertex_shader   = prog->vshader;
    pd.fragment_shader = prog->fshader;

    pd.attribs[0] = (VgxmVertexAttrib){ "a_pos",  0u, (uint16_t)offsetof(VgcxGpuVertex, pos),  SCE_GXM_ATTRIBUTE_FORMAT_F32, 3u };
    pd.attribs[1] = (VgxmVertexAttrib){ "a_nrm",  0u, (uint16_t)offsetof(VgcxGpuVertex, nrm),  SCE_GXM_ATTRIBUTE_FORMAT_F32, 3u };
    pd.attribs[2] = (VgxmVertexAttrib){ "a_col0", 0u, (uint16_t)offsetof(VgcxGpuVertex, col0), SCE_GXM_ATTRIBUTE_FORMAT_U8N, 4u };
    pd.attribs[3] = (VgxmVertexAttrib){ "a_col1", 0u, (uint16_t)offsetof(VgcxGpuVertex, col1), SCE_GXM_ATTRIBUTE_FORMAT_U8N, 4u };
    pd.attribs[4] = (VgxmVertexAttrib){ "a_uv01", 0u, (uint16_t)offsetof(VgcxGpuVertex, uv01), SCE_GXM_ATTRIBUTE_FORMAT_F32, 4u };
    pd.attribs[5] = (VgxmVertexAttrib){ "a_uv23", 0u, (uint16_t)offsetof(VgcxGpuVertex, uv23), SCE_GXM_ATTRIBUTE_FORMAT_F32, 4u };
    pd.attrib_count = 6u;
    pd.streams[0]   = (VgxmVertexStream){
        (uint16_t)sizeof(VgcxGpuVertex),
        key->idx_u32 ? SCE_GXM_INDEX_SOURCE_INDEX_32BIT : SCE_GXM_INDEX_SOURCE_INDEX_16BIT
    };
    pd.stream_count = 1u;

    pd.color_mask          = key->color_mask;
    pd.color_write_disable = (key->color_mask == VGXM_COLOR_MASK_NONE);
    pd.polygon_mode        = (key->prim_kind == 2u) ? VGXM_POLY_POINT : VGXM_POLY_FILL;

    if (key->blend_mode == VGCX_BM_BLEND) {
        pd.blend = VGXM_BLEND_CUSTOM;
        SceGxmBlendFactor sf = to_gxm_blend_factor((VgcxBlendFactor)key->blend_src, true);
        SceGxmBlendFactor df = to_gxm_blend_factor((VgcxBlendFactor)key->blend_dst, false);
        pd.custom_blend = vgxm_make_blend_info(SCE_GXM_BLEND_FUNC_ADD, sf, df,
                                               SCE_GXM_BLEND_FUNC_ADD, sf, df,
                                               key->color_mask);
    } else if (key->blend_mode == VGCX_BM_SUBTRACT) {
        pd.blend = VGXM_BLEND_CUSTOM;
        pd.custom_blend = vgxm_make_blend_info(SCE_GXM_BLEND_FUNC_REVERSE_SUBTRACT,
                                               SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_ONE,
                                               SCE_GXM_BLEND_FUNC_REVERSE_SUBTRACT,
                                               SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_ONE,
                                               key->color_mask);
    } else if (key->blend_mode == VGCX_BM_LOGIC) {
        pd.blend = VGXM_BLEND_CUSTOM;
        if (key->logic_op == VGCX_LO_CLEAR) {
            pd.custom_blend = vgxm_make_blend_info(SCE_GXM_BLEND_FUNC_ADD,
                                                   SCE_GXM_BLEND_FACTOR_ZERO, SCE_GXM_BLEND_FACTOR_ZERO,
                                                   SCE_GXM_BLEND_FUNC_ADD,
                                                   SCE_GXM_BLEND_FACTOR_ZERO, SCE_GXM_BLEND_FACTOR_ZERO,
                                                   key->color_mask);
        } else if (key->logic_op == VGCX_LO_NOOP) {
            pd.custom_blend = vgxm_make_blend_info(SCE_GXM_BLEND_FUNC_ADD,
                                                   SCE_GXM_BLEND_FACTOR_ZERO, SCE_GXM_BLEND_FACTOR_ONE,
                                                   SCE_GXM_BLEND_FUNC_ADD,
                                                   SCE_GXM_BLEND_FACTOR_ZERO, SCE_GXM_BLEND_FACTOR_ONE,
                                                   key->color_mask);
        } else {
            pd.blend = VGXM_BLEND_NONE;
        }
    } else {
        pd.blend = VGXM_BLEND_NONE;
    }

    VgxmPipeline *pipe = vgxm_pipeline_create(&pd);
    if (!pipe) return NULL;

    if (g_vgcx.pipe_count < g_vgcx.pipe_cap) {
        uint32_t new_idx = g_vgcx.pipe_count;
        g_vgcx.pipe_cache[new_idx].key  = *key;
        g_vgcx.pipe_cache[new_idx].pipe = pipe;
        g_vgcx.pipe_count++;
        g_vgcx.stats.pipeline_cache_size = g_vgcx.pipe_count;
        g_vgcx.pipe_hash_tab[hslot] = (int16_t)new_idx;
    } else if (g_vgcx.pipe_cap > 0u) {
        /* Evict round-robin instead of leaking patched USSE programs when cache is full */
        uint32_t slot = g_vgcx.pipe_evict_cursor % g_vgcx.pipe_cap;
        g_vgcx.pipe_evict_cursor = (slot + 1u) % g_vgcx.pipe_cap;
        if (g_vgcx.pipe_cache[slot].pipe) {
            if (g_vgcx.cached_pipe == g_vgcx.pipe_cache[slot].pipe)     g_vgcx.cached_pipe = NULL;
            if (g_vgcx.last_bound_pipe == g_vgcx.pipe_cache[slot].pipe) g_vgcx.last_bound_pipe = NULL;
            vgxm_pipeline_destroy(g_vgcx.pipe_cache[slot].pipe);
        }
        g_vgcx.pipe_cache[slot].key  = *key;
        g_vgcx.pipe_cache[slot].pipe = pipe;
        pipe_hash_rebuild();
    }
    return pipe;
}

/* =========================================================================
 * LRU Texture Cache (CMPR->DXT1, Native P4/P8 Palettes, All 11 GC Formats)
 * ========================================================================= */

static uint32_t hash_tex_key(const void *data, uint16_t w, uint16_t h, VgcxTexFmt fmt, uint64_t thash) {
    uint64_t k = (uint64_t)(uintptr_t)data * 0x9E3779B97F4A7C15ULL;
    k ^= (((uint64_t)w) | ((uint64_t)h << 16) | ((uint64_t)fmt << 32)) * 0xBF58476D1CE4E5B9ULL;
    k ^= thash * 0x94D049BB133111EBULL;
    k ^= k >> 31;
    return (uint32_t)k;
}

static void tex_hash_rebuild(void) {
    if (!g_vgcx.tex_hash_tab) return;
    uint32_t mask = g_vgcx.tex_hash_mask;
    memset(g_vgcx.tex_hash_tab, -1, (size_t)(mask + 1u) * sizeof(int32_t));
    for (uint32_t i = 0; i < g_vgcx.tex_cap; ++i) {
        const VgcxTexCacheEntry *e = &g_vgcx.tex_cache[i];
        if (!e->in_use) continue;
        uint32_t slot = hash_tex_key(e->data, e->width, e->height, e->format, e->tlut_hash) & mask;
        for (uint32_t p = 0; p <= mask; ++p) {
            if (g_vgcx.tex_hash_tab[slot] < 0) {
                g_vgcx.tex_hash_tab[slot] = (int32_t)i;
                break;
            }
            slot = (slot + 1u) & mask;
        }
    }
}

static uint8_t *ensure_tex_scratch(size_t needed) {
    if (needed <= g_vgcx.tex_scratch_cap && g_vgcx.tex_scratch) return g_vgcx.tex_scratch;
    size_t cap = g_vgcx.tex_scratch_cap ? g_vgcx.tex_scratch_cap : 65536u;
    while (cap < needed) cap *= 2u;
    uint8_t *nb = (uint8_t *)realloc(g_vgcx.tex_scratch, cap);
    if (!nb) return NULL;
    g_vgcx.tex_scratch     = nb;
    g_vgcx.tex_scratch_cap = cap;
    return nb;
}

const VgxmTexture *vgcx_resolve_bound_texture(uint32_t map_idx) {
    if (map_idx >= VGCX_MAX_TEX_MAPS || !g_vgcx.bound_tex[map_idx].valid) {
        return g_vgcx.white_tex;
    }
    const VgcxTexObj *obj = &g_vgcx.bound_tex[map_idx].obj;

    /* 1. Explicit external VitaGXM texture */
    if (obj->external_id > 0u && obj->external_id <= VGCX_MAX_EXTERNAL_TEX &&
        g_vgcx.external_tex[obj->external_id - 1u]) {
        return g_vgcx.external_tex[obj->external_id - 1u];
    }

    /* 2. EFB subtarget capture keyed by RAM destination pointer */
    if (obj->data) {
        for (uint32_t i = 0; i < VGCX_MAX_SUBTARGETS; ++i) {
            if (g_vgcx.subtargets[i].in_use && g_vgcx.subtargets[i].dest_key == obj->data) {
                const VgxmTexture *t = vgxm_target_texture(g_vgcx.subtargets[i].target);
                if (t) return t;
            }
        }
    }

    if (!obj->data || obj->width == 0u || obj->height == 0u) {
        return g_vgcx.white_tex;
    }

    size_t raw_bytes = vgcx_tex_level_size(obj->format, obj->width, obj->height);
    if (raw_bytes == 0u) return g_vgcx.white_tex;

    uint64_t thash = 0u;
    const VgcxTlutSlot *tlut = NULL;
    if (vgcx_tex_format_is_paletted(obj->format) && obj->tlut_name < VGCX_MAX_TLUTS) {
        tlut  = &g_vgcx.tluts[obj->tlut_name];
        thash = tlut->valid ? tlut->hash : 0u;
    }

    /* O(1) open-addressing cache lookup (avoids per-draw linear scan and full 10 KiB content re-hash
     * when texture cache generation has not been invalidated). */
    const uint32_t mask = g_vgcx.tex_hash_mask;
    uint32_t hslot = hash_tex_key(obj->data, obj->width, obj->height, obj->format, thash) & mask;
    int32_t matched_idx = -1;
    uint64_t chash = 0u;
    bool chash_valid = false;
    for (uint32_t p = 0; p <= mask; ++p) {
        int32_t idx = g_vgcx.tex_hash_tab[hslot];
        if (idx < 0) break;
        VgcxTexCacheEntry *e = &g_vgcx.tex_cache[idx];
        if (e->in_use &&
            e->data == obj->data &&
            e->width == obj->width &&
            e->height == obj->height &&
            e->format == obj->format &&
            e->tlut_hash == thash) {
            if (e->inval_gen == g_vgcx.tex_inval_gen) {
                matched_idx = idx;
                break;
            }
            if (!chash_valid) {
                chash = vgcx_tex_hash_bytes(obj->data, raw_bytes);
                chash_valid = true;
            }
            if (e->content_hash == chash) {
                e->inval_gen = g_vgcx.tex_inval_gen;
                matched_idx = idx;
                break;
            }
        }
        hslot = (hslot + 1u) & mask;
    }

    if (matched_idx >= 0) {
        VgcxTexCacheEntry *e = &g_vgcx.tex_cache[matched_idx];
        e->last_used_frame = g_vgcx.frame_counter;
        vgxm_texture_set_sampler(e->tex,
                                 to_vgxm_filter(obj->min_filt),
                                 to_vgxm_filter(obj->mag_filt),
                                 to_vgxm_wrap(obj->wrap_s),
                                 to_vgxm_wrap(obj->wrap_t));
        g_vgcx.stats.tex_cache_hits++;
        return e->tex;
    }

    if (!chash_valid) {
        chash = vgcx_tex_hash_bytes(obj->data, raw_bytes);
    }

    /* Select an empty or LRU eviction slot only on cache miss */
    uint32_t evict_idx = 0u;
    uint64_t oldest_frame = UINT64_MAX;
    for (uint32_t i = 0; i < g_vgcx.tex_cap; ++i) {
        VgcxTexCacheEntry *e = &g_vgcx.tex_cache[i];
        if (!e->in_use) {
            evict_idx = i;
            break;
        }
        if (e->last_used_frame < oldest_frame) {
            oldest_frame = e->last_used_frame;
            evict_idx = i;
        }
    }

    g_vgcx.stats.tex_cache_misses++;

    VgxmTextureDesc td;
    memset(&td, 0, sizeof(td));
    td.width      = obj->width;
    td.height     = obj->height;
    td.mip_levels = 1u;
    td.domain     = VGXM_MEM_CDRAM;
    td.min_filter = to_vgxm_filter(obj->min_filt);
    td.mag_filter = to_vgxm_filter(obj->mag_filt);
    td.wrap_u     = to_vgxm_wrap(obj->wrap_s);
    td.wrap_v     = to_vgxm_wrap(obj->wrap_t);

    VgxmTexture *gpu_tex = NULL;
    const bool is_pot = (obj->width >= 8u && obj->height >= 8u &&
                         (obj->width & (obj->width - 1u)) == 0u &&
                         (obj->height & (obj->height - 1u)) == 0u);

    /* Fast path: Direct GC CMPR -> SGX543 DXT1 (8x CDRAM savings, power-of-two multiples of 4) */
    if (obj->format == VGCX_TF_CMPR && g_vgcx.desc.direct_cmpr_dxt1 &&
        (obj->width & 3u) == 0u && (obj->height & 3u) == 0u) {
        size_t dxt_bytes = ((size_t)(obj->width / 4u) * (size_t)(obj->height / 4u)) * 8u;
        uint8_t *dxt_buf = ensure_tex_scratch(dxt_bytes);
        if (dxt_buf) {
            if (vgcx_tex_cmpr_to_dxt1(obj->data, obj->width, obj->height, dxt_buf) == VGCX_OK) {
                td.format        = VGXM_TEX_DXT1;
                td.swizzled      = is_pot;
                td.initial_data  = dxt_buf;
                td.initial_bytes = dxt_bytes;
                gpu_tex = vgxm_texture_create(&td);
                if (!gpu_tex) {
                    td.domain = VGXM_MEM_LPDDR;
                    gpu_tex = vgxm_texture_create(&td);
                    td.domain = VGXM_MEM_CDRAM;
                }
            }
        }
    }

    /* Fast path 2: Native SGX543 hardware paletted textures (C4 -> P4 8x savings, C8 -> P8 4x savings) */
    if (!gpu_tex && (obj->format == VGCX_TF_C4 || obj->format == VGCX_TF_C8) &&
        tlut && tlut->valid && tlut->num_entries > 0u) {
        const bool is_c4 = (obj->format == VGCX_TF_C4);
        const uint32_t pal_size = is_c4 ? 16u : 256u;
        uint32_t pal[256];
        for (uint32_t i = 0; i < pal_size; ++i) {
            uint32_t src_idx = (i < tlut->num_entries) ? i : (i % tlut->num_entries);
            pal[i] = tlut->rgba[src_idx];
        }
        size_t idx_bytes = is_c4
            ? (((size_t)obj->width + 1u) / 2u) * (size_t)obj->height
            : (size_t)obj->width * (size_t)obj->height;
        uint8_t *idx_buf = ensure_tex_scratch(idx_bytes);
        if (idx_buf) {
            VgcxResult ur = is_c4
                ? vgcx_tex_untile_c4_p4(obj->data, obj->width, obj->height, idx_buf)
                : vgcx_tex_untile_c8_p8(obj->data, obj->width, obj->height, idx_buf);
            if (ur == VGCX_OK) {
                td.format        = is_c4 ? VGXM_TEX_P4_RGBA : VGXM_TEX_P8_RGBA;
                td.swizzled      = true;
                td.palette_rgba  = pal;
                td.initial_data  = idx_buf;
                td.initial_bytes = idx_bytes;
                gpu_tex = vgxm_texture_create(&td);
                if (!gpu_tex) {
                    td.domain = VGXM_MEM_LPDDR;
                    gpu_tex = vgxm_texture_create(&td);
                    td.domain = VGXM_MEM_CDRAM;
                }
                td.palette_rgba = NULL;
            }
        }
    }

    /* Fast path 3: Native compact formats (RGB565 -> 2x, IA8/IA4 -> L8A8 2x, I8/I4 -> U8_RRRR 4x CDRAM savings) */
    if (!gpu_tex && obj->format == VGCX_TF_RGB565) {
        size_t sz = (size_t)obj->width * (size_t)obj->height * 2u;
        uint8_t *buf = ensure_tex_scratch(sz);
        if (buf && vgcx_tex_untile_rgb565(obj->data, obj->width, obj->height, (uint16_t *)buf) == VGCX_OK) {
            td.format        = VGXM_TEX_RGB565;
            td.swizzled      = g_vgcx.desc.swizzle_textures && is_pot;
            td.initial_data  = buf;
            td.initial_bytes = sz;
            gpu_tex = vgxm_texture_create(&td);
            if (!gpu_tex) {
                td.domain = VGXM_MEM_LPDDR;
                gpu_tex = vgxm_texture_create(&td);
                td.domain = VGXM_MEM_CDRAM;
            }
        }
    }

    if (!gpu_tex && (obj->format == VGCX_TF_IA8 || obj->format == VGCX_CTF_RA8 ||
                     obj->format == VGCX_TF_IA4 || obj->format == VGCX_CTF_RA4)) {
        size_t sz = (size_t)obj->width * (size_t)obj->height * 2u;
        uint8_t *buf = ensure_tex_scratch(sz);
        bool is_ia8 = (obj->format == VGCX_TF_IA8 || obj->format == VGCX_CTF_RA8);
        if (buf && (is_ia8 ? vgcx_tex_untile_ia8_l8a8(obj->data, obj->width, obj->height, buf)
                           : vgcx_tex_untile_ia4_l8a8(obj->data, obj->width, obj->height, buf)) == VGCX_OK) {
            td.format        = VGXM_TEX_L8A8;
            td.swizzled      = g_vgcx.desc.swizzle_textures && is_pot;
            td.initial_data  = buf;
            td.initial_bytes = sz;
            gpu_tex = vgxm_texture_create(&td);
            if (!gpu_tex) {
                td.domain = VGXM_MEM_LPDDR;
                gpu_tex = vgxm_texture_create(&td);
                td.domain = VGXM_MEM_CDRAM;
            }
        }
    }

    if (!gpu_tex && (obj->format == VGCX_TF_I8 || obj->format == VGCX_TF_I4 || obj->format == VGCX_TF_Z8)) {
        size_t sz = (size_t)obj->width * (size_t)obj->height;
        uint8_t *buf = ensure_tex_scratch(sz);
        bool is_i4 = (obj->format == VGCX_TF_I4);
        if (buf && (is_i4 ? vgcx_tex_untile_i4_u8(obj->data, obj->width, obj->height, buf)
                          : vgcx_tex_untile_i8_u8(obj->data, obj->width, obj->height, buf)) == VGCX_OK) {
            td.format        = VGXM_TEX_U8;
            td.swizzled      = g_vgcx.desc.swizzle_textures && is_pot;
            td.initial_data  = buf;
            td.initial_bytes = sz;
            gpu_tex = vgxm_texture_create(&td);
            if (!gpu_tex) {
                td.domain = VGXM_MEM_LPDDR;
                gpu_tex = vgxm_texture_create(&td);
                td.domain = VGXM_MEM_CDRAM;
            }
            if (gpu_tex) {
                /* Set exact GC hardware channel swizzle: I4/I8 -> (I,I,I,I), Z8 -> (Z,Z,Z,1) */
                SceGxmTexture *raw = (SceGxmTexture *)vgxm_texture_raw(gpu_tex);
                if (raw) {
                    sceGxmTextureSetFormat(raw, (obj->format == VGCX_TF_Z8)
                                           ? SCE_GXM_TEXTURE_FORMAT_U8_1RRR
                                           : SCE_GXM_TEXTURE_FORMAT_U8_RRRR);
                }
            }
        }
    }

    /* Universal path: decode GC tiled format to linear RGBA8, then optionally Morton-swizzle */
    if (!gpu_tex) {
        size_t rgba_bytes = (size_t)obj->width * (size_t)obj->height * 4u;
        uint8_t *rgba_buf = ensure_tex_scratch(rgba_bytes);
        if (!rgba_buf) return g_vgcx.white_tex;

        uint32_t *big_tlut = NULL;
        const uint32_t *tlut_ptr = NULL;
        uint32_t tlut_cnt = 0u;
        if (tlut && tlut->valid) {
            if (tlut->num_entries <= 256u) {
                tlut_ptr = tlut->rgba;
                tlut_cnt = tlut->num_entries;
            } else {
                big_tlut = (uint32_t *)malloc((size_t)tlut->num_entries * sizeof(uint32_t));
                if (big_tlut) {
                    vgcx_tex_decode_tlut_rgba8(tlut->data, tlut->format, tlut->num_entries, big_tlut);
                    tlut_ptr = big_tlut;
                    tlut_cnt = tlut->num_entries;
                }
            }
        }

        if (vgcx_tex_decode_rgba8(obj->data, obj->format, obj->width, obj->height,
                                 tlut_ptr, tlut_cnt, rgba_buf) == VGCX_OK) {
            td.format        = VGXM_TEX_RGBA8;
            td.swizzled      = g_vgcx.desc.swizzle_textures && is_pot;
            td.initial_data  = rgba_buf;
            td.initial_bytes = rgba_bytes;
            gpu_tex = vgxm_texture_create(&td);
            if (!gpu_tex) {
                /* Fallback to LPDDR if CDRAM is full */
                td.domain = VGXM_MEM_LPDDR;
                gpu_tex = vgxm_texture_create(&td);
            }
        }
        free(big_tlut);
    }

    if (!gpu_tex) return g_vgcx.white_tex;

    VgcxTexCacheEntry *slot = &g_vgcx.tex_cache[evict_idx];
    bool evicted = slot->in_use;
    if (evicted && slot->tex) {
        vgxm_texture_destroy(slot->tex);
    }
    slot->data            = obj->data;
    slot->width           = obj->width;
    slot->height          = obj->height;
    slot->format          = obj->format;
    slot->content_hash    = chash;
    slot->tlut_hash       = thash;
    slot->last_used_frame = g_vgcx.frame_counter;
    slot->inval_gen       = g_vgcx.tex_inval_gen;
    slot->tex             = gpu_tex;
    slot->in_use          = true;
    if (evicted) {
        tex_hash_rebuild();
    } else {
        g_vgcx.tex_hash_tab[hslot] = (int32_t)evict_idx;
    }
    return gpu_tex;
}

/* =========================================================================
 * TEV KColor Resolution & Uniform Upload
 * ========================================================================= */

static void resolve_kcolor(VgcxTevKColorSel kcsel, VgcxTevKAlphaSel kasel, float out[4]) {
    if (kcsel <= VGCX_TEV_KCSEL_1_8) {
        float c = (float)(8u - (uint32_t)kcsel) * 0.125f;
        out[0] = out[1] = out[2] = c;
    } else if (kcsel >= VGCX_TEV_KCSEL_K0 && kcsel <= VGCX_TEV_KCSEL_K3) {
        const float *k = g_vgcx.tev_kcolor[kcsel - VGCX_TEV_KCSEL_K0];
        out[0] = k[0]; out[1] = k[1]; out[2] = k[2];
    } else if (kcsel >= VGCX_TEV_KCSEL_K0_R && kcsel <= VGCX_TEV_KCSEL_K3_A) {
        uint32_t idx = (uint32_t)(kcsel - VGCX_TEV_KCSEL_K0_R);
        uint32_t ch  = idx >> 2;
        uint32_t kid = idx & 3u;
        float v = g_vgcx.tev_kcolor[kid][ch];
        out[0] = out[1] = out[2] = v;
    } else {
        out[0] = out[1] = out[2] = 1.0f;
    }

    if (kasel <= VGCX_TEV_KASEL_1_8) {
        out[3] = (float)(8u - (uint32_t)kasel) * 0.125f;
    } else if (kasel >= VGCX_TEV_KASEL_K0_R && kasel <= VGCX_TEV_KASEL_K3_A) {
        uint32_t idx = (uint32_t)(kasel - VGCX_TEV_KASEL_K0_R);
        uint32_t ch  = idx >> 2;
        uint32_t kid = idx & 3u;
        out[3] = g_vgcx.tev_kcolor[kid][ch];
    } else {
        out[3] = 1.0f;
    }
}

static float tev_bias_float(VgcxTevBias b) {
    if (b == VGCX_TB_ADDHALF) return  0.5f;
    if (b == VGCX_TB_SUBHALF) return -0.5f;
    return 0.0f;
}

static float tev_scale_float(VgcxTevScale s) {
    switch (s) {
    case VGCX_CS_SCALE_2:  return 2.0f;
    case VGCX_CS_SCALE_4:  return 4.0f;
    case VGCX_CS_DIVIDE_2: return 0.5f;
    default:              return 1.0f;
    }
}

static float tev_op_float(VgcxTevOp op) {
    if (op == VGCX_TEV_SUB) return -1.0f;
    if (op >= VGCX_TEV_COMP_R8_GT) return (float)op;
    return 1.0f;
}

static bool has_non_identity_swap_tables(uint8_t num_stages) {
    for (uint8_t s = 0; s < num_stages; ++s) {
        const uint8_t *rs = g_vgcx.swap_table[g_vgcx.tev[s].ras_swap & 3u];
        const uint8_t *ts = g_vgcx.swap_table[g_vgcx.tev[s].tex_swap & 3u];
        if (rs[0] != 0 || rs[1] != 1 || rs[2] != 2 || rs[3] != 3 ||
            ts[0] != 0 || ts[1] != 1 || ts[2] != 2 || ts[3] != 3) {
            return true;
        }
        if (g_vgcx.tev[s].c_op >= VGCX_TEV_COMP_R8_GT || g_vgcx.tev[s].a_op >= VGCX_TEV_COMP_R8_GT) {
            return true;
        }
    }
    return false;
}

static float fog_mode_code(VgcxFogType ft, float *out_is_ortho) {
    *out_is_ortho = (ft >= VGCX_FOG_ORTHO_LIN) ? 1.0f : 0.0f;
    switch (ft) {
    case VGCX_FOG_PERSP_LIN:     case VGCX_FOG_ORTHO_LIN:     return 1.0f;
    case VGCX_FOG_PERSP_EXP:     case VGCX_FOG_ORTHO_EXP:     return 2.0f;
    case VGCX_FOG_PERSP_EXP2:    case VGCX_FOG_ORTHO_EXP2:    return 3.0f;
    case VGCX_FOG_PERSP_REVEXP:  case VGCX_FOG_ORTHO_REVEXP:  return 4.0f;
    case VGCX_FOG_PERSP_REVEXP2: case VGCX_FOG_ORTHO_REVEXP2: return 5.0f;
    default: return 0.0f;
    }
}

static inline void write_u_f32(void *buf, VgxmUniform u, const float *vals, uint32_t count) {
    uint32_t n = (u.float_count > 0u && count > u.float_count) ? u.float_count : count;
    if (u.is_f32) {
        memcpy((float *)buf + u.resource_index, vals, (size_t)n * sizeof(float));
    } else {
        vgxm_uniform_write_fast(buf, u, vals, n);
    }
}

static void upload_uniforms(VgxmDeferredCtx *dctx, VgxmPipeline *pipe,
                            const VgcxShaderProgram *prog, uint8_t tier_idx,
                            bool cpu_transformed, uint8_t active_mtx) {
    bool is_spec = (tier_idx == 4u);
    uint8_t cap_tier = is_spec ? 2u : tier_idx;
    uint32_t max_lights = (cap_tier == 0u || cap_tier == 3u) ? 2u : (cap_tier == 1u ? 4u : 8u);
    uint32_t max_tgens  = (cap_tier == 0u || cap_tier == 3u) ? 2u : 4u;
    uint32_t max_stages = (cap_tier == 0u) ? 2u : (cap_tier == 1u ? 4u : 8u);
    uint32_t max_chans  = (cap_tier == 0u || cap_tier == 3u) ? 1u : 2u;

    static const float kId34[12] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f
    };

    /* ---- Vertex Uniforms ---- */
    void *vbuf = dctx ? vgxm_dctx_reserve_vertex_uniforms(dctx) : vgxm_reserve_vertex_uniforms();
    if (vbuf) {
        uint8_t ms = (active_mtx < VGCX_MAX_POS_MTX) ? active_mtx : g_vgcx.cur_mtx;
        if (prog->u_mvp.param) {
            if (cpu_transformed) {
                write_u_f32(vbuf, prog->u_mvp, &g_vgcx.proj_gxm[0][0], 16u);
            } else {
                if (g_vgcx.mvp_proj_gen[ms] != g_vgcx.proj_gen ||
                    g_vgcx.mvp_pos_gen[ms]  != g_vgcx.pos_mtx_gen[ms]) {
                    float *mvp = g_vgcx.cached_mvp[ms];
                    const float (*P)[4] = g_vgcx.proj_gxm;
                    const float (*M)[4] = g_vgcx.pos_mtx[ms];
#if defined(__ARM_NEON)
                    float32x4_t m0 = vld1q_f32(M[0]);
                    float32x4_t m1 = vld1q_f32(M[1]);
                    float32x4_t m2 = vld1q_f32(M[2]);
                    for (int r = 0; r < 4; ++r) {
                        float32x4_t acc = vmulq_n_f32(m0, P[r][0]);
                        acc = vmlaq_n_f32(acc, m1, P[r][1]);
                        acc = vmlaq_n_f32(acc, m2, P[r][2]);
                        vst1q_f32(&mvp[r * 4], acc);
                        mvp[r * 4 + 3] += P[r][3];
                    }
#else
                    for (int r = 0; r < 4; ++r) {
                        mvp[r * 4 + 0] = P[r][0] * M[0][0] + P[r][1] * M[1][0] + P[r][2] * M[2][0];
                        mvp[r * 4 + 1] = P[r][0] * M[0][1] + P[r][1] * M[1][1] + P[r][2] * M[2][1];
                        mvp[r * 4 + 2] = P[r][0] * M[0][2] + P[r][1] * M[1][2] + P[r][2] * M[2][2];
                        mvp[r * 4 + 3] = P[r][0] * M[0][3] + P[r][1] * M[1][3] + P[r][2] * M[2][3] + P[r][3];
                    }
#endif
                    g_vgcx.mvp_proj_gen[ms] = g_vgcx.proj_gen;
                    g_vgcx.mvp_pos_gen[ms]  = g_vgcx.pos_mtx_gen[ms];
                }
                write_u_f32(vbuf, prog->u_mvp, g_vgcx.cached_mvp[ms], 16u);
            }
        }
        if (prog->u_proj.param) {
            write_u_f32(vbuf, prog->u_proj, &g_vgcx.proj_gxm[0][0], 16u);
        }

        if (prog->u_mv.param) {
            const float *mv_ptr = cpu_transformed ? kId34 : &g_vgcx.pos_mtx[ms][0][0];
            write_u_f32(vbuf, prog->u_mv, mv_ptr, 12u);
        }
        if (prog->u_nrm_mtx.param) {
            const float *nrm_ptr = cpu_transformed ? kId34 : &g_vgcx.nrm_mtx[ms][0][0];
            write_u_f32(vbuf, prog->u_nrm_mtx, nrm_ptr, 12u);
        }

        if (prog->u_chan_ctrl.param) {
            float chan_ctrl[16];
            for (uint32_t c = 0; c < max_chans; ++c) {
                const VgcxChanCtrl *cc = &g_vgcx.color_ctrl[c];
                const VgcxChanCtrl *ac = &g_vgcx.alpha_ctrl[c];
                chan_ctrl[c * 8u + 0u] = cc->enable ? 1.0f : 0.0f;
                chan_ctrl[c * 8u + 1u] = (cc->mat_src == VGCX_SRC_VTX) ? 1.0f : 0.0f;
                chan_ctrl[c * 8u + 2u] = (cc->amb_src == VGCX_SRC_VTX) ? 1.0f : 0.0f;
                chan_ctrl[c * 8u + 3u] = (float)cc->diff_fn;
                chan_ctrl[c * 8u + 4u] = ac->enable ? 1.0f : 0.0f;
                chan_ctrl[c * 8u + 5u] = (ac->mat_src == VGCX_SRC_VTX) ? 1.0f : 0.0f;
                chan_ctrl[c * 8u + 6u] = (ac->amb_src == VGCX_SRC_VTX) ? 1.0f : 0.0f;
                chan_ctrl[c * 8u + 7u] = (float)ac->diff_fn;
            }
            write_u_f32(vbuf, prog->u_chan_ctrl, chan_ctrl, max_chans * 8u);
        }
        if (prog->u_chan_mat.param) {
            write_u_f32(vbuf, prog->u_chan_mat, &g_vgcx.chan_mat_f[0][0], max_chans * 4u);
        }
        if (prog->u_chan_amb.param) {
            write_u_f32(vbuf, prog->u_chan_amb, &g_vgcx.chan_amb_f[0][0], max_chans * 4u);
        }

        if (prog->u_light_pos.param || prog->u_light_dir.param || prog->u_light_col.param ||
            prog->u_light_attn.param || prog->u_light_attn2.param) {
            if (is_spec) {
                if (g_vgcx.u_dirty & VGCX_UDIRTY_LIGHTS) {
                    uint32_t active_mask = (g_vgcx.color_ctrl[0].enable ? g_vgcx.color_ctrl[0].light_mask : 0u) |
                                           (g_vgcx.color_ctrl[1].enable ? g_vgcx.color_ctrl[1].light_mask : 0u) |
                                           (g_vgcx.alpha_ctrl[0].enable ? g_vgcx.alpha_ctrl[0].light_mask : 0u) |
                                           (g_vgcx.alpha_ctrl[1].enable ? g_vgcx.alpha_ctrl[1].light_mask : 0u);
                    uint32_t hi = 0u;
                    for (uint32_t i = 0; i < max_lights; ++i) {
                        if (active_mask & (1u << i)) hi = i + 1u;
                    }
                    uint32_t lc = hi ? hi : 1u;
                    g_vgcx.u_light_cnt = lc;
                    for (uint32_t i = 0; i < lc; ++i) {
                        const VgcxLightObj *L = &g_vgcx.lights[i];
                        uint32_t bit = 1u << i;
                        float en0 = (g_vgcx.color_ctrl[0].enable && (g_vgcx.color_ctrl[0].light_mask & bit)) ? 1.0f : 0.0f;
                        float en1 = (g_vgcx.color_ctrl[1].enable && (g_vgcx.color_ctrl[1].light_mask & bit)) ? 1.0f : 0.0f;
                        g_vgcx.u_lpos[i * 4u + 0u]   = L->px; g_vgcx.u_lpos[i * 4u + 1u]   = L->py;
                        g_vgcx.u_lpos[i * 4u + 2u]   = L->pz; g_vgcx.u_lpos[i * 4u + 3u]   = en0;
                        g_vgcx.u_ldir[i * 4u + 0u]   = L->dx; g_vgcx.u_ldir[i * 4u + 1u]   = L->dy;
                        g_vgcx.u_ldir[i * 4u + 2u]   = L->dz; g_vgcx.u_ldir[i * 4u + 3u]   = en1;
                        g_vgcx.u_lattn[i * 4u + 0u]  = L->a0; g_vgcx.u_lattn[i * 4u + 1u]  = L->a1;
                        g_vgcx.u_lattn[i * 4u + 2u]  = L->k0; g_vgcx.u_lattn[i * 4u + 3u]  = L->k1;
                        g_vgcx.u_lattn2[i * 4u + 0u] = L->a2; g_vgcx.u_lattn2[i * 4u + 1u] = L->k2;
                        g_vgcx.u_lattn2[i * 4u + 2u] = 0.0f;  g_vgcx.u_lattn2[i * 4u + 3u] = 0.0f;
                    }
                    g_vgcx.u_dirty &= ~VGCX_UDIRTY_LIGHTS;
                }
                uint32_t light_cnt = g_vgcx.u_light_cnt;
                if (prog->u_light_pos.param)   write_u_f32(vbuf, prog->u_light_pos,   g_vgcx.u_lpos,              light_cnt * 4u);
                if (prog->u_light_dir.param)   write_u_f32(vbuf, prog->u_light_dir,   g_vgcx.u_ldir,              light_cnt * 4u);
                if (prog->u_light_col.param)   write_u_f32(vbuf, prog->u_light_col,   &g_vgcx.light_col_f[0][0],  light_cnt * 4u);
                if (prog->u_light_attn.param)  write_u_f32(vbuf, prog->u_light_attn,  g_vgcx.u_lattn,             light_cnt * 4u);
                if (prog->u_light_attn2.param) write_u_f32(vbuf, prog->u_light_attn2, g_vgcx.u_lattn2,            light_cnt * 4u);
            } else {
                uint32_t light_cnt = max_lights;
                if (prog->u_light_pos.param) {
                    float lpos[32];
                    for (uint32_t i = 0; i < light_cnt; ++i) {
                        const VgcxLightObj *L = &g_vgcx.lights[i];
                        uint32_t bit = 1u << i;
                        float en0 = (g_vgcx.color_ctrl[0].enable && (g_vgcx.color_ctrl[0].light_mask & bit)) ? 1.0f : 0.0f;
                        lpos[i * 4u + 0u] = L->px; lpos[i * 4u + 1u] = L->py; lpos[i * 4u + 2u] = L->pz; lpos[i * 4u + 3u] = en0;
                    }
                    write_u_f32(vbuf, prog->u_light_pos, lpos, light_cnt * 4u);
                }
                if (prog->u_light_dir.param) {
                    float ldir[32];
                    for (uint32_t i = 0; i < light_cnt; ++i) {
                        const VgcxLightObj *L = &g_vgcx.lights[i];
                        uint32_t bit = 1u << i;
                        float en1 = (g_vgcx.color_ctrl[1].enable && (g_vgcx.color_ctrl[1].light_mask & bit)) ? 1.0f : 0.0f;
                        ldir[i * 4u + 0u] = L->dx; ldir[i * 4u + 1u] = L->dy; ldir[i * 4u + 2u] = L->dz; ldir[i * 4u + 3u] = en1;
                    }
                    write_u_f32(vbuf, prog->u_light_dir, ldir, light_cnt * 4u);
                }
                if (prog->u_light_col.param) {
                    float lcol[32];
                    for (uint32_t i = 0; i < light_cnt; ++i) {
                        const VgcxLightObj *L = &g_vgcx.lights[i];
                        lcol[i * 4u + 0u] = g_vgcx.light_col_f[i][0];
                        lcol[i * 4u + 1u] = g_vgcx.light_col_f[i][1];
                        lcol[i * 4u + 2u] = g_vgcx.light_col_f[i][2];
                        float amode = 0.0f;
                        if (L->specular || g_vgcx.color_ctrl[0].attn_fn == VGCX_AF_SPEC) amode = 2.0f;
                        else if (g_vgcx.color_ctrl[0].attn_fn == VGCX_AF_SPOT)           amode = 1.0f;
                        lcol[i * 4u + 3u] = amode;
                    }
                    write_u_f32(vbuf, prog->u_light_col, lcol, light_cnt * 4u);
                }
                if (prog->u_light_attn.param) {
                    float lattn[32];
                    for (uint32_t i = 0; i < light_cnt; ++i) {
                        const VgcxLightObj *L = &g_vgcx.lights[i];
                        lattn[i * 4u + 0u] = L->a0; lattn[i * 4u + 1u] = L->a1;
                        lattn[i * 4u + 2u] = L->k0; lattn[i * 4u + 3u] = L->k1;
                    }
                    write_u_f32(vbuf, prog->u_light_attn, lattn, light_cnt * 4u);
                }
                if (prog->u_light_attn2.param) {
                    float lattn2[32];
                    for (uint32_t i = 0; i < light_cnt; ++i) {
                        const VgcxLightObj *L = &g_vgcx.lights[i];
                        lattn2[i * 4u + 0u] = L->a2; lattn2[i * 4u + 1u] = L->k2;
                        lattn2[i * 4u + 2u] = 0.0f;  lattn2[i * 4u + 3u] = 0.0f;
                    }
                    write_u_f32(vbuf, prog->u_light_attn2, lattn2, light_cnt * 4u);
                }
            }
        }

        uint32_t active_tgens = max_tgens;
        if (is_spec) {
            /* Match capture_keys() bumped count so declared u_texmtx/u_postmtx slots are never garbage */
            uint32_t spec_tgens = g_vgcx.cached_spec_num_tgens ? (uint32_t)g_vgcx.cached_spec_num_tgens
                                                               : (uint32_t)g_vgcx.num_tex_gens;
            if (spec_tgens > 0u && spec_tgens < active_tgens) {
                active_tgens = spec_tgens;
            }
        }
        if (prog->u_texgen_cfg.param) {
            if (g_vgcx.u_dirty & VGCX_UDIRTY_TEXGEN) {
                for (uint32_t t = 0; t < 4u; ++t) {
                    const VgcxTexGenState *tg = &g_vgcx.texgen[t];
                    float src_kind = 0.0f;
                    if (tg->src == VGCX_TG_POS)      src_kind = 4.0f;
                    else if (tg->src == VGCX_TG_NRM) src_kind = 5.0f;
                    else if (tg->src >= VGCX_TG_TEX0 && tg->src <= VGCX_TG_TEX3) src_kind = (float)(tg->src - VGCX_TG_TEX0);
                    g_vgcx.u_tgcfg[t * 4u + 0u] = src_kind;
                    g_vgcx.u_tgcfg[t * 4u + 1u] = (tg->func == VGCX_TG_MTX3x4) ? 1.0f : 0.0f;
                    g_vgcx.u_tgcfg[t * 4u + 2u] = g_vgcx.texgen_inv_s[t];
                    g_vgcx.u_tgcfg[t * 4u + 3u] = g_vgcx.texgen_inv_t[t];
                }
                g_vgcx.u_dirty &= ~VGCX_UDIRTY_TEXGEN;
            }
            write_u_f32(vbuf, prog->u_texgen_cfg, g_vgcx.u_tgcfg, active_tgens * 4u);
        }
        if (prog->u_texmtx.param) {
            if (g_vgcx.u_dirty & VGCX_UDIRTY_TEXMTX) {
                for (uint32_t t = 0; t < 4u; ++t) {
                    const VgcxTexGenState *tg = &g_vgcx.texgen[t];
                    const float *m = kId34;
                    if (tg->mtx < VGCX_TEXMTX0) {
                        uint32_t slot = tg->mtx / 3u;
                        if (slot < VGCX_MAX_POS_MTX) m = &g_vgcx.pos_mtx[slot][0][0];
                    } else if (tg->mtx < VGCX_IDENTITY) {
                        uint32_t slot = (tg->mtx - VGCX_TEXMTX0) / 3u;
                        if (slot < VGCX_MAX_TEX_MTX) m = &g_vgcx.tex_mtx[slot][0][0];
                    }
                    memcpy(&g_vgcx.u_tmtx[t * 12u], m, 12u * sizeof(float));
                }
                g_vgcx.u_dirty &= ~VGCX_UDIRTY_TEXMTX;
            }
            write_u_f32(vbuf, prog->u_texmtx, g_vgcx.u_tmtx, active_tgens * 12u);
        }
        if (prog->u_postmtx.param) {
            if (g_vgcx.u_dirty & VGCX_UDIRTY_POSTMTX) {
                for (uint32_t t = 0; t < 4u; ++t) {
                    const VgcxTexGenState *tg = &g_vgcx.texgen[t];
                    const float *pm = kId34;
                    if (tg->postmtx >= VGCX_PTTEXMTX0 && tg->postmtx < VGCX_PTIDENTITY) {
                        uint32_t pslot = (tg->postmtx - VGCX_PTTEXMTX0) / 3u;
                        if (pslot < VGCX_MAX_POST_TEX_MTX) pm = &g_vgcx.post_tex_mtx[pslot][0][0];
                    }
                    memcpy(&g_vgcx.u_pmtx[t * 12u], pm, 12u * sizeof(float));
                }
                g_vgcx.u_dirty &= ~VGCX_UDIRTY_POSTMTX;
            }
            write_u_f32(vbuf, prog->u_postmtx, g_vgcx.u_pmtx, active_tgens * 12u);
        }

        if (prog->u_fog_params.param) {
            if (g_vgcx.u_dirty & VGCX_UDIRTY_FOG) {
                float is_ortho = 0.0f;
                float fmode = fog_mode_code(g_vgcx.fog_type, &is_ortho);
                g_vgcx.u_fparams[0] = fmode;
                g_vgcx.u_fparams[1] = g_vgcx.fog_start;
                g_vgcx.u_fparams[2] = g_vgcx.fog_inv_range;
                g_vgcx.u_fparams[3] = is_ortho;
                g_vgcx.u_fcol[0]    = g_vgcx.fog_color_f[0];
                g_vgcx.u_fcol[1]    = g_vgcx.fog_color_f[1];
                g_vgcx.u_fcol[2]    = g_vgcx.fog_color_f[2];
                g_vgcx.u_fcol[3]    = -1.0f;
                g_vgcx.u_dirty &= ~VGCX_UDIRTY_FOG;
            }
            write_u_f32(vbuf, prog->u_fog_params, g_vgcx.u_fparams, 4u);
        }
    }

    /* ---- Fragment Uniforms ---- */
    if (!prog->has_frag_uniforms) return;
    if (!dctx && g_vgcx.last_frag_u_pipe == pipe && !g_vgcx.frag_u_dirty) {
        return;
    }

    void *fbuf = dctx ? vgxm_dctx_reserve_fragment_uniforms(dctx) : vgxm_reserve_fragment_uniforms();
    if (fbuf) {
        if (!dctx) {
            g_vgcx.last_frag_u_pipe = pipe;
            g_vgcx.frag_u_dirty     = false;
        }
        if (tier_idx == 3u) {
            /* Z-Texture fragment shader */
            if (prog->u_ztex_cfg.param) {
                float fmt_id = (g_vgcx.ztex_fmt == VGCX_TF_Z16) ? 1.0f
                             : (g_vgcx.ztex_fmt == VGCX_TF_Z24X8) ? 2.0f : 0.0f;
                float zcfg[4] = {
                    (float)g_vgcx.ztex_op,
                    fmt_id,
                    (float)g_vgcx.ztex_bias / 16777215.0f,
                    g_vgcx.dst_alpha_enable ? ((float)g_vgcx.dst_alpha_val / 255.0f) : -1.0f
                };
                vgxm_uniform_write_fast(fbuf, prog->u_ztex_cfg, zcfg, 4u);
            }
            if (prog->u_tev_reg_init.param) {
                vgxm_uniform_write_fast(fbuf, prog->u_tev_reg_init, g_vgcx.tev_reg[0], 4u);
            }
            return;
        }

        uint32_t active_stages = g_vgcx.num_tev_stages;
        if (active_stages > max_stages) active_stages = max_stages;

        if (prog->u_tev_meta.param) {
            float meta[4] = {
                (float)active_stages,
                (g_vgcx.fog_type != VGCX_FOG_NONE) ? 1.0f : 0.0f,
                g_vgcx.dst_alpha_enable ? 1.0f : 0.0f,
                (float)g_vgcx.dst_alpha_val * (1.0f / 255.0f)
            };
            vgxm_uniform_write_fast(fbuf, prog->u_tev_meta, meta, 4u);
        }

        if (prog->u_tev_order.param || prog->u_tev_cin.param || prog->u_tev_cop.param ||
            prog->u_tev_ain.param || prog->u_tev_aop.param) {
            float order[32], cin[32], cop[32], ain[32], aop[32];
            for (uint32_t s = 0; s < max_stages; ++s) {
                const VgcxTevStageState *ts = &g_vgcx.tev[s];
                float tmap = (ts->map < VGCX_MAX_TEX_MAPS && ts->coord < VGCX_MAX_TEX_COORDS) ? (float)(ts->map & 3u) : -1.0f;
                float uvi  = (ts->coord < 4u) ? (float)ts->coord : 0.0f;
                float rch  = (ts->chan == VGCX_COLOR1A1 || ts->chan == VGCX_COLOR1 || ts->chan == VGCX_ALPHA1) ? 1.0f
                           : (ts->chan == VGCX_COLOR_ZERO || ts->chan == VGCX_COLOR_NULL) ? 2.0f : 0.0f;
                order[s * 4u + 0u] = tmap;
                order[s * 4u + 1u] = uvi;
                order[s * 4u + 2u] = rch;
                order[s * 4u + 3u] = (float)((ts->ras_swap & 3u) * 4u + (ts->tex_swap & 3u));

                cin[s * 4u + 0u] = (float)ts->c_in[0];
                cin[s * 4u + 1u] = (float)ts->c_in[1];
                cin[s * 4u + 2u] = (float)ts->c_in[2];
                cin[s * 4u + 3u] = (float)ts->c_in[3];

                cop[s * 4u + 0u] = tev_op_float(ts->c_op);
                cop[s * 4u + 1u] = tev_bias_float(ts->c_bias);
                cop[s * 4u + 2u] = tev_scale_float(ts->c_scale);
                cop[s * 4u + 3u] = (float)ts->c_reg + (ts->c_clamp ? 0.0f : 4.0f);

                ain[s * 4u + 0u] = (float)ts->a_in[0];
                ain[s * 4u + 1u] = (float)ts->a_in[1];
                ain[s * 4u + 2u] = (float)ts->a_in[2];
                ain[s * 4u + 3u] = (float)ts->a_in[3];

                aop[s * 4u + 0u] = tev_op_float(ts->a_op);
                aop[s * 4u + 1u] = tev_bias_float(ts->a_bias);
                aop[s * 4u + 2u] = tev_scale_float(ts->a_scale);
                aop[s * 4u + 3u] = (float)ts->a_reg + (ts->a_clamp ? 0.0f : 4.0f);
            }
            vgxm_uniform_write_fast(fbuf, prog->u_tev_order, order, max_stages * 4u);
            vgxm_uniform_write_fast(fbuf, prog->u_tev_cin,   cin,   max_stages * 4u);
            vgxm_uniform_write_fast(fbuf, prog->u_tev_cop,   cop,   max_stages * 4u);
            vgxm_uniform_write_fast(fbuf, prog->u_tev_ain,   ain,   max_stages * 4u);
            vgxm_uniform_write_fast(fbuf, prog->u_tev_aop,   aop,   max_stages * 4u);
        }

        if (prog->u_tev_kcolor.param) {
            uint32_t kstages = is_spec ? active_stages : max_stages;
            if (g_vgcx.u_dirty & VGCX_UDIRTY_KCOL) {
                for (uint32_t s = 0; s < VGCX_MAX_TEV_STAGES; ++s) {
                    const VgcxTevStageState *ts = &g_vgcx.tev[s];
                    resolve_kcolor(ts->kcolor_sel, ts->kalpha_sel, &g_vgcx.u_kcol[s * 4u]);
                }
                g_vgcx.u_dirty &= ~VGCX_UDIRTY_KCOL;
            }
            write_u_f32(fbuf, prog->u_tev_kcolor, g_vgcx.u_kcol, kstages * 4u);
        }

        if (prog->u_tev_reg_init.param) {
            write_u_f32(fbuf, prog->u_tev_reg_init, &g_vgcx.tev_reg[0][0], 16u);
        }

        if (tier_idx == 2u && prog->u_tev_swap.param) {
            float sw[16];
            for (uint32_t i = 0; i < 4u; ++i) {
                sw[i * 4u + 0u] = (float)g_vgcx.swap_table[i][0];
                sw[i * 4u + 1u] = (float)g_vgcx.swap_table[i][1];
                sw[i * 4u + 2u] = (float)g_vgcx.swap_table[i][2];
                sw[i * 4u + 3u] = (float)g_vgcx.swap_table[i][3];
            }
            write_u_f32(fbuf, prog->u_tev_swap, sw, 16u);
        }

        if (prog->u_alpha_cfg.param) {
            if (g_vgcx.u_dirty & VGCX_UDIRTY_ALPHA) {
                g_vgcx.u_acfg[0] = (float)g_vgcx.alpha_comp0;
                g_vgcx.u_acfg[1] = g_vgcx.alpha_ref_f[0];
                g_vgcx.u_acfg[2] = (float)g_vgcx.alpha_comp1;
                g_vgcx.u_acfg[3] = g_vgcx.alpha_ref_f[1];
                g_vgcx.u_dirty &= ~VGCX_UDIRTY_ALPHA;
            }
            write_u_f32(fbuf, prog->u_alpha_cfg, g_vgcx.u_acfg, 4u);
        }

        if (prog->u_fog_color.param) {
            if (is_spec) {
                if (g_vgcx.u_dirty & VGCX_UDIRTY_FOG) {
                    float is_ortho = 0.0f;
                    float fmode = fog_mode_code(g_vgcx.fog_type, &is_ortho);
                    g_vgcx.u_fparams[0] = fmode;
                    g_vgcx.u_fparams[1] = g_vgcx.fog_start;
                    g_vgcx.u_fparams[2] = g_vgcx.fog_inv_range;
                    g_vgcx.u_fparams[3] = is_ortho;
                    g_vgcx.u_fcol[0]    = g_vgcx.fog_color_f[0];
                    g_vgcx.u_fcol[1]    = g_vgcx.fog_color_f[1];
                    g_vgcx.u_fcol[2]    = g_vgcx.fog_color_f[2];
                    g_vgcx.u_fcol[3]    = -1.0f;
                    g_vgcx.u_dirty &= ~VGCX_UDIRTY_FOG;
                }
                write_u_f32(fbuf, prog->u_fog_color, g_vgcx.u_fcol, 4u);
            } else {
                bool alpha_always_pass =
                    (g_vgcx.alpha_comp0 == VGCX_ALWAYS && g_vgcx.alpha_comp1 == VGCX_ALWAYS &&
                     (g_vgcx.alpha_op == VGCX_AOP_AND || g_vgcx.alpha_op == VGCX_AOP_OR || g_vgcx.alpha_op == VGCX_AOP_XNOR)) ||
                    ((g_vgcx.alpha_comp0 == VGCX_ALWAYS || g_vgcx.alpha_comp1 == VGCX_ALWAYS) && g_vgcx.alpha_op == VGCX_AOP_OR);
                float fcol[4] = {
                    g_vgcx.fog_color_f[0],
                    g_vgcx.fog_color_f[1],
                    g_vgcx.fog_color_f[2],
                    alpha_always_pass ? -1.0f : (float)g_vgcx.alpha_op
                };
                write_u_f32(fbuf, prog->u_fog_color, fcol, 4u);
            }
        }
    }
}

/* =========================================================================
 * Draw Submission & Display List Memoization
 * ========================================================================= */

static void pack_gpu_vertices(const VgcxVertex *src, uint32_t count,
                              VgcxGpuVertex *dst, bool *out_cpu_transformed, uint8_t *out_active_mtx) {
    bool multi = false;
    uint8_t first_mtx = count ? src[0].pnmtx : g_vgcx.cur_mtx;
    if (first_mtx >= VGCX_MAX_POS_MTX) first_mtx = 0u;
    for (uint32_t i = 1; i < count; ++i) {
        if (src[i].pnmtx != first_mtx) { multi = true; break; }
    }
    *out_cpu_transformed = multi;
    if (out_active_mtx) *out_active_mtx = first_mtx;

#if defined(__ARM_NEON)
    uint8_t cur_s = 0xFFu;
    float32x4_t px_v = vdupq_n_f32(0.0f), py_v = px_v, pz_v = px_v, pt_v = px_v;
    float32x4_t nx_v = px_v, ny_v = px_v, nz_v = px_v;
#endif

    for (uint32_t i = 0; i < count; ++i) {
        const VgcxVertex *v = &src[i];
        VgcxGpuVertex tmp __attribute__((aligned(16)));
        if (multi) {
            uint8_t s = (v->pnmtx < VGCX_MAX_POS_MTX) ? v->pnmtx : 0u;
#if defined(__ARM_NEON)
            if (s != cur_s) {
                cur_s = s;
                const VgxMtx34 *pm = &g_vgcx.pos_mtx[s];
                const VgxMtx34 *nm = &g_vgcx.nrm_mtx[s];
                const float px_arr[4] = { (*pm)[0][0], (*pm)[1][0], (*pm)[2][0], 0.0f };
                const float py_arr[4] = { (*pm)[0][1], (*pm)[1][1], (*pm)[2][1], 0.0f };
                const float pz_arr[4] = { (*pm)[0][2], (*pm)[1][2], (*pm)[2][2], 0.0f };
                const float pt_arr[4] = { (*pm)[0][3], (*pm)[1][3], (*pm)[2][3], 0.0f };
                px_v = vld1q_f32(px_arr);
                py_v = vld1q_f32(py_arr);
                pz_v = vld1q_f32(pz_arr);
                pt_v = vld1q_f32(pt_arr);

                const float nx_arr[4] = { (*nm)[0][0], (*nm)[1][0], (*nm)[2][0], 0.0f };
                const float ny_arr[4] = { (*nm)[0][1], (*nm)[1][1], (*nm)[2][1], 0.0f };
                const float nz_arr[4] = { (*nm)[0][2], (*nm)[1][2], (*nm)[2][2], 0.0f };
                nx_v = vld1q_f32(nx_arr);
                ny_v = vld1q_f32(ny_arr);
                nz_v = vld1q_f32(nz_arr);
            }
            float32x4_t pv = vmlaq_n_f32(pt_v, px_v, v->pos[0]);
            pv = vmlaq_n_f32(pv, py_v, v->pos[1]);
            pv = vmlaq_n_f32(pv, pz_v, v->pos[2]);
            tmp.pos[0] = vgetq_lane_f32(pv, 0);
            tmp.pos[1] = vgetq_lane_f32(pv, 1);
            tmp.pos[2] = vgetq_lane_f32(pv, 2);

            float32x4_t nv = vmulq_n_f32(nx_v, v->nrm[0]);
            nv = vmlaq_n_f32(nv, ny_v, v->nrm[1]);
            nv = vmlaq_n_f32(nv, nz_v, v->nrm[2]);
            tmp.nrm[0] = vgetq_lane_f32(nv, 0);
            tmp.nrm[1] = vgetq_lane_f32(nv, 1);
            tmp.nrm[2] = vgetq_lane_f32(nv, 2);
#else
            const VgxMtx34 *pm = &g_vgcx.pos_mtx[s];
            const VgxMtx34 *nm = &g_vgcx.nrm_mtx[s];
            tmp.pos[0] = (*pm)[0][0] * v->pos[0] + (*pm)[0][1] * v->pos[1] + (*pm)[0][2] * v->pos[2] + (*pm)[0][3];
            tmp.pos[1] = (*pm)[1][0] * v->pos[0] + (*pm)[1][1] * v->pos[1] + (*pm)[1][2] * v->pos[2] + (*pm)[1][3];
            tmp.pos[2] = (*pm)[2][0] * v->pos[0] + (*pm)[2][1] * v->pos[1] + (*pm)[2][2] * v->pos[2] + (*pm)[2][3];
            tmp.nrm[0] = (*nm)[0][0] * v->nrm[0] + (*nm)[0][1] * v->nrm[1] + (*nm)[0][2] * v->nrm[2];
            tmp.nrm[1] = (*nm)[1][0] * v->nrm[0] + (*nm)[1][1] * v->nrm[1] + (*nm)[1][2] * v->nrm[2];
            tmp.nrm[2] = (*nm)[2][0] * v->nrm[0] + (*nm)[2][1] * v->nrm[1] + (*nm)[2][2] * v->nrm[2];
#endif
        } else {
            tmp.pos[0] = v->pos[0]; tmp.pos[1] = v->pos[1]; tmp.pos[2] = v->pos[2];
            tmp.nrm[0] = v->nrm[0]; tmp.nrm[1] = v->nrm[1]; tmp.nrm[2] = v->nrm[2];
        }
        memcpy(tmp.col0, v->col0, 4u);
        memcpy(tmp.col1, v->col1, 4u);
        tmp.uv01[0] = v->uv[0][0]; tmp.uv01[1] = v->uv[0][1];
        tmp.uv01[2] = v->uv[1][0]; tmp.uv01[3] = v->uv[1][1];
        tmp.uv23[0] = v->uv[2][0]; tmp.uv23[1] = v->uv[2][1];
        tmp.uv23[2] = v->uv[3][0]; tmp.uv23[3] = v->uv[3][1];

        /* Stream full 64B vertex sequentially into uncached GPU transient memory */
#if defined(__ARM_NEON)
        const uint32_t *s32 = (const uint32_t *)&tmp;
        uint32_t       *d32 = (uint32_t *)&dst[i];
        vst1q_u32(d32 + 0u,  vld1q_u32(s32 + 0u));
        vst1q_u32(d32 + 4u,  vld1q_u32(s32 + 4u));
        vst1q_u32(d32 + 8u,  vld1q_u32(s32 + 8u));
        vst1q_u32(d32 + 12u, vld1q_u32(s32 + 12u));
#else
        dst[i] = tmp;
#endif
    }
}

static void maybe_dump_cg_once(uint64_t hash, const char *stem, const char *cg_src, size_t cg_len) {
    if (!g_vgcx.miss_dump_dir[0] || !cg_src || cg_len == 0u) return;
    for (uint32_t i = 0; i < g_vgcx.dumped_count; ++i) {
        if (g_vgcx.dumped_hashes[i] == hash) return;
    }
    if (g_vgcx.dumped_count < VGCX_SPEC_DUMP_SEEN_CAP) {
        g_vgcx.dumped_hashes[g_vgcx.dumped_count++] = hash;
    }
    char path[256];
    snprintf(path, sizeof(path), "%s/%s.cg", g_vgcx.miss_dump_dir, stem);
    FILE *f = fopen(path, "wb");
    if (f) {
        fwrite(cg_src, 1u, cg_len, f);
        fclose(f);
    }
}

static uint64_t vgcx_cg_fnv1a64(const char *data, size_t len) {
    uint64_t h = 0xCBF29CE484222325ULL;
    const unsigned char *p = (const unsigned char *)data;
    for (size_t i = 0; i < len; ++i) {
        h ^= (uint64_t)p[i];
        h *= 0x100000001B3ULL;
    }
    return h;
}

static VgcxSpecShaderEntry *resolve_spec_shader(bool is_vert, uint64_t hash,
                                               const VgcxVertKey *vkey, const VgcxFragKey *fkey) {
    VgcxSpecShaderEntry *table = is_vert ? g_vgcx.spec_vcache : g_vgcx.spec_fcache;
    int16_t *htab = is_vert ? g_vgcx.spec_vhash_tab : g_vgcx.spec_fhash_tab;
    uint32_t *count_ptr = is_vert ? &g_vgcx.spec_vcount : &g_vgcx.spec_fcount;

    uint32_t hslot = (uint32_t)((hash ^ (hash >> 32)) & 511u);
    for (;;) {
        int16_t idx = htab[hslot];
        if (idx < 0) break;
        if (table[idx].hash == hash) {
            return table[idx].shader ? &table[idx] : NULL;
        }
        hslot = (hslot + 1u) & 511u;
    }

    char stem[VGCX_SPEC_NAME_LEN];
    if (is_vert) vgcx_shadergen_vert_name(hash, stem);
    else         vgcx_shadergen_frag_name(hash, stem);

    const uint64_t stage_salt = is_vert ? 0x56455254ULL : 0x46524147ULL;
    const uint64_t salted_key = hash ^ stage_salt;

    VgxmShader *sh = NULL;
    bool sh_owned = false;
    if (g_vgcx.spec_lookup_cb) {
        sh = g_vgcx.spec_lookup_cb(is_vert, salted_key, stem, g_vgcx.spec_lookup_user);
        sh_owned = false;
    }
    if (!sh && g_vgcx.spec_bank) {
        sh = vgxm_bank_get_shader(g_vgcx.spec_bank, stem,
                                  is_vert ? VGXM_STAGE_VERTEX : VGXM_STAGE_FRAGMENT);
        sh_owned = (sh != NULL);
    }

    if (!sh && (g_vgcx.runtime_cg_dir[0] || g_vgcx.miss_dump_dir[0] ||
                g_vgcx.spec_miss_cb || g_vgcx.spec_lookup_cb)) {
        char *cg_buf = g_vgcx.spec_cg_buf;
        size_t len = is_vert ? vgcx_shadergen_emit_vert_cg(vkey, cg_buf, sizeof(g_vgcx.spec_cg_buf))
                             : vgcx_shadergen_emit_frag_cg(fkey, cg_buf, sizeof(g_vgcx.spec_cg_buf));
        if (len > 0u) {
            if (g_vgcx.spec_lookup_cb) {
                const uint64_t cg_hash = vgcx_cg_fnv1a64(cg_buf, len) ^ stage_salt;
                sh = g_vgcx.spec_lookup_cb(is_vert, cg_hash, NULL, g_vgcx.spec_lookup_user);
                sh_owned = false;
            }
            if (!sh) {
                if (g_vgcx.miss_dump_dir[0]) {
                    maybe_dump_cg_once(hash, stem, cg_buf, len);
                }
                if (g_vgcx.spec_miss_cb) {
                    g_vgcx.spec_miss_cb(is_vert, salted_key, stem, cg_buf, len, g_vgcx.spec_miss_user);
                }
                if (g_vgcx.runtime_cg_dir[0]) {
                    sh = vgxm_shader_from_cg_cached(g_vgcx.runtime_cg_dir, cg_buf, len,
                                                    is_vert ? VGXM_STAGE_VERTEX : VGXM_STAGE_FRAGMENT);
                    sh_owned = (sh != NULL);
                }
            }
        }
    }

    if (*count_ptr < VGCX_SPEC_CACHE_CAP) {
        uint32_t new_idx = (*count_ptr)++;
        VgcxSpecShaderEntry *e = &table[new_idx];
        memset(e, 0, sizeof(*e));
        e->hash        = hash;
        e->shader      = sh;
        e->in_use      = true;
        e->owned       = sh_owned;
        e->miss_cached = (sh == NULL);
        htab[hslot]    = (int16_t)new_idx;
        if (sh) {
            if (is_vert) {
                e->uniforms.vshader = sh;
                resolve_vert_uniforms(&e->uniforms, sh);
            } else {
                e->uniforms.fshader = sh;
                resolve_frag_uniforms(&e->uniforms, sh);
                uint8_t tm = 0u;
                if (fkey) {
                    for (uint8_t s = 0; s < fkey->num_stages && s < VGCX_SPEC_MAX_STAGES; ++s) {
                        if (fkey->stage[s].tex_unit >= 0 && fkey->stage[s].tex_unit < 8) {
                            tm |= (uint8_t)(1u << fkey->stage[s].tex_unit);
                        }
                    }
                }
                e->tex_mask = tm;
            }
            g_vgcx.stats.spec_shaders_resident = g_vgcx.spec_vcount + g_vgcx.spec_fcount;
            return e;
        }
    } else if (sh && sh_owned) {
        vgxm_shader_destroy(sh);
    }
    return NULL;
}

static bool issue_gpu_draw_target(VgxmDeferredCtx *dctx, VgcxPrimitive prim,
                                  const void *gpu_vbo, uint32_t vert_count,
                                  const void *gpu_ibo, uint32_t index_count,
                                  bool cpu_transformed, uint8_t active_mtx, bool idx_u32) {
    if (!g_vgcx.initialized || (!dctx && !g_vgcx.in_frame) || !gpu_vbo ||
        (gpu_ibo ? (index_count == 0u) : (vert_count == 0u))) return false;

    if (g_vgcx.cull_mode == VGCX_CULL_ALL) {
        if (!dctx) g_vgcx.stats.draws_culled_cpu++;
        return false;
    }

    if (g_vgcx.shader_state_dirty || !g_vgcx.cached_active_prog) {
        bool has_ztex = (g_vgcx.ztex_op != VGCX_ZT_DISABLE);
        uint8_t tier_idx = 0u;
        uint8_t spec_tex_mask = 0x0Fu;
        const VgcxShaderProgram *active_prog = NULL;
        uint64_t spec_vhash = 0ull, spec_fhash = 0ull;

        /* Try specialized pre-baked / runtime shader bank first when active */
        if (!has_ztex && (g_vgcx.spec_bank || g_vgcx.spec_lookup_cb ||
                          g_vgcx.miss_dump_dir[0] || g_vgcx.spec_miss_cb ||
                          g_vgcx.runtime_cg_dir[0])) {
            VgcxVertKey vk;
            VgcxFragKey fk;
            vgcx_shadergen_capture_keys(&vk, &fk);
            uint64_t vh = vgcx_shadergen_hash_vert_key(&vk);
            uint64_t fh = vgcx_shadergen_hash_frag_key(&fk);
            VgcxSpecShaderEntry *ve = resolve_spec_shader(true,  vh, &vk, &fk);
            VgcxSpecShaderEntry *fe = resolve_spec_shader(false, fh, &vk, &fk);
            if (ve && fe) {
                g_vgcx.cached_spec_prog = ve->uniforms;
                g_vgcx.cached_spec_prog.fshader           = fe->uniforms.fshader;
                g_vgcx.cached_spec_prog.u_tev_meta        = fe->uniforms.u_tev_meta;
                g_vgcx.cached_spec_prog.u_tev_reg_init    = fe->uniforms.u_tev_reg_init;
                g_vgcx.cached_spec_prog.u_tev_kcolor      = fe->uniforms.u_tev_kcolor;
                g_vgcx.cached_spec_prog.u_alpha_cfg       = fe->uniforms.u_alpha_cfg;
                g_vgcx.cached_spec_prog.u_fog_color       = fe->uniforms.u_fog_color;
                g_vgcx.cached_spec_prog.has_frag_uniforms = fe->uniforms.has_frag_uniforms;
                active_prog   = &g_vgcx.cached_spec_prog;
                tier_idx      = 4u;
                spec_tex_mask = fe->tex_mask;
                g_vgcx.cached_spec_num_tgens = vk.num_tex_gens;
                spec_vhash    = vh;
                spec_fhash    = fh;
            }
        }

        if (!active_prog) {
            if (has_ztex) {
                tier_idx = 3u;
            } else if (g_vgcx.shader_tier_override != VGCX_SHADER_TIER_AUTO) {
                tier_idx = (uint8_t)(g_vgcx.shader_tier_override - 1u);
            } else {
                bool swaps = has_non_identity_swap_tables(g_vgcx.num_tev_stages);
                uint8_t eff_chans = 1u;
                uint8_t eff_tgens = 0u;
                uint8_t nst = g_vgcx.num_tev_stages ? g_vgcx.num_tev_stages : 1u;
                if (nst > VGCX_MAX_TEV_STAGES) nst = VGCX_MAX_TEV_STAGES;
                for (uint8_t s = 0; s < nst; ++s) {
                    const VgcxTevStageState *ts = &g_vgcx.tev[s];
                    if (ts->chan == VGCX_COLOR1A1 || ts->chan == VGCX_COLOR1 || ts->chan == VGCX_ALPHA1) {
                        eff_chans = 2u;
                    }
                    if (ts->map < VGCX_MAX_TEX_MAPS && ts->coord < VGCX_MAX_TEX_COORDS) {
                        uint8_t c1 = (uint8_t)(ts->coord + 1u);
                        if (c1 > eff_tgens) eff_tgens = c1;
                        if (ts->map >= 2u && eff_tgens < 3u) eff_tgens = 3u;
                    }
                }
                VgcxShaderTier t = vgcx_select_shader_tier(nst, eff_chans, eff_tgens, swaps, false, cpu_transformed);
                tier_idx = (uint8_t)(t - 1u);
            }
            active_prog = &g_vgcx.progs[tier_idx];
        }

        g_vgcx.cached_active_prog   = active_prog;
        g_vgcx.cached_tier          = tier_idx;
        g_vgcx.cached_spec_tex_mask = spec_tex_mask;
        g_vgcx.cached_vhash         = spec_vhash;
        g_vgcx.cached_fhash         = spec_fhash;
        g_vgcx.shader_state_dirty   = false;
        g_vgcx.pipe_state_dirty     = true;
    }

    const VgcxShaderProgram *active_prog = g_vgcx.cached_active_prog;
    uint8_t tier_idx = g_vgcx.cached_tier;
    if (tier_idx == 4u) g_vgcx.stats.spec_shader_hits++;
    else if (g_vgcx.ztex_op == VGCX_ZT_DISABLE &&
             (g_vgcx.spec_bank || g_vgcx.spec_lookup_cb || g_vgcx.spec_miss_cb ||
              g_vgcx.miss_dump_dir[0] || g_vgcx.runtime_cg_dir[0])) {
        g_vgcx.stats.spec_shader_misses++;
    }

    uint8_t prim_kind = (prim == VGCX_LINES || prim == VGCX_LINESTRIP) ? 1u : (prim == VGCX_POINTS ? 2u : 0u);
    uint8_t u32_flag  = idx_u32 ? 1u : 0u;
    VgxmPipeline *pipe = g_vgcx.cached_pipe;
    if (g_vgcx.pipe_state_dirty || !pipe ||
        g_vgcx.cached_prim_kind != prim_kind || g_vgcx.cached_idx_u32 != u32_flag) {
        uint8_t cmask = VGXM_COLOR_MASK_NONE;
        if (g_vgcx.color_update) cmask |= VGXM_COLOR_MASK_RGB;
        if (g_vgcx.alpha_update) cmask |= VGXM_COLOR_MASK_A;

        VgcxPipelineKey pkey;
        memset(&pkey, 0, sizeof(pkey));
        pkey.tier       = tier_idx;
        pkey.blend_mode = (uint8_t)g_vgcx.blend_mode;
        pkey.blend_src  = (uint8_t)g_vgcx.blend_src;
        pkey.blend_dst  = (uint8_t)g_vgcx.blend_dst;
        pkey.logic_op   = (uint8_t)g_vgcx.logic_op;
        pkey.color_mask = cmask;
        pkey.prim_kind  = prim_kind;
        pkey.idx_u32    = u32_flag;
        pkey.vhash      = g_vgcx.cached_vhash;
        pkey.fhash      = g_vgcx.cached_fhash;

        pipe = get_or_create_pipeline(&pkey, active_prog);
        if (!pipe) return false;
        g_vgcx.cached_pipe      = pipe;
        g_vgcx.cached_prim_kind = prim_kind;
        g_vgcx.cached_idx_u32   = u32_flag;
        g_vgcx.pipe_state_dirty = false;
    }

    uint32_t lw = (uint32_t)(g_vgcx.line_width / 6u);
    if (lw < 1u) lw = 1u;

    VgxmPrimitive gxm_prim = VGXM_PRIM_TRIANGLES;
    if (!gpu_ibo) {
        if (prim == VGCX_TRIANGLESTRIP)                        gxm_prim = VGXM_PRIM_TRIANGLE_STRIP;
        else if (prim == VGCX_TRIANGLEFAN)                     gxm_prim = VGXM_PRIM_TRIANGLE_FAN;
        else if (prim == VGCX_LINES || prim == VGCX_LINESTRIP) gxm_prim = VGXM_PRIM_LINES;
        else if (prim == VGCX_POINTS)                          gxm_prim = VGXM_PRIM_POINTS;
    } else {
        if (prim == VGCX_LINES || prim == VGCX_LINESTRIP) gxm_prim = VGXM_PRIM_LINES;
        else if (prim == VGCX_POINTS)                     gxm_prim = VGXM_PRIM_POINTS;
    }

    if (dctx) {
        float vx, vy, vw, vh, vnear, vfar;
        uint32_t ux, uy, uw, uh;
        vgcx_compute_viewport_and_scissor(&vx, &vy, &vw, &vh, &vnear, &vfar,
                                          &ux, &uy, &uw, &uh);
        vgxm_dctx_set_viewport(dctx, vx, vy, vw, vh, vnear, vfar);
        vgxm_dctx_set_scissor(dctx, ux, uy, uw, uh);
        vgxm_dctx_bind_pipeline(dctx, pipe);
        vgxm_dctx_set_cull(dctx, to_vgxm_cull(g_vgcx.cull_mode));
        vgxm_dctx_set_depth_state(dctx, g_vgcx.z_enable, g_vgcx.z_update,
                                  to_vgxm_depth_func(g_vgcx.z_func));
        vgxm_dctx_set_line_width(dctx, lw);

        if (tier_idx == 4u) {
            uint8_t mask = g_vgcx.cached_spec_tex_mask;
            for (uint32_t u = 0; mask != 0u; ++u, mask >>= 1u) {
                if (mask & 1u) {
                    const VgxmTexture *t = NULL;
                    if (g_vgcx.bound_tex[u].valid) {
                        uint32_t eid = g_vgcx.bound_tex[u].obj.external_id;
                        if (eid > 0u && eid <= VGCX_MAX_EXTERNAL_TEX) t = g_vgcx.external_tex[eid - 1u];
                    }
                    if (!t) t = vgcx_resolve_bound_texture(u);
                    vgxm_dctx_bind_texture(dctx, u, t);
                }
            }
        } else {
            uint32_t num_units = (tier_idx == 3u) ? 1u : (tier_idx == 0u ? 2u : 4u);
            for (uint32_t u = 0; u < num_units; ++u) {
                const VgxmTexture *t = vgcx_resolve_bound_texture(u);
                vgxm_dctx_bind_texture(dctx, u, t);
            }
        }

        upload_uniforms(dctx, pipe, active_prog, tier_idx, cpu_transformed, active_mtx);
        vgxm_dctx_bind_vertex_stream(dctx, 0u, gpu_vbo);
        if (!gpu_ibo) {
            vgxm_dctx_draw(dctx, gxm_prim, 0u, vert_count);
        } else {
            vgxm_dctx_draw_indexed(dctx, gxm_prim, idx_u32 ? VGXM_INDEX_U32 : VGXM_INDEX_U16,
                                   gpu_ibo, index_count);
        }
        return true;
    }

    if (pipe != g_vgcx.last_bound_pipe) {
        vgxm_bind_pipeline(pipe);
        g_vgcx.last_bound_pipe  = pipe;
        /* vgxm_bind_pipeline() syncs pipe->cull/depth/line_width defaults onto SceGxmContext
         * (and may reset frag_tex if precomp_fs was active), so invalidate VGCX's HW shadow. */
        g_vgcx.hw_state_valid   = false;
        g_vgcx.last_frag_u_pipe = NULL;
        g_vgcx.frag_u_dirty     = true;
    }
    if (!g_vgcx.hw_state_valid || g_vgcx.last_cull != g_vgcx.cull_mode) {
        vgxm_set_cull(to_vgxm_cull(g_vgcx.cull_mode));
        g_vgcx.last_cull = g_vgcx.cull_mode;
    }
    if (!g_vgcx.hw_state_valid ||
        g_vgcx.last_z_enable != g_vgcx.z_enable ||
        g_vgcx.last_z_update != g_vgcx.z_update ||
        g_vgcx.last_z_func   != g_vgcx.z_func) {
        vgxm_set_depth_state(g_vgcx.z_enable, g_vgcx.z_update, to_vgxm_depth_func(g_vgcx.z_func));
        g_vgcx.last_z_enable = g_vgcx.z_enable;
        g_vgcx.last_z_update = g_vgcx.z_update;
        g_vgcx.last_z_func   = g_vgcx.z_func;
    }

    if (!g_vgcx.hw_state_valid || g_vgcx.last_line_width != lw) {
        vgxm_set_line_width(lw);
        g_vgcx.last_line_width = lw;
    }

    if (tier_idx == 4u) {
        uint8_t mask = g_vgcx.cached_spec_tex_mask;
        for (uint32_t u = 0; mask != 0u; ++u, mask >>= 1u) {
            if (mask & 1u) {
                const VgxmTexture *t = NULL;
                if (g_vgcx.bound_tex[u].valid) {
                    uint32_t eid = g_vgcx.bound_tex[u].obj.external_id;
                    if (eid > 0u && eid <= VGCX_MAX_EXTERNAL_TEX) t = g_vgcx.external_tex[eid - 1u];
                }
                if (!t) t = vgcx_resolve_bound_texture(u);
                if (!g_vgcx.hw_state_valid || g_vgcx.last_bound_tex[u] != t) {
                    vgxm_bind_texture(u, t);
                    g_vgcx.last_bound_tex[u] = t;
                }
            }
        }
    } else {
        uint32_t num_units = (tier_idx == 3u) ? 1u : (tier_idx == 0u ? 2u : 4u);
        for (uint32_t u = 0; u < num_units; ++u) {
            const VgxmTexture *t = vgcx_resolve_bound_texture(u);
            if (!g_vgcx.hw_state_valid || g_vgcx.last_bound_tex[u] != t) {
                vgxm_bind_texture(u, t);
                g_vgcx.last_bound_tex[u] = t;
            }
        }
    }

    upload_uniforms(NULL, pipe, active_prog, tier_idx, cpu_transformed, active_mtx);
    if (!g_vgcx.hw_state_valid || g_vgcx.last_bound_vbo != gpu_vbo) {
        vgxm_bind_vertex_stream(0u, gpu_vbo);
        g_vgcx.last_bound_vbo = gpu_vbo;
    }
    g_vgcx.hw_state_valid = true;

    if (!gpu_ibo) {
        vgxm_draw(gxm_prim, 0u, vert_count);
    } else {
        vgxm_draw_indexed(gxm_prim, idx_u32 ? VGXM_INDEX_U32 : VGXM_INDEX_U16, gpu_ibo, index_count);
    }

    g_vgcx.stats.draws_total++;
    if (tier_idx == 4u)      g_vgcx.stats.draws_specialized++;
    else if (tier_idx == 0u) g_vgcx.stats.draws_fast_tier++;
    else if (tier_idx == 2u) g_vgcx.stats.draws_full_tier++;
    else                     g_vgcx.stats.draws_std_tier++;
    g_vgcx.stats.vertices_submitted += vert_count;
    if (!gpu_ibo) {
        if (gxm_prim == VGXM_PRIM_TRIANGLES) g_vgcx.stats.triangles_submitted += vert_count / 3u;
        else if ((gxm_prim == VGXM_PRIM_TRIANGLE_STRIP || gxm_prim == VGXM_PRIM_TRIANGLE_FAN) && vert_count >= 3u) {
            g_vgcx.stats.triangles_submitted += vert_count - 2u;
        }
    } else if (gxm_prim == VGXM_PRIM_TRIANGLES) {
        g_vgcx.stats.triangles_submitted += index_count / 3u;
    }
    return true;
}

static void issue_gpu_draw(VgcxPrimitive prim, const void *gpu_vbo, uint32_t vert_count,
                           const void *gpu_ibo, uint32_t index_count,
                           bool cpu_transformed, uint8_t active_mtx, bool idx_u32) {
    (void)issue_gpu_draw_target(NULL, prim, gpu_vbo, vert_count, gpu_ibo, index_count,
                                cpu_transformed, active_mtx, idx_u32);
}

bool vgcx_render_record_gpu_draw(VgxmDeferredCtx *dctx, VgcxPrimitive prim,
                                 const void *gpu_vbo, uint32_t vert_count,
                                 const void *gpu_ibo, uint32_t index_count,
                                 bool cpu_transformed, uint8_t active_mtx, bool idx_u32) {
    if (!dctx) return false;
    return issue_gpu_draw_target(dctx, prim, gpu_vbo, vert_count, gpu_ibo, index_count,
                                 cpu_transformed, active_mtx, idx_u32);
}

void vgcx_submit_gpu_indexed(VgcxPrimitive prim, const VgcxGpuVertex *gpu_vbo, uint32_t vert_count,
                             const uint16_t *gpu_ibo, uint32_t index_count,
                             uint8_t active_mtx, bool cpu_transformed) {
    issue_gpu_draw(prim, gpu_vbo, vert_count, gpu_ibo, index_count, cpu_transformed, active_mtx, false);
}

void vgcx_submit_gpu_indexed_u32(VgcxPrimitive prim, const VgcxGpuVertex *gpu_vbo, uint32_t vert_count,
                                 const uint32_t *gpu_ibo, uint32_t index_count,
                                 uint8_t active_mtx, bool cpu_transformed) {
    issue_gpu_draw(prim, gpu_vbo, vert_count, gpu_ibo, index_count, cpu_transformed, active_mtx, true);
}

void vgcx_submit_primitive(VgcxPrimitive prim, const VgcxVertex *verts, uint32_t vert_count,
                          const uint16_t *indices, uint32_t index_count) {
    if (!g_vgcx.initialized || !g_vgcx.in_frame || !verts || vert_count == 0u || index_count == 0u) return;

    VgcxGpuVertex *gpu_v = (VgcxGpuVertex *)vgxm_alloc_transient((size_t)vert_count * sizeof(VgcxGpuVertex), 16u);
    uint16_t     *gpu_i = (uint16_t     *)vgxm_alloc_transient((size_t)index_count * sizeof(uint16_t), 4u);
    if (!gpu_v || !gpu_i) return;

    bool cpu_xform = false;
    uint8_t active_mtx = g_vgcx.cur_mtx;
    pack_gpu_vertices(verts, vert_count, gpu_v, &cpu_xform, &active_mtx);
    memcpy(gpu_i, indices, (size_t)index_count * sizeof(uint16_t));
    issue_gpu_draw(prim, gpu_v, vert_count, gpu_i, index_count, cpu_xform, active_mtx, false);
}

void vgcx_submit_indexed(VgcxPrimitive prim, const VgcxVertex *verts, uint32_t vert_count,
                         const uint16_t *indices, uint32_t index_count) {
    if (!g_vgcx.initialized || !g_vgcx.in_frame || !verts || vert_count == 0u) return;
    if (indices) {
        if (index_count == 0u) return;
        vgcx_submit_primitive(prim, verts, vert_count, indices, index_count);
        return;
    }

    /* Hardware strip/fan/triangle/line/point fast path: use VitaGXM's sequential index buffer
     * directly (zero transient IBO allocation & zero CPU index expansion). */
    if (prim != VGCX_QUADS && prim != VGCX_LINESTRIP) {
        if ((prim == VGCX_TRIANGLESTRIP || prim == VGCX_TRIANGLEFAN) && vert_count < 3u) return;
        VgcxGpuVertex *gpu_v = (VgcxGpuVertex *)vgxm_alloc_transient((size_t)vert_count * sizeof(VgcxGpuVertex), 16u);
        if (!gpu_v) return;
        bool cpu_xform = false;
        uint8_t active_mtx = g_vgcx.cur_mtx;
        pack_gpu_vertices(verts, vert_count, gpu_v, &cpu_xform, &active_mtx);
        issue_gpu_draw(prim, gpu_v, vert_count, NULL, 0u, cpu_xform, active_mtx, false);
        return;
    }

    uint32_t out_ic = 0u;
    if (prim == VGCX_QUADS) {
        if (vert_count < 4u) return;
        out_ic = (vert_count / 4u) * 6u;
    } else {
        /* VGCX_LINESTRIP */
        if (vert_count < 2u) return;
        out_ic = (vert_count - 1u) * 2u;
    }

    VgcxGpuVertex *gpu_v = (VgcxGpuVertex *)vgxm_alloc_transient((size_t)vert_count * sizeof(VgcxGpuVertex), 16u);
    uint16_t     *gpu_i = (uint16_t     *)vgxm_alloc_transient((size_t)out_ic * sizeof(uint16_t), 4u);
    if (!gpu_v || !gpu_i) return;

    bool cpu_xform = false;
    uint8_t active_mtx = g_vgcx.cur_mtx;
    pack_gpu_vertices(verts, vert_count, gpu_v, &cpu_xform, &active_mtx);

    if (prim == VGCX_QUADS) {
        uint32_t w = 0u;
        for (uint32_t i = 0u; i + 3u < vert_count; i += 4u) {
            gpu_i[w++] = (uint16_t)i;
            gpu_i[w++] = (uint16_t)(i + 1u);
            gpu_i[w++] = (uint16_t)(i + 2u);
            gpu_i[w++] = (uint16_t)i;
            gpu_i[w++] = (uint16_t)(i + 2u);
            gpu_i[w++] = (uint16_t)(i + 3u);
        }
    } else {
        uint32_t w = 0u;
        for (uint32_t i = 0u; i + 1u < vert_count; ++i) {
            gpu_i[w++] = (uint16_t)i;
            gpu_i[w++] = (uint16_t)(i + 1u);
        }
    }

    issue_gpu_draw(prim, gpu_v, vert_count, gpu_i, out_ic, cpu_xform, active_mtx, false);
}

/* Multi-primitive Display List memoization capture: merges all compatible strips/fans/quads
 * in a display list into ONE contiguous VBO + ONE triangulated u16/u32 IBO in CDRAM. */
typedef struct {
    VgcxDlMerger   merger;
    VgcxGpuVertex *tmp_verts;
    uint32_t       tmp_vcap;
    uint8_t        active_mtx;
    bool           has_mtx;
    bool           can_memo;
} DlCapture;

static void dl_flush_captured_transient(DlCapture *cap) {
    if (!cap->merger.has_prim || cap->merger.vcount == 0u || cap->merger.icount == 0u) return;
    bool use_u32 = (cap->merger.vcount > 65535u);
    size_t vbytes = (size_t)cap->merger.vcount * sizeof(VgcxGpuVertex);
    size_t ibytes = (size_t)cap->merger.icount * (use_u32 ? sizeof(uint32_t) : sizeof(uint16_t));
    VgcxGpuVertex *tv = (VgcxGpuVertex *)vgxm_alloc_transient(vbytes, 16u);
    void          *ti = vgxm_alloc_transient(ibytes, 4u);
    if (tv && ti) {
        memcpy(tv, cap->merger.verts, vbytes);
        if (use_u32) {
            memcpy(ti, cap->merger.indices32, ibytes);
        } else {
            uint16_t *ti16 = (uint16_t *)ti;
            for (uint32_t i = 0; i < cap->merger.icount; ++i) {
                ti16[i] = (uint16_t)cap->merger.indices32[i];
            }
        }
        issue_gpu_draw(vgcx_dl_canonical_prim(cap->merger.prim_kind), tv, cap->merger.vcount,
                       ti, cap->merger.icount, false,
                       cap->has_mtx ? cap->active_mtx : g_vgcx.cur_mtx, use_u32);
    }
}

static void dl_exec_cb(VgcxPrimitive prim, const VgcxVertex *verts, uint32_t vert_count,
                       const uint16_t *indices, uint32_t index_count, void *ud) {
    DlCapture *cap = (DlCapture *)ud;
    if (cap->can_memo && vert_count > 0u && index_count > 0u) {
        if (vert_count > cap->tmp_vcap) {
            uint32_t ncap = cap->tmp_vcap ? cap->tmp_vcap * 2u : 128u;
            while (ncap < vert_count) ncap *= 2u;
            VgcxGpuVertex *nv = (VgcxGpuVertex *)realloc(cap->tmp_verts, (size_t)ncap * sizeof(VgcxGpuVertex));
            if (!nv) {
                dl_flush_captured_transient(cap);
                vgcx_dl_merger_free(&cap->merger);
                cap->can_memo = false;
                vgcx_submit_primitive(prim, verts, vert_count, indices, index_count);
                return;
            }
            cap->tmp_verts = nv;
            cap->tmp_vcap  = ncap;
        }
        bool multi = false;
        uint8_t prim_mtx = g_vgcx.cur_mtx;
        pack_gpu_vertices(verts, vert_count, cap->tmp_verts, &multi, &prim_mtx);
        bool mtx_ok = !multi && (!cap->has_mtx || prim_mtx == cap->active_mtx);
        if (mtx_ok && vgcx_dl_merger_append(&cap->merger, prim, cap->tmp_verts, vert_count, indices, index_count)) {
            cap->active_mtx = prim_mtx;
            cap->has_mtx    = true;
            return;
        }
        /* Incompatible mid-DL primitive kind or multi-matrix change: flush merged prefix & fall back */
        dl_flush_captured_transient(cap);
        vgcx_dl_merger_free(&cap->merger);
        cap->can_memo = false;
    }
    vgcx_submit_primitive(prim, verts, vert_count, indices, index_count);
}

void vgcx_call_display_list(const void *list, uint32_t nbytes) {
    if (!g_vgcx.initialized || !list || nbytes == 0u) return;

    uint64_t lhash = vgcx_dl_hash_layout(&g_vgcx.layout, 0xFFu);

    if (g_vgcx.desc.enable_dl_memo && g_vgcx.dl_cache) {
        uint32_t evict_idx = 0u;
        uint64_t oldest = UINT64_MAX;
        for (uint32_t i = 0; i < g_vgcx.dl_cap; ++i) {
            VgcxDlCacheEntry *e = &g_vgcx.dl_cache[i];
            if (e->in_use && e->dl_data == list && e->dl_size == nbytes && e->layout_hash == lhash) {
                e->last_used_frame = g_vgcx.frame_counter;
                g_vgcx.stats.dl_cache_hits++;
                issue_gpu_draw(e->prim, vgxm_buffer_ptr(e->vbo), e->vert_count,
                               vgxm_buffer_ptr(e->ibo), e->index_count, false, g_vgcx.cur_mtx, e->idx_u32);
                return;
            }
            if (!e->in_use) { evict_idx = i; oldest = 0u; }
            else if (e->last_used_frame < oldest) { oldest = e->last_used_frame; evict_idx = i; }
        }

        g_vgcx.stats.dl_cache_misses++;
        DlCapture cap;
        memset(&cap, 0, sizeof(cap));
        vgcx_dl_merger_init(&cap.merger);
        cap.can_memo = (g_vgcx.layout.vcd[VGCX_VA_PNMTXIDX] == VGCX_NONE);
        vgcx_dl_parse(list, nbytes, &g_vgcx.layout, dl_exec_cb, &cap);

        if (cap.can_memo && cap.merger.has_prim && cap.merger.vcount > 0u && cap.merger.icount > 0u) {
            bool use_u32 = (cap.merger.vcount > 65535u);
            VgcxPrimitive merged_prim = vgcx_dl_canonical_prim(cap.merger.prim_kind);
            const void *ibo_src = cap.merger.indices32;
            size_t ibo_bytes = (size_t)cap.merger.icount * sizeof(uint32_t);
            if (!use_u32) {
                /* Pack u32 indices to u16 in-place (shrinks buffer by 2x) */
                uint16_t *i16 = (uint16_t *)cap.merger.indices32;
                for (uint32_t i = 0; i < cap.merger.icount; ++i) {
                    i16[i] = (uint16_t)cap.merger.indices32[i];
                }
                ibo_bytes = (size_t)cap.merger.icount * sizeof(uint16_t);
            }
            VgxmBufferDesc vbd = { (size_t)cap.merger.vcount * sizeof(VgcxGpuVertex), 16u, VGXM_MEM_CDRAM, cap.merger.verts };
            VgxmBufferDesc ibd = { ibo_bytes, 4u, VGXM_MEM_CDRAM, ibo_src };
            VgxmBuffer *vbo = vgxm_buffer_create(&vbd);
            if (!vbo) { vbd.domain = VGXM_MEM_LPDDR; vbo = vgxm_buffer_create(&vbd); }
            VgxmBuffer *ibo = vgxm_buffer_create(&ibd);
            if (!ibo) { ibd.domain = VGXM_MEM_LPDDR; ibo = vgxm_buffer_create(&ibd); }

            if (vbo && ibo) {
                VgcxDlCacheEntry *slot = &g_vgcx.dl_cache[evict_idx];
                if (slot->in_use) {
                    if (slot->vbo) vgxm_buffer_destroy(slot->vbo);
                    if (slot->ibo) vgxm_buffer_destroy(slot->ibo);
                }
                slot->dl_data         = list;
                slot->dl_size         = nbytes;
                slot->layout_hash     = lhash;
                slot->last_used_frame = g_vgcx.frame_counter;
                slot->prim            = merged_prim;
                slot->vert_count      = cap.merger.vcount;
                slot->index_count     = cap.merger.icount;
                slot->multi_mtx       = false;
                slot->idx_u32         = use_u32;
                slot->vbo             = vbo;
                slot->ibo             = ibo;
                slot->in_use          = true;
                issue_gpu_draw(merged_prim, vgxm_buffer_ptr(vbo), cap.merger.vcount,
                               vgxm_buffer_ptr(ibo), cap.merger.icount, false,
                               cap.has_mtx ? cap.active_mtx : g_vgcx.cur_mtx, use_u32);
            } else {
                if (vbo) vgxm_buffer_destroy(vbo);
                if (ibo) vgxm_buffer_destroy(ibo);
                /* Restore u32 or submit directly via transient so the first frame still renders */
                size_t vbytes = (size_t)cap.merger.vcount * sizeof(VgcxGpuVertex);
                VgcxGpuVertex *tv = (VgcxGpuVertex *)vgxm_alloc_transient(vbytes, 16u);
                void          *ti = vgxm_alloc_transient(ibo_bytes, 4u);
                if (tv && ti) {
                    memcpy(tv, cap.merger.verts, vbytes);
                    memcpy(ti, ibo_src, ibo_bytes);
                    issue_gpu_draw(merged_prim, tv, cap.merger.vcount, ti, cap.merger.icount,
                                   false, cap.has_mtx ? cap.active_mtx : g_vgcx.cur_mtx, use_u32);
                }
            }
        }
        vgcx_dl_merger_free(&cap.merger);
        free(cap.tmp_verts);
        return;
    }

    g_vgcx.stats.dl_cache_misses++;
    DlCapture nocap;
    memset(&nocap, 0, sizeof(nocap));
    nocap.can_memo = false;
    vgcx_dl_parse(list, nbytes, &g_vgcx.layout, dl_exec_cb, &nocap);
}

#endif /* !VITAGCX_HOST_ONLY */
