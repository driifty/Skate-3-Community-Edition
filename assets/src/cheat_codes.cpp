// SPDX-License-Identifier: GPL-3.0-only
// TU3 cheat codes (cheat_codes.hpp; research/CHEAT_CODES.md).
#include "skate3/assets/cheat_codes.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace skate3::assets::cheats {

const Entry& find(std::string_view code) { // 0x82656080
    for (const auto& e : kTable)
        if (e.code && code == e.code) return e; // StringCompare 0x82AE89B0: byte compare, case-sensitive
    return kTable[0];
}

Outcome enter(std::string_view code, bool free_skate, State& state) {
    const auto& e = find(code);
    Outcome o;
    o.id = e.id;
    if (e.id == kInvalid) { // 0x82656080 itself: ID_UNLOCK_CODE_FAILED under ID_VALIDATE_CODE_TITLE, one ID_COMMON_CONTINUE option
        o.enabled = false;
        o.title = "ID_VALIDATE_CODE_TITLE";
        o.text = "ID_UNLOCK_CODE_FAILED";
        o.option = "ID_COMMON_CONTINUE";
        return o;
    }
    bool enabled = true; // v9 in 0x82656198
    switch (e.id) {
    case kGesturesAndThrowback: // case 0 (no text code reaches it; kept for completeness)
        o.unlocks = {{6, "cac_throwback_pack_inventory"}, {4, "gesture_spock"}, {4, "gesture_peace"}, {4, "gesture_shaka"},
                     {4, "gesture_airguitar"}, {4, "gesture_raisetheroof"}};
        break;
    case kStreetSweeper: o.reset_dynamic_objects = true; break; // dword_8306709C vt+0x14 = ResetAllDynamicObjects 0x82510850
    case kZombie:
    case kMiniSkaters:
    case kHoverboards:
        if (!free_skate) { // ID_INVALID_CODE_CHEAT_ZOMBIEMODE for 5, ID_INVALID_CODE_CHEAT_MUST_BE_IN_FREESKATE for 6 / 7; then return
            o.refused = true;
            o.enabled = false;
            o.title = "ID_INVALID_CODE_TITLE";
            o.text = e.id == kZombie ? "ID_INVALID_CODE_CHEAT_ZOMBIEMODE" : "ID_INVALID_CODE_CHEAT_MUST_BE_IN_FREESKATE";
            o.option = "ID_COMMON_OK";
            return o;
        }
        if (e.id == kZombie) { state.zombie = !state.zombie; enabled = state.zombie; o.zombie_changed = true; } // LW vt+0xA4 -> +0xA0
        else if (e.id == kMiniSkaters) { state.miniskaters = !state.miniskaters; enabled = state.miniskaters; } // cntlzw toggle 830B98A0
        else { state.hoverboards = !state.hoverboards; enabled = state.hoverboards; }                            // 830B98A1
        break;
    case kOnionHats: state.onion = !state.onion; enabled = state.onion; break; // HOST (CE): every mode, no free-skate gate
    case kShxsta: state.shxsta = !state.shxsta; enabled = state.shxsta; break; // HOST (CE): every mode, no free-skate gate
    case kDeadSpaceToo: o.unlocks = {{1, "z_legend"}}; break; // Isaac Clarke
    case kDontBeSoMayo: o.unlocks = {{7, "skatepark_unlock_miraclewhip_dlc"}, {5, "cac_dlc_unlock_clothing_miraclewhip"}}; break;
    default: break; // ids 1..3 grant data the promo-code flow carries; not reachable from text
    }
    o.enabled = enabled;
    o.title = e.title;
    o.text = enabled ? e.enabled : e.disabled;
    o.option = "ID_COMMON_OK";
    o.save_profile = true; // a2[1] != -1: Extras +52 = 1, +84 = 1, SaveLoadManager request (when using a saved profile)
    return o;
}

bool enforce_free_skate(bool free_skate, State& state) {
    if (free_skate || !(state.zombie || state.miniskaters || state.hoverboards)) return false;
    state.zombie = state.miniskaters = state.hoverboards = false; // onion (HOST) stays: it has no free-skate gate
    return true;
}

float miniskater_hips_translation(unsigned wipeout_ticks) {
    float f = 0.55f;                                                        // 0x82181614
    if (wipeout_ticks != 0) {
        const float t = wipeout_ticks >= 15 ? 1.0f : static_cast<float>(wipeout_ticks) * 0.06666667f; // 0x8231A844 / 0x822F926C
        f = t * 0.45f + 0.55f;                                              // fmadds with 0x8208E95C
    }
    return f;
}

// ---- shxsta (HOST, CE) ----
namespace {
std::string lower_ascii(std::string_view s) {
    std::string r(s);
    for (auto& c : r) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return r;
}
} // namespace

float shxsta_height_scale(float own_height) {
    if (!(own_height > 0.f) || !std::isfinite(own_height)) return 1.f;
    return kShxstaHeight / own_height;
}

float shxsta_lean(std::string_view bone) {
    const auto n = lower_ascii(bone);
    if (n == "hips" || n.starts_with("spine")) return 0.74f; // the torso: narrow waist and chest
    if (n.starts_with("neck") || n == "leftshoulder" || n == "rightshoulder") return 0.85f;
    if (n == "leftarm" || n == "rightarm" || n == "leftforearm" || n == "rightforearm") return 0.68f; // thin arms
    if (n == "leftupleg" || n == "rightupleg" || n == "leftleg" || n == "rightleg") return 0.70f;     // thin legs
    return 1.f;
}

bool shxsta_board_bone(std::string_view bone) {
    const auto n = lower_ascii(bone);
    return n.find("skateboard") != std::string::npos || n.find("truck") != std::string::npos || n.find("wheel") != std::string::npos;
}

int shxsta_axis_child(std::string_view bone, const std::vector<std::string>& child_names) {
    for (std::size_t i = 0; i < child_names.size(); ++i) {
        const auto c = lower_ascii(child_names[i]);
        if (c.starts_with("spine") || c.starts_with("neck") || c == "head") return static_cast<int>(i);
    }
    const auto n = lower_ascii(bone);
    const std::string side = n.starts_with("left") ? "left" : n.starts_with("right") ? "right" : "";
    if (!side.empty()) {
        const auto part = n.substr(side.size());
        const char* next = part == "shoulder" ? "arm" : part == "arm" ? "forearm" : part == "forearm" ? "hand" : part == "upleg" ? "leg"
                         : part == "leg" ? "foot" : nullptr;
        if (next)
            for (std::size_t i = 0; i < child_names.size(); ++i)
                if (lower_ascii(child_names[i]) == side + next) return static_cast<int>(i);
    }
    for (std::size_t i = 0; i < child_names.size(); ++i)
        if (!shxsta_board_bone(child_names[i])) return static_cast<int>(i);
    return -1;
}

Mat4f shxsta_lean_matrix(const std::array<float, 3>& axis, float k) {
    Mat4f m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const float l = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    if (!(l > 1e-6f) || k == 1.f) return m;
    const std::array<float, 3> d{axis[0] / l, axis[1] / l, axis[2] / l};
    for (unsigned c = 0; c < 3; ++c)
        for (unsigned r = 0; r < 3; ++r) m[c * 4 + r] = (r == c ? k : 0.f) + (1.f - k) * d[r] * d[c];
    return m;
}

Mat4f shxsta_scale_about(const std::array<float, 3>& pivot, float s) {
    Mat4f m{s, 0, 0, 0, 0, s, 0, 0, 0, 0, s, 0, 0, 0, 0, 1};
    for (unsigned r = 0; r < 3; ++r) m[12 + r] = pivot[r] * (1.f - s);
    return m;
}

} // namespace skate3::assets::cheats
