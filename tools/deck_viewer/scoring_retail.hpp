#pragma once
// Builds the scoring module's tuning and trick database from the retail gameplay vault (db.big).
// Joins skate3_assets (vault reader) and skate3_core (scoring engine), which do not depend on each other.
#include "skate3/assets/scoring_vault.hpp"
#include "skate3/scoring.hpp"

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace skate3::viewer {

inline scoring::ScoringTuning::Fields to_fields(const assets::ScoringVaultClass& c) {
    scoring::ScoringTuning::Fields f;
    f.scalars = c.scalars;
    for (const auto& [name, g] : c.graphs) {
        scoring::PointGraph p; p.count = 8; p.x = g.x; p.y = g.y; f.graphs[name] = p;
    }
    return f;
}

// Tricks.DidSpecificTrickGroup membership (challenge_trick_group): a trick collection belongs to a group when it,
// or one of its scoring_trick ancestors, is a member of that group or of any descendant group. The descendant rule
// follows the data (e.g. "grinds" has no own members, its child "just_slides" lists the slides); INFERRED.
class TrickGroups {
public:
    void build(const assets::ScoringVault& v) {
        std::map<std::string, std::string> trick_parent;
        for (const auto& t : v.tricks) trick_parent[t.collection] = t.parent;
        std::map<std::string, std::set<std::string>> direct; // member collection -> groups listing it (with ancestors)
        for (const auto& [name, g] : v.trick_groups)
            for (const auto& member : g.members) {
                std::string group = name;
                for (int depth = 0; !group.empty() && depth < 32; ++depth) {
                    direct[member].insert(group);
                    const auto it = v.trick_groups.find(group);
                    group = it == v.trick_groups.end() ? std::string() : it->second.parent;
                }
            }
        groups_.clear();
        for (const auto& t : v.tricks) {
            auto& out = groups_[t.collection];
            std::string c = t.collection;
            for (int depth = 0; !c.empty() && depth < 32; ++depth) {
                if (const auto it = direct.find(c); it != direct.end()) out.insert(it->second.begin(), it->second.end());
                const auto p = trick_parent.find(c);
                c = p == trick_parent.end() ? std::string() : p->second;
            }
        }
        group_count_ = v.trick_groups.size();
    }
    const std::set<std::string>& of(const std::string& trick_collection) const {
        static const std::set<std::string> none;
        const auto it = groups_.find(trick_collection);
        return it == groups_.end() ? none : it->second;
    }
    std::size_t group_count() const { return group_count_; }
private:
    std::map<std::string, std::set<std::string>> groups_;
    std::size_t group_count_ = 0;
};

struct RetailScoring {
    scoring::ScoringTuning tuning;
    scoring::TrickDatabase tricks;
    std::vector<std::string> missing_fields;
    std::size_t trick_count = 0;
    TrickGroups trick_groups;
    std::vector<assets::ScoringVaultClass::Threshold> thresholds; // big-trick thresholds by EScoreThresholdType
};

inline void fill_retail_scoring(const assets::ScoringVault& v, RetailScoring& out) {
    out.thresholds = v.general.thresholds;
    out.trick_groups.build(v);
    out.tuning = scoring::ScoringTuning::from_vault(to_fields(v.general), to_fields(v.states), &out.missing_fields);
    for (const auto& t : v.tricks) {
        scoring::TrickSettings s;
        s.id = static_cast<scoring::ScorableId>(t.scorable_id);
        s.category = static_cast<scoring::Category>(t.scorable_type);
        s.type = static_cast<scoring::TrickType>(t.trick_type);
        s.base_score = t.base_score;
        s.min_trick_time = t.min_trick_time;
        s.name = t.name_key.empty() ? t.collection : t.name_key;
        // Several collections share an id (variants); the first one read wins.
        if (!out.tricks.find(s.id)) { out.tricks.add(std::move(s)); ++out.trick_count; }
    }
    // Air metric scorables and the gap/context reward are not trick collections (ids unused by S3 tricks).
    for (scoring::ScorableId m : {scoring::id::air_horizontal_distance, scoring::id::air_height_to_peak, scoring::id::air_total_height_gain,
                                  scoring::id::air_player_spin, scoring::id::air_player_flip, scoring::id::gap_or_context,
                                  scoring::id::handplant_height})
        out.tricks.add({m, scoring::Category::metric, scoring::TrickType::none, 0, 0.f, "metric"});
}

inline void load_retail_scoring(const std::filesystem::path& db_big, RetailScoring& out) {
    fill_retail_scoring(assets::load_scoring_vault(db_big), out);
}

} // namespace skate3::viewer
