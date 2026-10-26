#version 450
// Visual map geometry from the converted .skate intermediate. Authored space, unchanged.
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in vec2 in_lightmap_uv;
layout(location = 3) in uint in_material;
layout(location = 4) in vec2 in_decal_uv;
layout(location = 5) in vec3 in_normal;
layout(location = 6) in vec4 in_tangent; // int8 frame: xyz tangent, w handedness (0 when absent)

layout(push_constant) uniform Push {
    mat4 view_projection;
    vec4 camera_position;
    uvec4 mode;   // x map view
    uvec4 extra;  // x render width, y exposure (float bits), w glass response
} pc;

layout(location = 0) out vec2 uv;
layout(location = 1) out vec2 lightmap_uv;
layout(location = 2) flat out uint material;
layout(location = 3) out vec2 decal_uv;
layout(location = 4) out vec3 world_position;
layout(location = 5) out vec3 world_normal;
layout(location = 6) out vec4 world_tangent;

void main() {
    gl_Position = pc.view_projection * vec4(in_position, 1.0);
    uv = in_uv;                        // writer's V flip and row flip cancel: sample as stored
    lightmap_uv = abs(in_lightmap_uv); // sign bits carry frame data (pipeline convention)
    decal_uv = in_decal_uv;            // third UV set (decal role)
    material = in_material;
    world_position = in_position;      // map geometry is authored in world space
    world_normal = in_normal;
    world_tangent = in_tangent;
}
