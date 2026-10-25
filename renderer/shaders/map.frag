#version 450
#extension GL_EXT_nonuniform_qualifier : require
// BASIC APPROXIMATION, not Skate 3 shading: albedo x lightmap x exposure in the
// textures' stored (gamma) space, with partial reference glass/decal families.
// No normal-map lighting, direct specular, fog or original HDR tone curve.
// Replaced once the original Xenos
// shaders are translated (see docs/rendering/README.md).
layout(set = 0, binding = 0) uniform texture2D textures[];
struct Material { uvec4 base; uvec4 decal; uvec4 glass; };
layout(set = 0, binding = 1, std430) readonly buffer Materials { Material materials[]; };
layout(set = 0, binding = 2) uniform sampler samplers[5];
layout(set = 0, binding = 3) uniform textureCube environment_maps[];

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
layout(location = 0) out vec4 out_colour;

const uint VIEW_LIT = 0u, VIEW_ALBEDO = 1u, VIEW_LIGHTMAP = 2u, VIEW_MATERIAL = 3u;

uint hash(uint x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16; return x;
}

void main() {
    uvec4 m = materials[material].base; // x albedo id, y lightmap id, z alpha mode, w cutoff bits
    uvec4 d = materials[material].decal; // texture, UV set, sampler, family
    uvec4 g = materials[material].glass; // cube slot, specular texture, two-sided, reserved
    // Sample before any discard so implicit derivatives stay in uniform control flow.
    vec4 albedo = texture(sampler2D(textures[nonuniformEXT(m.x)], samplers[0]), uv); // id 0 = white
    // Atlas cells must not wrap or blend with neighbouring cells through
    // generated/aniso mip chains. Matches the existing recomp's recorded fetch.
    vec3 lightmap = textureLod(sampler2D(textures[nonuniformEXT(m.y)], samplers[4]), lightmap_uv, 0.0).rgb;
    vec2 art_uv = d.y == 0u ? uv : (d.y == 1u ? lightmap_uv : decal_uv);
    vec4 art = texture(sampler2D(textures[nonuniformEXT(d.x)], samplers[nonuniformEXT(d.z)]), art_uv);
    if (d.x != 0u && pc.extra.z != 0u) {
        // Families 3/4: the reference retail shader mixes squared texels by
        // authored alpha before lighting. Return to this viewer's stored-gamma
        // space; the rest of its lighting remains a basic approximation.
        albedo.rgb = sqrt(mix(albedo.rgb * albedo.rgb, art.rgb * art.rgb, art.a));
    }
    if (m.z == 1u && albedo.a < uintBitsToFloat(m.w)) discard;

    float exposure = uintBitsToFloat(pc.extra.y);
    if (m.y == 0u) lightmap = vec3(1.0 / max(exposure, 1e-3)); // no lightmap: show albedo as-is
    vec3 lit = albedo.rgb * lightmap * exposure;
    float alpha = m.z == 2u ? albedo.a : 1.0;
    // Partial family response from the existing retail reference. This is not
    // the complete Xenos shader: normal/specular sunlight, fog and HDR remain absent.
    vec3 n = normalize(world_normal);
    vec3 vd = normalize(pc.camera_position.xyz - world_position);
    vec3 reflected = reflect(vd, n);
    vec3 cube_direction = vec3(-reflected.x, -reflected.y, reflected.z);
    vec3 cube = texture(samplerCube(environment_maps[nonuniformEXT(g.x)], samplers[3]), cube_direction,
                        log2(float(pc.extra.x) / 640.0)).rgb;
    vec3 masks = texture(sampler2D(textures[nonuniformEXT(g.y)], samplers[0]), uv).rgb;
    if (pc.extra.w != 0u && (d.w == 13u || d.w == 16u)) {
        if (g.z == 0u && !gl_FrontFacing) discard;
        vec3 linear_light = albedo.rgb * albedo.rgb * lightmap * lightmap * albedo.a;
        if (d.w == 13u && g.x != 0u && g.y != 0u) {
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
    } else colour = lit;
    out_colour = vec4(min(colour, vec3(1.0)), alpha);
}
