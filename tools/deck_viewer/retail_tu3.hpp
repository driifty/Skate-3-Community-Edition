// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>

namespace skate3::viewer {
// Maps the owner's base XEX and TU3 update. The guest executable is never run.
// update may be the original STFS package or a retail default.xexp sidecar.
std::vector<std::uint8_t> load_tu3_image(const std::filesystem::path& xex,
                                       const std::filesystem::path& update);
}
