// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== custom maps ==== (research/CUSTOM_MAPS.md "Party Play and online") A custom map's challenge boxes as Party Play and online
// games: the rows Party Play's setup screen lists them by, and what the Party Play host and the online round host need to run each
// (party_play_host.hpp Host::Custom: the retail game's script and records of the box's type with the box as its area, its
// boundary part as the challenge boundary and its start / wait markers as its spots). The add-on makes the four types the game's
// Party Play and online games run (the user, 2026-11-27: "party play and online challenges we dont care for the story at all").
#include "party_play_host.hpp"
#include "../../viewer/examples/custom_challenges.hpp"
#include <algorithm>
#include <cstdio>
#include <map>
#include <optional>
#include <string_view>
#include <utility>

namespace party_play {

namespace custom_detail {
inline sa::ParkRows rows_of(const std::array<float, 16>& m) { // a locator matrix (rows right, up, forward, position)
    sa::ParkRows rows{};
    for (std::size_t r = 0; r < 4; ++r) for (std::size_t c = 0; c < 3; ++c) rows[r][c] = m[4 * r + c];
    return rows;
}
inline sa::ParkRows rows_of(const skate3::assets::custom_map::Object::Box& box) { // a box's axes and centre
    sa::ParkRows rows{};
    for (std::size_t a = 0; a < 3; ++a) rows[a] = box.axes[a];
    rows[3] = box.centre;
    return rows;
}
} // namespace custom_detail

// A box's type (its s3_challenge) as Skate 3's eChallengeTypes: S.K.A.T.E. 4, Spot Battle and Session Spot 53, Hall of Meat 33,
// 1-Up 32; -1 for a box Party Play and online do not run (an older map's story types).
inline int custom_party_type(std::string_view s3_challenge) {
    if (s3_challenge == "skate") return 4;
    if (s3_challenge == "own_the_spot" || s3_challenge == "session_spot") return 53;
    if (s3_challenge == "hall_of_meat") return 33;
    if (s3_challenge == "one_up") return 32;
    return -1;
}
// RECOVERED (db.big challenge records, research/CUSTOM_MAPS.md "Session Spots"): the game's two kinds of spot are one type (53,
// the spot_battle graph). A Session Spot's record has CumulativeScoring true (Megapark ots_univ_10_ol, Rosalita Park
// ots_dwtn_10_ol ...), which the script reads into UseCumulativePoints: a turn scores everything landed in the spot, the board
// says "Session Spot" and the points bar shows the turn's score over the best. Every other scripted field is the Spot Battles'.
inline bool custom_session_spot(std::string_view s3_challenge) { return s3_challenge == "session_spot"; }
// A box's turn time: its s3_time_limit (seconds; the add-on shows minutes.seconds), nullopt when it has none or it is not a
// number of seconds (the retail record's TimeLimit stays). Every type's script reads TimeLimit (RECOVERED: the retail Spot Battles
// 15 to 40 s, Session Spots 20 to 65 s (Megapark's 1:05), S.K.A.T.E. and Hall of Meat 15 s, 1-Ups 20 s).
inline std::optional<double> custom_turn_time(const skate3::assets::custom_map::Object& box) {
    const auto text = box.prop("s3_time_limit");
    if (text.empty()) return std::nullopt;
    try {
        const double seconds = std::stod(text);
        if (!(seconds >= 1.0)) return std::nullopt;
        return std::min(seconds, 99.0 * 60.0 + 59.0);
    } catch (const std::exception&) { return std::nullopt; }
}
// The setup screen's list of a type (party_play_host.hpp locations(): Spot Battle, S.K.A.T.E., Hall of Meat, 1-Up), -1 for none.
inline int custom_party_list(int type) { return type == 53 ? 0 : type == 4 ? 1 : type == 33 ? 2 : type == 32 ? 3 : -1; }
inline int custom_party_list_type(int list) { return list == 0 ? 53 : list == 1 ? 4 : list == 2 ? 33 : list == 3 ? 32 : -1; }

// Every Party Play / online box of the map as a game the hosts can run. `map` is the map's name (the .blend's stem).
inline std::vector<Host::Custom> custom_games(const skate3::assets::custom_map::File& file, const std::string& map) {
    namespace cc = skate3::viewer::host::custom_challenges;
    std::vector<Host::Custom> out;
    for (const auto& object : file.objects) {
        if (object.role != "challenge") continue;
        const int type = custom_party_type(object.prop("s3_challenge"));
        if (type < 0) continue;
        const auto children = file.children(object);
        Host::Custom game;
        game.id = cc::challenge_id(map, object.name);
        game.type = type;
        game.title = object.prop("s3_title", object.name);
        const auto box = object.box();
        game.area = custom_detail::rows_of(box);
        game.half = box.half;
        // Spot Battle: the box is the spot (ScoringBoundary), the boundary part (else the spot + 10 m, as the career's Own the Spot)
        // the area to stay in (ChallengeBoundary). The other types: their boundary part when they have one, else the box.
        if (const auto* boundary = cc::detail::part(children, "boundary")) {
            const auto b = boundary->box();
            game.boundary = custom_detail::rows_of(b);
            game.boundary_half = b.half;
        } else if (type == 53) {
            const auto b = cc::grown(box, 10.f);
            game.boundary = custom_detail::rows_of(b);
            game.boundary_half = b.half;
        }
        const auto start = cc::detail::start_of(object, children);
        game.start = custom_detail::rows_of(start);
        // where the others wait: the wait marker, else 4 m behind the start
        auto wait = start;
        wait[12] -= start[8] * 4.f;
        wait[14] -= start[10] * 4.f;
        if (const auto* marker = cc::detail::part(children, "wait")) wait = cc::placement(marker->origin, marker->heading());
        game.wait = custom_detail::rows_of(wait);
        // the box's turn time over the retail record's TimeLimit (every type); a Session Spot: CumulativeScoring on
        if (const auto seconds = custom_turn_time(object)) game.fields.emplace_back("TimeLimit", V::number(*seconds));
        if (custom_session_spot(object.prop("s3_challenge"))) game.fields.emplace_back("CumulativeScoring", V::boolean(true));
        out.push_back(std::move(game));
    }
    return out;
}

// The same boxes as rows of the setup screen's lists (custom_party_list): the game's id, its title as it is ("#" = not a text id),
// the map to travel to ("custom:" + the .blend), the start marker's place and the map's title (the scene's s3_title, else the
// .blend's name: the header the rows are listed under).
inline std::vector<std::pair<int, sa::PartyPlaySetupScreen::Location>> custom_locations(const skate3::assets::custom_map::File& file, const std::string& map,
                                                                                  const std::filesystem::path& blend) {
    namespace cc = skate3::viewer::host::custom_challenges;
    std::vector<std::pair<int, sa::PartyPlaySetupScreen::Location>> out;
    const std::string map_title = file.title.empty() ? map : file.title;
    for (const auto& object : file.objects) {
        if (object.role != "challenge") continue;
        const int list = custom_party_list(custom_party_type(object.prop("s3_challenge")));
        if (list < 0) continue;
        const auto start = cc::detail::start_of(object, file.children(object));
        char at[96];
        std::snprintf(at, sizeof at, "%.3f,%.3f,%.3f", start[12], start[13], start[14]);
        out.push_back({list, {cc::challenge_id(map, object.name), "#" + object.prop("s3_title", object.name), "custom:" + blend.string(), at, std::nullopt, map_title,
                              custom_session_spot(object.prop("s3_challenge"))}});
    }
    return out;
}

// What the online list needs of each box beyond its row (custom_locations): whether it is a Session Spot (the Custom Maps tab
// lists them under their own heading; Party Play with the Spot Battles, as the game's own) and its rules for the game key
// (Host::custom_rules_key). By the box's id.
struct CustomOnline { bool session_spot = false; std::string rules; };
inline std::map<std::string, CustomOnline> custom_online(const skate3::assets::custom_map::File& file, const std::string& map) {
    namespace cc = skate3::viewer::host::custom_challenges;
    std::map<std::string, CustomOnline> out;
    for (const auto& game : custom_games(file, map)) out[game.id].rules = Host::custom_rules_key(game);
    for (const auto& object : file.objects)
        if (object.role == "challenge" && custom_session_spot(object.prop("s3_challenge"))) out[cc::challenge_id(map, object.name)].session_spot = true;
    return out;
}

} // namespace party_play
