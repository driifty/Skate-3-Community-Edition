#version 450
layout(location=0) in vec3 position;
layout(location=0) out vec3 world;
layout(push_constant) uniform Push { mat4 vp; vec4 centre_width; vec4 right_length; vec4 forward_strength; } pc;
void main() {
    world=position;
    gl_Position=pc.vp*vec4(position,1);
    // Render-only reverse-Z receiver bias, not collision geometry displacement.
    gl_Position.z+=0.0005*gl_Position.w;
}
