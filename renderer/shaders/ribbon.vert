#version 450
// World-space visual-indicator ribbons (follow trail). Position and UV per vertex, as the retail
// visualindicator_defaultVS (vfetch position + uv; i_matWorld * g_matVP); the world matrix is applied on the CPU.
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in vec4 in_colour;
layout(location = 3) in uint in_texture;
layout(push_constant) uniform RibbonPush { mat4 view_projection; uint sampler_id; } pc;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 colour;
layout(location = 2) flat out uint texture_id;
void main() {
    gl_Position = pc.view_projection * vec4(in_position, 1.0);
    uv = in_uv;
    colour = in_colour;
    texture_id = in_texture;
}
