/* SPDX-License-Identifier: MIT */
#include "vgcx_internal.h"
#include <stdarg.h>
#include <stdio.h>

/* =========================================================================
 * String Builder Helper
 * ========================================================================= */

typedef struct {
    char  *buf;
    size_t cap;
    size_t len;
    bool   overflow;
} CgBuf;

static void cg_addf(CgBuf *sb, const char *fmt, ...) {
    if (sb->overflow || !sb->buf || sb->cap == 0u) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(sb->buf + sb->len, sb->cap - sb->len, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= sb->cap - sb->len) {
        sb->overflow = true;
    } else {
        sb->len += (size_t)n;
    }
}

/* =========================================================================
 * Canonical Key Extraction & Hashing
 * ========================================================================= */

static uint64_t fnv1a_struct(const void *ptr, size_t bytes) {
    uint64_t h = 0xCBF29CE484222325ull;
    const uint8_t *p = (const uint8_t *)ptr;
    for (size_t i = 0; i < bytes; ++i) {
        h ^= (uint64_t)p[i];
        h *= 0x100000001B3ull;
    }
    return h;
}

uint64_t vgcx_shadergen_hash_vert_key(const VgcxVertKey *key) {
    return key ? fnv1a_struct(key, sizeof(*key)) : 0ull;
}

uint64_t vgcx_shadergen_hash_frag_key(const VgcxFragKey *key) {
    return key ? fnv1a_struct(key, sizeof(*key)) : 0ull;
}

void vgcx_shadergen_vert_name(uint64_t hash, char out_name[VGCX_SPEC_NAME_LEN]) {
    if (!out_name) return;
    snprintf(out_name, VGCX_SPEC_NAME_LEN, "vgcxs_v_%016llx", (unsigned long long)hash);
}

void vgcx_shadergen_frag_name(uint64_t hash, char out_name[VGCX_SPEC_NAME_LEN]) {
    if (!out_name) return;
    snprintf(out_name, VGCX_SPEC_NAME_LEN, "vgcxs_f_%016llx", (unsigned long long)hash);
}

static uint8_t canonical_fog_mode(VgcxFogType ft, uint8_t *out_ortho) {
    *out_ortho = (ft >= VGCX_FOG_ORTHO_LIN) ? 1u : 0u;
    switch (ft) {
    case VGCX_FOG_PERSP_LIN:     case VGCX_FOG_ORTHO_LIN:     return 1u;
    case VGCX_FOG_PERSP_EXP:     case VGCX_FOG_ORTHO_EXP:     return 2u;
    case VGCX_FOG_PERSP_EXP2:    case VGCX_FOG_ORTHO_EXP2:    return 3u;
    case VGCX_FOG_PERSP_REVEXP:  case VGCX_FOG_ORTHO_REVEXP:  return 4u;
    case VGCX_FOG_PERSP_REVEXP2: case VGCX_FOG_ORTHO_REVEXP2: return 5u;
    default: *out_ortho = 0u; return 0u;
    }
}

static bool stage_uses_tex(const VgcxTevStageState *ts) {
    for (int i = 0; i < 4; ++i) {
        if (ts->c_in[i] == VGCX_CC_TEXC || ts->c_in[i] == VGCX_CC_TEXA) return true;
        if (ts->a_in[i] == VGCX_CA_TEXA) return true;
    }
    return false;
}

static bool stage_uses_ras(const VgcxTevStageState *ts) {
    for (int i = 0; i < 4; ++i) {
        if (ts->c_in[i] == VGCX_CC_RASC || ts->c_in[i] == VGCX_CC_RASA) return true;
        if (ts->a_in[i] == VGCX_CA_RASA) return true;
    }
    return false;
}

void vgcx_shadergen_capture_keys(VgcxVertKey *out_vkey, VgcxFragKey *out_fkey) {
    VgcxVertKey vk;
    VgcxFragKey fk;
    memset(&vk, 0, sizeof(vk));
    memset(&fk, 0, sizeof(fk));

    /* ---- Canonical Fragment Key ---- */
    uint8_t nstages = g_vgcx.num_tev_stages;
    if (nstages == 0u) nstages = 1u;
    if (nstages > VGCX_SPEC_MAX_STAGES) nstages = VGCX_SPEC_MAX_STAGES;
    fk.num_stages = nstages;

    uint8_t used_uv_mask = 0u;
    uint8_t used_ch_mask = 0u;

    for (uint8_t s = 0; s < nstages; ++s) {
        const VgcxTevStageState *ts = &g_vgcx.tev[s];
        bool uses_tex = stage_uses_tex(ts) && (ts->map < VGCX_MAX_TEX_MAPS) && (ts->coord < VGCX_MAX_TEX_COORDS);
        bool uses_ras = stage_uses_ras(ts);

        fk.stage[s].tex_unit = uses_tex ? (int8_t)(ts->map & 7u) : -1;
        fk.stage[s].uv_idx   = uses_tex ? (uint8_t)(ts->coord < 4u ? ts->coord : 0u) : 0u;
        if (uses_tex) used_uv_mask |= (uint8_t)(1u << fk.stage[s].uv_idx);

        if (uses_ras) {
            if (ts->chan == VGCX_COLOR1A1 || ts->chan == VGCX_COLOR1 || ts->chan == VGCX_ALPHA1) {
                if (g_vgcx.num_chans >= 2u) {
                    fk.stage[s].ras_chan = 1u;
                    used_ch_mask |= 2u;
                } else {
                    /* GC/Wii XF hardware outputs black (0,0,0,0) for channels >= num_chans */
                    fk.stage[s].ras_chan = 2u;
                }
            } else if (ts->chan == VGCX_COLOR_ZERO || ts->chan == VGCX_COLOR_NULL) {
                fk.stage[s].ras_chan = 2u;
            } else {
                if (g_vgcx.num_chans >= 1u) {
                    fk.stage[s].ras_chan = 0u;
                    used_ch_mask |= 1u;
                } else {
                    fk.stage[s].ras_chan = 2u;
                }
            }
        } else {
            fk.stage[s].ras_chan = 2u;
        }

        for (int i = 0; i < 4; ++i) {
            fk.stage[s].c_in[i] = (uint8_t)ts->c_in[i];
            fk.stage[s].a_in[i] = (uint8_t)ts->a_in[i];
        }
        fk.stage[s].c_op    = (uint8_t)ts->c_op;
        fk.stage[s].c_bias  = (uint8_t)(ts->c_op >= VGCX_TEV_COMP_R8_GT ? VGCX_TB_ZERO : ts->c_bias);
        fk.stage[s].c_scale = (uint8_t)(ts->c_op >= VGCX_TEV_COMP_R8_GT ? VGCX_CS_SCALE_1 : ts->c_scale);
        fk.stage[s].c_clamp = ts->c_clamp ? 1u : 0u;
        fk.stage[s].c_reg   = (uint8_t)(ts->c_reg & 3u);

        fk.stage[s].a_op    = (uint8_t)ts->a_op;
        fk.stage[s].a_bias  = (uint8_t)(ts->a_op >= VGCX_TEV_COMP_R8_GT ? VGCX_TB_ZERO : ts->a_bias);
        fk.stage[s].a_scale = (uint8_t)(ts->a_op >= VGCX_TEV_COMP_R8_GT ? VGCX_CS_SCALE_1 : ts->a_scale);
        fk.stage[s].a_clamp = ts->a_clamp ? 1u : 0u;
        fk.stage[s].a_reg   = (uint8_t)(ts->a_reg & 3u);

        const uint8_t *rsw = g_vgcx.swap_table[ts->ras_swap & 3u];
        const uint8_t *tsw = g_vgcx.swap_table[ts->tex_swap & 3u];
        for (int c = 0; c < 4; ++c) {
            fk.stage[s].ras_swap[c] = uses_ras ? rsw[c] : (uint8_t)c;
            fk.stage[s].tex_swap[c] = uses_tex ? tsw[c] : (uint8_t)c;
        }
    }

    bool alpha_always_pass =
        (g_vgcx.alpha_comp0 == VGCX_ALWAYS && g_vgcx.alpha_comp1 == VGCX_ALWAYS &&
         (g_vgcx.alpha_op == VGCX_AOP_AND || g_vgcx.alpha_op == VGCX_AOP_OR || g_vgcx.alpha_op == VGCX_AOP_XNOR)) ||
        ((g_vgcx.alpha_comp0 == VGCX_ALWAYS || g_vgcx.alpha_comp1 == VGCX_ALWAYS) && g_vgcx.alpha_op == VGCX_AOP_OR);

    if (!alpha_always_pass) {
        fk.alpha_enabled = 1u;
        fk.alpha_comp0   = (uint8_t)g_vgcx.alpha_comp0;
        fk.alpha_comp1   = (uint8_t)g_vgcx.alpha_comp1;
        fk.alpha_op      = (uint8_t)g_vgcx.alpha_op;
    }

    vk.fog_mode = canonical_fog_mode(g_vgcx.fog_type, &vk.fog_ortho);
    fk.fog_enable = (vk.fog_mode != 0u) ? 1u : 0u;
    /* On GC/Wii hardware, GXSetDstAlpha replaces only the alpha written to the EFB *after* blending;
     * it never replaces the source alpha fed into SRCALPHA / INVSRCALPHA blend factors. */
    bool blend_uses_src_alpha =
        (g_vgcx.blend_mode == VGCX_BM_BLEND) &&
        (g_vgcx.blend_src == VGCX_BL_SRCALPHA || g_vgcx.blend_src == VGCX_BL_INVSRCALPHA ||
         g_vgcx.blend_dst == VGCX_BL_SRCALPHA || g_vgcx.blend_dst == VGCX_BL_INVSRCALPHA);
    fk.dst_alpha_enable = (g_vgcx.dst_alpha_enable && !blend_uses_src_alpha) ? 1u : 0u;

    /* ---- Canonical Vertex Key ---- */
    uint8_t ntgens = g_vgcx.num_tex_gens;
    for (uint8_t t = 0; t < VGCX_SPEC_MAX_TEXGENS; ++t) {
        if ((used_uv_mask & (1u << t)) && ntgens <= t) ntgens = (uint8_t)(t + 1u);
    }
    if (ntgens > VGCX_SPEC_MAX_TEXGENS) ntgens = VGCX_SPEC_MAX_TEXGENS;
    vk.num_tex_gens = ntgens;
    for (uint8_t t = 0; t < ntgens; ++t) {
        if (!(used_uv_mask & (1u << t))) continue;
        const VgcxTexGenState *tg = &g_vgcx.texgen[t];
        vk.texgen[t].active = 1u;
        vk.texgen[t].is_3x4 = (tg->func == VGCX_TG_MTX3x4) ? 1u : 0u;
        if (tg->src == VGCX_TG_POS)         vk.texgen[t].src_kind = 4u;
        else if (tg->src == VGCX_TG_NRM)    vk.texgen[t].src_kind = 5u;
        else if (tg->src == VGCX_TG_COLOR0) { vk.texgen[t].src_kind = 6u; used_ch_mask |= 1u; }
        else if (tg->src == VGCX_TG_COLOR1) { vk.texgen[t].src_kind = 7u; used_ch_mask |= 2u; }
        else if (tg->src >= VGCX_TG_TEX0 && tg->src <= VGCX_TG_TEX3)
            vk.texgen[t].src_kind = (uint8_t)(tg->src - VGCX_TG_TEX0);
        else
            vk.texgen[t].src_kind = 0u;
        vk.texgen[t].identity_mtx = (tg->mtx == VGCX_IDENTITY) ? 1u : 0u;
        vk.texgen[t].manual_scale = tg->manual_scale ? 1u : 0u;
        vk.texgen[t].dual_post    = (tg->postmtx >= VGCX_PTTEXMTX0 && tg->postmtx < VGCX_PTIDENTITY) ? 1u : 0u;
        vk.texgen[t].dual_norm    = (vk.texgen[t].dual_post && tg->normalize) ? 1u : 0u;
    }

    uint8_t nchans = (used_ch_mask & 2u) ? 2u : ((used_ch_mask & 1u) ? 1u : 0u);
    vk.num_chans = nchans;
    for (uint8_t c = 0; c < nchans; ++c) {
        const VgcxChanCtrl *cc = &g_vgcx.color_ctrl[c];
        const VgcxChanCtrl *ac = &g_vgcx.alpha_ctrl[c];
        vk.chan[c].color_enable     = cc->enable ? 1u : 0u;
        vk.chan[c].color_mat_src    = (cc->mat_src == VGCX_SRC_VTX) ? 1u : 0u;
        vk.chan[c].alpha_enable     = ac->enable ? 1u : 0u;
        vk.chan[c].alpha_mat_src    = (ac->mat_src == VGCX_SRC_VTX) ? 1u : 0u;
        if (cc->enable) {
            vk.chan[c].color_amb_src    = (cc->amb_src == VGCX_SRC_VTX) ? 1u : 0u;
            vk.chan[c].color_diff_fn    = (uint8_t)cc->diff_fn;
            vk.chan[c].color_attn_fn    = (uint8_t)cc->attn_fn;
            vk.chan[c].color_light_mask = (uint8_t)(cc->light_mask & 0xFFu);
        }
        if (ac->enable) {
            vk.chan[c].alpha_amb_src    = (ac->amb_src == VGCX_SRC_VTX) ? 1u : 0u;
            vk.chan[c].alpha_diff_fn    = (uint8_t)ac->diff_fn;
            vk.chan[c].alpha_attn_fn    = (uint8_t)ac->attn_fn;
            vk.chan[c].alpha_light_mask = (uint8_t)(ac->light_mask & 0xFFu);
        }
    }

    if (out_vkey) *out_vkey = vk;
    if (out_fkey) *out_fkey = fk;
}

/* =========================================================================
 * Specialized Vertex Shader Cg Emitter (Branch-Free, Exact Active Lights/UVs)
 * ========================================================================= */

size_t vgcx_shadergen_emit_vert_cg(const VgcxVertKey *k, char *out_buf, size_t buf_cap) {
    if (!k || !out_buf || buf_cap < 256u) return 0u;
    CgBuf sb = { out_buf, buf_cap, 0u, false };

    bool need_nrm = false;
    bool need_vnrm = false;
    bool need_vpos = (k->fog_mode > 0u);
    bool need_col0 = false;
    bool need_col1 = false;
    bool need_uv01 = false;
    bool need_uv23 = false;
    bool need_mat_u = false;
    bool need_amb_u = false;
    bool need_tg_cfg = false;
    bool need_tg_mtx = false;
    bool need_post_mtx = false;
    bool need_attn = false;
    uint8_t all_lights = 0u;

    for (uint8_t c = 0; c < k->num_chans && c < VGCX_SPEC_MAX_CHANS; ++c) {
        if (k->chan[c].color_enable) {
            all_lights |= k->chan[c].color_light_mask;
            if (k->chan[c].color_light_mask) {
                if (k->chan[c].color_diff_fn != VGCX_DF_NONE || k->chan[c].color_attn_fn != VGCX_AF_NONE) {
                    need_vpos = true;
                }
                if (k->chan[c].color_diff_fn != VGCX_DF_NONE || k->chan[c].color_attn_fn == VGCX_AF_SPEC) {
                    need_nrm = true;
                    need_vnrm = true;
                }
                if (k->chan[c].color_attn_fn != VGCX_AF_NONE) need_attn = true;
            }
            if (k->chan[c].color_amb_src) { if (c == 0) need_col0 = true; else need_col1 = true; }
            else need_amb_u = true;
        }
        if (k->chan[c].alpha_enable) {
            all_lights |= k->chan[c].alpha_light_mask;
            if (k->chan[c].alpha_light_mask) {
                if (k->chan[c].alpha_diff_fn != VGCX_DF_NONE || k->chan[c].alpha_attn_fn != VGCX_AF_NONE) {
                    need_vpos = true;
                }
                if (k->chan[c].alpha_diff_fn != VGCX_DF_NONE || k->chan[c].alpha_attn_fn == VGCX_AF_SPEC) {
                    need_nrm = true;
                    need_vnrm = true;
                }
                if (k->chan[c].alpha_attn_fn != VGCX_AF_NONE) need_attn = true;
            }
            if (k->chan[c].alpha_amb_src) { if (c == 0) need_col0 = true; else need_col1 = true; }
            else need_amb_u = true;
        }
        if (k->chan[c].color_mat_src || k->chan[c].alpha_mat_src) {
            if (c == 0) need_col0 = true; else need_col1 = true;
        }
        if (!k->chan[c].color_mat_src || !k->chan[c].alpha_mat_src) {
            need_mat_u = true;
        }
    }
    for (uint8_t t = 0; t < k->num_tex_gens && t < VGCX_SPEC_MAX_TEXGENS; ++t) {
        if (!k->texgen[t].active) continue;
        if (k->texgen[t].src_kind == 5u) need_nrm = true;
        if (k->texgen[t].src_kind <= 1u) need_uv01 = true;
        if (k->texgen[t].src_kind == 2u || k->texgen[t].src_kind == 3u) need_uv23 = true;
        if (k->texgen[t].manual_scale) need_tg_cfg = true;
        if (!k->texgen[t].identity_mtx || k->texgen[t].is_3x4) need_tg_mtx = true;
        if (k->texgen[t].dual_post) need_post_mtx = true;
    }

    uint32_t max_light_idx = 0u;
    for (uint32_t i = 0; i < 8u; ++i) {
        if (all_lights & (1u << i)) max_light_idx = i + 1u;
    }
    uint32_t active_tgens = 0u;
    for (uint32_t t = 0; t < VGCX_SPEC_MAX_TEXGENS; ++t) {
        if (k->texgen[t].active) active_tgens = t + 1u;
    }

    cg_addf(&sb, "/* SPDX-License-Identifier: MIT - VitaGCX Specialized Vertex Shader */\n");
    cg_addf(&sb, "void main(\n");
    cg_addf(&sb, "    float3 a_pos,\n");
    if (need_nrm)  cg_addf(&sb, "    float3 a_nrm,\n");
    if (need_col0) cg_addf(&sb, "    float4 a_col0,\n");
    if (need_col1) cg_addf(&sb, "    float4 a_col1,\n");
    if (need_uv01) cg_addf(&sb, "    float4 a_uv01,\n");
    if (need_uv23) cg_addf(&sb, "    float4 a_uv23,\n");

    if (need_vpos) {
        cg_addf(&sb, "    uniform float4 u_proj[4],\n");
        cg_addf(&sb, "    uniform float4 u_mv[3],\n");
    } else {
        cg_addf(&sb, "    uniform float4 u_mvp[4],\n");
    }
    if (need_vnrm) cg_addf(&sb, "    uniform float4 u_nrm_mtx[3],\n");
    if (need_mat_u) cg_addf(&sb, "    uniform float4 u_chan_mat[%u],\n", (unsigned)(k->num_chans ? k->num_chans : 1u));
    if (need_amb_u) cg_addf(&sb, "    uniform float4 u_chan_amb[%u],\n", (unsigned)(k->num_chans ? k->num_chans : 1u));
    if (max_light_idx > 0u) {
        if (need_vpos) cg_addf(&sb, "    uniform float4 u_light_pos[%u],\n", (unsigned)max_light_idx);
        if (need_attn) cg_addf(&sb, "    uniform float4 u_light_dir[%u],\n", (unsigned)max_light_idx);
        cg_addf(&sb, "    uniform float4 u_light_col[%u],\n", (unsigned)max_light_idx);
        if (need_attn) {
            cg_addf(&sb, "    uniform float4 u_light_attn[%u],\n", (unsigned)max_light_idx);
            cg_addf(&sb, "    uniform float4 u_light_attn2[%u],\n", (unsigned)max_light_idx);
        }
    }
    if (need_tg_cfg && active_tgens > 0u) {
        cg_addf(&sb, "    uniform float4 u_texgen_cfg[%u],\n", (unsigned)active_tgens);
    }
    if (need_tg_mtx && active_tgens > 0u) {
        cg_addf(&sb, "    uniform float4 u_texmtx[%u],\n", (unsigned)(active_tgens * 3u));
    }
    if (need_post_mtx && active_tgens > 0u) {
        cg_addf(&sb, "    uniform float4 u_postmtx[%u],\n", (unsigned)(active_tgens * 3u));
    }
    if (k->fog_mode > 0u) {
        cg_addf(&sb, "    uniform float4 u_fog_params,\n");
    }

    cg_addf(&sb, "    out float4 o_pos  : POSITION");
    if (k->num_chans > 0u) {
        cg_addf(&sb, ",\n    out float4 o_col0 : TEXCOORD0");
    }
    if (active_tgens >= 2u) {
        cg_addf(&sb, ",\n    out float4 o_uv01 : TEXCOORD1");
    } else if (active_tgens == 1u) {
        cg_addf(&sb, ",\n    out float2 o_uv0  : TEXCOORD1");
    }
    if (k->fog_mode > 0u) {
        cg_addf(&sb, ",\n    out float  o_fog  : TEXCOORD2");
    }
    if (k->num_chans > 1u) {
        cg_addf(&sb, ",\n    out float4 o_col1 : TEXCOORD3");
    }
    if (active_tgens > 2u) {
        cg_addf(&sb, ",\n    out float4 o_uv23 : TEXCOORD4");
    }
    cg_addf(&sb, "\n) {\n");

    cg_addf(&sb, "    float4 p4 = float4(a_pos, 1.0f);\n");
    if (need_vpos) {
        cg_addf(&sb, "    float4 vpos = float4(dot(u_mv[0], p4), dot(u_mv[1], p4), dot(u_mv[2], p4), 1.0f);\n");
        cg_addf(&sb, "    o_pos = float4(dot(u_proj[0], vpos), dot(u_proj[1], vpos), dot(u_proj[2], vpos), dot(u_proj[3], vpos));\n");
    } else {
        cg_addf(&sb, "    o_pos = float4(dot(u_mvp[0], p4), dot(u_mvp[1], p4), dot(u_mvp[2], p4), dot(u_mvp[3], p4));\n");
    }
    cg_addf(&sb, "    {\n");
    cg_addf(&sb, "        float z_sl = max(abs(o_pos.w), 1.0f) * 1e-4f;\n");
    cg_addf(&sb, "        float z_fx = o_pos.z;\n");
    cg_addf(&sb, "        z_fx = (o_pos.w > 0.0f && z_fx < 0.0f && z_fx >= -z_sl) ? 0.0f : z_fx;\n");
    cg_addf(&sb, "        z_fx = (o_pos.w > 0.0f && z_fx > o_pos.w && z_fx <= o_pos.w + z_sl) ? o_pos.w : z_fx;\n");
    cg_addf(&sb, "        o_pos = float4(o_pos.x, o_pos.y, z_fx, o_pos.w);\n");
    cg_addf(&sb, "    }\n");

    if (need_vnrm) {
        cg_addf(&sb, "    float3 vnrm = float3(dot(u_nrm_mtx[0].xyz, a_nrm), dot(u_nrm_mtx[1].xyz, a_nrm), dot(u_nrm_mtx[2].xyz, a_nrm));\n");
        cg_addf(&sb, "    float nlen = length(vnrm);\n");
        cg_addf(&sb, "    vnrm = vnrm * ((nlen > 1e-6f) ? (1.0f / nlen) : 0.0f);\n");
    }

    /* Color & Alpha channels (branchless FP32 GX math, overflow-safe directional lights) */
    for (uint8_t c = 0; c < k->num_chans && c < VGCX_SPEC_MAX_CHANS; ++c) {
        const char *ocol = (c == 0u) ? "o_col0" : "o_col1";
        const char *acol = (c == 0u) ? "a_col0" : "a_col1";
        const char *mrgb = k->chan[c].color_mat_src ? acol : (c == 0u ? "u_chan_mat[0]" : "u_chan_mat[1]");
        const char *ma   = k->chan[c].alpha_mat_src ? acol : (c == 0u ? "u_chan_mat[0]" : "u_chan_mat[1]");
        bool shared_ca = k->chan[c].color_enable && k->chan[c].alpha_enable &&
                         k->chan[c].color_light_mask == k->chan[c].alpha_light_mask &&
                         k->chan[c].color_diff_fn == k->chan[c].alpha_diff_fn &&
                         k->chan[c].color_attn_fn == k->chan[c].alpha_attn_fn;

        /* RGB channel (and Alpha too when both use identical light settings) */
        if (!k->chan[c].color_enable) {
            cg_addf(&sb, "    float3 ch%u_rgb = %s.rgb;\n", (unsigned)c, mrgb);
        } else {
            const char *argb = k->chan[c].color_amb_src ? acol : (c == 0u ? "u_chan_amb[0]" : "u_chan_amb[1]");
            const char *aa_s = k->chan[c].alpha_amb_src ? acol : (c == 0u ? "u_chan_amb[0]" : "u_chan_amb[1]");
            cg_addf(&sb, "    float3 ch%u_rgb;\n", (unsigned)c);
            if (shared_ca) cg_addf(&sb, "    float ch%u_a;\n", (unsigned)c);
            cg_addf(&sb, "    {\n        float4 acc = float4(%s.rgb, %s.a);\n", argb, shared_ca ? aa_s : argb);
            for (uint32_t i = 0; i < 8u; ++i) {
                if (!(k->chan[c].color_light_mask & (1u << i))) continue;
                if (k->chan[c].color_attn_fn == VGCX_AF_NONE && k->chan[c].color_diff_fn == VGCX_DF_NONE) {
                    cg_addf(&sb, "        acc += u_light_col[%u];\n", (unsigned)i);
                } else {
                    cg_addf(&sb, "        {\n");
                    cg_addf(&sb, "            float3 lv = u_light_pos[%u].xyz - vpos.xyz;\n", (unsigned)i);
                    cg_addf(&sb, "            float lm = max(max(abs(lv.x), abs(lv.y)), abs(lv.z));\n");
                    cg_addf(&sb, "            float3 lvs = lv * (1.0f / max(lm, 1e-6f));\n");
                    cg_addf(&sb, "            float ds = length(lvs);\n");
                    cg_addf(&sb, "            float3 ld = lvs * (1.0f / max(ds, 1e-6f));\n");
                    if (k->chan[c].color_diff_fn == VGCX_DF_CLAMP)
                        cg_addf(&sb, "            float facing = dot(vnrm, ld); float df = max(facing, 0.0f);\n");
                    else if (k->chan[c].color_diff_fn == VGCX_DF_SIGN)
                        cg_addf(&sb, "            float facing = dot(vnrm, ld); float df = facing;\n");
                    else if (k->chan[c].color_attn_fn == VGCX_AF_SPEC)
                        cg_addf(&sb, "            float facing = dot(vnrm, ld); float df = 1.0f;\n");
                    else
                        cg_addf(&sb, "            float df = 1.0f;\n");

                    if (k->chan[c].color_attn_fn == VGCX_AF_SPOT) {
                        cg_addf(&sb, "            float d = min(ds * lm, 1e15f);\n");
                        cg_addf(&sb, "            float ca = max(dot(-ld, u_light_dir[%u].xyz), 0.0f);\n", (unsigned)i);
                        cg_addf(&sb, "            float top = max(u_light_attn[%u].x + ca * (u_light_attn[%u].y + ca * u_light_attn2[%u].x), 0.0f);\n",
                                (unsigned)i, (unsigned)i, (unsigned)i);
                        cg_addf(&sb, "            float bot = u_light_attn[%u].z + d * (u_light_attn[%u].w + d * u_light_attn2[%u].y);\n",
                                (unsigned)i, (unsigned)i, (unsigned)i);
                        cg_addf(&sb, "            float att = clamp(top / (abs(bot) > 1e-20f ? bot : 1e-20f), -1000.0f, 1000.0f);\n");
                        cg_addf(&sb, "            acc += u_light_col[%u] * (df * att);\n", (unsigned)i);
                    } else if (k->chan[c].color_attn_fn == VGCX_AF_SPEC) {
                        cg_addf(&sb, "            float sc = (facing > 0.0f) ? max(dot(vnrm, u_light_dir[%u].xyz), 0.0f) : 0.0f;\n", (unsigned)i);
                        cg_addf(&sb, "            float top = max(u_light_attn[%u].x + sc * (u_light_attn[%u].y + sc * u_light_attn2[%u].x), 0.0f);\n",
                                (unsigned)i, (unsigned)i, (unsigned)i);
                        cg_addf(&sb, "            float3 kd = float3(u_light_attn[%u].z, u_light_attn[%u].w, u_light_attn2[%u].y);\n",
                                (unsigned)i, (unsigned)i, (unsigned)i);
                        if (k->chan[c].color_diff_fn != VGCX_DF_NONE) {
                            cg_addf(&sb, "            kd = kd * (1.0f / max(length(kd), 1e-20f));\n");
                        }
                        cg_addf(&sb, "            float bot = kd.x + sc * (kd.y + sc * kd.z);\n");
                        cg_addf(&sb, "            float att = clamp(top / (abs(bot) > 1e-20f ? bot : 1e-20f), -1000.0f, 1000.0f);\n");
                        cg_addf(&sb, "            acc += u_light_col[%u] * (df * att);\n", (unsigned)i);
                    } else {
                        cg_addf(&sb, "            acc += u_light_col[%u] * df;\n", (unsigned)i);
                    }
                    cg_addf(&sb, "        }\n");
                }
            }
            cg_addf(&sb, "        ch%u_rgb = saturate(acc.rgb) * %s.rgb;\n", (unsigned)c, mrgb);
            if (shared_ca) cg_addf(&sb, "        ch%u_a = saturate(acc.a) * %s.a;\n", (unsigned)c, ma);
            cg_addf(&sb, "    }\n");
        }

        /* Alpha channel (only if not already computed with RGB) */
        if (!shared_ca) {
            if (!k->chan[c].alpha_enable) {
                cg_addf(&sb, "    float ch%u_a = %s.a;\n", (unsigned)c, ma);
            } else {
                const char *aa = k->chan[c].alpha_amb_src ? acol : (c == 0u ? "u_chan_amb[0]" : "u_chan_amb[1]");
                cg_addf(&sb, "    float ch%u_a;\n    {\n        float acc_a = %s.a;\n", (unsigned)c, aa);
                for (uint32_t i = 0; i < 8u; ++i) {
                    if (!(k->chan[c].alpha_light_mask & (1u << i))) continue;
                    if (k->chan[c].alpha_attn_fn == VGCX_AF_NONE && k->chan[c].alpha_diff_fn == VGCX_DF_NONE) {
                        cg_addf(&sb, "        acc_a += u_light_col[%u].a;\n", (unsigned)i);
                    } else {
                        cg_addf(&sb, "        {\n");
                        cg_addf(&sb, "            float3 lv = u_light_pos[%u].xyz - vpos.xyz;\n", (unsigned)i);
                        cg_addf(&sb, "            float lm = max(max(abs(lv.x), abs(lv.y)), abs(lv.z));\n");
                        cg_addf(&sb, "            float3 lvs = lv * (1.0f / max(lm, 1e-6f));\n");
                        cg_addf(&sb, "            float ds = length(lvs);\n");
                        cg_addf(&sb, "            float3 ld = lvs * (1.0f / max(ds, 1e-6f));\n");
                        if (k->chan[c].alpha_diff_fn == VGCX_DF_CLAMP)
                            cg_addf(&sb, "            float facing = dot(vnrm, ld); float df = max(facing, 0.0f);\n");
                        else if (k->chan[c].alpha_diff_fn == VGCX_DF_SIGN)
                            cg_addf(&sb, "            float facing = dot(vnrm, ld); float df = facing;\n");
                        else if (k->chan[c].alpha_attn_fn == VGCX_AF_SPEC)
                            cg_addf(&sb, "            float facing = dot(vnrm, ld); float df = 1.0f;\n");
                        else
                            cg_addf(&sb, "            float df = 1.0f;\n");

                        if (k->chan[c].alpha_attn_fn == VGCX_AF_SPOT) {
                            cg_addf(&sb, "            float d = min(ds * lm, 1e15f);\n");
                            cg_addf(&sb, "            float ca = max(dot(-ld, u_light_dir[%u].xyz), 0.0f);\n", (unsigned)i);
                            cg_addf(&sb, "            float top = max(u_light_attn[%u].x + ca * (u_light_attn[%u].y + ca * u_light_attn2[%u].x), 0.0f);\n",
                                    (unsigned)i, (unsigned)i, (unsigned)i);
                            cg_addf(&sb, "            float bot = u_light_attn[%u].z + d * (u_light_attn[%u].w + d * u_light_attn2[%u].y);\n",
                                    (unsigned)i, (unsigned)i, (unsigned)i);
                            cg_addf(&sb, "            float att = clamp(top / (abs(bot) > 1e-20f ? bot : 1e-20f), -1000.0f, 1000.0f);\n");
                            cg_addf(&sb, "            acc_a += u_light_col[%u].a * (df * att);\n", (unsigned)i);
                        } else if (k->chan[c].alpha_attn_fn == VGCX_AF_SPEC) {
                            cg_addf(&sb, "            float sc = (facing > 0.0f) ? max(dot(vnrm, u_light_dir[%u].xyz), 0.0f) : 0.0f;\n", (unsigned)i);
                            cg_addf(&sb, "            float top = max(u_light_attn[%u].x + sc * (u_light_attn[%u].y + sc * u_light_attn2[%u].x), 0.0f);\n",
                                    (unsigned)i, (unsigned)i, (unsigned)i);
                            cg_addf(&sb, "            float3 kd = float3(u_light_attn[%u].z, u_light_attn[%u].w, u_light_attn2[%u].y);\n",
                                    (unsigned)i, (unsigned)i, (unsigned)i);
                            if (k->chan[c].alpha_diff_fn != VGCX_DF_NONE) {
                                cg_addf(&sb, "            kd = kd * (1.0f / max(length(kd), 1e-20f));\n");
                            }
                            cg_addf(&sb, "            float bot = kd.x + sc * (kd.y + sc * kd.z);\n");
                            cg_addf(&sb, "            float att = clamp(top / (abs(bot) > 1e-20f ? bot : 1e-20f), -1000.0f, 1000.0f);\n");
                            cg_addf(&sb, "            acc_a += u_light_col[%u].a * (df * att);\n", (unsigned)i);
                        } else {
                            cg_addf(&sb, "            acc_a += u_light_col[%u].a * df;\n", (unsigned)i);
                        }
                        cg_addf(&sb, "        }\n");
                    }
                }
                cg_addf(&sb, "        ch%u_a = saturate(acc_a) * %s.a;\n    }\n", (unsigned)c, ma);
            }
        }

        cg_addf(&sb, "    %s = float4(ch%u_rgb, ch%u_a);\n", ocol, (unsigned)c, (unsigned)c);
    }

    /* TexCoord generation (identity matrix bypasses 3x4 dot products completely) */
    if (active_tgens > 0u) {
        cg_addf(&sb, "    float2 uv_out[4];\n");
        for (uint32_t t = 0; t < active_tgens; ++t) {
            if (t >= k->num_tex_gens || !k->texgen[t].active) {
                cg_addf(&sb, "    uv_out[%u] = float2(0.0f, 0.0f);\n", (unsigned)t);
                continue;
            }
            const char *src_expr = "float4(a_uv01.xy, 1.0f, 1.0f)";
            const char *raw_uv2  = "a_uv01.xy";
            switch (k->texgen[t].src_kind) {
            case 0u: src_expr = "float4(a_uv01.xy, 1.0f, 1.0f)"; raw_uv2 = "a_uv01.xy"; break;
            case 1u: src_expr = "float4(a_uv01.zw, 1.0f, 1.0f)"; raw_uv2 = "a_uv01.zw"; break;
            case 2u: src_expr = "float4(a_uv23.xy, 1.0f, 1.0f)"; raw_uv2 = "a_uv23.xy"; break;
            case 3u: src_expr = "float4(a_uv23.zw, 1.0f, 1.0f)"; raw_uv2 = "a_uv23.zw"; break;
            case 4u: src_expr = "float4(a_pos, 1.0f)";           raw_uv2 = "a_pos.xy";  break;
            case 5u: src_expr = "float4(a_nrm, 1.0f)";           raw_uv2 = "a_nrm.xy";  break;
            case 6u: src_expr = (k->num_chans > 0u) ? "float4(o_col0.rg, 1.0f, 1.0f)" : "float4(1.0f, 1.0f, 1.0f, 1.0f)";
                     raw_uv2  = (k->num_chans > 0u) ? "o_col0.rg" : "float2(1.0f, 1.0f)"; break;
            case 7u: src_expr = (k->num_chans > 1u) ? "float4(o_col1.rg, 1.0f, 1.0f)" : "float4(0.0f, 0.0f, 1.0f, 1.0f)";
                     raw_uv2  = (k->num_chans > 1u) ? "o_col1.rg" : "float2(0.0f, 0.0f)"; break;
            default: break;
            }
            if (k->texgen[t].identity_mtx && !k->texgen[t].is_3x4 && !k->texgen[t].dual_post) {
                if (k->texgen[t].manual_scale)
                    cg_addf(&sb, "    uv_out[%u] = %s * u_texgen_cfg[%u].zw;\n", (unsigned)t, raw_uv2, (unsigned)t);
                else
                    cg_addf(&sb, "    uv_out[%u] = %s;\n", (unsigned)t, raw_uv2);
            } else {
                uint32_t b = t * 3u;
                cg_addf(&sb, "    {\n        float4 ts = %s;\n", src_expr);
                if (k->texgen[t].identity_mtx && !k->texgen[t].is_3x4) {
                    cg_addf(&sb, "        float tc_x = ts.x;\n        float tc_y = ts.y;\n        float tc_z = 1.0f;\n");
                } else if (k->texgen[t].is_3x4) {
                    cg_addf(&sb, "        float tc_x = dot(u_texmtx[%u], ts);\n", (unsigned)(b + 0u));
                    cg_addf(&sb, "        float tc_y = dot(u_texmtx[%u], ts);\n", (unsigned)(b + 1u));
                    cg_addf(&sb, "        float tc_z = dot(u_texmtx[%u], ts);\n", (unsigned)(b + 2u));
                } else {
                    cg_addf(&sb, "        float tc_x = dot(u_texmtx[%u], ts);\n", (unsigned)(b + 0u));
                    cg_addf(&sb, "        float tc_y = dot(u_texmtx[%u], ts);\n", (unsigned)(b + 1u));
                    cg_addf(&sb, "        float tc_z = 1.0f;\n");
                }
                if (k->texgen[t].dual_post) {
                    cg_addf(&sb, "        float3 pt_in = float3(tc_x, tc_y, tc_z);\n");
                    if (k->texgen[t].dual_norm) {
                        cg_addf(&sb, "        float tcl = length(pt_in);\n");
                        cg_addf(&sb, "        pt_in = pt_in * ((tcl > 1e-6f) ? (1.0f / tcl) : 1.0f);\n");
                    }
                    cg_addf(&sb, "        float4 tc4 = float4(pt_in, 1.0f);\n");
                    cg_addf(&sb, "        tc_x = dot(u_postmtx[%u], tc4);\n", (unsigned)(b + 0u));
                    cg_addf(&sb, "        tc_y = dot(u_postmtx[%u], tc4);\n", (unsigned)(b + 1u));
                    cg_addf(&sb, "        tc_z = dot(u_postmtx[%u], tc4);\n", (unsigned)(b + 2u));
                }
                if (k->texgen[t].is_3x4 || k->texgen[t].dual_post) {
                    cg_addf(&sb, "        float inv_q = (abs(tc_z) > 1e-5f) ? (1.0f / tc_z) : 1.0f;\n");
                    cg_addf(&sb, "        tc_x = tc_x * inv_q;\n        tc_y = tc_y * inv_q;\n");
                }
                if (k->texgen[t].manual_scale)
                    cg_addf(&sb, "        uv_out[%u] = float2(tc_x, tc_y) * u_texgen_cfg[%u].zw;\n    }\n", (unsigned)t, (unsigned)t);
                else
                    cg_addf(&sb, "        uv_out[%u] = float2(tc_x, tc_y);\n    }\n", (unsigned)t);
            }
        }
        if (active_tgens == 1u) {
            cg_addf(&sb, "    o_uv0 = uv_out[0];\n");
        } else {
            cg_addf(&sb, "    o_uv01 = float4(uv_out[0], uv_out[1]);\n");
            if (active_tgens > 2u) {
                if (active_tgens == 3u) cg_addf(&sb, "    uv_out[3] = float2(0.0f, 0.0f);\n");
                cg_addf(&sb, "    o_uv23 = float4(uv_out[2], uv_out[3]);\n");
            }
        }
    }

    /* Fog (exact mode, zero branches; completely omitted when disabled) */
    if (k->fog_mode > 0u) {
        cg_addf(&sb, "    float ft = saturate((%s - u_fog_params.y) * u_fog_params.z);\n",
                k->fog_ortho ? "vpos.z" : "-vpos.z");
        switch (k->fog_mode) {
        case 1u: cg_addf(&sb, "    o_fog = ft;\n"); break;
        case 2u: cg_addf(&sb, "    o_fog = 1.0f - exp2(-8.0f * ft);\n"); break;
        case 3u: cg_addf(&sb, "    o_fog = 1.0f - exp2(-8.0f * ft * ft);\n"); break;
        case 4u: cg_addf(&sb, "    o_fog = exp2(-8.0f * (1.0f - ft));\n"); break;
        default: cg_addf(&sb, "    float fu = 1.0f - ft; o_fog = exp2(-8.0f * fu * fu);\n"); break;
        }
    }

    cg_addf(&sb, "}\n");
    return sb.overflow ? 0u : sb.len;
}

/* =========================================================================
 * Specialized Fragment Shader Cg Emitter (USSE2 FP16, Dedup tex2D, Zero-Discard Opaque)
 * ========================================================================= */

static const char *tev_carg_expr(uint8_t arg, uint8_t stage, char tmp[40]) {
    switch (arg) {
    case VGCX_CC_CPREV: return "r0.rgb";
    case VGCX_CC_APREV: return "r0.aaa";
    case VGCX_CC_C0:    return "r1.rgb";
    case VGCX_CC_A0:    return "r1.aaa";
    case VGCX_CC_C1:    return "r2.rgb";
    case VGCX_CC_A1:    return "r2.aaa";
    case VGCX_CC_C2:    return "r3.rgb";
    case VGCX_CC_A2:    return "r3.aaa";
    case VGCX_CC_TEXC:  return "tex.rgb";
    case VGCX_CC_TEXA:  return "tex.aaa";
    case VGCX_CC_RASC:  return "ras.rgb";
    case VGCX_CC_RASA:  return "ras.aaa";
    case VGCX_CC_ONE:   return "half3(1.0h, 1.0h, 1.0h)";
    case VGCX_CC_HALF:  return "half3(0.5h, 0.5h, 0.5h)";
    case VGCX_CC_KONST:
        snprintf(tmp, 40, "(half3)u_tev_kcolor[%u].rgb", (unsigned)stage);
        return tmp;
    case VGCX_CC_ZERO:
    default:           return "half3(0.0h, 0.0h, 0.0h)";
    }
}

static const char *tev_aarg_expr(uint8_t arg, uint8_t stage, char tmp[40]) {
    switch (arg) {
    case VGCX_CA_APREV: return "r0.a";
    case VGCX_CA_A0:    return "r1.a";
    case VGCX_CA_A1:    return "r2.a";
    case VGCX_CA_A2:    return "r3.a";
    case VGCX_CA_TEXA:  return "tex.a";
    case VGCX_CA_RASA:  return "ras.a";
    case VGCX_CA_KONST:
        snprintf(tmp, 40, "(half)u_tev_kcolor[%u].a", (unsigned)stage);
        return tmp;
    case VGCX_CA_ZERO:
    default:           return "0.0h";
    }
}

static void emit_swizzle_suffix(const uint8_t sw[4], char out[6]) {
    static const char ch[4] = { 'r', 'g', 'b', 'a' };
    if (sw[0] == 0u && sw[1] == 1u && sw[2] == 2u && sw[3] == 3u) {
        out[0] = '\0';
        return;
    }
    out[0] = '.';
    out[1] = ch[sw[0] & 3u];
    out[2] = ch[sw[1] & 3u];
    out[3] = ch[sw[2] & 3u];
    out[4] = ch[sw[3] & 3u];
    out[5] = '\0';
}

static void emit_alpha_cmp(CgBuf *sb, uint8_t cmp, const char *ref_expr, const char *var_name) {
    switch (cmp) {
    case VGCX_NEVER:   cg_addf(sb, "    bool %s = false;\n", var_name); break;
    case VGCX_LESS:    cg_addf(sb, "    bool %s = ((float)out_col.a <  %s - 0.0019f);\n", var_name, ref_expr); break;
    case VGCX_EQUAL:   cg_addf(sb, "    bool %s = (abs((float)out_col.a - %s) < 0.002f);\n", var_name, ref_expr); break;
    case VGCX_LEQUAL:  cg_addf(sb, "    bool %s = ((float)out_col.a <= %s + 0.0019f);\n", var_name, ref_expr); break;
    case VGCX_GREATER: cg_addf(sb, "    bool %s = ((float)out_col.a >  %s + 0.0019f);\n", var_name, ref_expr); break;
    case VGCX_NEQUAL:  cg_addf(sb, "    bool %s = (abs((float)out_col.a - %s) >= 0.002f);\n", var_name, ref_expr); break;
    case VGCX_GEQUAL:  cg_addf(sb, "    bool %s = ((float)out_col.a >= %s - 0.0019f);\n", var_name, ref_expr); break;
    case VGCX_ALWAYS:
    default:          cg_addf(sb, "    bool %s = true;\n", var_name); break;
    }
}

static const char *frag_uv_expr(uint8_t uv_idx, bool has_uv1) {
    if (uv_idx == 0u) return has_uv1 ? "v_uv01.xy" : "v_uv0";
    if (uv_idx == 1u) return "v_uv01.zw";
    if (uv_idx == 2u) return "v_uv23.xy";
    return "v_uv23.zw";
}

size_t vgcx_shadergen_emit_frag_cg(const VgcxFragKey *k, char *out_buf, size_t buf_cap) {
    if (!k || !out_buf || buf_cap < 256u || k->num_stages == 0u || k->num_stages > VGCX_SPEC_MAX_STAGES) {
        return 0u;
    }
    CgBuf sb = { out_buf, buf_cap, 0u, false };

    uint8_t tex_mask = 0u;
    bool need_col0 = false;
    bool need_col1 = false;
    bool need_uv0  = false;
    bool need_uv1  = false;
    bool need_uv23 = false;
    bool need_fog  = (k->fog_enable != 0u);
    bool need_konst = false;

    uint8_t written_c = 0u;
    uint8_t written_a = 0u;
    uint8_t read_before_write_mask = 0u;
    uint8_t reg_touched_mask = 0u;

    struct { int8_t unit; uint8_t uv; uint8_t count; } tex_fetches[VGCX_SPEC_MAX_STAGES];
    uint32_t tex_fetch_count = 0u;
    int8_t stage_fetch_idx[VGCX_SPEC_MAX_STAGES];

    for (uint8_t s = 0; s < k->num_stages; ++s) {
        stage_fetch_idx[s] = -1;
        if (k->stage[s].tex_unit >= 0 && k->stage[s].tex_unit < 8) {
            tex_mask |= (uint8_t)(1u << k->stage[s].tex_unit);
            if (k->stage[s].uv_idx == 0u)      need_uv0  = true;
            else if (k->stage[s].uv_idx == 1u) need_uv1  = true;
            else                               need_uv23 = true;

            int8_t found = -1;
            for (uint32_t f = 0; f < tex_fetch_count; ++f) {
                if (tex_fetches[f].unit == k->stage[s].tex_unit &&
                    tex_fetches[f].uv   == k->stage[s].uv_idx) {
                    tex_fetches[f].count++;
                    found = (int8_t)f;
                    break;
                }
            }
            if (found < 0 && tex_fetch_count < VGCX_SPEC_MAX_STAGES) {
                found = (int8_t)tex_fetch_count;
                tex_fetches[tex_fetch_count].unit  = k->stage[s].tex_unit;
                tex_fetches[tex_fetch_count].uv    = k->stage[s].uv_idx;
                tex_fetches[tex_fetch_count].count = 1u;
                tex_fetch_count++;
            }
            stage_fetch_idx[s] = found;
        }
        if (k->stage[s].ras_chan == 0u)      need_col0 = true;
        else if (k->stage[s].ras_chan == 1u) need_col1 = true;

        /* Track read-before-write per register (separate RGB/A channels) so u_tev_reg_init
         * is omitted completely when earlier TEV stages write r0..r3 before any read. */
        for (int i = 0; i < 4; ++i) {
            uint8_t ci = k->stage[s].c_in[i];
            uint8_t ai = k->stage[s].a_in[i];
            if (ci == VGCX_CC_KONST || ai == VGCX_CA_KONST) need_konst = true;
            if (ci <= VGCX_CC_A2) {
                uint8_t r = (uint8_t)(ci >> 1);
                reg_touched_mask |= (uint8_t)(1u << r);
                if ((ci & 1u) == 0u) {
                    if (!(written_c & (1u << r))) read_before_write_mask |= (uint8_t)(1u << r);
                } else {
                    if (!(written_a & (1u << r))) read_before_write_mask |= (uint8_t)(1u << r);
                }
            }
            if (ai <= VGCX_CA_A2) {
                uint8_t r = ai;
                reg_touched_mask |= (uint8_t)(1u << r);
                if (!(written_a & (1u << r))) read_before_write_mask |= (uint8_t)(1u << r);
            }
        }
        uint8_t creg = k->stage[s].c_reg & 3u;
        uint8_t areg = k->stage[s].a_reg & 3u;
        written_c        |= (uint8_t)(1u << creg);
        written_a        |= (uint8_t)(1u << areg);
        reg_touched_mask |= (uint8_t)((1u << creg) | (1u << areg));
    }

    cg_addf(&sb, "/* SPDX-License-Identifier: MIT - VitaGCX Specialized Fragment Shader (FP16) */\n");
    cg_addf(&sb, "half4 main(\n");
    bool first_p = true;
#define EMIT_SEP() do { cg_addf(&sb, "%s", first_p ? "    " : ",\n    "); first_p = false; } while (0)
    bool has_uv01_vec4 = need_uv1 || need_uv23;
    if (need_col0) {
        EMIT_SEP(); cg_addf(&sb, "half4 v_col0 : TEXCOORD0");
    }
    if (has_uv01_vec4) {
        EMIT_SEP(); cg_addf(&sb, "float4 v_uv01 : TEXCOORD1");
    } else if (need_uv0) {
        EMIT_SEP(); cg_addf(&sb, "float2 v_uv0 : TEXCOORD1");
    }
    if (need_fog) {
        EMIT_SEP(); cg_addf(&sb, "half v_fog : TEXCOORD2");
    }
    if (need_col1) {
        EMIT_SEP(); cg_addf(&sb, "half4 v_col1 : TEXCOORD3");
    }
    if (need_uv23) {
        EMIT_SEP(); cg_addf(&sb, "float4 v_uv23 : TEXCOORD4");
    }
    for (uint32_t u = 0; u < 8u; ++u) {
        if (tex_mask & (1u << u)) {
            EMIT_SEP(); cg_addf(&sb, "uniform sampler2D u_tex%u : TEXUNIT%u", (unsigned)u, (unsigned)u);
        }
    }
    if (read_before_write_mask) {
        EMIT_SEP(); cg_addf(&sb, "uniform float4 u_tev_reg_init[4]");
    }
    if (need_konst) {
        EMIT_SEP(); cg_addf(&sb, "uniform float4 u_tev_kcolor[%u]", (unsigned)k->num_stages);
    }
    if (k->alpha_enabled) {
        EMIT_SEP(); cg_addf(&sb, "uniform float4 u_alpha_cfg");
    }
    if (k->fog_enable) {
        EMIT_SEP(); cg_addf(&sb, "uniform float4 u_fog_color");
    }
    if (k->dst_alpha_enable) {
        EMIT_SEP(); cg_addf(&sb, "uniform float4 u_tev_meta");
    }
#undef EMIT_SEP
    cg_addf(&sb, "\n) : COLOR {\n");

    for (uint32_t r = 0; r < 4u; ++r) {
        if (!(reg_touched_mask & (1u << r))) continue;
        if (read_before_write_mask & (1u << r)) {
            cg_addf(&sb, "    half4 r%u = (half4)u_tev_reg_init[%u];\n", (unsigned)r, (unsigned)r);
        } else {
            cg_addf(&sb, "    half4 r%u = half4(0.0h, 0.0h, 0.0h, 0.0h);\n", (unsigned)r);
        }
    }

    /* Hoist deduplicated tex2D fetches shared across multiple TEV stages */
    for (uint32_t f = 0; f < tex_fetch_count; ++f) {
        if (tex_fetches[f].count >= 2u) {
            const char *uv_e = frag_uv_expr(tex_fetches[f].uv, has_uv01_vec4);
            cg_addf(&sb, "    half4 tex_f%u = (half4)tex2D(u_tex%d, %s);\n",
                    (unsigned)f, (int)tex_fetches[f].unit, uv_e);
        }
    }

    for (uint8_t s = 0; s < k->num_stages; ++s) {
        const char *uv_expr = frag_uv_expr(k->stage[s].uv_idx, has_uv01_vec4);

        char tsw[6], rsw[6];
        emit_swizzle_suffix(k->stage[s].tex_swap, tsw);
        emit_swizzle_suffix(k->stage[s].ras_swap, rsw);

        cg_addf(&sb, "    {\n");
        if (k->stage[s].tex_unit >= 0) {
            int8_t fi = stage_fetch_idx[s];
            if (fi >= 0 && tex_fetches[fi].count >= 2u) {
                cg_addf(&sb, "        half4 tex = tex_f%d%s;\n", (int)fi, tsw);
            } else {
                cg_addf(&sb, "        half4 tex = (half4)tex2D(u_tex%d, %s)%s;\n",
                        (int)k->stage[s].tex_unit, uv_expr, tsw);
            }
        } else {
            cg_addf(&sb, "        half4 tex = half4(1.0h, 1.0h, 1.0h, 1.0h);\n");
        }
        if (k->stage[s].ras_chan == 0u)      cg_addf(&sb, "        half4 ras = v_col0%s;\n", rsw);
        else if (k->stage[s].ras_chan == 1u) cg_addf(&sb, "        half4 ras = v_col1%s;\n", rsw);
        else                                 cg_addf(&sb, "        half4 ras = half4(0.0h, 0.0h, 0.0h, 0.0h);\n");

        /* Color combiner (FP16 USSE2 math; 16/24-bit compare promotes safely to float) */
        char ta[40], tb[40], tc[40], td[40];
        const char *ca = tev_carg_expr(k->stage[s].c_in[0], s, ta);
        const char *cb = tev_carg_expr(k->stage[s].c_in[1], s, tb);
        const char *cc = tev_carg_expr(k->stage[s].c_in[2], s, tc);
        const char *cd = tev_carg_expr(k->stage[s].c_in[3], s, td);

        if (k->stage[s].c_op >= VGCX_TEV_COMP_R8_GT) {
            uint8_t op = k->stage[s].c_op;
            if (op == VGCX_TEV_COMP_R8_GT) {
                cg_addf(&sb, "        half3 cr = %s + (((%s).r > (%s).r) ? %s : half3(0.0h,0.0h,0.0h));\n", cd, ca, cb, cc);
            } else if (op == VGCX_TEV_COMP_R8_EQ) {
                cg_addf(&sb, "        half3 cr = %s + ((abs((%s).r - (%s).r) < 0.002h) ? %s : half3(0.0h,0.0h,0.0h));\n", cd, ca, cb, cc);
            } else if (op == VGCX_TEV_COMP_GR16_GT) {
                cg_addf(&sb, "        half3 cr = %s + ((((float)(%s).g * 256.0f + (float)(%s).r) > ((float)(%s).g * 256.0f + (float)(%s).r)) ? %s : half3(0.0h,0.0h,0.0h));\n",
                        cd, ca, ca, cb, cb, cc);
            } else if (op == VGCX_TEV_COMP_GR16_EQ) {
                cg_addf(&sb, "        half3 cr = %s + ((abs(((float)(%s).g * 256.0f + (float)(%s).r) - ((float)(%s).g * 256.0f + (float)(%s).r)) < 0.002f) ? %s : half3(0.0h,0.0h,0.0h));\n",
                        cd, ca, ca, cb, cb, cc);
            } else if (op == VGCX_TEV_COMP_BGR24_GT) {
                cg_addf(&sb, "        half3 cr = %s + ((((float)(%s).b * 65536.0f + (float)(%s).g * 256.0f + (float)(%s).r) > ((float)(%s).b * 65536.0f + (float)(%s).g * 256.0f + (float)(%s).r)) ? %s : half3(0.0h,0.0h,0.0h));\n",
                        cd, ca, ca, ca, cb, cb, cb, cc);
            } else if (op == VGCX_TEV_COMP_BGR24_EQ) {
                cg_addf(&sb, "        half3 cr = %s + ((abs(((float)(%s).b * 65536.0f + (float)(%s).g * 256.0f + (float)(%s).r) - ((float)(%s).b * 65536.0f + (float)(%s).g * 256.0f + (float)(%s).r)) < 0.002f) ? %s : half3(0.0h,0.0h,0.0h));\n",
                        cd, ca, ca, ca, cb, cb, cb, cc);
            } else if (op == VGCX_TEV_COMP_RGB8_EQ) {
                cg_addf(&sb, "        half3 cr = %s + (%s) * step(abs((%s) - (%s)), half3(0.002h,0.002h,0.002h));\n", cd, cc, ca, cb);
            } else {
                /* VGCX_TEV_COMP_RGB8_GT: per-component strict greater-than (not >=) */
                cg_addf(&sb, "        half3 cr = %s + (%s) * half3(((%s).r > (%s).r) ? 1.0h : 0.0h, ((%s).g > (%s).g) ? 1.0h : 0.0h, ((%s).b > (%s).b) ? 1.0h : 0.0h);\n",
                        cd, cc, ca, cb, ca, cb, ca, cb);
            }
        } else {
            const char *sign = (k->stage[s].c_op == VGCX_TEV_SUB) ? "-" : "+";
            const char *bias = (k->stage[s].c_bias == VGCX_TB_ADDHALF) ? " + 0.5h" :
                               (k->stage[s].c_bias == VGCX_TB_SUBHALF) ? " - 0.5h" : "";
            const char *sc   = (k->stage[s].c_scale == VGCX_CS_SCALE_2)  ? " * 2.0h" :
                               (k->stage[s].c_scale == VGCX_CS_SCALE_4)  ? " * 4.0h" :
                               (k->stage[s].c_scale == VGCX_CS_DIVIDE_2) ? " * 0.5h" : "";
            if (k->stage[s].c_in[0] == VGCX_CC_ZERO && k->stage[s].c_in[1] == VGCX_CC_ZERO &&
                k->stage[s].c_in[2] == VGCX_CC_ZERO && k->stage[s].c_op == VGCX_TEV_ADD) {
                cg_addf(&sb, "        half3 cr = (%s%s)%s;\n", cd, bias, sc);
            } else if (k->stage[s].c_in[0] == VGCX_CC_ZERO && k->stage[s].c_in[3] == VGCX_CC_ZERO &&
                       k->stage[s].c_op == VGCX_TEV_ADD) {
                cg_addf(&sb, "        half3 cr = ((%s) * (%s)%s)%s;\n", cb, cc, bias, sc);
            } else if (k->stage[s].c_in[2] == VGCX_CC_ZERO) {
                if (k->stage[s].c_in[3] == VGCX_CC_ZERO && k->stage[s].c_op == VGCX_TEV_ADD)
                    cg_addf(&sb, "        half3 cr = (%s%s)%s;\n", ca, bias, sc);
                else
                    cg_addf(&sb, "        half3 cr = (%s %s %s%s)%s;\n", cd, sign, ca, bias, sc);
            } else if (k->stage[s].c_in[2] == VGCX_CC_ONE) {
                if (k->stage[s].c_in[3] == VGCX_CC_ZERO && k->stage[s].c_op == VGCX_TEV_ADD)
                    cg_addf(&sb, "        half3 cr = (%s%s)%s;\n", cb, bias, sc);
                else
                    cg_addf(&sb, "        half3 cr = (%s %s %s%s)%s;\n", cd, sign, cb, bias, sc);
            } else {
                cg_addf(&sb, "        half3 cr = (%s %s lerp(%s, %s, %s)%s)%s;\n", cd, sign, ca, cb, cc, bias, sc);
            }
        }
        cg_addf(&sb, "        r%u.rgb = %s;\n", (unsigned)k->stage[s].c_reg,
                k->stage[s].c_clamp ? "saturate(cr)" : "cr");

        /* Alpha combiner (FP16 USSE2 math) */
        const char *aa = tev_aarg_expr(k->stage[s].a_in[0], s, ta);
        const char *ab = tev_aarg_expr(k->stage[s].a_in[1], s, tb);
        const char *ac = tev_aarg_expr(k->stage[s].a_in[2], s, tc);
        const char *ad = tev_aarg_expr(k->stage[s].a_in[3], s, td);

        if (k->stage[s].a_op >= VGCX_TEV_COMP_R8_GT) {
            if (k->stage[s].a_op == VGCX_TEV_COMP_A8_EQ)
                cg_addf(&sb, "        half ar = %s + ((abs((%s) - (%s)) < 0.002h) ? %s : 0.0h);\n", ad, aa, ab, ac);
            else
                cg_addf(&sb, "        half ar = %s + (((%s) > (%s)) ? %s : 0.0h);\n", ad, aa, ab, ac);
        } else {
            const char *sign = (k->stage[s].a_op == VGCX_TEV_SUB) ? "-" : "+";
            const char *bias = (k->stage[s].a_bias == VGCX_TB_ADDHALF) ? " + 0.5h" :
                               (k->stage[s].a_bias == VGCX_TB_SUBHALF) ? " - 0.5h" : "";
            const char *sc   = (k->stage[s].a_scale == VGCX_CS_SCALE_2)  ? " * 2.0h" :
                               (k->stage[s].a_scale == VGCX_CS_SCALE_4)  ? " * 4.0h" :
                               (k->stage[s].a_scale == VGCX_CS_DIVIDE_2) ? " * 0.5h" : "";
            if (k->stage[s].a_in[0] == VGCX_CA_ZERO && k->stage[s].a_in[1] == VGCX_CA_ZERO &&
                k->stage[s].a_in[2] == VGCX_CA_ZERO && k->stage[s].a_op == VGCX_TEV_ADD) {
                cg_addf(&sb, "        half ar = (%s%s)%s;\n", ad, bias, sc);
            } else if (k->stage[s].a_in[0] == VGCX_CA_ZERO && k->stage[s].a_in[3] == VGCX_CA_ZERO &&
                       k->stage[s].a_op == VGCX_TEV_ADD) {
                cg_addf(&sb, "        half ar = ((%s) * (%s)%s)%s;\n", ab, ac, bias, sc);
            } else if (k->stage[s].a_in[2] == VGCX_CA_ZERO) {
                if (k->stage[s].a_in[3] == VGCX_CA_ZERO && k->stage[s].a_op == VGCX_TEV_ADD)
                    cg_addf(&sb, "        half ar = (%s%s)%s;\n", aa, bias, sc);
                else
                    cg_addf(&sb, "        half ar = (%s %s %s%s)%s;\n", ad, sign, aa, bias, sc);
            } else {
                cg_addf(&sb, "        half ar = (%s %s lerp(%s, %s, %s)%s)%s;\n", ad, sign, aa, ab, ac, bias, sc);
            }
        }
        cg_addf(&sb, "        r%u.a = %s;\n", (unsigned)k->stage[s].a_reg,
                k->stage[s].a_clamp ? "saturate(ar)" : "ar");
        cg_addf(&sb, "    }\n");
    }

    uint8_t last_c_reg = k->stage[k->num_stages - 1u].c_reg & 3u;
    uint8_t last_a_reg = k->stage[k->num_stages - 1u].a_reg & 3u;
    if (last_c_reg == last_a_reg) {
        cg_addf(&sb, "    half4 out_col = saturate(r%u);\n", (unsigned)last_c_reg);
    } else {
        cg_addf(&sb, "    half4 out_col = saturate(half4(r%u.rgb, r%u.a));\n",
                (unsigned)last_c_reg, (unsigned)last_a_reg);
    }

    if (k->alpha_enabled) {
        emit_alpha_cmp(&sb, k->alpha_comp0, "u_alpha_cfg.y", "p0");
        emit_alpha_cmp(&sb, k->alpha_comp1, "u_alpha_cfg.w", "p1");
        switch (k->alpha_op) {
        case VGCX_AOP_AND:  cg_addf(&sb, "    if (!(p0 && p1)) discard;\n"); break;
        case VGCX_AOP_OR:   cg_addf(&sb, "    if (!(p0 || p1)) discard;\n"); break;
        case VGCX_AOP_XOR:  cg_addf(&sb, "    if (p0 == p1) discard;\n"); break;
        case VGCX_AOP_XNOR: cg_addf(&sb, "    if (p0 != p1) discard;\n"); break;
        default: break;
        }
    }

    if (k->fog_enable) {
        cg_addf(&sb, "    out_col.rgb = lerp(out_col.rgb, (half3)u_fog_color.rgb, saturate(v_fog));\n");
    }
    if (k->dst_alpha_enable) {
        cg_addf(&sb, "    out_col.a = (half)u_tev_meta.w;\n");
    }
    cg_addf(&sb, "    return out_col;\n");
    cg_addf(&sb, "}\n");
    return sb.overflow ? 0u : sb.len;
}
