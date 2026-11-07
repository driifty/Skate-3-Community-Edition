#version 450
#extension GL_EXT_spirv_intrinsics : require
#extension GL_GOOGLE_include_directive : require
// Runs one translated TU3 shadow program (src/generated/shadow_native.glsl,
// tools/generate_shadow_shader.py) for one atlas tile. The source UV maps the
// output pixel centre to the matching source texel centre.
layout(set = 0, binding = 0) uniform texture2D shadow_source;
layout(set = 0, binding = 1) uniform sampler shadow_point;
layout(push_constant) uniform Push {
    vec4 uv_scale_offset; // uv = gl_FragCoord.xy * xy + zw
    vec4 blur_weights;    // i_blurWeights (827F81E0 normalised Gaussian)
    vec4 exp_bias;        // g_CSMExpBias (the park far set's log-space blurs, research/SHADOWS.md 9)
    uint program;         // 0 hblur_5, 1 vblur_5, 2 hblur_3, 3 vblur_3, 4 convert_format, 5..8 h/v blur_exp_5, h/v blur_exp_3
} pc;
layout(location = 0) out vec4 result;
#define s3_texture_grad(image,p,dx,dy) textureGrad(image,(p).xy,dx,dy)
#define s3_texture_lod(image,p,lod) textureLod(image,(p).xy,lod)
#define SPIRV_CROSS_BRANCH
#define SPIRV_CROSS_LOOP
#define SPIRV_CROSS_FLATTEN
#define SPIRV_CROSS_UNROLL
#ifdef SKATE3_NATIVE_SHADOW
#include "shadow_native.glsl"
#endif
void main() {
    gl_SampleMask[0] = -1;
    vec4 inputs[16];
    for (int i = 0; i < 16; ++i) inputs[i] = vec4(0.0);
    inputs[0] = vec4(gl_FragCoord.xy * pc.uv_scale_offset.xy + pc.uv_scale_offset.zw, 0.0, 0.0);
#ifdef SKATE3_NATIVE_SHADOW
    switch (pc.program) {
    case 0u: result = s3_shadow_shadow_hblur_5PS(inputs, pc.blur_weights, pc.exp_bias); break;
    case 1u: result = s3_shadow_shadow_vblur_5PS(inputs, pc.blur_weights, pc.exp_bias); break;
    case 2u: result = s3_shadow_shadow_hblur_3PS(inputs, pc.blur_weights, pc.exp_bias); break;
    case 3u: result = s3_shadow_shadow_vblur_3PS(inputs, pc.blur_weights, pc.exp_bias); break;
    case 5u: result = s3_shadow_shadow_hblur_exp_5PS(inputs, pc.blur_weights, pc.exp_bias); break;
    case 6u: result = s3_shadow_shadow_vblur_exp_5PS(inputs, pc.blur_weights, pc.exp_bias); break;
    case 7u: result = s3_shadow_shadow_hblur_exp_3PS(inputs, pc.blur_weights, pc.exp_bias); break;
    case 8u: result = s3_shadow_shadow_vblur_exp_3PS(inputs, pc.blur_weights, pc.exp_bias); break;
    default: result = s3_shadow_shadow_convert_format(inputs, pc.blur_weights, pc.exp_bias); break;
    }
#else
    result = vec4(0.0); // no translated programs: empty coverage (unshadowed)
#endif
}
