/* SPDX-License-Identifier: MIT */
#include "vgcx_internal.h"
#include <stdlib.h>
#include <string.h>

static inline uint16_t dl_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static inline uint32_t dl_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static inline float dl_bef32(const uint8_t *p) {
    uint32_t u = dl_be32(p);
    float f = 0.0f;
    memcpy(&f, &u, sizeof(f));
    return f;
}

static inline uint8_t dl_expand4(uint8_t v) { return (uint8_t)((v << 4) | v); }
static inline uint8_t dl_expand5(uint8_t v) { return (uint8_t)((v << 3) | (v >> 2)); }
static inline uint8_t dl_expand6(uint8_t v) { return (uint8_t)((v << 2) | (v >> 4)); }

size_t vgcx_dl_decode_color(const uint8_t *src, VgcxCompType type, uint8_t out_rgba[4]) {
    if (!src || !out_rgba) return 0u;
    switch (type) {
    case VGCX_RGB565: {
        uint16_t v = dl_be16(src);
        out_rgba[0] = dl_expand5((uint8_t)((v >> 11) & 0x1Fu));
        out_rgba[1] = dl_expand6((uint8_t)((v >> 5) & 0x3Fu));
        out_rgba[2] = dl_expand5((uint8_t)(v & 0x1Fu));
        out_rgba[3] = 255u;
        return 2u;
    }
    case VGCX_RGB8:
        out_rgba[0] = src[0];
        out_rgba[1] = src[1];
        out_rgba[2] = src[2];
        out_rgba[3] = 255u;
        return 3u;
    case VGCX_RGBX8:
        out_rgba[0] = src[0];
        out_rgba[1] = src[1];
        out_rgba[2] = src[2];
        out_rgba[3] = 255u;
        return 4u;
    case VGCX_RGBA4: {
        uint16_t v = dl_be16(src);
        out_rgba[0] = dl_expand4((uint8_t)((v >> 12) & 0x0Fu));
        out_rgba[1] = dl_expand4((uint8_t)((v >> 8) & 0x0Fu));
        out_rgba[2] = dl_expand4((uint8_t)((v >> 4) & 0x0Fu));
        out_rgba[3] = dl_expand4((uint8_t)(v & 0x0Fu));
        return 2u;
    }
    case VGCX_RGBA6: {
        uint32_t v = ((uint32_t)src[0] << 16) | ((uint32_t)src[1] << 8) | (uint32_t)src[2];
        out_rgba[0] = dl_expand6((uint8_t)((v >> 18) & 0x3Fu));
        out_rgba[1] = dl_expand6((uint8_t)((v >> 12) & 0x3Fu));
        out_rgba[2] = dl_expand6((uint8_t)((v >> 6) & 0x3Fu));
        out_rgba[3] = dl_expand6((uint8_t)(v & 0x3Fu));
        return 3u;
    }
    case VGCX_RGBA8:
    default:
        out_rgba[0] = src[0];
        out_rgba[1] = src[1];
        out_rgba[2] = src[2];
        out_rgba[3] = src[3];
        return 4u;
    }
}

static size_t read_numeric_components(const uint8_t *src, VgcxCompType type, uint8_t frac,
                                      uint32_t count, float *out) {
    float scale = (frac > 0u && type != VGCX_F32) ? (1.0f / (float)(1u << frac)) : 1.0f;
    size_t consumed = 0u;
    for (uint32_t i = 0; i < count; ++i) {
        switch (type) {
        case VGCX_U8:
            out[i] = (float)src[consumed] * scale;
            consumed += 1u;
            break;
        case VGCX_S8:
            out[i] = (float)(int8_t)src[consumed] * scale;
            consumed += 1u;
            break;
        case VGCX_U16:
            out[i] = (float)dl_be16(src + consumed) * scale;
            consumed += 2u;
            break;
        case VGCX_S16:
            out[i] = (float)(int16_t)dl_be16(src + consumed) * scale;
            consumed += 2u;
            break;
        case VGCX_F32:
        default:
            out[i] = dl_bef32(src + consumed);
            consumed += 4u;
            break;
        }
    }
    return consumed;
}

static uint32_t numeric_size_bytes(VgcxCompType type, uint32_t count) {
    switch (type) {
    case VGCX_U8:
    case VGCX_S8:  return count * 1u;
    case VGCX_U16:
    case VGCX_S16: return count * 2u;
    case VGCX_F32:
    default:      return count * 4u;
    }
}

static uint32_t color_size_bytes(VgcxCompType type) {
    switch (type) {
    case VGCX_RGB565:
    case VGCX_RGBA4: return 2u;
    case VGCX_RGB8:
    case VGCX_RGBA6: return 3u;
    case VGCX_RGBX8:
    case VGCX_RGBA8:
    default:        return 4u;
    }
}

static const uint8_t *fetch_attr_ptr(const uint8_t **stream, const uint8_t *stream_end,
                                     const VgcxVertexLayout *layout, VgcxAttr attr,
                                     uint32_t direct_bytes) {
    VgcxAttrType mode = layout->vcd[attr];
    if (mode == VGCX_DIRECT) {
        if ((size_t)(stream_end - *stream) < direct_bytes) return NULL;
        const uint8_t *p = *stream;
        *stream += direct_bytes;
        return p;
    }
    uint32_t idx = 0u;
    if (mode == VGCX_INDEX8) {
        if ((size_t)(stream_end - *stream) < 1u) return NULL;
        idx = *(*stream)++;
    } else if (mode == VGCX_INDEX16) {
        if ((size_t)(stream_end - *stream) < 2u) return NULL;
        idx = dl_be16(*stream);
        *stream += 2u;
    } else {
        return NULL;
    }
    const uint8_t *base = (const uint8_t *)layout->arrays[attr];
    if (!base) return NULL;
    uint32_t stride = layout->strides[attr] ? layout->strides[attr] : direct_bytes;
    return base + (size_t)idx * stride;
}

uint32_t vgcx_dl_triangulate(VgcxPrimitive prim, uint32_t vert_count,
                            uint16_t *out_indices, uint32_t max_indices) {
    uint32_t needed = 0u;
    switch (prim) {
    case VGCX_QUADS: {
        uint32_t q = vert_count / 4u;
        needed = q * 6u;
        if (out_indices && max_indices >= needed) {
            uint32_t o = 0u;
            for (uint32_t i = 0; i < q; ++i) {
                uint16_t b = (uint16_t)(i * 4u);
                out_indices[o++] = b;
                out_indices[o++] = (uint16_t)(b + 1u);
                out_indices[o++] = (uint16_t)(b + 2u);
                out_indices[o++] = b;
                out_indices[o++] = (uint16_t)(b + 2u);
                out_indices[o++] = (uint16_t)(b + 3u);
            }
        }
        return needed;
    }
    case VGCX_TRIANGLES: {
        needed = (vert_count / 3u) * 3u;
        if (out_indices && max_indices >= needed) {
            for (uint32_t i = 0; i < needed; ++i) out_indices[i] = (uint16_t)i;
        }
        return needed;
    }
    case VGCX_TRIANGLESTRIP: {
        if (vert_count < 3u) return 0u;
        needed = (vert_count - 2u) * 3u;
        if (out_indices && max_indices >= needed) {
            uint32_t o = 0u;
            for (uint32_t i = 0; i + 2u < vert_count; ++i) {
                if ((i & 1u) == 0u) {
                    out_indices[o++] = (uint16_t)i;
                    out_indices[o++] = (uint16_t)(i + 1u);
                    out_indices[o++] = (uint16_t)(i + 2u);
                } else {
                    out_indices[o++] = (uint16_t)(i + 1u);
                    out_indices[o++] = (uint16_t)i;
                    out_indices[o++] = (uint16_t)(i + 2u);
                }
            }
        }
        return needed;
    }
    case VGCX_TRIANGLEFAN: {
        if (vert_count < 3u) return 0u;
        needed = (vert_count - 2u) * 3u;
        if (out_indices && max_indices >= needed) {
            uint32_t o = 0u;
            for (uint32_t i = 1u; i + 1u < vert_count; ++i) {
                out_indices[o++] = 0u;
                out_indices[o++] = (uint16_t)i;
                out_indices[o++] = (uint16_t)(i + 1u);
            }
        }
        return needed;
    }
    case VGCX_LINES: {
        needed = (vert_count / 2u) * 2u;
        if (out_indices && max_indices >= needed) {
            for (uint32_t i = 0; i < needed; ++i) out_indices[i] = (uint16_t)i;
        }
        return needed;
    }
    case VGCX_LINESTRIP: {
        if (vert_count < 2u) return 0u;
        needed = (vert_count - 1u) * 2u;
        if (out_indices && max_indices >= needed) {
            uint32_t o = 0u;
            for (uint32_t i = 0; i + 1u < vert_count; ++i) {
                out_indices[o++] = (uint16_t)i;
                out_indices[o++] = (uint16_t)(i + 1u);
            }
        }
        return needed;
    }
    case VGCX_POINTS:
        needed = vert_count;
        if (out_indices && max_indices >= needed) {
            for (uint32_t i = 0; i < needed; ++i) out_indices[i] = (uint16_t)i;
        }
        return needed;
    default:
        return 0u;
    }
}

VgcxResult vgcx_dl_parse(const void *dl_data, size_t dl_size,
                       const VgcxVertexLayout *layout,
                       VgcxDlDrawCallback cb, void *user_data) {
    if (!dl_data || dl_size == 0u || !layout || !cb) {
        return VGCX_ERR_INVALID_ARG;
    }

    const uint8_t *p   = (const uint8_t *)dl_data;
    const uint8_t *end = p + dl_size;

    VgcxVertex *vbuf = NULL;
    uint32_t   vcap = 0u;
    uint16_t  *ibuf = NULL;
    uint32_t   icap = 0u;

    VgcxResult res = VGCX_OK;

    while (p < end) {
        uint8_t cmd = *p++;
        if (cmd == 0x00u || cmd == 0x40u) {
            /* NOP or Invalidate Vertex Cache */
            continue;
        }
        uint8_t opcode = (uint8_t)(cmd & 0xF8u);
        uint8_t fmt    = (uint8_t)(cmd & 0x07u);

        if (opcode < 0x80u || opcode > 0xB8u) {
            /* Unknown or unsupported FIFO command (e.g. register write); stop cleanly */
            break;
        }
        if ((size_t)(end - p) < 2u) {
            res = VGCX_ERR_OVERFLOW;
            break;
        }
        uint16_t nverts = dl_be16(p);
        p += 2u;
        if (nverts == 0u) continue;

        if (nverts > vcap) {
            VgcxVertex *nv = (VgcxVertex *)realloc(vbuf, (size_t)nverts * sizeof(VgcxVertex));
            if (!nv) { res = VGCX_ERR_OUT_OF_MEMORY; break; }
            vbuf = nv;
            vcap = nverts;
        }

        const VgcxVatAttr *vat = layout->vat[fmt];

        for (uint16_t vi = 0; vi < nverts; ++vi) {
            VgcxVertex *v = &vbuf[vi];
            memset(v, 0, sizeof(*v));
            v->nrm[2]  = 1.0f;
            v->col0[0] = v->col0[1] = v->col0[2] = v->col0[3] = 255u;
            v->col1[0] = v->col1[1] = v->col1[2] = v->col1[3] = 255u;
            v->pnmtx   = layout->default_pnmtx;
            v->texmtx[0] = v->texmtx[1] = v->texmtx[2] = v->texmtx[3] = 0xFFu;

            /* 1. Matrix indices (always 1-byte direct when enabled) */
            if (layout->vcd[VGCX_VA_PNMTXIDX] != VGCX_NONE) {
                if (p >= end) { res = VGCX_ERR_OVERFLOW; goto done; }
                v->pnmtx = (uint8_t)((*p++) / 3u);
                if (v->pnmtx >= VGCX_MAX_POS_MTX) v->pnmtx = 0u;
            }
            for (uint32_t t = 0; t < 8u; ++t) {
                if (layout->vcd[VGCX_VA_TEX0MTXIDX + t] != VGCX_NONE) {
                    if (p >= end) { res = VGCX_ERR_OVERFLOW; goto done; }
                    uint8_t raw = *p++;
                    if (t < 4u && raw >= VGCX_TEXMTX0 && raw < VGCX_IDENTITY) {
                        v->texmtx[t] = (uint8_t)((raw - VGCX_TEXMTX0) / 3u);
                    }
                }
            }

            /* 2. Position */
            if (layout->vcd[VGCX_VA_POS] != VGCX_NONE) {
                uint32_t comps = (vat[VGCX_VA_POS].cnt == VGCX_POS_XY) ? 2u : 3u;
                uint32_t bytes = numeric_size_bytes(vat[VGCX_VA_POS].type, comps);
                const uint8_t *ap = fetch_attr_ptr(&p, end, layout, VGCX_VA_POS, bytes);
                if (!ap) { res = VGCX_ERR_OVERFLOW; goto done; }
                read_numeric_components(ap, vat[VGCX_VA_POS].type, vat[VGCX_VA_POS].frac, comps, v->pos);
            }

            /* 3. Normal (or NBT) */
            if (layout->vcd[VGCX_VA_NRM] != VGCX_NONE) {
                VgcxCompType ntype = vat[VGCX_VA_NRM].type;
                uint8_t nfrac = (ntype == VGCX_S8) ? 6u : (ntype == VGCX_S16) ? 14u : 0u;
                if (vat[VGCX_VA_NRM].cnt == VGCX_NRM_NBT3 &&
                    (layout->vcd[VGCX_VA_NRM] == VGCX_INDEX8 || layout->vcd[VGCX_VA_NRM] == VGCX_INDEX16)) {
                    /* NBT3 uses 3 separate indices (N, B, T) */
                    uint32_t bytes = numeric_size_bytes(ntype, 3u);
                    const uint8_t *np = fetch_attr_ptr(&p, end, layout, VGCX_VA_NRM, bytes);
                    const uint8_t *bp = fetch_attr_ptr(&p, end, layout, VGCX_VA_NRM, bytes);
                    const uint8_t *tp = fetch_attr_ptr(&p, end, layout, VGCX_VA_NRM, bytes);
                    (void)bp; (void)tp;
                    if (!np || !bp || !tp) { res = VGCX_ERR_OVERFLOW; goto done; }
                    read_numeric_components(np, ntype, nfrac, 3u, v->nrm);
                } else {
                    uint32_t comps = (vat[VGCX_VA_NRM].cnt == VGCX_NRM_XYZ) ? 3u : 9u;
                    uint32_t bytes = numeric_size_bytes(ntype, comps);
                    const uint8_t *np = fetch_attr_ptr(&p, end, layout, VGCX_VA_NRM, bytes);
                    if (!np) { res = VGCX_ERR_OVERFLOW; goto done; }
                    read_numeric_components(np, ntype, nfrac, 3u, v->nrm);
                }
            }

            /* 4. Colors 0 & 1 */
            for (uint32_t c = 0; c < 2u; ++c) {
                VgcxAttr cattr = (VgcxAttr)(VGCX_VA_CLR0 + c);
                if (layout->vcd[cattr] != VGCX_NONE) {
                    uint32_t bytes = color_size_bytes(vat[cattr].type);
                    const uint8_t *cp = fetch_attr_ptr(&p, end, layout, cattr, bytes);
                    if (!cp) { res = VGCX_ERR_OVERFLOW; goto done; }
                    vgcx_dl_decode_color(cp, vat[cattr].type, c == 0u ? v->col0 : v->col1);
                }
            }

            /* 5. TexCoords 0..7 */
            for (uint32_t t = 0; t < 8u; ++t) {
                VgcxAttr tattr = (VgcxAttr)(VGCX_VA_TEX0 + t);
                if (layout->vcd[tattr] != VGCX_NONE) {
                    uint32_t comps = (vat[tattr].cnt == VGCX_TEX_S) ? 1u : 2u;
                    uint32_t bytes = numeric_size_bytes(vat[tattr].type, comps);
                    const uint8_t *tp = fetch_attr_ptr(&p, end, layout, tattr, bytes);
                    if (!tp) { res = VGCX_ERR_OVERFLOW; goto done; }
                    float uv_tmp[2] = { 0.0f, 0.0f };
                    read_numeric_components(tp, vat[tattr].type, vat[tattr].frac, comps, uv_tmp);
                    if (t < 4u) {
                        v->uv[t][0] = uv_tmp[0];
                        v->uv[t][1] = uv_tmp[1];
                    }
                }
            }
        }

        VgcxPrimitive prim = (VgcxPrimitive)opcode;
        uint32_t needed_idx = vgcx_dl_triangulate(prim, nverts, NULL, 0u);
        if (needed_idx > 0u) {
            if (needed_idx > icap) {
                uint16_t *ni = (uint16_t *)realloc(ibuf, (size_t)needed_idx * sizeof(uint16_t));
                if (!ni) { res = VGCX_ERR_OUT_OF_MEMORY; break; }
                ibuf = ni;
                icap = needed_idx;
            }
            vgcx_dl_triangulate(prim, nverts, ibuf, icap);
            cb(prim, vbuf, nverts, ibuf, needed_idx, user_data);
        }
    }

done:
    free(vbuf);
    free(ibuf);
    return res;
}

uint64_t vgcx_dl_hash_layout(const VgcxVertexLayout *layout, uint8_t vat_mask) {
    uint64_t h = 0xCBF29CE484222325ull;
    if (!layout) return h;
    for (uint32_t a = 0; a < VGCX_MAX_VTX_ATTRS; ++a) {
        h ^= (uint32_t)layout->vcd[a];
        h *= 0x100000001B3ull;
    }
    for (uint32_t f = 0; f < VGCX_MAX_VTX_FMTS; ++f) {
        if (!(vat_mask & (1u << f))) continue;
        for (uint32_t a = 0; a < VGCX_MAX_VTX_ATTRS; ++a) {
            const VgcxVatAttr *va = &layout->vat[f][a];
            uint32_t packed = ((uint32_t)va->cnt & 0xFFu) |
                              (((uint32_t)va->type & 0xFFu) << 8) |
                              (((uint32_t)va->frac & 0xFFu) << 16);
            h ^= packed;
            h *= 0x100000001B3ull;
        }
    }
    for (uint32_t a = 0; a < VGCX_MAX_VTX_ATTRS; ++a) {
        uintptr_t ptr = (uintptr_t)layout->arrays[a];
        h ^= (uint64_t)ptr;
        h *= 0x100000001B3ull;
    }
    for (uint32_t a = 0; a < VGCX_MAX_VTX_ATTRS; ++a) {
        h ^= layout->strides[a];
        h *= 0x100000001B3ull;
    }
    h ^= layout->default_pnmtx;
    h *= 0x100000001B3ull;
    return h;
}

uint8_t vgcx_dl_prim_kind(VgcxPrimitive prim) {
    if (prim == VGCX_LINES || prim == VGCX_LINESTRIP) return 1u;
    if (prim == VGCX_POINTS)                          return 2u;
    return 0u; /* QUADS, TRIANGLES, TRIANGLESTRIP, TRIANGLEFAN all triangulate to triangle list */
}

VgcxPrimitive vgcx_dl_canonical_prim(uint8_t prim_kind) {
    if (prim_kind == 1u) return VGCX_LINES;
    if (prim_kind == 2u) return VGCX_POINTS;
    return VGCX_TRIANGLES;
}

void vgcx_dl_merger_init(VgcxDlMerger *m) {
    if (!m) return;
    memset(m, 0, sizeof(*m));
}

void vgcx_dl_merger_free(VgcxDlMerger *m) {
    if (!m) return;
    free(m->verts);
    free(m->indices32);
    memset(m, 0, sizeof(*m));
}

bool vgcx_dl_merger_append(VgcxDlMerger *m, VgcxPrimitive prim,
                           const VgcxGpuVertex *verts, uint32_t vcount,
                           const uint16_t *indices, uint32_t icount) {
    if (!m || !verts || !indices || vcount == 0u || icount == 0u) return false;
    uint8_t kind = vgcx_dl_prim_kind(prim);
    if (!m->has_prim) {
        m->prim_kind = kind;
        m->has_prim  = true;
    } else if (m->prim_kind != kind) {
        return false;
    }

    if (m->vcount + vcount > m->vcap) {
        uint32_t ncap = m->vcap ? m->vcap * 2u : 128u;
        while (ncap < m->vcount + vcount) ncap *= 2u;
        VgcxGpuVertex *nv = (VgcxGpuVertex *)realloc(m->verts, (size_t)ncap * sizeof(VgcxGpuVertex));
        if (!nv) return false;
        m->verts = nv;
        m->vcap  = ncap;
    }
    if (m->icount + icount > m->icap) {
        uint32_t ncap = m->icap ? m->icap * 2u : 256u;
        while (ncap < m->icount + icount) ncap *= 2u;
        uint32_t *ni = (uint32_t *)realloc(m->indices32, (size_t)ncap * sizeof(uint32_t));
        if (!ni) return false;
        m->indices32 = ni;
        m->icap      = ncap;
    }

    uint32_t base_v = m->vcount;
    memcpy(m->verts + base_v, verts, (size_t)vcount * sizeof(VgcxGpuVertex));
    uint32_t *dst_i = m->indices32 + m->icount;
    for (uint32_t k = 0; k < icount; ++k) {
        dst_i[k] = base_v + (uint32_t)indices[k];
    }
    m->vcount += vcount;
    m->icount += icount;
    m->prim_count++;
    return true;
}
