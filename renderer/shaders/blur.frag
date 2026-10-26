#version 450
// Retail blur_hBlurPS / blur_vBlurPS (shaders_final.big): 11 taps at UV offsets
// k * 0.0003125 * i_BlurRadius along one axis, the literal weights below, and the sum
// multiplied by i_TintColour. Alpha keeps the sampled value (the retail tint alpha is 0
// and the target is written opaque; see docs/rendering/PAUSE_MENU.md).
layout(set = 0, binding = 0) uniform sampler2D source;
layout(push_constant) uniform BlurPush { vec4 step_uv; vec4 tint; } pc;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 out_colour;
const float weights[6] = float[](0.200565, 0.176998, 0.121649, 0.0651141, 0.0271436, 0.00881223);
void main() {
    vec4 sum = texture(source, uv) * weights[0];
    for (int k = 1; k <= 5; ++k) {
        vec2 o = pc.step_uv.xy * float(k);
        sum += (texture(source, uv + o) + texture(source, uv - o)) * weights[k];
    }
    out_colour = vec4(sum.rgb * pc.tint.rgb, sum.a);
}
