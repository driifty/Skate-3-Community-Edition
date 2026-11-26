// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "skate3/assets/rx2_world.hpp"

namespace skate3::assets {

inline constexpr std::string_view kSkate1WorldStem = "SanVanelonaSkate1";
std::optional<std::filesystem::path> find_skate1_data();

// Loose BAM stream from the Xbox 360 Skate (2007) preview.
struct Skate1WorldStats {
    std::size_t cells{};
    std::size_t slots{};
    std::size_t unique_assets{};
    std::uint64_t bytes_read{};
};

// data_dir contains content/world/stream. The visitor receives the first copy
// of each asset in CMAP order and owns no bytes beyond the callback.
Skate1WorldStats visit_skate1_world(const std::filesystem::path& data_dir,
    const std::function<void(const AtocRecord&, std::span<const std::uint8_t>)>& visit);

} // namespace skate3::assets
