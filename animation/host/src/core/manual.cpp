// skate-core animation/manual.rs (SetManualAngle Update 82BA8C60).
#include "skate3/anim/core/manual.hpp"
#include <cmath>

namespace skate3::anim::core::manual {
namespace {
// Preserve the source fsubs/fsel selection, including signed zero.
float clamp(float value, float limit) {
    const float lower = -limit - value >= -0.0f ? -limit : value;
    return limit - lower >= -0.0f ? lower : limit;
}
} // namespace

float State::update(std::optional<float> manual, const Settings& settings) {
    const float input = manual.value_or(0.0f);
    float target = settings.balance.evaluate(std::fabs(input));
    target = input >= -0.0f ? target : -target;
    const float desired_velocity = clamp(target - angle, settings.velocity_limit);
    const float acceleration = clamp(desired_velocity - velocity, settings.acceleration_limit);
    velocity += acceleration;
    angle += velocity;
    return angle;
}

} // namespace skate3::anim::core::manual
