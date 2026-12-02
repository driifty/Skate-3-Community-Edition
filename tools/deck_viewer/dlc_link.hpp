// SPDX-License-Identifier: GPL-3.0-only
// ==== DLC link ==== (user 2026-12-02: "can u link all my dlcs and all the dlc 1ups and spot battles and stuff"; research/WORLDS.md 3)
// Every DLC challenge the career can play, available from the career's start.
//
// What retail does (RECOVERED, skate3_progression_run --start --complete-reachable over the 9 packs): each pack's
// *_starting_action activates one or two challenges (street_mmcn_01, photo_artg_02 / film_artg_02, film_dark_01 / photo_dark_01,
// demo_dwmc_01 + the four Mega Compound teleports; Black Box's unlock file otl_bbx_01 / 1up_bbpk_01) and the packs' own
// progression actions open the rest one completion at a time. Never activated by any career action: the DLC 1-Ups (1up_mmcn_01,
// 1up_artg_01, 1up_dark_01, 1up_dwmc_01) and Dominations (dom_*), the online Spot Battles (ots_*_ol), S.K.A.T.E. (skate_artg_01)
// and the free-skate locations; the Own the Spots (ots_mmcn_01 ...) come only from discovery (riding into the spot).
//
// HOST (Community Edition, config.ini `dlc_challenges_all`, default on): at career load every shipped DLC challenge that the
// career can start (MissionHost::graph_startable: photos, films, contests, demos, Dominations, Own the Lots, Own the Spots) is
// made active, as the --career-activate test hook does. Completion is still the retail progression's (complete_challenge, the
// packs' actions, rewards, achievements). Not here: the Own the Lot activities (the lot starts them), the battles and S.K.A.T.E.
// (Party Play: every DLC world's Spot Battles / 1-Ups / S.K.A.T.E. are in its location lists), free-skate locations (Challenge
// Map > Locations), teleports (already active from the start), and the 22 Danny Way's Greatest Hits records whose world stream
// (dist_dannywaydlc) ships in no pack (left out of the catalogue).
// 1-Ups (ChallengeType 32): only one whose global data has a Competitors list (an AI rival). RECOVERED from the data: the 1-Ups
// the retail career opens (1up_univ_01, 1up_dwtn_01 / 05, 1up_sksc_01, 1up_bbpk_01) have one; the online / party ones
// (1up_univ_02..04, 1up_dwtn_02..04, 1up_indu_*, and all four DLC 1-Ups) have none, and their graph ends a lone player's game at
// its first round (`1up/end_round` at update 34, "Owned It" without a run: skate3_challenge_bridge_check). The DLC 1-Ups are
// played in Party Play (Better Party Play's solo 1-Up carries the rounds on).
#pragma once
#include "skate3/assets/challenge_db.hpp"
#include "skate3/challenge/graph_data.hpp"
#include "skate3/missions/runtime.hpp"
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace skate3::viewer::host::dlc_link {

// A 1-Up with an AI rival (its global data's Competitors list is not empty).
inline bool has_competitors(const assets::ChallengeDb& db, std::string_view id) {
    const auto records = challenge::find_challenge(db, id);
    const auto* others = records && records->global_data ? db.field(records->global_data, "Competitors") : nullptr;
    return others && others->array && !others->array->items.empty();
}

// The catalogue's DLC challenges (RetailCatalogStats::mission_package) the career should hold, in catalogue order.
// `startable` is MissionHost::graph_startable.
inline std::vector<std::string> challenges(const assets::ChallengeDb& db, const missions::Catalog& catalog, const std::set<std::string>& dlc_ids,
                                           const std::function<bool(const missions::Mission&)>& startable) {
    std::vector<std::string> out;
    for (const auto& m : catalog.missions) {
        if (!dlc_ids.contains(m.id) || !m.start || m.lot_parent_key || m.teleport) continue;
        if (!startable(m)) continue;
        if (m.challenge_type == 32 && !has_competitors(db, m.id)) continue; // an online / party 1-Up
        out.push_back(m.id);
    }
    return out;
}

} // namespace skate3::viewer::host::dlc_link
