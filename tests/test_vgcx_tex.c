/* SPDX-License-Identifier: MIT */
#include <vitagcx/vitagcx_tex.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_sizes(void) {
    /* 8x8 I4 = 1 tile of 32 bytes; mipmap: 8x8(32) + 4x4(32) + 2x2(32) + 1x1(32) = 128 */
    assert(vgcx_tex_level_size(VGCX_TF_I4, 8, 8) == 32u);
    assert(vgcx_tex_buffer_size(VGCX_TF_I4, 8, 8, true) == 128u);

    /* Non-POT padding: 5x5 RGBA8 pads to 8x8 = 4 tiles * 64B = 256B */
    assert(vgcx_tex_level_size(VGCX_TF_RGBA8, 5, 5) == 256u);

    /* CMPR 16x16 = 2x2 macroblocks * 32B = 128B */
    assert(vgcx_tex_level_size(VGCX_TF_CMPR, 16, 16) == 128u);
    assert(vgcx_tex_format_is_paletted(VGCX_TF_C4));
    assert(vgcx_tex_format_is_paletted(VGCX_TF_C8));
    assert(vgcx_tex_format_is_paletted(VGCX_TF_C14X2));
    assert(!vgcx_tex_format_is_paletted(VGCX_TF_CMPR));
    assert(vgcx_tex_format_is_depth(VGCX_TF_Z8));
    assert(vgcx_tex_format_is_depth(VGCX_TF_Z24X8));
}

static void test_i4_i8_ia4_ia8(void) {
    uint8_t src_i4[32] = { 0 };
    src_i4[0] = 0xF8u; /* pixel (0,0)=0xFF, pixel (1,0)=0x88 */
    uint8_t out[8 * 8 * 4];
    assert(vgcx_tex_decode_rgba8(src_i4, VGCX_TF_I4, 8, 8, NULL, 0, out) == VGCX_OK);
    assert(out[0] == 0xFF && out[1] == 0xFF && out[2] == 0xFF && out[3] == 0xFF);
    assert(out[4] == 0x88 && out[5] == 0x88 && out[6] == 0x88 && out[7] == 0x88);

    uint8_t src_i8[32] = { 0 };
    src_i8[0] = 0x42u;
    assert(vgcx_tex_decode_rgba8(src_i8, VGCX_TF_I8, 8, 4, NULL, 0, out) == VGCX_OK);
    assert(out[0] == 0x42 && out[3] == 0x42);

    /* Z8 sets alpha=255 while keeping depth byte in RGB */
    assert(vgcx_tex_decode_rgba8(src_i8, VGCX_TF_Z8, 8, 4, NULL, 0, out) == VGCX_OK);
    assert(out[0] == 0x42 && out[3] == 0xFF);

    uint8_t src_ia4[32] = { 0 };
    src_ia4[0] = 0xA3u; /* A=0xAA, I=0x33 */
    assert(vgcx_tex_decode_rgba8(src_ia4, VGCX_TF_IA4, 8, 4, NULL, 0, out) == VGCX_OK);
    assert(out[0] == 0x33 && out[1] == 0x33 && out[2] == 0x33 && out[3] == 0xAA);

    uint8_t src_ia8[32] = { 0 };
    src_ia8[0] = 0x77u; /* A */
    src_ia8[1] = 0xC0u; /* I */
    assert(vgcx_tex_decode_rgba8(src_ia8, VGCX_TF_IA8, 4, 4, NULL, 0, out) == VGCX_OK);
    assert(out[0] == 0xC0 && out[1] == 0xC0 && out[2] == 0xC0 && out[3] == 0x77);
}

static void test_rgb_formats(void) {
    uint8_t out[4 * 4 * 4];

    /* RGB565: pure red (0xF800 BE) at (0,0), pure green (0x07E0 BE) at (1,0) */
    uint8_t src565[32] = { 0 };
    src565[0] = 0xF8u; src565[1] = 0x00u;
    src565[2] = 0x07u; src565[3] = 0xE0u;
    assert(vgcx_tex_decode_rgba8(src565, VGCX_TF_RGB565, 4, 4, NULL, 0, out) == VGCX_OK);
    assert(out[0] == 255 && out[1] == 0 && out[2] == 0 && out[3] == 255);
    assert(out[4] == 0 && out[5] == 255 && out[6] == 0 && out[7] == 255);

    /* RGB5A3: opaque blue (0x801F BE) at (0,0), translucent white (0x4FFF BE -> A=4->146) at (1,0) */
    uint8_t src5a3[32] = { 0 };
    src5a3[0] = 0x80u; src5a3[1] = 0x1Fu;
    src5a3[2] = 0x4Fu; src5a3[3] = 0xFFu;
    assert(vgcx_tex_decode_rgba8(src5a3, VGCX_TF_RGB5A3, 4, 4, NULL, 0, out) == VGCX_OK);
    assert(out[0] == 0 && out[1] == 0 && out[2] == 255 && out[3] == 255);
    assert(out[4] == 255 && out[5] == 255 && out[6] == 255 && out[7] == 0x92);

    /* RGBA8: 32B AR plane + 32B GB plane */
    uint8_t src8[64] = { 0 };
    src8[0]  = 0x80u; src8[1]  = 0x11u; /* A, R for pixel 0 */
    src8[32] = 0x22u; src8[33] = 0x33u; /* G, B for pixel 0 */
    assert(vgcx_tex_decode_rgba8(src8, VGCX_TF_RGBA8, 4, 4, NULL, 0, out) == VGCX_OK);
    assert(out[0] == 0x11 && out[1] == 0x22 && out[2] == 0x33 && out[3] == 0x80);
}

static void test_paletted_and_tlut(void) {
    /* 4-entry RGB5A3 TLUT: [0]=transparent, [1]=red, [2]=green, [3]=blue */
    uint8_t tlut_be[8] = {
        0x00, 0x00,
        0xFC, 0x00, /* 1 | 31<<10 = 0xFC00 -> red */
        0x83, 0xE0, /* 1 | 31<<5  = 0x83E0 -> green */
        0x80, 0x1F  /* 1 | 31     = 0x801F -> blue */
    };
    uint32_t pal[4];
    assert(vgcx_tex_decode_tlut_rgba8(tlut_be, VGCX_TLUT_RGB5A3, 4, pal) == VGCX_OK);

    uint8_t out[8 * 8 * 4];
    /* C4: pixel(0,0)=1(red), pixel(1,0)=2(green) */
    uint8_t c4[32] = { 0 };
    c4[0] = 0x12u;
    assert(vgcx_tex_decode_rgba8(c4, VGCX_TF_C4, 8, 8, pal, 4, out) == VGCX_OK);
    assert(out[0] == 255 && out[1] == 0 && out[2] == 0 && out[3] == 255);
    assert(out[4] == 0 && out[5] == 255 && out[6] == 0 && out[7] == 255);

    /* Native SGX543 P4 untile: even pixel(0,0)=1 in low nibble, odd pixel(1,0)=2 in high nibble -> 0x21 */
    uint8_t p4[4 * 8];
    assert(vgcx_tex_untile_c4_p4(c4, 8, 8, p4) == VGCX_OK);
    assert(p4[0] == 0x21u);

    /* C8: pixel(0,0)=3(blue) */
    uint8_t c8[32] = { 0 };
    c8[0] = 3u;
    assert(vgcx_tex_decode_rgba8(c8, VGCX_TF_C8, 8, 4, pal, 4, out) == VGCX_OK);
    assert(out[0] == 0 && out[1] == 0 && out[2] == 255 && out[3] == 255);

    /* Native SGX543 P8 untile */
    uint8_t p8[8 * 4];
    assert(vgcx_tex_untile_c8_p8(c8, 8, 4, p8) == VGCX_OK);
    assert(p8[0] == 3u && p8[1] == 0u);

    /* C14X2: big-endian 14-bit index 2 (green) */
    uint8_t c14[32] = { 0 };
    c14[0] = 0x00u; c14[1] = 0x02u;
    assert(vgcx_tex_decode_rgba8(c14, VGCX_TF_C14X2, 4, 4, pal, 4, out) == VGCX_OK);
    assert(out[0] == 0 && out[1] == 255 && out[2] == 0 && out[3] == 255);
}

static void test_cmpr_and_dxt1_transcode(void) {
    /* 8x8 CMPR macroblock (32 bytes = 4 sub-blocks of 8 bytes) */
    uint8_t cmpr[32];
    memset(cmpr, 0, sizeof(cmpr));
    /* Sub-block 0 (top-left 4x4): c0 = red (0xF800), c1 = blue (0x001F), c0 > c1 -> 4-color opaque.
     * Row 0 pixels: [0]=c0(00), [1]=c1(01), [2]=c2(10), [3]=c3(11) -> 0b00_01_10_11 = 0x1B */
    cmpr[0] = 0xF8u; cmpr[1] = 0x00u;
    cmpr[2] = 0x00u; cmpr[3] = 0x1Fu;
    cmpr[4] = 0x1Bu;

    uint8_t rgba[8 * 8 * 4];
    assert(vgcx_tex_decode_rgba8(cmpr, VGCX_TF_CMPR, 8, 8, NULL, 0, rgba) == VGCX_OK);
    /* Pixel (0,0) = red, Pixel (1,0) = blue */
    assert(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 255);
    assert(rgba[4] == 0 && rgba[5] == 0 && rgba[6] == 255 && rgba[7] == 255);

    /* Direct CMPR -> DXT1 transcode */
    uint8_t dxt1[32];
    memset(dxt1, 0, sizeof(dxt1));
    assert(vgcx_tex_cmpr_to_dxt1(cmpr, 8, 8, dxt1) == VGCX_OK);
    /* Block 0 endpoints must be little-endian: 0x00, 0xF8, 0x1F, 0x00 */
    assert(dxt1[0] == 0x00u && dxt1[1] == 0xF8u);
    assert(dxt1[2] == 0x1Fu && dxt1[3] == 0x00u);
    /* Row 0 reversed 2-bit pairs: [0]=00(bits1:0), [1]=01(bits3:2), [2]=10(bits5:4), [3]=11(bits7:6) = 0b11_10_01_00 = 0xE4 */
    assert(dxt1[4] == 0xE4u);
}

int main(void) {
    test_sizes();
    test_i4_i8_ia4_ia8();
    test_rgb_formats();
    test_paletted_and_tlut();
    test_cmpr_and_dxt1_transcode();
    printf("[PASS] test_vgcx_tex (all 11 GC formats + TLUTs + Z-tex + CMPR->DXT1)\n");
    return 0;
}
