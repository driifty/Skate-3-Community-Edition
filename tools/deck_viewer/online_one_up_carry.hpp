// SPDX-License-Identifier: GPL-3.0-only
// ==== online 0.3.7 1-Up join ==== A Skate 3 1-Up's state between its script and the wire (research/ONLINE.md "Joining a 1-Up in
// play"; the Skate 2 Rust port's challenge/runtime.rs capture_one_up / one_up_table). The script side is
// missions/src/skate2_challenge.cpp kOneUpJoinSource (pc_one_up_capture, pc_one_up_table, pc_one_up_restore); the wire side is
// skate3/online/protocol.hpp OneUpCarry. Used by the round host (online_challenge.hpp) and the lab's --one-up-join check.
#pragma once
#include "skate3/missions/challenge_runtime.hpp"
#include "skate3/online/protocol.hpp"

#include <cmath>
#include <cstdint>
#include <optional>

namespace online_challenge {

// pc_one_up_capture's table (0-based players: Start, Wait, Restarted, Players { letters, eliminated, best, attempted } by row,
// Alive, InRound from the next run's player on, Leader / LeaderScore) as the carry, for a round of `players` players. nullopt
// where it is no such state: a row for every player of the round (runtime.rs one_up_join: carry.players.len() == players) and
// every listed player one of them (capture_one_up's last line).
inline std::optional<skate3::online::OneUpCarry> one_up_carry_from_script(const skate3::missions::ChallengeValue& table, int players) {
    using V = skate3::missions::ChallengeValue;
    namespace net = skate3::online;
    const auto whole = [](const V* v) -> std::optional<std::int32_t> {
        if (!v || v->kind != V::Kind::Number || !std::isfinite(v->n)) return std::nullopt;
        return static_cast<std::int32_t>(v->n); // (the script's numbers are small whole ones and scores: an `as i32` there)
    };
    const auto start = whole(table.get("Start")), wait = whole(table.get("Wait"));
    const V* rows = table.get("Players");
    const V* alive = table.get("Alive");
    const V* in_round = table.get("InRound");
    if (!start || !wait || !rows || !alive || !in_round || players <= 0 || static_cast<int>(rows->items.size()) != players) return std::nullopt;
    net::OneUpCarry carry;
    carry.start = *start;
    carry.wait = *wait;
    if (const V* restarted = table.get("Restarted")) carry.restarted = restarted->truthy();
    for (std::size_t k = 0; k < rows->items.size(); ++k) {
        const V& row = rows->items[k];
        const auto letters = row.items.size() >= 4 ? whole(&row.items[0]) : std::nullopt;
        const auto best = row.items.size() >= 4 ? whole(&row.items[2]) : std::nullopt;
        if (!letters || !best) return std::nullopt;
        carry.players.push_back({static_cast<std::int32_t>(k), *letters, row.items[1].truthy(), *best, row.items[3].truthy()});
    }
    const auto player = [players](std::int32_t index) { return index >= 0 && index < players; };
    for (const auto& [from, to] : {std::pair{alive, &carry.alive}, std::pair{in_round, &carry.in_round}})
        for (const V& item : from->items) {
            const auto index = whole(&item);
            if (!index || !player(*index)) return std::nullopt;
            to->push_back(*index);
        }
    if (const V* leader = table.get("Leader")) {
        const auto index = whole(leader), score = whole(table.get("LeaderScore"));
        if (!index || !score || !player(*index)) return std::nullopt;
        carry.leader = std::make_pair(*index, *score);
    }
    return carry;
}

// A decoded carry as pc_one_up_table / pc_one_up_restore read it (runtime.rs one_up_table): the script's own players, from 1.
// The rows go as a list ({ player, letters, eliminated, best, attempted }) that pc_one_up_table keys by player, since a player
// who joined has none.
inline skate3::missions::ChallengeValue one_up_carry_to_script(const skate3::online::OneUpCarry& carry) {
    using V = skate3::missions::ChallengeValue;
    V root = V::table();
    root.set("Start", V::number(carry.start)).set("Wait", V::number(carry.wait)).set("Restarted", V::boolean(carry.restarted));
    V rows = V::table();
    for (const auto& row : carry.players) {
        V entry = V::table();
        entry.items = {V::number(row.player + 1), V::number(row.letters), V::boolean(row.eliminated), V::number(row.best), V::boolean(row.attempted)};
        rows.items.push_back(std::move(entry));
    }
    root.set("Rows", std::move(rows));
    const auto list = [](const std::vector<std::int32_t>& players) {
        V out = V::table();
        for (const std::int32_t index : players) out.items.push_back(V::number(index + 1));
        return out;
    };
    root.set("Alive", list(carry.alive)).set("InRound", list(carry.in_round)).set("Joined", list(carry.joined));
    if (carry.leader) root.set("Leader", V::number(carry.leader->first + 1)).set("LeaderScore", V::number(carry.leader->second));
    root.set("LeaderLeft", V::boolean(carry.leader_left));
    return root;
}

} // namespace online_challenge
