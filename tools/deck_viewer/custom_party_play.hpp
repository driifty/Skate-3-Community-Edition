// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== custom maps ==== (research/CUSTOM_MAPS.md "S.K.A.T.E.") A custom map's S.K.A.T.E. boxes as Party Play games: the rows
// Party Play's setup screen lists them by, and what the Party Play host needs to run each (party_play_host.hpp Host::Custom:
// the retail game's script and records with the box as its area and the box's start / wait markers as its spots).
#include "party_play_host.hpp"
#include "../../viewer/examples/custom_challenges.hpp"
#include <cstdio>

namespace party_play {

namespace custom_detail {
inline sa::ParkRows rows_of(const std::array<float, 16>& m) { // a locator matrix (rows right, up, forward, position)
    sa::ParkRows rows{};
    for (std::size_t r = 0; r < 4; ++r) for (std::size_t c = 0; c < 3; ++c) rows[r][c] = m[4 * r + c];
    return rows;
}
} // namespace custom_detail

// Every S.K.A.T.E. box of the map as a game the host can run. `map` is the map's name (the .blend's stem).
inline std::vector<Host::Custom> custom_games(const skate3::assets::custom_map::File& file, const std::string& map) {
    namespace cc = skate3::viewer::host::custom_challenges;
    std::vector<Host::Custom> out;
    for (const auto& object : file.objects) {
        if (object.role != "challenge" || object.prop("s3_challenge") != "skate") continue;
        const auto children = file.children(object);
        Host::Custom game;
        game.id = cc::challenge_id(map, object.name);
        game.type = 4;
        const auto box = object.box();
        for (std::size_t a = 0; a < 3; ++a) game.area[a] = box.axes[a];
        game.area[3] = box.centre;
        game.half = box.half;
        const auto start = cc::detail::start_of(object, children);
        game.start = custom_detail::rows_of(start);
        // where the others wait: the wait marker, else 4 m behind the start
        auto wait = start;
        wait[12] -= start[8] * 4.f;
        wait[14] -= start[10] * 4.f;
        if (const auto* marker = cc::detail::part(children, "wait")) wait = cc::placement(marker->origin, marker->heading());
        game.wait = custom_detail::rows_of(wait);
        out.push_back(std::move(game));
    }
    return out;
}

// The same boxes as rows of the setup screen's S.K.A.T.E. list: the game's id, its title as it is ("#" = not a text id), the
// map to travel to ("custom:" + the .blend) and the start marker's place.
inline std::vector<sa::PartyPlayScreen::Location> custom_locations(const skate3::assets::custom_map::File& file, const std::string& map, const std::filesystem::path& blend) {
    namespace cc = skate3::viewer::host::custom_challenges;
    std::vector<sa::PartyPlayScreen::Location> out;
    for (const auto& object : file.objects) {
        if (object.role != "challenge" || object.prop("s3_challenge") != "skate") continue;
        const auto start = cc::detail::start_of(object, file.children(object));
        char at[96];
        std::snprintf(at, sizeof at, "%.3f,%.3f,%.3f", start[12], start[13], start[14]);
        out.push_back({cc::challenge_id(map, object.name), "#" + object.prop("s3_title", object.name), "custom:" + blend.string(), at});
    }
    return out;
}

} // namespace party_play
