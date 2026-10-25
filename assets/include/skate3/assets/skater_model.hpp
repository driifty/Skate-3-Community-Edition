#pragma once
#include "skate3/assets/skate_map.hpp"
#include <filesystem>

namespace skate3::assets {

struct SkaterMaterial {
    std::string name;
    std::uint32_t albedo{}; // one-based index into textures; 0 means white
    std::uint32_t alpha_mode{};
    float alpha_cutoff = 0.5f;
};

// Local renderer bundle produced from a GLB. It preserves mesh geometry,
// UVs, base-colour textures and alpha mode. Runtime skinning is not in v1.
struct SkaterModel {
    std::vector<SkateVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<SkaterMaterial> materials;
    std::vector<SkateTexture> textures;
};

SkaterModel load_skater_model(const std::filesystem::path&);

} // namespace skate3::assets
