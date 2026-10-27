#pragma once
// skate-core animation/landing_quality.rs: PhysicsConditioner::CalcLandingQuality
// 0x82DE61D0, plus its stock settings loader (skate-game physics/landing_quality.rs,
// PhysicsAnimation cache +560/+576 and +592/+608, TU3 82DE6480). The physical
// owner publishes Output fields as the MotionGraph landing::Physical
// (spin_92, landing_type_96).
// Provenance: RECOVERED per reference. Arithmetic follows the reference HOST
// policy: exact IEEE reciprocal / reciprocal-square-root stand-ins with the
// recovered refinement steps, std::fma exactly where it uses mul_add.
#include "skate3/anim/input/native_math.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <array>
#include <cstdint>

namespace skate3::anim::core::landing_quality {

struct Settings {
    input::PointGraph<4> twist_spin;
    input::PointGraph<4> side_speed;
};

struct Input {
    // PhysicsConditioner +144 and +148, after its filtered-state update.
    std::uint32_t previous_filtered_state{};
    std::uint32_t filtered_state{};
    // PhysOut_Collision +32. Do not substitute a predicted landing normal.
    std::array<float, 4> ground_normal{};
    // PhysOut_SkateboardMotion +80 and +273.
    std::array<float, 4> deck_velocity{};
    bool flipped{};
    // PhysOut_SkateboardReckoning +32: physical deck PART world Z from
    // 82C02AD8/82C02B1C. This is not the conditioned Reckoning ground frame.
    std::array<float, 4> reckoning_forward{};
    // PhysOut_Air +204.
    float air_spin{};
};

// Reset values are explicitly written by 0x82DE3F38.
struct Output {
    float landing_adjust_80{};
    float sideways_speed_84{};
    float forward_speed_88{};
    float spin_92{};
    std::uint32_t landing_type_96{};
    bool landing_data_167{};
    bool operator==(const Output&) const = default;

    // Nonlanding frames preserve every field, including the valid-data latch.
    void update(const Input& input, const Settings& settings);
};

// physics_animation/default LandingSketchyTwistSpin / LandingSketchySideSpeed
// (8 words each: x then y).
Settings load_settings(const StockCollections& data);

} // namespace skate3::anim::core::landing_quality
