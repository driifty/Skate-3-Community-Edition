#version 450
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec4 in_colour;

layout(push_constant) uniform Push {
    mat4 view_projection;
    vec4 camera_position;
    uvec4 mode;
    uvec4 extra;
} pc;

layout(location = 0) out vec4 colour;

void main() {
    gl_Position = pc.view_projection * vec4(in_position, 1.0);
    colour = in_colour;
}
