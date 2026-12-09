// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== custom map free skates ==== (user 2026-12-09: "when a custom map is made make a freeskate for it that is the entire map";
// research/ONLINE.md "Custom maps on the Online Challenge Map"). Every custom map the game lists online (its last export, as its
// challenge boxes are listed: main.cpp) has one online free skate of this port's own: the whole map. It has no play area
// (miscload.big has no boundary of its name, so online_bounds_load finds none), and players arrive at the map's default spawn
// marker (else where the map put the skater), the other slots on free ground around it (skate1_free_spawn).
// Its name is "custom_free_<the .blend's stem, lower case>"; its map that stem (a custom map's online name, as its boxes' map); its
// key this port's own ("skate3-native/") with the map's gameplay hash ("/map=", as the boxes' keys), so only Community Edition
// players with the same map meet in it. online_play.hpp turns each into a District of one location (set_custom_free_skates).
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace online_play {

inline constexpr std::string_view custom_free_prefix = "custom_free_";

struct CustomFreeSkate {
    std::string name;       // "custom_free_<stem>"
    std::string title;      // the map's own title (the scene's s3_title, else the .blend's name)
    std::string stem;       // the .blend's stem in lower case: the online map
    std::string key_suffix; // "/map=<the map's gameplay hash, 16 hex digits>"
};

// The custom maps' free skates of this run (set_custom_free_skates replaces them).
inline std::vector<CustomFreeSkate>& custom_free_skate_list() {
    static std::vector<CustomFreeSkate> list;
    return list;
}

// A place's custom map free skate; nullptr when it is not one, or this player has no such map.
inline const CustomFreeSkate* custom_free_skate(std::string_view place) {
    if (!place.starts_with(custom_free_prefix)) return nullptr;
    const auto& list = custom_free_skate_list();
    const auto found = std::find_if(list.begin(), list.end(), [&](const auto& p) { return p.name == place; });
    return found == list.end() ? nullptr : &*found;
}

} // namespace online_play
