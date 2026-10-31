#pragma once
#include "skate3/collision.hpp"
#include <cstdint>
#include <span>
#include <vector>

// Read-only conversion of a decoded CollisionAsset into GPU vertex data for the
// diagnostic collision view. Positions are copied verbatim (authored space);
// triangles are not welded, reordered, re-wound or filtered.
namespace skate3::render {

// Non-indexed: vertex 3*t+k is corner k of asset.triangles[t], so the shader
// recovers the triangle index and barycentric corner from gl_VertexIndex.
struct CollisionVertex {
    float position[3];
    std::uint32_t surface_group; // surface | group << 16
    std::uint32_t mesh_flags;    // mesh index (16 bits) | flags << 16
    std::uint32_t edges;         // edge byte k at bits 8k (raw, semantics undecoded)
};
static_assert(sizeof(CollisionVertex) == 24);

namespace vertex_flags {
inline constexpr std::uint32_t has_surface = 1u << 0;
inline constexpr std::uint32_t one_sided = 1u << 1;
inline constexpr std::uint32_t has_edges = 1u << 2;
} // namespace vertex_flags

struct Bounds {
    Vec3 minimum{}, maximum{};
    bool empty = true;
    void include(Vec3);
};

struct CollisionMeshData {
    std::vector<CollisionVertex> vertices;
    Bounds bounds;
    std::uint64_t one_sided_triangles{}, triangles_with_edges{}, triangles_with_surface{};
};

// Throws std::length_error if the mesh index cannot be packed into 16 bits.
CollisionMeshData build_collision_mesh(std::span<const Triangle>);

// Mesh names are optional diagnostic metadata (render-only scene collision has none).
const char* collision_mesh_label(const CollisionAsset&, std::uint32_t mesh) noexcept;

// Geometric normal of the authored corner order, (p1-p0) x (p2-p0), unnormalized.
// Reported for winding diagnostics only; front-face semantics are unverified.
Vec3 corner_order_normal(const Triangle&);

} // namespace skate3::render
