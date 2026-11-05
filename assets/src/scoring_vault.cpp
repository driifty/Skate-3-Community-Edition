#include "skate3/assets/scoring_vault.hpp"

#include "skate3/assets/game_data.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace skate3::assets {
namespace {

// Names whose lookup8 hash is present in the Skate 3 vault (resolved in SCORING_RETAIL_DATA_S3.md).
constexpr const char* kFieldNames[] = {
    "TweakThreshold", "MinGrindDistance", "TapTrickPointScalar", "PointRateScalarVsBaseScore", "MomentumMeterMaxPoints",
    "MomentumMeterThirdMultiplierPointThreshold", "MomentumMeterFirstMultiplier", "MinimumBankedPointsForBigTrick",
    "MinAirHorizontalDistance", "LineTimerMaxPoints", "DuplicateTrickPenalty", "MinSideSpeedForSketchyLanding", "MinAirHeight",
    "MomentumMeterFirstMultiplierPointThreshold", "MomentumMeterPointsPerSecond", "ManualMinSpeed", "WipeoutSequencePenalty",
    "MinAirStepHeight", "MaxAirStepHeight", "MaxGrindDistance", "MomentumMeterThirdMultiplier", "MomentumMeterMinSequenceScore",
    "MaxAirHeight", "MomentumMeterSecondMultiplier", "MaxAirHorizontalDistance", "MomentumMeterSecondMultiplierPointThreshold",
    "LineTimerPointsPerSecond",
    "AirThresholdFor360PlayerFlips", "AirToFakieBonusScale", "AirFromManualBonusScale", "PowerslideTimeScore", "ManualTimeScore",
    "GroundGrabTimeScore", "AirHeightToPeak", "AirThresholdFor180Spins", "GrindMomentumCountdown", "AirThresholdFor360BoardFlips",
    "GroundTrickMomentumCountdown", "AirPlayerSpin", "AirToSketchyLandingPointScale", "AirFromGrindBonusScale", "RevertPoints",
    "AirPointsPerFlip", "ManualDistScore", "AirToGrindBonusScale", "AirTotalHeightGain", "PoweslideDistScore",
    "AirFromStationaryBonusScale", "AirGrabTimeScore", "AirLaunchMinGroundSpeedForNonStationary", "AirFromFakieBonusScale",
    "AirToManualBonusScale", "GrindLineCountdown", "AirHorizontalTravel", "AirMomentumCountdown",
    "MaxSecondsGroundSequenceMaintainsLine", "AirLineCountdown", "AdditionalMinTrickTimeForTappedGrabTransitions",
    "GrindTimeScore", "AirToSwitchedBonusScale", "GrindLengthScore", "AirFromSwitchBonusScale", "GroundTrickLineCountdown",
    "GroundGrabDistScore",
    "BaseScore", "TrickType", "ScorableType", "ScorableID", "TrickDifficulty", "MinTrickTime", "TrickName_HAL",
};

std::uint32_t be32(std::span<const std::uint8_t> b, std::size_t o) {
    return o + 4 <= b.size() ? (std::uint32_t(b[o]) << 24) | (std::uint32_t(b[o + 1]) << 16) | (std::uint32_t(b[o + 2]) << 8) | b[o + 3] : 0u;
}
float bef(std::span<const std::uint8_t> b, std::size_t o) { const auto u = be32(b, o); float f; std::memcpy(&f, &u, 4); return f; }

std::string field_name(const AttribDatabase& db, std::uint64_t key) {
    for (const char* n : kFieldNames) if (attrib_hash64(n) == key) return n;
    (void)db;
    char t[32]; std::snprintf(t, sizeof t, "Hash_%016llX", static_cast<unsigned long long>(key));
    return t;
}

// The class's in-layout fields at their layout offsets (inheritance resolved), as the game's layout pointer sees them.
std::vector<std::uint8_t> layout_image(const AttribDatabase& db, const AttribClass& c, const AttribCollection& col) {
    std::vector<std::uint8_t> image(c.layout, 0);
    for (const auto& f : c.fields) {
        if (!f.in_layout() || f.is_array()) continue;
        const auto r = db.resolve_field(col, f.key);
        if (!r || !r->value || r->value->array) continue;
        const auto& raw = r->value->raw;
        const std::size_t n = std::min<std::size_t>(raw.size(), f.size);
        if (static_cast<std::size_t>(f.offset) + n > image.size()) continue;
        std::memcpy(image.data() + f.offset, raw.data(), n);
    }
    return image;
}

ScoringVaultClass read_class(const AttribDatabase& db, std::string_view cls) {
    ScoringVaultClass out;
    const auto* c = db.find_class(attrib_hash64(cls));
    const auto* col = db.find_collection(cls, "default");
    if (!c || !col) throw std::runtime_error("scoring vault: missing " + std::string(cls) + ".default");
    out.layout = layout_image(db, *c, *col);
    for (const auto& f : c->fields) {
        const auto r = db.resolve_field(*col, f.key);
        if (!r || !r->value || r->value->array) continue;
        const auto& raw = r->value->raw;
        const std::string type = db.name(f.type);
        const std::string name = field_name(db, f.key);
        if (type == "Sk8::PointNegGraphData8" && raw.size() >= 80) {
            VaultGraph g; // 16-byte bounds header, then x[8], y[8]
            for (int i = 0; i < 8; ++i) { g.x[i] = bef(raw, 16 + 4 * i); g.y[i] = bef(raw, 48 + 4 * i); }
            out.graphs[name] = g;
        } else if (type == "Sk8::Score::ScoreThresholdDataSet" && raw.size() >= 180) {
            for (std::size_t i = 0; i < 15; ++i)
                out.thresholds.push_back({static_cast<int>(be32(raw, i * 12)), bef(raw, i * 12 + 4), bef(raw, i * 12 + 8)});
        } else if (type == "EA::Reflection::Float") out.scalars[name] = bef(raw, 0);
        else if (type == "EA::Reflection::Int32") out.scalars[name] = static_cast<float>(static_cast<std::int32_t>(be32(raw, 0)));
        else if (type == "EA::Reflection::UInt32") out.scalars[name] = static_cast<float>(be32(raw, 0));
    }
    return out;
}

} // namespace

ScoringVault read_scoring_vault(const AttribDatabase& db) {
    ScoringVault v;
    v.general = read_class(db, "scoring2_general");
    v.states = read_class(db, "scoring2_states");
    const auto trick_class = attrib_hash64("scoring_trick");
    const auto* trick_cls = db.find_class(trick_class);
    auto i32 = [&](const AttribCollection& col, const char* f, int def) {
        const auto r = db.resolve_field(col, attrib_hash64(f));
        return r && r->value ? r->value->as_int32() : def;
    };
    for (const auto& col : db.collections()) {
        if (col.class_key != trick_class) continue;
        ScoringVaultTrick t;
        t.collection = db.name(col.key);
        t.parent = col.parent ? db.name(col.parent) : std::string();
        t.scorable_id = i32(col, "ScorableID", -1);
        if (t.scorable_id < 0) continue;
        t.base_score = i32(col, "BaseScore", 0);
        t.trick_type = i32(col, "TrickType", 0);
        t.scorable_type = i32(col, "ScorableType", -1);
        t.difficulty = i32(col, "TrickDifficulty", 0);
        if (const auto r = db.resolve_field(col, attrib_hash64("MinTrickTime")); r && r->value) t.min_trick_time = r->value->as_float();
        if (const auto r = db.resolve_field(col, attrib_hash64("TrickName_HAL")); r && r->value && r->value->is_text()) t.name_key = r->value->text();
        if (trick_cls) t.layout = layout_image(db, *trick_cls, col);
        v.tricks.push_back(std::move(t));
    }
    const auto group_class = attrib_hash64("challenge_trick_group");
    constexpr std::uint64_t kGroupMembers = 0x033C23A65A34839Dull;
    for (const auto& col : db.collections()) {
        if (col.class_key != group_class) continue;
        auto& g = v.trick_groups[db.name(col.key)];
        g.parent = col.parent ? db.name(col.parent) : std::string();
        if (const auto* own = col.own(kGroupMembers); own && own->array)
            for (const auto& item : own->array->items) {
                if (item.size() < 16) continue;
                std::uint64_t key = 0;
                for (int b = 8; b < 16; ++b) key = (key << 8) | item[static_cast<std::size_t>(b)];
                if (key) g.members.push_back(db.name(key));
            }
    }
    return v;
}

ScoringVault load_scoring_vault(const std::filesystem::path& db_big) { return read_scoring_vault(load_attrib_database(db_big)); }

} // namespace skate3::assets
