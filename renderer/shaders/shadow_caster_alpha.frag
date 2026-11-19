#version 450
#extension GL_EXT_nonuniform_qualifier : require
// TU3 `shadow` technique's pixel program of the alpha-tested casters (research/SHADOWS.md 10, RECOVERED from the shader bundle):
// environmentparkalphatest_shadowPS (83084A68) and alphatestdynamicobject_shadowPS (83084738) are the same 21-dword program:
//   tfetch2D r0._w__, r0.xy, tf3 (i_diffuse) ; subsc r0.x, -c255.x, -r0.y ; kill_gt r0, c255.yyyy, r0.xxxx
// with c255 = (0x3DF5C28F = 0.12, 0, 0, 0): the pixel is killed when 0 > alpha - 0.12. Its colour output is not written (blend state
// 8307DE88: colour write enable 0), so the caster pass keeps only the depth / stencil of the surviving pixels.
// i_diffuse = the material's diffuse (VisualMaterial albedo, materials[3 m].x). Sampler: TU3's shadow pass binds 8307E020 for fetch 3
// (sampler function 0x82CF15E0: wrap, anisotropic filter, linear mip, max anisotropy 4); HOST: the map's base sampler (repeat,
// trilinear, 8x anisotropic), the closest state the map descriptor set has.
layout(set = 0, binding = 0) uniform texture2D textures[];
layout(set = 0, binding = 1, std430) readonly buffer Materials { uvec4 materials[]; };
layout(set = 0, binding = 2) uniform sampler samplers[4];
layout(push_constant) uniform Push { layout(offset = 80) uint material_coverage; } pc;
layout(location = 0) in vec2 uv;
layout(location = 1) flat in uint material;
uint bank_word(uint bank, int word) {
    return packUnorm4x8(texelFetch(sampler2D(textures[nonuniformEXT(bank)], samplers[0]), ivec2(word, 0), 0));
}
void main() {
    const uvec4 m = materials[3u * material];
    if (pc.material_coverage == 0u) {
        const float alpha = texture(sampler2D(textures[nonuniformEXT(m.x)], samplers[0]), uv).a;
        if (alpha < uintBitsToFloat(0x3DF5C28Fu)) discard;
        return;
    }
    if (m.z == 0u) return;
    // The lamp pass uses the player's visible geometry, including masked hair cards.
    const bool hair = (materials[3u * material + 1u].w & 16u) != 0u;
    const uint bank = materials[3u * material + 2u].w;
    const uint hair_alpha = hair && bank != 0u ? bank_word(bank, 3) : 0u; // character material role i_alpha
    float alpha;
    if (hair_alpha != 0u) {
        const uint slot = bank - bank_word(bank, 6) + hair_alpha;
        alpha = texture(sampler2D(textures[nonuniformEXT(slot)], samplers[0]), uv).r;
    } else {
        alpha = texture(sampler2D(textures[nonuniformEXT(m.x)], samplers[0]), uv).a;
    }
    if (alpha < (m.z == 1u ? uintBitsToFloat(m.w) : 0.25)) discard;
}
