#pragma once
#include "skate3/collision.hpp"
#include "skate3/render/collision_mesh.hpp"
#include <cstdint>
#include <vector>

// Diagnostic line geometry: world axes, authored spawn marker and bounds.
// Colours: X red, Y green, Z blue; spawn heading arrow yellow; bounds grey.
namespace skate3::render {

struct LineVertex {
    float position[3];
    std::uint32_t rgba; // R in the low byte (VK_FORMAT_R8G8B8A8_UNORM)
};
static_assert(sizeof(LineVertex) == 16);

void append_axes(std::vector<LineVertex>&, Vec3 origin, float length);
// Post from the spawn up `post_height`, local axes, and a heading arrow using
// heading_forward(heading) (Rust-reference convention, unverified for TU3).
void append_spawn_marker(std::vector<LineVertex>&, Vec3 spawn, float heading, float size);
void append_bounds(std::vector<LineVertex>&, const Bounds&);

} // namespace skate3::render
