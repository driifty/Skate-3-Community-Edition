#version 450
// TU3 `shadow` technique (0xBB34865D) of the alpha-tested caster effects (research/SHADOWS.md 10, RECOVERED, cull/techs.json):
// environmentparkalphatest (VS 83084A60) and alphatestdynamicobject (VS 8308472C) bind their `simpleVS`, which writes oPos = the part
// matrix and g_matVP applied to the position and o0.xy = the vertex's first UV unchanged. Here the vertices are world space already
// (the caster matrix = g_matVP of the cascade, as shadow_caster.vert); the UV and material go to shadow_caster_alpha.frag.
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec2 in_uv;
layout(location = 3) in uint in_material;
layout(push_constant) uniform Push { mat4 cascade; } pc;
layout(location = 0) out vec2 uv;
layout(location = 1) flat out uint material;
void main() {
    gl_Position = pc.cascade * vec4(in_position, 1.0);
    uv = in_uv;       // as map.vert: the converter's V flip and row flip cancel, sample as stored
    material = in_material;
}
