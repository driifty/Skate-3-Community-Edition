#version 450
// SPDX-License-Identifier: GPL-3.0-only
// HOST (Graphics Overhaul's Neon Indicators, the Skater Trail mod; not TU3): a neon path (render/ui.hpp NeonPath), the tube vk_renderer.cpp
// built round its centre line on the CPU (the surface point, its outward normal, the parameters), shaded by ribbon_tube.frag as the
// location ribbons' tubes are. pc.program 1: the bloom pass, the same tube kGlowScale times as wide.
layout(location = 0) in vec3 in_position; // on the tube's surface
layout(location = 1) in vec3 in_normal;   // outward
layout(location = 2) in vec4 in_params;   // x along (m), y fade, z the radius here, w intensity
layout(location = 3) in vec4 in_colour;   // the path's own colour (w > 0), else its texture's
layout(location = 4) in uint in_texture;
layout(push_constant) uniform NeonPush { mat4 view_projection; uint sampler_id; uint program; uint mask; uint pad; vec4 tint; vec4 camera; } pc;
layout(location = 0) out vec3 world_position;
layout(location = 1) out vec3 world_normal;
layout(location = 2) out float along;
layout(location = 3) out float fade;
layout(location = 4) flat out uint texture_id;
layout(location = 5) out vec3 view;
layout(location = 6) flat out float intensity;
layout(location = 7) flat out float bloom;
layout(location = 8) flat out vec4 colour_override;

const float kGlowScale = 4.0; // as ribbon_tube.vert

void main() {
    vec3 p = in_position;
    if (pc.program == 1u) p += in_normal * in_params.z * (kGlowScale - 1.0); // the axis + normal x radius x kGlowScale
    world_position = p;
    world_normal = in_normal;
    along = in_params.x;
    fade = in_params.y;
    texture_id = in_texture;
    view = pc.camera.xyz - p;
    intensity = in_params.w;
    bloom = pc.camera.w;
    colour_override = in_colour;
    gl_Position = pc.view_projection * vec4(p, 1.0);
}
