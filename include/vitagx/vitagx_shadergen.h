/* SPDX-License-Identifier: MIT */
#ifndef VITAGX_SHADERGEN_H
#define VITAGX_SHADERGEN_H

#include "vitagx_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VGX_SPEC_MAX_STAGES   8u
#define VGX_SPEC_MAX_TEXGENS  4u
#define VGX_SPEC_MAX_CHANS    2u
#define VGX_SPEC_NAME_LEN     32u

/** Canonical vertex shader specialization key (all unused fields zeroed). */
typedef struct {
    uint8_t num_chans;
    struct {
        uint8_t color_enable;
        uint8_t color_mat_src;
        uint8_t color_amb_src;
        uint8_t color_diff_fn;
        uint8_t color_attn_fn;
        uint8_t color_light_mask; /* Exact bitmask of active lights (0..7) */
        uint8_t alpha_mat_src;
    } chan[VGX_SPEC_MAX_CHANS];
    uint8_t num_tex_gens;
    struct {
        uint8_t active;
        uint8_t is_3x4;
        uint8_t src_kind;         /* 0..3=TEX0..3, 4=POS, 5=NRM */
        uint8_t identity_mtx;     /* 1 = bypass 3x4 multiply */
        uint8_t manual_scale;
    } texgen[VGX_SPEC_MAX_TEXGENS];
    uint8_t fog_mode;             /* 0=none, 1=lin, 2=exp, 3=exp2, 4=revexp, 5=revexp2 */
    uint8_t fog_ortho;
} VgxVertKey;

/** Canonical fragment shader specialization key (all unused fields zeroed). */
typedef struct {
    uint8_t num_stages;
    struct {
        int8_t  tex_unit;         /* -1 if stage does not reference TEXC/TEXA, else 0..3 */
        uint8_t uv_idx;           /* 0..3 */
        uint8_t ras_chan;         /* 0=col0, 1=col1, 2=zero */
        uint8_t c_in[4];          /* VgxTevColorArg 0..15 */
        uint8_t c_op;             /* VgxTevOp */
        uint8_t c_bias;           /* VgxTevBias */
        uint8_t c_scale;          /* VgxTevScale */
        uint8_t c_clamp;
        uint8_t c_reg;            /* VgxTevRegID 0..3 */
        uint8_t a_in[4];          /* VgxTevAlphaArg 0..7 */
        uint8_t a_op;
        uint8_t a_bias;
        uint8_t a_scale;
        uint8_t a_clamp;
        uint8_t a_reg;
        uint8_t ras_swap[4];      /* Channel swizzle 0..3 (0,1,2,3 = identity) */
        uint8_t tex_swap[4];
    } stage[VGX_SPEC_MAX_STAGES];
    uint8_t alpha_enabled;        /* 0 = always pass (emits NO discard -> keeps SGX543 Early-Z/HSR!) */
    uint8_t alpha_comp0;
    uint8_t alpha_comp1;
    uint8_t alpha_op;
    uint8_t fog_enable;
    uint8_t dst_alpha_enable;
} VgxFragKey;

/** Compute deterministic 64-bit FNV-1a hash of a canonical vertex or fragment key. */
uint64_t vgx_shadergen_hash_vert_key(const VgxVertKey *key);
uint64_t vgx_shadergen_hash_frag_key(const VgxFragKey *key);

/** Format canonical shader bank stem name ("vgxs_v_<16hex>" / "vgxs_f_<16hex>"). */
void vgx_shadergen_vert_name(uint64_t hash, char out_name[VGX_SPEC_NAME_LEN]);
void vgx_shadergen_frag_name(uint64_t hash, char out_name[VGX_SPEC_NAME_LEN]);

/**
 * Capture the canonical vertex and fragment specialization keys for the current VitaGX state.
 * Safe to call on both PS Vita and host builds.
 */
void vgx_shadergen_capture_keys(VgxVertKey *out_vkey, VgxFragKey *out_fkey);

/**
 * Emit specialized, branch-free PS Vita Cg vertex shader source for `key` into `out_buf`.
 * Returns bytes written (excluding NUL terminator), or 0 on buffer overflow / invalid args.
 */
size_t vgx_shadergen_emit_vert_cg(const VgxVertKey *key, char *out_buf, size_t buf_cap);

/**
 * Emit specialized, branch-free PS Vita Cg fragment shader source for `key` into `out_buf`.
 * Opaque materials emit zero `discard` instructions so SGX543 Early-Z / HSR stays fully active.
 * Returns bytes written (excluding NUL terminator), or 0 on buffer overflow / invalid args.
 */
size_t vgx_shadergen_emit_frag_cg(const VgxFragKey *key, char *out_buf, size_t buf_cap);

/* =========================================================================
 * Runtime Bank Loading, Miss-Recording & Optional On-Device Cg Compile
 * ========================================================================= */

/**
 * Load a pre-baked specialized shader bank (.gxb produced by tools/vgx_bake_bank.py).
 * Draws whose canonical (VgxVertKey, VgxFragKey) match entries in this bank automatically
 * run on the specialized zero-branch shaders; misses fall back seamlessly to the built-in bank.
 */
VgxResult vgx_shadergen_load_bank_file(const char *path);

/** Load a pre-baked specialized shader bank from an in-memory buffer (copied internally). */
VgxResult vgx_shadergen_load_bank_mem(const void *data, size_t bytes);

/** Unload any loaded specialized shader bank and clear cached specialized programs. */
void vgx_shadergen_unload_bank(void);

/**
 * Enable automatic recording of missed specialized shader keys as ready-to-bake `.cg` files
 * inside `dump_dir` (e.g. "ux0:data/mygame/missed_cg"). Pass NULL to disable.
 * After playing through a game, bake the dumped folder with `tools/vgx_bake_bank.py` into a `.gxb`.
 */
void vgx_shadergen_enable_miss_dump(const char *dump_dir);

/**
 * Enable optional on-device runtime Cg compilation for missed specialized keys (requires
 * VitaGXM built with VITAGXM_ENABLE_RUNTIME_CG=ON and initialized with enable_runtime_cg=true).
 * Compiled `.gxp` binaries are disk-cached inside `cache_dir`. Pass NULL to disable.
 */
void vgx_shadergen_enable_runtime_cg(const char *cache_dir);

#ifdef __cplusplus
}
#endif

#endif /* VITAGX_SHADERGEN_H */
