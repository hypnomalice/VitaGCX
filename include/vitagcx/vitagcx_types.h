/* SPDX-License-Identifier: MIT */
#ifndef VITAGCX_TYPES_H
#define VITAGCX_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Constants & Limits
 * ========================================================================= */

#define VGCX_DEFAULT_EFB_WIDTH     640u
#define VGCX_DEFAULT_EFB_HEIGHT    480u
#define VGCX_MAX_POS_MTX           10u
#define VGCX_MAX_TEX_MTX           10u
#define VGCX_MAX_POST_TEX_MTX      20u
#define VGCX_MAX_LIGHTS            8u
#define VGCX_MAX_CHANS             2u
#define VGCX_MAX_TEX_COORDS        8u
#define VGCX_MAX_TEX_MAPS          8u
#define VGCX_MAX_TEV_STAGES        16u
#define VGCX_MAX_TEV_REGS          4u
#define VGCX_MAX_TEV_KCOLORS       4u
#define VGCX_MAX_TEV_SWAP_TABLES   4u
#define VGCX_MAX_VTX_FMTS          8u
#define VGCX_MAX_TLUTS             20u
#define VGCX_MAX_VTX_ATTRS         26u

/* =========================================================================
 * Result Codes & Configuration Enums
 * ========================================================================= */

typedef enum {
    VGCX_OK                  =  0,
    VGCX_ERR_INVALID_ARG     = -1,
    VGCX_ERR_ALREADY_INIT    = -2,
    VGCX_ERR_NOT_INIT        = -3,
    VGCX_ERR_OUT_OF_MEMORY   = -4,
    VGCX_ERR_VGXM            = -5,
    VGCX_ERR_SHADER          = -6,
    VGCX_ERR_UNSUPPORTED     = -7,
    VGCX_ERR_OVERFLOW        = -8
} VgcxResult;

typedef enum {
    VGCX_ASPECT_STRETCH       = 0, /* Map EFB (640x480) directly to full render target (16:9 native/widescreen) */
    VGCX_ASPECT_4_3_PILLARBOX = 1, /* Preserve 4:3 inside 16:9 Vita screen with centered pillarbox */
    VGCX_ASPECT_NATIVE_1TO1   = 2  /* Treat viewport/scissor coordinates as native target pixels */
} VgcxAspectMode;

typedef enum {
    VGCX_SHADER_TIER_AUTO     = 0, /* Automatically pick Fast (<=2 TEV) / Standard (<=4 TEV) / Full (<=8 TEV) */
    VGCX_SHADER_TIER_FAST     = 1, /* Force Fast tier (max 2 TEV stages, 1 color chan, 2 texcoords) */
    VGCX_SHADER_TIER_STANDARD = 2, /* Force Standard tier (max 4 TEV stages, 2 color chans, 4 texcoords) */
    VGCX_SHADER_TIER_FULL     = 3  /* Force Full tier (max 8 TEV stages, full swap tables & bias/scale) */
} VgcxShaderTier;

/* =========================================================================
 * Basic Color & Math Types
 * ========================================================================= */

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
} VgcxColor;

typedef struct {
    int16_t r;
    int16_t g;
    int16_t b;
    int16_t a;
} VgcxColorS10;

typedef struct {
    float x;
    float y;
    float z;
} VgcxVec3;

typedef float VgxMtx34[3][4];
typedef float VgxMtx44[4][4];

/* =========================================================================
 * Projection, Matrix Indices, Primitives & Culling
 * ========================================================================= */

typedef enum {
    VGCX_PERSPECTIVE  = 0,
    VGCX_ORTHOGRAPHIC = 1
} VgcxProjectionType;

typedef enum {
    VGCX_PNMTX0 = 0,
    VGCX_PNMTX1 = 3,
    VGCX_PNMTX2 = 6,
    VGCX_PNMTX3 = 9,
    VGCX_PNMTX4 = 12,
    VGCX_PNMTX5 = 15,
    VGCX_PNMTX6 = 18,
    VGCX_PNMTX7 = 21,
    VGCX_PNMTX8 = 24,
    VGCX_PNMTX9 = 27
} VgcxPosNrmMtx;

typedef enum {
    VGCX_TEXMTX0  = 30,
    VGCX_TEXMTX1  = 33,
    VGCX_TEXMTX2  = 36,
    VGCX_TEXMTX3  = 39,
    VGCX_TEXMTX4  = 42,
    VGCX_TEXMTX5  = 45,
    VGCX_TEXMTX6  = 48,
    VGCX_TEXMTX7  = 51,
    VGCX_TEXMTX8  = 54,
    VGCX_TEXMTX9  = 57,
    VGCX_IDENTITY = 60
} VgcxTexMtx;

typedef enum {
    VGCX_PTTEXMTX0  = 64,
    VGCX_PTTEXMTX1  = 67,
    VGCX_PTTEXMTX2  = 70,
    VGCX_PTTEXMTX3  = 73,
    VGCX_PTTEXMTX4  = 76,
    VGCX_PTTEXMTX5  = 79,
    VGCX_PTTEXMTX6  = 82,
    VGCX_PTTEXMTX7  = 85,
    VGCX_PTTEXMTX8  = 88,
    VGCX_PTTEXMTX9  = 91,
    VGCX_PTTEXMTX10 = 94,
    VGCX_PTTEXMTX11 = 97,
    VGCX_PTTEXMTX12 = 100,
    VGCX_PTTEXMTX13 = 103,
    VGCX_PTTEXMTX14 = 106,
    VGCX_PTTEXMTX15 = 109,
    VGCX_PTTEXMTX16 = 112,
    VGCX_PTTEXMTX17 = 115,
    VGCX_PTTEXMTX18 = 118,
    VGCX_PTTEXMTX19 = 121,
    VGCX_PTIDENTITY = 125
} VgcxPTTexMtx;

typedef enum {
    VGCX_MTX3x4 = 0,
    VGCX_MTX2x4 = 1
} VgcxTexMtxType;

typedef enum {
    VGCX_QUADS         = 0x80,
    VGCX_TRIANGLES     = 0x90,
    VGCX_TRIANGLESTRIP = 0x98,
    VGCX_TRIANGLEFAN   = 0xA0,
    VGCX_LINES         = 0xA8,
    VGCX_LINESTRIP     = 0xB0,
    VGCX_POINTS        = 0xB8
} VgcxPrimitive;

typedef enum {
    VGCX_CULL_NONE  = 0,
    VGCX_CULL_FRONT = 1,
    VGCX_CULL_BACK  = 2,
    VGCX_CULL_ALL   = 3
} VgcxCullMode;

/* =========================================================================
 * Vertex Attributes, VCD & VAT
 * ========================================================================= */

typedef enum {
    VGCX_VA_PNMTXIDX   = 0,
    VGCX_VA_TEX0MTXIDX = 1,
    VGCX_VA_TEX1MTXIDX = 2,
    VGCX_VA_TEX2MTXIDX = 3,
    VGCX_VA_TEX3MTXIDX = 4,
    VGCX_VA_TEX4MTXIDX = 5,
    VGCX_VA_TEX5MTXIDX = 6,
    VGCX_VA_TEX6MTXIDX = 7,
    VGCX_VA_TEX7MTXIDX = 8,
    VGCX_VA_POS        = 9,
    VGCX_VA_NRM        = 10,
    VGCX_VA_CLR0       = 11,
    VGCX_VA_CLR1       = 12,
    VGCX_VA_TEX0       = 13,
    VGCX_VA_TEX1       = 14,
    VGCX_VA_TEX2       = 15,
    VGCX_VA_TEX3       = 16,
    VGCX_VA_TEX4       = 17,
    VGCX_VA_TEX5       = 18,
    VGCX_VA_TEX6       = 19,
    VGCX_VA_TEX7       = 20,
    VGCX_VA_POS_MTX_ARRAY = 21,
    VGCX_VA_NRM_MTX_ARRAY = 22,
    VGCX_VA_TEX_MTX_ARRAY = 23,
    VGCX_VA_LIGHT_ARRAY   = 24,
    VGCX_VA_NBT        = 25,
    VGCX_VA_NULL       = 0xFF
} VgcxAttr;

typedef enum {
    VGCX_NONE    = 0,
    VGCX_DIRECT  = 1,
    VGCX_INDEX8  = 2,
    VGCX_INDEX16 = 3
} VgcxAttrType;

typedef enum {
    VGCX_VTXFMT0 = 0,
    VGCX_VTXFMT1 = 1,
    VGCX_VTXFMT2 = 2,
    VGCX_VTXFMT3 = 3,
    VGCX_VTXFMT4 = 4,
    VGCX_VTXFMT5 = 5,
    VGCX_VTXFMT6 = 6,
    VGCX_VTXFMT7 = 7
} VgcxVtxFmt;

typedef enum {
    VGCX_POS_XY   = 0,
    VGCX_POS_XYZ  = 1,
    VGCX_NRM_XYZ  = 0,
    VGCX_NRM_NBT  = 1,
    VGCX_NRM_NBT3 = 2,
    VGCX_CLR_RGB  = 0,
    VGCX_CLR_RGBA = 1,
    VGCX_TEX_S    = 0,
    VGCX_TEX_ST   = 1
} VgcxCompCnt;

typedef enum {
    VGCX_U8     = 0,
    VGCX_S8     = 1,
    VGCX_U16    = 2,
    VGCX_S16    = 3,
    VGCX_F32    = 4,
    VGCX_RGB565 = 0,
    VGCX_RGB8   = 1,
    VGCX_RGBX8  = 2,
    VGCX_RGBA4  = 3,
    VGCX_RGBA6  = 4,
    VGCX_RGBA8  = 5
} VgcxCompType;

/* =========================================================================
 * Lighting & Color Channels
 * ========================================================================= */

typedef enum {
    VGCX_COLOR0      = 0,
    VGCX_COLOR1      = 1,
    VGCX_ALPHA0      = 2,
    VGCX_ALPHA1      = 3,
    VGCX_COLOR0A0    = 4,
    VGCX_COLOR1A1    = 5,
    VGCX_COLOR_ZERO  = 6,
    VGCX_ALPHA_BUMP  = 7,
    VGCX_ALPHA_BUMPN = 8,
    VGCX_COLOR_NULL  = 0xFF
} VgcxChannelID;

typedef enum {
    VGCX_SRC_REG = 0,
    VGCX_SRC_VTX = 1
} VgcxColorSrc;

typedef enum {
    VGCX_DF_NONE  = 0,
    VGCX_DF_SIGN  = 1,
    VGCX_DF_CLAMP = 2
} VgcxDiffuseFn;

typedef enum {
    VGCX_AF_SPEC = 0,
    VGCX_AF_SPOT = 1,
    VGCX_AF_NONE = 2
} VgcxAttnFn;

typedef enum {
    VGCX_SP_OFF   = 0,
    VGCX_SP_FLAT  = 1,
    VGCX_SP_COS   = 2,
    VGCX_SP_COS2  = 3,
    VGCX_SP_SHARP = 4,
    VGCX_SP_RING1 = 5,
    VGCX_SP_RING2 = 6
} VgcxSpotFn;

typedef enum {
    VGCX_DA_OFF    = 0,
    VGCX_DA_GENTLE = 1,
    VGCX_DA_MEDIUM = 2,
    VGCX_DA_STEEP  = 3
} VgcxDistAttnFn;

typedef enum {
    VGCX_LIGHT0    = 0x01,
    VGCX_LIGHT1    = 0x02,
    VGCX_LIGHT2    = 0x04,
    VGCX_LIGHT3    = 0x08,
    VGCX_LIGHT4    = 0x10,
    VGCX_LIGHT5    = 0x20,
    VGCX_LIGHT6    = 0x40,
    VGCX_LIGHT7    = 0x80,
    VGCX_LIGHT_NULL = 0x00
} VgcxLightID;

typedef struct {
    VgcxColor color;
    float    a0, a1, a2;    /* Angular attenuation coefficients */
    float    k0, k1, k2;    /* Distance attenuation coefficients */
    float    px, py, pz;    /* View-space position (or direction for specular) */
    float    dx, dy, dz;    /* View-space direction (or half-angle) */
    bool     specular;      /* True if initialized as specular light */
} VgcxLightObj;

/* =========================================================================
 * TexCoord Generation
 * ========================================================================= */

typedef enum {
    VGCX_TEXCOORD0    = 0,
    VGCX_TEXCOORD1    = 1,
    VGCX_TEXCOORD2    = 2,
    VGCX_TEXCOORD3    = 3,
    VGCX_TEXCOORD4    = 4,
    VGCX_TEXCOORD5    = 5,
    VGCX_TEXCOORD6    = 6,
    VGCX_TEXCOORD7    = 7,
    VGCX_TEXCOORD_NULL = 0xFF
} VgcxTexCoordID;

typedef enum {
    VGCX_TG_MTX3x4 = 0,
    VGCX_TG_MTX2x4 = 1,
    VGCX_TG_BUMP0  = 2,
    VGCX_TG_BUMP1  = 3,
    VGCX_TG_BUMP2  = 4,
    VGCX_TG_BUMP3  = 5,
    VGCX_TG_BUMP4  = 6,
    VGCX_TG_BUMP5  = 7,
    VGCX_TG_BUMP6  = 8,
    VGCX_TG_BUMP7  = 9,
    VGCX_TG_SRTG   = 10
} VgcxTexGenType;

typedef enum {
    VGCX_TG_POS       = 0,
    VGCX_TG_NRM       = 1,
    VGCX_TG_BINRM     = 2,
    VGCX_TG_TANGENT   = 3,
    VGCX_TG_TEX0      = 4,
    VGCX_TG_TEX1      = 5,
    VGCX_TG_TEX2      = 6,
    VGCX_TG_TEX3      = 7,
    VGCX_TG_TEX4      = 8,
    VGCX_TG_TEX5      = 9,
    VGCX_TG_TEX6      = 10,
    VGCX_TG_TEX7      = 11,
    VGCX_TG_TEXCOORD0 = 12,
    VGCX_TG_TEXCOORD1 = 13,
    VGCX_TG_TEXCOORD2 = 14,
    VGCX_TG_TEXCOORD3 = 15,
    VGCX_TG_TEXCOORD4 = 16,
    VGCX_TG_TEXCOORD5 = 17,
    VGCX_TG_TEXCOORD6 = 18,
    VGCX_TG_COLOR0    = 19,
    VGCX_TG_COLOR1    = 20
} VgcxTexGenSrc;

/* =========================================================================
 * TEV (Texture Environment) Combiner
 * ========================================================================= */

typedef enum {
    VGCX_TEVSTAGE0  = 0,
    VGCX_TEVSTAGE1  = 1,
    VGCX_TEVSTAGE2  = 2,
    VGCX_TEVSTAGE3  = 3,
    VGCX_TEVSTAGE4  = 4,
    VGCX_TEVSTAGE5  = 5,
    VGCX_TEVSTAGE6  = 6,
    VGCX_TEVSTAGE7  = 7,
    VGCX_TEVSTAGE8  = 8,
    VGCX_TEVSTAGE9  = 9,
    VGCX_TEVSTAGE10 = 10,
    VGCX_TEVSTAGE11 = 11,
    VGCX_TEVSTAGE12 = 12,
    VGCX_TEVSTAGE13 = 13,
    VGCX_TEVSTAGE14 = 14,
    VGCX_TEVSTAGE15 = 15
} VgcxTevStageID;

typedef enum {
    VGCX_MODULATE = 0,
    VGCX_DECAL    = 1,
    VGCX_BLEND    = 2,
    VGCX_REPLACE  = 3,
    VGCX_PASSCLR  = 4
} VgcxTevMode;

typedef enum {
    VGCX_CC_CPREV = 0,
    VGCX_CC_APREV = 1,
    VGCX_CC_C0    = 2,
    VGCX_CC_A0    = 3,
    VGCX_CC_C1    = 4,
    VGCX_CC_A1    = 5,
    VGCX_CC_C2    = 6,
    VGCX_CC_A2    = 7,
    VGCX_CC_TEXC  = 8,
    VGCX_CC_TEXA  = 9,
    VGCX_CC_RASC  = 10,
    VGCX_CC_RASA  = 11,
    VGCX_CC_ONE   = 12,
    VGCX_CC_HALF  = 13,
    VGCX_CC_KONST = 14,
    VGCX_CC_ZERO  = 15
} VgcxTevColorArg;

typedef enum {
    VGCX_CA_APREV = 0,
    VGCX_CA_A0    = 1,
    VGCX_CA_A1    = 2,
    VGCX_CA_A2    = 3,
    VGCX_CA_TEXA  = 4,
    VGCX_CA_RASA  = 5,
    VGCX_CA_KONST = 6,
    VGCX_CA_ZERO  = 7
} VgcxTevAlphaArg;

typedef enum {
    VGCX_TEV_ADD           = 0,
    VGCX_TEV_SUB           = 1,
    VGCX_TEV_COMP_R8_GT    = 8,
    VGCX_TEV_COMP_R8_EQ    = 9,
    VGCX_TEV_COMP_GR16_GT  = 10,
    VGCX_TEV_COMP_GR16_EQ  = 11,
    VGCX_TEV_COMP_BGR24_GT = 12,
    VGCX_TEV_COMP_BGR24_EQ = 13,
    VGCX_TEV_COMP_RGB8_GT  = 14,
    VGCX_TEV_COMP_RGB8_EQ  = 15,
    VGCX_TEV_COMP_A8_GT    = 14,
    VGCX_TEV_COMP_A8_EQ    = 15
} VgcxTevOp;

typedef enum {
    VGCX_TB_ZERO    = 0,
    VGCX_TB_ADDHALF = 1,
    VGCX_TB_SUBHALF = 2
} VgcxTevBias;

typedef enum {
    VGCX_CS_SCALE_1  = 0,
    VGCX_CS_SCALE_2  = 1,
    VGCX_CS_SCALE_4  = 2,
    VGCX_CS_DIVIDE_2 = 3
} VgcxTevScale;

typedef enum {
    VGCX_TEVPREV = 0,
    VGCX_TEVREG0 = 1,
    VGCX_TEVREG1 = 2,
    VGCX_TEVREG2 = 3
} VgcxTevRegID;

typedef enum {
    VGCX_KCOLOR0 = 0,
    VGCX_KCOLOR1 = 1,
    VGCX_KCOLOR2 = 2,
    VGCX_KCOLOR3 = 3
} VgcxTevKColorID;

typedef enum {
    VGCX_TEV_KCSEL_1    = 0x00,
    VGCX_TEV_KCSEL_7_8  = 0x01,
    VGCX_TEV_KCSEL_3_4  = 0x02,
    VGCX_TEV_KCSEL_5_8  = 0x03,
    VGCX_TEV_KCSEL_1_2  = 0x04,
    VGCX_TEV_KCSEL_3_8  = 0x05,
    VGCX_TEV_KCSEL_1_4  = 0x06,
    VGCX_TEV_KCSEL_1_8  = 0x07,
    VGCX_TEV_KCSEL_K0   = 0x0C,
    VGCX_TEV_KCSEL_K1   = 0x0D,
    VGCX_TEV_KCSEL_K2   = 0x0E,
    VGCX_TEV_KCSEL_K3   = 0x0F,
    VGCX_TEV_KCSEL_K0_R = 0x10,
    VGCX_TEV_KCSEL_K1_R = 0x11,
    VGCX_TEV_KCSEL_K2_R = 0x12,
    VGCX_TEV_KCSEL_K3_R = 0x13,
    VGCX_TEV_KCSEL_K0_G = 0x14,
    VGCX_TEV_KCSEL_K1_G = 0x15,
    VGCX_TEV_KCSEL_K2_G = 0x16,
    VGCX_TEV_KCSEL_K3_G = 0x17,
    VGCX_TEV_KCSEL_K0_B = 0x18,
    VGCX_TEV_KCSEL_K1_B = 0x19,
    VGCX_TEV_KCSEL_K2_B = 0x1A,
    VGCX_TEV_KCSEL_K3_B = 0x1B,
    VGCX_TEV_KCSEL_K0_A = 0x1C,
    VGCX_TEV_KCSEL_K1_A = 0x1D,
    VGCX_TEV_KCSEL_K2_A = 0x1E,
    VGCX_TEV_KCSEL_K3_A = 0x1F
} VgcxTevKColorSel;

typedef enum {
    VGCX_TEV_KASEL_1    = 0x00,
    VGCX_TEV_KASEL_7_8  = 0x01,
    VGCX_TEV_KASEL_3_4  = 0x02,
    VGCX_TEV_KASEL_5_8  = 0x03,
    VGCX_TEV_KASEL_1_2  = 0x04,
    VGCX_TEV_KASEL_3_8  = 0x05,
    VGCX_TEV_KASEL_1_4  = 0x06,
    VGCX_TEV_KASEL_1_8  = 0x07,
    VGCX_TEV_KASEL_K0_R = 0x10,
    VGCX_TEV_KASEL_K1_R = 0x11,
    VGCX_TEV_KASEL_K2_R = 0x12,
    VGCX_TEV_KASEL_K3_R = 0x13,
    VGCX_TEV_KASEL_K0_G = 0x14,
    VGCX_TEV_KASEL_K1_G = 0x15,
    VGCX_TEV_KASEL_K2_G = 0x16,
    VGCX_TEV_KASEL_K3_G = 0x17,
    VGCX_TEV_KASEL_K0_B = 0x18,
    VGCX_TEV_KASEL_K1_B = 0x19,
    VGCX_TEV_KASEL_K2_B = 0x1A,
    VGCX_TEV_KASEL_K3_B = 0x1B,
    VGCX_TEV_KASEL_K0_A = 0x1C,
    VGCX_TEV_KASEL_K1_A = 0x1D,
    VGCX_TEV_KASEL_K2_A = 0x1E,
    VGCX_TEV_KASEL_K3_A = 0x1F
} VgcxTevKAlphaSel;

typedef enum {
    VGCX_TEV_SWAP0 = 0,
    VGCX_TEV_SWAP1 = 1,
    VGCX_TEV_SWAP2 = 2,
    VGCX_TEV_SWAP3 = 3
} VgcxTevSwapSel;

typedef enum {
    VGCX_CH_RED   = 0,
    VGCX_CH_GREEN = 1,
    VGCX_CH_BLUE  = 2,
    VGCX_CH_ALPHA = 3
} VgcxTevColorChan;

/* =========================================================================
 * Textures, TLUTs, Z-Textures & Samplers
 * ========================================================================= */

typedef enum {
    VGCX_TEXMAP0      = 0,
    VGCX_TEXMAP1      = 1,
    VGCX_TEXMAP2      = 2,
    VGCX_TEXMAP3      = 3,
    VGCX_TEXMAP4      = 4,
    VGCX_TEXMAP5      = 5,
    VGCX_TEXMAP6      = 6,
    VGCX_TEXMAP7      = 7,
    VGCX_TEXMAP_NULL  = 0xFF,
    VGCX_TEX_DISABLE  = 0x100
} VgcxTexMapID;

typedef enum {
    VGCX_TF_I4     = 0x0,
    VGCX_TF_I8     = 0x1,
    VGCX_TF_IA4    = 0x2,
    VGCX_TF_IA8    = 0x3,
    VGCX_TF_RGB565 = 0x4,
    VGCX_TF_RGB5A3 = 0x5,
    VGCX_TF_RGBA8  = 0x6,
    VGCX_TF_C4     = 0x8,
    VGCX_TF_C8     = 0x9,
    VGCX_TF_C14X2  = 0xA,
    VGCX_TF_CMPR   = 0xE,
    /* Z-texture formats (for GXSetZTexture / EFB depth copies) */
    VGCX_TF_Z8     = 0x11,
    VGCX_TF_Z16    = 0x13,
    VGCX_TF_Z24X8  = 0x16,
    /* Copy-only intensity/channel formats */
    VGCX_CTF_R4    = 0x20,
    VGCX_CTF_RA4   = 0x22,
    VGCX_CTF_RA8   = 0x23,
    VGCX_CTF_R8    = 0x27,
    VGCX_CTF_G8    = 0x28,
    VGCX_CTF_B8    = 0x29,
    VGCX_CTF_RG8   = 0x2A,
    VGCX_CTF_GB8   = 0x2B,
    VGCX_CTF_Z4    = 0x30,
    VGCX_CTF_Z8M   = 0x39,
    VGCX_CTF_Z8L   = 0x3A,
    VGCX_CTF_Z16L  = 0x3C
} VgcxTexFmt;

typedef enum {
    VGCX_ZT_DISABLE = 0,
    VGCX_ZT_ADD     = 1,
    VGCX_ZT_REPLACE = 2
} VgcxZTexOp;

typedef enum {
    VGCX_TLUT_IA8    = 0,
    VGCX_TLUT_RGB565 = 1,
    VGCX_TLUT_RGB5A3 = 2
} VgcxTlutFmt;

typedef enum {
    VGCX_CLAMP  = 0,
    VGCX_REPEAT = 1,
    VGCX_MIRROR = 2
} VgcxTexWrapMode;

typedef enum {
    VGCX_NEAR         = 0,
    VGCX_LINEAR       = 1,
    VGCX_NEAR_MIP_NEAR = 2,
    VGCX_LIN_MIP_NEAR = 3,
    VGCX_NEAR_MIP_LIN = 4,
    VGCX_LIN_MIP_LIN  = 5
} VgcxTexFilter;

typedef enum {
    VGCX_ANISO_1 = 0,
    VGCX_ANISO_2 = 1,
    VGCX_ANISO_4 = 2
} VgcxAnisotropy;

typedef struct {
    const void    *data;
    uint16_t       width;
    uint16_t       height;
    VgcxTexFmt      format;
    VgcxTexWrapMode wrap_s;
    VgcxTexWrapMode wrap_t;
    VgcxTexFilter   min_filt;
    VgcxTexFilter   mag_filt;
    float          min_lod;
    float          max_lod;
    float          lod_bias;
    bool           mipmap;
    bool           bias_clamp;
    bool           edge_lod;
    VgcxAnisotropy  max_aniso;
    uint32_t       tlut_name;
    uint32_t       external_id; /* Non-zero when pointing to a registered EFB/external VgxmTexture */
} VgcxTexObj;

typedef struct {
    const void *data;
    VgcxTlutFmt  format;
    uint16_t    num_entries;
} VgcxTlutObj;

/* =========================================================================
 * Alpha Compare, Depth, Blend & Fog
 * ========================================================================= */

typedef enum {
    VGCX_NEVER   = 0,
    VGCX_LESS    = 1,
    VGCX_EQUAL   = 2,
    VGCX_LEQUAL  = 3,
    VGCX_GREATER = 4,
    VGCX_NEQUAL  = 5,
    VGCX_GEQUAL  = 6,
    VGCX_ALWAYS  = 7
} VgcxCompare;

typedef enum {
    VGCX_AOP_AND  = 0,
    VGCX_AOP_OR   = 1,
    VGCX_AOP_XOR  = 2,
    VGCX_AOP_XNOR = 3
} VgcxAlphaOp;

typedef enum {
    VGCX_BM_NONE     = 0,
    VGCX_BM_BLEND    = 1,
    VGCX_BM_LOGIC    = 2,
    VGCX_BM_SUBTRACT = 3
} VgcxBlendMode;

typedef enum {
    VGCX_BL_ZERO        = 0,
    VGCX_BL_ONE         = 1,
    VGCX_BL_SRCCLR      = 2,
    VGCX_BL_INVSRCCLR   = 3,
    VGCX_BL_SRCALPHA    = 4,
    VGCX_BL_INVSRCALPHA = 5,
    VGCX_BL_DSTALPHA    = 6,
    VGCX_BL_INVDSTALPHA = 7,
    VGCX_BL_DSTCLR      = 2, /* Same HW enum value as SRCCLR when used as src factor */
    VGCX_BL_INVDSTCLR   = 3  /* Same HW enum value as INVSRCCLR when used as src factor */
} VgcxBlendFactor;

typedef enum {
    VGCX_LO_CLEAR   = 0,
    VGCX_LO_AND     = 1,
    VGCX_LO_REVAND  = 2,
    VGCX_LO_COPY    = 3,
    VGCX_LO_INVAND  = 4,
    VGCX_LO_NOOP    = 5,
    VGCX_LO_XOR     = 6,
    VGCX_LO_OR      = 7,
    VGCX_LO_NOR     = 8,
    VGCX_LO_EQUIV   = 9,
    VGCX_LO_INV     = 10,
    VGCX_LO_REVOR   = 11,
    VGCX_LO_INVCOPY = 12,
    VGCX_LO_INVOR   = 13,
    VGCX_LO_NAND    = 14,
    VGCX_LO_SET     = 15
} VgcxLogicOp;

typedef enum {
    VGCX_FOG_NONE          = 0,
    VGCX_FOG_PERSP_LIN     = 2,
    VGCX_FOG_PERSP_EXP     = 4,
    VGCX_FOG_PERSP_EXP2    = 5,
    VGCX_FOG_PERSP_REVEXP  = 6,
    VGCX_FOG_PERSP_REVEXP2 = 7,
    VGCX_FOG_ORTHO_LIN     = 10,
    VGCX_FOG_ORTHO_EXP     = 12,
    VGCX_FOG_ORTHO_EXP2    = 13,
    VGCX_FOG_ORTHO_REVEXP  = 14,
    VGCX_FOG_ORTHO_REVEXP2 = 15
} VgcxFogType;

/* =========================================================================
 * Init Descriptor & Per-Frame Telemetry
 * ========================================================================= */

typedef struct {
    uint32_t      efb_width;              /* Virtual EFB width (default: 640) */
    uint32_t      efb_height;             /* Virtual EFB height (default: 480) */
    VgcxAspectMode aspect_mode;            /* Default: VGCX_ASPECT_STRETCH (fills Vita 16:9 / scaled target) */
    VgcxShaderTier shader_tier;            /* Default: VGCX_SHADER_TIER_AUTO */
    uint32_t      tex_cache_capacity;     /* Max cached VgxmTexture entries (default: 256) */
    uint32_t      dl_cache_capacity;      /* Max memoized display lists (default: 256) */
    uint32_t      pipeline_cache_capacity;/* Max cached VgxmPipeline entries (default: 128) */
    uint32_t      imm_vertex_capacity;    /* Max vertices per immediate vgcx_begin/vgcx_end (default: 8192) */
    bool          direct_cmpr_dxt1;       /* Transcode GC CMPR directly to SGX DXT1 (default: true) */
    bool          swizzle_textures;       /* Morton-swizzle uploaded textures on SGX543 (default: true) */
    bool          enable_dl_memo;         /* Memoize static display list geometry (default: true) */
} VgcxDesc;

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
} VgcxStats;

#ifdef __cplusplus
}
#endif

#endif /* VITAGCX_TYPES_H */
