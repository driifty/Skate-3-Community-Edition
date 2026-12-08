// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// ==== Custom Font ==== (the Custom Font mod, modding/src/builtin_mods.cpp; research/modding/CUSTOM_FONT.md)
// User, 2026-12-08: "new mod allow the user to swap in any font and font size they want, the font should bable to load from any font
// type eh ttf otf or any other common standards". A font file turned into what the game's own fonts are: a bitmap atlas (white, the
// glyph's coverage in alpha, as the retail .rx2 atlases) and an AptBitmapFont of its glyph boxes in atlas pixels. Read with
// Windows' DirectWrite: TrueType (.ttf), OpenType with TrueType or CFF outlines (.otf), collections (.ttc / .otc: the first face) and
// web fonts (.woff / .woff2, unpacked by DirectWrite). Windows only (the game is); elsewhere nothing is read.
#include "skate3/assets/apt.hpp"
#include "skate3/assets/skate_map.hpp"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>

namespace skate3::assets {

// .ttf .otf .ttc .otc .woff .woff2 (any case)
bool is_font_file(const std::filesystem::path&);

struct RasterFont {
    std::string family;          // the font's family name ("" when it has none)
    float em = 0.f;              // the size it was drawn at, pixels per em
    float cap_height = 0.f;      // the height of a capital (the font's capHeight, else 'H'), pixels
    AptBitmapFont metrics;       // glyphs in `atlas` pixels; ascent / line_height the font's own at `em`
    SkateTexture atlas;          // atlas_size square, white, coverage in alpha
    AptBitmapFont glow_metrics;  // the same glyphs blurred (the game's Glow / Shadow styles), in `glow` pixels
    SkateTexture glow;
};
// The characters drawn: printable ASCII, Latin-1 (160-255) and the common punctuation and symbols past it (quotes, dashes, ellipsis,
// bullet, euro, trade mark). A character the font lacks is left out (the game draws nothing for it).
std::span<const char16_t> font_characters();
// The whole font in `atlas_size` x `atlas_size` atlases (power of two: the world labels' v is over a power-of-two height), drawn as
// large as fits (72 px per em down to 16). nullopt and `error` when the file is not a font DirectWrite reads.
std::optional<RasterFont> rasterize_font(const std::filesystem::path& file, std::string* error = nullptr, std::uint32_t atlas_size = 1024);
// The family name of a font file ("" when unreadable): what the menus list.
std::string font_family_name(const std::filesystem::path& file);

} // namespace skate3::assets
