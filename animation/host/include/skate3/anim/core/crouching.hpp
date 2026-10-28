#pragma once
// skate-core animation/crouching.rs: stock riding crouch/absorption and
// auto-pump, TU3 82BB7DA0 / 82BB8818. Settings are anim_motion/crouching
// (global 300) and anim_motion/auto_pump (global 348).
// Provenance: RECOVERED per reference. Arithmetic follows the reference:
// binary32 throughout, std::fma exactly where it uses mul_add, and its
// fsel-style minimum/maximum/bound selections (unordered handling included).
#include "skate3/anim/input/native_math.hpp"
#include <cstdint>
#include <optional>

namespace skate3::anim::core::crouching {

using input::PointGraph;

struct AutoPumpSettings {
    PointGraph<4> maximum_crouch;
    float sufficient_crouch{}, standing_threshold{}, rise_speed{}, pump_speed{}, potential_threshold{},
        potential_blend{}, intent_magnitude_start{}, intent_angle_region{}, crouch_time{}, crouch_speed{};
};
struct Settings {
    PointGraph<8> maximum_height, absorption_upforce, pump_maxspeed;
    float minimum_height{}, maximum_ratio{}, maximum_delta_delta{}, maximum_delta{}, input_blend{},
        pump_vertical_speed{}, maximum_crouch_from_deck{}, skateboard_damping{}, maximum_force{},
        maximum_ground_force{}, absorption_factor{};
    AutoPumpSettings auto_pump;
};
// Resolved physical publication fields. Offsets stay explicit until the
// producer's domain identity is verified; callers must publish actual values.
struct Physical {
    float body_84{}, body_164{}, body_188{}, force_516{}, ground_force_520{}, minimum_crouch_528{}, deck_angle_532{},
        animation_height_72{};
};
struct Intents {
    std::optional<float> auto_pump_angle, auto_pump_magnitude, crouch, hard_turn_crouch, manual;
    // SkaterMotionGraph interface+108, used by both manual-crouch branches.
    bool motion_flag_108{};
};
struct Output {
    float height{};
    bool new_auto_pump{}, player_controlled_pump{};
};
struct State {
    float absorbed_velocity{}, filtered_input{}, fraction{}, delta_fraction{};
    bool player_pumping{};
    float auto_fraction{};
    std::uint32_t auto_state{};
    float auto_time{}, previous_angle{}, previous_magnitude{}, filtered_potential{}, pump_idle_time{};

    // Crouching Begin: fraction from the actual animation height, idle 0.5.
    static State begin(const Physical& physical, const Settings& settings);
    Output update(const Physical& p, const Intents& intents, float dt, const Settings& s);
};

} // namespace skate3::anim::core::crouching
