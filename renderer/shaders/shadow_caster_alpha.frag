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
layout(location = 0) in vec2 uv;
layout(location = 1) flat in uint material;
void main() {
    const float alpha = texture(sampler2D(textures[nonuniformEXT(materials[3u * material].x)], samplers[0]), uv).a;
    if (0.0 > alpha - uintBitsToFloat(0x3DF5C28Fu)) discard;
}
