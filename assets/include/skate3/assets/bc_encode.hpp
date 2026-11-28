// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// HOST (Community Edition map packs, viewer/map_pack.hpp): RGBA8 to BC1 / BC3 blocks, so a pack's textures go to the GPU as
// they are stored, with their mips. Rows are encoded in the order given (a custom map's are Blender's, bottom-up, sampled as
// stored). Each block's endpoints lie on its colours' principal axis (inset 1/16), refined once by least squares when that
// fits better; every texel takes the nearest of the block's four colours (BC1's four-colour mode, which BC3's colour half
// always is). BC3's alpha half spans the block's lowest to highest alpha in eight steps.
#include <cstdint>
#include <vector>

namespace skate3::assets::bc {

// One level: `rgba` is width x height RGBA8 texels; the blocks in row-major block order (edge texels repeated to whole
// blocks). BC1 (8 bytes a block) when !alpha, else BC3 (16). Large levels are encoded on several threads.
std::vector<std::uint8_t> encode(const std::uint8_t* rgba, std::uint32_t width, std::uint32_t height, bool alpha);

// The level below: each texel the rounded mean of a 2 x 2 square (an odd last row or column left out), max(1, size / 2).
std::vector<std::uint8_t> half(const std::uint8_t* rgba, std::uint32_t width, std::uint32_t height, std::uint32_t& out_width,
                               std::uint32_t& out_height);

// The reverse of encode, for checks: BC1 / BC3 blocks to width x height RGBA8 (BC1's alpha is 255).
std::vector<std::uint8_t> decode(const std::uint8_t* blocks, std::uint32_t width, std::uint32_t height, bool alpha);

} // namespace skate3::assets::bc
