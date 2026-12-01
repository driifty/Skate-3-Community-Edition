// SPDX-License-Identifier: GPL-3.0-only
// ==== Better Party Play ==== headless check of the party host (party_play_host.hpp) on the retail graphs from the player's own game
// data: how many times the skater on show is physically placed (the viewer's teleport) per turn setup, with the mod off (TU3's order:
// every step of the graph's setup is a move) and on (one move per setup), and that solo 1-Up's rounds and the cutscene switch work
// through the host. No viewer: the teleport callback only counts.
//   skate3_party_spawn_tests <game data/big folder (db.big)>
#define SKATE3_HAS_MISSIONS 1
#include "party_play_host.hpp"

#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    std::cout << (ok ? "PASS " : "FAIL ") << what << '\n';
    if (!ok) ++failures;
}
struct Result { std::vector<int> per_turn; int turns = 0; bool finished = false; int nis = 0; std::string end_state; };

Result run(const party_play::Host::Prepared& prepared, const std::string& challenge, std::vector<std::string> players, bool better,
           int round_choice = 0, bool cutscenes = true, int frames = 40000) {
    Result r;
    party_play::Host host;
    host.better = better;
    host.round_choice = round_choice;
    host.cutscenes = cutscenes;
    host.min_players = 1;
    int moves = 0;
    party_play::Tick t; t.valid = true;
    host.teleport = [&](const party_play::Matrix& m, bool) { ++moves; t.position = {m[12], m[13], m[14]}; return true; }; // the skater is there now
    host.show_player = [](int, const std::string&) {};
    party_play::Host::Prepared copy;
    copy.big_dir = prepared.big_dir;
    copy.index = prepared.index;
    copy.db = std::make_unique<skate3::missions::ChallengeDatabase>(prepared.big_dir / "db.big", std::vector<std::filesystem::path>{});
    if (!host.start(std::move(copy), challenge, players)) { std::cout << "  cannot start: " << host.error << '\n'; return r; }
    std::string last;
    int turn_moves = 0;
    for (int f = 0; f < frames && !host.finished(); ++f) {
        auto& ctx = host.context();
        if (ctx.results.dialog == "press_a") { ctx.results.dialog.clear(); host.post("hudcomplete"); }
        if (ctx.results.dialog == "continue_retry") { ctx.results.dialog.clear(); host.post("hudcontinue"); }
        if (host.nis_playing()) ++r.nis;
        const int before = moves;
        host.tick(t);
        turn_moves += moves - before;
        const auto& st = host.runtime().state();
        const bool play = party_play::tweaks::in_play(host.runtime());
        if (play && !party_play::tweaks::in_play_state(last)) { r.per_turn.push_back(turn_moves); turn_moves = 0; ++r.turns; }
        // a run plays out quickly: the run's timers are expired so the turn ends (the graph's own end of a turn)
        if (play) for (const auto& tm : host.runtime().timers()) if (tm.frames_left > 60) host.runtime().reset_timer(tm.id, 0.0);
        last = st;
        host.log.clear();
    }
    r.finished = host.finished();
    r.end_state = host.runtime().state();
    return r;
}

// Updates from LB + D-pad Up (in a run) until a run plays again, with the host's fast reset or the plain restart.
int reset_updates(const party_play::Host::Prepared& prepared, const std::string& challenge, bool fast, int* moves_out) {
    party_play::Host host;
    host.better = true; host.min_players = 1;
    int moves = 0;
    party_play::Tick t; t.valid = true;
    host.teleport = [&](const party_play::Matrix& m, bool) { ++moves; t.position = {m[12], m[13], m[14]}; return true; }; // the skater is there now
    host.show_player = [](int, const std::string&) {};
    party_play::Host::Prepared copy;
    copy.big_dir = prepared.big_dir; copy.index = prepared.index;
    copy.db = std::make_unique<skate3::missions::ChallengeDatabase>(prepared.big_dir / "db.big", std::vector<std::filesystem::path>{});
    if (!host.start(std::move(copy), challenge, {"player"})) return -1;
    int pressed_at = -1, playing = 0;
    for (int f = 0; f < 20000; ++f) {
        auto& ctx = host.context();
        if (ctx.results.dialog == "press_a") { ctx.results.dialog.clear(); host.post("hudcomplete"); }
        host.tick(t);
        const bool play = party_play::tweaks::in_play(host.runtime());
        if (play) ++playing;
        if (pressed_at < 0 && playing == 60) {
            pressed_at = f; moves = 0;
            auto& rt = host.runtime();
            if (party_play::tweaks::is_1up(host.context())) party_play::tweaks::retry_turn(rt, host.context());
            else { host.reset_round_plan(); party_play::tweaks::restart(rt); }
            if (fast) host.begin_fast_reset();
            continue;
        }
        if (pressed_at >= 0 && f > pressed_at + 1 && play) { if (moves_out) *moves_out = moves; return f - pressed_at; }
        host.log.clear();
    }
    return -1;
}
std::string list(const std::vector<int>& v) { std::string s; for (const int x : v) s += (s.empty() ? "" : ",") + std::to_string(x); return s; }
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::cerr << "usage: skate3_party_spawn_tests <big folder>\n"; return 2; }
    const std::filesystem::path big = argv[1];
    auto prepared = party_play::Host::prepare(big / "db.big", {}, big.parent_path() / "content");
    if (!prepared.db) { std::cerr << "no data: " << prepared.error << '\n'; return 1; }
    for (const std::string c : {"ots_univ_01_ol", "hom_univ_01", "1up_univ_01"}) {
        const auto off = run(prepared, c, {"player"}, false);
        const auto on = run(prepared, c, {"player"}, true);
        bool one = !on.per_turn.empty();
        for (const int m : on.per_turn) one = one && m <= 1;
        check(one, c + ", one player, mod on: at most one spawn per turn setup (" + list(on.per_turn) + "; mod off: " + list(off.per_turn) + ")");
        const auto duo_on = run(prepared, c, {"player", "mike_carroll"}, true);
        bool one2 = !duo_on.per_turn.empty();
        for (const int m : duo_on.per_turn) one2 = one2 && m <= 1;
        const auto duo_off = run(prepared, c, {"player", "mike_carroll"}, false);
        check(one2, c + ", two players, mod on: at most one spawn per turn setup (" + list(duo_on.per_turn) + "; mod off: " + list(duo_off.per_turn) + ")");
        check(on.turns == off.turns || c == "1up_univ_01", c + ": same turns with the mod (" + std::to_string(on.turns) + " v " + std::to_string(off.turns) + ")");
    }
    // Solo 1-Up through the host (the whole game with scored runs is the lab check in party_play_tweaks_tests): with the mod the lone
    // player's runs start; without it the graph ends at once. This harness lands no line, so the setter never sets a score and the
    // graph keeps asking him for one (its own rule): the check stops at the runs.
    const auto solo_off = run(prepared, "1up_univ_01", {"player"}, false, 0, true, 6000);
    const auto solo_on = run(prepared, "1up_univ_01", {"player"}, true, 0, true, 6000);
    check(solo_off.turns == 0 && solo_on.turns > 0, "1up_univ_01 solo: runs start with the mod (" + std::to_string(solo_on.turns) + " runs), none without (it ends at once)");
    const auto with_nis = run(prepared, "ots_univ_01_ol", {"player"}, true, 0, true);
    const auto no_nis = run(prepared, "ots_univ_01_ol", {"player"}, true, 0, false);
    check(with_nis.nis > 0 && no_nis.nis == 0 && no_nis.turns == with_nis.turns && no_nis.finished,
          "ots_univ_01_ol: cutscenes off skips the intro scene (" + std::to_string(with_nis.nis) + " -> " + std::to_string(no_nis.nis) + " NIS updates), same turns");
    for (const std::string c : {"ots_univ_01_ol", "1up_univ_01"}) {
        int fast_moves = 0, slow_moves = 0;
        const int slow = reset_updates(prepared, c, false, &slow_moves), fast = reset_updates(prepared, c, true, &fast_moves);
        check(fast > 0 && fast < slow && fast_moves >= 1 && fast_moves <= 2,
              c + ": round reset back in play after " + std::to_string(fast) + " updates (plain restart " + std::to_string(slow) + "), skater placed " + std::to_string(fast_moves) + "x (at once)");
    }
    std::cout << (failures ? "FAILED " : "ALL PASSED ") << failures << " failures\n";
    return failures ? 1 : 0;
}
