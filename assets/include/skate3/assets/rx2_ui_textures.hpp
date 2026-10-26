#pragma once
#include "skate3/assets/skate_map.hpp"
#include <cstdint>
#include <span>
#include <vector>
namespace skate3::assets {
// Decode original Xenos DXT5 UI textures (format 20) to RGBA8 mip 0.
std::vector<SkateTexture> decode_rx2_ui_textures(std::span<const std::uint8_t> rx2,
                                                  std::string source_name = {});
}
