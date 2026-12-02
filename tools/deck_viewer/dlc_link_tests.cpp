// SPDX-License-Identifier: GPL-3.0-only
// ==== DLC link ==== (dlc_link.hpp) over the user's own game files and DLC packs (SKATE3_FILES / SETUP's prepared folder):
//  * the DLC challenges dlc_link opens are exactly the shipped DLC challenges with a start whose family the career can start
//    (no Own the Lot activity, battle, S.K.A.T.E., free-skate location or teleport; nothing of a world no pack ships);
//  * every Domination, Own the Lot and Own the Spot of a shipped DLC world is among them, and a 1-Up only with an AI rival (the
//    DLC 1-Ups have none: Party Play);
//  * on the retail progression (new career, the packs' starting actions) each opened challenge completes: its status leaves
//    "not completed" and the progression graphs that follow run without a script error.
// No file is written.
#include "../../viewer/examples/mission_host.hpp"
#include "dlc_link.hpp"
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/challenge_db.hpp"
#include "skate3/challenge/graph_data.hpp"
#include "skate3/challenge/progression.hpp"
#include "skate3/challenge/retail_catalog.hpp"
#include "skate3/game_files.hpp"
#include <cstdio>
#include <cstdlib>
#include <set>
#include <stdexcept>
#include <string>

using namespace skate3;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) {
        ++failures;
        std::printf("FAIL %s\n", what.c_str());
    }
}
} // namespace

int main(int argc, char** argv) try {
    const auto data = game_files::data_dir();
    if (data.empty()) throw std::runtime_error("no game files: run SETUP or set SKATE3_FILES");
    const auto packs = assets::find_dlc_bigs();
    if (packs.empty()) throw std::runtime_error("no DLC packs in the game files (prepared/dlc)");
    const assets::ChallengeDb db(data / "big" / "db.big", packs);
    challenge::RetailCatalogOptions options;
    options.game_data = data;
    options.dlc_bigs = packs;
    challenge::RetailCatalogStats stats;
    const auto catalog = challenge::build_retail_catalog(db, options, nullptr, &stats);
    std::set<std::string> dlc;
    for (const auto& [id, package] : stats.mission_package) dlc.insert(id);
    std::set<std::string> unshipped;
    for (const auto& spot : stats.spots)
        if (!spot.shipped) unshipped.insert(spot.id);

    if (const char* probe = argc > 2 && std::string(argv[1]) == "--probe" ? argv[2] : nullptr) { // research aid: a ChallengeType's competitor data
        for (const auto& m : catalog.missions) {
            if (m.challenge_type != static_cast<std::uint32_t>(std::atoi(probe))) continue;
            const auto records = challenge::find_challenge(db, m.id);
            const assets::AttribValue* others = records && records->global_data ? db.field(records->global_data, "Competitors") : nullptr;
            const assets::AttribValue* teams = records && records->global_data ? db.field(records->global_data, "Teams") : nullptr;
            std::printf("PROBE %s competitors=%d teams=%s\n", m.id.c_str(), others && others->array ? static_cast<int>(others->array->items.size()) : -1,
                        teams ? std::to_string(teams->raw.size()).c_str() : "-");
        }
    }
    const auto startable = [](const missions::Mission& m) { return viewer::host::MissionHost::graph_startable(m); };
    const auto opened = viewer::host::dlc_link::challenges(db, catalog, dlc, startable);
    const std::set<std::string> opened_set(opened.begin(), opened.end());
    std::printf("DLC_LINK %zu DLC challenges in the catalogue, %zu opened, %zu records of unshipped worlds\n", dlc.size(), opened.size(), unshipped.size());
    check(opened.size() == opened_set.size(), "a challenge opened twice");

    std::size_t team = 0;
    for (const auto& m : catalog.missions) {
        if (!dlc.contains(m.id)) continue;
        const bool rival = m.challenge_type != 32 || viewer::host::dlc_link::has_competitors(db, m.id);
        const bool expected = m.start && !m.lot_parent_key && !m.teleport && startable(m) && rival;
        check(opened_set.contains(m.id) == expected, m.id + (expected ? " not opened" : " opened but the career cannot start it"));
        // Domination 51, Own the Lot 52, Own the Spot 9, a 1-Up 32 with an AI rival (ChallengeType, RECOVERED): opened
        if ((m.challenge_type == 32 && rival) || m.challenge_type == 51 || m.challenge_type == 52 || m.challenge_type == 9) {
            ++team;
            check(opened_set.contains(m.id), m.id + " (type " + std::to_string(m.challenge_type) + ") not opened");
        }
        // a 1-Up without a rival (online / party: its graph ends a lone player's game at once), battles 53, S.K.A.T.E. 4, Own the Lot activities 42, free-skate locations 22, teleports 45: not career rows
        if ((m.challenge_type == 32 && !rival) || m.challenge_type == 53 || m.challenge_type == 4 || m.challenge_type == 42 || m.challenge_type == 22 || m.challenge_type == 45)
            check(!opened_set.contains(m.id), m.id + " (type " + std::to_string(m.challenge_type) + ") opened");
    }
    check(team > 0, "no DLC 1-Up / Domination / Own the Lot / Own the Spot in the catalogue");
    for (const auto& id : unshipped) check(!opened_set.contains(id), id + ": its world ships in no pack");

    // the retail progression: a new career (each pack's starting action), then every opened challenge completed (Owned)
    challenge::Host host;
    challenge::Progression progression(db, &host);
    std::size_t script_errors = 0;
    progression.log = [&](std::string_view text) {
        if (text.starts_with("CHALLENGE_LUA")) {
            ++script_errors;
            std::printf("%.*s\n", static_cast<int>(text.size()), text.data());
        }
    };
    const auto settle = [&] {
        for (int i = 0; i < 1200; ++i) {
            progression.update();
            if (i > 2 && !progression.busy()) break;
        }
    };
    challenge::load_dlc_unlocks(progression, packs);
    progression.game_load();
    settle();
    progression.activate_unlocked_challenges();
    settle();
    for (const auto& id : opened) progression.active_challenges.insert(progression.key_of(id));
    std::size_t completed = 0;
    for (const auto& id : opened) {
        progression.complete_challenge(id, 1);
        settle();
        progression.reward_summary_done();
        const bool done = progression.status(assets::attrib_hash64(id)) != challenge::Progression::kNotCompleted;
        completed += done;
        check(done, id + " did not complete on the retail progression");
        check(!progression.busy(), id + ": the progression graphs did not settle");
    }
    check(script_errors == 0, std::to_string(script_errors) + " progression script errors");
    std::printf("DLC_LINK %zu of %zu opened challenges completed, %zu progression actions fired, %zu script errors\n", completed, opened.size(),
                progression.fired_log.size(), script_errors);
    std::printf(failures ? "DLC_LINK FAILED (%d)\n" : "DLC_LINK ALL PASSED\n", failures);
    return failures ? 1 : 0;
} catch (const std::exception& error) {
    std::printf("DLC_LINK error: %s\n", error.what());
    return 1;
}
