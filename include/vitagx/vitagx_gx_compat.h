/* SPDX-License-Identifier: MIT */
#ifndef VITAGX_GX_COMPAT_H
#define VITAGX_GX_COMPAT_H

/*
 * Optional clean-room drop-in compatibility header mapping classic GameCube/Wii
 * GX function names and constants directly onto VitaGX (`vgx_*`).
 * Include this only in translation units that want GX-style call names.
 */
#include "vitagx.h"

#define GXColor             VgxColor
#define GXColorS10          VgxColorS10
#define GXTexObj            VgxTexObj
#define GXTlutObj           VgxTlutObj
#define GXLightObj          VgxLightObj

#define GX_TRUE             true
#define GX_FALSE            false

#define GX_PERSPECTIVE      VGX_PERSPECTIVE
#define GX_ORTHOGRAPHIC     VGX_ORTHOGRAPHIC

#define GX_QUADS            VGX_QUADS
#define GX_TRIANGLES        VGX_TRIANGLES
#define GX_TRIANGLESTRIP    VGX_TRIANGLESTRIP
#define GX_TRIANGLEFAN      VGX_TRIANGLEFAN
#define GX_LINES            VGX_LINES
#define GX_LINESTRIP        VGX_LINESTRIP
#define GX_POINTS           VGX_POINTS

#define GX_CULL_NONE        VGX_CULL_NONE
#define GX_CULL_FRONT       VGX_CULL_FRONT
#define GX_CULL_BACK        VGX_CULL_BACK
#define GX_CULL_ALL         VGX_CULL_ALL

#define GX_PNMTX0           VGX_PNMTX0
#define GX_PNMTX1           VGX_PNMTX1
#define GX_PNMTX2           VGX_PNMTX2
#define GX_PNMTX3           VGX_PNMTX3
#define GX_PNMTX4           VGX_PNMTX4
#define GX_PNMTX5           VGX_PNMTX5
#define GX_PNMTX6           VGX_PNMTX6
#define GX_PNMTX7           VGX_PNMTX7
#define GX_PNMTX8           VGX_PNMTX8
#define GX_PNMTX9           VGX_PNMTX9
#define GX_TEXMTX0          VGX_TEXMTX0
#define GX_TEXMTX1          VGX_TEXMTX1
#define GX_TEXMTX2          VGX_TEXMTX2
#define GX_TEXMTX3          VGX_TEXMTX3
#define GX_IDENTITY         VGX_IDENTITY
#define GX_PTIDENTITY       VGX_PTIDENTITY

#define GX_VA_PNMTXIDX      VGX_VA_PNMTXIDX
#define GX_VA_POS           VGX_VA_POS
#define GX_VA_NRM           VGX_VA_NRM
#define GX_VA_CLR0          VGX_VA_CLR0
#define GX_VA_CLR1          VGX_VA_CLR1
#define GX_VA_TEX0          VGX_VA_TEX0
#define GX_VA_TEX1          VGX_VA_TEX1
#define GX_VA_TEX2          VGX_VA_TEX2
#define GX_VA_TEX3          VGX_VA_TEX3

#define GX_NONE             VGX_NONE
#define GX_DIRECT           VGX_DIRECT
#define GX_INDEX8           VGX_INDEX8
#define GX_INDEX16          VGX_INDEX16

#define GX_VTXFMT0          VGX_VTXFMT0
#define GX_VTXFMT1          VGX_VTXFMT1
#define GX_VTXFMT2          VGX_VTXFMT2
#define GX_VTXFMT3          VGX_VTXFMT3
#define GX_VTXFMT4          VGX_VTXFMT4
#define GX_VTXFMT5          VGX_VTXFMT5
#define GX_VTXFMT6          VGX_VTXFMT6
#define GX_VTXFMT7          VGX_VTXFMT7

#define GX_POS_XY           VGX_POS_XY
#define GX_POS_XYZ          VGX_POS_XYZ
#define GX_NRM_XYZ          VGX_NRM_XYZ
#define GX_CLR_RGB          VGX_CLR_RGB
#define GX_CLR_RGBA         VGX_CLR_RGBA
#define GX_TEX_S            VGX_TEX_S
#define GX_TEX_ST           VGX_TEX_ST

#define GX_U8               VGX_U8
#define GX_S8               VGX_S8
#define GX_U16              VGX_U16
#define GX_S16              VGX_S16
#define GX_F32              VGX_F32
#define GX_RGB565           VGX_RGB565
#define GX_RGB8             VGX_RGB8
#define GX_RGBX8            VGX_RGBX8
#define GX_RGBA4            VGX_RGBA4
#define GX_RGBA6            VGX_RGBA6
#define GX_RGBA8            VGX_RGBA8

#define GX_COLOR0           VGX_COLOR0
#define GX_COLOR1           VGX_COLOR1
#define GX_ALPHA0           VGX_ALPHA0
#define GX_ALPHA1           VGX_ALPHA1
#define GX_COLOR0A0         VGX_COLOR0A0
#define GX_COLOR1A1         VGX_COLOR1A1
#define GX_COLOR_NULL       VGX_COLOR_NULL
#define GX_SRC_REG          VGX_SRC_REG
#define GX_SRC_VTX          VGX_SRC_VTX
#define GX_DF_NONE          VGX_DF_NONE
#define GX_DF_SIGN          VGX_DF_SIGN
#define GX_DF_CLAMP         VGX_DF_CLAMP
#define GX_AF_SPEC          VGX_AF_SPEC
#define GX_AF_SPOT          VGX_AF_SPOT
#define GX_AF_NONE          VGX_AF_NONE
#define GX_LIGHT0           VGX_LIGHT0
#define GX_LIGHT1           VGX_LIGHT1
#define GX_LIGHT2           VGX_LIGHT2
#define GX_LIGHT3           VGX_LIGHT3
#define GX_LIGHT4           VGX_LIGHT4
#define GX_LIGHT5           VGX_LIGHT5
#define GX_LIGHT6           VGX_LIGHT6
#define GX_LIGHT7           VGX_LIGHT7
#define GX_LIGHT_NULL       VGX_LIGHT_NULL

#define GX_TEXCOORD0        VGX_TEXCOORD0
#define GX_TEXCOORD1        VGX_TEXCOORD1
#define GX_TEXCOORD2        VGX_TEXCOORD2
#define GX_TEXCOORD3        VGX_TEXCOORD3
#define GX_TEXCOORD_NULL    VGX_TEXCOORD_NULL
#define GX_TEXMAP0          VGX_TEXMAP0
#define GX_TEXMAP1          VGX_TEXMAP1
#define GX_TEXMAP2          VGX_TEXMAP2
#define GX_TEXMAP3          VGX_TEXMAP3
#define GX_TEXMAP_NULL      VGX_TEXMAP_NULL
#define GX_TEX_DISABLE      VGX_TEX_DISABLE
#define GX_TG_MTX2x4        VGX_TG_MTX2x4
#define GX_TG_MTX3x4        VGX_TG_MTX3x4
#define GX_TG_POS           VGX_TG_POS
#define GX_TG_NRM           VGX_TG_NRM
#define GX_TG_TEX0          VGX_TG_TEX0
#define GX_TG_TEX1          VGX_TG_TEX1
#define GX_TG_TEX2          VGX_TG_TEX2
#define GX_TG_TEX3          VGX_TG_TEX3

#define GX_TEVSTAGE0        VGX_TEVSTAGE0
#define GX_TEVSTAGE1        VGX_TEVSTAGE1
#define GX_TEVSTAGE2        VGX_TEVSTAGE2
#define GX_TEVSTAGE3        VGX_TEVSTAGE3
#define GX_TEVSTAGE4        VGX_TEVSTAGE4
#define GX_TEVSTAGE5        VGX_TEVSTAGE5
#define GX_TEVSTAGE6        VGX_TEVSTAGE6
#define GX_TEVSTAGE7        VGX_TEVSTAGE7
#define GX_MODULATE         VGX_MODULATE
#define GX_DECAL            VGX_DECAL
#define GX_BLEND            VGX_BLEND
#define GX_REPLACE          VGX_REPLACE
#define GX_PASSCLR          VGX_PASSCLR

#define GX_TF_I4            VGX_TF_I4
#define GX_TF_I8            VGX_TF_I8
#define GX_TF_IA4           VGX_TF_IA4
#define GX_TF_IA8           VGX_TF_IA8
#define GX_TF_RGB565        VGX_TF_RGB565
#define GX_TF_RGB5A3        VGX_TF_RGB5A3
#define GX_TF_RGBA8         VGX_TF_RGBA8
#define GX_TF_C4            VGX_TF_C4
#define GX_TF_C8            VGX_TF_C8
#define GX_TF_C14X2         VGX_TF_C14X2
#define GX_TF_CMPR          VGX_TF_CMPR
#define GX_TF_Z8            VGX_TF_Z8
#define GX_TF_Z16           VGX_TF_Z16
#define GX_TF_Z24X8         VGX_TF_Z24X8
#define GX_CLAMP            VGX_CLAMP
#define GX_REPEAT           VGX_REPEAT
#define GX_MIRROR           VGX_MIRROR
#define GX_NEAR             VGX_NEAR
#define GX_LINEAR           VGX_LINEAR

#define GX_NEVER            VGX_NEVER
#define GX_LESS             VGX_LESS
#define GX_EQUAL            VGX_EQUAL
#define GX_LEQUAL           VGX_LEQUAL
#define GX_GREATER          VGX_GREATER
#define GX_NEQUAL           VGX_NEQUAL
#define GX_GEQUAL           VGX_GEQUAL
#define GX_ALWAYS           VGX_ALWAYS
#define GX_AOP_AND          VGX_AOP_AND
#define GX_AOP_OR           VGX_AOP_OR
#define GX_AOP_XOR          VGX_AOP_XOR
#define GX_AOP_XNOR         VGX_AOP_XNOR

#define GX_BM_NONE          VGX_BM_NONE
#define GX_BM_BLEND         VGX_BM_BLEND
#define GX_BM_LOGIC         VGX_BM_LOGIC
#define GX_BM_SUBTRACT      VGX_BM_SUBTRACT
#define GX_BL_ZERO          VGX_BL_ZERO
#define GX_BL_ONE           VGX_BL_ONE
#define GX_BL_SRCCLR        VGX_BL_SRCCLR
#define GX_BL_INVSRCCLR     VGX_BL_INVSRCCLR
#define GX_BL_SRCALPHA      VGX_BL_SRCALPHA
#define GX_BL_INVSRCALPHA   VGX_BL_INVSRCALPHA
#define GX_BL_DSTALPHA      VGX_BL_DSTALPHA
#define GX_BL_INVDSTALPHA   VGX_BL_INVDSTALPHA
#define GX_BL_DSTCLR        VGX_BL_DSTCLR
#define GX_BL_INVDSTCLR     VGX_BL_INVDSTCLR

#define GX_FOG_NONE         VGX_FOG_NONE
#define GX_FOG_PERSP_LIN    VGX_FOG_PERSP_LIN
#define GX_FOG_PERSP_EXP    VGX_FOG_PERSP_EXP
#define GX_FOG_PERSP_EXP2   VGX_FOG_PERSP_EXP2
#define GX_FOG_ORTHO_LIN    VGX_FOG_ORTHO_LIN

/* Function mappings */
#define GXSetProjection          vgx_set_projection
#define GXSetViewport            vgx_set_viewport
#define GXSetScissor             vgx_set_scissor
#define GXSetScissorBoxOffset    vgx_set_scissor_box_offset
#define GXSetCopyClear           vgx_set_copy_clear
#define GXLoadPosMtxImm          vgx_load_pos_mtx_imm
#define GXLoadNrmMtxImm          vgx_load_nrm_mtx_imm
#define GXSetCurrentMtx          vgx_set_current_mtx
#define GXLoadTexMtxImm          vgx_load_tex_mtx_imm
#define GXSetNumChans            vgx_set_num_chans
#define GXSetChanCtrl            vgx_set_chan_ctrl
#define GXSetChanAmbColor        vgx_set_chan_amb_color
#define GXSetChanMatColor        vgx_set_chan_mat_color
#define GXInitLightPos           vgx_init_light_pos
#define GXInitLightDir           vgx_init_light_dir
#define GXInitLightColor         vgx_init_light_color
#define GXInitLightAttn          vgx_init_light_attn
#define GXInitLightSpot          vgx_init_light_spot
#define GXInitLightDistAttn      vgx_init_light_dist_attn
#define GXLoadLightObjImm        vgx_load_light_obj_imm
#define GXSetNumTexGens          vgx_set_num_tex_gens
#define GXSetTexCoordGen2        vgx_set_tex_coord_gen2
#define GXSetTexCoordGen(d,f,s,m) vgx_set_tex_coord_gen2((d),(f),(s),(m),false,VGX_PTIDENTITY)
#define GXSetNumTevStages        vgx_set_num_tev_stages
#define GXSetTevOp               vgx_set_tev_op
#define GXSetTevOrder            vgx_set_tev_order
#define GXSetTevColorIn          vgx_set_tev_color_in
#define GXSetTevColorOp          vgx_set_tev_color_op
#define GXSetTevAlphaIn          vgx_set_tev_alpha_in
#define GXSetTevAlphaOp          vgx_set_tev_alpha_op
#define GXSetTevColor            vgx_set_tev_color
#define GXSetTevColorS10         vgx_set_tev_color_s10
#define GXSetTevKColor           vgx_set_tev_kcolor
#define GXSetTevKColorSel        vgx_set_tev_kcolor_sel
#define GXSetTevKAlphaSel        vgx_set_tev_kalpha_sel
#define GXSetTevSwapMode         vgx_set_tev_swap_mode
#define GXSetTevSwapModeTable    vgx_set_tev_swap_mode_table
#define GXSetAlphaCompare        vgx_set_alpha_compare
#define GXSetZMode               vgx_set_z_mode
#define GXSetZCompLoc            vgx_set_z_comp_loc
#define GXSetZTexture            vgx_set_z_texture
#define GXSetBlendMode           vgx_set_blend_mode
#define GXSetColorUpdate         vgx_set_color_update
#define GXSetAlphaUpdate         vgx_set_alpha_update
#define GXSetDstAlpha            vgx_set_dst_alpha
#define GXSetCullMode            vgx_set_cull_mode
#define GXSetFog                 vgx_set_fog
#define GXSetLineWidth           vgx_set_line_width
#define GXSetPointSize           vgx_set_point_size
#define GXInitTexObj             vgx_init_tex_obj
#define GXInitTexObjCI           vgx_init_tex_obj_ci
#define GXInitTexObjLOD          vgx_init_tex_obj_lod
#define GXInitTlutObj            vgx_init_tlut_obj
#define GXLoadTlut               vgx_load_tlut
#define GXLoadTexObj             vgx_load_tex_obj
#define GXInvalidateTexAll       vgx_invalidate_tex_all
#define GXSetTexCopySrc          vgx_set_tex_copy_src
#define GXSetTexCopyDst          vgx_set_tex_copy_dst
#define GXCopyTex                vgx_copy_tex
#define GXClearVtxDesc           vgx_clear_vtx_desc
#define GXSetVtxDesc             vgx_set_vtx_desc
#define GXSetVtxAttrFmt          vgx_set_vtx_attr_fmt
#define GXSetArray               vgx_set_array
#define GXBegin                  vgx_begin
#define GXEnd                    vgx_end
#define GXMatrixIndex1u8         vgx_matrix_index_1u8
#define GXPosition3f32           vgx_position_3f32
#define GXPosition2f32           vgx_position_2f32
#define GXPosition3s16           vgx_position_3s16
#define GXPosition2s16           vgx_position_2s16
#define GXPosition1x8            vgx_position_1x8
#define GXPosition1x16           vgx_position_1x16
#define GXNormal3f32             vgx_normal_3f32
#define GXNormal3s16             vgx_normal_3s16
#define GXNormal1x8              vgx_normal_1x8
#define GXNormal1x16             vgx_normal_1x16
#define GXColor4u8               vgx_color_4u8
#define GXColor3u8               vgx_color_3u8
#define GXColor1u32              vgx_color_1u32
#define GXColor1u16              vgx_color_1u16
#define GXColor1x8               vgx_color_1x8
#define GXColor1x16              vgx_color_1x16
#define GXTexCoord2f32           vgx_texcoord_2f32
#define GXTexCoord2s16           vgx_texcoord_2s16
#define GXTexCoord1x8            vgx_texcoord_1x8
#define GXTexCoord1x16           vgx_texcoord_1x16
#define GXCallDisplayList        vgx_call_display_list

#endif /* VITAGX_GX_COMPAT_H */
