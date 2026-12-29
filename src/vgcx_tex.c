/* SPDX-License-Identifier: MIT */
#include <vitagcx/vitagcx_tex.h>
#include <string.h>

static inline uint16_t read_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static inline uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static inline uint32_t pack_rgba8(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

static inline uint8_t expand3(uint8_t v) { return (uint8_t)((v << 5) | (v << 2) | (v >> 1)); }
static inline uint8_t expand4(uint8_t v) { return (uint8_t)((v << 4) | v); }
static inline uint8_t expand5(uint8_t v) { return (uint8_t)((v << 3) | (v >> 2)); }
static inline uint8_t expand6(uint8_t v) { return (uint8_t)((v << 2) | (v >> 4)); }

static inline uint32_t decode_rgb565_pixel(uint16_t v) {
    uint8_t r = expand5((uint8_t)((v >> 11) & 0x1Fu));
    uint8_t g = expand6((uint8_t)((v >> 5) & 0x3Fu));
    uint8_t b = expand5((uint8_t)(v & 0x1Fu));
    return pack_rgba8(r, g, b, 255u);
}

static inline uint32_t decode_rgb5a3_pixel(uint16_t v) {
    if (v & 0x8000u) {
        uint8_t r = expand5((uint8_t)((v >> 10) & 0x1Fu));
        uint8_t g = expand5((uint8_t)((v >> 5) & 0x1Fu));
        uint8_t b = expand5((uint8_t)(v & 0x1Fu));
        return pack_rgba8(r, g, b, 255u);
    }
    uint8_t a = expand3((uint8_t)((v >> 12) & 0x07u));
    uint8_t r = expand4((uint8_t)((v >> 8) & 0x0Fu));
    uint8_t g = expand4((uint8_t)((v >> 4) & 0x0Fu));
    uint8_t b = expand4((uint8_t)(v & 0x0Fu));
    return pack_rgba8(r, g, b, a);
}

bool vgcx_tex_format_info(VgcxTexFmt format, uint32_t *out_block_w, uint32_t *out_block_h, uint32_t *out_bpp) {
    uint32_t bw = 0, bh = 0, bpp = 0;
    switch (format) {
    case VGCX_TF_I4:
    case VGCX_TF_C4:
    case VGCX_CTF_R4:
    case VGCX_CTF_Z4:
        bw = 8; bh = 8; bpp = 4; break;
    case VGCX_TF_I8:
    case VGCX_TF_IA4:
    case VGCX_TF_C8:
    case VGCX_TF_Z8:
    case VGCX_CTF_RA4:
    case VGCX_CTF_R8:
    case VGCX_CTF_G8:
    case VGCX_CTF_B8:
    case VGCX_CTF_Z8M:
    case VGCX_CTF_Z8L:
        bw = 8; bh = 4; bpp = 8; break;
    case VGCX_TF_IA8:
    case VGCX_TF_RGB565:
    case VGCX_TF_RGB5A3:
    case VGCX_TF_C14X2:
    case VGCX_TF_Z16:
    case VGCX_CTF_RA8:
    case VGCX_CTF_RG8:
    case VGCX_CTF_GB8:
    case VGCX_CTF_Z16L:
        bw = 4; bh = 4; bpp = 16; break;
    case VGCX_TF_RGBA8:
    case VGCX_TF_Z24X8:
        bw = 4; bh = 4; bpp = 32; break;
    case VGCX_TF_CMPR:
        bw = 8; bh = 8; bpp = 4; break;
    default:
        return false;
    }
    if (out_block_w) *out_block_w = bw;
    if (out_block_h) *out_block_h = bh;
    if (out_bpp)     *out_bpp     = bpp;
    return true;
}

bool vgcx_tex_format_is_paletted(VgcxTexFmt format) {
    return format == VGCX_TF_C4 || format == VGCX_TF_C8 || format == VGCX_TF_C14X2;
}

bool vgcx_tex_format_is_depth(VgcxTexFmt format) {
    return format == VGCX_TF_Z8 || format == VGCX_TF_Z16 || format == VGCX_TF_Z24X8;
}

size_t vgcx_tex_level_size(VgcxTexFmt format, uint32_t width, uint32_t height) {
    uint32_t bw = 0, bh = 0, bpp = 0;
    if (width == 0u || height == 0u || !vgcx_tex_format_info(format, &bw, &bh, &bpp)) {
        return 0u;
    }
    size_t tiles_x = ((size_t)width  + bw - 1u) / bw;
    size_t tiles_y = ((size_t)height + bh - 1u) / bh;
    size_t tile_bytes = ((size_t)bw * (size_t)bh * (size_t)bpp) / 8u;
    return tiles_x * tiles_y * tile_bytes;
}

size_t vgcx_tex_buffer_size(VgcxTexFmt format, uint32_t width, uint32_t height, bool mipmap) {
    if (width == 0u || height == 0u) return 0u;
    size_t total = 0u;
    uint32_t w = width, h = height;
    for (;;) {
        size_t lv = vgcx_tex_level_size(format, w, h);
        if (lv == 0u) return 0u;
        total += lv;
        if (!mipmap || (w == 1u && h == 1u)) break;
        w = (w > 1u) ? (w >> 1) : 1u;
        h = (h > 1u) ? (h >> 1) : 1u;
    }
    return total;
}

VgcxResult vgcx_tex_decode_tlut_rgba8(const void *tlut_data, VgcxTlutFmt tlut_fmt,
                                    uint32_t num_entries, uint32_t *out_rgba8) {
    if (!tlut_data || !out_rgba8 || num_entries == 0u) {
        return VGCX_ERR_INVALID_ARG;
    }
    const uint8_t *src = (const uint8_t *)tlut_data;
    for (uint32_t i = 0; i < num_entries; ++i) {
        uint16_t raw = read_be16(src + i * 2u);
        switch (tlut_fmt) {
        case VGCX_TLUT_IA8: {
            uint8_t a = (uint8_t)(raw >> 8);
            uint8_t intensity = (uint8_t)(raw & 0xFFu);
            out_rgba8[i] = pack_rgba8(intensity, intensity, intensity, a);
            break;
        }
        case VGCX_TLUT_RGB565:
            out_rgba8[i] = decode_rgb565_pixel(raw);
            break;
        case VGCX_TLUT_RGB5A3:
            out_rgba8[i] = decode_rgb5a3_pixel(raw);
            break;
        default:
            return VGCX_ERR_UNSUPPORTED;
        }
    }
    return VGCX_OK;
}

static inline uint32_t lookup_tlut(const uint32_t *tlut, uint32_t count, uint32_t idx) {
    if (!tlut || count == 0u) return pack_rgba8(255u, 0u, 255u, 255u);
    return tlut[idx < count ? idx : (idx % count)];
}

static void decode_cmpr_subblock(const uint8_t *blk, uint32_t *dst,
                                 uint32_t width, uint32_t height,
                                 uint32_t bx, uint32_t by) {
    uint16_t c0 = read_be16(blk + 0);
    uint16_t c1 = read_be16(blk + 2);
    uint32_t pal[4];
    uint8_t r0 = expand5((uint8_t)((c0 >> 11) & 0x1Fu));
    uint8_t g0 = expand6((uint8_t)((c0 >> 5) & 0x3Fu));
    uint8_t b0 = expand5((uint8_t)(c0 & 0x1Fu));
    uint8_t r1 = expand5((uint8_t)((c1 >> 11) & 0x1Fu));
    uint8_t g1 = expand6((uint8_t)((c1 >> 5) & 0x3Fu));
    uint8_t b1 = expand5((uint8_t)(c1 & 0x1Fu));

    pal[0] = pack_rgba8(r0, g0, b0, 255u);
    pal[1] = pack_rgba8(r1, g1, b1, 255u);
    if (c0 > c1) {
        pal[2] = pack_rgba8((uint8_t)((2u * r0 + r1) / 3u),
                            (uint8_t)((2u * g0 + g1) / 3u),
                            (uint8_t)((2u * b0 + b1) / 3u), 255u);
        pal[3] = pack_rgba8((uint8_t)((r0 + 2u * r1) / 3u),
                            (uint8_t)((g0 + 2u * g1) / 3u),
                            (uint8_t)((b0 + 2u * b1) / 3u), 255u);
    } else {
        pal[2] = pack_rgba8((uint8_t)((r0 + r1) >> 1),
                            (uint8_t)((g0 + g1) >> 1),
                            (uint8_t)((b0 + b1) >> 1), 255u);
        pal[3] = pack_rgba8(0u, 0u, 0u, 0u);
    }

    for (uint32_t py = 0; py < 4u; ++py) {
        uint32_t y = by + py;
        uint8_t row = blk[4u + py];
        if (y >= height) continue;
        for (uint32_t px = 0; px < 4u; ++px) {
            uint32_t x = bx + px;
            if (x >= width) continue;
            uint32_t sel = (uint32_t)((row >> (6u - px * 2u)) & 0x03u);
            dst[y * width + x] = pal[sel];
        }
    }
}

VgcxResult vgcx_tex_decode_rgba8(const void *src_data, VgcxTexFmt format,
                               uint32_t width, uint32_t height,
                               const uint32_t *tlut_rgba8, uint32_t tlut_entries,
                               uint8_t *out_rgba8) {
    if (!src_data || !out_rgba8 || width == 0u || height == 0u) {
        return VGCX_ERR_INVALID_ARG;
    }

    const uint8_t *src = (const uint8_t *)src_data;
    uint32_t *dst = (uint32_t *)out_rgba8;

    switch (format) {
    case VGCX_TF_I4:
    case VGCX_CTF_R4: {
        for (uint32_t by = 0; by < height; by += 8u) {
            for (uint32_t bx = 0; bx < width; bx += 8u) {
                for (uint32_t py = 0; py < 8u; ++py) {
                    uint32_t y = by + py;
                    for (uint32_t px = 0; px < 8u; px += 2u) {
                        uint8_t byte = *src++;
                        if (y < height) {
                            uint8_t hi = expand4((uint8_t)(byte >> 4));
                            uint8_t lo = expand4((uint8_t)(byte & 0x0Fu));
                            if (bx + px < width)      dst[y * width + bx + px]      = pack_rgba8(hi, hi, hi, hi);
                            if (bx + px + 1u < width) dst[y * width + bx + px + 1u] = pack_rgba8(lo, lo, lo, lo);
                        }
                    }
                }
            }
        }
        return VGCX_OK;
    }

    case VGCX_TF_I8:
    case VGCX_TF_Z8:
    case VGCX_CTF_R8:
    case VGCX_CTF_G8:
    case VGCX_CTF_B8:
    case VGCX_CTF_Z8M:
    case VGCX_CTF_Z8L: {
        for (uint32_t by = 0; by < height; by += 4u) {
            for (uint32_t bx = 0; bx < width; bx += 8u) {
                for (uint32_t py = 0; py < 4u; ++py) {
                    uint32_t y = by + py;
                    for (uint32_t px = 0; px < 8u; ++px) {
                        uint8_t i = *src++;
                        if (y < height && bx + px < width) {
                            /* For Z8, store Z in R (and alpha=255 for clean sampling) */
                            uint8_t a = (format == VGCX_TF_Z8) ? 255u : i;
                            dst[y * width + bx + px] = pack_rgba8(i, i, i, a);
                        }
                    }
                }
            }
        }
        return VGCX_OK;
    }

    case VGCX_TF_IA4:
    case VGCX_CTF_RA4: {
        for (uint32_t by = 0; by < height; by += 4u) {
            for (uint32_t bx = 0; bx < width; bx += 8u) {
                for (uint32_t py = 0; py < 4u; ++py) {
                    uint32_t y = by + py;
                    for (uint32_t px = 0; px < 8u; ++px) {
                        uint8_t byte = *src++;
                        if (y < height && bx + px < width) {
                            uint8_t a = expand4((uint8_t)(byte >> 4));
                            uint8_t i = expand4((uint8_t)(byte & 0x0Fu));
                            dst[y * width + bx + px] = pack_rgba8(i, i, i, a);
                        }
                    }
                }
            }
        }
        return VGCX_OK;
    }

    case VGCX_TF_IA8:
    case VGCX_CTF_RA8: {
        for (uint32_t by = 0; by < height; by += 4u) {
            for (uint32_t bx = 0; bx < width; bx += 4u) {
                for (uint32_t py = 0; py < 4u; ++py) {
                    uint32_t y = by + py;
                    for (uint32_t px = 0; px < 4u; ++px) {
                        uint8_t a = src[0];
                        uint8_t i = src[1];
                        src += 2;
                        if (y < height && bx + px < width) {
                            dst[y * width + bx + px] = pack_rgba8(i, i, i, a);
                        }
                    }
                }
            }
        }
        return VGCX_OK;
    }

    case VGCX_TF_RGB565: {
        for (uint32_t by = 0; by < height; by += 4u) {
            for (uint32_t bx = 0; bx < width; bx += 4u) {
                for (uint32_t py = 0; py < 4u; ++py) {
                    uint32_t y = by + py;
                    for (uint32_t px = 0; px < 4u; ++px) {
                        uint16_t raw = read_be16(src);
                        src += 2;
                        if (y < height && bx + px < width) {
                            dst[y * width + bx + px] = decode_rgb565_pixel(raw);
                        }
                    }
                }
            }
        }
        return VGCX_OK;
    }

    case VGCX_TF_RGB5A3: {
        for (uint32_t by = 0; by < height; by += 4u) {
            for (uint32_t bx = 0; bx < width; bx += 4u) {
                for (uint32_t py = 0; py < 4u; ++py) {
                    uint32_t y = by + py;
                    for (uint32_t px = 0; px < 4u; ++px) {
                        uint16_t raw = read_be16(src);
                        src += 2;
                        if (y < height && bx + px < width) {
                            dst[y * width + bx + px] = decode_rgb5a3_pixel(raw);
                        }
                    }
                }
            }
        }
        return VGCX_OK;
    }

    case VGCX_TF_Z16:
    case VGCX_CTF_Z16L: {
        for (uint32_t by = 0; by < height; by += 4u) {
            for (uint32_t bx = 0; bx < width; bx += 4u) {
                for (uint32_t py = 0; py < 4u; ++py) {
                    uint32_t y = by + py;
                    for (uint32_t px = 0; px < 4u; ++px) {
                        /* Store 16-bit depth big-endian bytes into R (hi) and G (lo) */
                        uint8_t hi = src[0];
                        uint8_t lo = src[1];
                        src += 2;
                        if (y < height && bx + px < width) {
                            dst[y * width + bx + px] = pack_rgba8(hi, lo, 0u, 255u);
                        }
                    }
                }
            }
        }
        return VGCX_OK;
    }

    case VGCX_TF_RGBA8:
    case VGCX_TF_Z24X8: {
        for (uint32_t by = 0; by < height; by += 4u) {
            for (uint32_t bx = 0; bx < width; bx += 4u) {
                /* Each 4x4 tile is split into 32B AR plane followed by 32B GB plane */
                const uint8_t *ar = src;
                const uint8_t *gb = src + 32;
                src += 64;
                for (uint32_t py = 0; py < 4u; ++py) {
                    uint32_t y = by + py;
                    if (y >= height) continue;
                    for (uint32_t px = 0; px < 4u; ++px) {
                        uint32_t x = bx + px;
                        if (x >= width) continue;
                        uint32_t idx = (py * 4u + px) * 2u;
                        uint8_t a = ar[idx + 0u];
                        uint8_t r = ar[idx + 1u];
                        uint8_t g = gb[idx + 0u];
                        uint8_t b = gb[idx + 1u];
                        if (format == VGCX_TF_Z24X8) {
                            /* Z24X8: R=bits[23:16], G=bits[15:8], B=bits[7:0], A=255 */
                            dst[y * width + x] = pack_rgba8(r, g, b, 255u);
                        } else {
                            dst[y * width + x] = pack_rgba8(r, g, b, a);
                        }
                    }
                }
            }
        }
        return VGCX_OK;
    }

    case VGCX_TF_C4: {
        for (uint32_t by = 0; by < height; by += 8u) {
            for (uint32_t bx = 0; bx < width; bx += 8u) {
                for (uint32_t py = 0; py < 8u; ++py) {
                    uint32_t y = by + py;
                    for (uint32_t px = 0; px < 8u; px += 2u) {
                        uint8_t byte = *src++;
                        if (y < height) {
                            if (bx + px < width) {
                                dst[y * width + bx + px] = lookup_tlut(tlut_rgba8, tlut_entries, (uint32_t)(byte >> 4));
                            }
                            if (bx + px + 1u < width) {
                                dst[y * width + bx + px + 1u] = lookup_tlut(tlut_rgba8, tlut_entries, (uint32_t)(byte & 0x0Fu));
                            }
                        }
                    }
                }
            }
        }
        return VGCX_OK;
    }

    case VGCX_TF_C8: {
        for (uint32_t by = 0; by < height; by += 4u) {
            for (uint32_t bx = 0; bx < width; bx += 8u) {
                for (uint32_t py = 0; py < 4u; ++py) {
                    uint32_t y = by + py;
                    for (uint32_t px = 0; px < 8u; ++px) {
                        uint8_t idx = *src++;
                        if (y < height && bx + px < width) {
                            dst[y * width + bx + px] = lookup_tlut(tlut_rgba8, tlut_entries, idx);
                        }
                    }
                }
            }
        }
        return VGCX_OK;
    }

    case VGCX_TF_C14X2: {
        for (uint32_t by = 0; by < height; by += 4u) {
            for (uint32_t bx = 0; bx < width; bx += 4u) {
                for (uint32_t py = 0; py < 4u; ++py) {
                    uint32_t y = by + py;
                    for (uint32_t px = 0; px < 4u; ++px) {
                        uint16_t idx = (uint16_t)(read_be16(src) & 0x3FFFu);
                        src += 2;
                        if (y < height && bx + px < width) {
                            dst[y * width + bx + px] = lookup_tlut(tlut_rgba8, tlut_entries, idx);
                        }
                    }
                }
            }
        }
        return VGCX_OK;
    }

    case VGCX_TF_CMPR: {
        for (uint32_t by = 0; by < height; by += 8u) {
            for (uint32_t bx = 0; bx < width; bx += 8u) {
                decode_cmpr_subblock(src +  0, dst, width, height, bx + 0u, by + 0u);
                decode_cmpr_subblock(src +  8, dst, width, height, bx + 4u, by + 0u);
                decode_cmpr_subblock(src + 16, dst, width, height, bx + 0u, by + 4u);
                decode_cmpr_subblock(src + 24, dst, width, height, bx + 4u, by + 4u);
                src += 32;
            }
        }
        return VGCX_OK;
    }

    default:
        return VGCX_ERR_UNSUPPORTED;
    }
}

/* Reverse the four 2-bit DXT1 pixel indices in a single row byte:
 * GC CMPR stores pixels left-to-right in bits [7:6],[5:4],[3:2],[1:0];
 * Standard S3TC/DXT1 stores them in bits [1:0],[3:2],[5:4],[7:6]. */
static const uint8_t kRev2BitLut[256] = {
    0x00,0x40,0x80,0xC0,0x10,0x50,0x90,0xD0,0x20,0x60,0xA0,0xE0,0x30,0x70,0xB0,0xF0,
    0x04,0x44,0x84,0xC4,0x14,0x54,0x94,0xD4,0x24,0x64,0xA4,0xE4,0x34,0x74,0xB4,0xF4,
    0x08,0x48,0x88,0xC8,0x18,0x58,0x98,0xD8,0x28,0x68,0xA8,0xE8,0x38,0x78,0xB8,0xF8,
    0x0C,0x4C,0x8C,0xCC,0x1C,0x5C,0x9C,0xDC,0x2C,0x6C,0xAC,0xEC,0x3C,0x7C,0xBC,0xFC,
    0x01,0x41,0x81,0xC1,0x11,0x51,0x91,0xD1,0x21,0x61,0xA1,0xE1,0x31,0x71,0xB1,0xF1,
    0x05,0x45,0x85,0xC5,0x15,0x55,0x95,0xD5,0x25,0x65,0xA5,0xE5,0x35,0x75,0xB5,0xF5,
    0x09,0x49,0x89,0xC9,0x19,0x59,0x99,0xD9,0x29,0x69,0xA9,0xE9,0x39,0x79,0xB9,0xF9,
    0x0D,0x4D,0x8D,0xCD,0x1D,0x5D,0x9D,0xDD,0x2D,0x6D,0xAD,0xED,0x3D,0x7D,0xBD,0xFD,
    0x02,0x42,0x82,0xC2,0x12,0x52,0x92,0xD2,0x22,0x62,0xA2,0xE2,0x32,0x72,0xB2,0xF2,
    0x06,0x46,0x86,0xC6,0x16,0x56,0x96,0xD6,0x26,0x66,0xA6,0xE6,0x36,0x76,0xB6,0xF6,
    0x0A,0x4A,0x8A,0xCA,0x1A,0x5A,0x9A,0xDA,0x2A,0x6A,0xAA,0xEA,0x3A,0x7A,0xBA,0xFA,
    0x0E,0x4E,0x8E,0xCE,0x1E,0x5E,0x9E,0xDE,0x2E,0x6E,0xAE,0xEE,0x3E,0x7E,0xBE,0xFE,
    0x03,0x43,0x83,0xC3,0x13,0x53,0x93,0xD3,0x23,0x63,0xA3,0xE3,0x33,0x73,0xB3,0xF3,
    0x07,0x47,0x87,0xC7,0x17,0x57,0x97,0xD7,0x27,0x67,0xA7,0xE7,0x37,0x77,0xB7,0xF7,
    0x0B,0x4B,0x8B,0xCB,0x1B,0x5B,0x9B,0xDB,0x2B,0x6B,0xAB,0xEB,0x3B,0x7B,0xBB,0xFB,
    0x0F,0x4F,0x8F,0xCF,0x1F,0x5F,0x9F,0xDF,0x2F,0x6F,0xAF,0xEF,0x3F,0x7F,0xBF,0xFF
};

static inline uint8_t reverse_2bit_pairs(uint8_t b) {
    return kRev2BitLut[b];
}

static inline void transcode_cmpr_block(const uint8_t *src, uint8_t *dst) {
    /* Byte-swap big-endian RGB565 endpoints to little-endian DXT1 */
    dst[0] = src[1];
    dst[1] = src[0];
    dst[2] = src[3];
    dst[3] = src[2];
    /* Reverse 2-bit selector order within each of the 4 rows */
    dst[4] = reverse_2bit_pairs(src[4]);
    dst[5] = reverse_2bit_pairs(src[5]);
    dst[6] = reverse_2bit_pairs(src[6]);
    dst[7] = reverse_2bit_pairs(src[7]);
}

VgcxResult vgcx_tex_cmpr_to_dxt1(const void *cmpr_src, uint32_t width, uint32_t height,
                               uint8_t *out_dxt1) {
    if (!cmpr_src || !out_dxt1 || width == 0u || height == 0u) {
        return VGCX_ERR_INVALID_ARG;
    }
    const uint8_t *src = (const uint8_t *)cmpr_src;
    uint32_t blocks_x = (width  + 3u) / 4u;
    uint32_t blocks_y = (height + 3u) / 4u;
    uint32_t macro_x  = (width  + 7u) / 8u;
    uint32_t macro_y  = (height + 7u) / 8u;

    for (uint32_t my = 0; my < macro_y; ++my) {
        for (uint32_t mx = 0; mx < macro_x; ++mx) {
            uint32_t bx = mx * 2u;
            uint32_t by = my * 2u;
            /* Top-left 4x4 */
            if (bx < blocks_x && by < blocks_y) {
                transcode_cmpr_block(src + 0, out_dxt1 + ((size_t)by * blocks_x + bx) * 8u);
            }
            /* Top-right 4x4 */
            if (bx + 1u < blocks_x && by < blocks_y) {
                transcode_cmpr_block(src + 8, out_dxt1 + ((size_t)by * blocks_x + bx + 1u) * 8u);
            }
            /* Bottom-left 4x4 */
            if (bx < blocks_x && by + 1u < blocks_y) {
                transcode_cmpr_block(src + 16, out_dxt1 + ((size_t)(by + 1u) * blocks_x + bx) * 8u);
            }
            /* Bottom-right 4x4 */
            if (bx + 1u < blocks_x && by + 1u < blocks_y) {
                transcode_cmpr_block(src + 24, out_dxt1 + ((size_t)(by + 1u) * blocks_x + bx + 1u) * 8u);
            }
            src += 32;
        }
    }
    return VGCX_OK;
}

VgcxResult vgcx_tex_untile_c4_p4(const void *c4_src, uint32_t width, uint32_t height,
                                 uint8_t *out_p4) {
    if (!c4_src || !out_p4 || width == 0u || height == 0u) {
        return VGCX_ERR_INVALID_ARG;
    }
    const uint8_t *src = (const uint8_t *)c4_src;
    const size_t row_bytes = ((size_t)width + 1u) / 2u;
    memset(out_p4, 0, row_bytes * (size_t)height);

    for (uint32_t by = 0; by < height; by += 8u) {
        for (uint32_t bx = 0; bx < width; bx += 8u) {
            for (uint32_t py = 0; py < 8u; ++py) {
                uint32_t y = by + py;
                uint8_t *dst_row = (y < height) ? (out_p4 + (size_t)y * row_bytes) : NULL;
                for (uint32_t px = 0; px < 8u; px += 2u) {
                    uint8_t byte = *src++;
                    if (dst_row) {
                        uint32_t x = bx + px;
                        if (x + 1u < width) {
                            /* GC stores even pixel in high nibble, odd in low nibble;
                             * SGX543 P4 expects even pixel in low nibble, odd in high nibble. */
                            dst_row[x >> 1] = (uint8_t)((byte >> 4) | ((byte & 0x0Fu) << 4));
                        } else if (x < width) {
                            dst_row[x >> 1] = (uint8_t)(byte >> 4);
                        }
                    }
                }
            }
        }
    }
    return VGCX_OK;
}

VgcxResult vgcx_tex_untile_c8_p8(const void *c8_src, uint32_t width, uint32_t height,
                                 uint8_t *out_p8) {
    if (!c8_src || !out_p8 || width == 0u || height == 0u) {
        return VGCX_ERR_INVALID_ARG;
    }
    const uint8_t *src = (const uint8_t *)c8_src;
    for (uint32_t by = 0; by < height; by += 4u) {
        for (uint32_t bx = 0; bx < width; bx += 8u) {
            for (uint32_t py = 0; py < 4u; ++py) {
                uint32_t y = by + py;
                if (y < height) {
                    uint32_t copy_w = (bx + 8u <= width) ? 8u : (width - bx);
                    memcpy(out_p8 + (size_t)y * width + bx, src, copy_w);
                }
                src += 8u;
            }
        }
    }
    return VGCX_OK;
}

VgcxResult vgcx_tex_untile_rgb565(const void *src_data, uint32_t width, uint32_t height,
                                  uint16_t *out_rgb565) {
    if (!src_data || !out_rgb565 || width == 0u || height == 0u) {
        return VGCX_ERR_INVALID_ARG;
    }
    const uint8_t *src = (const uint8_t *)src_data;
    for (uint32_t by = 0; by < height; by += 4u) {
        for (uint32_t bx = 0; bx < width; bx += 4u) {
            for (uint32_t py = 0; py < 4u; ++py) {
                uint32_t y = by + py;
                uint16_t *dst_row = (y < height) ? (out_rgb565 + (size_t)y * width + bx) : NULL;
                for (uint32_t px = 0; px < 4u; ++px) {
                    uint16_t raw = read_be16(src);
                    src += 2u;
                    if (dst_row && bx + px < width) {
                        dst_row[px] = raw;
                    }
                }
            }
        }
    }
    return VGCX_OK;
}

VgcxResult vgcx_tex_untile_ia8_l8a8(const void *src_data, uint32_t width, uint32_t height,
                                    uint8_t *out_l8a8) {
    if (!src_data || !out_l8a8 || width == 0u || height == 0u) {
        return VGCX_ERR_INVALID_ARG;
    }
    /* GC IA8 stores [A, I] per pixel, which matches SceGxm SCE_GXM_TEXTURE_FORMAT_L8A8
     * (U8U8_RGGG: byte 0 = R -> alpha, byte 1 = G -> RGB luminance) with zero byte swap. */
    const uint8_t *src = (const uint8_t *)src_data;
    for (uint32_t by = 0; by < height; by += 4u) {
        for (uint32_t bx = 0; bx < width; bx += 4u) {
            for (uint32_t py = 0; py < 4u; ++py) {
                uint32_t y = by + py;
                if (y < height) {
                    uint32_t copy_w = (bx + 4u <= width) ? 4u : (width - bx);
                    memcpy(out_l8a8 + ((size_t)y * width + bx) * 2u, src, (size_t)copy_w * 2u);
                }
                src += 8u;
            }
        }
    }
    return VGCX_OK;
}

VgcxResult vgcx_tex_untile_ia4_l8a8(const void *src_data, uint32_t width, uint32_t height,
                                    uint8_t *out_l8a8) {
    if (!src_data || !out_l8a8 || width == 0u || height == 0u) {
        return VGCX_ERR_INVALID_ARG;
    }
    const uint8_t *src = (const uint8_t *)src_data;
    for (uint32_t by = 0; by < height; by += 4u) {
        for (uint32_t bx = 0; bx < width; bx += 8u) {
            for (uint32_t py = 0; py < 4u; ++py) {
                uint32_t y = by + py;
                uint8_t *dst_row = (y < height) ? (out_l8a8 + ((size_t)y * width + bx) * 2u) : NULL;
                for (uint32_t px = 0; px < 8u; ++px) {
                    uint8_t b = *src++;
                    if (dst_row && bx + px < width) {
                        dst_row[px * 2u + 0u] = expand4((uint8_t)(b >> 4));   /* A -> byte 0 */
                        dst_row[px * 2u + 1u] = expand4((uint8_t)(b & 0x0Fu)); /* I -> byte 1 */
                    }
                }
            }
        }
    }
    return VGCX_OK;
}

VgcxResult vgcx_tex_untile_i8_u8(const void *src_data, uint32_t width, uint32_t height,
                                 uint8_t *out_u8) {
    return vgcx_tex_untile_c8_p8(src_data, width, height, out_u8);
}

VgcxResult vgcx_tex_untile_i4_u8(const void *src_data, uint32_t width, uint32_t height,
                                 uint8_t *out_u8) {
    if (!src_data || !out_u8 || width == 0u || height == 0u) {
        return VGCX_ERR_INVALID_ARG;
    }
    const uint8_t *src = (const uint8_t *)src_data;
    for (uint32_t by = 0; by < height; by += 8u) {
        for (uint32_t bx = 0; bx < width; bx += 8u) {
            for (uint32_t py = 0; py < 8u; ++py) {
                uint32_t y = by + py;
                uint8_t *dst_row = (y < height) ? (out_u8 + (size_t)y * width) : NULL;
                for (uint32_t px = 0; px < 8u; px += 2u) {
                    uint8_t b = *src++;
                    if (dst_row) {
                        uint32_t x = bx + px;
                        if (x < width)      dst_row[x]      = expand4((uint8_t)(b >> 4));
                        if (x + 1u < width) dst_row[x + 1u] = expand4((uint8_t)(b & 0x0Fu));
                    }
                }
            }
        }
    }
    return VGCX_OK;
}

uint64_t vgcx_tex_hash_bytes(const void *data, size_t bytes) {
    uint64_t h = 0xCBF29CE484222325ull;
    if (!data || bytes == 0u) return h;
    const uint8_t *p = (const uint8_t *)data;
    /* For very large textures (>16 KiB), stride-sample plus full head/tail to stay O(1) fast */
    if (bytes <= 16384u) {
        for (size_t i = 0; i < bytes; ++i) {
            h ^= (uint64_t)p[i];
            h *= 0x100000001B3ull;
        }
    } else {
        for (size_t i = 0; i < 4096u; ++i) {
            h ^= (uint64_t)p[i];
            h *= 0x100000001B3ull;
        }
        size_t step = bytes / 2048u;
        for (size_t i = 4096u; i + 4096u < bytes; i += step) {
            h ^= (uint64_t)p[i];
            h *= 0x100000001B3ull;
        }
        for (size_t i = bytes - 4096u; i < bytes; ++i) {
            h ^= (uint64_t)p[i];
            h *= 0x100000001B3ull;
        }
    }
    return h;
}
