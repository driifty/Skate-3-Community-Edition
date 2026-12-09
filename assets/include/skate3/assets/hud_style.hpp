// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// ==== HUD Style ==== (the HUD Style mod in HUD Options; research/modding/HUD_STYLE.md) which game's HUD the gameplay HUD is: Skate 3's
// own, Skate 2's or Skate 1's. User, 2026-12-09: "insode hud mods add a section to switch between skate 3/2/1 uis, keep the pause menu
// skate 3 just the HUD".
//
// The mod sets the game; the front end host (PauseMenuHost::update_hud_style) builds the HUD screens again from that game's own HUD
// movies, read in place from the player's Skate 2 / Skate 1 front end (data/fe/screens.big of config.ini skate2_data / skate1_data).
// A HUD element that game has no movie for (Skate 3's trick analyser, Skate 1's 1-Up ...) stays Skate 3's. Menus are never changed.
#include <cstdint>

namespace skate3::assets {

enum class HudGame : int { skate3 = 3, skate2 = 2, skate1 = 1 };

struct HudStyleRequest {
    HudGame game = HudGame::skate3;
    std::uint64_t revision = 0; // bumped on each change
};
const HudStyleRequest& hud_style_request();
void set_hud_style(HudGame); // the revision is bumped here when the game changes

// The player's data of that game is set up (Skate 3: always). Skate 2: config.ini skate2_data or a "skate 2 data\data" folder up the
// tree (find_skate2_data); Skate 1: skate1_data (find_skate1_data).
bool hud_game_available(HudGame);
const char* hud_game_name(HudGame); // "Skate 3", "Skate 2", "Skate 1"

} // namespace skate3::assets
