/* SPDX-License-Identifier: MIT */
#ifndef VITAGCX_TEX_H
#define VITAGCX_TEX_H

#include "vitagcx_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Compute the exact GameCube/Wii tiled texture buffer size in bytes for `format`,
 * `width` x `height`, and optional mipmap chain (power-of-two halving down to 1x1).
 * Returns 0 if `format` is unsupported or dimensions are 0.
 */
size_t vgcx_tex_buffer_size(VgcxTexFmt format, uint32_t width, uint32_t height, bool mipmap);

/** Compute the byte size of a single mip level (without chaining subsequent mips). */
size_t vgcx_tex_level_size(VgcxTexFmt format, uint32_t width, uint32_t height);

/** Return tile block dimensions (block_w x block_h) and bits-per-pixel for a GC texture format. */
bool vgcx_tex_format_info(VgcxTexFmt format, uint32_t *out_block_w, uint32_t *out_block_h, uint32_t *out_bpp);

/** Return true if `format` is a color-indexed (paletted) format: C4, C8, or C14X2. */
bool vgcx_tex_format_is_paletted(VgcxTexFmt format);

/** Return true if `format` is a Z-texture depth format (Z8, Z16, Z24X8). */
bool vgcx_tex_format_is_depth(VgcxTexFmt format);

/**
 * Decode a big-endian GameCube/Wii TLUT (IA8, RGB565, or RGB5A3) into little-endian
 * ABGR8888/RGBA8888 (R in low byte, A in high byte — native VitaGXM RGBA8 byte order).
 */
VgcxResult vgcx_tex_decode_tlut_rgba8(const void *tlut_data, VgcxTlutFmt tlut_fmt,
                                    uint32_t num_entries, uint32_t *out_rgba8);

/**
 * Decode a single level of any GameCube/Wii tiled texture format
 * (I4, I8, IA4, IA8, RGB565, RGB5A3, RGBA8, C4, C8, C14X2, CMPR, Z8, Z16, Z24X8)
 * into tightly packed linear RGBA8 (`width * height * 4` bytes, R,G,B,A byte order).
 * For C4/C8/C14X2, `tlut_rgba8` and `tlut_entries` provide the decoded RGBA8 palette.
 */
VgcxResult vgcx_tex_decode_rgba8(const void *src_data, VgcxTexFmt format,
                               uint32_t width, uint32_t height,
                               const uint32_t *tlut_rgba8, uint32_t tlut_entries,
                               uint8_t *out_rgba8);

/**
 * Fast lossless transcoder from GameCube CMPR (8x8 macro-blocks of 4 big-endian DXT1
 * sub-blocks with MSB-first 2-bit selectors) directly into SGX543/VitaGXM linear DXT1
 * (`((w+3)/4) * ((h+3)/4) * 8` bytes). Saves 8x CDRAM over RGBA8 expansion.
 */
VgcxResult vgcx_tex_cmpr_to_dxt1(const void *cmpr_src, uint32_t width, uint32_t height,
                               uint8_t *out_dxt1);

/**
 * Untile GameCube C4 (8x8 4bpp tiles, high nibble = even x, low nibble = odd x) directly
 * into SGX543/VitaGXM linear P4 indices (`((width+1)/2) * height` bytes, low nibble = even x,
 * high nibble = odd x) for native `VGXM_TEX_P4_RGBA` hardware palette lookup (8x CDRAM savings).
 */
VgcxResult vgcx_tex_untile_c4_p4(const void *c4_src, uint32_t width, uint32_t height,
                                 uint8_t *out_p4);

/**
 * Untile GameCube C8 (8x4 8bpp tiles) directly into linear 8-bit indices (`width * height` bytes)
 * for native `VGXM_TEX_P8_RGBA` hardware palette lookup (4x CDRAM savings).
 */
VgcxResult vgcx_tex_untile_c8_p8(const void *c8_src, uint32_t width, uint32_t height,
                                 uint8_t *out_p8);

/**
 * Compute a fast 64-bit FNV-1a content hash over raw texture/TLUT bytes (used by cache keys).
 */
uint64_t vgcx_tex_hash_bytes(const void *data, size_t bytes);

#ifdef __cplusplus
}
#endif

#endif /* VITAGCX_TEX_H */
