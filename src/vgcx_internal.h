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
#define VGCX_MAX_EXTERNAL_TEX    64u
#define VGCX_MAX_SUBTARGETS      16u
#define VGCX_SPEC_CACHE_CAP      128u
#define VGCX_SPEC_DUMP_SEEN_CAP  256u

/* 64-byte SGX543 cache-line-aligned GPU vertex shared by all shader tiers */
typedef struct {
    float   pos[3];
    float   nrm[3];
    uint8_t col0[4];
    uint8_t col1[4];
    float   uv01[4]; /* xy = uv0, zw = uv1 */
    float   uv23[4]; /* xy = uv2, zw = uv3 */
} VgcxGpuVertex;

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
    VgxmUniform  u_nrm_mtx;
    VgxmUniform  u_chan_ctrl;
    VgxmUniform  u_chan_mat;
    VgxmUniform  u_chan_amb;
    VgxmUniform  u_light_pos;
    VgxmUniform  u_light_dir;
    VgxmUniform  u_light_col;
    VgxmUniform  u_light_attn;
    VgxmUniform  u_texgen_cfg;
    VgxmUniform  u_texmtx;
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
} VgcxShaderProgram;

typedef struct {
    uint8_t       tier;          /* 0=fast, 1=std, 2=full, 3=ztex, 4=specialized */
    uint8_t       blend_mode;
    uint8_t       blend_src;
    uint8_t       blend_dst;
    uint8_t       logic_op;
    uint8_t       color_mask;
    uint8_t       prim_kind;     /* 0=tri/fill, 1=line, 2=point */
    uint8_t       _pad;
    uint64_t      vhash;         /* Non-zero only when tier == 4 */
    uint64_t      fhash;         /* Non-zero only when tier == 4 */
} VgcxPipelineKey;

typedef struct {
    uint64_t         hash;
    VgxmShader      *shader;
    VgcxShaderProgram uniforms;   /* Only relevant stage uniforms populated */
    bool             in_use;
    bool             miss_cached;/* True = tried bank/runtime and missed (avoid repeated lookups) */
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
    VgcxLightObj       lights[VGCX_MAX_LIGHTS];

    /* TexCoord generation */
    uint8_t           num_tex_gens;
    VgcxTexGenState    texgen[VGCX_MAX_TEX_COORDS];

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

    VgcxTexCacheEntry *tex_cache;
    uint32_t          tex_cap;

    VgcxDlCacheEntry  *dl_cache;
    uint32_t          dl_cap;

    const VgxmTexture *external_tex[VGCX_MAX_EXTERNAL_TEX];
    VgcxSubtargetEntry  subtargets[VGCX_MAX_SUBTARGETS];
    int32_t            active_subtarget; /* -1 = main pass */
#endif
} VgcxState;

extern VgcxState g_vgcx;

/* Internal helpers */
void vgcx_state_reset_defaults(VgcxState *st);
void vgcx_apply_viewport_and_scissor(void);
void vgcx_submit_primitive(VgcxPrimitive prim, const VgcxVertex *verts, uint32_t vert_count,
                          const uint16_t *indices, uint32_t index_count);

#ifndef VITAGCX_HOST_ONLY
VgcxResult vgcx_render_init(void);
void      vgcx_render_shutdown(void);
const VgxmTexture *vgcx_resolve_bound_texture(uint32_t map_idx);
void      vgcx_tex_cache_invalidate_all(void);
void      vgcx_dl_cache_invalidate_all(void);
bool      vgcx_try_replay_cached_dl(const void *dl_data, uint32_t dl_size);
#endif

#ifdef __cplusplus
}
#endif

#endif /* VGCX_INTERNAL_H */
