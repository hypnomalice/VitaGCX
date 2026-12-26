/* SPDX-License-Identifier: MIT */
#ifndef VITAGCX_DL_H
#define VITAGCX_DL_H

#include "vitagcx_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Standard unpacked vertex emitted by both immediate-mode GX calls and display list decoding. */
typedef struct {
    float   pos[3];
    float   nrm[3];
    uint8_t col0[4];    /* R, G, B, A */
    uint8_t col1[4];    /* R, G, B, A */
    float   uv[4][2];   /* Up to 4 hardware texcoord streams */
    uint8_t pnmtx;      /* Position/normal matrix index (0..9) */
    uint8_t texmtx[4];  /* Per-vertex texcoord matrix index (0..9, or 0xFF = use texgen) */
    uint8_t _pad[3];
} VgcxVertex;

/** Per-attribute format entry inside a VAT (Vertex Attribute Table, 0..7). */
typedef struct {
    VgcxCompCnt  cnt;
    VgcxCompType type;
    uint8_t     frac;
} VgcxVatAttr;

/** Complete vertex descriptor + array pointers needed to decode a GX FIFO stream. */
typedef struct {
    VgcxAttrType vcd[VGCX_MAX_VTX_ATTRS];
    VgcxVatAttr  vat[VGCX_MAX_VTX_FMTS][VGCX_MAX_VTX_ATTRS];
    const void *arrays[VGCX_MAX_VTX_ATTRS];
    uint8_t     strides[VGCX_MAX_VTX_ATTRS];
    uint8_t     default_pnmtx; /* Matrix slot (0..9) used when VGCX_VA_PNMTXIDX is VGCX_NONE */
} VgcxVertexLayout;

/** Callback invoked for each decoded draw primitive inside a GX display list. */
typedef void (*VgcxDlDrawCallback)(VgcxPrimitive prim,
                                  const VgcxVertex *verts, uint32_t vert_count,
                                  const uint16_t *indices, uint32_t index_count,
                                  void *user_data);

/**
 * Decode a single big-endian GameCube/Wii color value (RGB565, RGB8, RGBX8, RGBA4,
 * RGBA6, or RGBA8) from `src`, writing R,G,B,A into `out_rgba[4]` and returning bytes consumed.
 */
size_t vgcx_dl_decode_color(const uint8_t *src, VgcxCompType type, uint8_t out_rgba[4]);

/**
 * Expand a GX primitive's vertex count (`QUADS`, `TRIANGLES`, `TRIANGLESTRIP`, `TRIANGLEFAN`,
 * `LINES`, `LINESTRIP`, `POINTS`) into triangle or line/point 16-bit indices.
 * Returns the number of indices written (or required if `out_indices == NULL`).
 */
uint32_t vgcx_dl_triangulate(VgcxPrimitive prim, uint32_t vert_count,
                            uint16_t *out_indices, uint32_t max_indices);

/**
 * Parse and decode a big-endian GameCube/Wii GX display list (`dl_data`, `dl_size`),
 * invoking `cb` for every primitive command encountered (0x80..0xBF).
 * Handles NOP (0x00), InvalidateVtxCache (0x40), direct & indexed (U8/U16) attributes,
 * and fixed-point VAT fractional scaling.
 */
VgcxResult vgcx_dl_parse(const void *dl_data, size_t dl_size,
                       const VgcxVertexLayout *layout,
                       VgcxDlDrawCallback cb, void *user_data);

/** Hash the active VCD + selected VAT entries for display-list memoization keys. */
uint64_t vgcx_dl_hash_layout(const VgcxVertexLayout *layout, uint8_t vat_mask);

#ifdef __cplusplus
}
#endif

#endif /* VITAGCX_DL_H */
