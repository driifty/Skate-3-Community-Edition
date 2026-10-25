#pragma once
#include "skate3/assets/skate_map.hpp"
#include "skate3/assets/skater_model.hpp"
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
    // From the retail block's original role bindings (0 = absent).
    std::uint32_t decal{};       // sampled with the vertex decal UV set
    std::uint32_t normal{};
    std::uint32_t specular{};
    std::uint32_t flags{};       // VisualMaterialFlags
};
static_assert(sizeof(VisualMaterial) == 32);

namespace visual_material_flags {
inline constexpr std::uint32_t decal_clamp = 1u << 0;   // INFERRED by the Rust writer (non-tileable decals)
inline constexpr std::uint32_t decal_shader = 1u << 1;  // Attribulator name starts with "environment.decal"
} // namespace visual_material_flags

struct VisualMapData {
    std::vector<assets::SkateVertex> vertices;
    std::vector<std::uint32_t> opaque_indices;     // alpha modes 0 and 1, original order
    std::vector<std::uint32_t> blend_indices;      // alpha mode 2, original order
    std::vector<VisualMaterial> materials;
    Bounds bounds;
    std::uint32_t map_opaque_count{}, map_blend_count{};
    std::uint32_t actor_opaque_first{}, actor_opaque_count{};
    std::uint32_t actor_blend_first{}, actor_blend_count{};
    std::uint32_t board_opaque_first{}, board_opaque_count{};
    std::uint32_t board_blend_first{}, board_blend_count{};
};

VisualMapData build_visual_map(const assets::SkateMap&, const assets::SkaterModel* = nullptr);

} // namespace skate3::render
