/* SPDX-License-Identifier: MIT */
#ifndef VGCX_INTERNAL_H
#define VGCX_INTERNAL_H

#include <vitagcx/vitagcx.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VGCX_MAX_SHADER_TEV_FAST 2u
#define VGCX_MAX_SHADER_TEV_STD  4u
#define VGCX_MAX_SHADER_TEV_FULL 8u
#define VGCX_MAX_EXTERNAL_TEX    1024u
#define VGCX_MAX_SUBTARGETS      16u
#define VGCX_SPEC_CACHE_CAP      256u
#define VGCX_SPEC_DUMP_SEEN_CAP  256u

#define VGCX_UDIRTY_LIGHTS       (1u << 0)
#define VGCX_UDIRTY_TEXGEN       (1u << 1)
#define VGCX_UDIRTY_TEXMTX       (1u << 2)
#define VGCX_UDIRTY_POSTMTX      (1u << 3)
#define VGCX_UDIRTY_KCOL         (1u << 4)
#define VGCX_UDIRTY_ALPHA        (1u << 5)
#define VGCX_UDIRTY_FOG          (1u << 6)
#define VGCX_UDIRTY_ALL          0x7Fu

typedef struct {
    bool         enable;
    VgcxColorSrc  amb_src;
    VgcxColorSrc  mat_src;
    uint32_t     light_mask;
    VgcxDiffuseFn diff_fn;
    VgcxAttnFn    attn_fn;
} VgcxChanCtrl;

typedef struct {
    VgcxTexGenType func;
    VgcxTexGenSrc  src;
    uint32_t      mtx;
    bool          normalize;
    uint32_t      postmtx;
    bool          manual_scale;
    uint16_t      s_scale;
    uint16_t      t_scale;
} VgcxTexGenState;

typedef struct {
    /* Order */
    VgcxTexCoordID coord;
    VgcxTexMapID   map;
    VgcxChannelID  chan;
    /* Color op */
    VgcxTevColorArg c_in[4];
    VgcxTevOp       c_op;
    VgcxTevBias     c_bias;
    VgcxTevScale    c_scale;
    bool           c_clamp;
    VgcxTevRegID    c_reg;
    /* Alpha op */
    VgcxTevAlphaArg a_in[4];
    VgcxTevOp       a_op;
    VgcxTevBias     a_bias;
    VgcxTevScale    a_scale;
    bool           a_clamp;
    VgcxTevRegID    a_reg;
    /* Konst & swaps */
    VgcxTevKColorSel kcolor_sel;
    VgcxTevKAlphaSel kalpha_sel;
    VgcxTevSwapSel   ras_swap;
    VgcxTevSwapSel   tex_swap;
} VgcxTevStageState;

typedef struct {
    const void *data;
    VgcxTlutFmt  format;
    uint16_t    num_entries;
    uint64_t    hash;
    uint32_t    rgba[256]; /* Pre-decoded RGBA8 for <=256 entry TLUTs (C4/C8) */
    bool        valid;
} VgcxTlutSlot;

typedef struct {
    VgcxTexObj obj;
    bool      valid;
} VgcxBoundTex;

#ifndef VITAGCX_HOST_ONLY

typedef struct {
    VgxmShader  *vshader;
    VgxmShader  *fshader;
    /* Vertex uniforms */
    VgxmUniform  u_proj;
    VgxmUniform  u_mv;
    VgxmUniform  u_mvp;
    VgxmUniform  u_nrm_mtx;
    VgxmUniform  u_chan_ctrl;
    VgxmUniform  u_chan_mat;
    VgxmUniform  u_chan_amb;
    VgxmUniform  u_light_pos;
    VgxmUniform  u_light_dir;
    VgxmUniform  u_light_col;
    VgxmUniform  u_light_attn;
    VgxmUniform  u_light_attn2;
    VgxmUniform  u_texgen_cfg;
    VgxmUniform  u_texmtx;
    VgxmUniform  u_postmtx;
    VgxmUniform  u_fog_params;
    /* Fragment uniforms */
    VgxmUniform  u_tev_meta;
    VgxmUniform  u_tev_order;
    VgxmUniform  u_tev_cin;
    VgxmUniform  u_tev_cop;
    VgxmUniform  u_tev_ain;
    VgxmUniform  u_tev_aop;
    VgxmUniform  u_tev_reg_init;
    VgxmUniform  u_tev_kcolor;
    VgxmUniform  u_tev_swap;
    VgxmUniform  u_alpha_cfg;
    VgxmUniform  u_fog_color;
    VgxmUniform  u_ztex_cfg;
    bool         has_frag_uniforms;
} VgcxShaderProgram;

typedef struct {
    uint8_t       tier;          /* 0=fast, 1=std, 2=full, 3=ztex, 4=specialized */
    uint8_t       blend_mode;
    uint8_t       blend_src;
    uint8_t       blend_dst;
    uint8_t       logic_op;
    uint8_t       color_mask;
    uint8_t       prim_kind;     /* 0=tri/fill, 1=line, 2=point */
    uint8_t       idx_u32;       /* 0=16-bit indices, 1=32-bit indices */
    uint64_t      vhash;         /* Non-zero only when tier == 4 */
    uint64_t      fhash;         /* Non-zero only when tier == 4 */
} VgcxPipelineKey;

typedef struct {
    uint64_t         hash;
    VgxmShader      *shader;
    VgcxShaderProgram uniforms;   /* Only relevant stage uniforms populated */
    uint8_t          tex_mask;    /* Fragment only: bitmask of TEXUNIT0..3 actually sampled */
    bool             in_use;
    bool             owned;       /* True = owned by VitaGCX (destroy on unload); false = borrowed via lookup cb */
    bool             miss_cached; /* True = tried bank/runtime and missed (avoid repeated lookups) */
} VgcxSpecShaderEntry;

typedef struct {
    VgcxPipelineKey key;
    VgxmPipeline  *pipe;
} VgcxPipelineEntry;

typedef struct {
    const void *data;
    uint16_t    width;
    uint16_t    height;
    VgcxTexFmt   format;
    uint64_t    content_hash;
    uint64_t    tlut_hash;
    uint64_t    last_used_frame;
    uint32_t    inval_gen;
    VgxmTexture *tex;
    bool        in_use;
} VgcxTexCacheEntry;

typedef struct {
    const void  *dl_data;
    uint32_t     dl_size;
    uint64_t     layout_hash;
    uint64_t     last_used_frame;
    VgcxPrimitive prim;
    uint32_t     vert_count;
    uint32_t     index_count;
    bool         multi_mtx;
    bool         idx_u32;
    VgxmBuffer  *vbo;
    VgxmBuffer  *ibo;
    bool         in_use;
} VgcxDlCacheEntry;

typedef struct {
    void       *dest_key;
    uint16_t    width;
    uint16_t    height;
    VgxmTarget *target;
    bool        in_use;
} VgcxSubtargetEntry;

#endif /* !VITAGCX_HOST_ONLY */

typedef struct {
    bool              initialized;
    VgcxDesc           desc;
    bool              in_frame;
    bool              managed_pass;
    uint64_t          frame_counter;

    /* Virtual EFB & presentation */
    uint32_t          efb_w;
    uint32_t          efb_h;
    VgcxAspectMode     aspect_mode;
    VgcxShaderTier     shader_tier_override;

    /* Projection, viewport, scissor, clear */
    VgxMtx44          proj_gx;
    VgxMtx44          proj_gxm;
    VgcxProjectionType proj_type;
    float             vp_x, vp_y, vp_w, vp_h, vp_near, vp_far;
    uint32_t          sc_x, sc_y, sc_w, sc_h;
    int32_t           sc_ox, sc_oy;
    VgcxColor          clear_color;
    uint32_t          clear_z;

    /* Matrix tables */
    VgxMtx34          pos_mtx[VGCX_MAX_POS_MTX];
    VgxMtx34          nrm_mtx[VGCX_MAX_POS_MTX];
    VgxMtx34          tex_mtx[VGCX_MAX_TEX_MTX];
    VgcxTexMtxType     tex_mtx_type[VGCX_MAX_TEX_MTX];
    VgxMtx34          post_tex_mtx[VGCX_MAX_POST_TEX_MTX];
    uint8_t           cur_mtx;

    /* Lighting & color channels */
    uint8_t           num_chans;
    VgcxChanCtrl       color_ctrl[VGCX_MAX_CHANS];
    VgcxChanCtrl       alpha_ctrl[VGCX_MAX_CHANS];
    VgcxColor          chan_amb[VGCX_MAX_CHANS];
    VgcxColor          chan_mat[VGCX_MAX_CHANS];
    float             chan_amb_f[VGCX_MAX_CHANS][4];
    float             chan_mat_f[VGCX_MAX_CHANS][4];
    VgcxLightObj       lights[VGCX_MAX_LIGHTS];
    float             light_col_f[VGCX_MAX_LIGHTS][4];

    /* TexCoord generation */
    uint8_t           num_tex_gens;
    uint8_t           texgen_pos_mtx_mask;
    VgcxTexGenState    texgen[VGCX_MAX_TEX_COORDS];
    float             texgen_inv_s[VGCX_MAX_TEX_COORDS];
    float             texgen_inv_t[VGCX_MAX_TEX_COORDS];

    /* TEV */
    uint8_t           num_tev_stages;
    VgcxTevStageState  tev[VGCX_MAX_TEV_STAGES];
    float             tev_reg[VGCX_MAX_TEV_REGS][4];
    float             tev_kcolor[VGCX_MAX_TEV_KCOLORS][4];
    uint8_t           swap_table[VGCX_MAX_TEV_SWAP_TABLES][4];

    /* Pixel engine */
    VgcxCompare        alpha_comp0;
    uint8_t           alpha_ref0;
    VgcxAlphaOp        alpha_op;
    VgcxCompare        alpha_comp1;
    uint8_t           alpha_ref1;
    float             alpha_ref_f[2];

    bool              z_enable;
    VgcxCompare        z_func;
    bool              z_update;
    bool              z_comp_before_tex;
    VgcxZTexOp         ztex_op;
    VgcxTexFmt         ztex_fmt;
    uint32_t          ztex_bias;

    VgcxBlendMode      blend_mode;
    VgcxBlendFactor    blend_src;
    VgcxBlendFactor    blend_dst;
    VgcxLogicOp        logic_op;
    bool              color_update;
    bool              alpha_update;
    bool              dst_alpha_enable;
    uint8_t           dst_alpha_val;
    VgcxCullMode       cull_mode;

    VgcxFogType        fog_type;
    float             fog_start;
    float             fog_end;
    float             fog_near;
    float             fog_far;
    VgcxColor          fog_color;
    float             fog_color_f[4];
    float             fog_inv_range;

    uint8_t           line_width;
    uint8_t           point_size;

    /* Textures, TLUTs, EFB copy */
    VgcxTlutSlot       tluts[VGCX_MAX_TLUTS];
    VgcxBoundTex       bound_tex[VGCX_MAX_TEX_MAPS];
    uint16_t          copy_src_x, copy_src_y, copy_src_w, copy_src_h;
    uint16_t          copy_dst_w, copy_dst_h;
    VgcxTexFmt         copy_dst_fmt;
    bool              copy_dst_mipmap;

    /* Vertex layout & immediate mode */
    VgcxVertexLayout   layout;
    bool              imm_active;
    VgcxPrimitive      imm_prim;
    VgcxVtxFmt         imm_fmt;
    uint16_t          imm_expected;
    VgcxVertex        *imm_verts;
    uint32_t          imm_capacity;
    uint32_t          imm_count;
    VgcxVertex         imm_cur;
    bool              imm_cur_started;
    bool              imm_cur_has_pos;
    uint8_t           imm_clr_cursor;
    uint8_t           imm_tex_cursor;

    /* Telemetry */
    VgcxStats          stats;

#ifndef VITAGCX_HOST_ONLY
    /* VitaGXM resources */
    VgxmBank          *shader_bank;
    VgcxShaderProgram   progs[4]; /* 0=fast, 1=std, 2=full, 3=ztex */
    VgxmTexture       *white_tex;

    /* Specialized TEV shader bank, lookup caches, miss-dump & runtime Cg */
    VgxmBank          *spec_bank;
    VgcxShaderLookupFn spec_lookup_cb;
    void              *spec_lookup_user;
    VgcxShaderMissFn   spec_miss_cb;
    void              *spec_miss_user;
    VgcxSpecShaderEntry spec_vcache[VGCX_SPEC_CACHE_CAP];
    VgcxSpecShaderEntry spec_fcache[VGCX_SPEC_CACHE_CAP];
    uint32_t           spec_vcount;
    uint32_t           spec_fcount;
    char               miss_dump_dir[192];
    char               runtime_cg_dir[192];
    uint64_t           dumped_hashes[VGCX_SPEC_DUMP_SEEN_CAP];
    uint32_t           dumped_count;

    VgcxPipelineEntry *pipe_cache;
    uint32_t          pipe_count;
    uint32_t          pipe_cap;
    uint32_t          pipe_evict_cursor;

    VgcxTexCacheEntry *tex_cache;
    uint32_t          tex_cap;
    int32_t          *tex_hash_tab;
    uint32_t          tex_hash_mask;
    uint32_t          tex_inval_gen;
    uint8_t          *tex_scratch;
    size_t            tex_scratch_cap;

    VgcxDlCacheEntry  *dl_cache;
    uint32_t          dl_cap;

    const VgxmTexture *external_tex[VGCX_MAX_EXTERNAL_TEX];
    VgcxSubtargetEntry  subtargets[VGCX_MAX_SUBTARGETS];
    int32_t            active_subtarget; /* -1 = main pass */
    bool               subtarget_paused_main_pass;

    /* Fast draw-time state caches (avoid redundant shadergen key capture, hashing, and pipe lookups) */
    bool                shader_state_dirty;
    bool                pipe_state_dirty;
    uint8_t             cached_tier;
    uint8_t             cached_spec_tex_mask;
    uint8_t             cached_spec_num_tgens;
    uint8_t             cached_prim_kind;
    uint8_t             cached_idx_u32;
    uint64_t            cached_vhash;
    uint64_t            cached_fhash;
    VgcxShaderProgram   cached_spec_prog;
    const VgcxShaderProgram *cached_active_prog;
    VgxmPipeline       *cached_pipe;
    VgxmPipeline       *last_bound_pipe;
    /* Per-pass GXM hardware state shadow cache */
    bool                hw_state_valid;
    VgcxCullMode        last_cull;
    bool                last_z_enable;
    bool                last_z_update;
    VgcxCompare         last_z_func;
    uint32_t            last_line_width;
    const VgxmTexture  *last_bound_tex[VGCX_MAX_TEX_MAPS];
    const void         *last_bound_vbo;
    /* Fragment uniform redundancy cache (skips sceGxmReserveFragmentDefaultUniformBuffer when unchanged) */
    VgxmPipeline       *last_frag_u_pipe;
    bool                frag_u_dirty;
    /* Generation-cached MVP = P * M matrices (avoids redundant NEON mat4 mul per draw) */
    uint32_t            proj_gen;
    uint32_t            pos_mtx_gen[VGCX_MAX_POS_MTX];
    uint32_t            mvp_proj_gen[VGCX_MAX_POS_MTX];
    uint32_t            mvp_pos_gen[VGCX_MAX_POS_MTX];
    float               cached_mvp[VGCX_MAX_POS_MTX][16];
    /* Dirty-cached pre-packed uniform arrays for specialized shaders */
    uint32_t            u_dirty;
    uint32_t            u_light_cnt;
    float               u_lpos[32];
    float               u_ldir[32];
    float               u_lattn[32];
    float               u_lattn2[32];
    float               u_tgcfg[16];
    float               u_tmtx[48];
    float               u_pmtx[48];
    float               u_kcol[32];
    float               u_acfg[4];
    float               u_fparams[4];
    float               u_fcol[4];
    /* O(1) open-addressing hash indices (-1 = empty) */
    int16_t             spec_vhash_tab[512];
    int16_t             spec_fhash_tab[512];
    int16_t             pipe_hash_tab[1024];
    /* Off-stack scratch buffer for specialized Cg generation (avoids 8 KiB on 64 KiB Vita thread stack) */
    char                spec_cg_buf[8192];
#endif
} VgcxState;

extern VgcxState g_vgcx;

/* Internal helpers */
void vgcx_state_reset_defaults(VgcxState *st);
void vgcx_apply_viewport_and_scissor(void);
void vgcx_submit_primitive(VgcxPrimitive prim, const VgcxVertex *verts, uint32_t vert_count,
                          const uint16_t *indices, uint32_t index_count);

/* Internal compact texture untilers (RGB565, IA8/IA4->L8A8, I8/I4->U8) */
VgcxResult vgcx_tex_untile_rgb565(const void *src, uint32_t width, uint32_t height, uint16_t *out_rgb565);
VgcxResult vgcx_tex_untile_ia8_l8a8(const void *src, uint32_t width, uint32_t height, uint8_t *out_l8a8);
VgcxResult vgcx_tex_untile_ia4_l8a8(const void *src, uint32_t width, uint32_t height, uint8_t *out_l8a8);
VgcxResult vgcx_tex_untile_i8_u8(const void *src, uint32_t width, uint32_t height, uint8_t *out_u8);
VgcxResult vgcx_tex_untile_i4_u8(const void *src, uint32_t width, uint32_t height, uint8_t *out_u8);

/* Internal multi-primitive Display List merger (accumulates compatible strips/fans/quads into 1 VBO + 1 IBO) */
typedef struct {
    VgcxGpuVertex *verts;
    uint32_t       vcount;
    uint32_t       vcap;
    uint32_t      *indices32;
    uint32_t       icount;
    uint32_t       icap;
    uint32_t       prim_count;
    uint8_t        prim_kind; /* 0=tri, 1=line, 2=point */
    bool           has_prim;
} VgcxDlMerger;

uint8_t       vgcx_dl_prim_kind(VgcxPrimitive prim);
VgcxPrimitive vgcx_dl_canonical_prim(uint8_t prim_kind);
void          vgcx_dl_merger_init(VgcxDlMerger *m);
void          vgcx_dl_merger_free(VgcxDlMerger *m);
bool          vgcx_dl_merger_append(VgcxDlMerger *m, VgcxPrimitive prim,
                                    const VgcxGpuVertex *verts, uint32_t vcount,
                                    const uint16_t *indices, uint32_t icount);

#ifndef VITAGCX_HOST_ONLY
VgcxResult vgcx_render_init(void);
void      vgcx_render_shutdown(void);
const VgxmTexture *vgcx_resolve_bound_texture(uint32_t map_idx);
void      vgcx_tex_cache_invalidate_all(void);
void      vgcx_dl_cache_invalidate_all(void);
bool      vgcx_try_replay_cached_dl(const void *dl_data, uint32_t dl_size);
void      vgcx_compute_viewport_and_scissor(float *out_vx, float *out_vy,
                                            float *out_vw, float *out_vh,
                                            float *out_near, float *out_far,
                                            uint32_t *out_sx, uint32_t *out_sy,
                                            uint32_t *out_sw, uint32_t *out_sh);
void      vgcx_invalidate_hw_state_cache(void);
bool      vgcx_render_record_gpu_draw(VgxmDeferredCtx *dctx, VgcxPrimitive prim,
                                      const void *gpu_vbo, uint32_t vert_count,
                                      const void *gpu_ibo, uint32_t index_count,
                                      bool cpu_transformed, uint8_t active_mtx, bool idx_u32);
#endif

#ifdef __cplusplus
}
#endif

#endif /* VGCX_INTERNAL_H */
