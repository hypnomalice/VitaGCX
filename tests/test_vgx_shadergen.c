/* SPDX-License-Identifier: MIT */
#ifndef VITAGX_HOST_ONLY
#define VITAGX_HOST_ONLY
#endif
#include <vitagx/vitagx.h>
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

    VgxDesc desc;
    vgx_desc_defaults(&desc);
    assert(vgx_init(&desc) == VGX_OK);

    char vbuf[8192], fbuf[8192];
    char vname[VGX_SPEC_NAME_LEN], fname[VGX_SPEC_NAME_LEN];

    /* Case 1: Opaque lit 1-stage MODULATE (must emit ZERO `discard` and ZERO unused lights!) */
    vgx_set_num_chans(1);
    vgx_set_chan_ctrl(VGX_COLOR0A0, true, VGX_SRC_REG, VGX_SRC_REG, VGX_LIGHT0, VGX_DF_CLAMP, VGX_AF_NONE);
    vgx_set_num_tex_gens(1);
    vgx_set_tex_coord_gen2(VGX_TEXCOORD0, VGX_TG_MTX2x4, VGX_TG_TEX0, VGX_IDENTITY, false, VGX_PTIDENTITY);
    vgx_set_num_tev_stages(1);
    vgx_set_tev_order(VGX_TEVSTAGE0, VGX_TEXCOORD0, VGX_TEXMAP0, VGX_COLOR0A0);
    vgx_set_tev_op(VGX_TEVSTAGE0, VGX_MODULATE);
    vgx_set_alpha_compare(VGX_ALWAYS, 0, VGX_AOP_AND, VGX_ALWAYS, 0);
    vgx_set_fog(VGX_FOG_NONE, 0.0f, 1.0f, 0.5f, 50.0f, (VgxColor){0,0,0,255});

    VgxVertKey vk1;
    VgxFragKey fk1;
    vgx_shadergen_capture_keys(&vk1, &fk1);
    assert(fk1.alpha_enabled == 0u);
    assert(vk1.texgen[0].identity_mtx == 1u);

    size_t vlen1 = vgx_shadergen_emit_vert_cg(&vk1, vbuf, sizeof(vbuf));
    size_t flen1 = vgx_shadergen_emit_frag_cg(&fk1, fbuf, sizeof(fbuf));
    assert(vlen1 > 0u && flen1 > 0u);
    assert(strstr(fbuf, "discard") == NULL); /* Crucial for SGX543 opaque Early-Z/HSR! */
    assert(strstr(vbuf, "u_light_pos[0].xyz") != NULL);
    assert(strstr(vbuf, "u_light_pos[1].xyz") == NULL); /* Only Light 0 emitted! */

    uint64_t vh1 = vgx_shadergen_hash_vert_key(&vk1);
    uint64_t fh1 = vgx_shadergen_hash_frag_key(&fk1);
    vgx_shadergen_vert_name(vh1, vname);
    vgx_shadergen_frag_name(fh1, fname);
    dump_file(dump_dir, vname, vbuf, vlen1);
    dump_file(dump_dir, fname, fbuf, flen1);

    /* Canonicalization check: changing unused TEV stage 3 must NOT change hash! */
    vgx_set_tev_op(VGX_TEVSTAGE3, VGX_DECAL);
    VgxFragKey fk1_dup;
    vgx_shadergen_capture_keys(NULL, &fk1_dup);
    assert(vgx_shadergen_hash_frag_key(&fk1_dup) == fh1);

    /* Case 2: 3-stage TEV + KColor + Alpha Compare Cutout + Linear Fog + R<->B swap + 2 channels */
    vgx_set_num_chans(2);
    vgx_set_chan_ctrl(VGX_COLOR0A0, false, VGX_SRC_REG, VGX_SRC_VTX, 0, VGX_DF_NONE, VGX_AF_NONE);
    vgx_set_chan_ctrl(VGX_COLOR1A1, true,  VGX_SRC_REG, VGX_SRC_REG, VGX_LIGHT0 | VGX_LIGHT2, VGX_DF_CLAMP, VGX_AF_SPOT);
    vgx_set_num_tex_gens(2);
    vgx_set_tex_coord_gen2(VGX_TEXCOORD0, VGX_TG_MTX3x4, VGX_TG_POS, VGX_TEXMTX0, false, VGX_PTIDENTITY);
    vgx_set_tex_coord_gen2(VGX_TEXCOORD1, VGX_TG_MTX2x4, VGX_TG_TEX1, VGX_IDENTITY, false, VGX_PTIDENTITY);
    vgx_set_num_tev_stages(3);
    vgx_set_tev_swap_mode_table(VGX_TEV_SWAP1, VGX_CH_BLUE, VGX_CH_GREEN, VGX_CH_RED, VGX_CH_ALPHA);
    vgx_set_tev_swap_mode(VGX_TEVSTAGE0, VGX_TEV_SWAP0, VGX_TEV_SWAP1);
    vgx_set_tev_order(VGX_TEVSTAGE0, VGX_TEXCOORD0, VGX_TEXMAP0, VGX_COLOR0A0);
    vgx_set_tev_op(VGX_TEVSTAGE0, VGX_MODULATE);
    vgx_set_tev_order(VGX_TEVSTAGE1, VGX_TEXCOORD1, VGX_TEXMAP1, VGX_COLOR1A1);
    vgx_set_tev_color_in(VGX_TEVSTAGE1, VGX_CC_CPREV, VGX_CC_TEXC, VGX_CC_KONST, VGX_CC_RASC);
    vgx_set_tev_color_op(VGX_TEVSTAGE1, VGX_TEV_ADD, VGX_TB_ADDHALF, VGX_CS_SCALE_2, true, VGX_TEVPREV);
    vgx_set_tev_alpha_in(VGX_TEVSTAGE1, VGX_CA_ZERO, VGX_CA_TEXA, VGX_CA_KONST, VGX_CA_APREV);
    vgx_set_tev_alpha_op(VGX_TEVSTAGE1, VGX_TEV_ADD, VGX_TB_ZERO, VGX_CS_SCALE_1, true, VGX_TEVPREV);
    vgx_set_tev_order(VGX_TEVSTAGE2, VGX_TEXCOORD_NULL, VGX_TEXMAP_NULL, VGX_COLOR_NULL);
    vgx_set_tev_color_in(VGX_TEVSTAGE2, VGX_CC_CPREV, VGX_CC_HALF, VGX_CC_ONE, VGX_CC_ZERO);
    vgx_set_tev_color_op(VGX_TEVSTAGE2, VGX_TEV_COMP_R8_GT, VGX_TB_ZERO, VGX_CS_SCALE_1, true, VGX_TEVPREV);
    vgx_set_tev_alpha_in(VGX_TEVSTAGE2, VGX_CA_ZERO, VGX_CA_ZERO, VGX_CA_ZERO, VGX_CA_APREV);
    vgx_set_tev_alpha_op(VGX_TEVSTAGE2, VGX_TEV_ADD, VGX_TB_ZERO, VGX_CS_SCALE_1, true, VGX_TEVPREV);
    vgx_set_alpha_compare(VGX_GREATER, 128, VGX_AOP_AND, VGX_LESS, 250);
    vgx_set_fog(VGX_FOG_PERSP_EXP2, 5.0f, 30.0f, 0.5f, 50.0f, (VgxColor){ 100, 140, 200, 255 });
    vgx_set_dst_alpha(true, 255);

    VgxVertKey vk2;
    VgxFragKey fk2;
    vgx_shadergen_capture_keys(&vk2, &fk2);
    assert(fk2.alpha_enabled == 1u);
    assert(fk2.fog_enable == 1u);
    assert(fk2.dst_alpha_enable == 1u);

    size_t vlen2 = vgx_shadergen_emit_vert_cg(&vk2, vbuf, sizeof(vbuf));
    size_t flen2 = vgx_shadergen_emit_frag_cg(&fk2, fbuf, sizeof(fbuf));
    assert(vlen2 > 0u && flen2 > 0u);
    assert(strstr(fbuf, "discard") != NULL);
    assert(strstr(fbuf, ".bgra") != NULL); /* R<->B swizzle emitted inline! */

    uint64_t vh2 = vgx_shadergen_hash_vert_key(&vk2);
    uint64_t fh2 = vgx_shadergen_hash_frag_key(&fk2);
    vgx_shadergen_vert_name(vh2, vname);
    vgx_shadergen_frag_name(fh2, fname);
    dump_file(dump_dir, vname, vbuf, vlen2);
    dump_file(dump_dir, fname, fbuf, flen2);

    vgx_shutdown();
    printf("[PASS] test_vgx_shadergen (canonical keys, zero-discard opaque, complex TEV+swap+fog Cg codegen)\n");
    return 0;
}
