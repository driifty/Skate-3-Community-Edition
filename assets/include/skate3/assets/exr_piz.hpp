// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// HOST mod (Graphics Overhaul's custom skies, host_graphics.hpp): OpenEXR's PIZ compression, the one most HDRI sites save their
// .exr files with. One chunk of a scanline file (up to 32 lines) -> the same bytes an uncompressed chunk holds: line by line, each
// line channel after channel, little-endian 16-bit words (a HALF sample is one word, a FLOAT / UINT sample two).
#include <cstdint>
#include <span>
#include <vector>

namespace skate3::assets {

// `words`: per channel, in the file's channel order, 1 (HALF) or 2 (FLOAT / UINT). Every channel is `width` samples wide and
// `lines` high (no subsampling). Throws std::runtime_error on damaged data.
std::vector<std::uint8_t> exr_piz_decompress(std::span<const std::uint8_t> chunk, std::span<const int> words, std::uint32_t width,
                                             std::uint32_t lines);

} // namespace skate3::assets
