/* SPDX-License-Identifier: MIT */
/*
 * VitaGCX Hardware Self-Test VPK (VGCXS0001)
 * Exercises GameCube/Wii GX rendering on real PS Vita hardware:
 *   1. Embedded 35 KB precompiled MIT TEV shader bank (Fast / Std / Full / ZTex)
 *   2. 3D lit cube with GX_LIGHT0 + direct CMPR->DXT1 texture
 *   3. Big-endian GX display list with S16 fixed-point coords + DL memo cache
 *   4. 3-stage Standard TEV + C8 paletted texture (RGB5A3 TLUT) + Alpha Compare cutout
 *   5. 5-stage Full TEV with R<->B swap table + Linear Fog
 *   6. Zero-stall EFB subtarget capture (128x128) textured onto a main-scene panel
 *   7. GX_TF_Z8 Z-Texture depth-erase pass (verifies far-depth reset)
 *
 * Captures ux0:data/vitagcx_selftest/report.txt and selftest.bmp on frame 15.
 * Press START to exit.
 */
#include <vitagcx/vitagcx.h>
#include <vitagcx/vitagcx_gx_compat.h>
#include <vitagxm/vitagxm.h>
#include <vitagxm/vitagxm_2d.h>

#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#define OUT_DIR  "ux0:data/vitagcx_selftest"
#define OUT_LOG  "ux0:data/vitagcx_selftest/report.txt"
#define OUT_BMP  "ux0:data/vitagcx_selftest/selftest.bmp"

static uint32_t g_vgxm_errors = 0u;
static char     g_last_err[128] = "none";

static void on_vgxm_error(VgxmResult code, const char *where, const char *msg) {
    g_vgxm_errors++;
    snprintf(g_last_err, sizeof(g_last_err), "%d@%s:%s", (int)code, where ? where : "?", msg ? msg : "?");
}

static void mtx34_rot_y_trans(VgxMtx34 m, float ang, float tx, float ty, float tz) {
    float c = cosf(ang), s = sinf(ang);
    memset(m, 0, sizeof(VgxMtx34));
    m[0][0] =  c; m[0][2] = s; m[0][3] = tx;
    m[1][1] =  1.0f;           m[1][3] = ty;
    m[2][0] = -s; m[2][2] = c; m[2][3] = tz;
}

static void mtx34_rot_xy_trans(VgxMtx34 m, float ax, float ay, float tx, float ty, float tz) {
    float cx = cosf(ax), sx = sinf(ax);
    float cy = cosf(ay), sy = sinf(ay);
    m[0][0] = cy;      m[0][1] = sx * sy; m[0][2] = cx * sy; m[0][3] = tx;
    m[1][0] = 0.0f;    m[1][1] = cx;      m[1][2] = -sx;     m[1][3] = ty;
    m[2][0] = -sy;     m[2][1] = sx * cy; m[2][2] = cx * cy; m[2][3] = tz;
}

static void mtx34_trans(VgxMtx34 m, float tx, float ty, float tz) {
    memset(m, 0, sizeof(VgxMtx34));
    m[0][0] = 1.0f; m[0][3] = tx;
    m[1][1] = 1.0f; m[1][3] = ty;
    m[2][2] = 1.0f; m[2][3] = tz;
}

/* Procedural 16x16 GC CMPR checkerboard texture (2x2 macroblocks = 128 bytes) */
static uint8_t g_cmpr_tex[128];
static void build_cmpr_tex(void) {
    for (int mb = 0; mb < 4; ++mb) {
        for (int sb = 0; sb < 4; ++sb) {
            uint8_t *b = g_cmpr_tex + mb * 32 + sb * 8;
            bool checker = ((mb ^ sb) & 1) != 0;
            /* Orange/Cyan high-contrast CMPR blocks (big-endian RGB565) */
            uint16_t c0 = checker ? 0xFC00u : 0x07FFu;
            uint16_t c1 = checker ? 0xFFE0u : 0x001Fu;
            b[0] = (uint8_t)(c0 >> 8); b[1] = (uint8_t)(c0 & 0xFFu);
            b[2] = (uint8_t)(c1 >> 8); b[3] = (uint8_t)(c1 & 0xFFu);
            b[4] = 0x1Bu; b[5] = 0x4Eu; b[6] = 0xB1u; b[7] = 0xE4u;
        }
    }
}

/* Procedural 16x16 C8 paletted texture + RGB5A3 TLUT (ring cutout with transparent center) */
static uint8_t g_c8_tex[16 * 16];
static uint8_t g_c8_tlut[4 * 2] = {
    0x00, 0x00, /* 0: transparent */
    0xFC, 0x00, /* 1: red */
    0x83, 0xE0, /* 2: green */
    0xFF, 0xE0  /* 3: yellow */
};
static void build_c8_tex(void) {
    /* 16x16 C8 = 2 tiles X (8px wide) x 4 tiles Y (4px tall) */
    uint8_t *dst = g_c8_tex;
    for (int by = 0; by < 16; by += 4) {
        for (int bx = 0; bx < 16; bx += 8) {
            for (int py = 0; py < 4; ++py) {
                for (int px = 0; px < 8; ++px) {
                    int x = bx + px - 8;
                    int y = by + py - 8;
                    int r2 = x * x + y * y;
                    if (r2 < 12)      *dst++ = 0u; /* transparent hole for alpha-compare cutout */
                    else if (r2 < 36) *dst++ = 3u; /* yellow inner ring */
                    else if (r2 < 64) *dst++ = 2u; /* green outer ring */
                    else              *dst++ = 1u; /* red corners */
                }
            }
        }
    }
}

/* Procedural 8x4 Z8 far-depth texture (all 0xFF -> depth 1.0) */
static uint8_t g_z8_far_tex[32];

/* Static big-endian GX display list (quad with S16 frac=8 coords + RGBA8 color) */
static const uint8_t g_dl_quad[] = {
    0x80, 0x00, 0x04, /* GX_QUADS | VTXFMT0, 4 verts */
    /* v0: (-1, -1, 0), red, uv(0,0) */
    0xFF, 0x00, 0xFF, 0x00, 0x00, 0x00,  0xFF, 0x40, 0x40, 0xFF,  0x00, 0x00, 0x00, 0x00,
    /* v1: (-1, +1, 0), green, uv(0,1) */
    0xFF, 0x00, 0x01, 0x00, 0x00, 0x00,  0x40, 0xFF, 0x40, 0xFF,  0x00, 0x00, 0x01, 0x00,
    /* v2: (+1, +1, 0), blue, uv(1,1) */
    0x01, 0x00, 0x01, 0x00, 0x00, 0x00,  0x40, 0x80, 0xFF, 0xFF,  0x01, 0x00, 0x01, 0x00,
    /* v3: (+1, -1, 0), yellow, uv(1,0) */
    0x01, 0x00, 0xFF, 0x00, 0x00, 0x00,  0xFF, 0xFF, 0x40, 0xFF,  0x01, 0x00, 0x00, 0x00,
    0x00, 0x00
};

static uint8_t g_subtarget_key[4];

static void draw_cube(float s) {
    static const float faces[6][4][3] = {
        /* +Z front (CW in Y-up NDC) */
        { {-1,-1, 1}, {-1, 1, 1}, { 1, 1, 1}, { 1,-1, 1} },
        /* -Z back */
        { { 1,-1,-1}, { 1, 1,-1}, {-1, 1,-1}, {-1,-1,-1} },
        /* +X right */
        { { 1,-1, 1}, { 1, 1, 1}, { 1, 1,-1}, { 1,-1,-1} },
        /* -X left */
        { {-1,-1,-1}, {-1, 1,-1}, {-1, 1, 1}, {-1,-1, 1} },
        /* +Y top */
        { {-1, 1, 1}, {-1, 1,-1}, { 1, 1,-1}, { 1, 1, 1} },
        /* -Y bottom */
        { {-1,-1,-1}, {-1,-1, 1}, { 1,-1, 1}, { 1,-1,-1} }
    };
    static const float norms[6][3] = {
        { 0, 0, 1}, { 0, 0,-1}, { 1, 0, 0}, {-1, 0, 0}, { 0, 1, 0}, { 0,-1, 0}
    };
    static const float uvs[4][2] = { {0,1}, {0,0}, {1,0}, {1,1} };

    GXBegin(GX_QUADS, GX_VTXFMT0, 24);
    for (int f = 0; f < 6; ++f) {
        for (int v = 0; v < 4; ++v) {
            GXPosition3f32(faces[f][v][0] * s, faces[f][v][1] * s, faces[f][v][2] * s);
            GXNormal3f32(norms[f][0], norms[f][1], norms[f][2]);
            GXColor4u8(255, 255, 255, 255);
            GXTexCoord2f32(uvs[v][0], uvs[v][1]);
        }
    }
    GXEnd();
}

int main(void) {
    sceIoMkdir(OUT_DIR, 0777);
    sceIoMkdir(OUT_DIR "/missed_cg", 0777);
    vgxm_set_error_callback(on_vgxm_error);

    VgxmDesc mdesc;
    vgxm_desc_defaults(&mdesc);
    mdesc.scenes_per_frame = 4u;
    if (vgxm_init(&mdesc) != VGXM_OK) {
        sceKernelExitProcess(1);
        return 1;
    }

    VgcxDesc xdesc;
    vgcx_desc_defaults(&xdesc);
    VgcxResult xinit = vgcx_init(&xdesc);
    if (xinit != VGCX_OK) {
        FILE *f = fopen(OUT_LOG, "wb");
        if (f) { fprintf(f, "FAIL: vgcx_init returned %d (err=%s)\n", (int)xinit, g_last_err); fclose(f); }
        vgxm_shutdown();
        sceKernelExitProcess(1);
        return 1;
    }
    vgcx_shadergen_enable_miss_dump(OUT_DIR "/missed_cg");

    build_cmpr_tex();
    build_c8_tex();
    memset(g_z8_far_tex, 0xFF, sizeof(g_z8_far_tex));

    VgcxTexObj tex_cmpr, tex_c8, tex_z8, tex_sub;
    vgcx_init_tex_obj(&tex_cmpr, g_cmpr_tex, 16, 16, VGCX_TF_CMPR, VGCX_REPEAT, VGCX_REPEAT, false);
    vgcx_init_tex_obj_lod(&tex_cmpr, VGCX_NEAR, VGCX_NEAR, 0.0f, 0.0f, 0.0f, false, false, VGCX_ANISO_1);

    VgcxTlutObj tlut;
    vgcx_init_tlut_obj(&tlut, g_c8_tlut, VGCX_TLUT_RGB5A3, 4);
    vgcx_load_tlut(&tlut, 0);
    vgcx_init_tex_obj_ci(&tex_c8, g_c8_tex, 16, 16, VGCX_TF_C8, VGCX_CLAMP, VGCX_CLAMP, false, 0);
    vgcx_init_tex_obj_lod(&tex_c8, VGCX_NEAR, VGCX_NEAR, 0.0f, 0.0f, 0.0f, false, false, VGCX_ANISO_1);

    vgcx_init_tex_obj(&tex_z8, g_z8_far_tex, 8, 4, VGCX_TF_Z8, VGCX_CLAMP, VGCX_CLAMP, false);
    vgcx_init_tex_obj(&tex_sub, g_subtarget_key, 128, 128, VGCX_TF_RGBA8, VGCX_CLAMP, VGCX_CLAMP, false);

    VgxMtx44 persp;
    vgcx_mtx_perspective(persp, 50.0f, 16.0f / 9.0f, 0.5f, 50.0f);

    VgcxLightObj light0;
    vgcx_init_light_pos(&light0, 4.0f, 5.0f, 6.0f);
    vgcx_init_light_dir(&light0, 0.0f, 0.0f, -1.0f);
    vgcx_init_light_color(&light0, (VgcxColor){ 255, 245, 220, 255 });
    vgcx_init_light_attn(&light0, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);

    SceCtrlData pad;
    float angle = 0.45f;
    uint32_t frame = 0u;
    bool report_saved = false;

    for (;;) {
        sceCtrlPeekBufferPositive(0, &pad, 1);
        if (pad.buttons & SCE_CTRL_START) break;

        vgxm_begin_frame();

        /* ---- Pass A: Zero-stall 128x128 EFB subtarget (no main FB ForceStore!) ---- */
        vgcx_set_copy_clear((VgcxColor){ 28, 16, 56, 255 }, 0x00FFFFFFu);
        vgcx_begin_subtarget(g_subtarget_key, 128, 128, true, true);
        {
            VgxMtx44 sub_p;
            vgcx_mtx_perspective(sub_p, 48.0f, 1.0f, 0.5f, 20.0f);
            vgcx_set_projection(sub_p, VGCX_PERSPECTIVE);
            vgcx_set_viewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
            vgcx_set_scissor(0, 0, 640, 480);

            VgxMtx34 mv;
            mtx34_rot_xy_trans(mv, angle * 1.1f, -angle * 1.5f, 0.0f, 0.0f, -3.5f);
            vgcx_load_pos_mtx_imm(mv, VGCX_PNMTX0);
            vgcx_load_nrm_mtx_imm(mv, VGCX_PNMTX0);
            vgcx_set_current_mtx(VGCX_PNMTX0);

            vgcx_set_num_chans(1);
            vgcx_set_chan_ctrl(VGCX_COLOR0A0, false, VGCX_SRC_REG, VGCX_SRC_VTX, 0, VGCX_DF_NONE, VGCX_AF_NONE);
            vgcx_set_num_tex_gens(1);
            vgcx_set_tex_coord_gen2(VGCX_TEXCOORD0, VGCX_TG_MTX2x4, VGCX_TG_TEX0, VGCX_IDENTITY, false, VGCX_PTIDENTITY);
            vgcx_set_num_tev_stages(1);
            vgcx_set_tev_order(VGCX_TEVSTAGE0, VGCX_TEXCOORD0, VGCX_TEXMAP0, VGCX_COLOR0A0);
            vgcx_set_tev_op(VGCX_TEVSTAGE0, VGCX_MODULATE);
            vgcx_set_z_mode(true, VGCX_LEQUAL, true);
            vgcx_set_blend_mode(VGCX_BM_NONE, VGCX_BL_ONE, VGCX_BL_ZERO, VGCX_LO_COPY);
            vgcx_set_cull_mode(VGCX_CULL_BACK);
            vgcx_set_alpha_compare(VGCX_ALWAYS, 0, VGCX_AOP_AND, VGCX_ALWAYS, 0);
            vgcx_set_fog(VGCX_FOG_NONE, 0.0f, 1.0f, 0.5f, 20.0f, (VgcxColor){0,0,0,255});
            vgcx_set_z_texture(VGCX_ZT_DISABLE, VGCX_TF_Z8, 0);
            vgcx_load_tex_obj(&tex_cmpr, VGCX_TEXMAP0);
            draw_cube(0.95f);
        }
        vgcx_end_subtarget();
        VgcxStats sub_xs;
        vgcx_get_stats(&sub_xs);

        /* ---- Pass B: Main 960x544 GX Scene ---- */
        VgcxColor bg = { 18, 24, 38, 255 };
        vgcx_begin_frame(true, &bg, 1.0f);
        vgcx_set_projection(persp, VGCX_PERSPECTIVE);
        vgcx_set_viewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
        vgcx_set_scissor(0, 0, 640, 480);

        /* 1. Lit 3D Cube (Fast Tier + CMPR->DXT1 + GX_LIGHT0) */
        {
            VgxMtx34 mv;
            mtx34_rot_xy_trans(mv, 0.4f, angle, -2.5f, 0.7f, -6.0f);
            vgcx_load_pos_mtx_imm(mv, VGCX_PNMTX0);
            vgcx_load_nrm_mtx_imm(mv, VGCX_PNMTX0);
            vgcx_set_current_mtx(VGCX_PNMTX0);
            vgcx_load_light_obj_imm(&light0, VGCX_LIGHT0);
            vgcx_set_num_chans(1);
            vgcx_set_chan_amb_color(VGCX_COLOR0A0, (VgcxColor){ 55, 65, 85, 255 });
            vgcx_set_chan_mat_color(VGCX_COLOR0A0, (VgcxColor){ 255, 255, 255, 255 });
            vgcx_set_chan_ctrl(VGCX_COLOR0A0, true, VGCX_SRC_REG, VGCX_SRC_REG, VGCX_LIGHT0, VGCX_DF_CLAMP, VGCX_AF_NONE);
            vgcx_set_num_tex_gens(1);
            vgcx_set_tex_coord_gen2(VGCX_TEXCOORD0, VGCX_TG_MTX2x4, VGCX_TG_TEX0, VGCX_IDENTITY, false, VGCX_PTIDENTITY);
            vgcx_set_num_tev_stages(1);
            vgcx_set_tev_order(VGCX_TEVSTAGE0, VGCX_TEXCOORD0, VGCX_TEXMAP0, VGCX_COLOR0A0);
            vgcx_set_tev_op(VGCX_TEVSTAGE0, VGCX_MODULATE);
            vgcx_set_cull_mode(VGCX_CULL_BACK);
            vgcx_set_z_mode(true, VGCX_LEQUAL, true);
            vgcx_set_alpha_compare(VGCX_ALWAYS, 0, VGCX_AOP_AND, VGCX_ALWAYS, 0);
            vgcx_set_fog(VGCX_FOG_NONE, 0.0f, 1.0f, 0.5f, 50.0f, (VgcxColor){0,0,0,255});
            vgcx_load_tex_obj(&tex_cmpr, VGCX_TEXMAP0);
            draw_cube(0.85f);
        }

        /* 2. Big-Endian GX Display List (S16 frac=8 + DL Memo Cache) */
        {
            VgxMtx34 mv;
            mtx34_rot_y_trans(mv, sinf(angle) * 0.35f, 0.0f, 0.85f, -5.8f);
            vgcx_load_pos_mtx_imm(mv, VGCX_PNMTX0);
            vgcx_set_current_mtx(VGCX_PNMTX0);
            vgcx_set_chan_ctrl(VGCX_COLOR0A0, false, VGCX_SRC_REG, VGCX_SRC_VTX, 0, VGCX_DF_NONE, VGCX_AF_NONE);
            vgcx_set_num_tev_stages(1);
            vgcx_set_tev_order(VGCX_TEVSTAGE0, VGCX_TEXCOORD_NULL, VGCX_TEXMAP_NULL, VGCX_COLOR0A0);
            vgcx_set_tev_op(VGCX_TEVSTAGE0, VGCX_PASSCLR);
            vgcx_set_cull_mode(VGCX_CULL_NONE);

            vgcx_clear_vtx_desc();
            vgcx_set_vtx_desc(VGCX_VA_POS,  VGCX_DIRECT);
            vgcx_set_vtx_desc(VGCX_VA_CLR0, VGCX_DIRECT);
            vgcx_set_vtx_desc(VGCX_VA_TEX0, VGCX_DIRECT);
            vgcx_set_vtx_attr_fmt(VGCX_VTXFMT0, VGCX_VA_POS,  VGCX_POS_XYZ,  VGCX_S16,   8);
            vgcx_set_vtx_attr_fmt(VGCX_VTXFMT0, VGCX_VA_CLR0, VGCX_CLR_RGBA, VGCX_RGBA8, 0);
            vgcx_set_vtx_attr_fmt(VGCX_VTXFMT0, VGCX_VA_TEX0, VGCX_TEX_ST,   VGCX_U16,   8);
            vgcx_call_display_list(g_dl_quad, sizeof(g_dl_quad));
        }

        /* 3. Standard Tier (3 TEV stages) + C8 Paletted Texture + Alpha Compare Cutout */
        {
            VgxMtx34 mv;
            mtx34_trans(mv, 2.5f, 0.85f, -5.8f);
            vgcx_load_pos_mtx_imm(mv, VGCX_PNMTX0);
            vgcx_set_current_mtx(VGCX_PNMTX0);
            vgcx_set_num_chans(1);
            vgcx_set_chan_ctrl(VGCX_COLOR0A0, false, VGCX_SRC_REG, VGCX_SRC_VTX, 0, VGCX_DF_NONE, VGCX_AF_NONE);
            vgcx_set_num_tex_gens(1);
            vgcx_set_num_tev_stages(3);
            vgcx_set_tev_order(VGCX_TEVSTAGE0, VGCX_TEXCOORD0, VGCX_TEXMAP0, VGCX_COLOR0A0);
            vgcx_set_tev_op(VGCX_TEVSTAGE0, VGCX_REPLACE);
            vgcx_set_tev_order(VGCX_TEVSTAGE1, VGCX_TEXCOORD_NULL, VGCX_TEXMAP_NULL, VGCX_COLOR0A0);
            vgcx_set_tev_kcolor(VGCX_KCOLOR0, (VgcxColor){ 235, 245, 255, 255 });
            vgcx_set_tev_kcolor_sel(VGCX_TEVSTAGE1, VGCX_TEV_KCSEL_K0);
            vgcx_set_tev_color_in(VGCX_TEVSTAGE1, VGCX_CC_ZERO, VGCX_CC_CPREV, VGCX_CC_KONST, VGCX_CC_ZERO);
            vgcx_set_tev_color_op(VGCX_TEVSTAGE1, VGCX_TEV_ADD, VGCX_TB_ZERO, VGCX_CS_SCALE_1, true, VGCX_TEVPREV);
            vgcx_set_tev_alpha_in(VGCX_TEVSTAGE1, VGCX_CA_ZERO, VGCX_CA_ZERO, VGCX_CA_ZERO, VGCX_CA_APREV);
            vgcx_set_tev_alpha_op(VGCX_TEVSTAGE1, VGCX_TEV_ADD, VGCX_TB_ZERO, VGCX_CS_SCALE_1, true, VGCX_TEVPREV);
            vgcx_set_tev_order(VGCX_TEVSTAGE2, VGCX_TEXCOORD_NULL, VGCX_TEXMAP_NULL, VGCX_COLOR0A0);
            vgcx_set_tev_op(VGCX_TEVSTAGE2, VGCX_PASSCLR);

            vgcx_set_alpha_compare(VGCX_GREATER, 128, VGCX_AOP_AND, VGCX_ALWAYS, 0);
            vgcx_load_tex_obj(&tex_c8, VGCX_TEXMAP0);

            GXBegin(GX_QUADS, GX_VTXFMT0, 4);
            GXPosition3f32(-0.9f, -0.9f, 0.0f); GXColor4u8(255, 255, 255, 255); GXTexCoord2f32(0, 1);
            GXPosition3f32(-0.9f,  0.9f, 0.0f); GXColor4u8(255, 255, 255, 255); GXTexCoord2f32(0, 0);
            GXPosition3f32( 0.9f,  0.9f, 0.0f); GXColor4u8(255, 255, 255, 255); GXTexCoord2f32(1, 0);
            GXPosition3f32( 0.9f, -0.9f, 0.0f); GXColor4u8(255, 255, 255, 255); GXTexCoord2f32(1, 1);
            GXEnd();
            vgcx_set_alpha_compare(VGCX_ALWAYS, 0, VGCX_AOP_AND, VGCX_ALWAYS, 0);
        }

        /* 4. Full Tier (5 TEV stages + R<->B Swap Table + Linear Fog) */
        {
            VgxMtx34 mv;
            mtx34_trans(mv, -2.5f, -1.1f, -6.2f);
            vgcx_load_pos_mtx_imm(mv, VGCX_PNMTX0);
            vgcx_set_current_mtx(VGCX_PNMTX0);
            vgcx_set_num_tev_stages(5);
            vgcx_set_tev_swap_mode_table(VGCX_TEV_SWAP1, VGCX_CH_BLUE, VGCX_CH_GREEN, VGCX_CH_RED, VGCX_CH_ALPHA);
            vgcx_set_tev_swap_mode(VGCX_TEVSTAGE0, VGCX_TEV_SWAP0, VGCX_TEV_SWAP1);
            vgcx_set_tev_order(VGCX_TEVSTAGE0, VGCX_TEXCOORD0, VGCX_TEXMAP0, VGCX_COLOR0A0);
            vgcx_set_tev_op(VGCX_TEVSTAGE0, VGCX_REPLACE);
            for (int s = 1; s < 5; ++s) {
                vgcx_set_tev_swap_mode((VgcxTevStageID)s, VGCX_TEV_SWAP0, VGCX_TEV_SWAP0);
                vgcx_set_tev_order((VgcxTevStageID)s, VGCX_TEXCOORD_NULL, VGCX_TEXMAP_NULL, VGCX_COLOR0A0);
                vgcx_set_tev_op((VgcxTevStageID)s, VGCX_PASSCLR);
            }
            vgcx_set_fog(VGCX_FOG_PERSP_LIN, 4.0f, 10.0f, 0.5f, 50.0f, (VgcxColor){ 120, 180, 240, 255 });
            vgcx_load_tex_obj(&tex_cmpr, VGCX_TEXMAP0);

            GXBegin(GX_QUADS, GX_VTXFMT0, 4);
            GXPosition3f32(-0.85f, -0.75f, 0.0f); GXColor4u8(255, 255, 255, 255); GXTexCoord2f32(0, 1);
            GXPosition3f32(-0.85f,  0.75f, 0.0f); GXColor4u8(255, 255, 255, 255); GXTexCoord2f32(0, 0);
            GXPosition3f32( 0.85f,  0.75f, 0.0f); GXColor4u8(255, 255, 255, 255); GXTexCoord2f32(1, 0);
            GXPosition3f32( 0.85f, -0.75f, 0.0f); GXColor4u8(255, 255, 255, 255); GXTexCoord2f32(1, 1);
            GXEnd();
            vgcx_set_tev_swap_mode(VGCX_TEVSTAGE0, VGCX_TEV_SWAP0, VGCX_TEV_SWAP0);
            vgcx_set_fog(VGCX_FOG_NONE, 0.0f, 1.0f, 0.5f, 50.0f, (VgcxColor){0,0,0,255});
        }

        /* 5. Zero-Stall EFB Subtarget Quad (displays Pass A's live rotating cube!) */
        {
            VgxMtx34 mv;
            mtx34_trans(mv, 0.0f, -1.1f, -5.8f);
            vgcx_load_pos_mtx_imm(mv, VGCX_PNMTX0);
            vgcx_set_current_mtx(VGCX_PNMTX0);
            vgcx_set_num_tev_stages(1);
            vgcx_set_tev_order(VGCX_TEVSTAGE0, VGCX_TEXCOORD0, VGCX_TEXMAP0, VGCX_COLOR0A0);
            vgcx_set_tev_op(VGCX_TEVSTAGE0, VGCX_REPLACE);
            vgcx_load_tex_obj(&tex_sub, VGCX_TEXMAP0);

            GXBegin(GX_QUADS, GX_VTXFMT0, 4);
            GXPosition3f32(-0.85f, -0.75f, 0.0f); GXColor4u8(255, 255, 255, 255); GXTexCoord2f32(0, 1);
            GXPosition3f32(-0.85f,  0.75f, 0.0f); GXColor4u8(255, 255, 255, 255); GXTexCoord2f32(0, 0);
            GXPosition3f32( 0.85f,  0.75f, 0.0f); GXColor4u8(255, 255, 255, 255); GXTexCoord2f32(1, 0);
            GXPosition3f32( 0.85f, -0.75f, 0.0f); GXColor4u8(255, 255, 255, 255); GXTexCoord2f32(1, 1);
            GXEnd();
        }

        /* 6. Z8 Z-Texture Depth Erase Test (near blocker -> Z8 far-depth reset -> bright magenta diamond behind!) */
        {
            VgxMtx34 mv;
            mtx34_trans(mv, 2.5f, -1.1f, -5.8f);
            vgcx_load_pos_mtx_imm(mv, VGCX_PNMTX0);
            vgcx_set_current_mtx(VGCX_PNMTX0);
            vgcx_set_num_tev_stages(1);
            vgcx_set_tev_order(VGCX_TEVSTAGE0, VGCX_TEXCOORD_NULL, VGCX_TEXMAP_NULL, VGCX_COLOR0A0);
            vgcx_set_tev_op(VGCX_TEVSTAGE0, VGCX_PASSCLR);

            /* Step 6a: Dark teal closer quad at z = +0.5 */
            GXBegin(GX_QUADS, GX_VTXFMT0, 4);
            GXPosition3f32(-0.85f, -0.75f, 0.5f); GXColor4u8(20, 70, 90, 255);
            GXPosition3f32(-0.85f,  0.75f, 0.5f); GXColor4u8(20, 70, 90, 255);
            GXPosition3f32( 0.85f,  0.75f, 0.5f); GXColor4u8(20, 70, 90, 255);
            GXPosition3f32( 0.85f, -0.75f, 0.5f); GXColor4u8(20, 70, 90, 255);
            GXEnd();

            /* Step 6b: Z8 depth-erase quad writing depth = 1.0 (far) with color write off */
            vgcx_set_color_update(false);
            vgcx_set_alpha_update(false);
            vgcx_set_z_mode(true, VGCX_ALWAYS, true);
            vgcx_set_z_texture(VGCX_ZT_REPLACE, VGCX_TF_Z8, 0);
            vgcx_load_tex_obj(&tex_z8, VGCX_TEXMAP0);
            GXBegin(GX_QUADS, GX_VTXFMT0, 4);
            GXPosition3f32(-0.85f, -0.75f, 0.0f); GXColor4u8(0, 0, 0, 255); GXTexCoord2f32(0, 1);
            GXPosition3f32(-0.85f,  0.75f, 0.0f); GXColor4u8(0, 0, 0, 255); GXTexCoord2f32(0, 0);
            GXPosition3f32( 0.85f,  0.75f, 0.0f); GXColor4u8(0, 0, 0, 255); GXTexCoord2f32(1, 0);
            GXPosition3f32( 0.85f, -0.75f, 0.0f); GXColor4u8(0, 0, 0, 255); GXTexCoord2f32(1, 1);
            GXEnd();
            vgcx_set_z_texture(VGCX_ZT_DISABLE, VGCX_TF_Z8, 0);
            vgcx_set_color_update(true);
            vgcx_set_alpha_update(true);
            vgcx_set_z_mode(true, VGCX_LEQUAL, true);

            /* Step 6c: Bright magenta diamond at z = -0.2 (farther than Step 6a, ONLY visible if Z8 erase worked!) */
            GXBegin(GX_QUADS, GX_VTXFMT0, 4);
            GXPosition3f32( 0.0f,  0.55f, -0.2f); GXColor4u8(255, 60, 220, 255);
            GXPosition3f32( 0.55f, 0.0f,  -0.2f); GXColor4u8(255, 160, 255, 255);
            GXPosition3f32( 0.0f, -0.55f, -0.2f); GXColor4u8(255, 60, 220, 255);
            GXPosition3f32(-0.55f, 0.0f,  -0.2f); GXColor4u8(255, 160, 255, 255);
            GXEnd();
        }

        /* HUD overlay using VitaGXM's built-in 2D font */
        VgcxStats xs;
        vgcx_get_stats(&xs);
        VgxmStats ms;
        vgxm_get_stats(&ms);

        vgxm_2d_begin();
        vgxm_2d_rect(12.0f, 10.0f, 936.0f, 44.0f, 0xB80A0E18u);
        char hud[160];
        snprintf(hud, sizeof(hud),
                 "VITAGCX v1.0.0 HW SELFTEST  |  DRAWS:%u (F:%u S:%u U:%u)  DL_HIT:%u  TEX_HIT:%u  PIPES:%u  ERR:%u",
                 xs.draws_total, xs.draws_fast_tier, xs.draws_std_tier, xs.draws_full_tier,
                 xs.dl_cache_hits, xs.tex_cache_hits, xs.pipeline_cache_size, g_vgxm_errors);
        vgxm_2d_text(22.0f, 22.0f, 1.5f, g_vgxm_errors ? 0xFF4040FFu : 0xFF80FFB0u, hud);
        vgxm_2d_text(40.0f,  488.0f, 1.25f, 0xFFE0E0E0u, "TOP: [1] CMPR+LIGHT  [2] GX DL MEMO  [3] C8+ALPHA CUTOUT");
        vgxm_2d_text(40.0f,  512.0f, 1.25f, 0xFFE0E0E0u, "BOT: [4] 5-TEV SWAP+FOG  [5] EFB SUBTARGET  [6] Z8 DEPTH ERASE  |  START=EXIT");
        vgxm_2d_end();

        vgcx_end_frame();
        vgxm_end_frame();

        frame++;
        angle += 0.025f;

        if (!report_saved && frame == 15u) {
            report_saved = true;
            vgxm_save_screenshot_bmp(OUT_BMP);
            FILE *f = fopen(OUT_LOG, "wb");
            if (f) {
                bool ok = (g_vgxm_errors == 0u) &&
                          (xs.draws_total >= 7u) &&
                          (xs.draws_fast_tier >= 2u) &&
                          (xs.draws_std_tier >= 2u) &&
                          (xs.draws_full_tier >= 1u) &&
                          (xs.dl_cache_hits >= 1u) &&
                          (xs.tex_cache_hits >= 1u) &&
                          (sub_xs.efb_copies >= 1u);
                fprintf(f, "STATUS=%s\n", ok ? "PASS" : "FAIL");
                fprintf(f, "FRAME=%u\n", frame);
                fprintf(f, "VGXM_ERRORS=%u (%s)\n", g_vgxm_errors, g_last_err);
                fprintf(f, "DRAWS_TOTAL=%u FAST=%u STD=%u FULL=%u\n",
                        xs.draws_total, xs.draws_fast_tier, xs.draws_std_tier, xs.draws_full_tier);
                fprintf(f, "VERTS=%u TRIS=%u\n", xs.vertices_submitted, xs.triangles_submitted);
                fprintf(f, "DL_HITS=%u DL_MISSES=%u\n", xs.dl_cache_hits, xs.dl_cache_misses);
                fprintf(f, "TEX_HITS=%u TEX_MISSES=%u RESIDENT=%u\n",
                        xs.tex_cache_hits, xs.tex_cache_misses, xs.tex_cache_resident);
                fprintf(f, "PIPELINE_CACHE=%u EFB_COPIES=%u SPEC_HITS=%u SPEC_MISSES=%u\n",
                        xs.pipeline_cache_size, sub_xs.efb_copies,
                        xs.spec_shader_hits, xs.spec_shader_misses);
                fprintf(f, "CPU_MS=%.2f CDRAM_USED=%u\n", ms.frame_cpu_ms, ms.cdram_used_bytes);
                fclose(f);
            }
        }
    }

    vgcx_shutdown();
    vgxm_shutdown();
    sceKernelExitProcess(0);
    return 0;
}
