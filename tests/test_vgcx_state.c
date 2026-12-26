/* SPDX-License-Identifier: MIT */
#ifndef VITAGCX_HOST_ONLY
#define VITAGCX_HOST_ONLY
#endif
#include <vitagcx/vitagcx.h>
#include <vitagcx/vitagcx_gx_compat.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void project_z(const VgxMtx44 m, float eye_z, float *out_ndc_z) {
    float zc = m[2][2] * eye_z + m[2][3];
    float wc = m[3][2] * eye_z + m[3][3];
    *out_ndc_z = zc / wc;
}

static void test_projection_conversion(void) {
    VgxMtx44 gx_persp, gxm_persp;
    vgcx_mtx_perspective(gx_persp, 60.0f, 16.0f / 9.0f, 1.0f, 100.0f);
    vgcx_convert_projection_to_gxm(gx_persp, gxm_persp);

    float z_near = 0.0f, z_far = 0.0f;
    /* In GX clip space: near (-1) -> -1.0, far (-100) -> 0.0 */
    project_z(gx_persp, -1.0f, &z_near);
    project_z(gx_persp, -100.0f, &z_far);
    assert(fabsf(z_near - (-1.0f)) < 1e-5f);
    assert(fabsf(z_far  -   0.0f)  < 1e-5f);

    /* In VitaGXM clip space: near (-1) -> 0.0, far (-100) -> 1.0 */
    project_z(gxm_persp, -1.0f, &z_near);
    project_z(gxm_persp, -100.0f, &z_far);
    assert(fabsf(z_near - 0.0f) < 1e-5f);
    assert(fabsf(z_far  - 1.0f) < 1e-5f);

    /* Orthographic: near (-2) -> 0.0, far (-50) -> 1.0 */
    VgxMtx44 gx_ortho, gxm_ortho;
    vgcx_mtx_ortho(gx_ortho, 240.0f, -240.0f, -320.0f, 320.0f, 2.0f, 50.0f);
    vgcx_convert_projection_to_gxm(gx_ortho, gxm_ortho);
    project_z(gxm_ortho, -2.0f, &z_near);
    project_z(gxm_ortho, -50.0f, &z_far);
    assert(fabsf(z_near - 0.0f) < 1e-5f);
    assert(fabsf(z_far  - 1.0f) < 1e-5f);
}

static void test_shader_tier_selection(void) {
    assert(vgcx_select_shader_tier(1, 1, 1, false, false, false) == VGCX_SHADER_TIER_FAST);
    assert(vgcx_select_shader_tier(2, 1, 2, false, false, false) == VGCX_SHADER_TIER_FAST);
    assert(vgcx_select_shader_tier(3, 1, 2, false, false, false) == VGCX_SHADER_TIER_STANDARD);
    assert(vgcx_select_shader_tier(1, 2, 1, false, false, false) == VGCX_SHADER_TIER_STANDARD);
    assert(vgcx_select_shader_tier(5, 1, 1, false, false, false) == VGCX_SHADER_TIER_FULL);
    assert(vgcx_select_shader_tier(1, 1, 1, true,  false, false) == VGCX_SHADER_TIER_FULL);
    assert(vgcx_select_shader_tier(1, 1, 1, false, true,  false) == VGCX_SHADER_TIER_STANDARD);
}

static void test_immediate_and_compat_macros(void) {
    VgcxDesc desc;
    vgcx_desc_defaults(&desc);
    assert(vgcx_init(&desc) == VGCX_OK);
    assert(vgcx_begin_frame(false, NULL, 1.0f) == VGCX_OK);

    GXSetNumChans(1);
    GXSetNumTevStages(1);
    GXSetTevOp(GX_TEVSTAGE0, GX_MODULATE);
    GXSetCullMode(GX_CULL_BACK);

    GXBegin(GX_QUADS, GX_VTXFMT0, 4);
    GXPosition3f32(-1.0f, -1.0f, 0.0f); GXColor4u8(255, 0, 0, 255); GXTexCoord2f32(0.0f, 0.0f);
    GXPosition3f32( 1.0f, -1.0f, 0.0f); GXColor4u8(0, 255, 0, 255); GXTexCoord2f32(1.0f, 0.0f);
    GXPosition3f32( 1.0f,  1.0f, 0.0f); GXColor4u8(0, 0, 255, 255); GXTexCoord2f32(1.0f, 1.0f);
    GXPosition3f32(-1.0f,  1.0f, 0.0f); GXColor4u8(255, 255, 0, 255); GXTexCoord2f32(0.0f, 1.0f);
    GXEnd();

    /* GX_CULL_ALL must skip on CPU */
    GXSetCullMode(GX_CULL_ALL);
    GXBegin(GX_TRIANGLES, GX_VTXFMT0, 3);
    GXPosition3f32(0.0f, 0.0f, 0.0f);
    GXPosition3f32(1.0f, 0.0f, 0.0f);
    GXPosition3f32(0.0f, 1.0f, 0.0f);
    GXEnd();

    VgcxStats st;
    vgcx_get_stats(&st);
    assert(st.draws_total == 1u);
    assert(st.draws_culled_cpu == 1u);
    assert(st.vertices_submitted == 4u);
    assert(st.triangles_submitted == 2u);

    assert(vgcx_end_frame() == VGCX_OK);
    vgcx_shutdown();
}

int main(void) {
    test_projection_conversion();
    test_shader_tier_selection();
    test_immediate_and_compat_macros();
    printf("[PASS] test_vgcx_state (projection math, tier selection, immediate mode, GX compat)\n");
    return 0;
}
