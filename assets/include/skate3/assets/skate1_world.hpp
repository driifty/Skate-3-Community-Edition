// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "skate3/assets/rx2_world.hpp"

namespace skate3::assets {

inline constexpr std::string_view kSkate1WorldStem = "SanVanelonaSkate1";
std::filesystem::path resolve_skate1_data(const std::filesystem::path& source);
std::optional<std::filesystem::path> find_skate1_data();

// Loose BAM stream from the Xbox 360 Skate (2007) preview.
struct Skate1WorldStats {
    std::size_t cells{};
    std::size_t slots{};
    std::size_t unique_assets{};
    std::size_t covered_low_cells{};
    std::size_t covered_low_models{};
    std::uint64_t bytes_read{};
};

// data_dir contains content/world/stream. The visitor receives the first copy
// of each asset in CMAP order and owns no bytes beyond the callback. The last
// argument is false for models used exclusively by low cells covered by high cells.
Skate1WorldStats visit_skate1_world(const std::filesystem::path& data_dir,
    const std::function<void(const AtocRecord&, std::span<const std::uint8_t>, bool include_model)>& visit);
Skate1WorldStats visit_skate1_world(const std::filesystem::path& data_dir,
    const std::function<void(const AtocRecord&, std::span<const std::uint8_t>, bool include_model)>& visit,
    std::uint32_t asset_types);

} // namespace skate3::assets
