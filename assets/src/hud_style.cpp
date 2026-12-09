// SPDX-License-Identifier: GPL-3.0-only
// ==== HUD Style ==== the HUD game the mod asks for (hud_style.hpp).
#include "skate3/assets/hud_style.hpp"
#include "skate3/assets/skate1_world.hpp"
#include "skate3/assets/skate2_world.hpp"
#include <optional>

namespace skate3::assets {
namespace {
HudStyleRequest& state() { static HudStyleRequest s; return s; }
} // namespace

const HudStyleRequest& hud_style_request() { return state(); }
void set_hud_style(HudGame game) {
    auto& s = state();
    if (s.game == game) return;
    s.game = game;
    ++s.revision;
}

bool hud_game_available(HudGame game) {
    // looked up once (Skate 1's disc image is mounted by the lookup)
    static std::optional<bool> skate2, skate1;
    switch (game) {
    case HudGame::skate2:
        if (!skate2) skate2 = find_skate2_data().has_value();
        return *skate2;
    case HudGame::skate1:
        if (!skate1) skate1 = find_skate1_data().has_value();
        return *skate1;
    default: return true;
    }
}

const char* hud_game_name(HudGame game) {
    switch (game) {
    case HudGame::skate2: return "Skate 2";
    case HudGame::skate1: return "Skate 1";
    default: return "Skate 3";
    }
}

} // namespace skate3::assets
