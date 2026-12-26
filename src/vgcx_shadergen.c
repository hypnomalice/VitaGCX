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

        fk.stage[s].tex_unit = uses_tex ? (int8_t)(ts->map & 3u) : -1;
        fk.stage[s].uv_idx   = uses_tex ? (uint8_t)(ts->coord < 4u ? ts->coord : 0u) : 0u;
        if (uses_tex) used_uv_mask |= (uint8_t)(1u << fk.stage[s].uv_idx);

        if (uses_ras) {
            if (ts->chan == VGCX_COLOR1A1 || ts->chan == VGCX_COLOR1 || ts->chan == VGCX_ALPHA1) {
                fk.stage[s].ras_chan = 1u;
                used_ch_mask |= 2u;
            } else if (ts->chan == VGCX_COLOR_ZERO || ts->chan == VGCX_COLOR_NULL) {
                fk.stage[s].ras_chan = 2u;
            } else {
                fk.stage[s].ras_chan = 0u;
                used_ch_mask |= 1u;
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

    fk.fog_enable       = (g_vgcx.fog_type != VGCX_FOG_NONE) ? 1u : 0u;
    fk.dst_alpha_enable = g_vgcx.dst_alpha_enable ? 1u : 0u;

    /* ---- Canonical Vertex Key ---- */
    uint8_t nchans = (used_ch_mask & 2u) ? 2u : (g_vgcx.num_chans > 1u ? 2u : 1u);
    vk.num_chans = nchans;
    for (uint8_t c = 0; c < nchans; ++c) {
        const VgcxChanCtrl *cc = &g_vgcx.color_ctrl[c];
        const VgcxChanCtrl *ac = &g_vgcx.alpha_ctrl[c];
        vk.chan[c].color_enable     = cc->enable ? 1u : 0u;
        vk.chan[c].color_mat_src    = (cc->mat_src == VGCX_SRC_VTX) ? 1u : 0u;
        vk.chan[c].alpha_mat_src    = (ac->mat_src == VGCX_SRC_VTX) ? 1u : 0u;
        if (cc->enable) {
            vk.chan[c].color_amb_src    = (cc->amb_src == VGCX_SRC_VTX) ? 1u : 0u;
            vk.chan[c].color_diff_fn    = (uint8_t)cc->diff_fn;
            vk.chan[c].color_attn_fn    = (uint8_t)cc->attn_fn;
            vk.chan[c].color_light_mask = (uint8_t)(cc->light_mask & 0xFFu);
        }
    }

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
        if (tg->src == VGCX_TG_POS)      vk.texgen[t].src_kind = 4u;
        else if (tg->src == VGCX_TG_NRM) vk.texgen[t].src_kind = 5u;
        else if (tg->src >= VGCX_TG_TEX0 && tg->src <= VGCX_TG_TEX3)
            vk.texgen[t].src_kind = (uint8_t)(tg->src - VGCX_TG_TEX0);
        else
            vk.texgen[t].src_kind = 0u;
        vk.texgen[t].identity_mtx = (tg->mtx == VGCX_IDENTITY) ? 1u : 0u;
        vk.texgen[t].manual_scale = tg->manual_scale ? 1u : 0u;
    }

    vk.fog_mode = canonical_fog_mode(g_vgcx.fog_type, &vk.fog_ortho);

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
    bool need_col0 = false;
    bool need_col1 = false;
    bool need_uv01 = false;
    bool need_uv23 = false;
    uint8_t all_lights = 0u;

    for (uint8_t c = 0; c < k->num_chans && c < VGCX_SPEC_MAX_CHANS; ++c) {
        if (k->chan[c].color_enable) {
            all_lights |= k->chan[c].color_light_mask;
            if (k->chan[c].color_light_mask && k->chan[c].color_diff_fn != VGCX_DF_NONE) need_nrm = true;
            if (k->chan[c].color_amb_src) { if (c == 0) need_col0 = true; else need_col1 = true; }
        }
        if (k->chan[c].color_mat_src || k->chan[c].alpha_mat_src) {
            if (c == 0) need_col0 = true; else need_col1 = true;
        }
    }
    for (uint8_t t = 0; t < k->num_tex_gens && t < VGCX_SPEC_MAX_TEXGENS; ++t) {
        if (!k->texgen[t].active) continue;
        if (k->texgen[t].src_kind == 5u) need_nrm = true;
        if (k->texgen[t].src_kind <= 1u) need_uv01 = true;
        if (k->texgen[t].src_kind == 2u || k->texgen[t].src_kind == 3u) need_uv23 = true;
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

    cg_addf(&sb, "    uniform float4 u_proj[4],\n");
    cg_addf(&sb, "    uniform float4 u_mv[3],\n");
    if (need_nrm) cg_addf(&sb, "    uniform float4 u_nrm_mtx[3],\n");
    cg_addf(&sb, "    uniform float4 u_chan_mat[%u],\n", (unsigned)(k->num_chans ? k->num_chans : 1u));
    cg_addf(&sb, "    uniform float4 u_chan_amb[%u],\n", (unsigned)(k->num_chans ? k->num_chans : 1u));
    if (max_light_idx > 0u) {
        cg_addf(&sb, "    uniform float4 u_light_pos[%u],\n", (unsigned)max_light_idx);
        cg_addf(&sb, "    uniform float4 u_light_dir[%u],\n", (unsigned)max_light_idx);
        cg_addf(&sb, "    uniform float4 u_light_col[%u],\n", (unsigned)max_light_idx);
        cg_addf(&sb, "    uniform float4 u_light_attn[%u],\n", (unsigned)max_light_idx);
    }
    if (active_tgens > 0u) {
        cg_addf(&sb, "    uniform float4 u_texgen_cfg[%u],\n", (unsigned)active_tgens);
        cg_addf(&sb, "    uniform float4 u_texmtx[%u],\n", (unsigned)(active_tgens * 3u));
    }
    if (k->fog_mode > 0u) {
        cg_addf(&sb, "    uniform float4 u_fog_params,\n");
    }

    cg_addf(&sb, "    out float4 o_pos  : POSITION,\n");
    cg_addf(&sb, "    out float4 o_col0 : TEXCOORD0,\n");
    cg_addf(&sb, "    out float4 o_uv01 : TEXCOORD1,\n");
    cg_addf(&sb, "    out float  o_fog  : TEXCOORD2");
    if (k->num_chans > 1u || active_tgens > 2u) {
        cg_addf(&sb, ",\n    out float4 o_col1 : TEXCOORD3,\n");
        cg_addf(&sb, "    out float4 o_uv23 : TEXCOORD4");
    }
    cg_addf(&sb, "\n) {\n");

    cg_addf(&sb, "    float4 p4 = float4(a_pos, 1.0f);\n");
    cg_addf(&sb, "    float4 vpos = float4(dot(u_mv[0], p4), dot(u_mv[1], p4), dot(u_mv[2], p4), 1.0f);\n");
    cg_addf(&sb, "    o_pos = float4(dot(u_proj[0], vpos), dot(u_proj[1], vpos), dot(u_proj[2], vpos), dot(u_proj[3], vpos));\n");

    if (need_nrm) {
        cg_addf(&sb, "    float3 vnrm = float3(dot(u_nrm_mtx[0].xyz, a_nrm), dot(u_nrm_mtx[1].xyz, a_nrm), dot(u_nrm_mtx[2].xyz, a_nrm));\n");
        cg_addf(&sb, "    float nlen = length(vnrm); if (nlen > 1e-6f) vnrm /= nlen;\n");
    }

    /* Color channels (fully unrolled, zero branches on inactive lights) */
    for (uint8_t c = 0; c < k->num_chans && c < VGCX_SPEC_MAX_CHANS; ++c) {
        const char *ocol = (c == 0u) ? "o_col0" : "o_col1";
        const char *acol = (c == 0u) ? "a_col0" : "a_col1";
        const char *mrgb = k->chan[c].color_mat_src ? acol : (c == 0u ? "u_chan_mat[0]" : "u_chan_mat[1]");
        const char *ma   = k->chan[c].alpha_mat_src ? acol : (c == 0u ? "u_chan_mat[0]" : "u_chan_mat[1]");

        if (!k->chan[c].color_enable) {
            cg_addf(&sb, "    %s = float4(%s.rgb, %s.a);\n", ocol, mrgb, ma);
        } else {
            const char *argb = k->chan[c].color_amb_src ? acol : (c == 0u ? "u_chan_amb[0]" : "u_chan_amb[1]");
            cg_addf(&sb, "    {\n        float3 acc = %s.rgb;\n", argb);
            for (uint32_t i = 0; i < 8u; ++i) {
                if (!(k->chan[c].color_light_mask & (1u << i))) continue;
                cg_addf(&sb, "        {\n");
                cg_addf(&sb, "            float3 lv = u_light_pos[%u].xyz - vpos.xyz;\n", (unsigned)i);
                cg_addf(&sb, "            float d = length(lv);\n");
                cg_addf(&sb, "            float3 ld = (d > 1e-5f) ? (lv / d) : float3(0.0f, 0.0f, 1.0f);\n");
                if (k->chan[c].color_attn_fn == VGCX_AF_SPEC) {
                    cg_addf(&sb, "            float ndh = max(dot(vnrm, u_light_dir[%u].xyz), 0.0f);\n", (unsigned)i);
                    cg_addf(&sb, "            float sp = (dot(vnrm, u_light_pos[%u].xyz) >= 0.0f) ? max(u_light_attn[%u].x + u_light_attn[%u].y * ndh, 0.0f) * ndh : 0.0f;\n",
                            (unsigned)i, (unsigned)i, (unsigned)i);
                    cg_addf(&sb, "            acc += u_light_col[%u].rgb * sp;\n", (unsigned)i);
                } else {
                    if (k->chan[c].color_diff_fn == VGCX_DF_CLAMP)
                        cg_addf(&sb, "            float df = max(dot(vnrm, ld), 0.0f);\n");
                    else if (k->chan[c].color_diff_fn == VGCX_DF_SIGN)
                        cg_addf(&sb, "            float df = dot(vnrm, ld);\n");
                    else
                        cg_addf(&sb, "            float df = 1.0f;\n");

                    if (k->chan[c].color_attn_fn == VGCX_AF_SPOT) {
                        cg_addf(&sb, "            float ca = max(dot(-ld, u_light_dir[%u].xyz), 0.0f);\n", (unsigned)i);
                        cg_addf(&sb, "            float att = max(u_light_attn[%u].x + u_light_attn[%u].y * ca, 0.0f) / max(u_light_attn[%u].z + u_light_attn[%u].w * d, 1e-5f);\n",
                                (unsigned)i, (unsigned)i, (unsigned)i, (unsigned)i);
                        cg_addf(&sb, "            acc += u_light_col[%u].rgb * (df * att);\n", (unsigned)i);
                    } else {
                        cg_addf(&sb, "            acc += u_light_col[%u].rgb * df;\n", (unsigned)i);
                    }
                }
                cg_addf(&sb, "        }\n");
            }
            cg_addf(&sb, "        %s = float4(saturate(acc) * %s.rgb, %s.a);\n    }\n", ocol, mrgb, ma);
        }
    }
    if (k->num_chans <= 1u && active_tgens > 2u) {
        cg_addf(&sb, "    o_col1 = float4(1.0f, 1.0f, 1.0f, 1.0f);\n");
    }

    /* TexCoord generation (identity matrix bypasses 3x4 dot products completely) */
    cg_addf(&sb, "    float2 uv_out[4];\n");
    for (uint32_t t = 0; t < 4u; ++t) {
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
        case 5u: src_expr = "float4(vnrm, 1.0f)";            raw_uv2 = "vnrm.xy";   break;
        default: break;
        }
        if (k->texgen[t].identity_mtx && !k->texgen[t].is_3x4) {
            if (k->texgen[t].manual_scale)
                cg_addf(&sb, "    uv_out[%u] = %s * u_texgen_cfg[%u].w;\n", (unsigned)t, raw_uv2, (unsigned)t);
            else
                cg_addf(&sb, "    uv_out[%u] = %s;\n", (unsigned)t, raw_uv2);
        } else {
            uint32_t b = t * 3u;
            cg_addf(&sb, "    {\n        float4 ts = %s;\n", src_expr);
            cg_addf(&sb, "        float s = dot(u_texmtx[%u], ts);\n", (unsigned)(b + 0u));
            cg_addf(&sb, "        float r = dot(u_texmtx[%u], ts);\n", (unsigned)(b + 1u));
            if (k->texgen[t].is_3x4) {
                cg_addf(&sb, "        float q = dot(u_texmtx[%u], ts);\n", (unsigned)(b + 2u));
                cg_addf(&sb, "        if (abs(q) > 1e-5f) { s /= q; r /= q; }\n");
            }
            if (k->texgen[t].manual_scale)
                cg_addf(&sb, "        uv_out[%u] = float2(s, r) * u_texgen_cfg[%u].w;\n    }\n", (unsigned)t, (unsigned)t);
            else
                cg_addf(&sb, "        uv_out[%u] = float2(s, r);\n    }\n", (unsigned)t);
        }
    }
    cg_addf(&sb, "    o_uv01 = float4(uv_out[0], uv_out[1]);\n");
    if (k->num_chans > 1u || active_tgens > 2u) {
        cg_addf(&sb, "    o_uv23 = float4(uv_out[2], uv_out[3]);\n");
    }

    /* Fog (exact mode, zero branches) */
    if (k->fog_mode == 0u) {
        cg_addf(&sb, "    o_fog = 0.0f;\n");
    } else {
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
 * Specialized Fragment Shader Cg Emitter (Zero Loops, Exact TEV, No Discard if Opaque)
 * ========================================================================= */

static const char *tev_carg_expr(uint8_t arg, uint8_t stage, char tmp[32]) {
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
    case VGCX_CC_ONE:   return "float3(1.0f, 1.0f, 1.0f)";
    case VGCX_CC_HALF:  return "float3(0.5f, 0.5f, 0.5f)";
    case VGCX_CC_KONST:
        snprintf(tmp, 32, "u_tev_kcolor[%u].rgb", (unsigned)stage);
        return tmp;
    case VGCX_CC_ZERO:
    default:           return "float3(0.0f, 0.0f, 0.0f)";
    }
}

static const char *tev_aarg_expr(uint8_t arg, uint8_t stage, char tmp[32]) {
    switch (arg) {
    case VGCX_CA_APREV: return "r0.a";
    case VGCX_CA_A0:    return "r1.a";
    case VGCX_CA_A1:    return "r2.a";
    case VGCX_CA_A2:    return "r3.a";
    case VGCX_CA_TEXA:  return "tex.a";
    case VGCX_CA_RASA:  return "ras.a";
    case VGCX_CA_KONST:
        snprintf(tmp, 32, "u_tev_kcolor[%u].a", (unsigned)stage);
        return tmp;
    case VGCX_CA_ZERO:
    default:           return "0.0f";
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
    case VGCX_LESS:    cg_addf(sb, "    bool %s = (out_col.a <  %s - 0.0019f);\n", var_name, ref_expr); break;
    case VGCX_EQUAL:   cg_addf(sb, "    bool %s = (abs(out_col.a - %s) < 0.002f);\n", var_name, ref_expr); break;
    case VGCX_LEQUAL:  cg_addf(sb, "    bool %s = (out_col.a <= %s + 0.0019f);\n", var_name, ref_expr); break;
    case VGCX_GREATER: cg_addf(sb, "    bool %s = (out_col.a >  %s + 0.0019f);\n", var_name, ref_expr); break;
    case VGCX_NEQUAL:  cg_addf(sb, "    bool %s = (abs(out_col.a - %s) >= 0.002f);\n", var_name, ref_expr); break;
    case VGCX_GEQUAL:  cg_addf(sb, "    bool %s = (out_col.a >= %s - 0.0019f);\n", var_name, ref_expr); break;
    case VGCX_ALWAYS:
    default:          cg_addf(sb, "    bool %s = true;\n", var_name); break;
    }
}

size_t vgcx_shadergen_emit_frag_cg(const VgcxFragKey *k, char *out_buf, size_t buf_cap) {
    if (!k || !out_buf || buf_cap < 256u || k->num_stages == 0u || k->num_stages > VGCX_SPEC_MAX_STAGES) {
        return 0u;
    }
    CgBuf sb = { out_buf, buf_cap, 0u, false };

    uint8_t tex_mask = 0u;
    bool need_col1 = false;
    bool need_uv23 = false;
    bool need_konst = false;
    uint8_t reg_read_mask = 0u;

    for (uint8_t s = 0; s < k->num_stages; ++s) {
        if (k->stage[s].tex_unit >= 0 && k->stage[s].tex_unit < 4) {
            tex_mask |= (uint8_t)(1u << k->stage[s].tex_unit);
            if (k->stage[s].uv_idx >= 2u) need_uv23 = true;
        }
        if (k->stage[s].ras_chan == 1u) need_col1 = true;
        for (int i = 0; i < 4; ++i) {
            uint8_t ci = k->stage[s].c_in[i];
            uint8_t ai = k->stage[s].a_in[i];
            if (ci == VGCX_CC_KONST || ai == VGCX_CA_KONST) need_konst = true;
            if (ci == VGCX_CC_CPREV || ci == VGCX_CC_APREV || ai == VGCX_CA_APREV) reg_read_mask |= 1u;
            if (ci == VGCX_CC_C0    || ci == VGCX_CC_A0    || ai == VGCX_CA_A0)    reg_read_mask |= 2u;
            if (ci == VGCX_CC_C1    || ci == VGCX_CC_A1    || ai == VGCX_CA_A1)    reg_read_mask |= 4u;
            if (ci == VGCX_CC_C2    || ci == VGCX_CC_A2    || ai == VGCX_CA_A2)    reg_read_mask |= 8u;
        }
    }

    cg_addf(&sb, "/* SPDX-License-Identifier: MIT - VitaGCX Specialized Fragment Shader */\n");
    cg_addf(&sb, "float4 main(\n");
    cg_addf(&sb, "    float4 v_col0 : TEXCOORD0,\n");
    cg_addf(&sb, "    float4 v_uv01 : TEXCOORD1,\n");
    cg_addf(&sb, "    float  v_fog  : TEXCOORD2");
    if (need_col1 || need_uv23) {
        cg_addf(&sb, ",\n    float4 v_col1 : TEXCOORD3,\n");
        cg_addf(&sb, "    float4 v_uv23 : TEXCOORD4");
    }
    for (uint32_t u = 0; u < 4u; ++u) {
        if (tex_mask & (1u << u)) {
            cg_addf(&sb, ",\n    uniform sampler2D u_tex%u : TEXUNIT%u", (unsigned)u, (unsigned)u);
        }
    }
    if (reg_read_mask) {
        cg_addf(&sb, ",\n    uniform float4 u_tev_reg_init[4]");
    }
    if (need_konst) {
        cg_addf(&sb, ",\n    uniform float4 u_tev_kcolor[%u]", (unsigned)k->num_stages);
    }
    if (k->alpha_enabled) {
        cg_addf(&sb, ",\n    uniform float4 u_alpha_cfg");
    }
    if (k->fog_enable) {
        cg_addf(&sb, ",\n    uniform float4 u_fog_color");
    }
    if (k->dst_alpha_enable) {
        cg_addf(&sb, ",\n    uniform float4 u_tev_meta");
    }
    cg_addf(&sb, "\n) : COLOR {\n");

    for (uint32_t r = 0; r < 4u; ++r) {
        if (reg_read_mask & (1u << r)) {
            cg_addf(&sb, "    float4 r%u = u_tev_reg_init[%u];\n", (unsigned)r, (unsigned)r);
        } else {
            cg_addf(&sb, "    float4 r%u = float4(0.0f, 0.0f, 0.0f, 0.0f);\n", (unsigned)r);
        }
    }

    for (uint8_t s = 0; s < k->num_stages; ++s) {
        const char *uv_expr = "v_uv01.xy";
        if (k->stage[s].uv_idx == 1u) uv_expr = "v_uv01.zw";
        else if (k->stage[s].uv_idx == 2u) uv_expr = "v_uv23.xy";
        else if (k->stage[s].uv_idx == 3u) uv_expr = "v_uv23.zw";

        char tsw[6], rsw[6];
        emit_swizzle_suffix(k->stage[s].tex_swap, tsw);
        emit_swizzle_suffix(k->stage[s].ras_swap, rsw);

        cg_addf(&sb, "    {\n");
        if (k->stage[s].tex_unit >= 0) {
            cg_addf(&sb, "        float4 tex = tex2D(u_tex%d, %s)%s;\n",
                    (int)k->stage[s].tex_unit, uv_expr, tsw);
        } else {
            cg_addf(&sb, "        float4 tex = float4(1.0f, 1.0f, 1.0f, 1.0f);\n");
        }
        if (k->stage[s].ras_chan == 0u)      cg_addf(&sb, "        float4 ras = v_col0%s;\n", rsw);
        else if (k->stage[s].ras_chan == 1u) cg_addf(&sb, "        float4 ras = v_col1%s;\n", rsw);
        else                                 cg_addf(&sb, "        float4 ras = float4(0.0f, 0.0f, 0.0f, 0.0f);\n");

        /* Color combiner */
        char ta[32], tb[32], tc[32], td[32];
        const char *ca = tev_carg_expr(k->stage[s].c_in[0], s, ta);
        const char *cb = tev_carg_expr(k->stage[s].c_in[1], s, tb);
        const char *cc = tev_carg_expr(k->stage[s].c_in[2], s, tc);
        const char *cd = tev_carg_expr(k->stage[s].c_in[3], s, td);

        if (k->stage[s].c_op >= VGCX_TEV_COMP_R8_GT) {
            uint8_t op = k->stage[s].c_op;
            if (op == VGCX_TEV_COMP_R8_GT)
                cg_addf(&sb, "        float3 cr = %s + (((%s).r > (%s).r) ? %s : float3(0.0f,0.0f,0.0f));\n", cd, ca, cb, cc);
            else if (op == VGCX_TEV_COMP_R8_EQ)
                cg_addf(&sb, "        float3 cr = %s + ((abs((%s).r - (%s).r) < 0.002f) ? %s : float3(0.0f,0.0f,0.0f));\n", cd, ca, cb, cc);
            else if (op == VGCX_TEV_COMP_RGB8_EQ)
                cg_addf(&sb, "        float3 cr = %s + (%s) * step(abs((%s) - (%s)), float3(0.002f,0.002f,0.002f));\n", cd, cc, ca, cb);
            else
                cg_addf(&sb, "        float3 cr = %s + (%s) * step(%s, %s);\n", cd, cc, cb, ca);
        } else {
            const char *sign = (k->stage[s].c_op == VGCX_TEV_SUB) ? "-" : "+";
            const char *bias = (k->stage[s].c_bias == VGCX_TB_ADDHALF) ? " + 0.5f" :
                               (k->stage[s].c_bias == VGCX_TB_SUBHALF) ? " - 0.5f" : "";
            const char *sc   = (k->stage[s].c_scale == VGCX_CS_SCALE_2)  ? " * 2.0f" :
                               (k->stage[s].c_scale == VGCX_CS_SCALE_4)  ? " * 4.0f" :
                               (k->stage[s].c_scale == VGCX_CS_DIVIDE_2) ? " * 0.5f" : "";
            /* Simplify ultra-common PASSCLR/REPLACE/MODULATE patterns for minimal SGX543 ALU ops */
            if (k->stage[s].c_in[0] == VGCX_CC_ZERO && k->stage[s].c_in[1] == VGCX_CC_ZERO &&
                k->stage[s].c_in[2] == VGCX_CC_ZERO && k->stage[s].c_op == VGCX_TEV_ADD) {
                cg_addf(&sb, "        float3 cr = (%s%s)%s;\n", cd, bias, sc);
            } else if (k->stage[s].c_in[0] == VGCX_CC_ZERO && k->stage[s].c_in[3] == VGCX_CC_ZERO &&
                       k->stage[s].c_op == VGCX_TEV_ADD) {
                cg_addf(&sb, "        float3 cr = ((%s) * (%s)%s)%s;\n", cb, cc, bias, sc);
            } else {
                cg_addf(&sb, "        float3 cr = (%s %s lerp(%s, %s, %s)%s)%s;\n", cd, sign, ca, cb, cc, bias, sc);
            }
        }
        cg_addf(&sb, "        r%u.rgb = %s;\n", (unsigned)k->stage[s].c_reg,
                k->stage[s].c_clamp ? "saturate(cr)" : "cr");

        /* Alpha combiner */
        const char *aa = tev_aarg_expr(k->stage[s].a_in[0], s, ta);
        const char *ab = tev_aarg_expr(k->stage[s].a_in[1], s, tb);
        const char *ac = tev_aarg_expr(k->stage[s].a_in[2], s, tc);
        const char *ad = tev_aarg_expr(k->stage[s].a_in[3], s, td);

        if (k->stage[s].a_op >= VGCX_TEV_COMP_R8_GT) {
            if (k->stage[s].a_op == VGCX_TEV_COMP_A8_EQ)
                cg_addf(&sb, "        float ar = %s + ((abs((%s) - (%s)) < 0.002f) ? %s : 0.0f);\n", ad, aa, ab, ac);
            else
                cg_addf(&sb, "        float ar = %s + (((%s) > (%s)) ? %s : 0.0f);\n", ad, aa, ab, ac);
        } else {
            const char *sign = (k->stage[s].a_op == VGCX_TEV_SUB) ? "-" : "+";
            const char *bias = (k->stage[s].a_bias == VGCX_TB_ADDHALF) ? " + 0.5f" :
                               (k->stage[s].a_bias == VGCX_TB_SUBHALF) ? " - 0.5f" : "";
            const char *sc   = (k->stage[s].a_scale == VGCX_CS_SCALE_2)  ? " * 2.0f" :
                               (k->stage[s].a_scale == VGCX_CS_SCALE_4)  ? " * 4.0f" :
                               (k->stage[s].a_scale == VGCX_CS_DIVIDE_2) ? " * 0.5f" : "";
            if (k->stage[s].a_in[0] == VGCX_CA_ZERO && k->stage[s].a_in[1] == VGCX_CA_ZERO &&
                k->stage[s].a_in[2] == VGCX_CA_ZERO && k->stage[s].a_op == VGCX_TEV_ADD) {
                cg_addf(&sb, "        float ar = (%s%s)%s;\n", ad, bias, sc);
            } else if (k->stage[s].a_in[0] == VGCX_CA_ZERO && k->stage[s].a_in[3] == VGCX_CA_ZERO &&
                       k->stage[s].a_op == VGCX_TEV_ADD) {
                cg_addf(&sb, "        float ar = ((%s) * (%s)%s)%s;\n", ab, ac, bias, sc);
            } else {
                cg_addf(&sb, "        float ar = (%s %s lerp(%s, %s, %s)%s)%s;\n", ad, sign, aa, ab, ac, bias, sc);
            }
        }
        cg_addf(&sb, "        r%u.a = %s;\n", (unsigned)k->stage[s].a_reg,
                k->stage[s].a_clamp ? "saturate(ar)" : "ar");
        cg_addf(&sb, "    }\n");
    }

    cg_addf(&sb, "    float4 out_col = saturate(r0);\n");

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
        cg_addf(&sb, "    out_col.rgb = lerp(out_col.rgb, u_fog_color.rgb, saturate(v_fog));\n");
    }
    if (k->dst_alpha_enable) {
        cg_addf(&sb, "    out_col.a = u_tev_meta.w;\n");
    }
    cg_addf(&sb, "    return out_col;\n");
    cg_addf(&sb, "}\n");
    return sb.overflow ? 0u : sb.len;
}
