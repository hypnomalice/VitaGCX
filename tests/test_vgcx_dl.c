/* SPDX-License-Identifier: MIT */
#include <vitagcx/vitagcx_dl.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void test_colors(void) {
    uint8_t out[4];
    uint8_t c565[2] = { 0xF8, 0x00 };
    assert(vgcx_dl_decode_color(c565, VGCX_RGB565, out) == 2u);
    assert(out[0] == 255 && out[1] == 0 && out[2] == 0 && out[3] == 255);

    uint8_t c4[2] = { 0xFA, 0x50 };
    assert(vgcx_dl_decode_color(c4, VGCX_RGBA4, out) == 2u);
    assert(out[0] == 0xFF && out[1] == 0xAA && out[2] == 0x55 && out[3] == 0x00);

    /* RGBA6: R=63, G=0, B=63, A=32 -> (63<<18)|(63<<6)|32 = 0xFC0FE0 */
    uint8_t c6[3] = { 0xFC, 0x0F, 0xE0 };
    assert(vgcx_dl_decode_color(c6, VGCX_RGBA6, out) == 3u);
    assert(out[0] == 255 && out[1] == 0 && out[2] == 255 && out[3] == 0x82);
}

static void test_triangulation(void) {
    uint16_t idx[16];
    assert(vgcx_dl_triangulate(VGCX_QUADS, 4, idx, 16) == 6u);
    assert(idx[0] == 0 && idx[1] == 1 && idx[2] == 2);
    assert(idx[3] == 0 && idx[4] == 2 && idx[5] == 3);

    /* Triangle strip swaps winding on odd triangles */
    assert(vgcx_dl_triangulate(VGCX_TRIANGLESTRIP, 4, idx, 16) == 6u);
    assert(idx[0] == 0 && idx[1] == 1 && idx[2] == 2);
    assert(idx[3] == 2 && idx[4] == 1 && idx[5] == 3);

    assert(vgcx_dl_triangulate(VGCX_TRIANGLEFAN, 5, idx, 16) == 9u);
    assert(idx[6] == 0 && idx[7] == 3 && idx[8] == 4);

    assert(vgcx_dl_triangulate(VGCX_LINESTRIP, 4, idx, 16) == 6u);
    assert(idx[4] == 2 && idx[5] == 3);
}

typedef struct {
    uint32_t     calls;
    VgcxPrimitive last_prim;
    uint32_t     last_vcount;
    uint32_t     last_icount;
    VgcxVertex    verts[8];
} DlTestCap;

static void capture_cb(VgcxPrimitive prim, const VgcxVertex *verts, uint32_t vcount,
                       const uint16_t *indices, uint32_t icount, void *ud) {
    (void)indices;
    DlTestCap *c = (DlTestCap *)ud;
    c->calls++;
    c->last_prim   = prim;
    c->last_vcount = vcount;
    c->last_icount = icount;
    for (uint32_t i = 0; i < vcount && i < 8u; ++i) c->verts[i] = verts[i];
}

static void test_dl_parse_indexed_and_fixed(void) {
    /* Position array: S16 frac=8 (256 = 1.0f), big-endian */
    uint8_t pos_arr[3 * 6] = {
        0xFF, 0x00,  0xFF, 0x00,  0x00, 0x00, /* (-1.0, -1.0, 0.0) */
        0x01, 0x00,  0xFF, 0x00,  0x00, 0x00, /* (+1.0, -1.0, 0.0) */
        0x00, 0x00,  0x02, 0x00,  0x00, 0x00  /* ( 0.0, +2.0, 0.0) */
    };
    /* UV array: U16 frac=10 (1024 = 1.0f), big-endian */
    uint8_t uv_arr[2 * 4] = {
        0x00, 0x00,  0x00, 0x00, /* (0.0, 0.0) */
        0x04, 0x00,  0x02, 0x00  /* (1.0, 0.5) */
    };

    VgcxVertexLayout layout;
    memset(&layout, 0, sizeof(layout));
    layout.vcd[VGCX_VA_PNMTXIDX] = VGCX_DIRECT;
    layout.vcd[VGCX_VA_POS]      = VGCX_INDEX8;
    layout.vcd[VGCX_VA_CLR0]     = VGCX_DIRECT;
    layout.vcd[VGCX_VA_TEX0]     = VGCX_INDEX16;

    layout.vat[1][VGCX_VA_POS]  = (VgcxVatAttr){ VGCX_POS_XYZ,  VGCX_S16,   8u };
    layout.vat[1][VGCX_VA_CLR0] = (VgcxVatAttr){ VGCX_CLR_RGBA, VGCX_RGBA4, 0u };
    layout.vat[1][VGCX_VA_TEX0] = (VgcxVatAttr){ VGCX_TEX_ST,   VGCX_U16,   10u };

    layout.arrays[VGCX_VA_POS]  = pos_arr;
    layout.strides[VGCX_VA_POS] = 6u;
    layout.arrays[VGCX_VA_TEX0]  = uv_arr;
    layout.strides[VGCX_VA_TEX0] = 4u;

    /* Display list: NOP, InvalidateCache, TRIANGLES | VTXFMT1 (0x91), nverts=3,
     * per vertex: pnmtx(1B), pos_idx(1B), rgba4(2B), uv_idx(2B) */
    uint8_t dl[] = {
        0x00, 0x40,
        0x91, 0x00, 0x03,
        /* v0: PNMTX2 (6), pos=0, clr=red(0xF00F), uv=0 */
        0x06, 0x00, 0xF0, 0x0F, 0x00, 0x00,
        /* v1: PNMTX2 (6), pos=1, clr=green(0x0F0F), uv=1 */
        0x06, 0x01, 0x0F, 0x0F, 0x00, 0x01,
        /* v2: PNMTX3 (9), pos=2, clr=blue(0x00FF), uv=1 */
        0x09, 0x02, 0x00, 0xFF, 0x00, 0x01,
        0x00 /* trailing NOP padding */
    };

    DlTestCap cap;
    memset(&cap, 0, sizeof(cap));
    assert(vgcx_dl_parse(dl, sizeof(dl), &layout, capture_cb, &cap) == VGCX_OK);
    assert(cap.calls == 1u);
    assert(cap.last_prim == VGCX_TRIANGLES);
    assert(cap.last_vcount == 3u);
    assert(cap.last_icount == 3u);

    assert(cap.verts[0].pnmtx == 2u);
    assert(fabsf(cap.verts[0].pos[0] - (-1.0f)) < 1e-5f);
    assert(fabsf(cap.verts[0].pos[1] - (-1.0f)) < 1e-5f);
    assert(cap.verts[0].col0[0] == 255 && cap.verts[0].col0[1] == 0 && cap.verts[0].col0[3] == 255);

    assert(cap.verts[2].pnmtx == 3u);
    assert(fabsf(cap.verts[2].pos[1] - 2.0f) < 1e-5f);
    assert(fabsf(cap.verts[2].uv[0][0] - 1.0f) < 1e-5f);
    assert(fabsf(cap.verts[2].uv[0][1] - 0.5f) < 1e-5f);
}

int main(void) {
    test_colors();
    test_triangulation();
    test_dl_parse_indexed_and_fixed();
    printf("[PASS] test_vgcx_dl (colors, triangulation, big-endian GX display lists)\n");
    return 0;
}
