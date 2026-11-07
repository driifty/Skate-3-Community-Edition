#version 450
// Retail blur_hBlurMaskedPS (shaders_final.big; technique `hBlurMasked` 0xC3E1BF7B of effect `blur`, run by PostFX 0x827F7270 when
// PostFX+0xCDE = RenderMan+0xDDE is set: 0x8288DF10 copies the GodHand mailbox +300 = +6048, the catalogue / menu UI mode of
// 0x8288DB00). RECOVERED from the translated listing: the 11 taps and weights of blur_hBlurPS (c251..c255: offsets k * 0.0003125 *
// i_BlurRadius.x, k = -5..5) times i_TintColour, except where the centre pixel's stencil (i_depthSampler .z) is within c252.w = 0.05
// of c252.y = 0.501960814 (128 / 255): there the centre source texel is written as it is (`(p0) max oC0, r1, r1`). The technique's
// second pass `vBlurMasked` (blur_vBlurMaskedPS) is a plain copy, so the port writes this pass straight into the scene target.
// HOST: the stencil is the colour mark of park_mask.frag (the same 128 / 255 value); alpha keeps the sampled value as in blur.frag.
layout(set = 0, binding = 0) uniform sampler2D source;
layout(set = 0, binding = 1) uniform sampler2D marks; // park_mask.frag: 128 / 255 on the stencil-128 silhouettes, 0 elsewhere
layout(push_constant) uniform BlurPush { vec4 step_uv; vec4 tint; } pc;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 out_colour;
const float weights[6] = float[](0.200565413, 0.176998362, 0.121649072, 0.0651140586, 0.0271435771, 0.00881222915);
void main() {
    const vec4 centre = texture(source, uv);
    const float stencil = texelFetch(marks, ivec2(gl_FragCoord.xy), 0).r;
    if (0.0500000007 > abs(stencil - 0.501960814)) { out_colour = centre; return; }
    vec4 sum = centre * weights[0];
    for (int k = 1; k <= 5; ++k) {
        vec2 o = pc.step_uv.xy * float(k);
        sum += (texture(source, uv + o) + texture(source, uv - o)) * weights[k];
    }
    out_colour = vec4(sum.rgb * pc.tint.rgb, sum.a);
}
