// skate-core animation/intent_filter.rs (FilterMotionGraphIntent 82BB1730/17D0/19F0, 82BB1B78).
#include "skate3/anim/core/intent_filter.hpp"
#include "skate3/anim/input/graph_intents.hpp"
#include <bit>
#include <cmath>
#include <cstddef>

namespace skate3::anim::core::intent_filter {

namespace {
float limit_delta(float value, float lower, float upper) {
    // Preserve the original subtract/select ordering, including unordered input.
    const float selected = lower - value >= 0.0f ? lower : value;
    return upper - selected >= 0.0f ? selected : upper;
}
} // namespace

float ramp(float elapsed, float time) {
    // 82BA8720 uses signed integer comparisons of float bits in lower_bound.
    // Constructor 82BB1570..15BC supplies precisely (0,0),(rampTime,1).
    const std::array<float, 2> keys{0.0f, time};
    std::size_t begin = 0;
    std::size_t count = 2;
    while (count != 0) {
        const std::size_t step = count / 2;
        const std::size_t middle = begin + step;
        if (std::bit_cast<std::int32_t>(keys[middle]) < std::bit_cast<std::int32_t>(elapsed)) {
            begin = middle + 1;
            count -= step + 1;
        } else {
            count = step;
        }
    }
    switch (begin) {
    case 0: return 0.0f;
    case 2: return 1.0f;
    default: return std::fma((1.0f - 0.0f) / (time - 0.0f), elapsed - 0.0f, 0.0f);
    }
}

float begin(State& state, const Settings& settings) {
    state.elapsed = 0.0f;
    state.previous_delta = 0.0f;
    state.value = settings.starting_value;
    return state.value;
}

float update(State& state, const Settings& settings, std::optional<float> input, float dt, std::pair<bool, bool> stance) {
    state.elapsed += dt;
    // Filters enabled (true, true, fakie, mirrored); kinds above 7 are skipped
    // (input::filter_chain is the same 82BA0C20 chain with a present stance).
    const float target = input::filter_chain(settings.scale * input.value_or(settings.default_value), settings.filters, stance);
    float blend = target < state.value ? settings.blend_falling : settings.blend_rising;
    if (input) {
        if (settings.ramp_time) blend = ramp(state.elapsed, *settings.ramp_time) * blend;
    } else if (settings.blend_out) {
        blend = *settings.blend_out;
    }
    // 82BB194C..1968: separate target product, then fmadds, then subtract.
    const float weighted_target = blend * target;
    const float candidate = std::fma(1.0f - blend, state.value, weighted_target);
    float delta = candidate - state.value;
    if (settings.clamp_acceleration) {
        const float limit = *settings.clamp_acceleration;
        delta = limit_delta(delta, state.previous_delta - limit, state.previous_delta + limit);
    }
    if (settings.clamp_velocity) {
        const float limit = *settings.clamp_velocity;
        delta = limit_delta(delta, -limit, limit);
    }
    state.previous_delta = delta;
    state.value = delta + state.value;
    return state.value;
}

} // namespace skate3::anim::core::intent_filter
