#version 450
// Skate 3 CSM caster pass (TU3 827F82F8 -> 827FC8E8, research/SHADOWS.md): world-space
// skater/board vertices through one cascade's matrix. Depth and stencil only; the
// game's *_shadowPS colour output is not written by its depth-only pass.
layout(location = 0) in vec3 in_position;
layout(push_constant) uniform Push { mat4 cascade; } pc;
void main() { gl_Position = pc.cascade * vec4(in_position, 1.0); }
