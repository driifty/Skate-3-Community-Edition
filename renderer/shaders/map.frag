#version 450
#extension GL_EXT_nonuniform_qualifier : require
// BASIC APPROXIMATION, not Skate 3 shading: (albedo over-composited with the
// embedded decal by decal alpha) x lightmap x exposure, in the textures' stored
// (gamma) space, plus a partial family-13/16 glass response from the existing
// retail reference (docs/rendering/GLASS.md). No normal/detail maps, direct
// specular, macro overlay, fog or tone curve. Replaced once the original
// Xenos shaders are translated (docs/rendering/SHADER_RECOVERY.md).
layout(set = 0, binding = 0) uniform texture2D textures[];
// Three uvec4 per material: [albedo, lightmap, alpha mode, cutoff bits],
// [decal, normal, specular, flags], [family, environment cube, reserved, reserved].
layout(set = 0, binding = 1, std430) readonly buffer Materials { uvec4 materials[]; };
// 0 repeat trilinear aniso (base/decal/specular), 1 lightmap clamp bilinear mip 0, 2 environment cube.
layout(set = 0, binding = 2) uniform sampler samplers[3];
layout(set = 0, binding = 3) uniform textureCube environment_maps[]; // [0] = white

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
layout(location = 4) in vec3 world_position;
layout(location = 5) in vec3 world_normal;
layout(location = 6) in vec4 world_tangent;
layout(location = 0) out vec4 out_colour;

const uint VIEW_LIT = 0u, VIEW_ALBEDO = 1u, VIEW_LIGHTMAP = 2u, VIEW_MATERIAL = 3u, VIEW_DECAL = 4u;
const uint FLAG_DECAL_CLAMP = 1u, FLAG_TWO_SIDED = 4u, FLAG_DYNAMIC_LIT = 8u;

uint hash(uint x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16; return x;
}

void main() {
    uvec4 m = materials[3u * material];
    uvec4 m2 = materials[3u * material + 1u];
    uvec4 m3 = materials[3u * material + 2u];
    // Sample before any discard so implicit derivatives stay in uniform control flow.
    vec4 albedo = texture(sampler2D(textures[nonuniformEXT(m.x)], samplers[0]), uv); // id 0 = white
    // Lightmap atlas cells must not wrap or blend with neighbouring cells through
    // generated/anisotropic mips: the existing recomp's scene.hlsl records this
    // fetch as clamped, bilinear, mip 0 (canopy/awning brightness mismatch).
    vec3 lightmap = textureLod(sampler2D(textures[nonuniformEXT(m.y)], samplers[1]), lightmap_uv, 0.0).rgb;
    vec2 duv = (m2.w & FLAG_DECAL_CLAMP) != 0u ? clamp(decal_uv, 0.0, 1.0) : decal_uv;
    vec4 decal = texture(sampler2D(textures[nonuniformEXT(m2.x)], samplers[0]), duv);
    vec3 masks = texture(sampler2D(textures[nonuniformEXT(m2.z)], samplers[0]), uv).rgb;
    // Skater/board maps (dynamic path): slot 0 is white, so absence is handled by the ids.
    vec3 normal_texel = texture(sampler2D(textures[nonuniformEXT(m2.y)], samplers[0]), uv).rgb;
    // Reference cube lookup negates x and y of the reflection (retail_world.wgsl);
    // mip bias follows the reference's resolution-dependent log2(width / 640).
    vec3 n = normalize(world_normal);
    vec3 to_camera = normalize(pc.camera_position.xyz - world_position);
    vec3 reflected = reflect(to_camera, n);
    vec3 cube = texture(samplerCube(environment_maps[nonuniformEXT(m3.y)], samplers[2]),
                        vec3(-reflected.x, -reflected.y, reflected.z), log2(float(pc.extra.x) / 640.0)).rgb;
    if (m.z == 1u && albedo.a < uintBitsToFloat(m.w)) discard;
    bool glass = pc.extra.w != 0u && (m3.x == 13u || m3.x == 16u);
    // Culling is off in the pipeline; one-sided glass drops back faces here.
    if (glass && (m2.w & FLAG_TWO_SIDED) == 0u && !gl_FrontFacing) discard;

    float exposure = uintBitsToFloat(pc.extra.y);
    if (m.y == 0u) lightmap = vec3(1.0 / max(exposure, 1e-3)); // no lightmap: show albedo as-is
    bool has_decal = m2.x != 0u;
    // RECOVERED from the original decalenvironment_defaultPS (translated disassembly):
    // base = lerp(diffuse.rgb^2, decal.rgb^2, decal.a), i.e. the blend happens in
    // squared ("linear") space with the decal's own alpha. The rest of this shader is
    // still the basic stand-in, so convert back with sqrt for the gamma-space product below.
    vec3 base = has_decal ? sqrt(mix(albedo.rgb * albedo.rgb, decal.rgb * decal.rgb, decal.a)) : albedo.rgb;
    vec3 lit = base * lightmap * exposure;
    if ((m2.w & FLAG_DYNAMIC_LIT) != 0u) {
        // HOST presentation stand-in for the unrecovered Xenos character shader:
        // tangent-space normal map, hemisphere sky/ground ambient, one sun and a
        // roughness-scaled Blinn highlight. Constants are display choices, not retail data.
        vec3 nn = n;
        if (m2.y != 0u && dot(world_tangent.xyz, world_tangent.xyz) > 1e-4) {
            vec3 t = normalize(world_tangent.xyz - nn * dot(nn, world_tangent.xyz));
            vec3 b = cross(nn, t) * (world_tangent.w < 0.0 ? -1.0 : 1.0);
            vec3 tn = normal_texel * 2.0 - 1.0;
            nn = normalize(t * tn.x + b * tn.y + nn * tn.z);
        }
        if (!gl_FrontFacing) nn = -nn;
        const vec3 sun_dir = normalize(vec3(0.35, 0.85, 0.40));
        const vec3 sun = vec3(1.0, 0.96, 0.88) * 0.72;
        vec3 ambient = mix(vec3(0.30, 0.27, 0.22), vec3(0.52, 0.58, 0.68), nn.y * 0.5 + 0.5);
        float ndl = max(dot(nn, sun_dir), 0.0);
        float roughness = m2.z != 0u ? masks.r : 0.75;
        vec3 h = normalize(sun_dir + to_camera);
        float gloss = mix(12.0, 96.0, 1.0 - roughness);
        float spec = pow(max(dot(nn, h), 0.0), gloss) * 0.35 * (1.0 - roughness) * (1.0 - roughness) * ndl;
        lit = (base * (ambient + sun * ndl) + sun * spec) * exposure;
    }
    float alpha = m.z == 2u ? albedo.a : 1.0;
    if (glass) {
        // Partial family 13/16 response from the existing retail reference:
        // alpha-scaled lightmapped diffuse in squared space, alpha-squared output.
        // Family 13 adds the environment reflection, gated by the specular B mask
        // and lightmap green. Not the complete Xenos shader.
        vec3 linear_light = base * base * lightmap * lightmap * albedo.a;
        if (m3.x == 13u && m3.y != 0u && m2.z != 0u) {
            float rl = 0.3 * clamp(4.0 * masks.z - 2.6, 0.0, 1.0);
            float lum = lightmap.g * lightmap.g + rl * (1.0 - lightmap.g * lightmap.g);
            linear_light += cube * lum * masks.z * 1.5;
        }
        lit = sqrt(max(linear_light, vec3(0.0))) * exposure;
        if (m.z == 2u) alpha = albedo.a * albedo.a;
    }
    vec3 colour;
    if (pc.mode.x == VIEW_ALBEDO) colour = albedo.rgb;
    else if (pc.mode.x == VIEW_LIGHTMAP) colour = m.y != 0u ? lightmap : vec3(1.0, 0.0, 1.0);
    else if (pc.mode.x == VIEW_MATERIAL) {
        uint h = hash(material * 0x9e3779b9u);
        colour = vec3(h & 255u, (h >> 8) & 255u, (h >> 16) & 255u) / 255.0;
    } else if (pc.mode.x == VIEW_DECAL)
        colour = has_decal ? mix(vec3(0.15), decal.rgb, decal.a) : vec3(0.15);
    else colour = lit;
    out_colour = vec4(min(colour, vec3(1.0)), alpha);
}
