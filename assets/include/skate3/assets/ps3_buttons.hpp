// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== button prompts ==== HOST: the PlayStation pad's button pictures. The game's own art is the Xbox 360 pad's
// (data/fe/source/images/buttons/xbox360/buttons.rx2). The PS3 release has the same 66 textures under the same names
// ("button_A.Texture" is Cross, B Circle, X Square, Y Triangle, L_Bumper L1, L_Trigger L2 ...) in its own
// fedynamic.big, at data/fe/source/images/buttons/ps3/buttons.rps3. That file, unchanged, is built into the game
// (assets/art/ps3_buttons, user 2026-11-28: no PS3 copy needed); a player's own copy can still be named instead
// (research/BUTTON_PROMPTS.md).
//
// The file is the same big-endian RW4 arena as an .rx2 (the 24-byte dictionary at [0x30], the buffer base at [0x44], the
// 0x00EB000B reference table with the names) with the PS3's own pieces: the magic "\x89RW4ps3", a 0x000200E8 texture
// descriptor that is a CellGcmTexture (u8 format, u8 mips, u16 width at +8, u16 height at +10, u32 pitch at +16, u32
// offset at +20, u32 dictionary index of the pixels at +24) and pixel resources of type 0x00010034. The pixels are plain
// DDS-order blocks: no tiling, no byte swap, no row padding. The community's tools call such a file a .psg.
#include "skate3/assets/skate_map.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

inline constexpr std::string_view ps3_buttons_path = "data/fe/source/images/buttons/ps3/buttons.rps3";

// True for a PS3 RW4 arena (its 7 magic bytes).
bool is_rps3(std::span<const std::uint8_t> bytes);

// Mip 0 of every texture of a PS3 RW4 arena as RGBA8, rows top-down like decode_rx2_ui_textures, named by the arena's
// reference table. Formats: DXT1 (0x86), DXT3 (0x87), DXT5 (0x88) and linear A8R8G8B8 (0xA5). Throws
// std::runtime_error("RPS3: ...") for anything else or a file that does not hold what its tables say.
std::vector<SkateTexture> decode_rps3_textures(std::span<const std::uint8_t> arena, std::string source_name = {});

struct Ps3Buttons {
    std::vector<SkateTexture> glyphs;  // "button_<name>.Texture", the Xbox set's names
    std::filesystem::path source;      // the archive or the loose file they came from
};

// The glyphs from the player's PS3 copy of the game. `where` is its folder (looked in for fedynamic.big: the folder itself,
// USRDIR\data\big and PS3_GAME\USRDIR\data\big under it, then any folder up to five levels down), a .big archive, or a loose
// buttons file (.rps3 / .psg). nullopt when no place holds them; `why` then says what was tried, one line per place.
std::optional<Ps3Buttons> load_ps3_buttons(const std::filesystem::path& where, std::string* why = nullptr);

// The glyphs built into the game: the stock PS3 buttons.rps3 (assets/art/ps3_buttons), so a PlayStation pad shows them
// without a PS3 copy of the game. Its source reads "built in". nullopt (and `why`) only if that file does not decode.
std::optional<Ps3Buttons> built_in_ps3_buttons(std::string* why = nullptr);

} // namespace skate3::assets
