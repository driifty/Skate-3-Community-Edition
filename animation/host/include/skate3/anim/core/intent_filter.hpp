#pragma once
// skate-core animation/intent_filter.rs: FilterMotionGraphIntent TU3
// 82BB1730/17D0/19F0 and 82BB1B78. Coefficients and limits are per graph
// update; only the ramp uses elapsed time.
// Provenance: RECOVERED per reference. Arithmetic follows the reference:
// binary32 throughout, std::fma exactly where it uses mul_add, and its
// subtract/select limit ordering (unordered input included).
#include <array>
#include <cstdint>
#include <optional>
#include <utility>

namespace skate3::anim::core::intent_filter {

struct Settings {
    float starting_value{};                  // startingValue, default 0
    float default_value{};                   // defaultValue, default 0
    float scale{};                           // scale, default 1
    std::array<std::uint32_t, 4> filters{};  // filter1|filter, filter2, fakieFilter, mirrorFilter (82BA0A48)
    std::optional<float> ramp_time;          // rampTime presence
    float blend_rising{};                    // blendRising, default blend (default 1)
    float blend_falling{};                   // blendFalling, default blend
    std::optional<float> blend_out;          // blendOut
    std::optional<float> clamp_velocity;     // clampVel
    std::optional<float> clamp_acceleration; // clampAcc
    bool operator==(const Settings&) const = default;
};

struct State {
    float elapsed{};
    float previous_delta{};
    float value{};
    bool operator==(const State&) const = default;
};

// Begin publishes startingValue directly, without scaling or filtering.
float begin(State& state, const Settings& settings);

// `stance` is the live animation component's (fakie, mirrored) getter pair.
float update(State& state, const Settings& settings, std::optional<float> input, float dt, std::pair<bool, bool> stance);

// 82BA8720 over the constructor's (0,0),(rampTime,1) keys (82BB1570..15BC);
// lower_bound compares the float bits as signed integers. Exposed for tests.
float ramp(float elapsed, float time);

} // namespace skate3::anim::core::intent_filter
