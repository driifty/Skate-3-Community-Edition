#version 450
// ==== optimize ==== HOST: the world's depth pre-pass (vk_renderer.cpp, SKATE3_DEPTH_PREPASS). Drawn with the world opaque pass's own
// vertex shader and ranges, colour writes off, depth write on, GREATER_OR_EQUAL (reverse-Z): afterwards the depth buffer holds the
// nearest opaque surface, so the world pass that follows (same test, ties pass) shades each covered pixel once instead of once per
// overlapping triangle. The picture is unchanged: with GREATER_OR_EQUAL the last of several equal depths wins with or without the
// pre-pass, and a fragment the pre-pass rejects would have been painted over. Only plain opaque materials write here; every material
// whose map.frag can discard (alpha test, dithered fade, DMO ghost / park item techniques, water planes) or that sits at the far
// plane (the sky) is left to the world pass alone, so its own depth test is what it was.
layout(set = 0, binding = 1, std430) readonly buffer Materials { uvec4 materials[]; };
layout(location = 2) flat in uint material;
layout(location = 11) in vec2 native_uv2;

const uint FLAG_WATER_SURFACE = 1u << 27;

void main() {
    const uvec4 m = materials[3u * material];
    const uvec4 m2 = materials[3u * material + 1u];
    const bool park_item = native_uv2.y > 255.5;       // a live skate.Park prop's item technique (map.frag park_technique)
    const bool sky = (m2.w & 128u) != 0u;
    const bool water = (m2.w & FLAG_WATER_SURFACE) != 0u;
    const bool look = ((m2.w >> 16) & 255u) != 0u;     // a living-world look slot (map.frag's dithered fade)
    if (m.z != 0u || park_item || sky || water || look) discard;
}
