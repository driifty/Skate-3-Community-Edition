#version 450
// SPDX-License-Identifier: GPL-3.0-only
// HOST (Community Edition; not TU3): screen-space ambient occlusion for the Skater XL maps, as their HDRP post-processing profiles
// ask for it (AmbientOcclusion: intensity, radius; research/SKATERXL_MAPS.md "Ambient occlusion"). The scene depth (reverse-Z,
// 0 = the sky) is read back to positions round the camera; stages (pc.b.z):
//  0  the occlusion at half size: a hemisphere of samples about each pixel's normal (taken from the depth), a sample counted as
//     occluded where the scene is nearer the camera than it, less the farther the occluder is from the pixel (R 1 open .. 0, G the
//     pixel's distance from the camera);
//  1  a depth-aware blur across, 2 the same down (half size);
//  3  the full-size image multiplied by it (the pipeline blends dst x src): four half-size texels weighted by how close their
//     distance is to the pixel's, raised to the map's intensity, in the image's own (display) values.
layout(binding = 0) uniform sampler2D scene_depth; // full size, single-sampled (the scene pass's resolve when multisampled)
layout(binding = 1) uniform sampler2D source;      // the previous stage's half-size (R occlusion, G distance)
layout(push_constant) uniform Push {
    mat4 view_projection; // round the camera: world position - camera position -> clip
    vec4 a;               // radius (m), intensity, the largest radius on screen (full-size pixels), the distance it is gone by (m)
    vec4 b;               // xy the full size in pixels, z the stage, w a frame counter (the sample pattern's turn)
} pc;
layout(location = 0) out vec4 result;

mat4 inverse_vp;
vec3 position_at(vec2 uv, float depth) { // round the camera
    const vec4 p = inverse_vp * vec4(uv * 2.0 - 1.0, depth, 1.0);
    return p.xyz / p.w;
}
float depth_at(ivec2 px) { return texelFetch(scene_depth, clamp(px, ivec2(0), ivec2(pc.b.xy) - 1), 0).r; }
vec3 position_px(ivec2 px, float depth) { return position_at((vec2(px) + 0.5) / pc.b.xy, depth); }
// the weight of a half-size texel at distance `other` for a pixel at `here` (metres from the camera)
float depth_weight(float here, float other) { return exp(-abs(other - here) / (0.04 * here + 0.05)); }

void main() {
    const int stage = int(pc.b.z + 0.5);
    if (stage == 1 || stage == 2) {
        const ivec2 px = ivec2(gl_FragCoord.xy), size = textureSize(source, 0);
        const vec2 centre = texelFetch(source, px, 0).rg;
        const ivec2 axis = stage == 1 ? ivec2(1, 0) : ivec2(0, 1);
        float sum = 0.0, weights = 0.0;
        for (int k = -4; k <= 4; ++k) {
            const vec2 t = texelFetch(source, clamp(px + axis * k, ivec2(0), size - 1), 0).rg;
            const float w = exp(-float(k * k) / 8.0) * depth_weight(centre.g, t.g);
            sum += t.r * w;
            weights += w;
        }
        result = vec4(sum / max(weights, 1e-5), centre.g, 0.0, 1.0);
        return;
    }
    inverse_vp = inverse(pc.view_projection);
    if (stage == 3) {
        const ivec2 px = ivec2(gl_FragCoord.xy);
        const float depth = depth_at(px);
        if (depth <= 0.0) { result = vec4(1.0); return; } // the sky
        const float here = length(position_px(px, depth));
        const ivec2 size = textureSize(source, 0);
        const vec2 h = gl_FragCoord.xy * 0.5 - 0.5;
        const ivec2 base = ivec2(floor(h));
        const vec2 f = h - vec2(base);
        float sum = 0.0, weights = 0.0;
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i) {
                const vec2 t = texelFetch(source, clamp(base + ivec2(i, j), ivec2(0), size - 1), 0).rg;
                const float w = (i == 0 ? 1.0 - f.x : f.x) * (j == 0 ? 1.0 - f.y : f.y) * depth_weight(here, t.g) + 1e-4;
                sum += t.r * w;
                weights += w;
            }
        const float open = pow(clamp(sum / weights, 0.0, 1.0), max(pc.a.y, 0.0));
        result = vec4(vec3(pow(open, 1.0 / 2.2)), 1.0); // the image holds display values: light x open is display x open^(1/2.2)
        return;
    }
    // stage 0: the occlusion of the full-size pixel at the top left of this half-size one
    const ivec2 px = ivec2(gl_FragCoord.xy) * 2;
    const float depth = depth_at(px);
    if (depth <= 0.0) { result = vec4(1.0, 1e5, 0.0, 1.0); return; }
    const vec3 p = position_px(px, depth);
    const float dist = length(p);
    // the normal: of the two neighbours on each axis, the one nearer in depth (no normal across an edge)
    const vec3 right = position_px(px + ivec2(1, 0), depth_at(px + ivec2(1, 0))) - p, left = p - position_px(px - ivec2(1, 0), depth_at(px - ivec2(1, 0)));
    const vec3 down = position_px(px + ivec2(0, 1), depth_at(px + ivec2(0, 1))) - p, up = p - position_px(px - ivec2(0, 1), depth_at(px - ivec2(0, 1)));
    const vec3 dx = dot(right, right) < dot(left, left) ? right : left, dy = dot(down, down) < dot(up, up) ? down : up;
    vec3 n = normalize(cross(dy, dx));
    if (dot(n, p) > 0.0) n = -n; // facing the camera
    // a tangent frame turned per pixel (interleaved gradient noise, moving with the frame counter: the blur evens it out)
    const float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy + pc.b.w * 5.588238, vec2(0.06711056, 0.00583715))));
    const vec3 helper = abs(n.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    const vec3 t0 = normalize(cross(helper, n)), b0 = cross(n, t0);
    const float turn = jitter * 6.2831853;
    const vec3 t = t0 * cos(turn) + b0 * sin(turn), bt = cross(n, t);
    // the radius, no larger on screen than the profile's limit
    float radius = pc.a.x;
    {
        const vec4 c0 = pc.view_projection * vec4(p, 1.0), c1 = pc.view_projection * vec4(p + t * radius, 1.0);
        const float pixels = length((c1.xy / c1.w - c0.xy / c0.w) * 0.5 * pc.b.xy);
        if (pixels > pc.a.z) radius *= pc.a.z / pixels;
    }
    const int samples = 12;
    float occluded = 0.0;
    for (int i = 0; i < samples; ++i) {
        const float k = (float(i) + 0.5) / float(samples);
        const float r = sqrt(k), angle = float(i) * 2.3999632; // a golden-angle spiral, cosine-weighted over the hemisphere
        const vec3 dir = t * (r * cos(angle)) + bt * (r * sin(angle)) + n * sqrt(max(1.0 - k, 0.0));
        const vec3 s = p + n * (0.02 * radius) + dir * (radius * mix(0.2, 1.0, k * k));
        const vec4 c = pc.view_projection * vec4(s, 1.0);
        if (c.w <= 1e-5) continue;
        const vec2 uv = c.xy / c.w * 0.5 + 0.5;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) continue;
        const float scene = depth_at(ivec2(uv * pc.b.xy));
        if (scene <= c.z / c.w * 1.0002) continue; // the scene is behind the sample (reverse-Z: nearer is larger)
        const vec3 q = position_at(uv, scene);
        occluded += smoothstep(0.0, 1.0, radius / max(length(q - p), 1e-4)); // an occluder far from the pixel counts less
    }
    float open = 1.0 - occluded / float(samples);
    open = mix(open, 1.0, smoothstep(pc.a.w * 0.6, pc.a.w, dist)); // gone in the distance
    result = vec4(open, dist, 0.0, 1.0);
}
