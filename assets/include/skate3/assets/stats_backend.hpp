// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/assets/bail_damage.hpp"
#include "skate3/assets/save_components.hpp"
#include <optional>

namespace skate3::assets {
class ProfileSave;

// TU3 indices recovered from the executable tables and writers, NOT the stale
// eStatistic/ePersonalBests enums in the supplied symbol TIL. See RETAIL_STATS.md.
enum class Statistic : unsigned {
    moving_time, objects_moved, gender_changes, bones_broken, head_hits, groin_hits,
    wipeouts, distance, time_played, walking_distance, invert_time, skitch_distance,
    skitch_time, grind_distance, grab_time, flip_tricks, body_flips, body_flip_success,
    late_flips, pushes, mongo_pushes, manual_distance, powerslide_distance,
    unsuccessful_tricks, successful_tricks, peds_jumped, peds_hit, vehicles_jumped,
    vehicles_hit, bail_distance, dislocations, sprains, bruises, scrapes, tweaks,
    objects_hit, bail_ground_time, bail_air_time, bail_ground_distance, bail_air_distance,
    push_offs, barrel_rolls, cannonball_rolls, spread_eagle_time, judo_kicks,
    bail_time, most_collided, collision_first, collision_last = 59,
    unknown60, create_spot_tutorial, money_earned, money_spent, boards_owned, count
};
enum class PersonalBest : unsigned {
    air_time, powerslide, manual, grind, launch, drop, skitch, walking, air_distance,
    grass_gap, stair_gap, sequence_score, sequence_time, sequence_tricks,
    line_score, line_time, line_tricks, bones, hom_score, fall, objects, peds, cars,
    cannonballs, barrels, judo_kicks, push_offs, tweaks, bail_distance,
    bail_ground_distance, sliding_bail, bail_time, bail_air_time, bail_ground_time,
    spread_eagle, count
};
struct StatDefinition {
    std::string title;
    bool visible = true;
    float initial = 0, threshold = 0;
    enum class Format { number, time, distance, distance_integer, percent, currency, collision, objects, boards } format = Format::number;
};
struct StatsDefinitions {
    std::vector<StatDefinition> statistics, bests;
    float distance_cutoff = 0;
    float object_movement_cutoff = 0, movement_tick_seconds = 0;
    BailDamageConstants bail_damage;
    std::vector<std::string> trick_names;
    // Bytes come from the user's executable loaded at runtime. No generated table asset.
    static StatsDefinitions from_tu3(std::span<const std::uint8_t>, std::uint32_t base = 0x82000000);
};
using StatsRows = std::vector<std::pair<std::string, std::string>>;

class StatsBackend {
public:
    void configure(StatsDefinitions);
    // A malformed/unsupported stats leaf is left intact and disables writes to it.
    void load(const ProfileSave&);
    bool collect(ProfileSave&);
    float distance_cutoff() const { return definitions_.distance_cutoff; }
    BailDamageConstants bail_damage_constants() const { return definitions_.bail_damage; }
    bool pending() const { return dirty_; }
    bool configured() const { return configured_; }
    bool available() const { return configured_ && writable_; }
    const std::string& problem() const { return problem_; }
    const SaveStats& data() const { return data_; }
    float value(Statistic) const;
    float best(PersonalBest) const;
    void add(Statistic, float amount);
    void set(Statistic, float value);
    void raise(PersonalBest, float value);
    // PhysOutModule_Hud::BankStatistic 82775018: truncate positive accumulated
    // distance, publish whole units, retain the fraction only in the live session.
    void bank(Statistic, float amount);
    void reset_transient();
    StatsRows rows(bool personal_bests, int units = 1) const;
    StatsRows loading_rows(unsigned count, int units, std::uint32_t seed) const;
    std::string format(bool personal_bests, unsigned index, int units = 0) const;
    void trick(std::string_view name, bool landed);
    void move_object(std::optional<unsigned> type, float displacement_squared);
    void finish_bail(const BailDamageResult&, float moving_seconds, float overall_seconds);
private:
    StatsDefinitions definitions_;
    SaveStats data_;
    std::array<float, 65> fractions_{};
    bool configured_ = false, writable_ = true, dirty_ = false;
    std::string problem_;
};
}
