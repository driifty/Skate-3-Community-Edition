// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// HOST mod (Graphics Overhaul's custom skies, host_graphics.hpp): OpenEXR's DWAA / DWAB compression (DWAA: 32 lines a chunk, DWAB:
// 256; the same codec), the lossy one some tools and sites save small .exr skies with. One chunk of a scanline file -> the same
// bytes an uncompressed chunk holds: line by line, each line channel after channel, little-endian samples (HALF 2 bytes, FLOAT /
// UINT 4).
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace skate3::assets {

struct ExrDwaChannel {
    std::string_view name; // as the file's channel list names it ("R", "diffuse.G", ...)
    int type = 1;          // the file's pixel type: 0 UINT, 1 HALF, 2 FLOAT
};

// `channels` in the file's channel order; every channel is `width` samples wide and `lines` high (no subsampling). Throws
// std::runtime_error on damaged data or a DWA version other than 2.
std::vector<std::uint8_t> exr_dwa_decompress(std::span<const std::uint8_t> chunk, std::span<const ExrDwaChannel> channels,
                                             std::uint32_t width, std::uint32_t lines);

} // namespace skate3::assets
