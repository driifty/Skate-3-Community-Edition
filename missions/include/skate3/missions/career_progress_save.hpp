// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/missions/runtime.hpp"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>
namespace skate3::missions {
inline constexpr std::uint32_t career_progress_sidecar_version=1;
std::vector<std::uint8_t> encode_career_progress_sidecar(const CareerProgression::Snapshot&);
CareerProgression::Snapshot decode_career_progress_sidecar(std::span<const std::uint8_t>);
std::optional<CareerProgression::Snapshot> load_career_progress_sidecar(const std::filesystem::path&);
void save_career_progress_sidecar(const std::filesystem::path&,const CareerProgression::Snapshot&);
} // namespace skate3::missions
