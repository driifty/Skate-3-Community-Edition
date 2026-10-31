#include "skate3/render/collision_mesh.hpp"
#include "skate3/render/camera.hpp"
#include <algorithm>
#include <stdexcept>

namespace skate3::render {

void Bounds::include(Vec3 p) {
    if (empty) {
        minimum = maximum = p;
        empty = false;
        return;
    }
    minimum = {std::min(minimum.x, p.x), std::min(minimum.y, p.y), std::min(minimum.z, p.z)};
    maximum = {std::max(maximum.x, p.x), std::max(maximum.y, p.y), std::max(maximum.z, p.z)};
}

CollisionMeshData build_collision_mesh(std::span<const Triangle> triangles) {
    CollisionMeshData out;
    out.vertices.reserve(triangles.size() * 3);
    for (const Triangle& t : triangles) {
        if (t.mesh > 0xffffu) throw std::length_error("collision mesh index does not fit the 16-bit vertex field");
        std::uint32_t flags = 0;
        if (t.has_surface) flags |= vertex_flags::has_surface, ++out.triangles_with_surface;
        if (t.one_sided) flags |= vertex_flags::one_sided, ++out.one_sided_triangles;
        if (t.has_edges) flags |= vertex_flags::has_edges, ++out.triangles_with_edges;
        const std::uint32_t surface_group = std::uint32_t{t.surface} | (std::uint32_t{t.group} << 16);
        const std::uint32_t mesh_flags = t.mesh | (flags << 16);
        const std::uint32_t edges = std::uint32_t{t.edges[0]} | (std::uint32_t{t.edges[1]} << 8) | (std::uint32_t{t.edges[2]} << 16);
        for (const Vec3& p : t.points) {
            out.vertices.push_back({{p.x, p.y, p.z}, surface_group, mesh_flags, edges});
            out.bounds.include(p);
        }
    }
    return out;
}

const char* collision_mesh_label(const CollisionAsset& asset, std::uint32_t mesh) noexcept {
    return mesh < asset.mesh_names.size() ? asset.mesh_names[mesh].c_str() : "unnamed";
}

Vec3 corner_order_normal(const Triangle& t) {
    return cross(t.points[1] - t.points[0], t.points[2] - t.points[0]);
}

} // namespace skate3::render
