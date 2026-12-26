/* SPDX-License-Identifier: MIT */
#include "vgx_internal.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

VgxState g_vgx;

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

void vgx_desc_defaults(VgxDesc *desc) {
    if (!desc) return;
    memset(desc, 0, sizeof(*desc));
    desc->efb_width               = VGX_DEFAULT_EFB_WIDTH;
    desc->efb_height              = VGX_DEFAULT_EFB_HEIGHT;
    desc->aspect_mode             = VGX_ASPECT_STRETCH;
    desc->shader_tier             = VGX_SHADER_TIER_AUTO;
    desc->tex_cache_capacity      = 256u;
    desc->dl_cache_capacity       = 256u;
    desc->pipeline_cache_capacity = 128u;
    desc->imm_vertex_capacity     = 8192u;
    desc->direct_cmpr_dxt1        = true;
    desc->swizzle_textures        = true;
    desc->enable_dl_memo          = true;
}

void vgx_convert_projection_to_gxm(const VgxMtx44 gx_proj, VgxMtx44 out_gxm_proj) {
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

VgxShaderTier vgx_select_shader_tier(uint8_t num_tev_stages, uint8_t num_chans,
                                     uint8_t num_tex_gens, bool has_swap_tables,
                                     bool has_ztex, bool has_multi_mtx) {
    (void)has_multi_mtx; /* Handled cleanly in CPU pre-transform before vertex submission */
    if (has_ztex) return VGX_SHADER_TIER_STANDARD;
    if (num_tev_stages > VGX_MAX_SHADER_TEV_STD || has_swap_tables) {
        return VGX_SHADER_TIER_FULL;
    }
    if (num_tev_stages > VGX_MAX_SHADER_TEV_FAST || num_chans > 1u || num_tex_gens > 2u) {
        return VGX_SHADER_TIER_STANDARD;
    }
    return VGX_SHADER_TIER_FAST;
}

void vgx_state_reset_defaults(VgxState *st) {
    st->efb_w                = st->desc.efb_width  ? st->desc.efb_width  : VGX_DEFAULT_EFB_WIDTH;
    st->efb_h                = st->desc.efb_height ? st->desc.efb_height : VGX_DEFAULT_EFB_HEIGHT;
    st->aspect_mode          = st->desc.aspect_mode;
    st->shader_tier_override = st->desc.shader_tier;

    mtx44_identity(st->proj_gx);
    vgx_convert_projection_to_gxm(st->proj_gx, st->proj_gxm);
    st->proj_type = VGX_PERSPECTIVE;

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

    st->clear_color = (VgxColor){ 0, 0, 0, 255 };
    st->clear_z     = 0x00FFFFFFu;

    for (uint32_t i = 0; i < VGX_MAX_POS_MTX; ++i) {
        mtx34_identity(st->pos_mtx[i]);
        mtx34_identity(st->nrm_mtx[i]);
    }
    for (uint32_t i = 0; i < VGX_MAX_TEX_MTX; ++i) {
        mtx34_identity(st->tex_mtx[i]);
        st->tex_mtx_type[i] = VGX_MTX3x4;
    }
    for (uint32_t i = 0; i < VGX_MAX_POST_TEX_MTX; ++i) {
        mtx34_identity(st->post_tex_mtx[i]);
    }
    st->cur_mtx = 0u;

    st->num_chans = 1u;
    for (uint32_t c = 0; c < VGX_MAX_CHANS; ++c) {
        st->color_ctrl[c] = (VgxChanCtrl){ false, VGX_SRC_REG, VGX_SRC_VTX, 0u, VGX_DF_NONE, VGX_AF_NONE };
        st->alpha_ctrl[c] = (VgxChanCtrl){ false, VGX_SRC_REG, VGX_SRC_VTX, 0u, VGX_DF_NONE, VGX_AF_NONE };
        st->chan_amb[c]   = (VgxColor){ 0, 0, 0, 255 };
        st->chan_mat[c]   = (VgxColor){ 255, 255, 255, 255 };
    }
    memset(st->lights, 0, sizeof(st->lights));
    for (uint32_t i = 0; i < VGX_MAX_LIGHTS; ++i) {
        st->lights[i].a0 = 1.0f;
        st->lights[i].k0 = 1.0f;
        st->lights[i].dz = -1.0f;
    }

    st->num_tex_gens = 1u;
    for (uint32_t t = 0; t < VGX_MAX_TEX_COORDS; ++t) {
        st->texgen[t].func         = VGX_TG_MTX2x4;
        st->texgen[t].src          = (VgxTexGenSrc)(VGX_TG_TEX0 + t);
        st->texgen[t].mtx          = VGX_IDENTITY;
        st->texgen[t].normalize    = false;
        st->texgen[t].postmtx      = VGX_PTIDENTITY;
        st->texgen[t].manual_scale = false;
        st->texgen[t].s_scale      = 1u;
        st->texgen[t].t_scale      = 1u;
    }

    st->num_tev_stages = 1u;
    for (uint32_t s = 0; s < VGX_MAX_TEV_STAGES; ++s) {
        VgxTevStageState *ts = &st->tev[s];
        ts->coord      = (s == 0u) ? VGX_TEXCOORD0 : VGX_TEXCOORD_NULL;
        ts->map        = (s == 0u) ? VGX_TEXMAP0   : VGX_TEXMAP_NULL;
        ts->chan       = (s == 0u) ? VGX_COLOR0A0  : VGX_COLOR_NULL;
        ts->c_in[0]    = VGX_CC_ZERO;
        ts->c_in[1]    = VGX_CC_ZERO;
        ts->c_in[2]    = VGX_CC_ZERO;
        ts->c_in[3]    = VGX_CC_RASC;
        ts->c_op       = VGX_TEV_ADD;
        ts->c_bias     = VGX_TB_ZERO;
        ts->c_scale    = VGX_CS_SCALE_1;
        ts->c_clamp    = true;
        ts->c_reg      = VGX_TEVPREV;
        ts->a_in[0]    = VGX_CA_ZERO;
        ts->a_in[1]    = VGX_CA_ZERO;
        ts->a_in[2]    = VGX_CA_ZERO;
        ts->a_in[3]    = VGX_CA_RASA;
        ts->a_op       = VGX_TEV_ADD;
        ts->a_bias     = VGX_TB_ZERO;
        ts->a_scale    = VGX_CS_SCALE_1;
        ts->a_clamp    = true;
        ts->a_reg      = VGX_TEVPREV;
        ts->kcolor_sel = VGX_TEV_KCSEL_K0;
        ts->kalpha_sel = VGX_TEV_KASEL_K0_A;
        ts->ras_swap   = VGX_TEV_SWAP0;
        ts->tex_swap   = VGX_TEV_SWAP0;
    }

    for (uint32_t r = 0; r < VGX_MAX_TEV_REGS; ++r) {
        st->tev_reg[r][0] = st->tev_reg[r][1] = st->tev_reg[r][2] = st->tev_reg[r][3] = 0.0f;
    }
    for (uint32_t k = 0; k < VGX_MAX_TEV_KCOLORS; ++k) {
        st->tev_kcolor[k][0] = st->tev_kcolor[k][1] = st->tev_kcolor[k][2] = st->tev_kcolor[k][3] = 1.0f;
    }
    for (uint32_t sw = 0; sw < VGX_MAX_TEV_SWAP_TABLES; ++sw) {
        st->swap_table[sw][0] = VGX_CH_RED;
        st->swap_table[sw][1] = VGX_CH_GREEN;
        st->swap_table[sw][2] = VGX_CH_BLUE;
        st->swap_table[sw][3] = VGX_CH_ALPHA;
    }

    st->alpha_comp0 = VGX_ALWAYS;
    st->alpha_ref0  = 0u;
    st->alpha_op    = VGX_AOP_AND;
    st->alpha_comp1 = VGX_ALWAYS;
    st->alpha_ref1  = 0u;

    st->z_enable          = true;
    st->z_func            = VGX_LEQUAL;
    st->z_update          = true;
    st->z_comp_before_tex = true;
    st->ztex_op           = VGX_ZT_DISABLE;
    st->ztex_fmt          = VGX_TF_Z8;
    st->ztex_bias         = 0u;

    st->blend_mode       = VGX_BM_NONE;
    st->blend_src        = VGX_BL_SRCALPHA;
    st->blend_dst        = VGX_BL_INVSRCALPHA;
    st->logic_op         = VGX_LO_COPY;
    st->color_update     = true;
    st->alpha_update     = true;
    st->dst_alpha_enable = false;
    st->dst_alpha_val    = 255u;
    st->cull_mode        = VGX_CULL_NONE;

    st->fog_type  = VGX_FOG_NONE;
    st->fog_start = 0.0f;
    st->fog_end   = 1.0f;
    st->fog_near  = 0.1f;
    st->fog_far   = 100.0f;
    st->fog_color = (VgxColor){ 0, 0, 0, 255 };

    st->line_width = 6u; /* 1.0 px in GX 1/6px units */
    st->point_size = 6u;

    memset(st->tluts, 0, sizeof(st->tluts));
    memset(st->bound_tex, 0, sizeof(st->bound_tex));
    memset(&st->layout, 0, sizeof(st->layout));
    for (uint32_t f = 0; f < VGX_MAX_VTX_FMTS; ++f) {
        st->layout.vat[f][VGX_VA_POS]  = (VgxVatAttr){ VGX_POS_XYZ,  VGX_F32,   0u };
        st->layout.vat[f][VGX_VA_NRM]  = (VgxVatAttr){ VGX_NRM_XYZ,  VGX_F32,   0u };
        st->layout.vat[f][VGX_VA_CLR0] = (VgxVatAttr){ VGX_CLR_RGBA, VGX_RGBA8, 0u };
        st->layout.vat[f][VGX_VA_CLR1] = (VgxVatAttr){ VGX_CLR_RGBA, VGX_RGBA8, 0u };
        for (uint32_t t = 0; t < 8u; ++t) {
            st->layout.vat[f][VGX_VA_TEX0 + t] = (VgxVatAttr){ VGX_TEX_ST, VGX_F32, 0u };
        }
    }
}

/* =========================================================================
 * Projection & Matrix API
 * ========================================================================= */

void vgx_mtx_perspective(VgxMtx44 out, float fov_y_deg, float aspect, float near_z, float far_z) {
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

void vgx_mtx_ortho(VgxMtx44 out, float top, float bottom, float left, float right, float near_z, float far_z) {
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

void vgx_mtx_frustum(VgxMtx44 out, float top, float bottom, float left, float right, float near_z, float far_z) {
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

void vgx_set_projection(const VgxMtx44 mtx, VgxProjectionType type) {
    if (!mtx) return;
    memcpy(g_vgx.proj_gx, mtx, sizeof(VgxMtx44));
    vgx_convert_projection_to_gxm(mtx, g_vgx.proj_gxm);
    g_vgx.proj_type = type;
}

void vgx_set_viewport(float left, float top, float wd, float ht, float nearz, float farz) {
    g_vgx.vp_x    = left;
    g_vgx.vp_y    = top;
    g_vgx.vp_w    = wd;
    g_vgx.vp_h    = ht;
    g_vgx.vp_near = nearz;
    g_vgx.vp_far  = farz;
    vgx_apply_viewport_and_scissor();
}

void vgx_set_scissor(uint32_t left, uint32_t top, uint32_t wd, uint32_t ht) {
    g_vgx.sc_x = left;
    g_vgx.sc_y = top;
    g_vgx.sc_w = wd;
    g_vgx.sc_h = ht;
    vgx_apply_viewport_and_scissor();
}

void vgx_set_scissor_box_offset(int32_t x_off, int32_t y_off) {
    g_vgx.sc_ox = x_off;
    g_vgx.sc_oy = y_off;
    vgx_apply_viewport_and_scissor();
}

void vgx_set_copy_clear(VgxColor clear_clr, uint32_t clear_z) {
    g_vgx.clear_color = clear_clr;
    g_vgx.clear_z     = clear_z & 0x00FFFFFFu;
}

void vgx_load_pos_mtx_imm(const VgxMtx34 mtx, uint32_t idx) {
    uint32_t slot = idx / 3u;
    if (!mtx || slot >= VGX_MAX_POS_MTX) return;
    memcpy(g_vgx.pos_mtx[slot], mtx, sizeof(VgxMtx34));
}

void vgx_load_nrm_mtx_imm(const VgxMtx34 mtx, uint32_t idx) {
    uint32_t slot = idx / 3u;
    if (!mtx || slot >= VGX_MAX_POS_MTX) return;
    memcpy(g_vgx.nrm_mtx[slot], mtx, sizeof(VgxMtx34));
}

void vgx_set_current_mtx(uint32_t idx) {
    uint32_t slot = idx / 3u;
    if (slot < VGX_MAX_POS_MTX) {
        g_vgx.cur_mtx = (uint8_t)slot;
        g_vgx.layout.default_pnmtx = (uint8_t)slot;
    }
}

void vgx_load_tex_mtx_imm(const VgxMtx34 mtx, uint32_t idx, VgxTexMtxType type) {
    if (!mtx) return;
    if (idx >= VGX_TEXMTX0 && idx < VGX_IDENTITY) {
        uint32_t slot = (idx - VGX_TEXMTX0) / 3u;
        if (slot < VGX_MAX_TEX_MTX) {
            memcpy(g_vgx.tex_mtx[slot], mtx, sizeof(VgxMtx34));
            g_vgx.tex_mtx_type[slot] = type;
        }
    } else if (idx >= VGX_PTTEXMTX0 && idx < VGX_PTIDENTITY) {
        uint32_t slot = (idx - VGX_PTTEXMTX0) / 3u;
        if (slot < VGX_MAX_POST_TEX_MTX) {
            memcpy(g_vgx.post_tex_mtx[slot], mtx, sizeof(VgxMtx34));
        }
    }
}

/* =========================================================================
 * Lighting & Color Channels
 * ========================================================================= */

void vgx_set_num_chans(uint8_t num_chans) {
    g_vgx.num_chans = (num_chans <= VGX_MAX_CHANS) ? num_chans : VGX_MAX_CHANS;
}

void vgx_set_chan_ctrl(VgxChannelID chan, bool enable, VgxColorSrc amb_src, VgxColorSrc mat_src,
                       uint32_t light_mask, VgxDiffuseFn diff_fn, VgxAttnFn attn_fn) {
    VgxChanCtrl ctrl = { enable, amb_src, mat_src, light_mask & 0xFFu, diff_fn, attn_fn };
    switch (chan) {
    case VGX_COLOR0:   g_vgx.color_ctrl[0] = ctrl; break;
    case VGX_COLOR1:   g_vgx.color_ctrl[1] = ctrl; break;
    case VGX_ALPHA0:   g_vgx.alpha_ctrl[0] = ctrl; break;
    case VGX_ALPHA1:   g_vgx.alpha_ctrl[1] = ctrl; break;
    case VGX_COLOR0A0: g_vgx.color_ctrl[0] = ctrl; g_vgx.alpha_ctrl[0] = ctrl; break;
    case VGX_COLOR1A1: g_vgx.color_ctrl[1] = ctrl; g_vgx.alpha_ctrl[1] = ctrl; break;
    default: break;
    }
}

void vgx_set_chan_amb_color(VgxChannelID chan, VgxColor color) {
    switch (chan) {
    case VGX_COLOR0:   g_vgx.chan_amb[0].r = color.r; g_vgx.chan_amb[0].g = color.g; g_vgx.chan_amb[0].b = color.b; break;
    case VGX_ALPHA0:   g_vgx.chan_amb[0].a = color.a; break;
    case VGX_COLOR0A0: g_vgx.chan_amb[0] = color; break;
    case VGX_COLOR1:   g_vgx.chan_amb[1].r = color.r; g_vgx.chan_amb[1].g = color.g; g_vgx.chan_amb[1].b = color.b; break;
    case VGX_ALPHA1:   g_vgx.chan_amb[1].a = color.a; break;
    case VGX_COLOR1A1: g_vgx.chan_amb[1] = color; break;
    default: break;
    }
}

void vgx_set_chan_mat_color(VgxChannelID chan, VgxColor color) {
    switch (chan) {
    case VGX_COLOR0:   g_vgx.chan_mat[0].r = color.r; g_vgx.chan_mat[0].g = color.g; g_vgx.chan_mat[0].b = color.b; break;
    case VGX_ALPHA0:   g_vgx.chan_mat[0].a = color.a; break;
    case VGX_COLOR0A0: g_vgx.chan_mat[0] = color; break;
    case VGX_COLOR1:   g_vgx.chan_mat[1].r = color.r; g_vgx.chan_mat[1].g = color.g; g_vgx.chan_mat[1].b = color.b; break;
    case VGX_ALPHA1:   g_vgx.chan_mat[1].a = color.a; break;
    case VGX_COLOR1A1: g_vgx.chan_mat[1] = color; break;
    default: break;
    }
}

void vgx_init_light_pos(VgxLightObj *obj, float x, float y, float z) {
    if (!obj) return;
    obj->px = x; obj->py = y; obj->pz = z;
    obj->specular = false;
}

void vgx_init_light_dir(VgxLightObj *obj, float nx, float ny, float nz) {
    if (!obj) return;
    obj->dx = nx; obj->dy = ny; obj->dz = nz;
}

void vgx_init_light_color(VgxLightObj *obj, VgxColor color) {
    if (!obj) return;
    obj->color = color;
}

void vgx_init_light_attn(VgxLightObj *obj, float a0, float a1, float a2, float k0, float k1, float k2) {
    if (!obj) return;
    obj->a0 = a0; obj->a1 = a1; obj->a2 = a2;
    obj->k0 = k0; obj->k1 = k1; obj->k2 = k2;
}

void vgx_init_light_spot(VgxLightObj *obj, float cutoff_deg, VgxSpotFn spot_fn) {
    if (!obj) return;
    if (cutoff_deg <= 0.0f || cutoff_deg > 90.0f || spot_fn == VGX_SP_OFF) {
        obj->a0 = 1.0f; obj->a1 = 0.0f; obj->a2 = 0.0f;
        return;
    }
    float cr = cosf(cutoff_deg * (float)(M_PI / 180.0));
    float d  = 1.0f - cr;
    if (d < 1e-6f) d = 1e-6f;
    switch (spot_fn) {
    case VGX_SP_FLAT:
        obj->a0 = -1000.0f * cr; obj->a1 = 1000.0f; obj->a2 = 0.0f; break;
    case VGX_SP_COS:
        obj->a0 = -cr / d; obj->a1 = 1.0f / d; obj->a2 = 0.0f; break;
    case VGX_SP_COS2:
        obj->a0 = 0.0f; obj->a1 = -cr / d; obj->a2 = 1.0f / d; break;
    case VGX_SP_SHARP:
        obj->a0 = cr * (cr - 2.0f) / (d * d);
        obj->a1 = 2.0f / (d * d);
        obj->a2 = -1.0f / (d * d);
        break;
    case VGX_SP_RING1:
        obj->a0 = -4.0f * cr / (d * d);
        obj->a1 = 4.0f * (1.0f + cr) / (d * d);
        obj->a2 = -4.0f / (d * d);
        break;
    case VGX_SP_RING2:
        obj->a0 = 1.0f - 2.0f * cr * cr / (d * d);
        obj->a1 = 4.0f * cr / (d * d);
        obj->a2 = -2.0f / (d * d);
        break;
    default:
        obj->a0 = 1.0f; obj->a1 = 0.0f; obj->a2 = 0.0f; break;
    }
}

void vgx_init_light_dist_attn(VgxLightObj *obj, float ref_dist, float ref_bright, VgxDistAttnFn dist_fn) {
    if (!obj) return;
    if (ref_dist < 0.0f || ref_bright <= 0.0f || ref_bright >= 1.0f || dist_fn == VGX_DA_OFF) {
        obj->k0 = 1.0f; obj->k1 = 0.0f; obj->k2 = 0.0f;
        return;
    }
    switch (dist_fn) {
    case VGX_DA_GENTLE:
        obj->k0 = 1.0f;
        obj->k1 = (1.0f - ref_bright) / (ref_bright * ref_dist);
        obj->k2 = 0.0f;
        break;
    case VGX_DA_MEDIUM:
        obj->k0 = 1.0f;
        obj->k1 = 0.5f * (1.0f - ref_bright) / (ref_bright * ref_dist);
        obj->k2 = 0.5f * (1.0f - ref_bright) / (ref_bright * ref_dist * ref_dist);
        break;
    case VGX_DA_STEEP:
        obj->k0 = 1.0f;
        obj->k1 = 0.0f;
        obj->k2 = (1.0f - ref_bright) / (ref_bright * ref_dist * ref_dist);
        break;
    default:
        obj->k0 = 1.0f; obj->k1 = 0.0f; obj->k2 = 0.0f;
        break;
    }
}

void vgx_init_specular_dir(VgxLightObj *obj, float nx, float ny, float nz) {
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

void vgx_init_light_shininess(VgxLightObj *obj, float shininess) {
    if (!obj) return;
    obj->a0 = 0.0f;
    obj->a1 = 0.0f;
    obj->a2 = 1.0f;
    obj->k0 = 0.0f;
    obj->k1 = 1.0f - shininess * 0.5f;
    obj->k2 = shininess * 0.5f;
    obj->specular = true;
}

void vgx_load_light_obj_imm(const VgxLightObj *obj, VgxLightID light) {
    if (!obj) return;
    for (uint32_t i = 0; i < VGX_MAX_LIGHTS; ++i) {
        if ((uint32_t)light == (1u << i)) {
            g_vgx.lights[i] = *obj;
            return;
        }
    }
}

/* =========================================================================
 * TexCoord Generation & TEV
 * ========================================================================= */

void vgx_set_num_tex_gens(uint8_t num_tex_gens) {
    g_vgx.num_tex_gens = (num_tex_gens <= VGX_MAX_TEX_COORDS) ? num_tex_gens : VGX_MAX_TEX_COORDS;
}

void vgx_set_tex_coord_gen2(VgxTexCoordID dst_coord, VgxTexGenType func, VgxTexGenSrc src_param,
                            uint32_t mtx, bool normalize, uint32_t postmtx) {
    if ((uint32_t)dst_coord >= VGX_MAX_TEX_COORDS) return;
    VgxTexGenState *tg = &g_vgx.texgen[dst_coord];
    tg->func      = func;
    tg->src       = src_param;
    tg->mtx       = mtx;
    tg->normalize = normalize;
    tg->postmtx   = postmtx;
}

void vgx_set_tex_coord_scale_manually(VgxTexCoordID coord, bool enable, uint16_t s_scale, uint16_t t_scale) {
    if ((uint32_t)coord >= VGX_MAX_TEX_COORDS) return;
    g_vgx.texgen[coord].manual_scale = enable;
    g_vgx.texgen[coord].s_scale      = s_scale ? s_scale : 1u;
    g_vgx.texgen[coord].t_scale      = t_scale ? t_scale : 1u;
}

void vgx_set_num_tev_stages(uint8_t num_stages) {
    if (num_stages == 0u) num_stages = 1u;
    if (num_stages > VGX_MAX_TEV_STAGES) num_stages = VGX_MAX_TEV_STAGES;
    g_vgx.num_tev_stages = num_stages;
}

void vgx_set_tev_op(VgxTevStageID stage, VgxTevMode mode) {
    if ((uint32_t)stage >= VGX_MAX_TEV_STAGES) return;
    VgxTevColorArg carg = (stage == VGX_TEVSTAGE0) ? VGX_CC_RASC : VGX_CC_CPREV;
    VgxTevAlphaArg aarg = (stage == VGX_TEVSTAGE0) ? VGX_CA_RASA : VGX_CA_APREV;

    switch (mode) {
    case VGX_MODULATE:
        vgx_set_tev_color_in(stage, VGX_CC_ZERO, VGX_CC_TEXC, carg, VGX_CC_ZERO);
        vgx_set_tev_alpha_in(stage, VGX_CA_ZERO, VGX_CA_TEXA, aarg, VGX_CA_ZERO);
        break;
    case VGX_DECAL:
        vgx_set_tev_color_in(stage, carg, VGX_CC_TEXC, VGX_CC_TEXA, VGX_CC_ZERO);
        vgx_set_tev_alpha_in(stage, VGX_CA_ZERO, VGX_CA_ZERO, VGX_CA_ZERO, aarg);
        break;
    case VGX_BLEND:
        vgx_set_tev_color_in(stage, carg, VGX_CC_ONE, VGX_CC_TEXC, VGX_CC_ZERO);
        vgx_set_tev_alpha_in(stage, VGX_CA_ZERO, VGX_CA_TEXA, aarg, VGX_CA_ZERO);
        break;
    case VGX_REPLACE:
        vgx_set_tev_color_in(stage, VGX_CC_ZERO, VGX_CC_ZERO, VGX_CC_ZERO, VGX_CC_TEXC);
        vgx_set_tev_alpha_in(stage, VGX_CA_ZERO, VGX_CA_ZERO, VGX_CA_ZERO, VGX_CA_TEXA);
        break;
    case VGX_PASSCLR:
    default:
        vgx_set_tev_color_in(stage, VGX_CC_ZERO, VGX_CC_ZERO, VGX_CC_ZERO, carg);
        vgx_set_tev_alpha_in(stage, VGX_CA_ZERO, VGX_CA_ZERO, VGX_CA_ZERO, aarg);
        break;
    }
    vgx_set_tev_color_op(stage, VGX_TEV_ADD, VGX_TB_ZERO, VGX_CS_SCALE_1, true, VGX_TEVPREV);
    vgx_set_tev_alpha_op(stage, VGX_TEV_ADD, VGX_TB_ZERO, VGX_CS_SCALE_1, true, VGX_TEVPREV);
}

void vgx_set_tev_order(VgxTevStageID stage, VgxTexCoordID coord, VgxTexMapID map, VgxChannelID color) {
    if ((uint32_t)stage >= VGX_MAX_TEV_STAGES) return;
    g_vgx.tev[stage].coord = coord;
    g_vgx.tev[stage].map   = map;
    g_vgx.tev[stage].chan  = color;
}

void vgx_set_tev_color_in(VgxTevStageID stage, VgxTevColorArg a, VgxTevColorArg b,
                          VgxTevColorArg c, VgxTevColorArg d) {
    if ((uint32_t)stage >= VGX_MAX_TEV_STAGES) return;
    g_vgx.tev[stage].c_in[0] = a;
    g_vgx.tev[stage].c_in[1] = b;
    g_vgx.tev[stage].c_in[2] = c;
    g_vgx.tev[stage].c_in[3] = d;
}

void vgx_set_tev_color_op(VgxTevStageID stage, VgxTevOp op, VgxTevBias bias, VgxTevScale scale,
                          bool clamp, VgxTevRegID out_reg) {
    if ((uint32_t)stage >= VGX_MAX_TEV_STAGES) return;
    g_vgx.tev[stage].c_op    = op;
    g_vgx.tev[stage].c_bias  = bias;
    g_vgx.tev[stage].c_scale = scale;
    g_vgx.tev[stage].c_clamp = clamp;
    g_vgx.tev[stage].c_reg   = out_reg;
}

void vgx_set_tev_alpha_in(VgxTevStageID stage, VgxTevAlphaArg a, VgxTevAlphaArg b,
                          VgxTevAlphaArg c, VgxTevAlphaArg d) {
    if ((uint32_t)stage >= VGX_MAX_TEV_STAGES) return;
    g_vgx.tev[stage].a_in[0] = a;
    g_vgx.tev[stage].a_in[1] = b;
    g_vgx.tev[stage].a_in[2] = c;
    g_vgx.tev[stage].a_in[3] = d;
}

void vgx_set_tev_alpha_op(VgxTevStageID stage, VgxTevOp op, VgxTevBias bias, VgxTevScale scale,
                          bool clamp, VgxTevRegID out_reg) {
    if ((uint32_t)stage >= VGX_MAX_TEV_STAGES) return;
    g_vgx.tev[stage].a_op    = op;
    g_vgx.tev[stage].a_bias  = bias;
    g_vgx.tev[stage].a_scale = scale;
    g_vgx.tev[stage].a_clamp = clamp;
    g_vgx.tev[stage].a_reg   = out_reg;
}

void vgx_set_tev_color(VgxTevRegID reg, VgxColor color) {
    if ((uint32_t)reg >= VGX_MAX_TEV_REGS) return;
    g_vgx.tev_reg[reg][0] = (float)color.r * (1.0f / 255.0f);
    g_vgx.tev_reg[reg][1] = (float)color.g * (1.0f / 255.0f);
    g_vgx.tev_reg[reg][2] = (float)color.b * (1.0f / 255.0f);
    g_vgx.tev_reg[reg][3] = (float)color.a * (1.0f / 255.0f);
}

void vgx_set_tev_color_s10(VgxTevRegID reg, VgxColorS10 color) {
    if ((uint32_t)reg >= VGX_MAX_TEV_REGS) return;
    g_vgx.tev_reg[reg][0] = (float)color.r * (1.0f / 255.0f);
    g_vgx.tev_reg[reg][1] = (float)color.g * (1.0f / 255.0f);
    g_vgx.tev_reg[reg][2] = (float)color.b * (1.0f / 255.0f);
    g_vgx.tev_reg[reg][3] = (float)color.a * (1.0f / 255.0f);
}

void vgx_set_tev_kcolor(VgxTevKColorID id, VgxColor color) {
    if ((uint32_t)id >= VGX_MAX_TEV_KCOLORS) return;
    g_vgx.tev_kcolor[id][0] = (float)color.r * (1.0f / 255.0f);
    g_vgx.tev_kcolor[id][1] = (float)color.g * (1.0f / 255.0f);
    g_vgx.tev_kcolor[id][2] = (float)color.b * (1.0f / 255.0f);
    g_vgx.tev_kcolor[id][3] = (float)color.a * (1.0f / 255.0f);
}

void vgx_set_tev_kcolor_sel(VgxTevStageID stage, VgxTevKColorSel sel) {
    if ((uint32_t)stage < VGX_MAX_TEV_STAGES) g_vgx.tev[stage].kcolor_sel = sel;
}

void vgx_set_tev_kalpha_sel(VgxTevStageID stage, VgxTevKAlphaSel sel) {
    if ((uint32_t)stage < VGX_MAX_TEV_STAGES) g_vgx.tev[stage].kalpha_sel = sel;
}

void vgx_set_tev_swap_mode(VgxTevStageID stage, VgxTevSwapSel ras_sel, VgxTevSwapSel tex_sel) {
    if ((uint32_t)stage >= VGX_MAX_TEV_STAGES) return;
    g_vgx.tev[stage].ras_swap = ras_sel;
    g_vgx.tev[stage].tex_swap = tex_sel;
}

void vgx_set_tev_swap_mode_table(VgxTevSwapSel table, VgxTevColorChan r, VgxTevColorChan g,
                                 VgxTevColorChan b, VgxTevColorChan a) {
    if ((uint32_t)table >= VGX_MAX_TEV_SWAP_TABLES) return;
    g_vgx.swap_table[table][0] = (uint8_t)r;
    g_vgx.swap_table[table][1] = (uint8_t)g;
    g_vgx.swap_table[table][2] = (uint8_t)b;
    g_vgx.swap_table[table][3] = (uint8_t)a;
}

/* =========================================================================
 * Pixel Engine State
 * ========================================================================= */

void vgx_set_alpha_compare(VgxCompare comp0, uint8_t ref0, VgxAlphaOp op,
                           VgxCompare comp1, uint8_t ref1) {
    g_vgx.alpha_comp0 = comp0;
    g_vgx.alpha_ref0  = ref0;
    g_vgx.alpha_op    = op;
    g_vgx.alpha_comp1 = comp1;
    g_vgx.alpha_ref1  = ref1;
}

void vgx_set_z_mode(bool compare_enable, VgxCompare func, bool update_enable) {
    g_vgx.z_enable = compare_enable;
    g_vgx.z_func   = func;
    g_vgx.z_update = update_enable;
}

void vgx_set_z_comp_loc(bool before_tex) {
    g_vgx.z_comp_before_tex = before_tex;
}

void vgx_set_z_texture(VgxZTexOp op, VgxTexFmt fmt, uint32_t bias) {
    g_vgx.ztex_op   = op;
    g_vgx.ztex_fmt  = fmt;
    g_vgx.ztex_bias = bias & 0x00FFFFFFu;
}

void vgx_set_blend_mode(VgxBlendMode type, VgxBlendFactor src_factor,
                        VgxBlendFactor dst_factor, VgxLogicOp op) {
    g_vgx.blend_mode = type;
    g_vgx.blend_src  = src_factor;
    g_vgx.blend_dst  = dst_factor;
    g_vgx.logic_op   = op;
}

void vgx_set_color_update(bool enable) { g_vgx.color_update = enable; }
void vgx_set_alpha_update(bool enable) { g_vgx.alpha_update = enable; }

void vgx_set_dst_alpha(bool enable, uint8_t alpha) {
    g_vgx.dst_alpha_enable = enable;
    g_vgx.dst_alpha_val    = alpha;
}

void vgx_set_cull_mode(VgxCullMode mode) { g_vgx.cull_mode = mode; }

void vgx_set_fog(VgxFogType type, float startz, float endz, float nearz, float farz, VgxColor color) {
    g_vgx.fog_type  = type;
    g_vgx.fog_start = startz;
    g_vgx.fog_end   = endz;
    g_vgx.fog_near  = nearz;
    g_vgx.fog_far   = farz;
    g_vgx.fog_color = color;
}

void vgx_set_line_width(uint8_t width, uint32_t tex_offsets) {
    (void)tex_offsets;
    g_vgx.line_width = width ? width : 6u;
}

void vgx_set_point_size(uint8_t point_size, uint32_t tex_offsets) {
    (void)tex_offsets;
    g_vgx.point_size = point_size ? point_size : 6u;
}

/* =========================================================================
 * Texture & TLUT Object Setup
 * ========================================================================= */

void vgx_init_tex_obj(VgxTexObj *obj, const void *image_ptr, uint16_t width, uint16_t height,
                      VgxTexFmt format, VgxTexWrapMode wrap_s, VgxTexWrapMode wrap_t, bool mipmap) {
    if (!obj) return;
    memset(obj, 0, sizeof(*obj));
    obj->data     = image_ptr;
    obj->width    = width;
    obj->height   = height;
    obj->format   = format;
    obj->wrap_s   = wrap_s;
    obj->wrap_t   = wrap_t;
    obj->min_filt = mipmap ? VGX_LIN_MIP_LIN : VGX_LINEAR;
    obj->mag_filt = VGX_LINEAR;
    obj->mipmap   = mipmap;
}

void vgx_init_tex_obj_ci(VgxTexObj *obj, const void *image_ptr, uint16_t width, uint16_t height,
                         VgxTexFmt format, VgxTexWrapMode wrap_s, VgxTexWrapMode wrap_t,
                         bool mipmap, uint32_t tlut_name) {
    vgx_init_tex_obj(obj, image_ptr, width, height, format, wrap_s, wrap_t, mipmap);
    if (obj) obj->tlut_name = tlut_name;
}

void vgx_init_tex_obj_lod(VgxTexObj *obj, VgxTexFilter min_filt, VgxTexFilter mag_filt,
                          float min_lod, float max_lod, float lod_bias,
                          bool bias_clamp, bool do_edge_lod, VgxAnisotropy max_aniso) {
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

void vgx_init_tlut_obj(VgxTlutObj *obj, const void *lut_ptr, VgxTlutFmt fmt, uint16_t num_entries) {
    if (!obj) return;
    obj->data        = lut_ptr;
    obj->format      = fmt;
    obj->num_entries = num_entries;
}

void vgx_load_tlut(const VgxTlutObj *obj, uint32_t tlut_name) {
    if (!obj || tlut_name >= VGX_MAX_TLUTS) return;
    VgxTlutSlot *slot = &g_vgx.tluts[tlut_name];
    slot->data        = obj->data;
    slot->format      = obj->format;
    slot->num_entries = obj->num_entries;
    slot->hash        = vgx_tex_hash_bytes(obj->data, (size_t)obj->num_entries * 2u) ^
                        ((uint64_t)obj->format << 56);
    uint32_t n = obj->num_entries < 256u ? obj->num_entries : 256u;
    if (obj->data && n > 0u) {
        vgx_tex_decode_tlut_rgba8(obj->data, obj->format, n, slot->rgba);
        slot->valid = true;
    } else {
        slot->valid = false;
    }
}

void vgx_load_tex_obj(const VgxTexObj *obj, VgxTexMapID id) {
    if (!obj || (uint32_t)id >= VGX_MAX_TEX_MAPS) return;
    g_vgx.bound_tex[id].obj   = *obj;
    g_vgx.bound_tex[id].valid = true;
}

void vgx_set_tex_copy_src(uint16_t left, uint16_t top, uint16_t wd, uint16_t ht) {
    g_vgx.copy_src_x = left;
    g_vgx.copy_src_y = top;
    g_vgx.copy_src_w = wd;
    g_vgx.copy_src_h = ht;
}

void vgx_set_tex_copy_dst(uint16_t wd, uint16_t ht, VgxTexFmt fmt, bool mipmap) {
    g_vgx.copy_dst_w      = wd;
    g_vgx.copy_dst_h      = ht;
    g_vgx.copy_dst_fmt    = fmt;
    g_vgx.copy_dst_mipmap = mipmap;
}

/* =========================================================================
 * Vertex Descriptor & Immediate-Mode Builder
 * ========================================================================= */

void vgx_clear_vtx_desc(void) {
    memset(g_vgx.layout.vcd, 0, sizeof(g_vgx.layout.vcd));
}

void vgx_set_vtx_desc(VgxAttr attr, VgxAttrType type) {
    if ((uint32_t)attr < VGX_MAX_VTX_ATTRS) {
        g_vgx.layout.vcd[attr] = type;
    }
}

void vgx_set_vtx_attr_fmt(VgxVtxFmt vtxfmt, VgxAttr attr, VgxCompCnt cnt, VgxCompType type, uint8_t frac) {
    if ((uint32_t)vtxfmt >= VGX_MAX_VTX_FMTS || (uint32_t)attr >= VGX_MAX_VTX_ATTRS) return;
    g_vgx.layout.vat[vtxfmt][attr] = (VgxVatAttr){ cnt, type, frac };
}

void vgx_set_array(VgxAttr attr, const void *base_ptr, uint8_t stride) {
    if ((uint32_t)attr >= VGX_MAX_VTX_ATTRS) return;
    g_vgx.layout.arrays[attr]  = base_ptr;
    g_vgx.layout.strides[attr] = stride;
}

static void imm_commit_current(void) {
    if (!g_vgx.imm_cur_started) return;
    if (g_vgx.imm_count < g_vgx.imm_capacity && g_vgx.imm_verts) {
        g_vgx.imm_verts[g_vgx.imm_count++] = g_vgx.imm_cur;
    }
    g_vgx.imm_cur_started = false;
}

static void imm_start_vertex(void) {
    imm_commit_current();
    memset(&g_vgx.imm_cur, 0, sizeof(g_vgx.imm_cur));
    g_vgx.imm_cur.nrm[2]  = 1.0f;
    g_vgx.imm_cur.col0[0] = g_vgx.imm_cur.col0[1] = g_vgx.imm_cur.col0[2] = g_vgx.imm_cur.col0[3] = 255u;
    g_vgx.imm_cur.col1[0] = g_vgx.imm_cur.col1[1] = g_vgx.imm_cur.col1[2] = g_vgx.imm_cur.col1[3] = 255u;
    g_vgx.imm_cur.pnmtx   = g_vgx.cur_mtx;
    g_vgx.imm_cur.texmtx[0] = g_vgx.imm_cur.texmtx[1] = g_vgx.imm_cur.texmtx[2] = g_vgx.imm_cur.texmtx[3] = 0xFFu;
    g_vgx.imm_cur_started = true;
    g_vgx.imm_clr_cursor  = 0u;
    g_vgx.imm_tex_cursor  = 0u;
}

void vgx_begin(VgxPrimitive prim, VgxVtxFmt vtxfmt, uint16_t nverts) {
    if (nverts > g_vgx.imm_capacity) {
        VgxVertex *nv = (VgxVertex *)realloc(g_vgx.imm_verts, (size_t)nverts * sizeof(VgxVertex));
        if (nv) {
            g_vgx.imm_verts    = nv;
            g_vgx.imm_capacity = nverts;
        }
    }
    g_vgx.imm_active      = true;
    g_vgx.imm_prim        = prim;
    g_vgx.imm_fmt         = vtxfmt;
    g_vgx.imm_expected    = nverts;
    g_vgx.imm_count       = 0u;
    g_vgx.imm_cur_started = false;
}

void vgx_end(void) {
    if (!g_vgx.imm_active) return;
    imm_commit_current();
    g_vgx.imm_active = false;
    if (g_vgx.imm_count == 0u || !g_vgx.imm_verts) return;

    uint32_t needed = vgx_dl_triangulate(g_vgx.imm_prim, g_vgx.imm_count, NULL, 0u);
    if (needed == 0u) return;

    uint16_t stack_idx[1024];
    uint16_t *idx = (needed <= 1024u) ? stack_idx : (uint16_t *)malloc((size_t)needed * sizeof(uint16_t));
    if (!idx) return;
    vgx_dl_triangulate(g_vgx.imm_prim, g_vgx.imm_count, idx, needed);
    vgx_submit_primitive(g_vgx.imm_prim, g_vgx.imm_verts, g_vgx.imm_count, idx, needed);
    if (idx != stack_idx) free(idx);
}

void vgx_matrix_index_1u8(uint8_t idx) {
    if (!g_vgx.imm_active) return;
    if (!g_vgx.imm_cur_started) imm_start_vertex();
    uint8_t slot = (uint8_t)(idx / 3u);
    if (slot < VGX_MAX_POS_MTX) g_vgx.imm_cur.pnmtx = slot;
}

void vgx_position_3f32(float x, float y, float z) {
    if (!g_vgx.imm_active) return;
    /* Position starts a new vertex unless a matrix index just opened it */
    if (!g_vgx.imm_cur_started || g_vgx.layout.vcd[VGX_VA_PNMTXIDX] == VGX_NONE) {
        imm_start_vertex();
    }
    g_vgx.imm_cur.pos[0] = x;
    g_vgx.imm_cur.pos[1] = y;
    g_vgx.imm_cur.pos[2] = z;
}

void vgx_position_2f32(float x, float y) {
    vgx_position_3f32(x, y, 0.0f);
}

void vgx_position_3s16(int16_t x, int16_t y, int16_t z) {
    uint8_t frac = g_vgx.layout.vat[g_vgx.imm_fmt][VGX_VA_POS].frac;
    float s = frac ? (1.0f / (float)(1u << frac)) : 1.0f;
    vgx_position_3f32((float)x * s, (float)y * s, (float)z * s);
}

void vgx_position_2s16(int16_t x, int16_t y) {
    uint8_t frac = g_vgx.layout.vat[g_vgx.imm_fmt][VGX_VA_POS].frac;
    float s = frac ? (1.0f / (float)(1u << frac)) : 1.0f;
    vgx_position_3f32((float)x * s, (float)y * s, 0.0f);
}

void vgx_position_1x16(uint16_t idx) {
    const uint8_t *base = (const uint8_t *)g_vgx.layout.arrays[VGX_VA_POS];
    if (!base) { vgx_position_3f32(0.0f, 0.0f, 0.0f); return; }
    VgxVatAttr a = g_vgx.layout.vat[g_vgx.imm_fmt][VGX_VA_POS];
    uint32_t comps = (a.cnt == VGX_POS_XY) ? 2u : 3u;
    uint32_t stride = g_vgx.layout.strides[VGX_VA_POS];
    if (!stride) stride = comps * ((a.type == VGX_F32) ? 4u : (a.type >= VGX_U16 ? 2u : 1u));
    const uint8_t *p = base + (size_t)idx * stride;
    float out[3] = { 0.0f, 0.0f, 0.0f };
    float scale = (a.frac && a.type != VGX_F32) ? (1.0f / (float)(1u << a.frac)) : 1.0f;
    for (uint32_t i = 0; i < comps; ++i) {
        if (a.type == VGX_F32) {
            uint32_t u = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
            memcpy(&out[i], &u, 4u); p += 4u;
        } else if (a.type == VGX_S16) {
            out[i] = (float)(int16_t)(((uint16_t)p[0] << 8) | p[1]) * scale; p += 2u;
        } else if (a.type == VGX_U16) {
            out[i] = (float)(((uint16_t)p[0] << 8) | p[1]) * scale; p += 2u;
        } else if (a.type == VGX_S8) {
            out[i] = (float)(int8_t)(*p++) * scale;
        } else {
            out[i] = (float)(*p++) * scale;
        }
    }
    vgx_position_3f32(out[0], out[1], out[2]);
}

void vgx_position_1x8(uint8_t idx) { vgx_position_1x16(idx); }

void vgx_normal_3f32(float nx, float ny, float nz) {
    if (!g_vgx.imm_active || !g_vgx.imm_cur_started) return;
    g_vgx.imm_cur.nrm[0] = nx;
    g_vgx.imm_cur.nrm[1] = ny;
    g_vgx.imm_cur.nrm[2] = nz;
}

void vgx_normal_3s16(int16_t nx, int16_t ny, int16_t nz) {
    vgx_normal_3f32((float)nx / 16384.0f, (float)ny / 16384.0f, (float)nz / 16384.0f);
}

void vgx_normal_1x16(uint16_t idx) {
    const uint8_t *base = (const uint8_t *)g_vgx.layout.arrays[VGX_VA_NRM];
    if (!base) return;
    VgxVatAttr a = g_vgx.layout.vat[g_vgx.imm_fmt][VGX_VA_NRM];
    uint32_t stride = g_vgx.layout.strides[VGX_VA_NRM];
    if (!stride) stride = 3u * ((a.type == VGX_F32) ? 4u : (a.type >= VGX_U16 ? 2u : 1u));
    const uint8_t *p = base + (size_t)idx * stride;
    float out[3] = { 0.0f, 0.0f, 1.0f };
    float scale = (a.type == VGX_S16) ? (1.0f / 16384.0f) : (a.type == VGX_S8) ? (1.0f / 64.0f) : 1.0f;
    for (uint32_t i = 0; i < 3u; ++i) {
        if (a.type == VGX_F32) {
            uint32_t u = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
            memcpy(&out[i], &u, 4u); p += 4u;
        } else if (a.type == VGX_S16) {
            out[i] = (float)(int16_t)(((uint16_t)p[0] << 8) | p[1]) * scale; p += 2u;
        } else {
            out[i] = (float)(int8_t)(*p++) * scale;
        }
    }
    vgx_normal_3f32(out[0], out[1], out[2]);
}

void vgx_normal_1x8(uint8_t idx) { vgx_normal_1x16(idx); }

void vgx_color_4u8(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (!g_vgx.imm_active || !g_vgx.imm_cur_started) return;
    uint8_t *dst = (g_vgx.imm_clr_cursor == 0u) ? g_vgx.imm_cur.col0 : g_vgx.imm_cur.col1;
    dst[0] = r; dst[1] = g; dst[2] = b; dst[3] = a;
    if (g_vgx.imm_clr_cursor < 1u) g_vgx.imm_clr_cursor++;
}

void vgx_color_3u8(uint8_t r, uint8_t g, uint8_t b) {
    vgx_color_4u8(r, g, b, 255u);
}

void vgx_color_1u32(uint32_t rgba) {
    vgx_color_4u8((uint8_t)((rgba >> 24) & 0xFFu),
                  (uint8_t)((rgba >> 16) & 0xFFu),
                  (uint8_t)((rgba >> 8) & 0xFFu),
                  (uint8_t)(rgba & 0xFFu));
}

void vgx_color_1u16(uint16_t rgb565) {
    uint8_t r = (uint8_t)(((rgb565 >> 11) & 0x1Fu) * 255u / 31u);
    uint8_t g = (uint8_t)(((rgb565 >> 5) & 0x3Fu) * 255u / 63u);
    uint8_t b = (uint8_t)((rgb565 & 0x1Fu) * 255u / 31u);
    vgx_color_4u8(r, g, b, 255u);
}

void vgx_color_1x16(uint16_t idx) {
    VgxAttr attr = (g_vgx.imm_clr_cursor == 0u) ? VGX_VA_CLR0 : VGX_VA_CLR1;
    const uint8_t *base = (const uint8_t *)g_vgx.layout.arrays[attr];
    if (!base) { vgx_color_4u8(255u, 255u, 255u, 255u); return; }
    VgxCompType type = g_vgx.layout.vat[g_vgx.imm_fmt][attr].type;
    uint32_t stride = g_vgx.layout.strides[attr] ? g_vgx.layout.strides[attr] : 4u;
    uint8_t rgba[4] = { 255u, 255u, 255u, 255u };
    vgx_dl_decode_color(base + (size_t)idx * stride, type, rgba);
    vgx_color_4u8(rgba[0], rgba[1], rgba[2], rgba[3]);
}

void vgx_color_1x8(uint8_t idx) { vgx_color_1x16(idx); }

void vgx_texcoord_2f32(float s, float t) {
    if (!g_vgx.imm_active || !g_vgx.imm_cur_started) return;
    if (g_vgx.imm_tex_cursor < 4u) {
        g_vgx.imm_cur.uv[g_vgx.imm_tex_cursor][0] = s;
        g_vgx.imm_cur.uv[g_vgx.imm_tex_cursor][1] = t;
    }
    g_vgx.imm_tex_cursor++;
}

void vgx_texcoord_2s16(int16_t s, int16_t t) {
    VgxAttr attr = (VgxAttr)(VGX_VA_TEX0 + (g_vgx.imm_tex_cursor < 8u ? g_vgx.imm_tex_cursor : 0u));
    uint8_t frac = g_vgx.layout.vat[g_vgx.imm_fmt][attr].frac;
    float sc = frac ? (1.0f / (float)(1u << frac)) : 1.0f;
    vgx_texcoord_2f32((float)s * sc, (float)t * sc);
}

void vgx_texcoord_1x16(uint16_t idx) {
    VgxAttr attr = (VgxAttr)(VGX_VA_TEX0 + (g_vgx.imm_tex_cursor < 8u ? g_vgx.imm_tex_cursor : 0u));
    const uint8_t *base = (const uint8_t *)g_vgx.layout.arrays[attr];
    if (!base) { vgx_texcoord_2f32(0.0f, 0.0f); return; }
    VgxVatAttr a = g_vgx.layout.vat[g_vgx.imm_fmt][attr];
    uint32_t comps = (a.cnt == VGX_TEX_S) ? 1u : 2u;
    uint32_t stride = g_vgx.layout.strides[attr];
    if (!stride) stride = comps * ((a.type == VGX_F32) ? 4u : (a.type >= VGX_U16 ? 2u : 1u));
    const uint8_t *p = base + (size_t)idx * stride;
    float uv[2] = { 0.0f, 0.0f };
    float scale = (a.frac && a.type != VGX_F32) ? (1.0f / (float)(1u << a.frac)) : 1.0f;
    for (uint32_t i = 0; i < comps; ++i) {
        if (a.type == VGX_F32) {
            uint32_t u = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
            memcpy(&uv[i], &u, 4u); p += 4u;
        } else if (a.type == VGX_S16) {
            uv[i] = (float)(int16_t)(((uint16_t)p[0] << 8) | p[1]) * scale; p += 2u;
        } else if (a.type == VGX_U16) {
            uv[i] = (float)(((uint16_t)p[0] << 8) | p[1]) * scale; p += 2u;
        } else if (a.type == VGX_S8) {
            uv[i] = (float)(int8_t)(*p++) * scale;
        } else {
            uv[i] = (float)(*p++) * scale;
        }
    }
    vgx_texcoord_2f32(uv[0], uv[1]);
}

void vgx_texcoord_1x8(uint8_t idx) { vgx_texcoord_1x16(idx); }
