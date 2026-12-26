/* SPDX-License-Identifier: MIT */
#ifndef VITAGX_HOST_ONLY

#include "vgx_internal.h"
#include "vgx_shader_bank_data.h"
#include <stdio.h>

static void resolve_vert_uniforms(VgxShaderProgram *p, const VgxmShader *vs) {
    p->u_proj       = vgxm_shader_uniform(vs, "u_proj");
    p->u_mv         = vgxm_shader_uniform(vs, "u_mv");
    p->u_nrm_mtx    = vgxm_shader_uniform(vs, "u_nrm_mtx");
    p->u_chan_ctrl  = vgxm_shader_uniform(vs, "u_chan_ctrl");
    p->u_chan_mat   = vgxm_shader_uniform(vs, "u_chan_mat");
    p->u_chan_amb   = vgxm_shader_uniform(vs, "u_chan_amb");
    p->u_light_pos  = vgxm_shader_uniform(vs, "u_light_pos");
    p->u_light_dir  = vgxm_shader_uniform(vs, "u_light_dir");
    p->u_light_col  = vgxm_shader_uniform(vs, "u_light_col");
    p->u_light_attn = vgxm_shader_uniform(vs, "u_light_attn");
    p->u_texgen_cfg = vgxm_shader_uniform(vs, "u_texgen_cfg");
    p->u_texmtx     = vgxm_shader_uniform(vs, "u_texmtx");
    p->u_fog_params = vgxm_shader_uniform(vs, "u_fog_params");
}

static void resolve_frag_uniforms(VgxShaderProgram *p, const VgxmShader *fs) {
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
}

static bool load_program_slot(VgxmBank *bank, VgxShaderProgram *p,
                              const char *vname, const char *fname) {
    memset(p, 0, sizeof(*p));
    p->vshader = vgxm_bank_get_shader(bank, vname, VGXM_STAGE_VERTEX);
    p->fshader = vgxm_bank_get_shader(bank, fname, VGXM_STAGE_FRAGMENT);
    if (!p->vshader || !p->fshader) return false;
    resolve_vert_uniforms(p, p->vshader);
    resolve_frag_uniforms(p, p->fshader);
    return true;
}

VgxResult vgx_render_init(void) {
    g_vgx.shader_bank = vgxm_bank_load_mem(kVgxShaderBankGxb, sizeof(kVgxShaderBankGxb));
    if (!g_vgx.shader_bank) return VGX_ERR_SHADER;

    if (!load_program_slot(g_vgx.shader_bank, &g_vgx.progs[0], "vgx_fast_v", "vgx_fast_f") ||
        !load_program_slot(g_vgx.shader_bank, &g_vgx.progs[1], "vgx_std_v",  "vgx_std_f")  ||
        !load_program_slot(g_vgx.shader_bank, &g_vgx.progs[2], "vgx_full_v", "vgx_full_f") ||
        !load_program_slot(g_vgx.shader_bank, &g_vgx.progs[3], "vgx_fast_v", "vgx_ztex_f")) {
        vgx_render_shutdown();
        return VGX_ERR_SHADER;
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
    g_vgx.white_tex = vgxm_texture_create(&td);
    if (!g_vgx.white_tex) {
        vgx_render_shutdown();
        return VGX_ERR_OUT_OF_MEMORY;
    }

    g_vgx.pipe_cap = g_vgx.desc.pipeline_cache_capacity ? g_vgx.desc.pipeline_cache_capacity : 128u;
    g_vgx.tex_cap  = g_vgx.desc.tex_cache_capacity      ? g_vgx.desc.tex_cache_capacity      : 256u;
    g_vgx.dl_cap   = g_vgx.desc.dl_cache_capacity       ? g_vgx.desc.dl_cache_capacity       : 256u;

    g_vgx.pipe_cache = (VgxPipelineEntry *)calloc(g_vgx.pipe_cap, sizeof(VgxPipelineEntry));
    g_vgx.tex_cache  = (VgxTexCacheEntry *)calloc(g_vgx.tex_cap,  sizeof(VgxTexCacheEntry));
    g_vgx.dl_cache   = (VgxDlCacheEntry  *)calloc(g_vgx.dl_cap,   sizeof(VgxDlCacheEntry));
    if (!g_vgx.pipe_cache || !g_vgx.tex_cache || !g_vgx.dl_cache) {
        vgx_render_shutdown();
        return VGX_ERR_OUT_OF_MEMORY;
    }

    return VGX_OK;
}

void vgx_tex_cache_invalidate_all(void) {
    if (!g_vgx.tex_cache) return;
    for (uint32_t i = 0; i < g_vgx.tex_cap; ++i) {
        if (g_vgx.tex_cache[i].in_use && g_vgx.tex_cache[i].tex) {
            vgxm_texture_destroy(g_vgx.tex_cache[i].tex);
        }
        g_vgx.tex_cache[i].in_use = false;
        g_vgx.tex_cache[i].tex    = NULL;
    }
}

void vgx_dl_cache_invalidate_all(void) {
    if (!g_vgx.dl_cache) return;
    for (uint32_t i = 0; i < g_vgx.dl_cap; ++i) {
        if (g_vgx.dl_cache[i].in_use) {
            if (g_vgx.dl_cache[i].vbo) vgxm_buffer_destroy(g_vgx.dl_cache[i].vbo);
            if (g_vgx.dl_cache[i].ibo) vgxm_buffer_destroy(g_vgx.dl_cache[i].ibo);
            g_vgx.dl_cache[i].in_use = false;
            g_vgx.dl_cache[i].vbo    = NULL;
            g_vgx.dl_cache[i].ibo    = NULL;
        }
    }
}

void vgx_shadergen_unload_bank(void) {
    if (!g_vgx.initialized && !g_vgx.spec_bank) return;
    /* Purge specialized pipelines from pipe_cache first */
    if (g_vgx.pipe_cache) {
        uint32_t dst = 0u;
        for (uint32_t i = 0; i < g_vgx.pipe_count; ++i) {
            if (g_vgx.pipe_cache[i].key.tier == 4u) {
                if (g_vgx.pipe_cache[i].pipe) vgxm_pipeline_destroy(g_vgx.pipe_cache[i].pipe);
            } else {
                if (dst != i) g_vgx.pipe_cache[dst] = g_vgx.pipe_cache[i];
                dst++;
            }
        }
        g_vgx.pipe_count = dst;
    }
    for (uint32_t i = 0; i < VGX_SPEC_CACHE_CAP; ++i) {
        if (g_vgx.spec_vcache[i].shader) vgxm_shader_destroy(g_vgx.spec_vcache[i].shader);
        if (g_vgx.spec_fcache[i].shader) vgxm_shader_destroy(g_vgx.spec_fcache[i].shader);
    }
    memset(g_vgx.spec_vcache, 0, sizeof(g_vgx.spec_vcache));
    memset(g_vgx.spec_fcache, 0, sizeof(g_vgx.spec_fcache));
    g_vgx.spec_vcount = 0u;
    g_vgx.spec_fcount = 0u;
    if (g_vgx.spec_bank) {
        vgxm_bank_destroy(g_vgx.spec_bank);
        g_vgx.spec_bank = NULL;
    }
}

VgxResult vgx_shadergen_load_bank_file(const char *path) {
    if (!g_vgx.initialized || !path) return VGX_ERR_INVALID_ARG;
    VgxmBank *b = vgxm_bank_load_file(path);
    if (!b) return VGX_ERR_SHADER;
    vgx_shadergen_unload_bank();
    g_vgx.spec_bank = b;
    return VGX_OK;
}

VgxResult vgx_shadergen_load_bank_mem(const void *data, size_t bytes) {
    if (!g_vgx.initialized || !data || bytes == 0u) return VGX_ERR_INVALID_ARG;
    VgxmBank *b = vgxm_bank_load_mem(data, bytes);
    if (!b) return VGX_ERR_SHADER;
    vgx_shadergen_unload_bank();
    g_vgx.spec_bank = b;
    return VGX_OK;
}

void vgx_shadergen_enable_miss_dump(const char *dump_dir) {
    if (!dump_dir || !dump_dir[0]) {
        g_vgx.miss_dump_dir[0] = '\0';
        return;
    }
    snprintf(g_vgx.miss_dump_dir, sizeof(g_vgx.miss_dump_dir), "%s", dump_dir);
    g_vgx.dumped_count = 0u;
}

void vgx_shadergen_enable_runtime_cg(const char *cache_dir) {
    if (!cache_dir || !cache_dir[0]) {
        g_vgx.runtime_cg_dir[0] = '\0';
        return;
    }
    snprintf(g_vgx.runtime_cg_dir, sizeof(g_vgx.runtime_cg_dir), "%s", cache_dir);
}

void vgx_render_shutdown(void) {
    vgx_shadergen_unload_bank();
    vgx_tex_cache_invalidate_all();
    vgx_dl_cache_invalidate_all();

    if (g_vgx.pipe_cache) {
        for (uint32_t i = 0; i < g_vgx.pipe_count; ++i) {
            if (g_vgx.pipe_cache[i].pipe) vgxm_pipeline_destroy(g_vgx.pipe_cache[i].pipe);
        }
    }
    free(g_vgx.pipe_cache); g_vgx.pipe_cache = NULL; g_vgx.pipe_count = 0u;
    free(g_vgx.tex_cache);  g_vgx.tex_cache  = NULL;
    free(g_vgx.dl_cache);   g_vgx.dl_cache   = NULL;

    if (g_vgx.white_tex) { vgxm_texture_destroy(g_vgx.white_tex); g_vgx.white_tex = NULL; }

    for (uint32_t i = 0; i < 4u; ++i) {
        if (g_vgx.progs[i].vshader) { vgxm_shader_destroy(g_vgx.progs[i].vshader); g_vgx.progs[i].vshader = NULL; }
        if (g_vgx.progs[i].fshader) { vgxm_shader_destroy(g_vgx.progs[i].fshader); g_vgx.progs[i].fshader = NULL; }
    }
    if (g_vgx.shader_bank) { vgxm_bank_destroy(g_vgx.shader_bank); g_vgx.shader_bank = NULL; }
}

/* =========================================================================
 * GX -> VitaGXM Enum Translations & Pipeline Cache
 * ========================================================================= */

static SceGxmBlendFactor to_gxm_blend_factor(VgxBlendFactor f, bool is_src) {
    switch (f) {
    case VGX_BL_ZERO:        return SCE_GXM_BLEND_FACTOR_ZERO;
    case VGX_BL_ONE:         return SCE_GXM_BLEND_FACTOR_ONE;
    case VGX_BL_SRCCLR:      return is_src ? SCE_GXM_BLEND_FACTOR_DST_COLOR     : SCE_GXM_BLEND_FACTOR_SRC_COLOR;
    case VGX_BL_INVSRCCLR:   return is_src ? SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_COLOR : SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case VGX_BL_SRCALPHA:    return SCE_GXM_BLEND_FACTOR_SRC_ALPHA;
    case VGX_BL_INVSRCALPHA: return SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case VGX_BL_DSTALPHA:    return SCE_GXM_BLEND_FACTOR_DST_ALPHA;
    case VGX_BL_INVDSTALPHA: return SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    default:                 return SCE_GXM_BLEND_FACTOR_ONE;
    }
}

static VgxmDepthFunc to_vgxm_depth_func(VgxCompare cmp) {
    switch (cmp) {
    case VGX_NEVER:   return VGXM_DEPTH_NEVER;
    case VGX_LESS:    return VGXM_DEPTH_LESS;
    case VGX_EQUAL:   return VGXM_DEPTH_EQUAL;
    case VGX_LEQUAL:  return VGXM_DEPTH_LEQUAL;
    case VGX_GREATER: return VGXM_DEPTH_GREATER;
    case VGX_NEQUAL:  return VGXM_DEPTH_NOTEQUAL;
    case VGX_GEQUAL:  return VGXM_DEPTH_GEQUAL;
    case VGX_ALWAYS:
    default:          return VGXM_DEPTH_ALWAYS;
    }
}

static VgxmCullMode to_vgxm_cull(VgxCullMode c) {
    switch (c) {
    case VGX_CULL_FRONT: return VGXM_CULL_CW;
    case VGX_CULL_BACK:  return VGXM_CULL_CCW;
    case VGX_CULL_NONE:
    default:             return VGXM_CULL_NONE;
    }
}

static VgxmWrap to_vgxm_wrap(VgxTexWrapMode w) {
    switch (w) {
    case VGX_REPEAT: return VGXM_WRAP_REPEAT;
    case VGX_MIRROR: return VGXM_WRAP_MIRROR;
    case VGX_CLAMP:
    default:         return VGXM_WRAP_CLAMP;
    }
}

static VgxmFilter to_vgxm_filter(VgxTexFilter f) {
    switch (f) {
    case VGX_NEAR:
    case VGX_NEAR_MIP_NEAR:
    case VGX_NEAR_MIP_LIN:
        return VGXM_FILTER_NEAREST;
    default:
        return VGXM_FILTER_LINEAR;
    }
}

static VgxmPipeline *get_or_create_pipeline(const VgxPipelineKey *key,
                                            const VgxShaderProgram *prog_override) {
    for (uint32_t i = 0; i < g_vgx.pipe_count; ++i) {
        if (memcmp(&g_vgx.pipe_cache[i].key, key, sizeof(*key)) == 0) {
            return g_vgx.pipe_cache[i].pipe;
        }
    }

    const VgxShaderProgram *prog = prog_override ? prog_override
                                                 : &g_vgx.progs[key->tier < 4u ? key->tier : 0u];
    VgxmPipelineDesc pd;
    vgxm_pipeline_desc_defaults(&pd);
    pd.vertex_shader   = prog->vshader;
    pd.fragment_shader = prog->fshader;

    pd.attribs[0] = (VgxmVertexAttrib){ "a_pos",  0u, (uint16_t)offsetof(VgxGpuVertex, pos),  SCE_GXM_ATTRIBUTE_FORMAT_F32, 3u };
    pd.attribs[1] = (VgxmVertexAttrib){ "a_nrm",  0u, (uint16_t)offsetof(VgxGpuVertex, nrm),  SCE_GXM_ATTRIBUTE_FORMAT_F32, 3u };
    pd.attribs[2] = (VgxmVertexAttrib){ "a_col0", 0u, (uint16_t)offsetof(VgxGpuVertex, col0), SCE_GXM_ATTRIBUTE_FORMAT_U8N, 4u };
    pd.attribs[3] = (VgxmVertexAttrib){ "a_col1", 0u, (uint16_t)offsetof(VgxGpuVertex, col1), SCE_GXM_ATTRIBUTE_FORMAT_U8N, 4u };
    pd.attribs[4] = (VgxmVertexAttrib){ "a_uv01", 0u, (uint16_t)offsetof(VgxGpuVertex, uv01), SCE_GXM_ATTRIBUTE_FORMAT_F32, 4u };
    pd.attribs[5] = (VgxmVertexAttrib){ "a_uv23", 0u, (uint16_t)offsetof(VgxGpuVertex, uv23), SCE_GXM_ATTRIBUTE_FORMAT_F32, 4u };
    pd.attrib_count = 6u;
    pd.streams[0]   = (VgxmVertexStream){ (uint16_t)sizeof(VgxGpuVertex), SCE_GXM_INDEX_SOURCE_INDEX_16BIT };
    pd.stream_count = 1u;

    pd.color_mask          = key->color_mask;
    pd.color_write_disable = (key->color_mask == VGXM_COLOR_MASK_NONE);
    pd.polygon_mode        = (key->prim_kind == 2u) ? VGXM_POLY_POINT : VGXM_POLY_FILL;

    if (key->blend_mode == VGX_BM_BLEND) {
        pd.blend = VGXM_BLEND_CUSTOM;
        SceGxmBlendFactor sf = to_gxm_blend_factor((VgxBlendFactor)key->blend_src, true);
        SceGxmBlendFactor df = to_gxm_blend_factor((VgxBlendFactor)key->blend_dst, false);
        pd.custom_blend = vgxm_make_blend_info(SCE_GXM_BLEND_FUNC_ADD, sf, df,
                                               SCE_GXM_BLEND_FUNC_ADD, sf, df,
                                               key->color_mask);
    } else if (key->blend_mode == VGX_BM_SUBTRACT) {
        pd.blend = VGXM_BLEND_CUSTOM;
        pd.custom_blend = vgxm_make_blend_info(SCE_GXM_BLEND_FUNC_REVERSE_SUBTRACT,
                                               SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_ONE,
                                               SCE_GXM_BLEND_FUNC_REVERSE_SUBTRACT,
                                               SCE_GXM_BLEND_FACTOR_ONE, SCE_GXM_BLEND_FACTOR_ONE,
                                               key->color_mask);
    } else if (key->blend_mode == VGX_BM_LOGIC) {
        pd.blend = VGXM_BLEND_CUSTOM;
        if (key->logic_op == VGX_LO_CLEAR) {
            pd.custom_blend = vgxm_make_blend_info(SCE_GXM_BLEND_FUNC_ADD,
                                                   SCE_GXM_BLEND_FACTOR_ZERO, SCE_GXM_BLEND_FACTOR_ZERO,
                                                   SCE_GXM_BLEND_FUNC_ADD,
                                                   SCE_GXM_BLEND_FACTOR_ZERO, SCE_GXM_BLEND_FACTOR_ZERO,
                                                   key->color_mask);
        } else if (key->logic_op == VGX_LO_NOOP) {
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

    if (g_vgx.pipe_count < g_vgx.pipe_cap) {
        g_vgx.pipe_cache[g_vgx.pipe_count].key  = *key;
        g_vgx.pipe_cache[g_vgx.pipe_count].pipe = pipe;
        g_vgx.pipe_count++;
        g_vgx.stats.pipeline_cache_size = g_vgx.pipe_count;
    }
    return pipe;
}

/* =========================================================================
 * LRU Texture Cache (CMPR->DXT1, Native P4/P8 Palettes, All 11 GC Formats)
 * ========================================================================= */

const VgxmTexture *vgx_resolve_bound_texture(uint32_t map_idx) {
    if (map_idx >= VGX_MAX_TEX_MAPS || !g_vgx.bound_tex[map_idx].valid) {
        return g_vgx.white_tex;
    }
    const VgxTexObj *obj = &g_vgx.bound_tex[map_idx].obj;

    /* 1. Explicit external VitaGXM texture */
    if (obj->external_id > 0u && obj->external_id <= VGX_MAX_EXTERNAL_TEX &&
        g_vgx.external_tex[obj->external_id - 1u]) {
        return g_vgx.external_tex[obj->external_id - 1u];
    }

    /* 2. EFB subtarget capture keyed by RAM destination pointer */
    if (obj->data) {
        for (uint32_t i = 0; i < VGX_MAX_SUBTARGETS; ++i) {
            if (g_vgx.subtargets[i].in_use && g_vgx.subtargets[i].dest_key == obj->data) {
                const VgxmTexture *t = vgxm_target_texture(g_vgx.subtargets[i].target);
                if (t) return t;
            }
        }
    }

    if (!obj->data || obj->width == 0u || obj->height == 0u) {
        return g_vgx.white_tex;
    }

    size_t raw_bytes = vgx_tex_level_size(obj->format, obj->width, obj->height);
    if (raw_bytes == 0u) return g_vgx.white_tex;

    uint64_t chash = vgx_tex_hash_bytes(obj->data, raw_bytes);
    uint64_t thash = 0u;
    const VgxTlutSlot *tlut = NULL;
    if (vgx_tex_format_is_paletted(obj->format) && obj->tlut_name < VGX_MAX_TLUTS) {
        tlut  = &g_vgx.tluts[obj->tlut_name];
        thash = tlut->valid ? tlut->hash : 0u;
    }

    /* Cache lookup */
    uint32_t evict_idx = 0u;
    uint64_t oldest_frame = UINT64_MAX;
    for (uint32_t i = 0; i < g_vgx.tex_cap; ++i) {
        VgxTexCacheEntry *e = &g_vgx.tex_cache[i];
        if (e->in_use &&
            e->data == obj->data &&
            e->width == obj->width &&
            e->height == obj->height &&
            e->format == obj->format &&
            e->content_hash == chash &&
            e->tlut_hash == thash) {
            e->last_used_frame = g_vgx.frame_counter;
            vgxm_texture_set_sampler(e->tex,
                                     to_vgxm_filter(obj->min_filt),
                                     to_vgxm_filter(obj->mag_filt),
                                     to_vgxm_wrap(obj->wrap_s),
                                     to_vgxm_wrap(obj->wrap_t));
            g_vgx.stats.tex_cache_hits++;
            return e->tex;
        }
        if (!e->in_use) {
            evict_idx = i;
            oldest_frame = 0u;
        } else if (e->last_used_frame < oldest_frame) {
            oldest_frame = e->last_used_frame;
            evict_idx = i;
        }
    }

    g_vgx.stats.tex_cache_misses++;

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

    /* Fast path: Direct GC CMPR -> SGX543 DXT1 (8x CDRAM savings, power-of-two multiples of 4) */
    if (obj->format == VGX_TF_CMPR && g_vgx.desc.direct_cmpr_dxt1 &&
        (obj->width & 3u) == 0u && (obj->height & 3u) == 0u) {
        size_t dxt_bytes = ((size_t)(obj->width / 4u) * (size_t)(obj->height / 4u)) * 8u;
        uint8_t *dxt_buf = (uint8_t *)malloc(dxt_bytes);
        if (dxt_buf) {
            if (vgx_tex_cmpr_to_dxt1(obj->data, obj->width, obj->height, dxt_buf) == VGX_OK) {
                td.format       = VGXM_TEX_DXT1;
                td.swizzled     = false;
                td.initial_data = dxt_buf;
                td.initial_bytes = dxt_bytes;
                gpu_tex = vgxm_texture_create(&td);
            }
            free(dxt_buf);
        }
    }

    /* Universal path: decode GC tiled format to linear RGBA8, then optionally Morton-swizzle */
    if (!gpu_tex) {
        size_t rgba_bytes = (size_t)obj->width * (size_t)obj->height * 4u;
        uint8_t *rgba_buf = (uint8_t *)malloc(rgba_bytes);
        if (!rgba_buf) return g_vgx.white_tex;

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
                    vgx_tex_decode_tlut_rgba8(tlut->data, tlut->format, tlut->num_entries, big_tlut);
                    tlut_ptr = big_tlut;
                    tlut_cnt = tlut->num_entries;
                }
            }
        }

        if (vgx_tex_decode_rgba8(obj->data, obj->format, obj->width, obj->height,
                                 tlut_ptr, tlut_cnt, rgba_buf) == VGX_OK) {
            bool is_pot = (obj->width >= 8u && obj->height >= 8u &&
                           (obj->width & (obj->width - 1u)) == 0u &&
                           (obj->height & (obj->height - 1u)) == 0u);
            td.format       = VGXM_TEX_RGBA8;
            td.swizzled     = g_vgx.desc.swizzle_textures && is_pot;
            td.initial_data = rgba_buf;
            td.initial_bytes = rgba_bytes;
            gpu_tex = vgxm_texture_create(&td);
            if (!gpu_tex) {
                /* Fallback to LPDDR if CDRAM is full */
                td.domain = VGXM_MEM_LPDDR;
                gpu_tex = vgxm_texture_create(&td);
            }
        }
        free(big_tlut);
        free(rgba_buf);
    }

    if (!gpu_tex) return g_vgx.white_tex;

    VgxTexCacheEntry *slot = &g_vgx.tex_cache[evict_idx];
    if (slot->in_use && slot->tex) {
        vgxm_texture_destroy(slot->tex);
    }
    slot->data            = obj->data;
    slot->width           = obj->width;
    slot->height          = obj->height;
    slot->format          = obj->format;
    slot->content_hash    = chash;
    slot->tlut_hash       = thash;
    slot->last_used_frame = g_vgx.frame_counter;
    slot->tex             = gpu_tex;
    slot->in_use          = true;
    return gpu_tex;
}

/* =========================================================================
 * TEV KColor Resolution & Uniform Upload
 * ========================================================================= */

static void resolve_kcolor(VgxTevKColorSel kcsel, VgxTevKAlphaSel kasel, float out[4]) {
    if (kcsel <= VGX_TEV_KCSEL_1_8) {
        float c = (float)(8u - (uint32_t)kcsel) * 0.125f;
        out[0] = out[1] = out[2] = c;
    } else if (kcsel >= VGX_TEV_KCSEL_K0 && kcsel <= VGX_TEV_KCSEL_K3) {
        const float *k = g_vgx.tev_kcolor[kcsel - VGX_TEV_KCSEL_K0];
        out[0] = k[0]; out[1] = k[1]; out[2] = k[2];
    } else if (kcsel >= VGX_TEV_KCSEL_K0_R && kcsel <= VGX_TEV_KCSEL_K3_A) {
        uint32_t idx = (uint32_t)(kcsel - VGX_TEV_KCSEL_K0_R);
        uint32_t ch  = idx >> 2;
        uint32_t kid = idx & 3u;
        float v = g_vgx.tev_kcolor[kid][ch];
        out[0] = out[1] = out[2] = v;
    } else {
        out[0] = out[1] = out[2] = 1.0f;
    }

    if (kasel <= VGX_TEV_KASEL_1_8) {
        out[3] = (float)(8u - (uint32_t)kasel) * 0.125f;
    } else if (kasel >= VGX_TEV_KASEL_K0_R && kasel <= VGX_TEV_KASEL_K3_A) {
        uint32_t idx = (uint32_t)(kasel - VGX_TEV_KASEL_K0_R);
        uint32_t ch  = idx >> 2;
        uint32_t kid = idx & 3u;
        out[3] = g_vgx.tev_kcolor[kid][ch];
    } else {
        out[3] = 1.0f;
    }
}

static float tev_bias_float(VgxTevBias b) {
    if (b == VGX_TB_ADDHALF) return  0.5f;
    if (b == VGX_TB_SUBHALF) return -0.5f;
    return 0.0f;
}

static float tev_scale_float(VgxTevScale s) {
    switch (s) {
    case VGX_CS_SCALE_2:  return 2.0f;
    case VGX_CS_SCALE_4:  return 4.0f;
    case VGX_CS_DIVIDE_2: return 0.5f;
    default:              return 1.0f;
    }
}

static float tev_op_float(VgxTevOp op) {
    if (op == VGX_TEV_SUB) return -1.0f;
    if (op >= VGX_TEV_COMP_R8_GT) return (float)op;
    return 1.0f;
}

static bool has_non_identity_swap_tables(uint8_t num_stages) {
    for (uint8_t s = 0; s < num_stages; ++s) {
        const uint8_t *rs = g_vgx.swap_table[g_vgx.tev[s].ras_swap & 3u];
        const uint8_t *ts = g_vgx.swap_table[g_vgx.tev[s].tex_swap & 3u];
        if (rs[0] != 0 || rs[1] != 1 || rs[2] != 2 || rs[3] != 3 ||
            ts[0] != 0 || ts[1] != 1 || ts[2] != 2 || ts[3] != 3) {
            return true;
        }
        if (g_vgx.tev[s].c_op >= VGX_TEV_COMP_R8_GT || g_vgx.tev[s].a_op >= VGX_TEV_COMP_R8_GT) {
            return true;
        }
    }
    return false;
}

static float fog_mode_code(VgxFogType ft, float *out_is_ortho) {
    *out_is_ortho = (ft >= VGX_FOG_ORTHO_LIN) ? 1.0f : 0.0f;
    switch (ft) {
    case VGX_FOG_PERSP_LIN:     case VGX_FOG_ORTHO_LIN:     return 1.0f;
    case VGX_FOG_PERSP_EXP:     case VGX_FOG_ORTHO_EXP:     return 2.0f;
    case VGX_FOG_PERSP_EXP2:    case VGX_FOG_ORTHO_EXP2:    return 3.0f;
    case VGX_FOG_PERSP_REVEXP:  case VGX_FOG_ORTHO_REVEXP:  return 4.0f;
    case VGX_FOG_PERSP_REVEXP2: case VGX_FOG_ORTHO_REVEXP2: return 5.0f;
    default: return 0.0f;
    }
}

static void upload_uniforms(const VgxShaderProgram *prog, uint8_t tier_idx, bool cpu_transformed) {
    uint32_t max_lights = (tier_idx == 0u || tier_idx == 3u) ? 2u : (tier_idx == 1u ? 4u : 8u);
    uint32_t max_tgens  = (tier_idx == 0u || tier_idx == 3u) ? 2u : 4u;
    uint32_t max_stages = (tier_idx == 0u) ? 2u : (tier_idx == 1u ? 4u : 8u);
    uint32_t max_chans  = (tier_idx == 0u || tier_idx == 3u) ? 1u : 2u;

    /* ---- Vertex Uniforms ---- */
    void *vbuf = vgxm_reserve_vertex_uniforms();
    if (vbuf) {
        vgxm_uniform_write_fast(vbuf, prog->u_proj, &g_vgx.proj_gxm[0][0], 16u);

        static const float kId34[12] = {
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f
        };
        const float *mv_ptr  = cpu_transformed ? kId34 : &g_vgx.pos_mtx[g_vgx.cur_mtx][0][0];
        const float *nrm_ptr = cpu_transformed ? kId34 : &g_vgx.nrm_mtx[g_vgx.cur_mtx][0][0];
        vgxm_uniform_write_fast(vbuf, prog->u_mv,      mv_ptr,  12u);
        vgxm_uniform_write_fast(vbuf, prog->u_nrm_mtx, nrm_ptr, 12u);

        float chan_ctrl[16];
        float chan_mat[8];
        float chan_amb[8];
        for (uint32_t c = 0; c < max_chans; ++c) {
            const VgxChanCtrl *cc = &g_vgx.color_ctrl[c];
            const VgxChanCtrl *ac = &g_vgx.alpha_ctrl[c];
            chan_ctrl[c * 8u + 0u] = cc->enable ? 1.0f : 0.0f;
            chan_ctrl[c * 8u + 1u] = (cc->mat_src == VGX_SRC_VTX) ? 1.0f : 0.0f;
            chan_ctrl[c * 8u + 2u] = (cc->amb_src == VGX_SRC_VTX) ? 1.0f : 0.0f;
            chan_ctrl[c * 8u + 3u] = (float)cc->diff_fn;
            chan_ctrl[c * 8u + 4u] = ac->enable ? 1.0f : 0.0f;
            chan_ctrl[c * 8u + 5u] = (ac->mat_src == VGX_SRC_VTX) ? 1.0f : 0.0f;
            chan_ctrl[c * 8u + 6u] = (ac->amb_src == VGX_SRC_VTX) ? 1.0f : 0.0f;
            chan_ctrl[c * 8u + 7u] = (float)ac->diff_fn;

            chan_mat[c * 4u + 0u] = (float)g_vgx.chan_mat[c].r * (1.0f / 255.0f);
            chan_mat[c * 4u + 1u] = (float)g_vgx.chan_mat[c].g * (1.0f / 255.0f);
            chan_mat[c * 4u + 2u] = (float)g_vgx.chan_mat[c].b * (1.0f / 255.0f);
            chan_mat[c * 4u + 3u] = (float)g_vgx.chan_mat[c].a * (1.0f / 255.0f);

            chan_amb[c * 4u + 0u] = (float)g_vgx.chan_amb[c].r * (1.0f / 255.0f);
            chan_amb[c * 4u + 1u] = (float)g_vgx.chan_amb[c].g * (1.0f / 255.0f);
            chan_amb[c * 4u + 2u] = (float)g_vgx.chan_amb[c].b * (1.0f / 255.0f);
            chan_amb[c * 4u + 3u] = (float)g_vgx.chan_amb[c].a * (1.0f / 255.0f);
        }
        vgxm_uniform_write_fast(vbuf, prog->u_chan_ctrl, chan_ctrl, max_chans * 8u);
        vgxm_uniform_write_fast(vbuf, prog->u_chan_mat,  chan_mat,  max_chans * 4u);
        vgxm_uniform_write_fast(vbuf, prog->u_chan_amb,  chan_amb,  max_chans * 4u);

        float lpos[32], ldir[32], lcol[32], lattn[32];
        for (uint32_t i = 0; i < max_lights; ++i) {
            const VgxLightObj *L = &g_vgx.lights[i];
            uint32_t bit = 1u << i;
            float en0 = (g_vgx.color_ctrl[0].enable && (g_vgx.color_ctrl[0].light_mask & bit)) ? 1.0f : 0.0f;
            float en1 = (g_vgx.color_ctrl[1].enable && (g_vgx.color_ctrl[1].light_mask & bit)) ? 1.0f : 0.0f;
            lpos[i * 4u + 0u] = L->px; lpos[i * 4u + 1u] = L->py; lpos[i * 4u + 2u] = L->pz; lpos[i * 4u + 3u] = en0;
            ldir[i * 4u + 0u] = L->dx; ldir[i * 4u + 1u] = L->dy; ldir[i * 4u + 2u] = L->dz; ldir[i * 4u + 3u] = en1;
            lcol[i * 4u + 0u] = (float)L->color.r * (1.0f / 255.0f);
            lcol[i * 4u + 1u] = (float)L->color.g * (1.0f / 255.0f);
            lcol[i * 4u + 2u] = (float)L->color.b * (1.0f / 255.0f);
            float amode = 0.0f;
            if (L->specular || g_vgx.color_ctrl[0].attn_fn == VGX_AF_SPEC) amode = 2.0f;
            else if (g_vgx.color_ctrl[0].attn_fn == VGX_AF_SPOT)           amode = 1.0f;
            lcol[i * 4u + 3u] = amode;
            lattn[i * 4u + 0u] = L->a0; lattn[i * 4u + 1u] = L->a1;
            lattn[i * 4u + 2u] = L->k0; lattn[i * 4u + 3u] = L->k1;
        }
        vgxm_uniform_write_fast(vbuf, prog->u_light_pos,  lpos,  max_lights * 4u);
        vgxm_uniform_write_fast(vbuf, prog->u_light_dir,  ldir,  max_lights * 4u);
        vgxm_uniform_write_fast(vbuf, prog->u_light_col,  lcol,  max_lights * 4u);
        vgxm_uniform_write_fast(vbuf, prog->u_light_attn, lattn, max_lights * 4u);

        float tgcfg[16];
        float tmtx[48];
        for (uint32_t t = 0; t < max_tgens; ++t) {
            const VgxTexGenState *tg = &g_vgx.texgen[t];
            float src_kind = 0.0f;
            if (tg->src == VGX_TG_POS)      src_kind = 4.0f;
            else if (tg->src == VGX_TG_NRM) src_kind = 5.0f;
            else if (tg->src >= VGX_TG_TEX0 && tg->src <= VGX_TG_TEX3) src_kind = (float)(tg->src - VGX_TG_TEX0);
            tgcfg[t * 4u + 0u] = src_kind;
            tgcfg[t * 4u + 1u] = (tg->func == VGX_TG_MTX3x4) ? 1.0f : 0.0f;
            tgcfg[t * 4u + 2u] = tg->normalize ? 1.0f : 0.0f;
            tgcfg[t * 4u + 3u] = tg->manual_scale ? (1.0f / (float)tg->s_scale) : 1.0f;

            const float *m = kId34;
            if (tg->mtx >= VGX_TEXMTX0 && tg->mtx < VGX_IDENTITY) {
                uint32_t slot = (tg->mtx - VGX_TEXMTX0) / 3u;
                if (slot < VGX_MAX_TEX_MTX) m = &g_vgx.tex_mtx[slot][0][0];
            }
            memcpy(&tmtx[t * 12u], m, 12u * sizeof(float));
        }
        vgxm_uniform_write_fast(vbuf, prog->u_texgen_cfg, tgcfg, max_tgens * 4u);
        vgxm_uniform_write_fast(vbuf, prog->u_texmtx,     tmtx,  max_tgens * 12u);

        float is_ortho = 0.0f;
        float fmode = fog_mode_code(g_vgx.fog_type, &is_ortho);
        float range = g_vgx.fog_end - g_vgx.fog_start;
        float inv_r = (fabsf(range) > 1e-6f) ? (1.0f / range) : 0.0f;
        float fparams[4] = { fmode, g_vgx.fog_start, inv_r, is_ortho };
        vgxm_uniform_write_fast(vbuf, prog->u_fog_params, fparams, 4u);
    }

    /* ---- Fragment Uniforms ---- */
    void *fbuf = vgxm_reserve_fragment_uniforms();
    if (fbuf) {
        if (tier_idx == 3u) {
            /* Z-Texture fragment shader */
            float fmt_id = (g_vgx.ztex_fmt == VGX_TF_Z16) ? 1.0f
                         : (g_vgx.ztex_fmt == VGX_TF_Z24X8) ? 2.0f : 0.0f;
            float zcfg[4] = {
                (float)g_vgx.ztex_op,
                fmt_id,
                (float)g_vgx.ztex_bias / 16777215.0f,
                g_vgx.dst_alpha_enable ? ((float)g_vgx.dst_alpha_val / 255.0f) : -1.0f
            };
            vgxm_uniform_write_fast(fbuf, prog->u_ztex_cfg, zcfg, 4u);
            vgxm_uniform_write_fast(fbuf, prog->u_tev_reg_init, g_vgx.tev_reg[0], 4u);
            return;
        }

        uint32_t active_stages = g_vgx.num_tev_stages;
        if (active_stages > max_stages) active_stages = max_stages;

        float meta[4] = {
            (float)active_stages,
            (g_vgx.fog_type != VGX_FOG_NONE) ? 1.0f : 0.0f,
            g_vgx.dst_alpha_enable ? 1.0f : 0.0f,
            (float)g_vgx.dst_alpha_val * (1.0f / 255.0f)
        };
        vgxm_uniform_write_fast(fbuf, prog->u_tev_meta, meta, 4u);

        float order[32], cin[32], cop[32], ain[32], aop[32], kcol[32];
        for (uint32_t s = 0; s < max_stages; ++s) {
            const VgxTevStageState *ts = &g_vgx.tev[s];
            float tmap = (ts->map < VGX_MAX_TEX_MAPS && ts->coord < VGX_MAX_TEX_COORDS) ? (float)(ts->map & 3u) : -1.0f;
            float uvi  = (ts->coord < 4u) ? (float)ts->coord : 0.0f;
            float rch  = (ts->chan == VGX_COLOR1A1 || ts->chan == VGX_COLOR1 || ts->chan == VGX_ALPHA1) ? 1.0f
                       : (ts->chan == VGX_COLOR_ZERO || ts->chan == VGX_COLOR_NULL) ? 2.0f : 0.0f;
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

            resolve_kcolor(ts->kcolor_sel, ts->kalpha_sel, &kcol[s * 4u]);
        }

        vgxm_uniform_write_fast(fbuf, prog->u_tev_order,    order, max_stages * 4u);
        vgxm_uniform_write_fast(fbuf, prog->u_tev_cin,      cin,   max_stages * 4u);
        vgxm_uniform_write_fast(fbuf, prog->u_tev_cop,      cop,   max_stages * 4u);
        vgxm_uniform_write_fast(fbuf, prog->u_tev_ain,      ain,   max_stages * 4u);
        vgxm_uniform_write_fast(fbuf, prog->u_tev_aop,      aop,   max_stages * 4u);
        vgxm_uniform_write_fast(fbuf, prog->u_tev_kcolor,   kcol,  max_stages * 4u);
        vgxm_uniform_write_fast(fbuf, prog->u_tev_reg_init, &g_vgx.tev_reg[0][0], 16u);

        if (tier_idx == 2u) {
            float sw[16];
            for (uint32_t i = 0; i < 4u; ++i) {
                sw[i * 4u + 0u] = (float)g_vgx.swap_table[i][0];
                sw[i * 4u + 1u] = (float)g_vgx.swap_table[i][1];
                sw[i * 4u + 2u] = (float)g_vgx.swap_table[i][2];
                sw[i * 4u + 3u] = (float)g_vgx.swap_table[i][3];
            }
            vgxm_uniform_write_fast(fbuf, prog->u_tev_swap, sw, 16u);
        }

        bool alpha_always_pass =
            (g_vgx.alpha_comp0 == VGX_ALWAYS && g_vgx.alpha_comp1 == VGX_ALWAYS &&
             (g_vgx.alpha_op == VGX_AOP_AND || g_vgx.alpha_op == VGX_AOP_OR || g_vgx.alpha_op == VGX_AOP_XNOR)) ||
            ((g_vgx.alpha_comp0 == VGX_ALWAYS || g_vgx.alpha_comp1 == VGX_ALWAYS) && g_vgx.alpha_op == VGX_AOP_OR);

        float acfg[4] = {
            (float)g_vgx.alpha_comp0,
            (float)g_vgx.alpha_ref0 * (1.0f / 255.0f),
            (float)g_vgx.alpha_comp1,
            (float)g_vgx.alpha_ref1 * (1.0f / 255.0f)
        };
        float fcol[4] = {
            (float)g_vgx.fog_color.r * (1.0f / 255.0f),
            (float)g_vgx.fog_color.g * (1.0f / 255.0f),
            (float)g_vgx.fog_color.b * (1.0f / 255.0f),
            alpha_always_pass ? -1.0f : (float)g_vgx.alpha_op
        };
        vgxm_uniform_write_fast(fbuf, prog->u_alpha_cfg, acfg, 4u);
        vgxm_uniform_write_fast(fbuf, prog->u_fog_color, fcol, 4u);
    }
}

/* =========================================================================
 * Draw Submission & Display List Memoization
 * ========================================================================= */

static void pack_gpu_vertices(const VgxVertex *src, uint32_t count,
                              VgxGpuVertex *dst, bool *out_cpu_transformed) {
    bool multi = false;
    uint8_t first_mtx = count ? src[0].pnmtx : g_vgx.cur_mtx;
    for (uint32_t i = 1; i < count; ++i) {
        if (src[i].pnmtx != first_mtx) { multi = true; break; }
    }
    if (!multi && first_mtx != g_vgx.cur_mtx) multi = true;
    *out_cpu_transformed = multi;

    for (uint32_t i = 0; i < count; ++i) {
        const VgxVertex *v = &src[i];
        VgxGpuVertex *o = &dst[i];
        if (multi) {
            uint8_t s = (v->pnmtx < VGX_MAX_POS_MTX) ? v->pnmtx : 0u;
            const VgxMtx34 *pm = &g_vgx.pos_mtx[s];
            const VgxMtx34 *nm = &g_vgx.nrm_mtx[s];
            o->pos[0] = (*pm)[0][0] * v->pos[0] + (*pm)[0][1] * v->pos[1] + (*pm)[0][2] * v->pos[2] + (*pm)[0][3];
            o->pos[1] = (*pm)[1][0] * v->pos[0] + (*pm)[1][1] * v->pos[1] + (*pm)[1][2] * v->pos[2] + (*pm)[1][3];
            o->pos[2] = (*pm)[2][0] * v->pos[0] + (*pm)[2][1] * v->pos[1] + (*pm)[2][2] * v->pos[2] + (*pm)[2][3];
            o->nrm[0] = (*nm)[0][0] * v->nrm[0] + (*nm)[0][1] * v->nrm[1] + (*nm)[0][2] * v->nrm[2];
            o->nrm[1] = (*nm)[1][0] * v->nrm[0] + (*nm)[1][1] * v->nrm[1] + (*nm)[1][2] * v->nrm[2];
            o->nrm[2] = (*nm)[2][0] * v->nrm[0] + (*nm)[2][1] * v->nrm[1] + (*nm)[2][2] * v->nrm[2];
        } else {
            o->pos[0] = v->pos[0]; o->pos[1] = v->pos[1]; o->pos[2] = v->pos[2];
            o->nrm[0] = v->nrm[0]; o->nrm[1] = v->nrm[1]; o->nrm[2] = v->nrm[2];
        }
        memcpy(o->col0, v->col0, 4u);
        memcpy(o->col1, v->col1, 4u);
        o->uv01[0] = v->uv[0][0]; o->uv01[1] = v->uv[0][1];
        o->uv01[2] = v->uv[1][0]; o->uv01[3] = v->uv[1][1];
        o->uv23[0] = v->uv[2][0]; o->uv23[1] = v->uv[2][1];
        o->uv23[2] = v->uv[3][0]; o->uv23[3] = v->uv[3][1];
    }
}

static void maybe_dump_cg_once(uint64_t hash, const char *stem, const char *cg_src, size_t cg_len) {
    if (!g_vgx.miss_dump_dir[0] || !cg_src || cg_len == 0u) return;
    for (uint32_t i = 0; i < g_vgx.dumped_count; ++i) {
        if (g_vgx.dumped_hashes[i] == hash) return;
    }
    if (g_vgx.dumped_count < VGX_SPEC_DUMP_SEEN_CAP) {
        g_vgx.dumped_hashes[g_vgx.dumped_count++] = hash;
    }
    char path[256];
    snprintf(path, sizeof(path), "%s/%s.cg", g_vgx.miss_dump_dir, stem);
    FILE *f = fopen(path, "wb");
    if (f) {
        fwrite(cg_src, 1u, cg_len, f);
        fclose(f);
    }
}

static VgxSpecShaderEntry *resolve_spec_shader(bool is_vert, uint64_t hash,
                                               const VgxVertKey *vkey, const VgxFragKey *fkey) {
    VgxSpecShaderEntry *table = is_vert ? g_vgx.spec_vcache : g_vgx.spec_fcache;
    uint32_t *count_ptr = is_vert ? &g_vgx.spec_vcount : &g_vgx.spec_fcount;

    for (uint32_t i = 0; i < *count_ptr; ++i) {
        if (table[i].in_use && table[i].hash == hash) {
            return table[i].shader ? &table[i] : NULL;
        }
    }

    char stem[VGX_SPEC_NAME_LEN];
    if (is_vert) vgx_shadergen_vert_name(hash, stem);
    else         vgx_shadergen_frag_name(hash, stem);

    VgxmShader *sh = NULL;
    if (g_vgx.spec_bank) {
        sh = vgxm_bank_get_shader(g_vgx.spec_bank, stem,
                                  is_vert ? VGXM_STAGE_VERTEX : VGXM_STAGE_FRAGMENT);
    }

    if (!sh && (g_vgx.runtime_cg_dir[0] || g_vgx.miss_dump_dir[0])) {
        char cg_buf[8192];
        size_t len = is_vert ? vgx_shadergen_emit_vert_cg(vkey, cg_buf, sizeof(cg_buf))
                             : vgx_shadergen_emit_frag_cg(fkey, cg_buf, sizeof(cg_buf));
        if (len > 0u) {
            if (g_vgx.miss_dump_dir[0]) {
                maybe_dump_cg_once(hash, stem, cg_buf, len);
            }
            if (g_vgx.runtime_cg_dir[0]) {
                sh = vgxm_shader_from_cg_cached(g_vgx.runtime_cg_dir, cg_buf, len,
                                                is_vert ? VGXM_STAGE_VERTEX : VGXM_STAGE_FRAGMENT);
            }
        }
    }

    if (*count_ptr < VGX_SPEC_CACHE_CAP) {
        VgxSpecShaderEntry *e = &table[(*count_ptr)++];
        memset(e, 0, sizeof(*e));
        e->hash        = hash;
        e->shader      = sh;
        e->in_use      = true;
        e->miss_cached = (sh == NULL);
        if (sh) {
            if (is_vert) {
                e->uniforms.vshader = sh;
                resolve_vert_uniforms(&e->uniforms, sh);
            } else {
                e->uniforms.fshader = sh;
                resolve_frag_uniforms(&e->uniforms, sh);
            }
            g_vgx.stats.spec_shaders_resident = g_vgx.spec_vcount + g_vgx.spec_fcount;
            return e;
        }
    } else if (sh) {
        vgxm_shader_destroy(sh);
    }
    return NULL;
}

static void issue_gpu_draw(VgxPrimitive prim, const void *gpu_vbo, uint32_t vert_count,
                           const void *gpu_ibo, uint32_t index_count, bool cpu_transformed) {
    if (!g_vgx.initialized || !g_vgx.in_frame || !gpu_vbo || !gpu_ibo || index_count == 0u) return;

    if (g_vgx.cull_mode == VGX_CULL_ALL) {
        g_vgx.stats.draws_culled_cpu++;
        return;
    }

    bool has_ztex = (g_vgx.ztex_op != VGX_ZT_DISABLE);
    uint8_t tier_idx = 0u;
    VgxShaderProgram spec_prog;
    const VgxShaderProgram *active_prog = NULL;
    uint64_t spec_vhash = 0ull, spec_fhash = 0ull;

    /* Try specialized pre-baked / runtime shader bank first when active */
    if (!has_ztex && (g_vgx.spec_bank || g_vgx.miss_dump_dir[0] || g_vgx.runtime_cg_dir[0])) {
        VgxVertKey vk;
        VgxFragKey fk;
        vgx_shadergen_capture_keys(&vk, &fk);
        uint64_t vh = vgx_shadergen_hash_vert_key(&vk);
        uint64_t fh = vgx_shadergen_hash_frag_key(&fk);
        VgxSpecShaderEntry *ve = resolve_spec_shader(true,  vh, &vk, &fk);
        VgxSpecShaderEntry *fe = resolve_spec_shader(false, fh, &vk, &fk);
        if (ve && fe) {
            memset(&spec_prog, 0, sizeof(spec_prog));
            spec_prog = ve->uniforms;
            spec_prog.fshader        = fe->uniforms.fshader;
            spec_prog.u_tev_meta     = fe->uniforms.u_tev_meta;
            spec_prog.u_tev_reg_init = fe->uniforms.u_tev_reg_init;
            spec_prog.u_tev_kcolor   = fe->uniforms.u_tev_kcolor;
            spec_prog.u_alpha_cfg    = fe->uniforms.u_alpha_cfg;
            spec_prog.u_fog_color    = fe->uniforms.u_fog_color;
            active_prog = &spec_prog;
            tier_idx    = 4u;
            spec_vhash  = vh;
            spec_fhash  = fh;
            g_vgx.stats.spec_shader_hits++;
        } else {
            g_vgx.stats.spec_shader_misses++;
        }
    }

    if (!active_prog) {
        if (has_ztex) {
            tier_idx = 3u;
        } else if (g_vgx.shader_tier_override != VGX_SHADER_TIER_AUTO) {
            tier_idx = (uint8_t)(g_vgx.shader_tier_override - 1u);
        } else {
            bool swaps = has_non_identity_swap_tables(g_vgx.num_tev_stages);
            VgxShaderTier t = vgx_select_shader_tier(g_vgx.num_tev_stages, g_vgx.num_chans,
                                                     g_vgx.num_tex_gens, swaps, false, cpu_transformed);
            tier_idx = (uint8_t)(t - 1u);
        }
        active_prog = &g_vgx.progs[tier_idx];
    }

    uint8_t cmask = VGXM_COLOR_MASK_NONE;
    if (g_vgx.color_update) cmask |= VGXM_COLOR_MASK_RGB;
    if (g_vgx.alpha_update) cmask |= VGXM_COLOR_MASK_A;

    VgxPipelineKey pkey;
    memset(&pkey, 0, sizeof(pkey));
    pkey.tier       = tier_idx;
    pkey.blend_mode = (uint8_t)g_vgx.blend_mode;
    pkey.blend_src  = (uint8_t)g_vgx.blend_src;
    pkey.blend_dst  = (uint8_t)g_vgx.blend_dst;
    pkey.logic_op   = (uint8_t)g_vgx.logic_op;
    pkey.color_mask = cmask;
    pkey.prim_kind  = (prim == VGX_LINES || prim == VGX_LINESTRIP) ? 1u : (prim == VGX_POINTS ? 2u : 0u);
    pkey.vhash      = spec_vhash;
    pkey.fhash      = spec_fhash;

    VgxmPipeline *pipe = get_or_create_pipeline(&pkey, active_prog);
    if (!pipe) return;

    vgxm_bind_pipeline(pipe);
    vgxm_set_cull(to_vgxm_cull(g_vgx.cull_mode));
    vgxm_set_depth_state(g_vgx.z_enable, g_vgx.z_update, to_vgxm_depth_func(g_vgx.z_func));

    uint32_t lw = (uint32_t)(g_vgx.line_width / 6u);
    if (lw < 1u) lw = 1u;
    vgxm_set_line_width(lw);

    uint32_t num_units = (tier_idx == 3u) ? 1u : (tier_idx == 0u ? 2u : 4u);
    for (uint32_t u = 0; u < num_units; ++u) {
        vgxm_bind_texture(u, vgx_resolve_bound_texture(u));
    }

    /* Specialized tier (4) uploads full-capacity uniform arrays; unused ones are no-ops */
    upload_uniforms(active_prog, (tier_idx == 4u) ? 2u : tier_idx, cpu_transformed);
    vgxm_bind_vertex_stream(0u, gpu_vbo);

    VgxmPrimitive gxm_prim = VGXM_PRIM_TRIANGLES;
    if (prim == VGX_LINES || prim == VGX_LINESTRIP) gxm_prim = VGXM_PRIM_LINES;
    else if (prim == VGX_POINTS)                    gxm_prim = VGXM_PRIM_POINTS;

    vgxm_draw_indexed(gxm_prim, VGXM_INDEX_U16, gpu_ibo, index_count);

    g_vgx.stats.draws_total++;
    if (tier_idx == 4u)      g_vgx.stats.draws_specialized++;
    else if (tier_idx == 0u) g_vgx.stats.draws_fast_tier++;
    else if (tier_idx == 2u) g_vgx.stats.draws_full_tier++;
    else                     g_vgx.stats.draws_std_tier++;
    g_vgx.stats.vertices_submitted += vert_count;
    if (gxm_prim == VGXM_PRIM_TRIANGLES) g_vgx.stats.triangles_submitted += index_count / 3u;
}

void vgx_submit_primitive(VgxPrimitive prim, const VgxVertex *verts, uint32_t vert_count,
                          const uint16_t *indices, uint32_t index_count) {
    if (!g_vgx.initialized || !g_vgx.in_frame || !verts || vert_count == 0u || index_count == 0u) return;

    VgxGpuVertex *gpu_v = (VgxGpuVertex *)vgxm_alloc_transient((size_t)vert_count * sizeof(VgxGpuVertex), 16u);
    uint16_t     *gpu_i = (uint16_t     *)vgxm_alloc_transient((size_t)index_count * sizeof(uint16_t), 4u);
    if (!gpu_v || !gpu_i) return;

    bool cpu_xform = false;
    pack_gpu_vertices(verts, vert_count, gpu_v, &cpu_xform);
    memcpy(gpu_i, indices, (size_t)index_count * sizeof(uint16_t));
    issue_gpu_draw(prim, gpu_v, vert_count, gpu_i, index_count, cpu_xform);
}

/* Display list memoization callback */
typedef struct {
    uint32_t      prim_count;
    VgxPrimitive  prim;
    VgxGpuVertex *verts;
    uint32_t      vcount;
    uint16_t     *indices;
    uint32_t      icount;
    bool          multi_mtx;
    bool          can_memo;
} DlCapture;

static void dl_exec_cb(VgxPrimitive prim, const VgxVertex *verts, uint32_t vert_count,
                       const uint16_t *indices, uint32_t index_count, void *ud) {
    DlCapture *cap = (DlCapture *)ud;
    if (cap->can_memo && cap->prim_count == 0u && vert_count > 0u && index_count > 0u) {
        VgxGpuVertex *gv = (VgxGpuVertex *)malloc((size_t)vert_count * sizeof(VgxGpuVertex));
        uint16_t     *gi = (uint16_t     *)malloc((size_t)index_count * sizeof(uint16_t));
        if (gv && gi) {
            bool multi = false;
            pack_gpu_vertices(verts, vert_count, gv, &multi);
            memcpy(gi, indices, (size_t)index_count * sizeof(uint16_t));
            if (!multi) {
                cap->prim      = prim;
                cap->verts     = gv;
                cap->vcount    = vert_count;
                cap->indices   = gi;
                cap->icount    = index_count;
                cap->multi_mtx = false;
            } else {
                free(gv); free(gi);
                cap->can_memo = false;
            }
        } else {
            free(gv); free(gi);
            cap->can_memo = false;
        }
    } else {
        /* Multi-primitive DL: execute directly via transient buffers */
        free(cap->verts);   cap->verts   = NULL;
        free(cap->indices); cap->indices = NULL;
        cap->can_memo = false;
    }
    cap->prim_count++;
    vgx_submit_primitive(prim, verts, vert_count, indices, index_count);
}

void vgx_call_display_list(const void *list, uint32_t nbytes) {
    if (!g_vgx.initialized || !list || nbytes == 0u) return;

    uint64_t lhash = vgx_dl_hash_layout(&g_vgx.layout, 0xFFu);

    if (g_vgx.desc.enable_dl_memo && g_vgx.dl_cache) {
        uint32_t evict_idx = 0u;
        uint64_t oldest = UINT64_MAX;
        for (uint32_t i = 0; i < g_vgx.dl_cap; ++i) {
            VgxDlCacheEntry *e = &g_vgx.dl_cache[i];
            if (e->in_use && e->dl_data == list && e->dl_size == nbytes && e->layout_hash == lhash) {
                e->last_used_frame = g_vgx.frame_counter;
                g_vgx.stats.dl_cache_hits++;
                issue_gpu_draw(e->prim, vgxm_buffer_ptr(e->vbo), e->vert_count,
                               vgxm_buffer_ptr(e->ibo), e->index_count, false);
                return;
            }
            if (!e->in_use) { evict_idx = i; oldest = 0u; }
            else if (e->last_used_frame < oldest) { oldest = e->last_used_frame; evict_idx = i; }
        }

        g_vgx.stats.dl_cache_misses++;
        DlCapture cap;
        memset(&cap, 0, sizeof(cap));
        cap.can_memo = (g_vgx.layout.vcd[VGX_VA_PNMTXIDX] == VGX_NONE);
        vgx_dl_parse(list, nbytes, &g_vgx.layout, dl_exec_cb, &cap);

        if (cap.can_memo && cap.prim_count == 1u && cap.verts && cap.indices) {
            VgxmBufferDesc vbd = { (size_t)cap.vcount * sizeof(VgxGpuVertex), 16u, VGXM_MEM_CDRAM, cap.verts };
            VgxmBufferDesc ibd = { (size_t)cap.icount * sizeof(uint16_t), 4u, VGXM_MEM_CDRAM, cap.indices };
            VgxmBuffer *vbo = vgxm_buffer_create(&vbd);
            VgxmBuffer *ibo = vgxm_buffer_create(&ibd);
            if (vbo && ibo) {
                VgxDlCacheEntry *slot = &g_vgx.dl_cache[evict_idx];
                if (slot->in_use) {
                    if (slot->vbo) vgxm_buffer_destroy(slot->vbo);
                    if (slot->ibo) vgxm_buffer_destroy(slot->ibo);
                }
                slot->dl_data         = list;
                slot->dl_size         = nbytes;
                slot->layout_hash     = lhash;
                slot->last_used_frame = g_vgx.frame_counter;
                slot->prim            = cap.prim;
                slot->vert_count      = cap.vcount;
                slot->index_count     = cap.icount;
                slot->multi_mtx       = false;
                slot->vbo             = vbo;
                slot->ibo             = ibo;
                slot->in_use          = true;
            } else {
                if (vbo) vgxm_buffer_destroy(vbo);
                if (ibo) vgxm_buffer_destroy(ibo);
            }
        }
        free(cap.verts);
        free(cap.indices);
        return;
    }

    g_vgx.stats.dl_cache_misses++;
    DlCapture nocap;
    memset(&nocap, 0, sizeof(nocap));
    nocap.can_memo = false;
    vgx_dl_parse(list, nbytes, &g_vgx.layout, dl_exec_cb, &nocap);
}

#endif /* !VITAGX_HOST_ONLY */
