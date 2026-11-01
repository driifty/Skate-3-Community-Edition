#version 450
// Presentation upscale (HOST, not a retail program): the internal render image enlarged into
// the window rectangle with a Catmull-Rom bicubic filter. Nine bilinear taps evaluate the
// 4x4-texel kernel exactly (the sampler is linear, clamp to edge). The result is clamped to
// the 2x2 source texels around the sample, so hard edges (UI text, skyline) keep the bicubic
// sharpness without dark/bright halos. Filtering is on the stored values, like the blit.
layout(set = 0, binding = 0) uniform sampler2D source;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 out_colour;

void main() {
    ivec2 size_i = textureSize(source, 0);
    vec2 size = vec2(size_i), inv = 1.0 / size;
    vec2 p = uv * size;
    vec2 t1 = floor(p - 0.5) + 0.5; // centre of the texel up-left of the sample
    vec2 f = p - t1;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 t0 = (t1 - 1.0) * inv, t3 = (t1 + 2.0) * inv, t12 = (t1 + w2 / w12) * inv;
    vec3 c = (texture(source, vec2(t0.x, t0.y)).rgb * w0.x + texture(source, vec2(t12.x, t0.y)).rgb * w12.x +
              texture(source, vec2(t3.x, t0.y)).rgb * w3.x) * w0.y;
    c += (texture(source, vec2(t0.x, t12.y)).rgb * w0.x + texture(source, vec2(t12.x, t12.y)).rgb * w12.x +
          texture(source, vec2(t3.x, t12.y)).rgb * w3.x) * w12.y;
    c += (texture(source, vec2(t0.x, t3.y)).rgb * w0.x + texture(source, vec2(t12.x, t3.y)).rgb * w12.x +
          texture(source, vec2(t3.x, t3.y)).rgb * w3.x) * w3.y;

    ivec2 base = ivec2(t1 - 0.5);
    ivec2 i0 = clamp(base, ivec2(0), size_i - 1), i1 = clamp(base + 1, ivec2(0), size_i - 1);
    vec3 a = texelFetch(source, i0, 0).rgb, b = texelFetch(source, ivec2(i1.x, i0.y), 0).rgb;
    vec3 d = texelFetch(source, ivec2(i0.x, i1.y), 0).rgb, e = texelFetch(source, i1, 0).rgb;
    out_colour = vec4(clamp(c, min(min(a, b), min(d, e)), max(max(a, b), max(d, e))), 1.0);
}
