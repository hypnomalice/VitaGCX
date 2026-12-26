/* SPDX-License-Identifier: MIT */
#ifndef VITAGX_TYPES_H
#define VITAGX_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Constants & Limits
 * ========================================================================= */

#define VGX_DEFAULT_EFB_WIDTH     640u
#define VGX_DEFAULT_EFB_HEIGHT    480u
#define VGX_MAX_POS_MTX           10u
#define VGX_MAX_TEX_MTX           10u
#define VGX_MAX_POST_TEX_MTX      20u
#define VGX_MAX_LIGHTS            8u
#define VGX_MAX_CHANS             2u
#define VGX_MAX_TEX_COORDS        8u
#define VGX_MAX_TEX_MAPS          8u
#define VGX_MAX_TEV_STAGES        16u
#define VGX_MAX_TEV_REGS          4u
#define VGX_MAX_TEV_KCOLORS       4u
#define VGX_MAX_TEV_SWAP_TABLES   4u
#define VGX_MAX_VTX_FMTS          8u
#define VGX_MAX_TLUTS             20u
#define VGX_MAX_VTX_ATTRS         26u

/* =========================================================================
 * Result Codes & Configuration Enums
 * ========================================================================= */

typedef enum {
    VGX_OK                  =  0,
    VGX_ERR_INVALID_ARG     = -1,
    VGX_ERR_ALREADY_INIT    = -2,
    VGX_ERR_NOT_INIT        = -3,
    VGX_ERR_OUT_OF_MEMORY   = -4,
    VGX_ERR_VGXM            = -5,
    VGX_ERR_SHADER          = -6,
    VGX_ERR_UNSUPPORTED     = -7,
    VGX_ERR_OVERFLOW        = -8
} VgxResult;

typedef enum {
    VGX_ASPECT_STRETCH       = 0, /* Map EFB (640x480) directly to full render target (16:9 native/widescreen) */
    VGX_ASPECT_4_3_PILLARBOX = 1, /* Preserve 4:3 inside 16:9 Vita screen with centered pillarbox */
    VGX_ASPECT_NATIVE_1TO1   = 2  /* Treat viewport/scissor coordinates as native target pixels */
} VgxAspectMode;

typedef enum {
    VGX_SHADER_TIER_AUTO     = 0, /* Automatically pick Fast (<=2 TEV) / Standard (<=4 TEV) / Full (<=8 TEV) */
    VGX_SHADER_TIER_FAST     = 1, /* Force Fast tier (max 2 TEV stages, 1 color chan, 2 texcoords) */
    VGX_SHADER_TIER_STANDARD = 2, /* Force Standard tier (max 4 TEV stages, 2 color chans, 4 texcoords) */
    VGX_SHADER_TIER_FULL     = 3  /* Force Full tier (max 8 TEV stages, full swap tables & bias/scale) */
} VgxShaderTier;

/* =========================================================================
 * Basic Color & Math Types
 * ========================================================================= */

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
} VgxColor;

typedef struct {
    int16_t r;
    int16_t g;
    int16_t b;
    int16_t a;
} VgxColorS10;

typedef struct {
    float x;
    float y;
    float z;
} VgxVec3;

typedef float VgxMtx34[3][4];
typedef float VgxMtx44[4][4];

/* =========================================================================
 * Projection, Matrix Indices, Primitives & Culling
 * ========================================================================= */

typedef enum {
    VGX_PERSPECTIVE  = 0,
    VGX_ORTHOGRAPHIC = 1
} VgxProjectionType;

typedef enum {
    VGX_PNMTX0 = 0,
    VGX_PNMTX1 = 3,
    VGX_PNMTX2 = 6,
    VGX_PNMTX3 = 9,
    VGX_PNMTX4 = 12,
    VGX_PNMTX5 = 15,
    VGX_PNMTX6 = 18,
    VGX_PNMTX7 = 21,
    VGX_PNMTX8 = 24,
    VGX_PNMTX9 = 27
} VgxPosNrmMtx;

typedef enum {
    VGX_TEXMTX0  = 30,
    VGX_TEXMTX1  = 33,
    VGX_TEXMTX2  = 36,
    VGX_TEXMTX3  = 39,
    VGX_TEXMTX4  = 42,
    VGX_TEXMTX5  = 45,
    VGX_TEXMTX6  = 48,
    VGX_TEXMTX7  = 51,
    VGX_TEXMTX8  = 54,
    VGX_TEXMTX9  = 57,
    VGX_IDENTITY = 60
} VgxTexMtx;

typedef enum {
    VGX_PTTEXMTX0  = 64,
    VGX_PTTEXMTX1  = 67,
    VGX_PTTEXMTX2  = 70,
    VGX_PTTEXMTX3  = 73,
    VGX_PTTEXMTX4  = 76,
    VGX_PTTEXMTX5  = 79,
    VGX_PTTEXMTX6  = 82,
    VGX_PTTEXMTX7  = 85,
    VGX_PTTEXMTX8  = 88,
    VGX_PTTEXMTX9  = 91,
    VGX_PTTEXMTX10 = 94,
    VGX_PTTEXMTX11 = 97,
    VGX_PTTEXMTX12 = 100,
    VGX_PTTEXMTX13 = 103,
    VGX_PTTEXMTX14 = 106,
    VGX_PTTEXMTX15 = 109,
    VGX_PTTEXMTX16 = 112,
    VGX_PTTEXMTX17 = 115,
    VGX_PTTEXMTX18 = 118,
    VGX_PTTEXMTX19 = 121,
    VGX_PTIDENTITY = 125
} VgxPTTexMtx;

typedef enum {
    VGX_MTX3x4 = 0,
    VGX_MTX2x4 = 1
} VgxTexMtxType;

typedef enum {
    VGX_QUADS         = 0x80,
    VGX_TRIANGLES     = 0x90,
    VGX_TRIANGLESTRIP = 0x98,
    VGX_TRIANGLEFAN   = 0xA0,
    VGX_LINES         = 0xA8,
    VGX_LINESTRIP     = 0xB0,
    VGX_POINTS        = 0xB8
} VgxPrimitive;

typedef enum {
    VGX_CULL_NONE  = 0,
    VGX_CULL_FRONT = 1,
    VGX_CULL_BACK  = 2,
    VGX_CULL_ALL   = 3
} VgxCullMode;

/* =========================================================================
 * Vertex Attributes, VCD & VAT
 * ========================================================================= */

typedef enum {
    VGX_VA_PNMTXIDX   = 0,
    VGX_VA_TEX0MTXIDX = 1,
    VGX_VA_TEX1MTXIDX = 2,
    VGX_VA_TEX2MTXIDX = 3,
    VGX_VA_TEX3MTXIDX = 4,
    VGX_VA_TEX4MTXIDX = 5,
    VGX_VA_TEX5MTXIDX = 6,
    VGX_VA_TEX6MTXIDX = 7,
    VGX_VA_TEX7MTXIDX = 8,
    VGX_VA_POS        = 9,
    VGX_VA_NRM        = 10,
    VGX_VA_CLR0       = 11,
    VGX_VA_CLR1       = 12,
    VGX_VA_TEX0       = 13,
    VGX_VA_TEX1       = 14,
    VGX_VA_TEX2       = 15,
    VGX_VA_TEX3       = 16,
    VGX_VA_TEX4       = 17,
    VGX_VA_TEX5       = 18,
    VGX_VA_TEX6       = 19,
    VGX_VA_TEX7       = 20,
    VGX_VA_POS_MTX_ARRAY = 21,
    VGX_VA_NRM_MTX_ARRAY = 22,
    VGX_VA_TEX_MTX_ARRAY = 23,
    VGX_VA_LIGHT_ARRAY   = 24,
    VGX_VA_NBT        = 25,
    VGX_VA_NULL       = 0xFF
} VgxAttr;

typedef enum {
    VGX_NONE    = 0,
    VGX_DIRECT  = 1,
    VGX_INDEX8  = 2,
    VGX_INDEX16 = 3
} VgxAttrType;

typedef enum {
    VGX_VTXFMT0 = 0,
    VGX_VTXFMT1 = 1,
    VGX_VTXFMT2 = 2,
    VGX_VTXFMT3 = 3,
    VGX_VTXFMT4 = 4,
    VGX_VTXFMT5 = 5,
    VGX_VTXFMT6 = 6,
    VGX_VTXFMT7 = 7
} VgxVtxFmt;

typedef enum {
    VGX_POS_XY   = 0,
    VGX_POS_XYZ  = 1,
    VGX_NRM_XYZ  = 0,
    VGX_NRM_NBT  = 1,
    VGX_NRM_NBT3 = 2,
    VGX_CLR_RGB  = 0,
    VGX_CLR_RGBA = 1,
    VGX_TEX_S    = 0,
    VGX_TEX_ST   = 1
} VgxCompCnt;

typedef enum {
    VGX_U8     = 0,
    VGX_S8     = 1,
    VGX_U16    = 2,
    VGX_S16    = 3,
    VGX_F32    = 4,
    VGX_RGB565 = 0,
    VGX_RGB8   = 1,
    VGX_RGBX8  = 2,
    VGX_RGBA4  = 3,
    VGX_RGBA6  = 4,
    VGX_RGBA8  = 5
} VgxCompType;

/* =========================================================================
 * Lighting & Color Channels
 * ========================================================================= */

typedef enum {
    VGX_COLOR0      = 0,
    VGX_COLOR1      = 1,
    VGX_ALPHA0      = 2,
    VGX_ALPHA1      = 3,
    VGX_COLOR0A0    = 4,
    VGX_COLOR1A1    = 5,
    VGX_COLOR_ZERO  = 6,
    VGX_ALPHA_BUMP  = 7,
    VGX_ALPHA_BUMPN = 8,
    VGX_COLOR_NULL  = 0xFF
} VgxChannelID;

typedef enum {
    VGX_SRC_REG = 0,
    VGX_SRC_VTX = 1
} VgxColorSrc;

typedef enum {
    VGX_DF_NONE  = 0,
    VGX_DF_SIGN  = 1,
    VGX_DF_CLAMP = 2
} VgxDiffuseFn;

typedef enum {
    VGX_AF_SPEC = 0,
    VGX_AF_SPOT = 1,
    VGX_AF_NONE = 2
} VgxAttnFn;

typedef enum {
    VGX_SP_OFF   = 0,
    VGX_SP_FLAT  = 1,
    VGX_SP_COS   = 2,
    VGX_SP_COS2  = 3,
    VGX_SP_SHARP = 4,
    VGX_SP_RING1 = 5,
    VGX_SP_RING2 = 6
} VgxSpotFn;

typedef enum {
    VGX_DA_OFF    = 0,
    VGX_DA_GENTLE = 1,
    VGX_DA_MEDIUM = 2,
    VGX_DA_STEEP  = 3
} VgxDistAttnFn;

typedef enum {
    VGX_LIGHT0    = 0x01,
    VGX_LIGHT1    = 0x02,
    VGX_LIGHT2    = 0x04,
    VGX_LIGHT3    = 0x08,
    VGX_LIGHT4    = 0x10,
    VGX_LIGHT5    = 0x20,
    VGX_LIGHT6    = 0x40,
    VGX_LIGHT7    = 0x80,
    VGX_LIGHT_NULL = 0x00
} VgxLightID;

typedef struct {
    VgxColor color;
    float    a0, a1, a2;    /* Angular attenuation coefficients */
    float    k0, k1, k2;    /* Distance attenuation coefficients */
    float    px, py, pz;    /* View-space position (or direction for specular) */
    float    dx, dy, dz;    /* View-space direction (or half-angle) */
    bool     specular;      /* True if initialized as specular light */
} VgxLightObj;

/* =========================================================================
 * TexCoord Generation
 * ========================================================================= */

typedef enum {
    VGX_TEXCOORD0    = 0,
    VGX_TEXCOORD1    = 1,
    VGX_TEXCOORD2    = 2,
    VGX_TEXCOORD3    = 3,
    VGX_TEXCOORD4    = 4,
    VGX_TEXCOORD5    = 5,
    VGX_TEXCOORD6    = 6,
    VGX_TEXCOORD7    = 7,
    VGX_TEXCOORD_NULL = 0xFF
} VgxTexCoordID;

typedef enum {
    VGX_TG_MTX3x4 = 0,
    VGX_TG_MTX2x4 = 1,
    VGX_TG_BUMP0  = 2,
    VGX_TG_BUMP1  = 3,
    VGX_TG_BUMP2  = 4,
    VGX_TG_BUMP3  = 5,
    VGX_TG_BUMP4  = 6,
    VGX_TG_BUMP5  = 7,
    VGX_TG_BUMP6  = 8,
    VGX_TG_BUMP7  = 9,
    VGX_TG_SRTG   = 10
} VgxTexGenType;

typedef enum {
    VGX_TG_POS       = 0,
    VGX_TG_NRM       = 1,
    VGX_TG_BINRM     = 2,
    VGX_TG_TANGENT   = 3,
    VGX_TG_TEX0      = 4,
    VGX_TG_TEX1      = 5,
    VGX_TG_TEX2      = 6,
    VGX_TG_TEX3      = 7,
    VGX_TG_TEX4      = 8,
    VGX_TG_TEX5      = 9,
    VGX_TG_TEX6      = 10,
    VGX_TG_TEX7      = 11,
    VGX_TG_TEXCOORD0 = 12,
    VGX_TG_TEXCOORD1 = 13,
    VGX_TG_TEXCOORD2 = 14,
    VGX_TG_TEXCOORD3 = 15,
    VGX_TG_TEXCOORD4 = 16,
    VGX_TG_TEXCOORD5 = 17,
    VGX_TG_TEXCOORD6 = 18,
    VGX_TG_COLOR0    = 19,
    VGX_TG_COLOR1    = 20
} VgxTexGenSrc;

/* =========================================================================
 * TEV (Texture Environment) Combiner
 * ========================================================================= */

typedef enum {
    VGX_TEVSTAGE0  = 0,
    VGX_TEVSTAGE1  = 1,
    VGX_TEVSTAGE2  = 2,
    VGX_TEVSTAGE3  = 3,
    VGX_TEVSTAGE4  = 4,
    VGX_TEVSTAGE5  = 5,
    VGX_TEVSTAGE6  = 6,
    VGX_TEVSTAGE7  = 7,
    VGX_TEVSTAGE8  = 8,
    VGX_TEVSTAGE9  = 9,
    VGX_TEVSTAGE10 = 10,
    VGX_TEVSTAGE11 = 11,
    VGX_TEVSTAGE12 = 12,
    VGX_TEVSTAGE13 = 13,
    VGX_TEVSTAGE14 = 14,
    VGX_TEVSTAGE15 = 15
} VgxTevStageID;

typedef enum {
    VGX_MODULATE = 0,
    VGX_DECAL    = 1,
    VGX_BLEND    = 2,
    VGX_REPLACE  = 3,
    VGX_PASSCLR  = 4
} VgxTevMode;

typedef enum {
    VGX_CC_CPREV = 0,
    VGX_CC_APREV = 1,
    VGX_CC_C0    = 2,
    VGX_CC_A0    = 3,
    VGX_CC_C1    = 4,
    VGX_CC_A1    = 5,
    VGX_CC_C2    = 6,
    VGX_CC_A2    = 7,
    VGX_CC_TEXC  = 8,
    VGX_CC_TEXA  = 9,
    VGX_CC_RASC  = 10,
    VGX_CC_RASA  = 11,
    VGX_CC_ONE   = 12,
    VGX_CC_HALF  = 13,
    VGX_CC_KONST = 14,
    VGX_CC_ZERO  = 15
} VgxTevColorArg;

typedef enum {
    VGX_CA_APREV = 0,
    VGX_CA_A0    = 1,
    VGX_CA_A1    = 2,
    VGX_CA_A2    = 3,
    VGX_CA_TEXA  = 4,
    VGX_CA_RASA  = 5,
    VGX_CA_KONST = 6,
    VGX_CA_ZERO  = 7
} VgxTevAlphaArg;

typedef enum {
    VGX_TEV_ADD           = 0,
    VGX_TEV_SUB           = 1,
    VGX_TEV_COMP_R8_GT    = 8,
    VGX_TEV_COMP_R8_EQ    = 9,
    VGX_TEV_COMP_GR16_GT  = 10,
    VGX_TEV_COMP_GR16_EQ  = 11,
    VGX_TEV_COMP_BGR24_GT = 12,
    VGX_TEV_COMP_BGR24_EQ = 13,
    VGX_TEV_COMP_RGB8_GT  = 14,
    VGX_TEV_COMP_RGB8_EQ  = 15,
    VGX_TEV_COMP_A8_GT    = 14,
    VGX_TEV_COMP_A8_EQ    = 15
} VgxTevOp;

typedef enum {
    VGX_TB_ZERO    = 0,
    VGX_TB_ADDHALF = 1,
    VGX_TB_SUBHALF = 2
} VgxTevBias;

typedef enum {
    VGX_CS_SCALE_1  = 0,
    VGX_CS_SCALE_2  = 1,
    VGX_CS_SCALE_4  = 2,
    VGX_CS_DIVIDE_2 = 3
} VgxTevScale;

typedef enum {
    VGX_TEVPREV = 0,
    VGX_TEVREG0 = 1,
    VGX_TEVREG1 = 2,
    VGX_TEVREG2 = 3
} VgxTevRegID;

typedef enum {
    VGX_KCOLOR0 = 0,
    VGX_KCOLOR1 = 1,
    VGX_KCOLOR2 = 2,
    VGX_KCOLOR3 = 3
} VgxTevKColorID;

typedef enum {
    VGX_TEV_KCSEL_1    = 0x00,
    VGX_TEV_KCSEL_7_8  = 0x01,
    VGX_TEV_KCSEL_3_4  = 0x02,
    VGX_TEV_KCSEL_5_8  = 0x03,
    VGX_TEV_KCSEL_1_2  = 0x04,
    VGX_TEV_KCSEL_3_8  = 0x05,
    VGX_TEV_KCSEL_1_4  = 0x06,
    VGX_TEV_KCSEL_1_8  = 0x07,
    VGX_TEV_KCSEL_K0   = 0x0C,
    VGX_TEV_KCSEL_K1   = 0x0D,
    VGX_TEV_KCSEL_K2   = 0x0E,
    VGX_TEV_KCSEL_K3   = 0x0F,
    VGX_TEV_KCSEL_K0_R = 0x10,
    VGX_TEV_KCSEL_K1_R = 0x11,
    VGX_TEV_KCSEL_K2_R = 0x12,
    VGX_TEV_KCSEL_K3_R = 0x13,
    VGX_TEV_KCSEL_K0_G = 0x14,
    VGX_TEV_KCSEL_K1_G = 0x15,
    VGX_TEV_KCSEL_K2_G = 0x16,
    VGX_TEV_KCSEL_K3_G = 0x17,
    VGX_TEV_KCSEL_K0_B = 0x18,
    VGX_TEV_KCSEL_K1_B = 0x19,
    VGX_TEV_KCSEL_K2_B = 0x1A,
    VGX_TEV_KCSEL_K3_B = 0x1B,
    VGX_TEV_KCSEL_K0_A = 0x1C,
    VGX_TEV_KCSEL_K1_A = 0x1D,
    VGX_TEV_KCSEL_K2_A = 0x1E,
    VGX_TEV_KCSEL_K3_A = 0x1F
} VgxTevKColorSel;

typedef enum {
    VGX_TEV_KASEL_1    = 0x00,
    VGX_TEV_KASEL_7_8  = 0x01,
    VGX_TEV_KASEL_3_4  = 0x02,
    VGX_TEV_KASEL_5_8  = 0x03,
    VGX_TEV_KASEL_1_2  = 0x04,
    VGX_TEV_KASEL_3_8  = 0x05,
    VGX_TEV_KASEL_1_4  = 0x06,
    VGX_TEV_KASEL_1_8  = 0x07,
    VGX_TEV_KASEL_K0_R = 0x10,
    VGX_TEV_KASEL_K1_R = 0x11,
    VGX_TEV_KASEL_K2_R = 0x12,
    VGX_TEV_KASEL_K3_R = 0x13,
    VGX_TEV_KASEL_K0_G = 0x14,
    VGX_TEV_KASEL_K1_G = 0x15,
    VGX_TEV_KASEL_K2_G = 0x16,
    VGX_TEV_KASEL_K3_G = 0x17,
    VGX_TEV_KASEL_K0_B = 0x18,
    VGX_TEV_KASEL_K1_B = 0x19,
    VGX_TEV_KASEL_K2_B = 0x1A,
    VGX_TEV_KASEL_K3_B = 0x1B,
    VGX_TEV_KASEL_K0_A = 0x1C,
    VGX_TEV_KASEL_K1_A = 0x1D,
    VGX_TEV_KASEL_K2_A = 0x1E,
    VGX_TEV_KASEL_K3_A = 0x1F
} VgxTevKAlphaSel;

typedef enum {
    VGX_TEV_SWAP0 = 0,
    VGX_TEV_SWAP1 = 1,
    VGX_TEV_SWAP2 = 2,
    VGX_TEV_SWAP3 = 3
} VgxTevSwapSel;

typedef enum {
    VGX_CH_RED   = 0,
    VGX_CH_GREEN = 1,
    VGX_CH_BLUE  = 2,
    VGX_CH_ALPHA = 3
} VgxTevColorChan;

/* =========================================================================
 * Textures, TLUTs, Z-Textures & Samplers
 * ========================================================================= */

typedef enum {
    VGX_TEXMAP0      = 0,
    VGX_TEXMAP1      = 1,
    VGX_TEXMAP2      = 2,
    VGX_TEXMAP3      = 3,
    VGX_TEXMAP4      = 4,
    VGX_TEXMAP5      = 5,
    VGX_TEXMAP6      = 6,
    VGX_TEXMAP7      = 7,
    VGX_TEXMAP_NULL  = 0xFF,
    VGX_TEX_DISABLE  = 0x100
} VgxTexMapID;

typedef enum {
    VGX_TF_I4     = 0x0,
    VGX_TF_I8     = 0x1,
    VGX_TF_IA4    = 0x2,
    VGX_TF_IA8    = 0x3,
    VGX_TF_RGB565 = 0x4,
    VGX_TF_RGB5A3 = 0x5,
    VGX_TF_RGBA8  = 0x6,
    VGX_TF_C4     = 0x8,
    VGX_TF_C8     = 0x9,
    VGX_TF_C14X2  = 0xA,
    VGX_TF_CMPR   = 0xE,
    /* Z-texture formats (for GXSetZTexture / EFB depth copies) */
    VGX_TF_Z8     = 0x11,
    VGX_TF_Z16    = 0x13,
    VGX_TF_Z24X8  = 0x16,
    /* Copy-only intensity/channel formats */
    VGX_CTF_R4    = 0x20,
    VGX_CTF_RA4   = 0x22,
    VGX_CTF_RA8   = 0x23,
    VGX_CTF_R8    = 0x27,
    VGX_CTF_G8    = 0x28,
    VGX_CTF_B8    = 0x29,
    VGX_CTF_RG8   = 0x2A,
    VGX_CTF_GB8   = 0x2B,
    VGX_CTF_Z4    = 0x30,
    VGX_CTF_Z8M   = 0x39,
    VGX_CTF_Z8L   = 0x3A,
    VGX_CTF_Z16L  = 0x3C
} VgxTexFmt;

typedef enum {
    VGX_ZT_DISABLE = 0,
    VGX_ZT_ADD     = 1,
    VGX_ZT_REPLACE = 2
} VgxZTexOp;

typedef enum {
    VGX_TLUT_IA8    = 0,
    VGX_TLUT_RGB565 = 1,
    VGX_TLUT_RGB5A3 = 2
} VgxTlutFmt;

typedef enum {
    VGX_CLAMP  = 0,
    VGX_REPEAT = 1,
    VGX_MIRROR = 2
} VgxTexWrapMode;

typedef enum {
    VGX_NEAR         = 0,
    VGX_LINEAR       = 1,
    VGX_NEAR_MIP_NEAR = 2,
    VGX_LIN_MIP_NEAR = 3,
    VGX_NEAR_MIP_LIN = 4,
    VGX_LIN_MIP_LIN  = 5
} VgxTexFilter;

typedef enum {
    VGX_ANISO_1 = 0,
    VGX_ANISO_2 = 1,
    VGX_ANISO_4 = 2
} VgxAnisotropy;

typedef struct {
    const void    *data;
    uint16_t       width;
    uint16_t       height;
    VgxTexFmt      format;
    VgxTexWrapMode wrap_s;
    VgxTexWrapMode wrap_t;
    VgxTexFilter   min_filt;
    VgxTexFilter   mag_filt;
    float          min_lod;
    float          max_lod;
    float          lod_bias;
    bool           mipmap;
    bool           bias_clamp;
    bool           edge_lod;
    VgxAnisotropy  max_aniso;
    uint32_t       tlut_name;
    uint32_t       external_id; /* Non-zero when pointing to a registered EFB/external VgxmTexture */
} VgxTexObj;

typedef struct {
    const void *data;
    VgxTlutFmt  format;
    uint16_t    num_entries;
} VgxTlutObj;

/* =========================================================================
 * Alpha Compare, Depth, Blend & Fog
 * ========================================================================= */

typedef enum {
    VGX_NEVER   = 0,
    VGX_LESS    = 1,
    VGX_EQUAL   = 2,
    VGX_LEQUAL  = 3,
    VGX_GREATER = 4,
    VGX_NEQUAL  = 5,
    VGX_GEQUAL  = 6,
    VGX_ALWAYS  = 7
} VgxCompare;

typedef enum {
    VGX_AOP_AND  = 0,
    VGX_AOP_OR   = 1,
    VGX_AOP_XOR  = 2,
    VGX_AOP_XNOR = 3
} VgxAlphaOp;

typedef enum {
    VGX_BM_NONE     = 0,
    VGX_BM_BLEND    = 1,
    VGX_BM_LOGIC    = 2,
    VGX_BM_SUBTRACT = 3
} VgxBlendMode;

typedef enum {
    VGX_BL_ZERO        = 0,
    VGX_BL_ONE         = 1,
    VGX_BL_SRCCLR      = 2,
    VGX_BL_INVSRCCLR   = 3,
    VGX_BL_SRCALPHA    = 4,
    VGX_BL_INVSRCALPHA = 5,
    VGX_BL_DSTALPHA    = 6,
    VGX_BL_INVDSTALPHA = 7,
    VGX_BL_DSTCLR      = 2, /* Same HW enum value as SRCCLR when used as src factor */
    VGX_BL_INVDSTCLR   = 3  /* Same HW enum value as INVSRCCLR when used as src factor */
} VgxBlendFactor;

typedef enum {
    VGX_LO_CLEAR   = 0,
    VGX_LO_AND     = 1,
    VGX_LO_REVAND  = 2,
    VGX_LO_COPY    = 3,
    VGX_LO_INVAND  = 4,
    VGX_LO_NOOP    = 5,
    VGX_LO_XOR     = 6,
    VGX_LO_OR      = 7,
    VGX_LO_NOR     = 8,
    VGX_LO_EQUIV   = 9,
    VGX_LO_INV     = 10,
    VGX_LO_REVOR   = 11,
    VGX_LO_INVCOPY = 12,
    VGX_LO_INVOR   = 13,
    VGX_LO_NAND    = 14,
    VGX_LO_SET     = 15
} VgxLogicOp;

typedef enum {
    VGX_FOG_NONE          = 0,
    VGX_FOG_PERSP_LIN     = 2,
    VGX_FOG_PERSP_EXP     = 4,
    VGX_FOG_PERSP_EXP2    = 5,
    VGX_FOG_PERSP_REVEXP  = 6,
    VGX_FOG_PERSP_REVEXP2 = 7,
    VGX_FOG_ORTHO_LIN     = 10,
    VGX_FOG_ORTHO_EXP     = 12,
    VGX_FOG_ORTHO_EXP2    = 13,
    VGX_FOG_ORTHO_REVEXP  = 14,
    VGX_FOG_ORTHO_REVEXP2 = 15
} VgxFogType;

/* =========================================================================
 * Init Descriptor & Per-Frame Telemetry
 * ========================================================================= */

typedef struct {
    uint32_t      efb_width;              /* Virtual EFB width (default: 640) */
    uint32_t      efb_height;             /* Virtual EFB height (default: 480) */
    VgxAspectMode aspect_mode;            /* Default: VGX_ASPECT_STRETCH (fills Vita 16:9 / scaled target) */
    VgxShaderTier shader_tier;            /* Default: VGX_SHADER_TIER_AUTO */
    uint32_t      tex_cache_capacity;     /* Max cached VgxmTexture entries (default: 256) */
    uint32_t      dl_cache_capacity;      /* Max memoized display lists (default: 256) */
    uint32_t      pipeline_cache_capacity;/* Max cached VgxmPipeline entries (default: 128) */
    uint32_t      imm_vertex_capacity;    /* Max vertices per immediate vgx_begin/vgx_end (default: 8192) */
    bool          direct_cmpr_dxt1;       /* Transcode GC CMPR directly to SGX DXT1 (default: true) */
    bool          swizzle_textures;       /* Morton-swizzle uploaded textures on SGX543 (default: true) */
    bool          enable_dl_memo;         /* Memoize static display list geometry (default: true) */
} VgxDesc;

typedef struct {
    uint32_t draws_total;
    uint32_t draws_fast_tier;
    uint32_t draws_std_tier;
    uint32_t draws_full_tier;
    uint32_t draws_specialized;
    uint32_t draws_culled_cpu;
    uint32_t vertices_submitted;
    uint32_t triangles_submitted;
    uint32_t tex_cache_hits;
    uint32_t tex_cache_misses;
    uint32_t tex_cache_resident;
    uint32_t dl_cache_hits;
    uint32_t dl_cache_misses;
    uint32_t pipeline_cache_size;
    uint32_t spec_shader_hits;
    uint32_t spec_shader_misses;
    uint32_t spec_shaders_resident;
    uint32_t efb_copies;
} VgxStats;

#ifdef __cplusplus
}
#endif

#endif /* VITAGX_TYPES_H */
