#pragma once
// skate-core animation/manual.rs: SetManualAngle Begin 82BA8C48 / Update
// 82BA8C60. Animation selection only; physical balance is separately emitted
// by the authored AttachIntent node.
// Provenance: RECOVERED per reference (source fsubs/fsel selections kept).
#include "skate3/anim/input/native_math.hpp"
#include <optional>

namespace skate3::anim::core::manual {

using input::PointGraph;

struct Settings {
    // anim_motion/manual layout 1216..1276, native eight-point evaluator.
    PointGraph<8> balance;
    // Layout 1800/1804. Limits are per graph update, not per second.
    float velocity_limit{}, acceleration_limit{};
};

struct State {
    float angle{}, velocity{};
    bool operator==(const State&) const = default;

    void begin() { *this = State{}; }
    // The native lookup begins with zero; an absent intent leaves it zero.
    float update(std::optional<float> manual, const Settings& settings);
};

} // namespace skate3::anim::core::manual
