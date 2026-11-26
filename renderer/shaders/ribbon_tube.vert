#version 450
// SPDX-License-Identifier: GPL-3.0-only
// HOST (Graphics Overhaul's Neon Indicators; not TU3): a location ribbon (sign-up arrows, race chevrons and gates, Party Play /
// online indicators) drawn as a round glowing tube along the same curve TU3's spline_defaultVS draws its flat strips on
// (ribbon_spline.vert): the uniform cubic B-spline of the block's i_cp, through i_matWorld. No vertex buffer: gl_VertexIndex picks
// the ring, the corner of the quad and the angle round the tube. Rings (vk_renderer.cpp fills host_tube):
//   q in [0, kCap)                      the start cap: at the first parameter, closing over the end (a quarter turn in kCap steps)
//   q in [kCap, kCap + rings)            the tube: parameters host_tube[1].x .. .y in rings - 1 equal steps
//   q in [kCap + rings, 2 kCap + rings]  the end cap
// The cross-section's frame: the shape's plane normal (host_tube[0].xyz, its thinnest axis), so a flat shape's tube does not twist;
// a curve running along that normal takes world up (or x) instead.
// pc.program 1: the bloom pass, the same tube kGlowScale times as wide (ribbon_tube.frag fills it with a soft additive glow).
layout(push_constant) uniform RibbonPush { mat4 view_projection; uint sampler_id; uint program; uint mask; uint block; vec4 tint; } pc;
struct SplineBlock {
    vec4 mat_world[3];
    vec4 intensity;
    vec4 clip_values;
    vec4 pos_offset[6];
    vec4 cp[142];
    vec4 host_tube[4];
};
layout(std430, set = 2, binding = 0) readonly buffer SplineBlocks { SplineBlock blocks[]; };
layout(location = 0) out vec3 world_position;
layout(location = 1) out vec3 world_normal;
layout(location = 2) out float along;      // the strip's texture u at this point (ribbon_spline.vert o1.x)
layout(location = 3) out float fade;       // TU3's clip fade (ribbon_spline.vert)
layout(location = 4) flat out uint texture_id;
layout(location = 5) out vec3 view;        // toward the camera (host_tube[2].xyz)
layout(location = 6) flat out float intensity; // the ribbon's front intensity (i_intensity.x)
layout(location = 7) flat out float bloom;     // the bloom's strength (host_tube[3].x)
layout(location = 8) flat out vec4 colour_override; // none here (a neon path's own colour: neon_path.vert)

const int kSides = 16;  // quads round the tube (tubes_vertex_count in vk_renderer.cpp)
const int kCap = 4;     // rings in each end cap
const float kGlowScale = 4.0; // the bloom shell's radius / the tube's

float sat_div(float a, float b) {
    if (b == 0.0) return a > 0.0 ? 1.0 : 0.0;
    return clamp(a * (1.0 / b), 0.0, 1.0);
}

void main() {
    const uint b = pc.block >> 2u;
    const vec4 m0 = blocks[b].mat_world[0], m1 = blocks[b].mat_world[1], m2 = blocks[b].mat_world[2];
    const vec4 tube = blocks[b].host_tube[0], range = blocks[b].host_tube[1];
    const int rings = max(int(range.z), 2);
    // vertex -> quad -> (ring row, side) and the quad's corner (two triangles: 0 1 2, 0 2 3)
    const int quad = gl_VertexIndex / 6, corner = gl_VertexIndex % 6;
    const ivec2 corners[6] = ivec2[6](ivec2(0, 0), ivec2(1, 0), ivec2(1, 1), ivec2(0, 0), ivec2(1, 1), ivec2(0, 1));
    const int q = quad / kSides + corners[corner].x;
    const int side = quad % kSides + corners[corner].y;
    float x, cap = 0.0; // cap: the end cap's quarter turn, -1 .. 1 (0 = the tube's own ring)
    if (q < kCap) { x = range.x; cap = -float(kCap - q) / float(kCap); }
    else if (q < kCap + rings) x = mix(range.x, range.y, float(q - kCap) / float(rings - 1));
    else { x = range.y; cap = float(q - (kCap + rings - 1)) / float(kCap); }
    // the curve point and its tangent (the B-spline basis and its derivative; x 6 as in spline_defaultVS)
    const int a0 = clamp(int(floor(x)), 0, 138);
    const float t = x - float(a0), s = 1.0 - t, t2 = t * t, t3 = t2 * t;
    const vec4 w = vec4(s * s * s, 3.0 * t3 - 6.0 * t2 + 4.0, -3.0 * t3 + 3.0 * t2 + 3.0 * t + 1.0, t3) * (1.0 / 6.0);
    const vec4 dw = vec4(-3.0 * s * s, 9.0 * t2 - 12.0 * t, -9.0 * t2 + 6.0 * t + 3.0, 3.0 * t2) * (1.0 / 6.0);
    const vec4 c0 = blocks[b].cp[a0], c1 = blocks[b].cp[a0 + 1], c2 = blocks[b].cp[a0 + 2], c3 = blocks[b].cp[a0 + 3];
    const vec4 local = w.x * c0 + w.y * c1 + w.z * c2 + w.w * c3;
    const vec4 dlocal = vec4((dw.x * c0 + dw.y * c1 + dw.z * c2 + dw.w * c3).xyz, 0.0);
    const vec3 p = vec3(dot(local, m0), dot(local, m1), dot(local, m2));
    vec3 tangent = vec3(dot(dlocal, m0), dot(dlocal, m1), dot(dlocal, m2));
    tangent = dot(tangent, tangent) > 1e-12 ? normalize(tangent) : vec3(0.0, 1.0, 0.0);
    vec3 plane = tube.xyz;
    if (abs(dot(plane, tangent)) > 0.97) plane = abs(tangent.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    const vec3 across = normalize(cross(tangent, plane));
    const vec3 up = cross(across, tangent);
    const float angle = 6.28318530718 * float(side) / float(kSides);
    const vec3 ring = cos(angle) * across + sin(angle) * up;
    const float turn = 1.57079632679 * cap; // the cap closes over the end along -tangent (start) / +tangent (end)
    const vec3 n = cos(turn) * ring + sin(turn) * tangent;
    world_position = p + tube.w * (pc.program == 1u ? kGlowScale : 1.0) * n;
    world_normal = n;
    const vec4 clip = pc.view_projection * vec4(world_position, 1.0);
    gl_Position = clip;
    const vec4 c = blocks[b].clip_values;
    const float z_clip = clip.w - pc.view_projection[3][2];
    fade = min(1.0 - sat_div(z_clip - c.z, c.w), sat_div(z_clip - c.x, c.y));
    along = x;
    texture_id = floatBitsToUint(range.w);
    view = blocks[b].host_tube[2].xyz - world_position;
    intensity = blocks[b].host_tube[2].w;
    bloom = blocks[b].host_tube[3].x;
    colour_override = vec4(0.0);
}
