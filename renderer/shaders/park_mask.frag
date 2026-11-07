#version 450
// skate.Park item states 2 / 5 (technique 0x14D5E4F4 `selectededges`) and 4 (technique 0x1202B885) of the park and DMO effects
// (0x82869008 / 0x827C1188 -> 0x827A5A78): both passes write stencil 128 (0x14D5E4F4: depth-stencil states 8307DDC0 = depth ALWAYS /
// no write and 8307DDC4 = LESSEQUAL; 0x1202B885: 8307DDB8 = ALWAYS + write and 8307DDBC = LESSEQUAL; stencil ALWAYS REPLACE 128), so
// the marked set is the item's whole silhouette whatever covers it. 0x14D5E4F4 is unculled (rasterizer 830782DC); 0x1202B885 uses
// the effect's rasterizer (pc.mode.x = 1: the back faces of the materials TU3 culls are dropped, as map.frag does). HOST: the port
// keeps that mark in a colour target (the value postfx_edgedetectstencilPS and blur_hBlurMaskedPS compare, 128 / 255).
layout(set = 0, binding = 1, std430) readonly buffer Materials { uvec4 materials[]; };
layout(push_constant) uniform Push { mat4 view_projection; vec4 camera_position; uvec4 mode; uvec4 extra; } pc;
layout(location = 2) flat in uint material;
layout(location = 0) out vec4 out_mark;
const uint FLAG_CULL_BACK = 1024u; // visual_material_flags::culls_back (map.frag)
void main() {
    if (pc.mode.x == 1u && (materials[3u * material + 1u].w & FLAG_CULL_BACK) != 0u && !gl_FrontFacing) discard;
    out_mark = vec4(128.0 / 255.0);
}
