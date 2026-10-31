#pragma once
#include "skate3/assets/skater_model.hpp"
#include <string_view>
namespace skate3::viewer {
void apply_character_scene_lighting(std::vector<assets::MaterialMap>&,const std::filesystem::path&,std::string_view location,float yaw);
// x/y/z + Y yaw in the converted DIST_CreateSakter set's coordinate space.
// Converted eye, target and equivalent host vertical FOV degrees; native projection uses FOV/90.
std::array<float,7> load_cas_room_camera(const std::filesystem::path&);
std::array<float,4> load_cas_room_placement(const std::filesystem::path&);
}
