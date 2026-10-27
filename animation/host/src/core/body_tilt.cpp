// skate-core animation/body_tilt.rs (SettingBodyTilt Update 82BA88A0).
#include "skate3/anim/core/body_tilt.hpp"
#include <cmath>

namespace skate3::anim::core::body_tilt {
namespace {
float bound(float value, float lo, float hi) {
    const float lower = lo - value >= 0.0f ? lo : value;
    return hi - lower >= 0.0f ? lower : hi;
}
} // namespace

std::optional<float> State::update(bool enabled, bool mirrored, const Physical& p, const Settings& s) {
    if (!was_enabled && enabled) {
        value = 0.0f;
        velocity = 0.0f;
    }
    was_enabled = enabled;
    if (!enabled) return std::nullopt;
    // 82B97140 tests full SkaterAnim 15180 bit 30. The nonmirrored branch flips
    // the sign bit of the source X component before multiplication.
    const float tilt = mirrored ? p.lateral_tilt : input::bits(input::word(p.lateral_tilt) ^ 0x80000000u);
    const float target = s.body_spin_factor.evaluate(std::fabs(p.body_spin_speed)) * tilt;
    const float velocity_limit = p.filtered_category == 2 ? s.air_velocity : s.ground_velocity;
    const float acceleration_limit = p.filtered_category == 2 ? s.air_acceleration : s.ground_acceleration;
    const float desired = bound(target - value, -velocity_limit, velocity_limit);
    const float change = bound(desired - velocity, -acceleration_limit, acceleration_limit);
    velocity += change;
    value += velocity;
    return value;
}

} // namespace skate3::anim::core::body_tilt
