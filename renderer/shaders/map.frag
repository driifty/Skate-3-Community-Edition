#version 450
#extension GL_EXT_nonuniform_qualifier : require
// BASIC APPROXIMATION, not Skate 3 shading: (albedo over-composited with the
// embedded decal by decal alpha) x lightmap x exposure, in the textures' stored
// (gamma) space. No normal/detail maps, specular, reflections, macro overlay,
// fog, tone curve or original shader families. Replaced once the original
// Xenos shaders are translated (docs/rendering/SHADER_RECOVERY.md).
layout(set = 0, binding = 0) uniform sampler2D textures[];
// Two uvec4 per material: [albedo, lightmap, alpha mode, cutoff bits], [decal, normal, specular, flags].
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
layout(location = 3) in vec2 decal_uv;
layout(location = 0) out vec4 out_colour;

const uint VIEW_LIT = 0u, VIEW_ALBEDO = 1u, VIEW_LIGHTMAP = 2u, VIEW_MATERIAL = 3u, VIEW_DECAL = 4u;
const uint FLAG_DECAL_CLAMP = 1u;

uint hash(uint x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16; return x;
}

void main() {
    uvec4 m = materials[2u * material];
    uvec4 m2 = materials[2u * material + 1u];
    // Sample before any discard so implicit derivatives stay in uniform control flow.
    vec4 albedo = texture(textures[nonuniformEXT(m.x)], uv);      // id 0 = white
    vec3 lightmap = texture(textures[nonuniformEXT(m.y)], lightmap_uv).rgb;
    vec2 duv = (m2.w & FLAG_DECAL_CLAMP) != 0u ? clamp(decal_uv, 0.0, 1.0) : decal_uv;
    vec4 decal = texture(textures[nonuniformEXT(m2.x)], duv);
    if (m.z == 1u && albedo.a < uintBitsToFloat(m.w)) discard;

    float exposure = uintBitsToFloat(pc.extra.y);
    if (m.y == 0u) lightmap = vec3(1.0 / max(exposure, 1e-3)); // no lightmap: show albedo as-is
    bool has_decal = m2.x != 0u;
    // RECOVERED from the original decalenvironment_defaultPS (translated disassembly):
    // base = lerp(diffuse.rgb^2, decal.rgb^2, decal.a), i.e. the blend happens in
    // squared ("linear") space with the decal's own alpha. The rest of this shader is
    // still the basic stand-in, so convert back with sqrt for the gamma-space product below.
    vec3 base = has_decal ? sqrt(mix(albedo.rgb * albedo.rgb, decal.rgb * decal.rgb, decal.a)) : albedo.rgb;
    vec3 colour;
    if (pc.mode.x == VIEW_ALBEDO) colour = albedo.rgb;
    else if (pc.mode.x == VIEW_LIGHTMAP) colour = m.y != 0u ? lightmap : vec3(1.0, 0.0, 1.0);
    else if (pc.mode.x == VIEW_MATERIAL) {
        uint h = hash(material * 0x9e3779b9u);
        colour = vec3(h & 255u, (h >> 8) & 255u, (h >> 16) & 255u) / 255.0;
    } else if (pc.mode.x == VIEW_DECAL)
        colour = has_decal ? mix(vec3(0.15), decal.rgb, decal.a) : vec3(0.15);
    else colour = base * lightmap * exposure;
    out_colour = vec4(min(colour, vec3(1.0)), m.z == 2u ? albedo.a : 1.0);
}
