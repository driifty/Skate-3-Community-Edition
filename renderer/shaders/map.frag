#version 450
#extension GL_EXT_nonuniform_qualifier : require
// BASIC APPROXIMATION, not Skate 3 shading: albedo x lightmap x exposure in the
// textures' stored (gamma) space. No normal maps, specular, reflections, fog,
// tone curve or original shader families. Replaced once the original Xenos
// shaders are translated (see docs/rendering/README.md).
layout(set = 0, binding = 0) uniform sampler2D textures[];
layout(set = 0, binding = 1, std430) readonly buffer Materials { uvec4 materials[]; };

layout(push_constant) uniform Push {
    mat4 view_projection;
    vec4 camera_position;
    uvec4 mode;
    uvec4 extra;
} pc;

layout(location = 0) in vec2 uv;
layout(location = 1) in vec2 lightmap_uv;
layout(location = 2) flat in uint material;
layout(location = 0) out vec4 out_colour;

const uint VIEW_LIT = 0u, VIEW_ALBEDO = 1u, VIEW_LIGHTMAP = 2u, VIEW_MATERIAL = 3u;

uint hash(uint x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16; return x;
}

void main() {
    uvec4 m = materials[material]; // x albedo id, y lightmap id, z alpha mode, w cutoff bits
    // Sample before any discard so implicit derivatives stay in uniform control flow.
    vec4 albedo = texture(textures[nonuniformEXT(m.x)], uv);      // id 0 = white
    vec3 lightmap = texture(textures[nonuniformEXT(m.y)], lightmap_uv).rgb;
    if (m.z == 1u && albedo.a < uintBitsToFloat(m.w)) discard;

    float exposure = uintBitsToFloat(pc.extra.y);
    if (m.y == 0u) lightmap = vec3(1.0 / max(exposure, 1e-3)); // no lightmap: show albedo as-is
    vec3 colour;
    if (pc.mode.x == VIEW_ALBEDO) colour = albedo.rgb;
    else if (pc.mode.x == VIEW_LIGHTMAP) colour = m.y != 0u ? lightmap : vec3(1.0, 0.0, 1.0);
    else if (pc.mode.x == VIEW_MATERIAL) {
        uint h = hash(material * 0x9e3779b9u);
        colour = vec3(h & 255u, (h >> 8) & 255u, (h >> 16) & 255u) / 255.0;
    } else colour = albedo.rgb * lightmap * exposure;
    out_colour = vec4(min(colour, vec3(1.0)), m.z == 2u ? albedo.a : 1.0);
}
