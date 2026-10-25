#pragma once
#include "skate3/assets/skate_map.hpp"
#include "skate3/render/collision_mesh.hpp"
#include <cstdint>
#include <span>
#include <vector>

// CPU-side preparation of visual map geometry for the GPU. Positions, UVs and
// indices are passed through untouched (authored space, see COORDINATES.md).
namespace skate3::render {

// One entry per material, index = the vertex's one-based material id; entry 0
// is an unused default. Texture ids are the package's one-based ids, which the
// renderer uses directly as descriptor indices (slot 0 = 1x1 white).
struct VisualMaterial {
    std::uint32_t albedo{};
    std::uint32_t lightmap{};    // "indirect" slot, sampled with abs(lightmap_uv)
    std::uint32_t alpha_mode{};  // 0 opaque, 1 alpha test, 2 alpha blend
    float alpha_cutoff = 0.5f;
    std::uint32_t decal{};
    std::uint32_t decal_uv{};
    std::uint32_t decal_sampler{}; // bit 0 clamp U, bit 1 clamp V
    std::uint32_t family{};
    std::uint32_t environment{}; // one-based index in environment_textures, 0 absent
    std::uint32_t specular{};
    std::uint32_t two_sided{}, reserved{};
};
static_assert(sizeof(VisualMaterial) == 48);

struct VisualMapData {
    std::span<const assets::SkateVertex> vertices; // borrowed from the SkateMap
    std::vector<std::uint32_t> opaque_indices;     // alpha modes 0 and 1, original order
    std::vector<std::uint32_t> blend_indices;      // alpha mode 2, original order
    std::vector<VisualMaterial> materials;
    std::vector<std::uint32_t> environment_textures; // original texture IDs; only complete six-face cubes
    Bounds bounds;
};

VisualMapData build_visual_map(const assets::SkateMap&);

struct BlendTriangle { std::array<std::uint32_t,3> indices; Vec3 centre; };
std::vector<BlendTriangle> build_blend_triangles(const VisualMapData&);
// Presentation approximation: stable far-to-near clip-W order, never a native scheduler claim.
std::vector<std::uint32_t> sort_blend_triangles(std::span<const BlendTriangle>, const std::array<float,16>& view_projection);

} // namespace skate3::render
