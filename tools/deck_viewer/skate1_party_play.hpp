// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "skate3/assets/skate1_challenges.hpp"
#include "skate3/assets/skate1_world.hpp"
#include "skate3/assets/party_play_setup.hpp"
#include "skate3/assets/pause_submenus.hpp"
#include "skate3/missions/challenge_data.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
#include <stdexcept>

namespace party_play::skate1 {

inline constexpr std::string_view prefix = "skate1_";
inline bool available(const skate3::assets::Skate1SpotBattle& battle) {
    const auto resolved = [](const auto& volumes) {
        return !volumes.empty() && std::all_of(volumes.begin(), volumes.end(), [](const auto& v) { return v.shape.has_value(); });
    };
    return !battle.online && battle.attempt && battle.observer && battle.time_limit && *battle.time_limit > 0 &&
           battle.rounds && *battle.rounds > 0 && resolved(battle.scoring_boundaries) &&
           resolved(battle.trigger_boundaries) && resolved(battle.spot_volumes);
}

// The Challenge Maps' row (the online map's San Van part and Party Play's; their San Van heading says the game): HOST, Skate 1's
// spot names are capitals ("ARE YOU NUTS?"), the rows are in Title Case ("#Are You Nuts?"). A name with a lower-case letter is kept.
inline std::string map_title(const skate3::assets::Skate1SpotBattle& battle) {
    std::string name = battle.location_name.empty() ? battle.location_key : battle.location_name;
    if (std::none_of(name.begin(), name.end(), [](char c) { return std::islower(static_cast<unsigned char>(c)) != 0; })) {
        bool word = true;
        for (char& c : name) {
            if (std::isalpha(static_cast<unsigned char>(c))) { if (!word) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); word = false; }
            else if (c == ' ' || c == '-' || c == '/') word = true;
        }
    }
    return "#" + name;
}

// The challenge's Title field (the in-game banner and the leaderboard's heading): the map's row title, "#The Walrus". User
// 2026-12-10: "change all skate 1 challenges to not have the Skate 1 - at the start ... remove the allcaps thing ... THE WALRUS
// becomes The Walrus" (was "#Skate 1 - THE WALRUS").
inline std::string title(const skate3::assets::Skate1SpotBattle& battle) { return map_title(battle); }

inline const std::vector<skate3::assets::Skate1SpotBattle>& battles() {
    static const auto entries = [] {
        if (const auto data = skate3::assets::find_skate1_data()) {
            try { return skate3::assets::load_skate1_spot_battles(*data); }
            catch (const std::exception& e) { std::printf("PARTY_PLAY Skate 1 data unavailable: %s\n", e.what()); }
        }
        return std::vector<skate3::assets::Skate1SpotBattle>{};
    }();
    return entries;
}

inline void append_locations(std::vector<skate3::assets::PartyPlaySetupScreen::Location>& out) {
    namespace sa = skate3::assets;
    for (const auto& battle : battles()) {
        if (!available(battle)) continue;
        // Retail Party Play hands Location to the world loader, then the
        // turn graph puts its rider at SkateAttemptSpawnPoint.
        const auto& arrival = *battle.observer;
        const auto& at = arrival.position;
        char start[96];
        std::snprintf(start, sizeof start, "%.6f,%.6f,%.6f", static_cast<double>(at[0]), static_cast<double>(at[1]), static_cast<double>(at[2]));
        out.push_back({std::string(prefix) + battle.id, map_title(battle), std::string(sa::kSkate1WorldStem), start, arrival.heading});
    }
}

class SpotData final : public skate3::missions::ChallengeDataProvider {
public:
    using V = skate3::missions::ChallengeValue;
    SpotData(std::shared_ptr<const skate3::missions::ChallengeDataProvider> base, const skate3::assets::Skate1SpotBattle& battle)
        : base_(std::move(base)) {
        const auto locator = [](const std::string& name) { return V::table().set("Locator", V::string(name)); };
        fields_["Name"] = V::string(std::string(prefix) + battle.id);
        fields_["Title"] = V::string(title(battle));
        fields_["NumRounds"] = V::number(*battle.rounds);
        fields_["TimeLimit"] = V::number(*battle.time_limit);
        fields_["TurnBasedAttemptSpawnPoint"] = locator(battle.attempt_locator);
        fields_["TurnBasedWaitingLocation"] = locator(battle.observer_locator);
        fields_["Location"] = locator(battle.observer_locator);
        fields_["NISFlythroughDefinition"] = V::table().set("SceneName", V::string(battle.flythrough));
        fields_["IntroNIS"] = V::table().set("SceneName", V::string(""));

        // TU3 uses SpotVolumes for the score gate. Skate 1 stores that zone
        // separately from the physical spot, so feed it the authored score boxes.
        auto scoring = V::table();
        for (const auto& v : battle.scoring_boundaries)
            scoring.items.push_back(V::string(skate3::missions::challenge_volume_id(v.id)));
        scoring.set("Count", V::number(static_cast<double>(scoring.items.size())));
        fields_["SpotVolumes"] = std::move(scoring);
        fields_["ChallengeBoundary"] = V::string(skate3::missions::challenge_volume_id(battle.trigger_boundaries.front().id));

        auto indicators = V::table();
        const auto template_indicators = base_->field("VisualIndicators");
        for (const auto& name : battle.indicator_locators) {
            auto marker = locator(name);
            if (template_indicators && !template_indicators->items.empty())
                marker.raw = template_indicators->items.front().raw; // CE's Spot Battle arrow style
            if (marker.raw.size() >= 0x48) indicators.items.push_back(std::move(marker));
        }
        indicators.set("Count", V::number(static_cast<double>(indicators.items.size())));
        fields_["VisualIndicators"] = std::move(indicators);
    }
    std::optional<V> field(std::string_view name) const override {
        if (const auto it = fields_.find(name); it != fields_.end()) return it->second;
        return base_->field(name);
    }
private:
    std::shared_ptr<const skate3::missions::ChallengeDataProvider> base_;
    std::map<std::string, V, std::less<>> fields_;
};

inline skate3::assets::Skate1SpotBattle load(std::string_view id) {
    for (const auto& battle : battles())
        if (battle.id == id && available(battle)) return battle;
    throw std::runtime_error("Skate 1 Spot Battle not available: " + std::string(id));
}

inline skate3::assets::MissionSpatialIndex spatial(const skate3::assets::Skate1SpotBattle& battle) {
    skate3::assets::MissionSpatialIndex index;
    for (const auto& location : battle.world_locations) index.locations.try_emplace(location.name, location);
    for (const auto* list : {&battle.scoring_boundaries, &battle.trigger_boundaries, &battle.spot_volumes})
        for (const auto& v : *list)
            if (v.shape) index.volumes.emplace(v.id, *v.shape);
    return index;
}

} // namespace party_play::skate1
