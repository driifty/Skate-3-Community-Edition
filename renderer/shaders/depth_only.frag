#version 450
// SPDX-License-Identifier: GPL-3.0-only
// HOST ==== performance mode ==== the depth pre-pass (vk_renderer.cpp mp_depth_prepass): map_world.vert's invariant position into
// the scene depth, no colour. The world's opaque draw that follows passes at the same depth, so each visible pixel is shaded once.
void main() {}
