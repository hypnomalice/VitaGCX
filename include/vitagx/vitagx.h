/* SPDX-License-Identifier: MIT */
#ifndef VITAGX_H
#define VITAGX_H

#include "vitagx_types.h"
#include "vitagx_tex.h"
#include "vitagx_dl.h"
#include "vitagx_shadergen.h"

#ifndef VITAGX_HOST_ONLY
#include <vitagxm/vitagxm.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Lifecycle & Frame Control
 * ========================================================================= */

/** Populate `desc` with balanced PS Vita GameCube/Wii defaults. */
void vgx_desc_defaults(VgxDesc *desc);

/**
 * Initialize VitaGX on top of an already-initialized VitaGXM context.
 * Loads the embedded precompiled MIT TEV shader bank (zero runtime Cg required).
 */
VgxResult vgx_init(const VgxDesc *desc);

/** Release all cached pipelines, textures, display lists, and shaders. */
void vgx_shutdown(void);

/**
 * Begin a VitaGX frame (resets per-frame telemetry and binds the active pass viewport/scissor).
 * Call inside an active `vgxm_begin_frame()` + `vgxm_begin_pass()` pair, or pass `manage_pass=true`
 * to have VitaGX open/close the main VitaGXM render pass automatically.
 */
VgxResult vgx_begin_frame(bool manage_pass, const VgxColor *clear_color, float clear_depth);

/** End a VitaGX frame (flushes pending state and closes the VitaGXM pass if `manage_pass` was true). */
VgxResult vgx_end_frame(void);

/** Configure the virtual GameCube/Wii EFB resolution (default: 640x480). */
void vgx_set_efb_size(uint32_t width, uint32_t height);

/** Configure how virtual EFB coordinates map onto the PS Vita target. */
void vgx_set_aspect_mode(VgxAspectMode mode);

/** Override the automatic TEV shader tier selection policy. */
void vgx_set_shader_tier(VgxShaderTier tier);

/** Retrieve latest per-frame VitaGX rendering statistics. */
void vgx_get_stats(VgxStats *out_stats);

/* =========================================================================
 * Projection, Viewport, Scissor & Matrix Helpers
 * ========================================================================= */

void vgx_set_projection(const VgxMtx44 mtx, VgxProjectionType type);
void vgx_set_viewport(float left, float top, float wd, float ht, float nearz, float farz);
void vgx_set_scissor(uint32_t left, uint32_t top, uint32_t wd, uint32_t ht);
void vgx_set_scissor_box_offset(int32_t x_off, int32_t y_off);
void vgx_set_copy_clear(VgxColor clear_clr, uint32_t clear_z);

/** Issue a mid-pass scissored EFB clear (color and/or depth) via VitaGXM. */
void vgx_clear_efb(bool clear_color, bool clear_depth);

/** Build a GameCube GX-convention perspective matrix (NDC Z in [-1, 0]). */
void vgx_mtx_perspective(VgxMtx44 out, float fov_y_deg, float aspect, float near_z, float far_z);

/** Build a GameCube GX-convention orthographic matrix (NDC Z in [-1, 0]). */
void vgx_mtx_ortho(VgxMtx44 out, float top, float bottom, float left, float right, float near_z, float far_z);

/** Build a GameCube GX-convention frustum matrix (NDC Z in [-1, 0]). */
void vgx_mtx_frustum(VgxMtx44 out, float top, float bottom, float left, float right, float near_z, float far_z);

/** Load a 3x4 model-view matrix into position slot `idx` (VGX_PNMTX0..9). */
void vgx_load_pos_mtx_imm(const VgxMtx34 mtx, uint32_t idx);

/** Load a 3x4 normal matrix into normal slot `idx` (VGX_PNMTX0..9). */
void vgx_load_nrm_mtx_imm(const VgxMtx34 mtx, uint32_t idx);

/** Select active position/normal matrix slot (VGX_PNMTX0..9). */
void vgx_set_current_mtx(uint32_t idx);

/** Load a 3x4 or 2x4 texture matrix into slot `idx` (VGX_TEXMTX0..9 or VGX_PTTEXMTX0..19). */
void vgx_load_tex_mtx_imm(const VgxMtx34 mtx, uint32_t idx, VgxTexMtxType type);

/* =========================================================================
 * Lighting & Color Channels
 * ========================================================================= */

void vgx_set_num_chans(uint8_t num_chans);
void vgx_set_chan_ctrl(VgxChannelID chan, bool enable, VgxColorSrc amb_src, VgxColorSrc mat_src,
                       uint32_t light_mask, VgxDiffuseFn diff_fn, VgxAttnFn attn_fn);
void vgx_set_chan_amb_color(VgxChannelID chan, VgxColor color);
void vgx_set_chan_mat_color(VgxChannelID chan, VgxColor color);

void vgx_init_light_pos(VgxLightObj *obj, float x, float y, float z);
void vgx_init_light_dir(VgxLightObj *obj, float nx, float ny, float nz);
void vgx_init_light_color(VgxLightObj *obj, VgxColor color);
void vgx_init_light_attn(VgxLightObj *obj, float a0, float a1, float a2, float k0, float k1, float k2);
void vgx_init_light_spot(VgxLightObj *obj, float cutoff_deg, VgxSpotFn spot_fn);
void vgx_init_light_dist_attn(VgxLightObj *obj, float ref_dist, float ref_bright, VgxDistAttnFn dist_fn);
void vgx_init_specular_dir(VgxLightObj *obj, float nx, float ny, float nz);
void vgx_init_light_shininess(VgxLightObj *obj, float shininess);
void vgx_load_light_obj_imm(const VgxLightObj *obj, VgxLightID light);

/* =========================================================================
 * TexCoord Generation
 * ========================================================================= */

void vgx_set_num_tex_gens(uint8_t num_tex_gens);
void vgx_set_tex_coord_gen2(VgxTexCoordID dst_coord, VgxTexGenType func, VgxTexGenSrc src_param,
                            uint32_t mtx, bool normalize, uint32_t postmtx);
void vgx_set_tex_coord_scale_manually(VgxTexCoordID coord, bool enable, uint16_t s_scale, uint16_t t_scale);

/* =========================================================================
 * TEV (Texture Environment) Pipeline
 * ========================================================================= */

void vgx_set_num_tev_stages(uint8_t num_stages);
void vgx_set_tev_op(VgxTevStageID stage, VgxTevMode mode);
void vgx_set_tev_order(VgxTevStageID stage, VgxTexCoordID coord, VgxTexMapID map, VgxChannelID color);
void vgx_set_tev_color_in(VgxTevStageID stage, VgxTevColorArg a, VgxTevColorArg b,
                          VgxTevColorArg c, VgxTevColorArg d);
void vgx_set_tev_color_op(VgxTevStageID stage, VgxTevOp op, VgxTevBias bias, VgxTevScale scale,
                          bool clamp, VgxTevRegID out_reg);
void vgx_set_tev_alpha_in(VgxTevStageID stage, VgxTevAlphaArg a, VgxTevAlphaArg b,
                          VgxTevAlphaArg c, VgxTevAlphaArg d);
void vgx_set_tev_alpha_op(VgxTevStageID stage, VgxTevOp op, VgxTevBias bias, VgxTevScale scale,
                          bool clamp, VgxTevRegID out_reg);
void vgx_set_tev_color(VgxTevRegID reg, VgxColor color);
void vgx_set_tev_color_s10(VgxTevRegID reg, VgxColorS10 color);
void vgx_set_tev_kcolor(VgxTevKColorID id, VgxColor color);
void vgx_set_tev_kcolor_sel(VgxTevStageID stage, VgxTevKColorSel sel);
void vgx_set_tev_kalpha_sel(VgxTevStageID stage, VgxTevKAlphaSel sel);
void vgx_set_tev_swap_mode(VgxTevStageID stage, VgxTevSwapSel ras_sel, VgxTevSwapSel tex_sel);
void vgx_set_tev_swap_mode_table(VgxTevSwapSel table, VgxTevColorChan r, VgxTevColorChan g,
                                 VgxTevColorChan b, VgxTevColorChan a);

/* =========================================================================
 * Pixel Engine: Alpha Compare, Depth, Z-Texture, Blend, Fog & Cull
 * ========================================================================= */

void vgx_set_alpha_compare(VgxCompare comp0, uint8_t ref0, VgxAlphaOp op,
                           VgxCompare comp1, uint8_t ref1);
void vgx_set_z_mode(bool compare_enable, VgxCompare func, bool update_enable);
void vgx_set_z_comp_loc(bool before_tex);
void vgx_set_z_texture(VgxZTexOp op, VgxTexFmt fmt, uint32_t bias);
void vgx_set_blend_mode(VgxBlendMode type, VgxBlendFactor src_factor,
                        VgxBlendFactor dst_factor, VgxLogicOp op);
void vgx_set_color_update(bool enable);
void vgx_set_alpha_update(bool enable);
void vgx_set_dst_alpha(bool enable, uint8_t alpha);
void vgx_set_cull_mode(VgxCullMode mode);
void vgx_set_fog(VgxFogType type, float startz, float endz, float nearz, float farz, VgxColor color);
void vgx_set_line_width(uint8_t width, uint32_t tex_offsets);
void vgx_set_point_size(uint8_t point_size, uint32_t tex_offsets);

/* =========================================================================
 * Textures, TLUTs & EFB Copy-to-Texture
 * ========================================================================= */

void vgx_init_tex_obj(VgxTexObj *obj, const void *image_ptr, uint16_t width, uint16_t height,
                      VgxTexFmt format, VgxTexWrapMode wrap_s, VgxTexWrapMode wrap_t, bool mipmap);
void vgx_init_tex_obj_ci(VgxTexObj *obj, const void *image_ptr, uint16_t width, uint16_t height,
                         VgxTexFmt format, VgxTexWrapMode wrap_s, VgxTexWrapMode wrap_t,
                         bool mipmap, uint32_t tlut_name);
void vgx_init_tex_obj_lod(VgxTexObj *obj, VgxTexFilter min_filt, VgxTexFilter mag_filt,
                          float min_lod, float max_lod, float lod_bias,
                          bool bias_clamp, bool do_edge_lod, VgxAnisotropy max_aniso);
void vgx_init_tlut_obj(VgxTlutObj *obj, const void *lut_ptr, VgxTlutFmt fmt, uint16_t num_entries);
void vgx_load_tlut(const VgxTlutObj *obj, uint32_t tlut_name);
void vgx_load_tex_obj(const VgxTexObj *obj, VgxTexMapID id);
void vgx_invalidate_tex_all(void);

#ifndef VITAGX_HOST_ONLY
/**
 * Register a native VitaGXM texture (such as an offscreen VgxmTarget's color texture)
 * and return a non-zero external_id usable with `VgxTexObj.external_id`.
 */
uint32_t vgx_register_external_texture(const VgxmTexture *tex);
void     vgx_unregister_external_texture(uint32_t external_id);
#endif

/* EFB Copy-to-Texture (supports both fast dedicated small subtargets and hardware copy) */
void vgx_set_tex_copy_src(uint16_t left, uint16_t top, uint16_t wd, uint16_t ht);
void vgx_set_tex_copy_dst(uint16_t wd, uint16_t ht, VgxTexFmt fmt, bool mipmap);

/**
 * Capture the active EFB sub-region into a GPU texture keyed by `dest_key` (typically the
 * game's destination RAM buffer pointer so subsequent `vgx_init_tex_obj(..., dest_key, ...)`
 * automatically binds the zero-copy GPU texture!). If `clear` is true, issues a scissored clear.
 */
void vgx_copy_tex(void *dest_key, bool clear);

/**
 * Optional zero-stall small EFB sub-pass helper (ideal for reflections like Melee's 80x60
 * Fountain of Dreams mirror or off-stage portraits): redirects subsequent VitaGX draws into
 * a dedicated cached `VgxmTarget` keyed by `dest_key` so `vgx_copy_tex(dest_key, ...)` avoids
 * splitting or ForceStore/ForceLoad-ing the full 960x544 main framebuffer.
 */
VgxResult vgx_begin_subtarget(void *dest_key, uint16_t width, uint16_t height,
                              bool clear_color, bool clear_depth);
VgxResult vgx_end_subtarget(void);

/* =========================================================================
 * Vertex Format, Immediate Mode & Display Lists
 * ========================================================================= */

void vgx_clear_vtx_desc(void);
void vgx_set_vtx_desc(VgxAttr attr, VgxAttrType type);
void vgx_set_vtx_attr_fmt(VgxVtxFmt vtxfmt, VgxAttr attr, VgxCompCnt cnt, VgxCompType type, uint8_t frac);
void vgx_set_array(VgxAttr attr, const void *base_ptr, uint8_t stride);

void vgx_begin(VgxPrimitive prim, VgxVtxFmt vtxfmt, uint16_t nverts);
void vgx_end(void);

/* Immediate-mode vertex attribute writers (call between vgx_begin and vgx_end) */
void vgx_matrix_index_1u8(uint8_t idx);
void vgx_position_3f32(float x, float y, float z);
void vgx_position_2f32(float x, float y);
void vgx_position_3s16(int16_t x, int16_t y, int16_t z);
void vgx_position_2s16(int16_t x, int16_t y);
void vgx_position_1x8(uint8_t idx);
void vgx_position_1x16(uint16_t idx);

void vgx_normal_3f32(float nx, float ny, float nz);
void vgx_normal_3s16(int16_t nx, int16_t ny, int16_t nz);
void vgx_normal_1x8(uint8_t idx);
void vgx_normal_1x16(uint16_t idx);

void vgx_color_4u8(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
void vgx_color_3u8(uint8_t r, uint8_t g, uint8_t b);
void vgx_color_1u32(uint32_t rgba);
void vgx_color_1u16(uint16_t rgb565);
void vgx_color_1x8(uint8_t idx);
void vgx_color_1x16(uint16_t idx);

void vgx_texcoord_2f32(float s, float t);
void vgx_texcoord_2s16(int16_t s, int16_t t);
void vgx_texcoord_1x8(uint8_t idx);
void vgx_texcoord_1x16(uint16_t idx);

/** Execute a big-endian GameCube/Wii GX display list (memoized automatically when enabled). */
void vgx_call_display_list(const void *list, uint32_t nbytes);

/** Clear memoized display list geometry cache (call when dynamic DL memory is overwritten). */
void vgx_invalidate_dl_cache(void);

/* =========================================================================
 * Pure State Helpers (Also Host-Testable)
 * ========================================================================= */

/** Convert a GX projection matrix (NDC Z in [-1, 0]) to VitaGXM clip Z [0, 1]. */
void vgx_convert_projection_to_gxm(const VgxMtx44 gx_proj, VgxMtx44 out_gxm_proj);

/** Evaluate active TEV/channel/texgen complexity and pick the optimal shader tier. */
VgxShaderTier vgx_select_shader_tier(uint8_t num_tev_stages, uint8_t num_chans,
                                     uint8_t num_tex_gens, bool has_swap_tables,
                                     bool has_ztex, bool has_multi_mtx);

#ifdef __cplusplus
}
#endif

#endif /* VITAGX_H */
