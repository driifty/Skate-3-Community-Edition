// SPDX-License-Identifier: GPL-3.0-only
// TU3 cheat codes (cheat_codes.hpp): the table 0x83025F00, the case-sensitive compare 0x82656080 and the handler 0x82656198.
#include "skate3/assets/cheat_codes.hpp"

#include <cmath>
#include <iostream>
#include <string>

namespace {
int g_failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) { ++g_failures; std::cerr << "FAIL " << what << '\n'; }
}
} // namespace

int main() {
    namespace c = skate3::assets::cheats;
    // The table: TU3's 8 records (the six text codes with their ids), then CE's onion (HOST).
    check(c::kTable.size() == 10, "8 records + onion + shxsta");
    check(c::find("streetsweeper").id == 4 && c::find("zombie").id == 5 && c::find("miniskaters").id == 6 && c::find("mcfly").id == 7 &&
              c::find("deadspacetoo").id == 8 && c::find("dontbesomayo").id == 9, "codes -> ids");
    // StringCompare is a byte compare: no case folding, no trimming, no prefix match; records 0 / 1 (null codes) never match.
    check(c::find("MCFLY").id == -1 && c::find("McFly").id == -1, "case-sensitive");
    check(c::find("mcfly ").id == -1 && c::find("mcfl").id == -1 && c::find("").id == -1, "exact");

    c::State s;
    auto o = c::enter("nope", true, s);
    check(o.id == -1 && o.title == "ID_VALIDATE_CODE_TITLE" && o.text == "ID_UNLOCK_CODE_FAILED" && o.option == "ID_COMMON_CONTINUE" && !o.save_profile,
          "invalid popup");
    // Toggles: free skate only; the popup text follows the new state; every valid code saves.
    o = c::enter("mcfly", true, s);
    check(s.hoverboards && o.enabled && o.text == "ID_VALID_CODE_CHEAT_HOVERBOARDS" && o.title == "ID_VALID_CODE_TITLE" && o.option == "ID_COMMON_OK" && o.save_profile,
          "mcfly on");
    o = c::enter("mcfly", true, s);
    check(!s.hoverboards && !o.enabled && o.text == "ID_VALID_CODE_CHEAT_HOVERBOARDS_DISABLED" && o.save_profile, "mcfly off");
    o = c::enter("zombie", true, s);
    check(s.zombie && o.zombie_changed && o.text == "ID_VALID_CODE_CHEAT_ZOMBIEMODE", "zombie on");
    o = c::enter("miniskaters", false, s);
    check(!s.miniskaters && o.refused && !o.save_profile && o.title == "ID_INVALID_CODE_TITLE" && o.text == "ID_INVALID_CODE_CHEAT_MUST_BE_IN_FREESKATE",
          "miniskaters refused outside free skate");
    o = c::enter("zombie", false, s);
    check(s.zombie && o.refused && o.text == "ID_INVALID_CODE_CHEAT_ZOMBIEMODE", "zombie refused outside free skate (its own text)");
    check(c::enforce_free_skate(false, s) && !s.zombie && !s.miniskaters && !s.hoverboards, "leaving free skate clears the toggles");
    check(!c::enforce_free_skate(false, s), "nothing left to clear");
    // Unlocks.
    o = c::enter("deadspacetoo", false, s); // no free-skate gate on unlocks
    check(o.unlocks.size() == 1 && o.unlocks[0].category == 1 && std::string(o.unlocks[0].name) == "z_legend" && o.text == "ID_VALID_CODE_CHEAT_DEADSPACETOO",
          "deadspacetoo");
    o = c::enter("dontbesomayo", true, s);
    check(o.unlocks.size() == 2 && o.unlocks[0].category == 7 && std::string(o.unlocks[0].name) == "skatepark_unlock_miraclewhip_dlc" && o.unlocks[1].category == 5 &&
              std::string(o.unlocks[1].name) == "cac_dlc_unlock_clothing_miraclewhip" && o.text == "#Shouldn't see this!",
          "dontbesomayo (the retail record's literal text)");
    o = c::enter("streetsweeper", false, s);
    check(o.reset_dynamic_objects && o.save_profile && o.text == "ID_VALID_CODE_CHEAT_STREETSWEEPER", "streetsweeper (no free-skate gate)");
    // Onion (HOST): a toggle in any mode, kept when free skate clears the TU3 toggles.
    o = c::enter("onion", false, s);
    check(s.onion && o.id == c::kOnionHats && o.enabled && !o.refused && o.save_profile && o.text == "#Onion hats: every hat is 5x bigger",
          "onion on outside free skate");
    s.miniskaters = true;
    check(c::enforce_free_skate(false, s) && !s.miniskaters && s.onion, "leaving free skate keeps onion");
    o = c::enter("onion", true, s);
    check(!s.onion && !o.enabled && o.text == "#Onion hats off", "onion off");
    check(c::find("Onion").id == -1, "onion is case-sensitive like the rest");
    check(c::kOnionHatScale == 5.f, "onion hats 5x");
    // Shxsta (HOST): a toggle in any mode, kept when free skate clears the TU3 toggles.
    o = c::enter("shxsta", false, s);
    check(s.shxsta && o.id == c::kShxsta && o.enabled && !o.refused && o.save_profile && o.title == "ID_VALID_CODE_TITLE" &&
              o.text == "#Schizo Shxsta: random flips, 6'8\" and skinny" && o.option == "ID_COMMON_OK", "shxsta on outside free skate");
    s.hoverboards = true;
    check(c::enforce_free_skate(false, s) && !s.hoverboards && s.shxsta, "leaving free skate keeps shxsta");
    o = c::enter("shxsta", true, s);
    check(!s.shxsta && !o.enabled && o.text == "#Shxsta off: your own height and flips", "shxsta off");
    check(c::find("SHXSTA").id == -1 && c::find("shxsta ").id == -1, "shxsta is case-sensitive and exact");
    check(std::abs(c::kShxstaHeight - 80.f * 0.0254f) < 1e-6f, "6 ft 8 in in metres");
    check(std::abs(c::shxsta_height_scale(1.778f) - 2.032f / 1.778f) < 1e-6f, "5'10\" skater -> x1.1429");
    check(c::shxsta_height_scale(0.f) == 1.f && c::shxsta_height_scale(-1.f) == 1.f && c::shxsta_height_scale(NAN) == 1.f, "no height: no scale");
    check(c::shxsta_lean("Hips") < 1.f && c::shxsta_lean("Spine2") < 1.f && c::shxsta_lean("LeftForeArm") < 1.f && c::shxsta_lean("RightUpLeg") < 1.f,
          "torso and limbs lean");
    check(c::shxsta_lean("Head") == 1.f && c::shxsta_lean("LeftHand") == 1.f && c::shxsta_lean("RightFoot") == 1.f && c::shxsta_lean("LeftToeBase") == 1.f &&
              c::shxsta_lean("skateboard_root") == 1.f, "head, hands, feet, board untouched");
    check(c::shxsta_board_bone("skateboard_root") && c::shxsta_board_bone("Truck_Front") && c::shxsta_board_bone("left_wheelback") && !c::shxsta_board_bone("Hips"),
          "board bones");
    check(c::shxsta_axis_child("Hips", {"LeftUpLeg", "RightUpLeg", "Spine"}) == 2, "hips axis: the spine");
    check(c::shxsta_axis_child("Spine3", {"LeftShoulder", "Neck", "RightShoulder"}) == 1, "chest axis: the neck");
    check(c::shxsta_axis_child("LeftArm", {"LeftArmRoll", "LeftForeArm"}) == 1 && c::shxsta_axis_child("RightUpLeg", {"RightUpLegRoll", "RightLeg"}) == 1,
          "limb axis: the next segment");
    check(c::shxsta_axis_child("Root", {"skateboard_root", "Hips"}) == 1 && c::shxsta_axis_child("LeftToeBase", {}) == -1, "fallbacks");
    { // the lean squeezes perpendicular to the axis and keeps lengths along it
        const auto m = c::shxsta_lean_matrix({0.f, 2.f, 0.f}, 0.5f);
        const auto apply = [&](float x, float y, float z) {
            return std::array<float, 3>{m[0] * x + m[4] * y + m[8] * z, m[1] * x + m[5] * y + m[9] * z, m[2] * x + m[6] * y + m[10] * z};
        };
        const auto a = apply(0.f, 1.f, 0.f), b = apply(1.f, 0.f, 1.f);
        check(std::abs(a[1] - 1.f) < 1e-6f && std::abs(a[0]) < 1e-6f && std::abs(b[0] - .5f) < 1e-6f && std::abs(b[2] - .5f) < 1e-6f && std::abs(b[1]) < 1e-6f,
              "lean matrix");
        const auto id = c::shxsta_lean_matrix({0.f, 0.f, 0.f}, 0.5f);
        check(id[0] == 1.f && id[5] == 1.f && id[10] == 1.f && id[15] == 1.f && id[4] == 0.f, "lean of a zero axis is identity");
        const auto sm = c::shxsta_scale_about({1.f, 0.f, 2.f}, 2.f); // the pivot stays, a point 1 m above it goes to 2 m
        check(sm[0] == 2.f && std::abs(sm[12] - (-1.f)) < 1e-6f && std::abs(sm[14] - (-2.f)) < 1e-6f &&
                  std::abs(sm[5] * 1.f + sm[13] - 2.f) < 1e-6f, "scale about the feet");
    }
    // Mini skaters' hips translation factor.
    check(std::abs(c::miniskater_hips_translation(0) - 0.55f) < 1e-6f, "hips 0.55 standing");
    check(std::abs(c::miniskater_hips_translation(15) - 1.f) < 1e-6f && std::abs(c::miniskater_hips_translation(40) - 1.f) < 1e-6f, "hips 1 after 15 ticks");
    check(std::abs(c::miniskater_hips_translation(5) - (0.55f + 0.45f * 5.f * 0.06666667f)) < 1e-6f, "hips ramp");
    if (g_failures == 0) std::cout << "cheat_codes_tests OK\n";
    return g_failures == 0 ? 0 : 1;
}
