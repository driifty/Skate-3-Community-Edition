// skate-core animation/grind_control.rs and grind_control/facing.rs.
#include "skate3/anim/core/grind_control.hpp"
#include <cmath>
#include <numbers>

namespace skate3::anim::core::grind_control {

namespace {
// grind_control.rs `bound`: original fsel comparisons (unordered and signed
// zero behaviour preserved by the >= 0 tests).
float bound(float value, float minimum, float maximum) {
    value = minimum - value >= 0.0f ? minimum : value;
    return maximum - value >= 0.0f ? value : maximum;
}
} // namespace

float Fade::begin(float new_minimum, float new_maximum, float twist) {
    const float bounded = bound(twist, new_minimum, new_maximum);
    *this = Fade{};
    just_began = true;
    minimum = new_minimum;
    maximum = new_maximum;
    value = bounded;
    target = bounded;
    return bounded;
}

std::optional<float> Fade::update(float dt, float intent, const FadeSettings& settings) {
    if (just_began) {
        just_began = false;
        return std::nullopt;
    }
    elapsed += dt;
    target = bound(std::fma(settings.input_scale, intent, target), minimum, maximum);
    const float desired = std::fma(1.0f - settings.response, value, target * settings.response);
    const float next = bound(desired - value, step - settings.acceleration, step + settings.acceleration);
    if (settings.host_positive_step != 1.f || settings.host_negative_step != 1.f) // ==== Realistic Mod ==== (FadeSettings)
        step = bound(next, -settings.maximum_step * settings.host_negative_step, settings.maximum_step * settings.host_positive_step);
    else
        step = bound(next, -settings.maximum_step, settings.maximum_step);
    value = bound(value + step, minimum, maximum);
    return value;
}

float crouch(float previous, float intent, float grind_crouch, float minimum, float maximum, float rate, float dt) {
    const float input = bound(1.0f - intent, minimum, maximum);
    const float physical = bound(1.0f - grind_crouch, minimum, maximum);
    const float desired = input - physical >= 0.0f ? physical : input;
    const float step = dt * rate;
    return bound(desired, previous - step, previous + step);
}

float mirrored_twist(float twist, bool mirrored) {
    if (!mirrored) return twist;
    // std::f32::consts::PI
    return twist >= 0.0f ? std::numbers::pi_v<float> - twist : -std::numbers::pi_v<float> - twist;
}

namespace facing {
bool backwards(const std::array<float, 3>& n, const std::array<float, 3>& b, bool ground_flag, bool mirrored) {
    // (-n.x).mul_add(b.z, n.z * b.x)
    const float side = std::fma(-n[0], b[2], n[2] * b[0]);
    // Native fcmpu/ble falls through on unordered as well as strictly positive.
    const bool positive_or_unordered = !(side <= 0.0f);
    return positive_or_unordered ^ ground_flag ^ mirrored;
}
} // namespace facing

} // namespace skate3::anim::core::grind_control
