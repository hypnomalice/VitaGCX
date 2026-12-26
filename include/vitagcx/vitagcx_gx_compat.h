/* SPDX-License-Identifier: MIT */
#ifndef VITAGCX_GX_COMPAT_H
#define VITAGCX_GX_COMPAT_H

/*
 * Optional clean-room drop-in compatibility header mapping classic GameCube/Wii
 * GX function names and constants directly onto VitaGCX (`vgcx_*`).
 * Include this only in translation units that want GX-style call names.
 */
#include "vitagcx.h"

#define GXColor             VgcxColor
#define GXColorS10          VgcxColorS10
#define GXTexObj            VgcxTexObj
#define GXTlutObj           VgcxTlutObj
#define GXLightObj          VgcxLightObj

#define GX_TRUE             true
#define GX_FALSE            false

#define GX_PERSPECTIVE      VGCX_PERSPECTIVE
#define GX_ORTHOGRAPHIC     VGCX_ORTHOGRAPHIC

#define GX_QUADS            VGCX_QUADS
#define GX_TRIANGLES        VGCX_TRIANGLES
#define GX_TRIANGLESTRIP    VGCX_TRIANGLESTRIP
#define GX_TRIANGLEFAN      VGCX_TRIANGLEFAN
#define GX_LINES            VGCX_LINES
#define GX_LINESTRIP        VGCX_LINESTRIP
#define GX_POINTS           VGCX_POINTS

#define GX_CULL_NONE        VGCX_CULL_NONE
#define GX_CULL_FRONT       VGCX_CULL_FRONT
#define GX_CULL_BACK        VGCX_CULL_BACK
#define GX_CULL_ALL         VGCX_CULL_ALL

#define GX_PNMTX0           VGCX_PNMTX0
#define GX_PNMTX1           VGCX_PNMTX1
#define GX_PNMTX2           VGCX_PNMTX2
#define GX_PNMTX3           VGCX_PNMTX3
#define GX_PNMTX4           VGCX_PNMTX4
#define GX_PNMTX5           VGCX_PNMTX5
#define GX_PNMTX6           VGCX_PNMTX6
#define GX_PNMTX7           VGCX_PNMTX7
#define GX_PNMTX8           VGCX_PNMTX8
#define GX_PNMTX9           VGCX_PNMTX9
#define GX_TEXMTX0          VGCX_TEXMTX0
#define GX_TEXMTX1          VGCX_TEXMTX1
#define GX_TEXMTX2          VGCX_TEXMTX2
#define GX_TEXMTX3          VGCX_TEXMTX3
#define GX_IDENTITY         VGCX_IDENTITY
#define GX_PTIDENTITY       VGCX_PTIDENTITY

#define GX_VA_PNMTXIDX      VGCX_VA_PNMTXIDX
#define GX_VA_POS           VGCX_VA_POS
#define GX_VA_NRM           VGCX_VA_NRM
#define GX_VA_CLR0          VGCX_VA_CLR0
#define GX_VA_CLR1          VGCX_VA_CLR1
#define GX_VA_TEX0          VGCX_VA_TEX0
#define GX_VA_TEX1          VGCX_VA_TEX1
#define GX_VA_TEX2          VGCX_VA_TEX2
#define GX_VA_TEX3          VGCX_VA_TEX3

#define GX_NONE             VGCX_NONE
#define GX_DIRECT           VGCX_DIRECT
#define GX_INDEX8           VGCX_INDEX8
#define GX_INDEX16          VGCX_INDEX16

#define GX_VTXFMT0          VGCX_VTXFMT0
#define GX_VTXFMT1          VGCX_VTXFMT1
#define GX_VTXFMT2          VGCX_VTXFMT2
#define GX_VTXFMT3          VGCX_VTXFMT3
#define GX_VTXFMT4          VGCX_VTXFMT4
#define GX_VTXFMT5          VGCX_VTXFMT5
#define GX_VTXFMT6          VGCX_VTXFMT6
#define GX_VTXFMT7          VGCX_VTXFMT7

#define GX_POS_XY           VGCX_POS_XY
#define GX_POS_XYZ          VGCX_POS_XYZ
#define GX_NRM_XYZ          VGCX_NRM_XYZ
#define GX_CLR_RGB          VGCX_CLR_RGB
#define GX_CLR_RGBA         VGCX_CLR_RGBA
#define GX_TEX_S            VGCX_TEX_S
#define GX_TEX_ST           VGCX_TEX_ST

#define GX_U8               VGCX_U8
#define GX_S8               VGCX_S8
#define GX_U16              VGCX_U16
#define GX_S16              VGCX_S16
#define GX_F32              VGCX_F32
#define GX_RGB565           VGCX_RGB565
#define GX_RGB8             VGCX_RGB8
#define GX_RGBX8            VGCX_RGBX8
#define GX_RGBA4            VGCX_RGBA4
#define GX_RGBA6            VGCX_RGBA6
#define GX_RGBA8            VGCX_RGBA8

#define GX_COLOR0           VGCX_COLOR0
#define GX_COLOR1           VGCX_COLOR1
#define GX_ALPHA0           VGCX_ALPHA0
#define GX_ALPHA1           VGCX_ALPHA1
#define GX_COLOR0A0         VGCX_COLOR0A0
#define GX_COLOR1A1         VGCX_COLOR1A1
#define GX_COLOR_NULL       VGCX_COLOR_NULL
#define GX_SRC_REG          VGCX_SRC_REG
#define GX_SRC_VTX          VGCX_SRC_VTX
#define GX_DF_NONE          VGCX_DF_NONE
#define GX_DF_SIGN          VGCX_DF_SIGN
#define GX_DF_CLAMP         VGCX_DF_CLAMP
#define GX_AF_SPEC          VGCX_AF_SPEC
#define GX_AF_SPOT          VGCX_AF_SPOT
#define GX_AF_NONE          VGCX_AF_NONE
#define GX_LIGHT0           VGCX_LIGHT0
#define GX_LIGHT1           VGCX_LIGHT1
#define GX_LIGHT2           VGCX_LIGHT2
#define GX_LIGHT3           VGCX_LIGHT3
#define GX_LIGHT4           VGCX_LIGHT4
#define GX_LIGHT5           VGCX_LIGHT5
#define GX_LIGHT6           VGCX_LIGHT6
#define GX_LIGHT7           VGCX_LIGHT7
#define GX_LIGHT_NULL       VGCX_LIGHT_NULL

#define GX_TEXCOORD0        VGCX_TEXCOORD0
#define GX_TEXCOORD1        VGCX_TEXCOORD1
#define GX_TEXCOORD2        VGCX_TEXCOORD2
#define GX_TEXCOORD3        VGCX_TEXCOORD3
#define GX_TEXCOORD_NULL    VGCX_TEXCOORD_NULL
#define GX_TEXMAP0          VGCX_TEXMAP0
#define GX_TEXMAP1          VGCX_TEXMAP1
#define GX_TEXMAP2          VGCX_TEXMAP2
#define GX_TEXMAP3          VGCX_TEXMAP3
#define GX_TEXMAP_NULL      VGCX_TEXMAP_NULL
#define GX_TEX_DISABLE      VGCX_TEX_DISABLE
#define GX_TG_MTX2x4        VGCX_TG_MTX2x4
#define GX_TG_MTX3x4        VGCX_TG_MTX3x4
#define GX_TG_POS           VGCX_TG_POS
#define GX_TG_NRM           VGCX_TG_NRM
#define GX_TG_TEX0          VGCX_TG_TEX0
#define GX_TG_TEX1          VGCX_TG_TEX1
#define GX_TG_TEX2          VGCX_TG_TEX2
#define GX_TG_TEX3          VGCX_TG_TEX3

#define GX_TEVSTAGE0        VGCX_TEVSTAGE0
#define GX_TEVSTAGE1        VGCX_TEVSTAGE1
#define GX_TEVSTAGE2        VGCX_TEVSTAGE2
#define GX_TEVSTAGE3        VGCX_TEVSTAGE3
#define GX_TEVSTAGE4        VGCX_TEVSTAGE4
#define GX_TEVSTAGE5        VGCX_TEVSTAGE5
#define GX_TEVSTAGE6        VGCX_TEVSTAGE6
#define GX_TEVSTAGE7        VGCX_TEVSTAGE7
#define GX_MODULATE         VGCX_MODULATE
#define GX_DECAL            VGCX_DECAL
#define GX_BLEND            VGCX_BLEND
#define GX_REPLACE          VGCX_REPLACE
#define GX_PASSCLR          VGCX_PASSCLR

#define GX_TF_I4            VGCX_TF_I4
#define GX_TF_I8            VGCX_TF_I8
#define GX_TF_IA4           VGCX_TF_IA4
#define GX_TF_IA8           VGCX_TF_IA8
#define GX_TF_RGB565        VGCX_TF_RGB565
#define GX_TF_RGB5A3        VGCX_TF_RGB5A3
#define GX_TF_RGBA8         VGCX_TF_RGBA8
#define GX_TF_C4            VGCX_TF_C4
#define GX_TF_C8            VGCX_TF_C8
#define GX_TF_C14X2         VGCX_TF_C14X2
#define GX_TF_CMPR          VGCX_TF_CMPR
#define GX_TF_Z8            VGCX_TF_Z8
#define GX_TF_Z16           VGCX_TF_Z16
#define GX_TF_Z24X8         VGCX_TF_Z24X8
#define GX_CLAMP            VGCX_CLAMP
#define GX_REPEAT           VGCX_REPEAT
#define GX_MIRROR           VGCX_MIRROR
#define GX_NEAR             VGCX_NEAR
#define GX_LINEAR           VGCX_LINEAR

#define GX_NEVER            VGCX_NEVER
#define GX_LESS             VGCX_LESS
#define GX_EQUAL            VGCX_EQUAL
#define GX_LEQUAL           VGCX_LEQUAL
#define GX_GREATER          VGCX_GREATER
#define GX_NEQUAL           VGCX_NEQUAL
#define GX_GEQUAL           VGCX_GEQUAL
#define GX_ALWAYS           VGCX_ALWAYS
#define GX_AOP_AND          VGCX_AOP_AND
#define GX_AOP_OR           VGCX_AOP_OR
#define GX_AOP_XOR          VGCX_AOP_XOR
#define GX_AOP_XNOR         VGCX_AOP_XNOR

#define GX_BM_NONE          VGCX_BM_NONE
#define GX_BM_BLEND         VGCX_BM_BLEND
#define GX_BM_LOGIC         VGCX_BM_LOGIC
#define GX_BM_SUBTRACT      VGCX_BM_SUBTRACT
#define GX_BL_ZERO          VGCX_BL_ZERO
#define GX_BL_ONE           VGCX_BL_ONE
#define GX_BL_SRCCLR        VGCX_BL_SRCCLR
#define GX_BL_INVSRCCLR     VGCX_BL_INVSRCCLR
#define GX_BL_SRCALPHA      VGCX_BL_SRCALPHA
#define GX_BL_INVSRCALPHA   VGCX_BL_INVSRCALPHA
#define GX_BL_DSTALPHA      VGCX_BL_DSTALPHA
#define GX_BL_INVDSTALPHA   VGCX_BL_INVDSTALPHA
#define GX_BL_DSTCLR        VGCX_BL_DSTCLR
#define GX_BL_INVDSTCLR     VGCX_BL_INVDSTCLR

#define GX_FOG_NONE         VGCX_FOG_NONE
#define GX_FOG_PERSP_LIN    VGCX_FOG_PERSP_LIN
#define GX_FOG_PERSP_EXP    VGCX_FOG_PERSP_EXP
#define GX_FOG_PERSP_EXP2   VGCX_FOG_PERSP_EXP2
#define GX_FOG_ORTHO_LIN    VGCX_FOG_ORTHO_LIN

/* Function mappings */
#define GXSetProjection          vgcx_set_projection
#define GXSetViewport            vgcx_set_viewport
#define GXSetScissor             vgcx_set_scissor
#define GXSetScissorBoxOffset    vgcx_set_scissor_box_offset
#define GXSetCopyClear           vgcx_set_copy_clear
#define GXLoadPosMtxImm          vgcx_load_pos_mtx_imm
#define GXLoadNrmMtxImm          vgcx_load_nrm_mtx_imm
#define GXSetCurrentMtx          vgcx_set_current_mtx
#define GXLoadTexMtxImm          vgcx_load_tex_mtx_imm
#define GXSetNumChans            vgcx_set_num_chans
#define GXSetChanCtrl            vgcx_set_chan_ctrl
#define GXSetChanAmbColor        vgcx_set_chan_amb_color
#define GXSetChanMatColor        vgcx_set_chan_mat_color
#define GXInitLightPos           vgcx_init_light_pos
#define GXInitLightDir           vgcx_init_light_dir
#define GXInitLightColor         vgcx_init_light_color
#define GXInitLightAttn          vgcx_init_light_attn
#define GXInitLightSpot          vgcx_init_light_spot
#define GXInitLightDistAttn      vgcx_init_light_dist_attn
#define GXLoadLightObjImm        vgcx_load_light_obj_imm
#define GXSetNumTexGens          vgcx_set_num_tex_gens
#define GXSetTexCoordGen2        vgcx_set_tex_coord_gen2
#define GXSetTexCoordGen(d,f,s,m) vgcx_set_tex_coord_gen2((d),(f),(s),(m),false,VGCX_PTIDENTITY)
#define GXSetNumTevStages        vgcx_set_num_tev_stages
#define GXSetTevOp               vgcx_set_tev_op
#define GXSetTevOrder            vgcx_set_tev_order
#define GXSetTevColorIn          vgcx_set_tev_color_in
#define GXSetTevColorOp          vgcx_set_tev_color_op
#define GXSetTevAlphaIn          vgcx_set_tev_alpha_in
#define GXSetTevAlphaOp          vgcx_set_tev_alpha_op
#define GXSetTevColor            vgcx_set_tev_color
#define GXSetTevColorS10         vgcx_set_tev_color_s10
#define GXSetTevKColor           vgcx_set_tev_kcolor
#define GXSetTevKColorSel        vgcx_set_tev_kcolor_sel
#define GXSetTevKAlphaSel        vgcx_set_tev_kalpha_sel
#define GXSetTevSwapMode         vgcx_set_tev_swap_mode
#define GXSetTevSwapModeTable    vgcx_set_tev_swap_mode_table
#define GXSetAlphaCompare        vgcx_set_alpha_compare
#define GXSetZMode               vgcx_set_z_mode
#define GXSetZCompLoc            vgcx_set_z_comp_loc
#define GXSetZTexture            vgcx_set_z_texture
#define GXSetBlendMode           vgcx_set_blend_mode
#define GXSetColorUpdate         vgcx_set_color_update
#define GXSetAlphaUpdate         vgcx_set_alpha_update
#define GXSetDstAlpha            vgcx_set_dst_alpha
#define GXSetCullMode            vgcx_set_cull_mode
#define GXSetFog                 vgcx_set_fog
#define GXSetLineWidth           vgcx_set_line_width
#define GXSetPointSize           vgcx_set_point_size
#define GXInitTexObj             vgcx_init_tex_obj
#define GXInitTexObjCI           vgcx_init_tex_obj_ci
#define GXInitTexObjLOD          vgcx_init_tex_obj_lod
#define GXInitTlutObj            vgcx_init_tlut_obj
#define GXLoadTlut               vgcx_load_tlut
#define GXLoadTexObj             vgcx_load_tex_obj
#define GXInvalidateTexAll       vgcx_invalidate_tex_all
#define GXSetTexCopySrc          vgcx_set_tex_copy_src
#define GXSetTexCopyDst          vgcx_set_tex_copy_dst
#define GXCopyTex                vgcx_copy_tex
#define GXClearVtxDesc           vgcx_clear_vtx_desc
#define GXSetVtxDesc             vgcx_set_vtx_desc
#define GXSetVtxAttrFmt          vgcx_set_vtx_attr_fmt
#define GXSetArray               vgcx_set_array
#define GXBegin                  vgcx_begin
#define GXEnd                    vgcx_end
#define GXMatrixIndex1u8         vgcx_matrix_index_1u8
#define GXPosition3f32           vgcx_position_3f32
#define GXPosition2f32           vgcx_position_2f32
#define GXPosition3s16           vgcx_position_3s16
#define GXPosition2s16           vgcx_position_2s16
#define GXPosition1x8            vgcx_position_1x8
#define GXPosition1x16           vgcx_position_1x16
#define GXNormal3f32             vgcx_normal_3f32
#define GXNormal3s16             vgcx_normal_3s16
#define GXNormal1x8              vgcx_normal_1x8
#define GXNormal1x16             vgcx_normal_1x16
#define GXColor4u8               vgcx_color_4u8
#define GXColor3u8               vgcx_color_3u8
#define GXColor1u32              vgcx_color_1u32
#define GXColor1u16              vgcx_color_1u16
#define GXColor1x8               vgcx_color_1x8
#define GXColor1x16              vgcx_color_1x16
#define GXTexCoord2f32           vgcx_texcoord_2f32
#define GXTexCoord2s16           vgcx_texcoord_2s16
#define GXTexCoord1x8            vgcx_texcoord_1x8
#define GXTexCoord1x16           vgcx_texcoord_1x16
#define GXCallDisplayList        vgcx_call_display_list

#endif /* VITAGCX_GX_COMPAT_H */
