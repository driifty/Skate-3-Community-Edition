#pragma once
#include "skate3/assets/skate_map.hpp"
namespace skate3::assets {
// Fingerprint the converted geometry this private correction applies to.
std::uint64_t world_frame_fingerprint(const SkateMap&);
// S3FRAME2: validates the entire sidecar before applying original RX2 frames.
std::size_t apply_world_frames(SkateMap&,std::span<const std::uint8_t>);
std::size_t load_world_frames(SkateMap&,const std::filesystem::path&);
}
