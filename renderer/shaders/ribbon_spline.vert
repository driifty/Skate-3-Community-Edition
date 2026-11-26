#version 450
// skate.Park location ribbons: TU3's own vertex program spline_defaultVS (shaders_final.big, 135 dwords, ucode fnv1a64 13f13446e37b615c;
// listing from skate3_xenos_translate; RECOVERED, research/park_editor/remaining.md 6.3.2), fed by SplineIndicator::Render 0x827B2200:
// stream 0 = the Spline's 12-byte vertices (x = segment + t, y = the texture u, z = the strip side 0 / 1), drawn as one triangle strip;
// c4..c6 i_matWorld (the transposed location matrix), c7..c148 i_cp (one 142-entry chunk), c149 i_intensity, c150 i_clipvalues,
// c151..c152 i_spline_pos_offset (the pair of this strip), c254 = (1/6, 0, 4, 1), c255 = (-1, -3, 3, -6).
// Each output is the uniform cubic B-spline of i_cp[a0 .. a0 + 3] (a0 = floor(x), t = frac(x); x + 71 reads the copy 71 entries up),
// transformed by i_matWorld (dp4: the control points carry w = 1), plus i_matWorld . i_spline_pos_offset[trunc(z)] (w = 0), then g_matVP;
// o0 = i_intensity, o1 = (y, z, fade) with fade = min(1 - sat((z_clip - clip.z) / clip.w), sat((z_clip - clip.x) / clip.y)).
// HOST: g_matVP is the port's view-projection (Vulkan clip, reverse-Z, infinite far plane), so TU3's clip-space z (D3D: (d - near) * far /
// (far - near), the far plane of TU3's camera NOT FOUND) is taken as d - near with the port's near plane (view_projection[3][2]);
// the interpolants go to ribbon_spline.frag as before (colour.r / .g = i_intensity.x / .y, colour.a = fade, uv = o1.xy).
layout(location = 0) in vec3 in_position; // RibbonVertex::position (its uv / colour are not fetched)
layout(location = 3) in uint in_texture;
struct SplineBlock {
    vec4 mat_world[3];
    vec4 intensity;
    vec4 clip_values;
    vec4 pos_offset[6];
    vec4 cp[142];
    vec4 host_tube[4]; // HOST: Neon Indicators (ribbon_tube.vert); not read here
};
layout(std430, set = 2, binding = 0) readonly buffer SplineBlocks { SplineBlock blocks[]; };
layout(push_constant) uniform RibbonPush { mat4 view_projection; uint sampler_id; uint program; uint mask; uint block; } pc;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 colour;
layout(location = 2) flat out uint texture_id;

float sat_div(float a, float b) { // mul_sat with a reciprocal: Xenos rcp(0) = +inf, 0 * inf = 0
    if (b == 0.0) return a > 0.0 ? 1.0 : 0.0;
    return clamp(a * (1.0 / b), 0.0, 1.0);
}

void main() {
    uint b = pc.block >> 2u;
    uint strip = pc.block & 3u;
    vec4 m0 = blocks[b].mat_world[0], m1 = blocks[b].mat_world[1], m2 = blocks[b].mat_world[2];
    vec3 r1 = in_position;
    // maxasf: a0 = floor(x) (HOST: clamped to the chunk; Xenos clamps a0 to -256..255 and the strip never leaves the chunk)
    int a0 = clamp(int(floor(r1.x)), 0, 138);
    vec4 cp0 = blocks[b].cp[a0], cp1 = blocks[b].cp[a0 + 1], cp2 = blocks[b].cp[a0 + 2], cp3 = blocks[b].cp[a0 + 3];
    vec3 r3 = vec3(dot(cp3, m0), dot(cp3, m1), dot(cp3, m2));                          // dp4 c[10 + a0]
    vec4 r5 = vec4(dot(cp2, m1), dot(cp0, m1), dot(cp0, m0), dot(cp2, m0));             // dp4 c[9 / 7 + a0]
    vec2 r6 = vec2(dot(cp1, m0), dot(cp1, m1));                                        // dp4 c[8 + a0]
    vec3 r7 = vec3(dot(cp1, m2), dot(cp0, m2), dot(cp2, m2));
    float t = fract(r1.x);                                                             // frcs
    float t2 = t * t;                                                                  // muls
    float t3 = t2 * t;                                                                 // mul r1.w
    int side = clamp(int(trunc(r1.z)), 0, 1);                                          // truncs, maxas
    vec4 off = blocks[b].pos_offset[2u * strip + uint(side)];
    vec3 r2 = vec3(dot(off, m0), dot(off, m1), dot(off, m2));                          // dp4 c[151 + a0]
    vec4 r4a = vec4(t, t, t2, t2) * vec4(-3.0, 3.0, 3.0, -6.0);                        // mul r4, r0.xxyy, c255.yzzw
    // add r0.zw = r4.xy + 1; r4.xy = r0.zw + r4.z; r4.z = 4 + r4.w; mad r4.xyz += t3 * (-1, -3, 3)
    vec3 basis = vec3((r4a.x + 1.0) + r4a.z, (r4a.y + 1.0) + r4a.z, 4.0 + r4a.w) + t3 * vec3(-1.0, -3.0, 3.0);
    // basis = (b0, b2, b1) of the uniform cubic B-spline x 6; b3 = t3
    float x = r6.x * basis.z;                                                                // mul r0.x_z_, r6.xyyy, r4.zzzz
    float y = r6.y * basis.z;
    float z = r7.z * basis.y + r7.y * basis.x + r7.x * basis.z;                               // dp3 r0.w, r7.zyx, r4.yxz
    x = r5.z * basis.x + r5.w * basis.y + x;                                                 // dp2add r0.x, r5.zw, r4.xy, r0.x
    y = r5.y * basis.x + r5.x * basis.y + y;                                                 // dp2add r0.z, r5.yx, r4.xy, r0.z
    vec3 p = t3 * r3 + vec3(x, y, z);                                                        // mad r0.x_zw, r1.w, r3.xyyz, r0.xzzw
    p = p * (1.0 / 6.0) + r2;                                                                // mad r3.xyz, r0.xzww, c254.x, r2.xyz
    vec4 clip = pc.view_projection * vec4(p, 1.0);                                     // g_matVP (sge r3.w: w = 1)
    gl_Position = clip;
    vec4 c = blocks[b].clip_values;
    float z_clip = clip.w - pc.view_projection[3][2];                                  // HOST: TU3's clip z (see above)
    float fade = min(1.0 - sat_div(z_clip - c.z, c.w), sat_div(z_clip - c.x, c.y));
    uv = vec2(r1.y, r1.z);                                                                   // o1.xy
    vec4 intensity = blocks[b].intensity;                                              // o0
    colour = vec4(intensity.x, intensity.y, 0.0, fade);
    texture_id = in_texture;
}
