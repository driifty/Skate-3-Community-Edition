// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== cigarette smoke ==== (HOST) the Community Edition's own effect art: assets/art/fx/*.png (credits and licences in
// assets/art/fx/README.md). Built into the executable by cmake/embed_files.cmake (generated/fx_art.cpp); an empty span when the
// name is not one of its files.
//   cigarette_smoke.png  the cigarette prop's looping smoke flipbook (Unity Labs' CandleSmoke01, CC0): 20 x 4 frames, 1024 x 512
#include <span>
#include <string_view>

namespace skate3::assets {
std::span<const unsigned char> fx_art_file(std::string_view path);
} // namespace skate3::assets
