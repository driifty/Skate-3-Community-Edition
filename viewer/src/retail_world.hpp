#pragma once
#include "skate3/assets/skate_map.hpp"
namespace skate3::viewer {
assets::SkateTexture load_retail_colour_lut(const std::filesystem::path&,std::string_view,bool allow_shipped_candidate=false);
// Authored Attribulator material inputs for supported original world PS programs.
struct RetailWorldLighting {std::array<float,4> direction{},response{};float minimum{},backlit{}; bool has_water=false;std::array<std::array<std::array<float,4>,7>,30> water_frames{};};
RetailWorldLighting load_retail_world_materials(assets::SkateMap&,const std::filesystem::path&,std::string_view);
}
