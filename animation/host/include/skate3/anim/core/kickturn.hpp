#pragma once
// skate-core animation/kickturn.rs: original Skate 3 TU3 KickTurnSteering,
// constructor 82BAE730, Begin 82BAE430 and Update 82BAE4A8. Curves are
// Globals 324 anim_motion/kickturn.
// Provenance: RECOVERED per reference (82BAE660 fmadds kept as std::fma).
#include "skate3/anim/input/native_math.hpp"

namespace skate3::anim::core::kickturn {

using input::PointGraph;

struct Settings {
    PointGraph<8> spin, height;
};

// Authored behavior fields 28/32; constructor 82BC7218 defaults both to 0.5.
struct Parameters {
    float max_height{}, spin_scale{};
    bool operator==(const Parameters&) const = default;
};

struct Output {
    // Published first, to the actual MotionGraph Balance attribute.
    float balance{};
    float spin{};
    bool operator==(const Output&) const = default;
};

// Default member values are State::new.
struct State {
    float animation_length{}, elapsed{};
    bool first_update{true};
    float previous_height{}, last_nonzero_intent{};

    void begin(const Settings& settings);
    bool needs_animation_length() const { return first_update; }
    // The caller first applies pending animation parameters, then reads the
    // base animation tree's length. No time is added on that first update.
    void capture_animation_length(float length) { animation_length = length; }
    Output update(float dt, float intent, const Parameters& parameters, const Settings& settings);
};

} // namespace skate3::anim::core::kickturn
