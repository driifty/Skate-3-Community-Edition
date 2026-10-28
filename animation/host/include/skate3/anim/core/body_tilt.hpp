#pragma once
// skate-core animation/body_tilt.rs: SettingBodyTilt Update 82BA88A0 and
// CreateInstance 82BA8B40. Settings are anim_motion/body_tilt.
// Provenance: RECOVERED per reference (binary32, fsel-style bound).
#include "skate3/anim/input/native_math.hpp"
#include <cstdint>
#include <optional>

namespace skate3::anim::core::body_tilt {

using input::PointGraph;

struct Settings {
    PointGraph<4> body_spin_factor;
    float ground_velocity{}, ground_acceleration{}, air_velocity{}, air_acceleration{};
};
struct Physical {
    // PhysOutAnimation vector+0 X, consumed with mirrored stance sign.
    float lateral_tilt{};
    // Expanded PhysOut bundle+8 scalar 204; the curve consumes its magnitude.
    float body_spin_speed{};
    std::uint32_t filtered_category{};
};
struct State {
    float value{}, velocity{};
    bool was_enabled{};

    // Disabled native branch: updates the enable latch only.
    void disable() { was_enabled = false; }
    // Returns the new tilt when enabled; none when disabled.
    std::optional<float> update(bool enabled, bool mirrored, const Physical& p, const Settings& s);
};

} // namespace skate3::anim::core::body_tilt
