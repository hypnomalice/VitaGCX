/* SPDX-License-Identifier: MIT */
#include <vitagx/vitagx_dl.h>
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

size_t vgx_dl_decode_color(const uint8_t *src, VgxCompType type, uint8_t out_rgba[4]) {
    if (!src || !out_rgba) return 0u;
    switch (type) {
    case VGX_RGB565: {
        uint16_t v = dl_be16(src);
        out_rgba[0] = dl_expand5((uint8_t)((v >> 11) & 0x1Fu));
        out_rgba[1] = dl_expand6((uint8_t)((v >> 5) & 0x3Fu));
        out_rgba[2] = dl_expand5((uint8_t)(v & 0x1Fu));
        out_rgba[3] = 255u;
        return 2u;
    }
    case VGX_RGB8:
        out_rgba[0] = src[0];
        out_rgba[1] = src[1];
        out_rgba[2] = src[2];
        out_rgba[3] = 255u;
        return 3u;
    case VGX_RGBX8:
        out_rgba[0] = src[0];
        out_rgba[1] = src[1];
        out_rgba[2] = src[2];
        out_rgba[3] = 255u;
        return 4u;
    case VGX_RGBA4: {
        uint16_t v = dl_be16(src);
        out_rgba[0] = dl_expand4((uint8_t)((v >> 12) & 0x0Fu));
        out_rgba[1] = dl_expand4((uint8_t)((v >> 8) & 0x0Fu));
        out_rgba[2] = dl_expand4((uint8_t)((v >> 4) & 0x0Fu));
        out_rgba[3] = dl_expand4((uint8_t)(v & 0x0Fu));
        return 2u;
    }
    case VGX_RGBA6: {
        uint32_t v = ((uint32_t)src[0] << 16) | ((uint32_t)src[1] << 8) | (uint32_t)src[2];
        out_rgba[0] = dl_expand6((uint8_t)((v >> 18) & 0x3Fu));
        out_rgba[1] = dl_expand6((uint8_t)((v >> 12) & 0x3Fu));
        out_rgba[2] = dl_expand6((uint8_t)((v >> 6) & 0x3Fu));
        out_rgba[3] = dl_expand6((uint8_t)(v & 0x3Fu));
        return 3u;
    }
    case VGX_RGBA8:
    default:
        out_rgba[0] = src[0];
        out_rgba[1] = src[1];
        out_rgba[2] = src[2];
        out_rgba[3] = src[3];
        return 4u;
    }
}

static size_t read_numeric_components(const uint8_t *src, VgxCompType type, uint8_t frac,
                                      uint32_t count, float *out) {
    float scale = (frac > 0u && type != VGX_F32) ? (1.0f / (float)(1u << frac)) : 1.0f;
    size_t consumed = 0u;
    for (uint32_t i = 0; i < count; ++i) {
        switch (type) {
        case VGX_U8:
            out[i] = (float)src[consumed] * scale;
            consumed += 1u;
            break;
        case VGX_S8:
            out[i] = (float)(int8_t)src[consumed] * scale;
            consumed += 1u;
            break;
        case VGX_U16:
            out[i] = (float)dl_be16(src + consumed) * scale;
            consumed += 2u;
            break;
        case VGX_S16:
            out[i] = (float)(int16_t)dl_be16(src + consumed) * scale;
            consumed += 2u;
            break;
        case VGX_F32:
        default:
            out[i] = dl_bef32(src + consumed);
            consumed += 4u;
            break;
        }
    }
    return consumed;
}

static uint32_t numeric_size_bytes(VgxCompType type, uint32_t count) {
    switch (type) {
    case VGX_U8:
    case VGX_S8:  return count * 1u;
    case VGX_U16:
    case VGX_S16: return count * 2u;
    case VGX_F32:
    default:      return count * 4u;
    }
}

static uint32_t color_size_bytes(VgxCompType type) {
    switch (type) {
    case VGX_RGB565:
    case VGX_RGBA4: return 2u;
    case VGX_RGB8:
    case VGX_RGBA6: return 3u;
    case VGX_RGBX8:
    case VGX_RGBA8:
    default:        return 4u;
    }
}

static const uint8_t *fetch_attr_ptr(const uint8_t **stream, const uint8_t *stream_end,
                                     const VgxVertexLayout *layout, VgxAttr attr,
                                     uint32_t direct_bytes) {
    VgxAttrType mode = layout->vcd[attr];
    if (mode == VGX_DIRECT) {
        if ((size_t)(stream_end - *stream) < direct_bytes) return NULL;
        const uint8_t *p = *stream;
        *stream += direct_bytes;
        return p;
    }
    uint32_t idx = 0u;
    if (mode == VGX_INDEX8) {
        if ((size_t)(stream_end - *stream) < 1u) return NULL;
        idx = *(*stream)++;
    } else if (mode == VGX_INDEX16) {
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

uint32_t vgx_dl_triangulate(VgxPrimitive prim, uint32_t vert_count,
                            uint16_t *out_indices, uint32_t max_indices) {
    uint32_t needed = 0u;
    switch (prim) {
    case VGX_QUADS: {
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
    case VGX_TRIANGLES: {
        needed = (vert_count / 3u) * 3u;
        if (out_indices && max_indices >= needed) {
            for (uint32_t i = 0; i < needed; ++i) out_indices[i] = (uint16_t)i;
        }
        return needed;
    }
    case VGX_TRIANGLESTRIP: {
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
    case VGX_TRIANGLEFAN: {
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
    case VGX_LINES: {
        needed = (vert_count / 2u) * 2u;
        if (out_indices && max_indices >= needed) {
            for (uint32_t i = 0; i < needed; ++i) out_indices[i] = (uint16_t)i;
        }
        return needed;
    }
    case VGX_LINESTRIP: {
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
    case VGX_POINTS:
        needed = vert_count;
        if (out_indices && max_indices >= needed) {
            for (uint32_t i = 0; i < needed; ++i) out_indices[i] = (uint16_t)i;
        }
        return needed;
    default:
        return 0u;
    }
}

VgxResult vgx_dl_parse(const void *dl_data, size_t dl_size,
                       const VgxVertexLayout *layout,
                       VgxDlDrawCallback cb, void *user_data) {
    if (!dl_data || dl_size == 0u || !layout || !cb) {
        return VGX_ERR_INVALID_ARG;
    }

    const uint8_t *p   = (const uint8_t *)dl_data;
    const uint8_t *end = p + dl_size;

    VgxVertex *vbuf = NULL;
    uint32_t   vcap = 0u;
    uint16_t  *ibuf = NULL;
    uint32_t   icap = 0u;

    VgxResult res = VGX_OK;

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
            res = VGX_ERR_OVERFLOW;
            break;
        }
        uint16_t nverts = dl_be16(p);
        p += 2u;
        if (nverts == 0u) continue;

        if (nverts > vcap) {
            VgxVertex *nv = (VgxVertex *)realloc(vbuf, (size_t)nverts * sizeof(VgxVertex));
            if (!nv) { res = VGX_ERR_OUT_OF_MEMORY; break; }
            vbuf = nv;
            vcap = nverts;
        }

        const VgxVatAttr *vat = layout->vat[fmt];

        for (uint16_t vi = 0; vi < nverts; ++vi) {
            VgxVertex *v = &vbuf[vi];
            memset(v, 0, sizeof(*v));
            v->nrm[2]  = 1.0f;
            v->col0[0] = v->col0[1] = v->col0[2] = v->col0[3] = 255u;
            v->col1[0] = v->col1[1] = v->col1[2] = v->col1[3] = 255u;
            v->pnmtx   = layout->default_pnmtx;
            v->texmtx[0] = v->texmtx[1] = v->texmtx[2] = v->texmtx[3] = 0xFFu;

            /* 1. Matrix indices (always 1-byte direct when enabled) */
            if (layout->vcd[VGX_VA_PNMTXIDX] != VGX_NONE) {
                if (p >= end) { res = VGX_ERR_OVERFLOW; goto done; }
                v->pnmtx = (uint8_t)((*p++) / 3u);
                if (v->pnmtx >= VGX_MAX_POS_MTX) v->pnmtx = 0u;
            }
            for (uint32_t t = 0; t < 8u; ++t) {
                if (layout->vcd[VGX_VA_TEX0MTXIDX + t] != VGX_NONE) {
                    if (p >= end) { res = VGX_ERR_OVERFLOW; goto done; }
                    uint8_t raw = *p++;
                    if (t < 4u && raw >= VGX_TEXMTX0 && raw < VGX_IDENTITY) {
                        v->texmtx[t] = (uint8_t)((raw - VGX_TEXMTX0) / 3u);
                    }
                }
            }

            /* 2. Position */
            if (layout->vcd[VGX_VA_POS] != VGX_NONE) {
                uint32_t comps = (vat[VGX_VA_POS].cnt == VGX_POS_XY) ? 2u : 3u;
                uint32_t bytes = numeric_size_bytes(vat[VGX_VA_POS].type, comps);
                const uint8_t *ap = fetch_attr_ptr(&p, end, layout, VGX_VA_POS, bytes);
                if (!ap) { res = VGX_ERR_OVERFLOW; goto done; }
                read_numeric_components(ap, vat[VGX_VA_POS].type, vat[VGX_VA_POS].frac, comps, v->pos);
            }

            /* 3. Normal (or NBT) */
            if (layout->vcd[VGX_VA_NRM] != VGX_NONE) {
                VgxCompType ntype = vat[VGX_VA_NRM].type;
                uint8_t nfrac = (ntype == VGX_S8) ? 6u : (ntype == VGX_S16) ? 14u : 0u;
                if (vat[VGX_VA_NRM].cnt == VGX_NRM_NBT3 &&
                    (layout->vcd[VGX_VA_NRM] == VGX_INDEX8 || layout->vcd[VGX_VA_NRM] == VGX_INDEX16)) {
                    /* NBT3 uses 3 separate indices (N, B, T) */
                    uint32_t bytes = numeric_size_bytes(ntype, 3u);
                    const uint8_t *np = fetch_attr_ptr(&p, end, layout, VGX_VA_NRM, bytes);
                    const uint8_t *bp = fetch_attr_ptr(&p, end, layout, VGX_VA_NRM, bytes);
                    const uint8_t *tp = fetch_attr_ptr(&p, end, layout, VGX_VA_NRM, bytes);
                    (void)bp; (void)tp;
                    if (!np || !bp || !tp) { res = VGX_ERR_OVERFLOW; goto done; }
                    read_numeric_components(np, ntype, nfrac, 3u, v->nrm);
                } else {
                    uint32_t comps = (vat[VGX_VA_NRM].cnt == VGX_NRM_XYZ) ? 3u : 9u;
                    uint32_t bytes = numeric_size_bytes(ntype, comps);
                    const uint8_t *np = fetch_attr_ptr(&p, end, layout, VGX_VA_NRM, bytes);
                    if (!np) { res = VGX_ERR_OVERFLOW; goto done; }
                    read_numeric_components(np, ntype, nfrac, 3u, v->nrm);
                }
            }

            /* 4. Colors 0 & 1 */
            for (uint32_t c = 0; c < 2u; ++c) {
                VgxAttr cattr = (VgxAttr)(VGX_VA_CLR0 + c);
                if (layout->vcd[cattr] != VGX_NONE) {
                    uint32_t bytes = color_size_bytes(vat[cattr].type);
                    const uint8_t *cp = fetch_attr_ptr(&p, end, layout, cattr, bytes);
                    if (!cp) { res = VGX_ERR_OVERFLOW; goto done; }
                    vgx_dl_decode_color(cp, vat[cattr].type, c == 0u ? v->col0 : v->col1);
                }
            }

            /* 5. TexCoords 0..7 */
            for (uint32_t t = 0; t < 8u; ++t) {
                VgxAttr tattr = (VgxAttr)(VGX_VA_TEX0 + t);
                if (layout->vcd[tattr] != VGX_NONE) {
                    uint32_t comps = (vat[tattr].cnt == VGX_TEX_S) ? 1u : 2u;
                    uint32_t bytes = numeric_size_bytes(vat[tattr].type, comps);
                    const uint8_t *tp = fetch_attr_ptr(&p, end, layout, tattr, bytes);
                    if (!tp) { res = VGX_ERR_OVERFLOW; goto done; }
                    float uv_tmp[2] = { 0.0f, 0.0f };
                    read_numeric_components(tp, vat[tattr].type, vat[tattr].frac, comps, uv_tmp);
                    if (t < 4u) {
                        v->uv[t][0] = uv_tmp[0];
                        v->uv[t][1] = uv_tmp[1];
                    }
                }
            }
        }

        VgxPrimitive prim = (VgxPrimitive)opcode;
        uint32_t needed_idx = vgx_dl_triangulate(prim, nverts, NULL, 0u);
        if (needed_idx > 0u) {
            if (needed_idx > icap) {
                uint16_t *ni = (uint16_t *)realloc(ibuf, (size_t)needed_idx * sizeof(uint16_t));
                if (!ni) { res = VGX_ERR_OUT_OF_MEMORY; break; }
                ibuf = ni;
                icap = needed_idx;
            }
            vgx_dl_triangulate(prim, nverts, ibuf, icap);
            cb(prim, vbuf, nverts, ibuf, needed_idx, user_data);
        }
    }

done:
    free(vbuf);
    free(ibuf);
    return res;
}

uint64_t vgx_dl_hash_layout(const VgxVertexLayout *layout, uint8_t vat_mask) {
    uint64_t h = 0xCBF29CE484222325ull;
    if (!layout) return h;
    const uint8_t *b = (const uint8_t *)layout->vcd;
    for (size_t i = 0; i < sizeof(layout->vcd); ++i) {
        h ^= b[i];
        h *= 0x100000001B3ull;
    }
    for (uint32_t f = 0; f < VGX_MAX_VTX_FMTS; ++f) {
        if (!(vat_mask & (1u << f))) continue;
        const uint8_t *vb = (const uint8_t *)layout->vat[f];
        for (size_t i = 0; i < sizeof(layout->vat[f]); ++i) {
            h ^= vb[i];
            h *= 0x100000001B3ull;
        }
    }
    const uint8_t *ab = (const uint8_t *)layout->arrays;
    for (size_t i = 0; i < sizeof(layout->arrays); ++i) {
        h ^= ab[i];
        h *= 0x100000001B3ull;
    }
    for (size_t i = 0; i < sizeof(layout->strides); ++i) {
        h ^= layout->strides[i];
        h *= 0x100000001B3ull;
    }
    h ^= layout->default_pnmtx;
    h *= 0x100000001B3ull;
    return h;
}
