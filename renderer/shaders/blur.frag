#version 450
// Retail blur_hBlurPS / blur_vBlurPS (shaders_final.big): 11 taps at UV offsets
// k * 0.0003125 * i_BlurRadius along one axis, the literal weights below, and the sum
// multiplied by i_TintColour. Alpha keeps the sampled value (the retail tint alpha is 0
// and the target is written opaque; see docs/rendering/PAUSE_MENU.md).
//
// noise_fade.z = 1 (the last pass only): the session-marker TV static, TU3's
// postfx_basictex_fisheye_noisePS (research/SESSION_MARKER.md, "The noise pass") with warp (0, 1, 0)
// and no vignette tint: out = scene * f_NoiseFade.x + grain * f_NoiseFade.y,
// grain = saturate(2 * (dot(a, f_NoiseDotP1) + dot(b, f_NoiseDotP2)) - 2), a / b the noise texture at
// uv * (10, 5.625) + f_NoiseScroll.xy and uv * (11, 6.625) + f_NoiseScroll.zw. HOST: f_noise_texture is
// not identified; `noise_texel` stands in for it (four independent channels per texel of a wrapping
// 64 x 64 texture, bilinear).
layout(set = 0, binding = 0) uniform sampler2D source;
layout(push_constant) uniform BlurPush {
    vec4 step_uv; vec4 tint;
    vec4 noise_fade; vec4 noise_p1; vec4 noise_p2; vec4 noise_scroll;
} pc;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 out_colour;
const float weights[6] = float[](0.200565, 0.176998, 0.121649, 0.0651141, 0.0271436, 0.00881223);
const float noise_size = 64.0; // HOST
vec4 noise_hash(ivec2 p) {
    uvec2 q = uvec2(p & ivec2(int(noise_size) - 1));
    uint h = q.x * 0x8da6b343u ^ q.y * 0xd8163841u;
    vec4 r;
    for (int c = 0; c < 4; ++c) {
        h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
        r[c] = float(h & 0xffffu) / 65535.0;
        h += 0x9e3779b9u;
    }
    return r;
}
vec4 noise_texel(vec2 t) {
    vec2 f = t * noise_size - 0.5;
    ivec2 i = ivec2(floor(f));
    vec2 w = f - floor(f);
    return mix(mix(noise_hash(i), noise_hash(i + ivec2(1, 0)), w.x),
               mix(noise_hash(i + ivec2(0, 1)), noise_hash(i + ivec2(1, 1)), w.x), w.y);
}
void main() {
    vec4 sum = texture(source, uv) * weights[0];
    for (int k = 1; k <= 5; ++k) {
        vec2 o = pc.step_uv.xy * float(k);
        sum += (texture(source, uv + o) + texture(source, uv - o)) * weights[k];
    }
    out_colour = vec4(sum.rgb * pc.tint.rgb, sum.a);
    if (pc.noise_fade.z > 0.5) {
        vec4 a = noise_texel(uv * vec2(10.0, 5.625) + pc.noise_scroll.xy);
        vec4 b = noise_texel(uv * vec2(11.0, 6.625) + pc.noise_scroll.zw);
        float grain = clamp(2.0 * (dot(a, pc.noise_p1) + dot(b, pc.noise_p2)) - 2.0, 0.0, 1.0);
        out_colour.rgb = out_colour.rgb * pc.noise_fade.x + vec3(grain * pc.noise_fade.y);
    }
}
