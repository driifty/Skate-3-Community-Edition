// TU3 camera fat-line world query (Rust: skate-game/src/camera/world_query.rs over skate-core triangle_query / triangle_sweep*).
// A line segment of the given radius is swept against every candidate world triangle (thin ray when the radius is 0, otherwise the
// rounded-triangle sweep: face, vertex/edge feature walk). The first lowest-fraction hit in triangle order wins.
#pragma once
#include "skate3/collision.hpp"
#include <optional>

namespace skate3::research {
struct FatLineHit {
    float fraction = 0.f;   // 0..1 along start -> end
    Vec3 position{}, normal{};
    std::uint32_t triangle = 0;
};
// Plain-float port of the recovered dispatcher (82ADF5D8): thin_triangle, sweep (82ADEB70), closest feature (82ADE8B8), feature walk
// (82ADF008..82ADF5BC) and the sphere/cylinder roots (82ADDB48/82ADA3E0).
std::optional<FatLineHit> fat_line_query(const CollisionWorld& world, Vec3 start, Vec3 end, float radius);
// The single-triangle kernel (testable without a world); `hit` receives fraction/position/normal on success.
bool triangle_segment(FatLineHit& hit, Vec3 start, Vec3 direction, const std::array<Vec3, 3>& vertices, float line_radius, float triangle_fatness);
} // namespace skate3::research
