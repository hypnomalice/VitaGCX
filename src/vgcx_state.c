/* SPDX-License-Identifier: MIT */
#include "vgcx_internal.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

VgcxState g_vgcx;

#ifndef VITAGCX_HOST_ONLY
#define VGCX_MARK_SHADER_DIRTY() do { g_vgcx.shader_state_dirty = true; g_vgcx.pipe_state_dirty = true; g_vgcx.frag_u_dirty = true; } while (0)
#define VGCX_MARK_PIPE_DIRTY()   do { g_vgcx.pipe_state_dirty = true; } while (0)
#define VGCX_MARK_UDIRTY(bits)   do { g_vgcx.u_dirty |= (bits); } while (0)
#define VGCX_MARK_FRAG_UDIRTY()  do { g_vgcx.frag_u_dirty = true; } while (0)
#else
#define VGCX_MARK_SHADER_DIRTY() ((void)0)
#define VGCX_MARK_PIPE_DIRTY()   ((void)0)
#define VGCX_MARK_UDIRTY(bits)   ((void)0)
#define VGCX_MARK_FRAG_UDIRTY()  ((void)0)
#endif

static inline bool vgcx_blend_uses_src_alpha(VgcxBlendMode mode, VgcxBlendFactor sf, VgcxBlendFactor df) {
    return mode == VGCX_BM_BLEND &&
           (sf == VGCX_BL_SRCALPHA || sf == VGCX_BL_INVSRCALPHA ||
            df == VGCX_BL_SRCALPHA || df == VGCX_BL_INVSRCALPHA);
}

static void mtx34_identity(VgxMtx34 m) {
    memset(m, 0, sizeof(VgxMtx34));
    m[0][0] = 1.0f;
    m[1][1] = 1.0f;
    m[2][2] = 1.0f;
}

static void mtx44_identity(VgxMtx44 m) {
    memset(m, 0, sizeof(VgxMtx44));
    m[0][0] = 1.0f;
    m[1][1] = 1.0f;
    m[2][2] = 1.0f;
    m[3][3] = 1.0f;
}

void vgcx_desc_defaults(VgcxDesc *desc) {
    if (!desc) return;
    memset(desc, 0, sizeof(*desc));
    desc->efb_width               = VGCX_DEFAULT_EFB_WIDTH;
    desc->efb_height              = VGCX_DEFAULT_EFB_HEIGHT;
    desc->aspect_mode             = VGCX_ASPECT_STRETCH;
    desc->shader_tier             = VGCX_SHADER_TIER_AUTO;
    desc->tex_cache_capacity      = 256u;
    desc->dl_cache_capacity       = 256u;
    desc->pipeline_cache_capacity = 128u;
    desc->imm_vertex_capacity     = 8192u;
    desc->direct_cmpr_dxt1        = true;
    desc->swizzle_textures        = true;
    desc->enable_dl_memo          = true;
}

void vgcx_convert_projection_to_gxm(const VgxMtx44 gx_proj, VgxMtx44 out_gxm_proj) {
    if (!gx_proj || !out_gxm_proj) return;
    VgxMtx44 tmp;
    memcpy(tmp, gx_proj, sizeof(VgxMtx44));
    /* GameCube GX clip Z is in [-w, 0] (near=-1, far=0); SceGxm clip Z is [0, w] (near=0, far=1).
     * Adding row 3 (w_clip) to row 2 (z_clip) transforms [-w, 0] -> [0, +w] for BOTH
     * perspective and orthographic projections. */
    for (int c = 0; c < 4; ++c) {
        tmp[2][c] = gx_proj[2][c] + gx_proj[3][c];
    }
    memcpy(out_gxm_proj, tmp, sizeof(VgxMtx44));
}

VgcxShaderTier vgcx_select_shader_tier(uint8_t num_tev_stages, uint8_t num_chans,
                                     uint8_t num_tex_gens, bool has_swap_tables,
                                     bool has_ztex, bool has_multi_mtx) {
    (void)has_multi_mtx; /* Handled cleanly in CPU pre-transform before vertex submission */
    if (has_ztex) return VGCX_SHADER_TIER_STANDARD;
    if (num_tev_stages > VGCX_MAX_SHADER_TEV_STD || has_swap_tables) {
        return VGCX_SHADER_TIER_FULL;
    }
    if (num_tev_stages > VGCX_MAX_SHADER_TEV_FAST || num_chans > 1u || num_tex_gens > 2u) {
        return VGCX_SHADER_TIER_STANDARD;
    }
    return VGCX_SHADER_TIER_FAST;
}

void vgcx_state_reset_defaults(VgcxState *st) {
    st->efb_w                = st->desc.efb_width  ? st->desc.efb_width  : VGCX_DEFAULT_EFB_WIDTH;
    st->efb_h                = st->desc.efb_height ? st->desc.efb_height : VGCX_DEFAULT_EFB_HEIGHT;
    st->aspect_mode          = st->desc.aspect_mode;
    st->shader_tier_override = st->desc.shader_tier;

    mtx44_identity(st->proj_gx);
    vgcx_convert_projection_to_gxm(st->proj_gx, st->proj_gxm);
    st->proj_type = VGCX_PERSPECTIVE;

    st->vp_x    = 0.0f;
    st->vp_y    = 0.0f;
    st->vp_w    = (float)st->efb_w;
    st->vp_h    = (float)st->efb_h;
    st->vp_near = 0.0f;
    st->vp_far  = 1.0f;

    st->sc_x = 0u;
    st->sc_y = 0u;
    st->sc_w = st->efb_w;
    st->sc_h = st->efb_h;
    st->sc_ox = 0;
    st->sc_oy = 0;

    st->clear_color = (VgcxColor){ 0, 0, 0, 255 };
    st->clear_z     = 0x00FFFFFFu;

    for (uint32_t i = 0; i < VGCX_MAX_POS_MTX; ++i) {
        mtx34_identity(st->pos_mtx[i]);
        mtx34_identity(st->nrm_mtx[i]);
    }
    for (uint32_t i = 0; i < VGCX_MAX_TEX_MTX; ++i) {
        mtx34_identity(st->tex_mtx[i]);
        st->tex_mtx_type[i] = VGCX_MTX3x4;
    }
    for (uint32_t i = 0; i < VGCX_MAX_POST_TEX_MTX; ++i) {
        mtx34_identity(st->post_tex_mtx[i]);
    }
    st->cur_mtx = 0u;

    st->num_chans = 1u;
    for (uint32_t c = 0; c < VGCX_MAX_CHANS; ++c) {
        st->color_ctrl[c] = (VgcxChanCtrl){ false, VGCX_SRC_REG, VGCX_SRC_VTX, 0u, VGCX_DF_NONE, VGCX_AF_NONE };
        st->alpha_ctrl[c] = (VgcxChanCtrl){ false, VGCX_SRC_REG, VGCX_SRC_VTX, 0u, VGCX_DF_NONE, VGCX_AF_NONE };
        st->chan_amb[c]   = (VgcxColor){ 0, 0, 0, 255 };
        st->chan_mat[c]   = (VgcxColor){ 255, 255, 255, 255 };
        st->chan_amb_f[c][0] = 0.0f; st->chan_amb_f[c][1] = 0.0f; st->chan_amb_f[c][2] = 0.0f; st->chan_amb_f[c][3] = 1.0f;
        st->chan_mat_f[c][0] = 1.0f; st->chan_mat_f[c][1] = 1.0f; st->chan_mat_f[c][2] = 1.0f; st->chan_mat_f[c][3] = 1.0f;
    }
    memset(st->lights, 0, sizeof(st->lights));
    memset(st->light_col_f, 0, sizeof(st->light_col_f));
    for (uint32_t i = 0; i < VGCX_MAX_LIGHTS; ++i) {
        st->lights[i].a0 = 1.0f;
        st->lights[i].k0 = 1.0f;
        st->lights[i].dz = -1.0f;
    }

    st->num_tex_gens = 1u;
    st->texgen_pos_mtx_mask = 0u;
    for (uint32_t t = 0; t < VGCX_MAX_TEX_COORDS; ++t) {
        st->texgen[t].func         = VGCX_TG_MTX2x4;
        st->texgen[t].src          = (VgcxTexGenSrc)(VGCX_TG_TEX0 + t);
        st->texgen[t].mtx          = VGCX_IDENTITY;
        st->texgen[t].normalize    = false;
        st->texgen[t].postmtx      = VGCX_PTIDENTITY;
        st->texgen[t].manual_scale = false;
        st->texgen[t].s_scale      = 1u;
        st->texgen[t].t_scale      = 1u;
        st->texgen_inv_s[t]        = 1.0f;
        st->texgen_inv_t[t]        = 1.0f;
    }

    st->num_tev_stages = 1u;
    for (uint32_t s = 0; s < VGCX_MAX_TEV_STAGES; ++s) {
        VgcxTevStageState *ts = &st->tev[s];
        ts->coord      = (s == 0u) ? VGCX_TEXCOORD0 : VGCX_TEXCOORD_NULL;
        ts->map        = (s == 0u) ? VGCX_TEXMAP0   : VGCX_TEXMAP_NULL;
        ts->chan       = (s == 0u) ? VGCX_COLOR0A0  : VGCX_COLOR_NULL;
        ts->c_in[0]    = VGCX_CC_ZERO;
        ts->c_in[1]    = VGCX_CC_ZERO;
        ts->c_in[2]    = VGCX_CC_ZERO;
        ts->c_in[3]    = VGCX_CC_RASC;
        ts->c_op       = VGCX_TEV_ADD;
        ts->c_bias     = VGCX_TB_ZERO;
        ts->c_scale    = VGCX_CS_SCALE_1;
        ts->c_clamp    = true;
        ts->c_reg      = VGCX_TEVPREV;
        ts->a_in[0]    = VGCX_CA_ZERO;
        ts->a_in[1]    = VGCX_CA_ZERO;
        ts->a_in[2]    = VGCX_CA_ZERO;
        ts->a_in[3]    = VGCX_CA_RASA;
        ts->a_op       = VGCX_TEV_ADD;
        ts->a_bias     = VGCX_TB_ZERO;
        ts->a_scale    = VGCX_CS_SCALE_1;
        ts->a_clamp    = true;
        ts->a_reg      = VGCX_TEVPREV;
        ts->kcolor_sel = VGCX_TEV_KCSEL_K0;
        ts->kalpha_sel = VGCX_TEV_KASEL_K0_A;
        ts->ras_swap   = VGCX_TEV_SWAP0;
        ts->tex_swap   = VGCX_TEV_SWAP0;
    }

    for (uint32_t r = 0; r < VGCX_MAX_TEV_REGS; ++r) {
        st->tev_reg[r][0] = st->tev_reg[r][1] = st->tev_reg[r][2] = st->tev_reg[r][3] = 0.0f;
    }
    for (uint32_t k = 0; k < VGCX_MAX_TEV_KCOLORS; ++k) {
        st->tev_kcolor[k][0] = st->tev_kcolor[k][1] = st->tev_kcolor[k][2] = st->tev_kcolor[k][3] = 1.0f;
    }
    for (uint32_t sw = 0; sw < VGCX_MAX_TEV_SWAP_TABLES; ++sw) {
        st->swap_table[sw][0] = VGCX_CH_RED;
        st->swap_table[sw][1] = VGCX_CH_GREEN;
        st->swap_table[sw][2] = VGCX_CH_BLUE;
        st->swap_table[sw][3] = VGCX_CH_ALPHA;
    }

    st->alpha_comp0 = VGCX_ALWAYS;
    st->alpha_ref0  = 0u;
    st->alpha_op    = VGCX_AOP_AND;
    st->alpha_comp1 = VGCX_ALWAYS;
    st->alpha_ref1  = 0u;

    st->z_enable          = true;
    st->z_func            = VGCX_LEQUAL;
    st->z_update          = true;
    st->z_comp_before_tex = true;
    st->ztex_op           = VGCX_ZT_DISABLE;
    st->ztex_fmt          = VGCX_TF_Z8;
    st->ztex_bias         = 0u;

    st->blend_mode       = VGCX_BM_NONE;
    st->blend_src        = VGCX_BL_SRCALPHA;
    st->blend_dst        = VGCX_BL_INVSRCALPHA;
    st->logic_op         = VGCX_LO_COPY;
    st->color_update     = true;
    st->alpha_update     = true;
    st->dst_alpha_enable = false;
    st->dst_alpha_val    = 255u;
    st->cull_mode        = VGCX_CULL_NONE;

    st->fog_type  = VGCX_FOG_NONE;
    st->fog_start = 0.0f;
    st->fog_end   = 1.0f;
    st->fog_near  = 0.1f;
    st->fog_far   = 100.0f;
    st->fog_color = (VgcxColor){ 0, 0, 0, 255 };

    st->line_width = 6u; /* 1.0 px in GX 1/6px units */
    st->point_size = 6u;

    memset(st->tluts, 0, sizeof(st->tluts));
    memset(st->bound_tex, 0, sizeof(st->bound_tex));
    memset(&st->layout, 0, sizeof(st->layout));
    for (uint32_t f = 0; f < VGCX_MAX_VTX_FMTS; ++f) {
        st->layout.vat[f][VGCX_VA_POS]  = (VgcxVatAttr){ VGCX_POS_XYZ,  VGCX_F32,   0u };
        st->layout.vat[f][VGCX_VA_NRM]  = (VgcxVatAttr){ VGCX_NRM_XYZ,  VGCX_F32,   0u };
        st->layout.vat[f][VGCX_VA_CLR0] = (VgcxVatAttr){ VGCX_CLR_RGBA, VGCX_RGBA8, 0u };
        st->layout.vat[f][VGCX_VA_CLR1] = (VgcxVatAttr){ VGCX_CLR_RGBA, VGCX_RGBA8, 0u };
        for (uint32_t t = 0; t < 8u; ++t) {
            st->layout.vat[f][VGCX_VA_TEX0 + t] = (VgcxVatAttr){ VGCX_TEX_ST, VGCX_F32, 0u };
        }
    }
#ifndef VITAGCX_HOST_ONLY
    st->shader_state_dirty = true;
    st->pipe_state_dirty   = true;
    st->cached_active_prog = NULL;
    st->cached_pipe        = NULL;
    st->last_bound_pipe    = NULL;
    st->hw_state_valid     = false;
    st->last_bound_vbo     = NULL;
    memset(st->last_bound_tex, 0, sizeof(st->last_bound_tex));
    st->last_frag_u_pipe   = NULL;
    st->frag_u_dirty       = true;
    st->proj_gen           = 1u;
    for (uint32_t i = 0; i < VGCX_MAX_POS_MTX; ++i) {
        st->pos_mtx_gen[i]  = 1u;
        st->mvp_proj_gen[i] = 0u;
        st->mvp_pos_gen[i]  = 0u;
    }
    st->u_dirty            = VGCX_UDIRTY_ALL;
#endif
}

/* =========================================================================
 * Projection & Matrix API
 * ========================================================================= */

void vgcx_mtx_perspective(VgxMtx44 out, float fov_y_deg, float aspect, float near_z, float far_z) {
    if (!out || aspect == 0.0f || near_z == far_z) return;
    memset(out, 0, sizeof(VgxMtx44));
    float rad = fov_y_deg * (float)(M_PI / 180.0) * 0.5f;
    float cot = 1.0f / tanf(rad);
    float inv_nf = 1.0f / (far_z - near_z);
    out[0][0] = cot / aspect;
    out[1][1] = cot;
    out[2][2] = -near_z * inv_nf;
    out[2][3] = -(far_z * near_z) * inv_nf;
    out[3][2] = -1.0f;
}

void vgcx_mtx_ortho(VgxMtx44 out, float top, float bottom, float left, float right, float near_z, float far_z) {
    if (!out || right == left || top == bottom || far_z == near_z) return;
    memset(out, 0, sizeof(VgxMtx44));
    out[0][0] =  2.0f / (right - left);
    out[0][3] = -(right + left) / (right - left);
    out[1][1] =  2.0f / (top - bottom);
    out[1][3] = -(top + bottom) / (top - bottom);
    out[2][2] = -1.0f / (far_z - near_z);
    out[2][3] = -far_z / (far_z - near_z);
    out[3][3] =  1.0f;
}

void vgcx_mtx_frustum(VgxMtx44 out, float top, float bottom, float left, float right, float near_z, float far_z) {
    if (!out || right == left || top == bottom || far_z == near_z) return;
    memset(out, 0, sizeof(VgxMtx44));
    float inv_nf = 1.0f / (far_z - near_z);
    out[0][0] = (2.0f * near_z) / (right - left);
    out[0][2] = (right + left) / (right - left);
    out[1][1] = (2.0f * near_z) / (top - bottom);
    out[1][2] = (top + bottom) / (top - bottom);
    out[2][2] = -near_z * inv_nf;
    out[2][3] = -(far_z * near_z) * inv_nf;
    out[3][2] = -1.0f;
}

void vgcx_set_projection(const VgxMtx44 mtx, VgcxProjectionType type) {
    if (!mtx) return;
    if (g_vgcx.proj_type == type && memcmp(g_vgcx.proj_gx, mtx, sizeof(VgxMtx44)) == 0) return;
    memcpy(g_vgcx.proj_gx, mtx, sizeof(VgxMtx44));
    vgcx_convert_projection_to_gxm(mtx, g_vgcx.proj_gxm);
    g_vgcx.proj_type = type;
#ifndef VITAGCX_HOST_ONLY
    g_vgcx.proj_gen++;
#endif
}

void vgcx_set_viewport(float left, float top, float wd, float ht, float nearz, float farz) {
    if (g_vgcx.vp_x == left && g_vgcx.vp_y == top && g_vgcx.vp_w == wd &&
        g_vgcx.vp_h == ht && g_vgcx.vp_near == nearz && g_vgcx.vp_far == farz) {
        return;
    }
    g_vgcx.vp_x    = left;
    g_vgcx.vp_y    = top;
    g_vgcx.vp_w    = wd;
    g_vgcx.vp_h    = ht;
    g_vgcx.vp_near = nearz;
    g_vgcx.vp_far  = farz;
    vgcx_apply_viewport_and_scissor();
}

void vgcx_set_scissor(uint32_t left, uint32_t top, uint32_t wd, uint32_t ht) {
    if (g_vgcx.sc_x == left && g_vgcx.sc_y == top && g_vgcx.sc_w == wd && g_vgcx.sc_h == ht) {
        return;
    }
    g_vgcx.sc_x = left;
    g_vgcx.sc_y = top;
    g_vgcx.sc_w = wd;
    g_vgcx.sc_h = ht;
    vgcx_apply_viewport_and_scissor();
}

void vgcx_set_scissor_box_offset(int32_t x_off, int32_t y_off) {
    if (g_vgcx.sc_ox == x_off && g_vgcx.sc_oy == y_off) return;
    g_vgcx.sc_ox = x_off;
    g_vgcx.sc_oy = y_off;
    vgcx_apply_viewport_and_scissor();
}

void vgcx_set_copy_clear(VgcxColor clear_clr, uint32_t clear_z) {
    g_vgcx.clear_color = clear_clr;
    g_vgcx.clear_z     = clear_z & 0x00FFFFFFu;
}

void vgcx_load_pos_mtx_imm(const VgxMtx34 mtx, uint32_t idx) {
    uint32_t slot = idx / 3u;
    if (!mtx || slot >= VGCX_MAX_POS_MTX) return;
    memcpy(g_vgcx.pos_mtx[slot], mtx, sizeof(VgxMtx34));
#ifndef VITAGCX_HOST_ONLY
    g_vgcx.pos_mtx_gen[slot]++;
#endif
    if (g_vgcx.texgen_pos_mtx_mask) VGCX_MARK_UDIRTY(VGCX_UDIRTY_TEXMTX);
}

void vgcx_load_nrm_mtx_imm(const VgxMtx34 mtx, uint32_t idx) {
    uint32_t slot = idx / 3u;
    if (!mtx || slot >= VGCX_MAX_POS_MTX) return;
    memcpy(g_vgcx.nrm_mtx[slot], mtx, sizeof(VgxMtx34));
}

void vgcx_set_current_mtx(uint32_t idx) {
    uint32_t slot = idx / 3u;
    if (slot < VGCX_MAX_POS_MTX) {
        g_vgcx.cur_mtx = (uint8_t)slot;
        g_vgcx.layout.default_pnmtx = (uint8_t)slot;
    }
}

void vgcx_load_tex_mtx_imm(const VgxMtx34 mtx, uint32_t idx, VgcxTexMtxType type) {
    if (!mtx) return;
    if (idx >= VGCX_TEXMTX0 && idx < VGCX_IDENTITY) {
        uint32_t slot = (idx - VGCX_TEXMTX0) / 3u;
        if (slot < VGCX_MAX_TEX_MTX) {
            memcpy(g_vgcx.tex_mtx[slot], mtx, sizeof(VgxMtx34));
            g_vgcx.tex_mtx_type[slot] = type;
            VGCX_MARK_UDIRTY(VGCX_UDIRTY_TEXMTX);
        }
    } else if (idx >= VGCX_PTTEXMTX0 && idx < VGCX_PTIDENTITY) {
        uint32_t slot = (idx - VGCX_PTTEXMTX0) / 3u;
        if (slot < VGCX_MAX_POST_TEX_MTX) {
            memcpy(g_vgcx.post_tex_mtx[slot], mtx, sizeof(VgxMtx34));
            VGCX_MARK_UDIRTY(VGCX_UDIRTY_POSTMTX);
        }
    }
}

/* =========================================================================
 * Lighting & Color Channels
 * ========================================================================= */

void vgcx_set_num_chans(uint8_t num_chans) {
    uint8_t nc = (num_chans <= VGCX_MAX_CHANS) ? num_chans : VGCX_MAX_CHANS;
    if (g_vgcx.num_chans != nc) {
        g_vgcx.num_chans = nc;
        VGCX_MARK_SHADER_DIRTY();
    }
}

void vgcx_set_chan_ctrl(VgcxChannelID chan, bool enable, VgcxColorSrc amb_src, VgcxColorSrc mat_src,
                       uint32_t light_mask, VgcxDiffuseFn diff_fn, VgcxAttnFn attn_fn) {
    VgcxChanCtrl ctrl = { enable, amb_src, mat_src, light_mask & 0xFFu, diff_fn, attn_fn };
    bool changed = false;
    switch (chan) {
    case VGCX_COLOR0:
        if (memcmp(&g_vgcx.color_ctrl[0], &ctrl, sizeof(ctrl)) != 0) { g_vgcx.color_ctrl[0] = ctrl; changed = true; }
        break;
    case VGCX_COLOR1:
        if (memcmp(&g_vgcx.color_ctrl[1], &ctrl, sizeof(ctrl)) != 0) { g_vgcx.color_ctrl[1] = ctrl; changed = true; }
        break;
    case VGCX_ALPHA0:
        if (memcmp(&g_vgcx.alpha_ctrl[0], &ctrl, sizeof(ctrl)) != 0) { g_vgcx.alpha_ctrl[0] = ctrl; changed = true; }
        break;
    case VGCX_ALPHA1:
        if (memcmp(&g_vgcx.alpha_ctrl[1], &ctrl, sizeof(ctrl)) != 0) { g_vgcx.alpha_ctrl[1] = ctrl; changed = true; }
        break;
    case VGCX_COLOR0A0:
        if (memcmp(&g_vgcx.color_ctrl[0], &ctrl, sizeof(ctrl)) != 0) { g_vgcx.color_ctrl[0] = ctrl; changed = true; }
        if (memcmp(&g_vgcx.alpha_ctrl[0], &ctrl, sizeof(ctrl)) != 0) { g_vgcx.alpha_ctrl[0] = ctrl; changed = true; }
        break;
    case VGCX_COLOR1A1:
        if (memcmp(&g_vgcx.color_ctrl[1], &ctrl, sizeof(ctrl)) != 0) { g_vgcx.color_ctrl[1] = ctrl; changed = true; }
        if (memcmp(&g_vgcx.alpha_ctrl[1], &ctrl, sizeof(ctrl)) != 0) { g_vgcx.alpha_ctrl[1] = ctrl; changed = true; }
        break;
    default: return;
    }
    if (changed) {
        VGCX_MARK_SHADER_DIRTY();
        VGCX_MARK_UDIRTY(VGCX_UDIRTY_LIGHTS);
    }
}

void vgcx_set_chan_amb_color(VgcxChannelID chan, VgcxColor color) {
    const float inv255 = 1.0f / 255.0f;
    switch (chan) {
    case VGCX_COLOR0:
        g_vgcx.chan_amb[0].r = color.r; g_vgcx.chan_amb[0].g = color.g; g_vgcx.chan_amb[0].b = color.b;
        g_vgcx.chan_amb_f[0][0] = color.r * inv255; g_vgcx.chan_amb_f[0][1] = color.g * inv255; g_vgcx.chan_amb_f[0][2] = color.b * inv255;
        break;
    case VGCX_ALPHA0:
        g_vgcx.chan_amb[0].a = color.a; g_vgcx.chan_amb_f[0][3] = color.a * inv255;
        break;
    case VGCX_COLOR0A0:
        g_vgcx.chan_amb[0] = color;
        g_vgcx.chan_amb_f[0][0] = color.r * inv255; g_vgcx.chan_amb_f[0][1] = color.g * inv255; g_vgcx.chan_amb_f[0][2] = color.b * inv255; g_vgcx.chan_amb_f[0][3] = color.a * inv255;
        break;
    case VGCX_COLOR1:
        g_vgcx.chan_amb[1].r = color.r; g_vgcx.chan_amb[1].g = color.g; g_vgcx.chan_amb[1].b = color.b;
        g_vgcx.chan_amb_f[1][0] = color.r * inv255; g_vgcx.chan_amb_f[1][1] = color.g * inv255; g_vgcx.chan_amb_f[1][2] = color.b * inv255;
        break;
    case VGCX_ALPHA1:
        g_vgcx.chan_amb[1].a = color.a; g_vgcx.chan_amb_f[1][3] = color.a * inv255;
        break;
    case VGCX_COLOR1A1:
        g_vgcx.chan_amb[1] = color;
        g_vgcx.chan_amb_f[1][0] = color.r * inv255; g_vgcx.chan_amb_f[1][1] = color.g * inv255; g_vgcx.chan_amb_f[1][2] = color.b * inv255; g_vgcx.chan_amb_f[1][3] = color.a * inv255;
        break;
    default: break;
    }
}

void vgcx_set_chan_mat_color(VgcxChannelID chan, VgcxColor color) {
    const float inv255 = 1.0f / 255.0f;
    switch (chan) {
    case VGCX_COLOR0:
        g_vgcx.chan_mat[0].r = color.r; g_vgcx.chan_mat[0].g = color.g; g_vgcx.chan_mat[0].b = color.b;
        g_vgcx.chan_mat_f[0][0] = color.r * inv255; g_vgcx.chan_mat_f[0][1] = color.g * inv255; g_vgcx.chan_mat_f[0][2] = color.b * inv255;
        break;
    case VGCX_ALPHA0:
        g_vgcx.chan_mat[0].a = color.a; g_vgcx.chan_mat_f[0][3] = color.a * inv255;
        break;
    case VGCX_COLOR0A0:
        g_vgcx.chan_mat[0] = color;
        g_vgcx.chan_mat_f[0][0] = color.r * inv255; g_vgcx.chan_mat_f[0][1] = color.g * inv255; g_vgcx.chan_mat_f[0][2] = color.b * inv255; g_vgcx.chan_mat_f[0][3] = color.a * inv255;
        break;
    case VGCX_COLOR1:
        g_vgcx.chan_mat[1].r = color.r; g_vgcx.chan_mat[1].g = color.g; g_vgcx.chan_mat[1].b = color.b;
        g_vgcx.chan_mat_f[1][0] = color.r * inv255; g_vgcx.chan_mat_f[1][1] = color.g * inv255; g_vgcx.chan_mat_f[1][2] = color.b * inv255;
        break;
    case VGCX_ALPHA1:
        g_vgcx.chan_mat[1].a = color.a; g_vgcx.chan_mat_f[1][3] = color.a * inv255;
        break;
    case VGCX_COLOR1A1:
        g_vgcx.chan_mat[1] = color;
        g_vgcx.chan_mat_f[1][0] = color.r * inv255; g_vgcx.chan_mat_f[1][1] = color.g * inv255; g_vgcx.chan_mat_f[1][2] = color.b * inv255; g_vgcx.chan_mat_f[1][3] = color.a * inv255;
        break;
    default: break;
    }
}

void vgcx_init_light_pos(VgcxLightObj *obj, float x, float y, float z) {
    if (!obj) return;
    obj->px = x; obj->py = y; obj->pz = z;
    obj->specular = false;
}

void vgcx_init_light_dir(VgcxLightObj *obj, float nx, float ny, float nz) {
    if (!obj) return;
    obj->dx = nx; obj->dy = ny; obj->dz = nz;
}

void vgcx_init_light_color(VgcxLightObj *obj, VgcxColor color) {
    if (!obj) return;
    obj->color = color;
}

void vgcx_init_light_attn(VgcxLightObj *obj, float a0, float a1, float a2, float k0, float k1, float k2) {
    if (!obj) return;
    obj->a0 = a0; obj->a1 = a1; obj->a2 = a2;
    obj->k0 = k0; obj->k1 = k1; obj->k2 = k2;
}

void vgcx_init_light_spot(VgcxLightObj *obj, float cutoff_deg, VgcxSpotFn spot_fn) {
    if (!obj) return;
    if (cutoff_deg <= 0.0f || cutoff_deg > 90.0f || spot_fn == VGCX_SP_OFF) {
        obj->a0 = 1.0f; obj->a1 = 0.0f; obj->a2 = 0.0f;
        return;
    }
    float cr = cosf(cutoff_deg * (float)(M_PI / 180.0));
    float d  = 1.0f - cr;
    if (d < 1e-6f) d = 1e-6f;
    switch (spot_fn) {
    case VGCX_SP_FLAT:
        obj->a0 = -1000.0f * cr; obj->a1 = 1000.0f; obj->a2 = 0.0f; break;
    case VGCX_SP_COS:
        obj->a0 = -cr / d; obj->a1 = 1.0f / d; obj->a2 = 0.0f; break;
    case VGCX_SP_COS2:
        obj->a0 = 0.0f; obj->a1 = -cr / d; obj->a2 = 1.0f / d; break;
    case VGCX_SP_SHARP:
        obj->a0 = cr * (cr - 2.0f) / (d * d);
        obj->a1 = 2.0f / (d * d);
        obj->a2 = -1.0f / (d * d);
        break;
    case VGCX_SP_RING1:
        obj->a0 = -4.0f * cr / (d * d);
        obj->a1 = 4.0f * (1.0f + cr) / (d * d);
        obj->a2 = -4.0f / (d * d);
        break;
    case VGCX_SP_RING2:
        obj->a0 = 1.0f - 2.0f * cr * cr / (d * d);
        obj->a1 = 4.0f * cr / (d * d);
        obj->a2 = -2.0f / (d * d);
        break;
    default:
        obj->a0 = 1.0f; obj->a1 = 0.0f; obj->a2 = 0.0f; break;
    }
}

void vgcx_init_light_dist_attn(VgcxLightObj *obj, float ref_dist, float ref_bright, VgcxDistAttnFn dist_fn) {
    if (!obj) return;
    if (ref_dist <= 0.0f || ref_bright <= 0.0f || ref_bright >= 1.0f || dist_fn == VGCX_DA_OFF) {
        obj->k0 = 1.0f; obj->k1 = 0.0f; obj->k2 = 0.0f;
        return;
    }
    switch (dist_fn) {
    case VGCX_DA_GENTLE:
        obj->k0 = 1.0f;
        obj->k1 = (1.0f - ref_bright) / (ref_bright * ref_dist);
        obj->k2 = 0.0f;
        break;
    case VGCX_DA_MEDIUM:
        obj->k0 = 1.0f;
        obj->k1 = 0.5f * (1.0f - ref_bright) / (ref_bright * ref_dist);
        obj->k2 = 0.5f * (1.0f - ref_bright) / (ref_bright * ref_dist * ref_dist);
        break;
    case VGCX_DA_STEEP:
        obj->k0 = 1.0f;
        obj->k1 = 0.0f;
        obj->k2 = (1.0f - ref_bright) / (ref_bright * ref_dist * ref_dist);
        break;
    default:
        obj->k0 = 1.0f; obj->k1 = 0.0f; obj->k2 = 0.0f;
        break;
    }
}

void vgcx_init_specular_dir(VgcxLightObj *obj, float nx, float ny, float nz) {
    if (!obj) return;
    float hx = -nx;
    float hy = -ny;
    float hz = -nz + 1.0f;
    float len = sqrtf(hx * hx + hy * hy + hz * hz);
    if (len > 1e-6f) { hx /= len; hy /= len; hz /= len; }
    obj->px = -nx; obj->py = -ny; obj->pz = -nz;
    obj->dx = hx;  obj->dy = hy;  obj->dz = hz;
    obj->specular = true;
}

void vgcx_init_light_shininess(VgcxLightObj *obj, float shininess) {
    if (!obj) return;
    obj->a0 = 0.0f;
    obj->a1 = 0.0f;
    obj->a2 = 1.0f;
    obj->k0 = 0.0f;
    obj->k1 = 1.0f - shininess * 0.5f;
    obj->k2 = shininess * 0.5f;
    obj->specular = true;
}

void vgcx_load_light_obj_imm(const VgcxLightObj *obj, VgcxLightID light) {
    if (!obj) return;
    for (uint32_t i = 0; i < VGCX_MAX_LIGHTS; ++i) {
        if ((uint32_t)light == (1u << i)) {
            const float inv255 = 1.0f / 255.0f;
            g_vgcx.lights[i] = *obj;
            g_vgcx.light_col_f[i][0] = (float)obj->color.r * inv255;
            g_vgcx.light_col_f[i][1] = (float)obj->color.g * inv255;
            g_vgcx.light_col_f[i][2] = (float)obj->color.b * inv255;
            g_vgcx.light_col_f[i][3] = (float)obj->color.a * inv255;
            VGCX_MARK_UDIRTY(VGCX_UDIRTY_LIGHTS);
            return;
        }
    }
}

/* =========================================================================
 * TexCoord Generation & TEV
 * ========================================================================= */

void vgcx_set_num_tex_gens(uint8_t num_tex_gens) {
    uint8_t nt = (num_tex_gens <= VGCX_MAX_TEX_COORDS) ? num_tex_gens : VGCX_MAX_TEX_COORDS;
    if (g_vgcx.num_tex_gens != nt) {
        g_vgcx.num_tex_gens = nt;
        VGCX_MARK_SHADER_DIRTY();
        VGCX_MARK_UDIRTY(VGCX_UDIRTY_TEXGEN | VGCX_UDIRTY_TEXMTX | VGCX_UDIRTY_POSTMTX);
    }
}

void vgcx_set_tex_coord_gen2(VgcxTexCoordID dst_coord, VgcxTexGenType func, VgcxTexGenSrc src_param,
                            uint32_t mtx, bool normalize, uint32_t postmtx) {
    if ((uint32_t)dst_coord >= VGCX_MAX_TEX_COORDS) return;
    VgcxTexGenState *tg = &g_vgcx.texgen[dst_coord];
    bool old_id = (tg->mtx == VGCX_IDENTITY);
    bool new_id = (mtx == VGCX_IDENTITY);
    bool old_dp = (tg->postmtx >= VGCX_PTTEXMTX0 && tg->postmtx < VGCX_PTIDENTITY);
    bool new_dp = (postmtx >= VGCX_PTTEXMTX0 && postmtx < VGCX_PTIDENTITY);
    if (tg->func != func || tg->src != src_param || old_id != new_id ||
        old_dp != new_dp || (new_dp && tg->normalize != normalize)) {
        VGCX_MARK_SHADER_DIRTY();
    }
    if (tg->func != func || tg->src != src_param || tg->normalize != normalize) {
        VGCX_MARK_UDIRTY(VGCX_UDIRTY_TEXGEN);
    }
    if (tg->mtx != mtx) VGCX_MARK_UDIRTY(VGCX_UDIRTY_TEXMTX);
    if (tg->postmtx != postmtx) VGCX_MARK_UDIRTY(VGCX_UDIRTY_POSTMTX);
    tg->func      = func;
    tg->src       = src_param;
    tg->mtx       = mtx;
    tg->normalize = normalize;
    tg->postmtx   = postmtx;
    if (mtx < VGCX_TEXMTX0) g_vgcx.texgen_pos_mtx_mask |= (uint8_t)(1u << dst_coord);
    else                    g_vgcx.texgen_pos_mtx_mask &= (uint8_t)~(1u << dst_coord);
}

void vgcx_set_tex_coord_scale_manually(VgcxTexCoordID coord, bool enable, uint16_t s_scale, uint16_t t_scale) {
    if ((uint32_t)coord >= VGCX_MAX_TEX_COORDS) return;
    uint16_t ss = s_scale ? s_scale : 1u;
    uint16_t ts = t_scale ? t_scale : 1u;
    if (g_vgcx.texgen[coord].manual_scale != enable) VGCX_MARK_SHADER_DIRTY();
    g_vgcx.texgen[coord].manual_scale = enable;
    g_vgcx.texgen[coord].s_scale      = ss;
    g_vgcx.texgen[coord].t_scale      = ts;
    g_vgcx.texgen_inv_s[coord]        = enable ? (1.0f / (float)ss) : 1.0f;
    g_vgcx.texgen_inv_t[coord]        = enable ? (1.0f / (float)ts) : 1.0f;
    VGCX_MARK_UDIRTY(VGCX_UDIRTY_TEXGEN);
}

void vgcx_set_num_tev_stages(uint8_t num_stages) {
    if (num_stages == 0u) num_stages = 1u;
    if (num_stages > VGCX_MAX_TEV_STAGES) num_stages = VGCX_MAX_TEV_STAGES;
    if (g_vgcx.num_tev_stages != num_stages) {
        g_vgcx.num_tev_stages = num_stages;
        VGCX_MARK_SHADER_DIRTY();
        VGCX_MARK_UDIRTY(VGCX_UDIRTY_KCOL);
    }
}

void vgcx_set_tev_op(VgcxTevStageID stage, VgcxTevMode mode) {
    if ((uint32_t)stage >= VGCX_MAX_TEV_STAGES) return;
    VgcxTevColorArg carg = (stage == VGCX_TEVSTAGE0) ? VGCX_CC_RASC : VGCX_CC_CPREV;
    VgcxTevAlphaArg aarg = (stage == VGCX_TEVSTAGE0) ? VGCX_CA_RASA : VGCX_CA_APREV;

    switch (mode) {
    case VGCX_MODULATE:
        vgcx_set_tev_color_in(stage, VGCX_CC_ZERO, VGCX_CC_TEXC, carg, VGCX_CC_ZERO);
        vgcx_set_tev_alpha_in(stage, VGCX_CA_ZERO, VGCX_CA_TEXA, aarg, VGCX_CA_ZERO);
        break;
    case VGCX_DECAL:
        vgcx_set_tev_color_in(stage, carg, VGCX_CC_TEXC, VGCX_CC_TEXA, VGCX_CC_ZERO);
        vgcx_set_tev_alpha_in(stage, VGCX_CA_ZERO, VGCX_CA_ZERO, VGCX_CA_ZERO, aarg);
        break;
    case VGCX_BLEND:
        vgcx_set_tev_color_in(stage, carg, VGCX_CC_ONE, VGCX_CC_TEXC, VGCX_CC_ZERO);
        vgcx_set_tev_alpha_in(stage, VGCX_CA_ZERO, VGCX_CA_TEXA, aarg, VGCX_CA_ZERO);
        break;
    case VGCX_REPLACE:
        vgcx_set_tev_color_in(stage, VGCX_CC_ZERO, VGCX_CC_ZERO, VGCX_CC_ZERO, VGCX_CC_TEXC);
        vgcx_set_tev_alpha_in(stage, VGCX_CA_ZERO, VGCX_CA_ZERO, VGCX_CA_ZERO, VGCX_CA_TEXA);
        break;
    case VGCX_PASSCLR:
    default:
        vgcx_set_tev_color_in(stage, VGCX_CC_ZERO, VGCX_CC_ZERO, VGCX_CC_ZERO, carg);
        vgcx_set_tev_alpha_in(stage, VGCX_CA_ZERO, VGCX_CA_ZERO, VGCX_CA_ZERO, aarg);
        break;
    }
    vgcx_set_tev_color_op(stage, VGCX_TEV_ADD, VGCX_TB_ZERO, VGCX_CS_SCALE_1, true, VGCX_TEVPREV);
    vgcx_set_tev_alpha_op(stage, VGCX_TEV_ADD, VGCX_TB_ZERO, VGCX_CS_SCALE_1, true, VGCX_TEVPREV);
}

void vgcx_set_tev_order(VgcxTevStageID stage, VgcxTexCoordID coord, VgcxTexMapID map, VgcxChannelID color) {
    if ((uint32_t)stage >= VGCX_MAX_TEV_STAGES) return;
    VgcxTevStageState *ts = &g_vgcx.tev[stage];
    if (ts->coord != coord || ts->map != map || ts->chan != color) {
        ts->coord = coord;
        ts->map   = map;
        ts->chan  = color;
        VGCX_MARK_SHADER_DIRTY();
    }
}

void vgcx_set_tev_color_in(VgcxTevStageID stage, VgcxTevColorArg a, VgcxTevColorArg b,
                          VgcxTevColorArg c, VgcxTevColorArg d) {
    if ((uint32_t)stage >= VGCX_MAX_TEV_STAGES) return;
    VgcxTevStageState *ts = &g_vgcx.tev[stage];
    if (ts->c_in[0] != a || ts->c_in[1] != b || ts->c_in[2] != c || ts->c_in[3] != d) {
        ts->c_in[0] = a;
        ts->c_in[1] = b;
        ts->c_in[2] = c;
        ts->c_in[3] = d;
        VGCX_MARK_SHADER_DIRTY();
    }
}

void vgcx_set_tev_color_op(VgcxTevStageID stage, VgcxTevOp op, VgcxTevBias bias, VgcxTevScale scale,
                          bool clamp, VgcxTevRegID out_reg) {
    if ((uint32_t)stage >= VGCX_MAX_TEV_STAGES) return;
    VgcxTevStageState *ts = &g_vgcx.tev[stage];
    if (ts->c_op != op || ts->c_bias != bias || ts->c_scale != scale || ts->c_clamp != clamp || ts->c_reg != out_reg) {
        ts->c_op    = op;
        ts->c_bias  = bias;
        ts->c_scale = scale;
        ts->c_clamp = clamp;
        ts->c_reg   = out_reg;
        VGCX_MARK_SHADER_DIRTY();
    }
}

void vgcx_set_tev_alpha_in(VgcxTevStageID stage, VgcxTevAlphaArg a, VgcxTevAlphaArg b,
                          VgcxTevAlphaArg c, VgcxTevAlphaArg d) {
    if ((uint32_t)stage >= VGCX_MAX_TEV_STAGES) return;
    VgcxTevStageState *ts = &g_vgcx.tev[stage];
    if (ts->a_in[0] != a || ts->a_in[1] != b || ts->a_in[2] != c || ts->a_in[3] != d) {
        ts->a_in[0] = a;
        ts->a_in[1] = b;
        ts->a_in[2] = c;
        ts->a_in[3] = d;
        VGCX_MARK_SHADER_DIRTY();
    }
}

void vgcx_set_tev_alpha_op(VgcxTevStageID stage, VgcxTevOp op, VgcxTevBias bias, VgcxTevScale scale,
                          bool clamp, VgcxTevRegID out_reg) {
    if ((uint32_t)stage >= VGCX_MAX_TEV_STAGES) return;
    VgcxTevStageState *ts = &g_vgcx.tev[stage];
    if (ts->a_op != op || ts->a_bias != bias || ts->a_scale != scale || ts->a_clamp != clamp || ts->a_reg != out_reg) {
        ts->a_op    = op;
        ts->a_bias  = bias;
        ts->a_scale = scale;
        ts->a_clamp = clamp;
        ts->a_reg   = out_reg;
        VGCX_MARK_SHADER_DIRTY();
    }
}

void vgcx_set_tev_color(VgcxTevRegID reg, VgcxColor color) {
    if ((uint32_t)reg >= VGCX_MAX_TEV_REGS) return;
    float r = (float)color.r * (1.0f / 255.0f);
    float g = (float)color.g * (1.0f / 255.0f);
    float b = (float)color.b * (1.0f / 255.0f);
    float a = (float)color.a * (1.0f / 255.0f);
    if (g_vgcx.tev_reg[reg][0] == r && g_vgcx.tev_reg[reg][1] == g &&
        g_vgcx.tev_reg[reg][2] == b && g_vgcx.tev_reg[reg][3] == a) return;
    g_vgcx.tev_reg[reg][0] = r;
    g_vgcx.tev_reg[reg][1] = g;
    g_vgcx.tev_reg[reg][2] = b;
    g_vgcx.tev_reg[reg][3] = a;
    VGCX_MARK_FRAG_UDIRTY();
}

void vgcx_set_tev_color_s10(VgcxTevRegID reg, VgcxColorS10 color) {
    if ((uint32_t)reg >= VGCX_MAX_TEV_REGS) return;
    float r = (float)color.r * (1.0f / 255.0f);
    float g = (float)color.g * (1.0f / 255.0f);
    float b = (float)color.b * (1.0f / 255.0f);
    float a = (float)color.a * (1.0f / 255.0f);
    if (g_vgcx.tev_reg[reg][0] == r && g_vgcx.tev_reg[reg][1] == g &&
        g_vgcx.tev_reg[reg][2] == b && g_vgcx.tev_reg[reg][3] == a) return;
    g_vgcx.tev_reg[reg][0] = r;
    g_vgcx.tev_reg[reg][1] = g;
    g_vgcx.tev_reg[reg][2] = b;
    g_vgcx.tev_reg[reg][3] = a;
    VGCX_MARK_FRAG_UDIRTY();
}

void vgcx_set_tev_kcolor(VgcxTevKColorID id, VgcxColor color) {
    if ((uint32_t)id >= VGCX_MAX_TEV_KCOLORS) return;
    float r = (float)color.r * (1.0f / 255.0f);
    float g = (float)color.g * (1.0f / 255.0f);
    float b = (float)color.b * (1.0f / 255.0f);
    float a = (float)color.a * (1.0f / 255.0f);
    if (g_vgcx.tev_kcolor[id][0] == r && g_vgcx.tev_kcolor[id][1] == g &&
        g_vgcx.tev_kcolor[id][2] == b && g_vgcx.tev_kcolor[id][3] == a) return;
    g_vgcx.tev_kcolor[id][0] = r;
    g_vgcx.tev_kcolor[id][1] = g;
    g_vgcx.tev_kcolor[id][2] = b;
    g_vgcx.tev_kcolor[id][3] = a;
    VGCX_MARK_UDIRTY(VGCX_UDIRTY_KCOL);
    VGCX_MARK_FRAG_UDIRTY();
}

void vgcx_set_tev_kcolor_sel(VgcxTevStageID stage, VgcxTevKColorSel sel) {
    if ((uint32_t)stage < VGCX_MAX_TEV_STAGES && g_vgcx.tev[stage].kcolor_sel != sel) {
        g_vgcx.tev[stage].kcolor_sel = sel;
        VGCX_MARK_UDIRTY(VGCX_UDIRTY_KCOL);
        VGCX_MARK_FRAG_UDIRTY();
    }
}

void vgcx_set_tev_kalpha_sel(VgcxTevStageID stage, VgcxTevKAlphaSel sel) {
    if ((uint32_t)stage < VGCX_MAX_TEV_STAGES && g_vgcx.tev[stage].kalpha_sel != sel) {
        g_vgcx.tev[stage].kalpha_sel = sel;
        VGCX_MARK_UDIRTY(VGCX_UDIRTY_KCOL);
        VGCX_MARK_FRAG_UDIRTY();
    }
}

void vgcx_set_tev_swap_mode(VgcxTevStageID stage, VgcxTevSwapSel ras_sel, VgcxTevSwapSel tex_sel) {
    if ((uint32_t)stage >= VGCX_MAX_TEV_STAGES) return;
    if (g_vgcx.tev[stage].ras_swap != ras_sel || g_vgcx.tev[stage].tex_swap != tex_sel) {
        g_vgcx.tev[stage].ras_swap = ras_sel;
        g_vgcx.tev[stage].tex_swap = tex_sel;
        VGCX_MARK_SHADER_DIRTY();
    }
}

void vgcx_set_tev_swap_mode_table(VgcxTevSwapSel table, VgcxTevColorChan r, VgcxTevColorChan g,
                                 VgcxTevColorChan b, VgcxTevColorChan a) {
    if ((uint32_t)table >= VGCX_MAX_TEV_SWAP_TABLES) return;
    uint8_t *t = g_vgcx.swap_table[table];
    if (t[0] != (uint8_t)r || t[1] != (uint8_t)g || t[2] != (uint8_t)b || t[3] != (uint8_t)a) {
        t[0] = (uint8_t)r;
        t[1] = (uint8_t)g;
        t[2] = (uint8_t)b;
        t[3] = (uint8_t)a;
        VGCX_MARK_SHADER_DIRTY();
    }
}

/* =========================================================================
 * Pixel Engine State
 * ========================================================================= */

void vgcx_set_alpha_compare(VgcxCompare comp0, uint8_t ref0, VgcxAlphaOp op,
                           VgcxCompare comp1, uint8_t ref1) {
    if (g_vgcx.alpha_comp0 == comp0 && g_vgcx.alpha_ref0 == ref0 &&
        g_vgcx.alpha_op == op && g_vgcx.alpha_comp1 == comp1 && g_vgcx.alpha_ref1 == ref1) {
        return;
    }
    if (g_vgcx.alpha_comp0 != comp0 || g_vgcx.alpha_op != op || g_vgcx.alpha_comp1 != comp1) {
        VGCX_MARK_SHADER_DIRTY();
    }
    g_vgcx.alpha_comp0   = comp0;
    g_vgcx.alpha_ref0    = ref0;
    g_vgcx.alpha_op      = op;
    g_vgcx.alpha_comp1   = comp1;
    g_vgcx.alpha_ref1    = ref1;
    g_vgcx.alpha_ref_f[0] = (float)ref0 * (1.0f / 255.0f);
    g_vgcx.alpha_ref_f[1] = (float)ref1 * (1.0f / 255.0f);
    VGCX_MARK_UDIRTY(VGCX_UDIRTY_ALPHA);
    VGCX_MARK_FRAG_UDIRTY();
}

void vgcx_set_z_mode(bool compare_enable, VgcxCompare func, bool update_enable) {
    g_vgcx.z_enable = compare_enable;
    g_vgcx.z_func   = func;
    g_vgcx.z_update = update_enable;
}

void vgcx_set_z_comp_loc(bool before_tex) {
    g_vgcx.z_comp_before_tex = before_tex;
}

void vgcx_set_z_texture(VgcxZTexOp op, VgcxTexFmt fmt, uint32_t bias) {
    uint32_t b24 = bias & 0x00FFFFFFu;
    if (g_vgcx.ztex_op == op && g_vgcx.ztex_fmt == fmt && g_vgcx.ztex_bias == b24) return;
    if (g_vgcx.ztex_op != op) VGCX_MARK_SHADER_DIRTY();
    g_vgcx.ztex_op   = op;
    g_vgcx.ztex_fmt  = fmt;
    g_vgcx.ztex_bias = b24;
    VGCX_MARK_FRAG_UDIRTY();
}

void vgcx_set_blend_mode(VgcxBlendMode type, VgcxBlendFactor src_factor,
                        VgcxBlendFactor dst_factor, VgcxLogicOp op) {
    if (g_vgcx.blend_mode != type || g_vgcx.blend_src != src_factor ||
        g_vgcx.blend_dst != dst_factor || g_vgcx.logic_op != op) {
        bool old_sa = vgcx_blend_uses_src_alpha(g_vgcx.blend_mode, g_vgcx.blend_src, g_vgcx.blend_dst);
        bool new_sa = vgcx_blend_uses_src_alpha(type, src_factor, dst_factor);
        g_vgcx.blend_mode = type;
        g_vgcx.blend_src  = src_factor;
        g_vgcx.blend_dst  = dst_factor;
        g_vgcx.logic_op   = op;
        VGCX_MARK_PIPE_DIRTY();
        if (g_vgcx.dst_alpha_enable && old_sa != new_sa) VGCX_MARK_SHADER_DIRTY();
    }
}

void vgcx_set_color_update(bool enable) {
    if (g_vgcx.color_update != enable) {
        g_vgcx.color_update = enable;
        VGCX_MARK_PIPE_DIRTY();
    }
}

void vgcx_set_alpha_update(bool enable) {
    if (g_vgcx.alpha_update != enable) {
        g_vgcx.alpha_update = enable;
        VGCX_MARK_PIPE_DIRTY();
    }
}

void vgcx_set_dst_alpha(bool enable, uint8_t alpha) {
    if (g_vgcx.dst_alpha_enable == enable && g_vgcx.dst_alpha_val == alpha) return;
    if (g_vgcx.dst_alpha_enable != enable) VGCX_MARK_SHADER_DIRTY();
    g_vgcx.dst_alpha_enable = enable;
    g_vgcx.dst_alpha_val    = alpha;
    VGCX_MARK_FRAG_UDIRTY();
}

void vgcx_set_cull_mode(VgcxCullMode mode) { g_vgcx.cull_mode = mode; }

void vgcx_set_fog(VgcxFogType type, float startz, float endz, float nearz, float farz, VgcxColor color) {
    if (g_vgcx.fog_type == type && g_vgcx.fog_start == startz && g_vgcx.fog_end == endz &&
        g_vgcx.fog_near == nearz && g_vgcx.fog_far == farz &&
        g_vgcx.fog_color.r == color.r && g_vgcx.fog_color.g == color.g &&
        g_vgcx.fog_color.b == color.b && g_vgcx.fog_color.a == color.a) {
        return;
    }
    if (g_vgcx.fog_type != type) VGCX_MARK_SHADER_DIRTY();
    g_vgcx.fog_type  = type;
    g_vgcx.fog_start = startz;
    g_vgcx.fog_end   = endz;
    g_vgcx.fog_near  = nearz;
    g_vgcx.fog_far   = farz;
    g_vgcx.fog_color = color;
    float range = endz - startz;
    g_vgcx.fog_inv_range  = (fabsf(range) > 1e-6f) ? (1.0f / range) : 0.0f;
    g_vgcx.fog_color_f[0] = (float)color.r * (1.0f / 255.0f);
    g_vgcx.fog_color_f[1] = (float)color.g * (1.0f / 255.0f);
    g_vgcx.fog_color_f[2] = (float)color.b * (1.0f / 255.0f);
    g_vgcx.fog_color_f[3] = (float)color.a * (1.0f / 255.0f);
    VGCX_MARK_UDIRTY(VGCX_UDIRTY_FOG);
    VGCX_MARK_FRAG_UDIRTY();
}

void vgcx_set_line_width(uint8_t width, uint32_t tex_offsets) {
    (void)tex_offsets;
    g_vgcx.line_width = width ? width : 6u;
}

void vgcx_set_point_size(uint8_t point_size, uint32_t tex_offsets) {
    (void)tex_offsets;
    g_vgcx.point_size = point_size ? point_size : 6u;
}

/* =========================================================================
 * Texture & TLUT Object Setup
 * ========================================================================= */

void vgcx_init_tex_obj(VgcxTexObj *obj, const void *image_ptr, uint16_t width, uint16_t height,
                      VgcxTexFmt format, VgcxTexWrapMode wrap_s, VgcxTexWrapMode wrap_t, bool mipmap) {
    if (!obj) return;
    memset(obj, 0, sizeof(*obj));
    obj->data     = image_ptr;
    obj->width    = width;
    obj->height   = height;
    obj->format   = format;
    obj->wrap_s   = wrap_s;
    obj->wrap_t   = wrap_t;
    obj->min_filt = mipmap ? VGCX_LIN_MIP_LIN : VGCX_LINEAR;
    obj->mag_filt = VGCX_LINEAR;
    obj->mipmap   = mipmap;
}

void vgcx_init_tex_obj_ci(VgcxTexObj *obj, const void *image_ptr, uint16_t width, uint16_t height,
                         VgcxTexFmt format, VgcxTexWrapMode wrap_s, VgcxTexWrapMode wrap_t,
                         bool mipmap, uint32_t tlut_name) {
    vgcx_init_tex_obj(obj, image_ptr, width, height, format, wrap_s, wrap_t, mipmap);
    if (obj) obj->tlut_name = tlut_name;
}

void vgcx_init_tex_obj_lod(VgcxTexObj *obj, VgcxTexFilter min_filt, VgcxTexFilter mag_filt,
                          float min_lod, float max_lod, float lod_bias,
                          bool bias_clamp, bool do_edge_lod, VgcxAnisotropy max_aniso) {
    if (!obj) return;
    obj->min_filt   = min_filt;
    obj->mag_filt   = mag_filt;
    obj->min_lod    = min_lod;
    obj->max_lod    = max_lod;
    obj->lod_bias   = lod_bias;
    obj->bias_clamp = bias_clamp;
    obj->edge_lod   = do_edge_lod;
    obj->max_aniso  = max_aniso;
}

void vgcx_init_tlut_obj(VgcxTlutObj *obj, const void *lut_ptr, VgcxTlutFmt fmt, uint16_t num_entries) {
    if (!obj) return;
    obj->data        = lut_ptr;
    obj->format      = fmt;
    obj->num_entries = num_entries;
}

void vgcx_load_tlut(const VgcxTlutObj *obj, uint32_t tlut_name) {
    if (!obj || tlut_name >= VGCX_MAX_TLUTS) return;
    VgcxTlutSlot *slot = &g_vgcx.tluts[tlut_name];
    slot->data        = obj->data;
    slot->format      = obj->format;
    slot->num_entries = obj->num_entries;
    slot->hash        = vgcx_tex_hash_bytes(obj->data, (size_t)obj->num_entries * 2u) ^
                        ((uint64_t)obj->format << 56);
    uint32_t n = obj->num_entries < 256u ? obj->num_entries : 256u;
    if (obj->data && n > 0u) {
        vgcx_tex_decode_tlut_rgba8(obj->data, obj->format, n, slot->rgba);
        slot->valid = true;
    } else {
        slot->valid = false;
    }
}

void vgcx_load_tex_obj(const VgcxTexObj *obj, VgcxTexMapID id) {
    if (!obj || (uint32_t)id >= VGCX_MAX_TEX_MAPS) return;
    g_vgcx.bound_tex[id].obj   = *obj;
    g_vgcx.bound_tex[id].valid = true;
#ifndef VITAGCX_HOST_ONLY
    g_vgcx.last_bound_tex[id]  = NULL;
#endif
}

void vgcx_set_tex_copy_src(uint16_t left, uint16_t top, uint16_t wd, uint16_t ht) {
    g_vgcx.copy_src_x = left;
    g_vgcx.copy_src_y = top;
    g_vgcx.copy_src_w = wd;
    g_vgcx.copy_src_h = ht;
}

void vgcx_set_tex_copy_dst(uint16_t wd, uint16_t ht, VgcxTexFmt fmt, bool mipmap) {
    g_vgcx.copy_dst_w      = wd;
    g_vgcx.copy_dst_h      = ht;
    g_vgcx.copy_dst_fmt    = fmt;
    g_vgcx.copy_dst_mipmap = mipmap;
}

/* =========================================================================
 * Vertex Descriptor & Immediate-Mode Builder
 * ========================================================================= */

void vgcx_clear_vtx_desc(void) {
    memset(g_vgcx.layout.vcd, 0, sizeof(g_vgcx.layout.vcd));
}

void vgcx_set_vtx_desc(VgcxAttr attr, VgcxAttrType type) {
    if ((uint32_t)attr < VGCX_MAX_VTX_ATTRS) {
        g_vgcx.layout.vcd[attr] = type;
    }
}

void vgcx_set_vtx_attr_fmt(VgcxVtxFmt vtxfmt, VgcxAttr attr, VgcxCompCnt cnt, VgcxCompType type, uint8_t frac) {
    if ((uint32_t)vtxfmt >= VGCX_MAX_VTX_FMTS || (uint32_t)attr >= VGCX_MAX_VTX_ATTRS) return;
    g_vgcx.layout.vat[vtxfmt][attr] = (VgcxVatAttr){ cnt, type, frac };
}

void vgcx_set_array(VgcxAttr attr, const void *base_ptr, uint8_t stride) {
    if ((uint32_t)attr >= VGCX_MAX_VTX_ATTRS) return;
    g_vgcx.layout.arrays[attr]  = base_ptr;
    g_vgcx.layout.strides[attr] = stride;
}

static void imm_commit_current(void) {
    if (!g_vgcx.imm_cur_started) return;
    if (g_vgcx.imm_count < g_vgcx.imm_capacity && g_vgcx.imm_verts) {
        g_vgcx.imm_verts[g_vgcx.imm_count++] = g_vgcx.imm_cur;
    }
    g_vgcx.imm_cur_started = false;
}

static void imm_start_vertex(void) {
    imm_commit_current();
    memset(&g_vgcx.imm_cur, 0, sizeof(g_vgcx.imm_cur));
    g_vgcx.imm_cur.nrm[2]  = 1.0f;
    g_vgcx.imm_cur.col0[0] = g_vgcx.imm_cur.col0[1] = g_vgcx.imm_cur.col0[2] = g_vgcx.imm_cur.col0[3] = 255u;
    g_vgcx.imm_cur.col1[0] = g_vgcx.imm_cur.col1[1] = g_vgcx.imm_cur.col1[2] = g_vgcx.imm_cur.col1[3] = 255u;
    g_vgcx.imm_cur.pnmtx   = g_vgcx.cur_mtx;
    g_vgcx.imm_cur.texmtx[0] = g_vgcx.imm_cur.texmtx[1] = g_vgcx.imm_cur.texmtx[2] = g_vgcx.imm_cur.texmtx[3] = 0xFFu;
    g_vgcx.imm_cur_started = true;
    g_vgcx.imm_cur_has_pos = false;
    g_vgcx.imm_clr_cursor  = 0u;
    g_vgcx.imm_tex_cursor  = 0u;
}

void vgcx_begin(VgcxPrimitive prim, VgcxVtxFmt vtxfmt, uint16_t nverts) {
    if (nverts > g_vgcx.imm_capacity) {
        VgcxVertex *nv = (VgcxVertex *)realloc(g_vgcx.imm_verts, (size_t)nverts * sizeof(VgcxVertex));
        if (!nv) {
            g_vgcx.imm_active      = false;
            g_vgcx.imm_expected    = 0u;
            g_vgcx.imm_count       = 0u;
            g_vgcx.imm_cur_started = false;
            g_vgcx.imm_cur_has_pos = false;
            return;
        }
        g_vgcx.imm_verts    = nv;
        g_vgcx.imm_capacity = nverts;
    }
    g_vgcx.imm_active      = true;
    g_vgcx.imm_prim        = prim;
    g_vgcx.imm_fmt         = vtxfmt;
    g_vgcx.imm_expected    = nverts;
    g_vgcx.imm_count       = 0u;
    g_vgcx.imm_cur_started = false;
    g_vgcx.imm_cur_has_pos = false;
}

void vgcx_end(void) {
    if (!g_vgcx.imm_active) return;
    imm_commit_current();
    g_vgcx.imm_active = false;
    if (g_vgcx.imm_count == 0u || !g_vgcx.imm_verts) return;

    uint32_t needed = vgcx_dl_triangulate(g_vgcx.imm_prim, g_vgcx.imm_count, NULL, 0u);
    if (needed == 0u) return;

    uint16_t stack_idx[1024];
    uint16_t *idx = (needed <= 1024u) ? stack_idx : (uint16_t *)malloc((size_t)needed * sizeof(uint16_t));
    if (!idx) return;
    vgcx_dl_triangulate(g_vgcx.imm_prim, g_vgcx.imm_count, idx, needed);
    vgcx_submit_primitive(g_vgcx.imm_prim, g_vgcx.imm_verts, g_vgcx.imm_count, idx, needed);
    if (idx != stack_idx) free(idx);
}

void vgcx_matrix_index_1u8(uint8_t idx) {
    if (!g_vgcx.imm_active) return;
    /* PNMTXIDX is always the first attribute of a GX vertex when enabled, so it opens a new vertex. */
    imm_start_vertex();
    uint8_t slot = (uint8_t)(idx / 3u);
    if (slot < VGCX_MAX_POS_MTX) g_vgcx.imm_cur.pnmtx = slot;
}

void vgcx_position_3f32(float x, float y, float z) {
    if (!g_vgcx.imm_active) return;
    /* Start a new vertex unless a matrix index just opened one without a position yet */
    if (!g_vgcx.imm_cur_started || g_vgcx.imm_cur_has_pos) {
        imm_start_vertex();
    }
    g_vgcx.imm_cur.pos[0] = x;
    g_vgcx.imm_cur.pos[1] = y;
    g_vgcx.imm_cur.pos[2] = z;
    g_vgcx.imm_cur_has_pos = true;
}

void vgcx_position_2f32(float x, float y) {
    vgcx_position_3f32(x, y, 0.0f);
}

void vgcx_position_3s16(int16_t x, int16_t y, int16_t z) {
    uint8_t frac = g_vgcx.layout.vat[g_vgcx.imm_fmt][VGCX_VA_POS].frac;
    float s = frac ? (1.0f / (float)(1u << frac)) : 1.0f;
    vgcx_position_3f32((float)x * s, (float)y * s, (float)z * s);
}

void vgcx_position_2s16(int16_t x, int16_t y) {
    uint8_t frac = g_vgcx.layout.vat[g_vgcx.imm_fmt][VGCX_VA_POS].frac;
    float s = frac ? (1.0f / (float)(1u << frac)) : 1.0f;
    vgcx_position_3f32((float)x * s, (float)y * s, 0.0f);
}

void vgcx_position_1x16(uint16_t idx) {
    const uint8_t *base = (const uint8_t *)g_vgcx.layout.arrays[VGCX_VA_POS];
    if (!base) { vgcx_position_3f32(0.0f, 0.0f, 0.0f); return; }
    VgcxVatAttr a = g_vgcx.layout.vat[g_vgcx.imm_fmt][VGCX_VA_POS];
    uint32_t comps = (a.cnt == VGCX_POS_XY) ? 2u : 3u;
    uint32_t stride = g_vgcx.layout.strides[VGCX_VA_POS];
    if (!stride) stride = comps * ((a.type == VGCX_F32) ? 4u : (a.type >= VGCX_U16 ? 2u : 1u));
    const uint8_t *p = base + (size_t)idx * stride;
    float out[3] = { 0.0f, 0.0f, 0.0f };
    float scale = (a.frac && a.type != VGCX_F32) ? (1.0f / (float)(1u << a.frac)) : 1.0f;
    for (uint32_t i = 0; i < comps; ++i) {
        if (a.type == VGCX_F32) {
            uint32_t u = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
            memcpy(&out[i], &u, 4u); p += 4u;
        } else if (a.type == VGCX_S16) {
            out[i] = (float)(int16_t)(((uint16_t)p[0] << 8) | p[1]) * scale; p += 2u;
        } else if (a.type == VGCX_U16) {
            out[i] = (float)(((uint16_t)p[0] << 8) | p[1]) * scale; p += 2u;
        } else if (a.type == VGCX_S8) {
            out[i] = (float)(int8_t)(*p++) * scale;
        } else {
            out[i] = (float)(*p++) * scale;
        }
    }
    vgcx_position_3f32(out[0], out[1], out[2]);
}

void vgcx_position_1x8(uint8_t idx) { vgcx_position_1x16(idx); }

void vgcx_normal_3f32(float nx, float ny, float nz) {
    if (!g_vgcx.imm_active || !g_vgcx.imm_cur_started) return;
    g_vgcx.imm_cur.nrm[0] = nx;
    g_vgcx.imm_cur.nrm[1] = ny;
    g_vgcx.imm_cur.nrm[2] = nz;
}

void vgcx_normal_3s16(int16_t nx, int16_t ny, int16_t nz) {
    vgcx_normal_3f32((float)nx / 16384.0f, (float)ny / 16384.0f, (float)nz / 16384.0f);
}

void vgcx_normal_1x16(uint16_t idx) {
    const uint8_t *base = (const uint8_t *)g_vgcx.layout.arrays[VGCX_VA_NRM];
    if (!base) return;
    VgcxVatAttr a = g_vgcx.layout.vat[g_vgcx.imm_fmt][VGCX_VA_NRM];
    uint32_t stride = g_vgcx.layout.strides[VGCX_VA_NRM];
    if (!stride) stride = 3u * ((a.type == VGCX_F32) ? 4u : (a.type >= VGCX_U16 ? 2u : 1u));
    const uint8_t *p = base + (size_t)idx * stride;
    float out[3] = { 0.0f, 0.0f, 1.0f };
    float scale = (a.type == VGCX_S16) ? (1.0f / 16384.0f) : (a.type == VGCX_S8) ? (1.0f / 64.0f) : 1.0f;
    for (uint32_t i = 0; i < 3u; ++i) {
        if (a.type == VGCX_F32) {
            uint32_t u = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
            memcpy(&out[i], &u, 4u); p += 4u;
        } else if (a.type == VGCX_S16) {
            out[i] = (float)(int16_t)(((uint16_t)p[0] << 8) | p[1]) * scale; p += 2u;
        } else {
            out[i] = (float)(int8_t)(*p++) * scale;
        }
    }
    vgcx_normal_3f32(out[0], out[1], out[2]);
}

void vgcx_normal_1x8(uint8_t idx) { vgcx_normal_1x16(idx); }

void vgcx_color_4u8(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (!g_vgcx.imm_active || !g_vgcx.imm_cur_started) return;
    uint8_t *dst = (g_vgcx.imm_clr_cursor == 0u) ? g_vgcx.imm_cur.col0 : g_vgcx.imm_cur.col1;
    dst[0] = r; dst[1] = g; dst[2] = b; dst[3] = a;
    if (g_vgcx.imm_clr_cursor < 1u) g_vgcx.imm_clr_cursor++;
}

void vgcx_color_3u8(uint8_t r, uint8_t g, uint8_t b) {
    vgcx_color_4u8(r, g, b, 255u);
}

void vgcx_color_1u32(uint32_t rgba) {
    vgcx_color_4u8((uint8_t)((rgba >> 24) & 0xFFu),
                  (uint8_t)((rgba >> 16) & 0xFFu),
                  (uint8_t)((rgba >> 8) & 0xFFu),
                  (uint8_t)(rgba & 0xFFu));
}

void vgcx_color_1u16(uint16_t rgb565) {
    uint8_t r = (uint8_t)(((rgb565 >> 11) & 0x1Fu) * 255u / 31u);
    uint8_t g = (uint8_t)(((rgb565 >> 5) & 0x3Fu) * 255u / 63u);
    uint8_t b = (uint8_t)((rgb565 & 0x1Fu) * 255u / 31u);
    vgcx_color_4u8(r, g, b, 255u);
}

void vgcx_color_1x16(uint16_t idx) {
    VgcxAttr attr = (g_vgcx.imm_clr_cursor == 0u) ? VGCX_VA_CLR0 : VGCX_VA_CLR1;
    const uint8_t *base = (const uint8_t *)g_vgcx.layout.arrays[attr];
    if (!base) { vgcx_color_4u8(255u, 255u, 255u, 255u); return; }
    VgcxCompType type = g_vgcx.layout.vat[g_vgcx.imm_fmt][attr].type;
    uint32_t def_stride = 4u;
    if (type == VGCX_RGB565 || type == VGCX_RGBA4)      def_stride = 2u;
    else if (type == VGCX_RGB8 || type == VGCX_RGBA6)   def_stride = 3u;
    uint32_t stride = g_vgcx.layout.strides[attr] ? g_vgcx.layout.strides[attr] : def_stride;
    uint8_t rgba[4] = { 255u, 255u, 255u, 255u };
    vgcx_dl_decode_color(base + (size_t)idx * stride, type, rgba);
    vgcx_color_4u8(rgba[0], rgba[1], rgba[2], rgba[3]);
}

void vgcx_color_1x8(uint8_t idx) { vgcx_color_1x16(idx); }

void vgcx_texcoord_2f32(float s, float t) {
    if (!g_vgcx.imm_active || !g_vgcx.imm_cur_started) return;
    if (g_vgcx.imm_tex_cursor < 4u) {
        g_vgcx.imm_cur.uv[g_vgcx.imm_tex_cursor][0] = s;
        g_vgcx.imm_cur.uv[g_vgcx.imm_tex_cursor][1] = t;
    }
    g_vgcx.imm_tex_cursor++;
}

void vgcx_texcoord_2s16(int16_t s, int16_t t) {
    VgcxAttr attr = (VgcxAttr)(VGCX_VA_TEX0 + (g_vgcx.imm_tex_cursor < 8u ? g_vgcx.imm_tex_cursor : 0u));
    uint8_t frac = g_vgcx.layout.vat[g_vgcx.imm_fmt][attr].frac;
    float sc = frac ? (1.0f / (float)(1u << frac)) : 1.0f;
    vgcx_texcoord_2f32((float)s * sc, (float)t * sc);
}

void vgcx_texcoord_1x16(uint16_t idx) {
    VgcxAttr attr = (VgcxAttr)(VGCX_VA_TEX0 + (g_vgcx.imm_tex_cursor < 8u ? g_vgcx.imm_tex_cursor : 0u));
    const uint8_t *base = (const uint8_t *)g_vgcx.layout.arrays[attr];
    if (!base) { vgcx_texcoord_2f32(0.0f, 0.0f); return; }
    VgcxVatAttr a = g_vgcx.layout.vat[g_vgcx.imm_fmt][attr];
    uint32_t comps = (a.cnt == VGCX_TEX_S) ? 1u : 2u;
    uint32_t stride = g_vgcx.layout.strides[attr];
    if (!stride) stride = comps * ((a.type == VGCX_F32) ? 4u : (a.type >= VGCX_U16 ? 2u : 1u));
    const uint8_t *p = base + (size_t)idx * stride;
    float uv[2] = { 0.0f, 0.0f };
    float scale = (a.frac && a.type != VGCX_F32) ? (1.0f / (float)(1u << a.frac)) : 1.0f;
    for (uint32_t i = 0; i < comps; ++i) {
        if (a.type == VGCX_F32) {
            uint32_t u = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
            memcpy(&uv[i], &u, 4u); p += 4u;
        } else if (a.type == VGCX_S16) {
            uv[i] = (float)(int16_t)(((uint16_t)p[0] << 8) | p[1]) * scale; p += 2u;
        } else if (a.type == VGCX_U16) {
            uv[i] = (float)(((uint16_t)p[0] << 8) | p[1]) * scale; p += 2u;
        } else if (a.type == VGCX_S8) {
            uv[i] = (float)(int8_t)(*p++) * scale;
        } else {
            uv[i] = (float)(*p++) * scale;
        }
    }
    vgcx_texcoord_2f32(uv[0], uv[1]);
}

void vgcx_texcoord_1x8(uint8_t idx) { vgcx_texcoord_1x16(idx); }
