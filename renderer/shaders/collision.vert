#version 450
// Diagnostic collision view. Non-indexed draw: gl_VertexIndex = 3*triangle + corner.
layout(location = 0) in vec3 in_position;   // authored world space, unchanged
layout(location = 1) in uvec3 in_ids;       // surface|group<<16, mesh|flags<<16, edges

layout(push_constant) uniform Push {
    mat4 view_projection;
    vec4 camera_position;
    uvec4 mode;   // x colour mode, y wire mode, z picked triangle, w filter kind
    uvec4 extra;  // x filter value
} pc;

layout(location = 0) out vec3 camera_relative;
layout(location = 1) out vec3 barycentric;
layout(location = 2) flat out uvec3 ids;
layout(location = 3) flat out uint triangle;

void main() {
    gl_Position = pc.view_projection * vec4(in_position, 1.0);
    camera_relative = in_position - pc.camera_position.xyz;
    uint corner = uint(gl_VertexIndex) % 3u;
    barycentric = vec3(corner == 0u, corner == 1u, corner == 2u);
    ids = in_ids;
    triangle = uint(gl_VertexIndex) / 3u;
}
