/* SPDX-License-Identifier: MIT */
#ifndef VITAGCX_H
#define VITAGCX_H

#include "vitagcx_types.h"
#include "vitagcx_tex.h"
#include "vitagcx_dl.h"
#include "vitagcx_shadergen.h"

#ifndef VITAGCX_HOST_ONLY
#include <vitagxm/vitagxm.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Lifecycle & Frame Control
 * ========================================================================= */

/** Populate `desc` with balanced PS Vita GameCube/Wii defaults. */
void vgcx_desc_defaults(VgcxDesc *desc);

/**
 * Initialize VitaGCX on top of an already-initialized VitaGXM context.
 * Loads the embedded precompiled MIT TEV shader bank (zero runtime Cg required).
 */
VgcxResult vgcx_init(const VgcxDesc *desc);

/** Release all cached pipelines, textures, display lists, and shaders. */
void vgcx_shutdown(void);

/**
 * Begin a VitaGCX frame (resets per-frame telemetry and binds the active pass viewport/scissor).
 * Call inside an active `vgxm_begin_frame()` + `vgxm_begin_pass()` pair, or pass `manage_pass=true`
 * to have VitaGCX open/close the main VitaGXM render pass automatically.
 */
VgcxResult vgcx_begin_frame(bool manage_pass, const VgcxColor *clear_color, float clear_depth);

/** End a VitaGCX frame (flushes pending state and closes the VitaGXM pass if `manage_pass` was true). */
VgcxResult vgcx_end_frame(void);

/** Configure the virtual GameCube/Wii EFB resolution (default: 640x480). */
void vgcx_set_efb_size(uint32_t width, uint32_t height);

/** Configure how virtual EFB coordinates map onto the PS Vita target. */
void vgcx_set_aspect_mode(VgcxAspectMode mode);

/** Override the automatic TEV shader tier selection policy. */
void vgcx_set_shader_tier(VgcxShaderTier tier);

/** Retrieve latest per-frame VitaGCX rendering statistics. */
void vgcx_get_stats(VgcxStats *out_stats);

/* =========================================================================
 * Projection, Viewport, Scissor & Matrix Helpers
 * ========================================================================= */

void vgcx_set_projection(const VgxMtx44 mtx, VgcxProjectionType type);
void vgcx_set_viewport(float left, float top, float wd, float ht, float nearz, float farz);
void vgcx_set_scissor(uint32_t left, uint32_t top, uint32_t wd, uint32_t ht);
void vgcx_set_scissor_box_offset(int32_t x_off, int32_t y_off);
void vgcx_set_copy_clear(VgcxColor clear_clr, uint32_t clear_z);

/** Issue a mid-pass scissored EFB clear (color and/or depth) via VitaGXM. */
void vgcx_clear_efb(bool clear_color, bool clear_depth);

/** Build a GameCube GX-convention perspective matrix (NDC Z in [-1, 0]). */
void vgcx_mtx_perspective(VgxMtx44 out, float fov_y_deg, float aspect, float near_z, float far_z);

/** Build a GameCube GX-convention orthographic matrix (NDC Z in [-1, 0]). */
void vgcx_mtx_ortho(VgxMtx44 out, float top, float bottom, float left, float right, float near_z, float far_z);

/** Build a GameCube GX-convention frustum matrix (NDC Z in [-1, 0]). */
void vgcx_mtx_frustum(VgxMtx44 out, float top, float bottom, float left, float right, float near_z, float far_z);

/** Load a 3x4 model-view matrix into position slot `idx` (VGCX_PNMTX0..9). */
void vgcx_load_pos_mtx_imm(const VgxMtx34 mtx, uint32_t idx);

/** Load a 3x4 normal matrix into normal slot `idx` (VGCX_PNMTX0..9). */
void vgcx_load_nrm_mtx_imm(const VgxMtx34 mtx, uint32_t idx);

/** Select active position/normal matrix slot (VGCX_PNMTX0..9). */
void vgcx_set_current_mtx(uint32_t idx);

/** Load a 3x4 or 2x4 texture matrix into slot `idx` (VGCX_TEXMTX0..9 or VGCX_PTTEXMTX0..19). */
void vgcx_load_tex_mtx_imm(const VgxMtx34 mtx, uint32_t idx, VgcxTexMtxType type);

/* =========================================================================
 * Lighting & Color Channels
 * ========================================================================= */

void vgcx_set_num_chans(uint8_t num_chans);
void vgcx_set_chan_ctrl(VgcxChannelID chan, bool enable, VgcxColorSrc amb_src, VgcxColorSrc mat_src,
                       uint32_t light_mask, VgcxDiffuseFn diff_fn, VgcxAttnFn attn_fn);
void vgcx_set_chan_amb_color(VgcxChannelID chan, VgcxColor color);
void vgcx_set_chan_mat_color(VgcxChannelID chan, VgcxColor color);

void vgcx_init_light_pos(VgcxLightObj *obj, float x, float y, float z);
void vgcx_init_light_dir(VgcxLightObj *obj, float nx, float ny, float nz);
void vgcx_init_light_color(VgcxLightObj *obj, VgcxColor color);
void vgcx_init_light_attn(VgcxLightObj *obj, float a0, float a1, float a2, float k0, float k1, float k2);
void vgcx_init_light_spot(VgcxLightObj *obj, float cutoff_deg, VgcxSpotFn spot_fn);
void vgcx_init_light_dist_attn(VgcxLightObj *obj, float ref_dist, float ref_bright, VgcxDistAttnFn dist_fn);
void vgcx_init_specular_dir(VgcxLightObj *obj, float nx, float ny, float nz);
void vgcx_init_light_shininess(VgcxLightObj *obj, float shininess);
void vgcx_load_light_obj_imm(const VgcxLightObj *obj, VgcxLightID light);

/* =========================================================================
 * TexCoord Generation
 * ========================================================================= */

void vgcx_set_num_tex_gens(uint8_t num_tex_gens);
void vgcx_set_tex_coord_gen2(VgcxTexCoordID dst_coord, VgcxTexGenType func, VgcxTexGenSrc src_param,
                            uint32_t mtx, bool normalize, uint32_t postmtx);
void vgcx_set_tex_coord_scale_manually(VgcxTexCoordID coord, bool enable, uint16_t s_scale, uint16_t t_scale);

/* =========================================================================
 * TEV (Texture Environment) Pipeline
 * ========================================================================= */

void vgcx_set_num_tev_stages(uint8_t num_stages);
void vgcx_set_tev_op(VgcxTevStageID stage, VgcxTevMode mode);
void vgcx_set_tev_order(VgcxTevStageID stage, VgcxTexCoordID coord, VgcxTexMapID map, VgcxChannelID color);
void vgcx_set_tev_color_in(VgcxTevStageID stage, VgcxTevColorArg a, VgcxTevColorArg b,
                          VgcxTevColorArg c, VgcxTevColorArg d);
void vgcx_set_tev_color_op(VgcxTevStageID stage, VgcxTevOp op, VgcxTevBias bias, VgcxTevScale scale,
                          bool clamp, VgcxTevRegID out_reg);
void vgcx_set_tev_alpha_in(VgcxTevStageID stage, VgcxTevAlphaArg a, VgcxTevAlphaArg b,
                          VgcxTevAlphaArg c, VgcxTevAlphaArg d);
void vgcx_set_tev_alpha_op(VgcxTevStageID stage, VgcxTevOp op, VgcxTevBias bias, VgcxTevScale scale,
                          bool clamp, VgcxTevRegID out_reg);
void vgcx_set_tev_color(VgcxTevRegID reg, VgcxColor color);
void vgcx_set_tev_color_s10(VgcxTevRegID reg, VgcxColorS10 color);
void vgcx_set_tev_kcolor(VgcxTevKColorID id, VgcxColor color);
void vgcx_set_tev_kcolor_sel(VgcxTevStageID stage, VgcxTevKColorSel sel);
void vgcx_set_tev_kalpha_sel(VgcxTevStageID stage, VgcxTevKAlphaSel sel);
void vgcx_set_tev_swap_mode(VgcxTevStageID stage, VgcxTevSwapSel ras_sel, VgcxTevSwapSel tex_sel);
void vgcx_set_tev_swap_mode_table(VgcxTevSwapSel table, VgcxTevColorChan r, VgcxTevColorChan g,
                                 VgcxTevColorChan b, VgcxTevColorChan a);

/* =========================================================================
 * Pixel Engine: Alpha Compare, Depth, Z-Texture, Blend, Fog & Cull
 * ========================================================================= */

void vgcx_set_alpha_compare(VgcxCompare comp0, uint8_t ref0, VgcxAlphaOp op,
                           VgcxCompare comp1, uint8_t ref1);
void vgcx_set_z_mode(bool compare_enable, VgcxCompare func, bool update_enable);
void vgcx_set_z_comp_loc(bool before_tex);
void vgcx_set_z_texture(VgcxZTexOp op, VgcxTexFmt fmt, uint32_t bias);
void vgcx_set_blend_mode(VgcxBlendMode type, VgcxBlendFactor src_factor,
                        VgcxBlendFactor dst_factor, VgcxLogicOp op);
void vgcx_set_color_update(bool enable);
void vgcx_set_alpha_update(bool enable);
void vgcx_set_dst_alpha(bool enable, uint8_t alpha);
void vgcx_set_cull_mode(VgcxCullMode mode);
void vgcx_set_fog(VgcxFogType type, float startz, float endz, float nearz, float farz, VgcxColor color);
void vgcx_set_line_width(uint8_t width, uint32_t tex_offsets);
void vgcx_set_point_size(uint8_t point_size, uint32_t tex_offsets);

/* =========================================================================
 * Textures, TLUTs & EFB Copy-to-Texture
 * ========================================================================= */

void vgcx_init_tex_obj(VgcxTexObj *obj, const void *image_ptr, uint16_t width, uint16_t height,
                      VgcxTexFmt format, VgcxTexWrapMode wrap_s, VgcxTexWrapMode wrap_t, bool mipmap);
void vgcx_init_tex_obj_ci(VgcxTexObj *obj, const void *image_ptr, uint16_t width, uint16_t height,
                         VgcxTexFmt format, VgcxTexWrapMode wrap_s, VgcxTexWrapMode wrap_t,
                         bool mipmap, uint32_t tlut_name);
void vgcx_init_tex_obj_lod(VgcxTexObj *obj, VgcxTexFilter min_filt, VgcxTexFilter mag_filt,
                          float min_lod, float max_lod, float lod_bias,
                          bool bias_clamp, bool do_edge_lod, VgcxAnisotropy max_aniso);
void vgcx_init_tlut_obj(VgcxTlutObj *obj, const void *lut_ptr, VgcxTlutFmt fmt, uint16_t num_entries);
void vgcx_load_tlut(const VgcxTlutObj *obj, uint32_t tlut_name);
void vgcx_load_tex_obj(const VgcxTexObj *obj, VgcxTexMapID id);
void vgcx_invalidate_tex_all(void);

#ifndef VITAGCX_HOST_ONLY
/**
 * Register a native VitaGXM texture (such as an offscreen VgxmTarget's color texture)
 * and return a non-zero external_id usable with `VgcxTexObj.external_id`.
 */
uint32_t vgcx_register_external_texture(const VgxmTexture *tex);
void     vgcx_unregister_external_texture(uint32_t external_id);
#endif

/* EFB Copy-to-Texture (supports both fast dedicated small subtargets and hardware copy) */
void vgcx_set_tex_copy_src(uint16_t left, uint16_t top, uint16_t wd, uint16_t ht);
void vgcx_set_tex_copy_dst(uint16_t wd, uint16_t ht, VgcxTexFmt fmt, bool mipmap);

/**
 * Capture the active EFB sub-region into a GPU texture keyed by `dest_key` (typically the
 * game's destination RAM buffer pointer so subsequent `vgcx_init_tex_obj(..., dest_key, ...)`
 * automatically binds the zero-copy GPU texture!). If `clear` is true, issues a scissored clear.
 */
void vgcx_copy_tex(void *dest_key, bool clear);

/**
 * Optional zero-stall small EFB sub-pass helper (ideal for reflections like Melee's 80x60
 * Fountain of Dreams mirror or off-stage portraits): redirects subsequent VitaGCX draws into
 * a dedicated cached `VgxmTarget` keyed by `dest_key` so `vgcx_copy_tex(dest_key, ...)` avoids
 * splitting or ForceStore/ForceLoad-ing the full 960x544 main framebuffer.
 */
VgcxResult vgcx_begin_subtarget(void *dest_key, uint16_t width, uint16_t height,
                              bool clear_color, bool clear_depth);
VgcxResult vgcx_end_subtarget(void);

/* =========================================================================
 * Vertex Format, Immediate Mode & Display Lists
 * ========================================================================= */

void vgcx_clear_vtx_desc(void);
void vgcx_set_vtx_desc(VgcxAttr attr, VgcxAttrType type);
void vgcx_set_vtx_attr_fmt(VgcxVtxFmt vtxfmt, VgcxAttr attr, VgcxCompCnt cnt, VgcxCompType type, uint8_t frac);
void vgcx_set_array(VgcxAttr attr, const void *base_ptr, uint8_t stride);

void vgcx_begin(VgcxPrimitive prim, VgcxVtxFmt vtxfmt, uint16_t nverts);
void vgcx_end(void);

/* Immediate-mode vertex attribute writers (call between vgcx_begin and vgcx_end) */
void vgcx_matrix_index_1u8(uint8_t idx);
void vgcx_position_3f32(float x, float y, float z);
void vgcx_position_2f32(float x, float y);
void vgcx_position_3s16(int16_t x, int16_t y, int16_t z);
void vgcx_position_2s16(int16_t x, int16_t y);
void vgcx_position_1x8(uint8_t idx);
void vgcx_position_1x16(uint16_t idx);

void vgcx_normal_3f32(float nx, float ny, float nz);
void vgcx_normal_3s16(int16_t nx, int16_t ny, int16_t nz);
void vgcx_normal_1x8(uint8_t idx);
void vgcx_normal_1x16(uint16_t idx);

void vgcx_color_4u8(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
void vgcx_color_3u8(uint8_t r, uint8_t g, uint8_t b);
void vgcx_color_1u32(uint32_t rgba);
void vgcx_color_1u16(uint16_t rgb565);
void vgcx_color_1x8(uint8_t idx);
void vgcx_color_1x16(uint16_t idx);

void vgcx_texcoord_2f32(float s, float t);
void vgcx_texcoord_2s16(int16_t s, int16_t t);
void vgcx_texcoord_1x8(uint8_t idx);
void vgcx_texcoord_1x16(uint16_t idx);

/** Execute a big-endian GameCube/Wii GX display list (memoized automatically when enabled). */
void vgcx_call_display_list(const void *list, uint32_t nbytes);

/** Clear memoized display list geometry cache (call when dynamic DL memory is overwritten). */
void vgcx_invalidate_dl_cache(void);

/** 64-byte SGX543 cache-line-aligned GPU vertex layout used by all VitaGCX pipelines. */
typedef struct {
    float   pos[3];
    float   nrm[3];
    uint8_t col0[4];
    uint8_t col1[4];
    float   uv01[4]; /* xy = uv0, zw = uv1 */
    float   uv23[4]; /* xy = uv2, zw = uv3 */
} VgcxGpuVertex;

/**
 * Fast bulk primitive submission bypassing per-vertex immediate-mode calls.
 * When `indices` is NULL, generates sequential indices (converting VGCX_TRIANGLESTRIP
 * into indexed triangles with GX alternating winding automatically).
 */
void vgcx_submit_indexed(VgcxPrimitive prim, const VgcxVertex *verts, uint32_t vert_count,
                         const uint16_t *indices, uint32_t index_count);

/**
 * Zero-copy GPU primitive submission using caller-managed GPU-mapped VgcxGpuVertex and
 * 16-bit index buffers (either persistent VgxmBuffer memory or vgxm_alloc_transient memory).
 */
void vgcx_submit_gpu_indexed(VgcxPrimitive prim, const VgcxGpuVertex *gpu_vbo, uint32_t vert_count,
                             const uint16_t *gpu_ibo, uint32_t index_count,
                             uint8_t active_mtx, bool cpu_transformed);

/**
 * Zero-copy GPU primitive submission using caller-managed GPU-mapped VgcxGpuVertex and
 * 32-bit index buffers (ideal for persistent multi-mesh static geometry pools > 65535 verts).
 */
void vgcx_submit_gpu_indexed_u32(VgcxPrimitive prim, const VgcxGpuVertex *gpu_vbo, uint32_t vert_count,
                                 const uint32_t *gpu_ibo, uint32_t index_count,
                                 uint8_t active_mtx, bool cpu_transformed);

/* =========================================================================
 * Deferred Hardware Command Lists (VgxmCmdList / SceGxmCommandList)
 * ========================================================================= */

/** Opaque handle representing the active VitaGCX context (optional; NULL uses default). */
typedef struct VgcxCtx VgcxCtx;

/** Reusable hardware deferred command list backed by a VitaGXM VgxmDeferredCtx. */
typedef struct VgcxCmdList VgcxCmdList;

/** Return the active global VitaGCX context handle (NULL if vgcx_init() has not been called). */
VgcxCtx *vgcx_get_ctx(void);

/**
 * Create a reusable deferred hardware command list.
 * `ctx` may be NULL to bind to the active global VitaGCX context.
 * `cmd_ring_bytes` configures the VDM/vertex/fragment ring budget (0 = balanced defaults).
 * `transient_bytes` configures per-list transient scratch memory (0 = compact default).
 */
VgcxCmdList *vgcx_cmdlist_create(VgcxCtx *ctx, size_t cmd_ring_bytes, size_t transient_bytes);

/** Destroy a command list and release its underlying deferred context. */
void vgcx_cmdlist_destroy(VgcxCmdList *cl);

/**
 * Begin a deferred recording session on `cl`.
 * May be called ahead of time (outside vgcx_begin_frame) or on a worker thread for static batches.
 * Captures the active viewport/scissor into the deferred context and resets recorded draw counts.
 */
VgcxResult vgcx_cmdlist_begin_record(VgcxCmdList *cl);

/**
 * Record a prebuilt GPU-mapped indexed draw (16-bit indices) into `cl` using the current
 * VitaGCX pipeline/material/uniform state. Matches `vgcx_submit_gpu_indexed()` semantics.
 */
VgcxResult vgcx_cmdlist_submit_indexed(VgcxCmdList *cl, VgcxPrimitive prim,
                                       const VgcxGpuVertex *gpu_vbo, uint32_t vert_count,
                                       const uint16_t *gpu_ibo, uint32_t index_count,
                                       uint8_t active_mtx, bool cpu_transformed);

/**
 * Record a prebuilt GPU-mapped indexed draw (32-bit indices) into `cl` using the current
 * VitaGCX pipeline/material/uniform state. Matches `vgcx_submit_gpu_indexed_u32()` semantics.
 */
VgcxResult vgcx_cmdlist_submit_indexed_u32(VgcxCmdList *cl, VgcxPrimitive prim,
                                           const VgcxGpuVertex *gpu_vbo, uint32_t vert_count,
                                           const uint32_t *gpu_ibo, uint32_t index_count,
                                           uint8_t active_mtx, bool cpu_transformed);

/** Finalize recording into a reusable hardware command list. */
VgcxResult vgcx_cmdlist_end_record(VgcxCmdList *cl);

/** Reset a command list to empty/invalid without destroying its backing deferred context. */
void vgcx_cmdlist_reset(VgcxCmdList *cl);

/**
 * Replay a finalized command list inside an active VitaGCX frame / VitaGXM render pass via
 * a single hardware `vgxm_cmdlist_execute()` call, then invalidate and synchronize hardware
 * state shadow caches so surrounding immediate draws remain 100% consistent.
 * `ctx` may be NULL to use the active global VitaGCX context.
 */
VgcxResult vgcx_cmdlist_execute(VgcxCtx *ctx, const VgcxCmdList *cl);

/** Return true if `cl` holds a finalized, executable command list. */
bool vgcx_cmdlist_is_valid(const VgcxCmdList *cl);

/** Return the number of GPU draws recorded in `cl`. */
uint32_t vgcx_cmdlist_draw_count(const VgcxCmdList *cl);

/* =========================================================================
 * Pure State Helpers (Also Host-Testable)
 * ========================================================================= */

/** Convert a GX projection matrix (NDC Z in [-1, 0]) to VitaGXM clip Z [0, 1]. */
void vgcx_convert_projection_to_gxm(const VgxMtx44 gx_proj, VgxMtx44 out_gxm_proj);

/** Evaluate active TEV/channel/texgen complexity and pick the optimal shader tier. */
VgcxShaderTier vgcx_select_shader_tier(uint8_t num_tev_stages, uint8_t num_chans,
                                     uint8_t num_tex_gens, bool has_swap_tables,
                                     bool has_ztex, bool has_multi_mtx);

#ifdef __cplusplus
}
#endif

#endif /* VITAGCX_H */
