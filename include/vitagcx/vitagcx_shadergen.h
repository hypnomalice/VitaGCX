/* SPDX-License-Identifier: MIT */
#ifndef VITAGCX_SHADERGEN_H
#define VITAGCX_SHADERGEN_H

#include "vitagcx_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VGCX_SPEC_MAX_STAGES   8u
#define VGCX_SPEC_MAX_TEXGENS  4u
#define VGCX_SPEC_MAX_CHANS    2u
#define VGCX_SPEC_NAME_LEN     32u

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
        uint8_t alpha_enable;
        uint8_t alpha_mat_src;
        uint8_t alpha_amb_src;
        uint8_t alpha_diff_fn;
        uint8_t alpha_attn_fn;
        uint8_t alpha_light_mask;
    } chan[VGCX_SPEC_MAX_CHANS];
    uint8_t num_tex_gens;
    struct {
        uint8_t active;
        uint8_t is_3x4;
        uint8_t src_kind;         /* 0..3=TEX0..3, 4=POS, 5=NRM, 6=COLOR0, 7=COLOR1 */
        uint8_t identity_mtx;     /* 1 = bypass 3x4 multiply */
        uint8_t manual_scale;
        uint8_t dual_post;        /* 1 = apply post-transform matrix */
        uint8_t dual_norm;        /* 1 = normalize before post-transform */
    } texgen[VGCX_SPEC_MAX_TEXGENS];
    uint8_t fog_mode;             /* 0=none, 1=lin, 2=exp, 3=exp2, 4=revexp, 5=revexp2 */
    uint8_t fog_ortho;
} VgcxVertKey;

/** Canonical fragment shader specialization key (all unused fields zeroed). */
typedef struct {
    uint8_t num_stages;
    struct {
        int8_t  tex_unit;         /* -1 if stage does not reference TEXC/TEXA, else 0..7 */
        uint8_t uv_idx;           /* 0..3 */
        uint8_t ras_chan;         /* 0=col0, 1=col1, 2=zero */
        uint8_t c_in[4];          /* VgcxTevColorArg 0..15 */
        uint8_t c_op;             /* VgcxTevOp */
        uint8_t c_bias;           /* VgcxTevBias */
        uint8_t c_scale;          /* VgcxTevScale */
        uint8_t c_clamp;
        uint8_t c_reg;            /* VgcxTevRegID 0..3 */
        uint8_t a_in[4];          /* VgcxTevAlphaArg 0..7 */
        uint8_t a_op;
        uint8_t a_bias;
        uint8_t a_scale;
        uint8_t a_clamp;
        uint8_t a_reg;
        uint8_t ras_swap[4];      /* Channel swizzle 0..3 (0,1,2,3 = identity) */
        uint8_t tex_swap[4];
    } stage[VGCX_SPEC_MAX_STAGES];
    uint8_t alpha_enabled;        /* 0 = always pass (emits NO discard -> keeps SGX543 Early-Z/HSR!) */
    uint8_t alpha_comp0;
    uint8_t alpha_comp1;
    uint8_t alpha_op;
    uint8_t fog_enable;
    uint8_t dst_alpha_enable;
} VgcxFragKey;

/** Compute deterministic 64-bit FNV-1a hash of a canonical vertex or fragment key. */
uint64_t vgcx_shadergen_hash_vert_key(const VgcxVertKey *key);
uint64_t vgcx_shadergen_hash_frag_key(const VgcxFragKey *key);

/** Format canonical shader bank stem name ("vgcxs_v_<16hex>" / "vgcxs_f_<16hex>"). */
void vgcx_shadergen_vert_name(uint64_t hash, char out_name[VGCX_SPEC_NAME_LEN]);
void vgcx_shadergen_frag_name(uint64_t hash, char out_name[VGCX_SPEC_NAME_LEN]);

/**
 * Capture the canonical vertex and fragment specialization keys for the current VitaGCX state.
 * Safe to call on both PS Vita and host builds.
 */
void vgcx_shadergen_capture_keys(VgcxVertKey *out_vkey, VgcxFragKey *out_fkey);

/**
 * Emit specialized, branch-free PS Vita Cg vertex shader source for `key` into `out_buf`.
 * Returns bytes written (excluding NUL terminator), or 0 on buffer overflow / invalid args.
 */
size_t vgcx_shadergen_emit_vert_cg(const VgcxVertKey *key, char *out_buf, size_t buf_cap);

/**
 * Emit specialized, branch-free PS Vita Cg fragment shader source for `key` into `out_buf`.
 * Opaque materials emit zero `discard` instructions so SGX543 Early-Z / HSR stays fully active.
 * Returns bytes written (excluding NUL terminator), or 0 on buffer overflow / invalid args.
 */
size_t vgcx_shadergen_emit_frag_cg(const VgcxFragKey *key, char *out_buf, size_t buf_cap);

/* =========================================================================
 * Runtime Bank Loading, Miss-Recording & Optional On-Device Cg Compile
 * ========================================================================= */

/**
 * Load a pre-baked specialized shader bank (.gxb produced by tools/vgcx_bake_bank.py).
 * Draws whose canonical (VgcxVertKey, VgcxFragKey) match entries in this bank automatically
 * run on the specialized zero-branch shaders; misses fall back seamlessly to the built-in bank.
 */
VgcxResult vgcx_shadergen_load_bank_file(const char *path);

/** Load a pre-baked specialized shader bank from an in-memory buffer (copied internally). */
VgcxResult vgcx_shadergen_load_bank_mem(const void *data, size_t bytes);

/** Unload any loaded specialized shader bank and clear cached specialized programs. */
void vgcx_shadergen_unload_bank(void);

/**
 * Enable automatic recording of missed specialized shader keys as ready-to-bake `.cg` files
 * inside `dump_dir` (e.g. "ux0:data/mygame/missed_cg"). Pass NULL to disable.
 * After playing through a game, bake the dumped folder with `tools/vgcx_bake_bank.py` into a `.gxb`.
 */
void vgcx_shadergen_enable_miss_dump(const char *dump_dir);

/**
 * Enable optional on-device runtime Cg compilation for missed specialized keys (requires
 * VitaGXM built with VITAGXM_ENABLE_RUNTIME_CG=ON and initialized with enable_runtime_cg=true).
 * Compiled `.gxp` binaries are disk-cached inside `cache_dir`. Pass NULL to disable.
 */
void vgcx_shadergen_enable_runtime_cg(const char *cache_dir);

/**
 * Optional callback invoked whenever a specialized shader misses all loaded banks and needs
 * offline baking (e.g. forwarding into VitaLens `vlens_shader_miss_record()` for VitaBake).
 * `salted_key_hash` is the canonical key hash XORed with stage salt (0x56455254 vert / 0x46524147 frag).
 */
typedef void (*VgcxShaderMissFn)(bool is_vert, uint64_t salted_key_hash, const char *stem,
                                 const char *cg_source, size_t cg_len, void *user);
void vgcx_shadergen_set_miss_callback(VgcxShaderMissFn fn, void *user);

#ifndef VITAGCX_HOST_ONLY
typedef struct VgxmShader VgxmShader;
/**
 * Optional external shader bank lookup callback (e.g. backed by VitaBakeRT `.vgxb`).
 * Called first with `salted_key_hash` + `stem` (before emitting Cg), and if missed, called a
 * second time with `cg_source_hash` (`stem == NULL`) so banks packed from cached runtime GXPs
 * also resolve zero-plugin. Return a newly created `VgxmShader*` on hit, or NULL on miss.
 */
typedef VgxmShader *(*VgcxShaderLookupFn)(bool is_vert, uint64_t hash, const char *stem, void *user);
void vgcx_shadergen_set_lookup_callback(VgcxShaderLookupFn fn, void *user);
#endif

#ifdef __cplusplus
}
#endif

#endif /* VITAGCX_SHADERGEN_H */
