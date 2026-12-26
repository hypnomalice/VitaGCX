/* SPDX-License-Identifier: MIT */
#ifndef VGX_INTERNAL_H
#define VGX_INTERNAL_H

#include <vitagx/vitagx.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VGX_MAX_SHADER_TEV_FAST 2u
#define VGX_MAX_SHADER_TEV_STD  4u
#define VGX_MAX_SHADER_TEV_FULL 8u
#define VGX_MAX_EXTERNAL_TEX    64u
#define VGX_MAX_SUBTARGETS      16u
#define VGX_SPEC_CACHE_CAP      128u
#define VGX_SPEC_DUMP_SEEN_CAP  256u

/* 64-byte SGX543 cache-line-aligned GPU vertex shared by all shader tiers */
typedef struct {
    float   pos[3];
    float   nrm[3];
    uint8_t col0[4];
    uint8_t col1[4];
    float   uv01[4]; /* xy = uv0, zw = uv1 */
    float   uv23[4]; /* xy = uv2, zw = uv3 */
} VgxGpuVertex;

typedef struct {
    bool         enable;
    VgxColorSrc  amb_src;
    VgxColorSrc  mat_src;
    uint32_t     light_mask;
    VgxDiffuseFn diff_fn;
    VgxAttnFn    attn_fn;
} VgxChanCtrl;

typedef struct {
    VgxTexGenType func;
    VgxTexGenSrc  src;
    uint32_t      mtx;
    bool          normalize;
    uint32_t      postmtx;
    bool          manual_scale;
    uint16_t      s_scale;
    uint16_t      t_scale;
} VgxTexGenState;

typedef struct {
    /* Order */
    VgxTexCoordID coord;
    VgxTexMapID   map;
    VgxChannelID  chan;
    /* Color op */
    VgxTevColorArg c_in[4];
    VgxTevOp       c_op;
    VgxTevBias     c_bias;
    VgxTevScale    c_scale;
    bool           c_clamp;
    VgxTevRegID    c_reg;
    /* Alpha op */
    VgxTevAlphaArg a_in[4];
    VgxTevOp       a_op;
    VgxTevBias     a_bias;
    VgxTevScale    a_scale;
    bool           a_clamp;
    VgxTevRegID    a_reg;
    /* Konst & swaps */
    VgxTevKColorSel kcolor_sel;
    VgxTevKAlphaSel kalpha_sel;
    VgxTevSwapSel   ras_swap;
    VgxTevSwapSel   tex_swap;
} VgxTevStageState;

typedef struct {
    const void *data;
    VgxTlutFmt  format;
    uint16_t    num_entries;
    uint64_t    hash;
    uint32_t    rgba[256]; /* Pre-decoded RGBA8 for <=256 entry TLUTs (C4/C8) */
    bool        valid;
} VgxTlutSlot;

typedef struct {
    VgxTexObj obj;
    bool      valid;
} VgxBoundTex;

#ifndef VITAGX_HOST_ONLY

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
} VgxShaderProgram;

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
} VgxPipelineKey;

typedef struct {
    uint64_t         hash;
    VgxmShader      *shader;
    VgxShaderProgram uniforms;   /* Only relevant stage uniforms populated */
    bool             in_use;
    bool             miss_cached;/* True = tried bank/runtime and missed (avoid repeated lookups) */
} VgxSpecShaderEntry;

typedef struct {
    VgxPipelineKey key;
    VgxmPipeline  *pipe;
} VgxPipelineEntry;

typedef struct {
    const void *data;
    uint16_t    width;
    uint16_t    height;
    VgxTexFmt   format;
    uint64_t    content_hash;
    uint64_t    tlut_hash;
    uint64_t    last_used_frame;
    VgxmTexture *tex;
    bool        in_use;
} VgxTexCacheEntry;

typedef struct {
    const void  *dl_data;
    uint32_t     dl_size;
    uint64_t     layout_hash;
    uint64_t     last_used_frame;
    VgxPrimitive prim;
    uint32_t     vert_count;
    uint32_t     index_count;
    bool         multi_mtx;
    VgxmBuffer  *vbo;
    VgxmBuffer  *ibo;
    bool         in_use;
} VgxDlCacheEntry;

typedef struct {
    void       *dest_key;
    uint16_t    width;
    uint16_t    height;
    VgxmTarget *target;
    bool        in_use;
} VgxSubtargetEntry;

#endif /* !VITAGX_HOST_ONLY */

typedef struct {
    bool              initialized;
    VgxDesc           desc;
    bool              in_frame;
    bool              managed_pass;
    uint64_t          frame_counter;

    /* Virtual EFB & presentation */
    uint32_t          efb_w;
    uint32_t          efb_h;
    VgxAspectMode     aspect_mode;
    VgxShaderTier     shader_tier_override;

    /* Projection, viewport, scissor, clear */
    VgxMtx44          proj_gx;
    VgxMtx44          proj_gxm;
    VgxProjectionType proj_type;
    float             vp_x, vp_y, vp_w, vp_h, vp_near, vp_far;
    uint32_t          sc_x, sc_y, sc_w, sc_h;
    int32_t           sc_ox, sc_oy;
    VgxColor          clear_color;
    uint32_t          clear_z;

    /* Matrix tables */
    VgxMtx34          pos_mtx[VGX_MAX_POS_MTX];
    VgxMtx34          nrm_mtx[VGX_MAX_POS_MTX];
    VgxMtx34          tex_mtx[VGX_MAX_TEX_MTX];
    VgxTexMtxType     tex_mtx_type[VGX_MAX_TEX_MTX];
    VgxMtx34          post_tex_mtx[VGX_MAX_POST_TEX_MTX];
    uint8_t           cur_mtx;

    /* Lighting & color channels */
    uint8_t           num_chans;
    VgxChanCtrl       color_ctrl[VGX_MAX_CHANS];
    VgxChanCtrl       alpha_ctrl[VGX_MAX_CHANS];
    VgxColor          chan_amb[VGX_MAX_CHANS];
    VgxColor          chan_mat[VGX_MAX_CHANS];
    VgxLightObj       lights[VGX_MAX_LIGHTS];

    /* TexCoord generation */
    uint8_t           num_tex_gens;
    VgxTexGenState    texgen[VGX_MAX_TEX_COORDS];

    /* TEV */
    uint8_t           num_tev_stages;
    VgxTevStageState  tev[VGX_MAX_TEV_STAGES];
    float             tev_reg[VGX_MAX_TEV_REGS][4];
    float             tev_kcolor[VGX_MAX_TEV_KCOLORS][4];
    uint8_t           swap_table[VGX_MAX_TEV_SWAP_TABLES][4];

    /* Pixel engine */
    VgxCompare        alpha_comp0;
    uint8_t           alpha_ref0;
    VgxAlphaOp        alpha_op;
    VgxCompare        alpha_comp1;
    uint8_t           alpha_ref1;

    bool              z_enable;
    VgxCompare        z_func;
    bool              z_update;
    bool              z_comp_before_tex;
    VgxZTexOp         ztex_op;
    VgxTexFmt         ztex_fmt;
    uint32_t          ztex_bias;

    VgxBlendMode      blend_mode;
    VgxBlendFactor    blend_src;
    VgxBlendFactor    blend_dst;
    VgxLogicOp        logic_op;
    bool              color_update;
    bool              alpha_update;
    bool              dst_alpha_enable;
    uint8_t           dst_alpha_val;
    VgxCullMode       cull_mode;

    VgxFogType        fog_type;
    float             fog_start;
    float             fog_end;
    float             fog_near;
    float             fog_far;
    VgxColor          fog_color;

    uint8_t           line_width;
    uint8_t           point_size;

    /* Textures, TLUTs, EFB copy */
    VgxTlutSlot       tluts[VGX_MAX_TLUTS];
    VgxBoundTex       bound_tex[VGX_MAX_TEX_MAPS];
    uint16_t          copy_src_x, copy_src_y, copy_src_w, copy_src_h;
    uint16_t          copy_dst_w, copy_dst_h;
    VgxTexFmt         copy_dst_fmt;
    bool              copy_dst_mipmap;

    /* Vertex layout & immediate mode */
    VgxVertexLayout   layout;
    bool              imm_active;
    VgxPrimitive      imm_prim;
    VgxVtxFmt         imm_fmt;
    uint16_t          imm_expected;
    VgxVertex        *imm_verts;
    uint32_t          imm_capacity;
    uint32_t          imm_count;
    VgxVertex         imm_cur;
    bool              imm_cur_started;
    uint8_t           imm_clr_cursor;
    uint8_t           imm_tex_cursor;

    /* Telemetry */
    VgxStats          stats;

#ifndef VITAGX_HOST_ONLY
    /* VitaGXM resources */
    VgxmBank          *shader_bank;
    VgxShaderProgram   progs[4]; /* 0=fast, 1=std, 2=full, 3=ztex */
    VgxmTexture       *white_tex;

    /* Specialized TEV shader bank, lookup caches, miss-dump & runtime Cg */
    VgxmBank          *spec_bank;
    VgxSpecShaderEntry spec_vcache[VGX_SPEC_CACHE_CAP];
    VgxSpecShaderEntry spec_fcache[VGX_SPEC_CACHE_CAP];
    uint32_t           spec_vcount;
    uint32_t           spec_fcount;
    char               miss_dump_dir[192];
    char               runtime_cg_dir[192];
    uint64_t           dumped_hashes[VGX_SPEC_DUMP_SEEN_CAP];
    uint32_t           dumped_count;

    VgxPipelineEntry *pipe_cache;
    uint32_t          pipe_count;
    uint32_t          pipe_cap;

    VgxTexCacheEntry *tex_cache;
    uint32_t          tex_cap;

    VgxDlCacheEntry  *dl_cache;
    uint32_t          dl_cap;

    const VgxmTexture *external_tex[VGX_MAX_EXTERNAL_TEX];
    VgxSubtargetEntry  subtargets[VGX_MAX_SUBTARGETS];
    int32_t            active_subtarget; /* -1 = main pass */
#endif
} VgxState;

extern VgxState g_vgx;

/* Internal helpers */
void vgx_state_reset_defaults(VgxState *st);
void vgx_apply_viewport_and_scissor(void);
void vgx_submit_primitive(VgxPrimitive prim, const VgxVertex *verts, uint32_t vert_count,
                          const uint16_t *indices, uint32_t index_count);

#ifndef VITAGX_HOST_ONLY
VgxResult vgx_render_init(void);
void      vgx_render_shutdown(void);
const VgxmTexture *vgx_resolve_bound_texture(uint32_t map_idx);
void      vgx_tex_cache_invalidate_all(void);
void      vgx_dl_cache_invalidate_all(void);
bool      vgx_try_replay_cached_dl(const void *dl_data, uint32_t dl_size);
#endif

#ifdef __cplusplus
}
#endif

#endif /* VGX_INTERNAL_H */
