/* SPDX-License-Identifier: MIT */
#ifndef VITAGCX_HOST_ONLY
#define VITAGCX_HOST_ONLY
#endif
#include <vitagcx/vitagcx.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void dump_file(const char *dir, const char *stem, const char *src, size_t len) {
    if (!dir) return;
    char path[256];
    snprintf(path, sizeof(path), "%s/%s.cg", dir, stem);
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(src, 1u, len, f) == len);
    fclose(f);
}

int main(int argc, char **argv) {
    const char *dump_dir = (argc > 1) ? argv[1] : NULL;

    VgcxDesc desc;
    vgcx_desc_defaults(&desc);
    assert(vgcx_init(&desc) == VGCX_OK);

    char vbuf[8192], fbuf[8192];
    char vname[VGCX_SPEC_NAME_LEN], fname[VGCX_SPEC_NAME_LEN];

    /* Case 1: Opaque lit 1-stage MODULATE (must emit ZERO `discard` and ZERO unused lights!) */
    vgcx_set_num_chans(1);
    vgcx_set_chan_ctrl(VGCX_COLOR0A0, true, VGCX_SRC_REG, VGCX_SRC_REG, VGCX_LIGHT0, VGCX_DF_CLAMP, VGCX_AF_NONE);
    vgcx_set_num_tex_gens(1);
    vgcx_set_tex_coord_gen2(VGCX_TEXCOORD0, VGCX_TG_MTX2x4, VGCX_TG_TEX0, VGCX_IDENTITY, false, VGCX_PTIDENTITY);
    vgcx_set_num_tev_stages(1);
    vgcx_set_tev_order(VGCX_TEVSTAGE0, VGCX_TEXCOORD0, VGCX_TEXMAP0, VGCX_COLOR0A0);
    vgcx_set_tev_op(VGCX_TEVSTAGE0, VGCX_MODULATE);
    vgcx_set_alpha_compare(VGCX_ALWAYS, 0, VGCX_AOP_AND, VGCX_ALWAYS, 0);
    vgcx_set_fog(VGCX_FOG_NONE, 0.0f, 1.0f, 0.5f, 50.0f, (VgcxColor){0,0,0,255});

    VgcxVertKey vk1;
    VgcxFragKey fk1;
    vgcx_shadergen_capture_keys(&vk1, &fk1);
    assert(fk1.alpha_enabled == 0u);
    assert(vk1.texgen[0].identity_mtx == 1u);

    size_t vlen1 = vgcx_shadergen_emit_vert_cg(&vk1, vbuf, sizeof(vbuf));
    size_t flen1 = vgcx_shadergen_emit_frag_cg(&fk1, fbuf, sizeof(fbuf));
    assert(vlen1 > 0u && flen1 > 0u);
    assert(strstr(fbuf, "discard") == NULL); /* Crucial for SGX543 opaque Early-Z/HSR! */
    assert(strstr(fbuf, "half4 main(") != NULL); /* FP16 USSE2 TEV math */
    assert(strstr(fbuf, "u_tev_reg_init") == NULL); /* Stage 0 writes r0 before any read */
    assert(strstr(fbuf, "v_fog") == NULL); /* Unused varying omitted */
    assert(strstr(fbuf, "float2 v_uv0 : TEXCOORD1") != NULL); /* Unused v_uv1 omitted */
    assert(strstr(vbuf, "o_fog") == NULL);
    assert(strstr(vbuf, "out float2 o_uv0  : TEXCOORD1") != NULL);
    assert(strstr(vbuf, "u_light_pos[0].xyz") != NULL);
    assert(strstr(vbuf, "u_light_pos[1].xyz") == NULL); /* Only Light 0 emitted! */

    uint64_t vh1 = vgcx_shadergen_hash_vert_key(&vk1);
    uint64_t fh1 = vgcx_shadergen_hash_frag_key(&fk1);
    vgcx_shadergen_vert_name(vh1, vname);
    vgcx_shadergen_frag_name(fh1, fname);
    dump_file(dump_dir, vname, vbuf, vlen1);
    dump_file(dump_dir, fname, fbuf, flen1);

    /* Case 1b: Unlit fogless REPLACE + 2 stages sampling same (tex0, uv0):
     * Must use pre-multiplied u_mvp (no u_proj/u_mv), omit v_col0/o_col0, deduplicate tex2D,
     * and omit u_tev_reg_init! */
    vgcx_set_chan_ctrl(VGCX_COLOR0A0, false, VGCX_SRC_REG, VGCX_SRC_VTX, 0, VGCX_DF_NONE, VGCX_AF_NONE);
    vgcx_set_num_tev_stages(2);
    vgcx_set_tev_order(VGCX_TEVSTAGE0, VGCX_TEXCOORD0, VGCX_TEXMAP0, VGCX_COLOR_NULL);
    vgcx_set_tev_op(VGCX_TEVSTAGE0, VGCX_REPLACE);
    vgcx_set_tev_order(VGCX_TEVSTAGE1, VGCX_TEXCOORD0, VGCX_TEXMAP0, VGCX_COLOR_NULL);
    vgcx_set_tev_color_in(VGCX_TEVSTAGE1, VGCX_CC_CPREV, VGCX_CC_TEXC, VGCX_CC_HALF, VGCX_CC_ZERO);
    vgcx_set_tev_color_op(VGCX_TEVSTAGE1, VGCX_TEV_ADD, VGCX_TB_ZERO, VGCX_CS_SCALE_1, true, VGCX_TEVPREV);
    vgcx_set_tev_alpha_in(VGCX_TEVSTAGE1, VGCX_CA_ZERO, VGCX_CA_ZERO, VGCX_CA_ZERO, VGCX_CA_APREV);
    vgcx_set_tev_alpha_op(VGCX_TEVSTAGE1, VGCX_TEV_ADD, VGCX_TB_ZERO, VGCX_CS_SCALE_1, true, VGCX_TEVPREV);
    VgcxVertKey vk1b;
    VgcxFragKey fk1b;
    vgcx_shadergen_capture_keys(&vk1b, &fk1b);
    size_t vlen1b = vgcx_shadergen_emit_vert_cg(&vk1b, vbuf, sizeof(vbuf));
    size_t flen1b = vgcx_shadergen_emit_frag_cg(&fk1b, fbuf, sizeof(fbuf));
    assert(vlen1b > 0u && flen1b > 0u);
    assert(strstr(vbuf, "uniform float4 u_mvp[4]") != NULL);
    assert(strstr(vbuf, "u_proj") == NULL && strstr(vbuf, "u_mv[") == NULL);
    assert(strstr(vbuf, "o_col0") == NULL && strstr(fbuf, "v_col0") == NULL);
    assert(strstr(fbuf, "u_tev_reg_init") == NULL);
    /* Exactly ONE tex2D call (deduplicated across stage 0 and stage 1!) */
    const char *first_tex = strstr(fbuf, "tex2D(");
    assert(first_tex != NULL && strstr(first_tex + 6, "tex2D(") == NULL);

    /* Restore Case 1 for canonicalization check */
    vgcx_set_chan_ctrl(VGCX_COLOR0A0, true, VGCX_SRC_REG, VGCX_SRC_REG, VGCX_LIGHT0, VGCX_DF_CLAMP, VGCX_AF_NONE);
    vgcx_set_num_tev_stages(1);
    vgcx_set_tev_order(VGCX_TEVSTAGE0, VGCX_TEXCOORD0, VGCX_TEXMAP0, VGCX_COLOR0A0);
    vgcx_set_tev_op(VGCX_TEVSTAGE0, VGCX_MODULATE);

    /* Canonicalization check: changing unused TEV stage 3 must NOT change hash! */
    vgcx_set_tev_op(VGCX_TEVSTAGE3, VGCX_DECAL);
    VgcxFragKey fk1_dup;
    vgcx_shadergen_capture_keys(NULL, &fk1_dup);
    assert(vgcx_shadergen_hash_frag_key(&fk1_dup) == fh1);

    /* Case 2: 3-stage TEV + KColor + Alpha Compare Cutout + Linear Fog + R<->B swap + 2 channels */
    vgcx_set_num_chans(2);
    vgcx_set_chan_ctrl(VGCX_COLOR0A0, false, VGCX_SRC_REG, VGCX_SRC_VTX, 0, VGCX_DF_NONE, VGCX_AF_NONE);
    vgcx_set_chan_ctrl(VGCX_COLOR1A1, true,  VGCX_SRC_REG, VGCX_SRC_REG, VGCX_LIGHT0 | VGCX_LIGHT2, VGCX_DF_CLAMP, VGCX_AF_SPOT);
    vgcx_set_num_tex_gens(2);
    vgcx_set_tex_coord_gen2(VGCX_TEXCOORD0, VGCX_TG_MTX3x4, VGCX_TG_POS, VGCX_TEXMTX0, false, VGCX_PTIDENTITY);
    vgcx_set_tex_coord_gen2(VGCX_TEXCOORD1, VGCX_TG_MTX2x4, VGCX_TG_TEX1, VGCX_IDENTITY, false, VGCX_PTIDENTITY);
    vgcx_set_num_tev_stages(3);
    vgcx_set_tev_swap_mode_table(VGCX_TEV_SWAP1, VGCX_CH_BLUE, VGCX_CH_GREEN, VGCX_CH_RED, VGCX_CH_ALPHA);
    vgcx_set_tev_swap_mode(VGCX_TEVSTAGE0, VGCX_TEV_SWAP0, VGCX_TEV_SWAP1);
    vgcx_set_tev_order(VGCX_TEVSTAGE0, VGCX_TEXCOORD0, VGCX_TEXMAP0, VGCX_COLOR0A0);
    vgcx_set_tev_op(VGCX_TEVSTAGE0, VGCX_MODULATE);
    vgcx_set_tev_order(VGCX_TEVSTAGE1, VGCX_TEXCOORD1, VGCX_TEXMAP1, VGCX_COLOR1A1);
    vgcx_set_tev_color_in(VGCX_TEVSTAGE1, VGCX_CC_CPREV, VGCX_CC_TEXC, VGCX_CC_KONST, VGCX_CC_RASC);
    vgcx_set_tev_color_op(VGCX_TEVSTAGE1, VGCX_TEV_ADD, VGCX_TB_ADDHALF, VGCX_CS_SCALE_2, true, VGCX_TEVPREV);
    vgcx_set_tev_alpha_in(VGCX_TEVSTAGE1, VGCX_CA_ZERO, VGCX_CA_TEXA, VGCX_CA_KONST, VGCX_CA_APREV);
    vgcx_set_tev_alpha_op(VGCX_TEVSTAGE1, VGCX_TEV_ADD, VGCX_TB_ZERO, VGCX_CS_SCALE_1, true, VGCX_TEVPREV);
    vgcx_set_tev_order(VGCX_TEVSTAGE2, VGCX_TEXCOORD_NULL, VGCX_TEXMAP_NULL, VGCX_COLOR_NULL);
    vgcx_set_tev_color_in(VGCX_TEVSTAGE2, VGCX_CC_CPREV, VGCX_CC_HALF, VGCX_CC_ONE, VGCX_CC_ZERO);
    vgcx_set_tev_color_op(VGCX_TEVSTAGE2, VGCX_TEV_COMP_R8_GT, VGCX_TB_ZERO, VGCX_CS_SCALE_1, true, VGCX_TEVPREV);
    vgcx_set_tev_alpha_in(VGCX_TEVSTAGE2, VGCX_CA_ZERO, VGCX_CA_ZERO, VGCX_CA_ZERO, VGCX_CA_APREV);
    vgcx_set_tev_alpha_op(VGCX_TEVSTAGE2, VGCX_TEV_ADD, VGCX_TB_ZERO, VGCX_CS_SCALE_1, true, VGCX_TEVPREV);
    vgcx_set_alpha_compare(VGCX_GREATER, 128, VGCX_AOP_AND, VGCX_LESS, 250);
    vgcx_set_fog(VGCX_FOG_PERSP_EXP2, 5.0f, 30.0f, 0.5f, 50.0f, (VgcxColor){ 100, 140, 200, 255 });
    vgcx_set_dst_alpha(true, 255);

    VgcxVertKey vk2;
    VgcxFragKey fk2;
    vgcx_shadergen_capture_keys(&vk2, &fk2);
    assert(fk2.alpha_enabled == 1u);
    assert(fk2.fog_enable == 1u);
    assert(fk2.dst_alpha_enable == 1u);

    size_t vlen2 = vgcx_shadergen_emit_vert_cg(&vk2, vbuf, sizeof(vbuf));
    size_t flen2 = vgcx_shadergen_emit_frag_cg(&fk2, fbuf, sizeof(fbuf));
    assert(vlen2 > 0u && flen2 > 0u);
    assert(strstr(fbuf, "discard") != NULL);
    assert(strstr(fbuf, ".bgra") != NULL); /* R<->B swizzle emitted inline! */

    uint64_t vh2 = vgcx_shadergen_hash_vert_key(&vk2);
    uint64_t fh2 = vgcx_shadergen_hash_frag_key(&fk2);
    vgcx_shadergen_vert_name(vh2, vname);
    vgcx_shadergen_frag_name(fh2, fname);
    dump_file(dump_dir, vname, vbuf, vlen2);
    dump_file(dump_dir, fname, fbuf, flen2);

    vgcx_shutdown();
    printf("[PASS] test_vgcx_shadergen (canonical keys, zero-discard opaque, complex TEV+swap+fog Cg codegen)\n");
    return 0;
}
