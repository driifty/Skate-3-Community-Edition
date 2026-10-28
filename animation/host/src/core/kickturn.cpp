// skate-core animation/kickturn.rs (KickTurnSteering 82BAE430 / 82BAE4A8).
#include "skate3/anim/core/kickturn.hpp"
#include <cmath>

namespace skate3::anim::core::kickturn {
namespace {
// Source fsel(-value, 0, value), then fsel(max - lower, lower, max).
// Preserves source unordered handling: a NaN selects the upper bound.
float bound(float value, float maximum) {
    const float lower = -value >= 0.0f ? 0.0f : value;
    return maximum - lower >= 0.0f ? lower : maximum;
}
} // namespace

void State::begin(const Settings& settings) {
    *this = State{};
    // 82BAE480 seeds the unscaled curve value, before applying max_height.
    previous_height = settings.height.evaluate(0.0f);
}

Output State::update(float dt, float intent, const Parameters& parameters, const Settings& settings) {
    if (!first_update) elapsed += dt;
    const float phase = bound(elapsed / animation_length, 1.0f);
    const float spin_curve = settings.spin.evaluate(phase);
    const float height_curve = settings.height.evaluate(phase);
    // 82BAE660 fmadds, followed by separate 82BAE670 fmuls. TU3 fixes the
    // blend coefficient at 0.5; the S2 debug alternatives are absent.
    const float sum = std::fma(height_curve, parameters.max_height, previous_height);
    const float height = bound(sum * 0.5f, parameters.max_height);
    previous_height = height;
    if (intent != 0.0f) last_nonzero_intent = intent;
    const float sign = last_nonzero_intent >= 0.0f ? 1.0f : -1.0f;
    const Output output{-height, (parameters.spin_scale * sign) * spin_curve};
    first_update = false;
    return output;
}

} // namespace skate3::anim::core::kickturn
