#pragma once
// Reads the retail scoring tuning out of the gameplay vault (db.big): scoring2_general.default,
// scoring2_states.default and every scoring_trick collection (inheritance resolved).
// Output is plain data so skate3_core stays independent of the asset readers.
// Field names are vault names; fields whose names are not known are keyed "Hash_<16 hex digits>".
// research/SCORING_RETAIL_DATA_S3.md documents every value.
#include "skate3/assets/attrib_vlt.hpp"

#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace skate3::assets {

struct VaultGraph { std::array<float, 8> x{}, y{}; }; // PointNegGraphData8 points (bounds dropped)

struct ScoringVaultClass {
    std::map<std::string, float> scalars; // Float / Int32 / UInt32 fields as float
    std::map<std::string, VaultGraph> graphs;
    // The class's in-layout fields placed at their layout offsets (big-endian, as the vault stores them), so the
    // scoring port can read every value at the same `layoutPtr + offset` TU3's code uses (research/SCORING_1TO1.md).
    std::vector<std::uint8_t> layout;
    // Sk8::Score::ScoreThresholdDataSet (scoring2_general): 15 x {u32 EScoreThresholdType, f32 big, f32 huge}.
    struct Threshold { int type = 0; float big = 0, huge = 0; };
    std::vector<Threshold> thresholds;
};

struct ScoringVaultTrick {
    std::string collection, parent, name_key; // name_key: TrickName_HAL localisation key; parent: inheritance parent collection
    int base_score = 0, trick_type = 0, scorable_type = -1, scorable_id = -1, difficulty = 0;
    float min_trick_time = 0.f;
    std::vector<std::uint8_t> layout; // scoring_trick layout (192 bytes, big-endian; TrickScoringSettings::Set 82DA2340 reads it)
};

struct ScoringVault {
    ScoringVaultClass general, states;
    std::vector<ScoringVaultTrick> tricks; // only collections with a valid scorable id
    // challenge_trick_group (mission objectives' Tricks.DidSpecificTrickGroup): each group's own member list
    // (field Hash_033C23A65A34839D, Attrib::RefSpec[] -> scoring_trick) and its parent group. Membership of a
    // parent group includes its descendants' members (see viewer TrickGroups).
    struct TrickGroup { std::string parent; std::vector<std::string> members; };
    std::map<std::string, TrickGroup> trick_groups;
};

ScoringVault read_scoring_vault(const AttribDatabase&);
ScoringVault load_scoring_vault(const std::filesystem::path& db_big);

} // namespace skate3::assets
