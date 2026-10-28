#pragma once
// skate-core animation/pumping_channel.rs: Pumping behavior 82BAC1B0 and
// instance seeds 82BAC528. Settings are anim_motion/anim_pump.
// Provenance: RECOVERED per reference (82BAC2F8 fmadds kept as std::fma).
#include "skate3/anim/input/native_math.hpp"
#include <array>
#include <cstddef>
#include <optional>
#include <utility>

namespace skate3::anim::core::pumping_channel {

using input::PointGraph;

struct Settings {
    PointGraph<8> amplify;
    float input_blend{}, maximum_physics_pump{}, new_pump_threshold{}, blend_in{}, blend_out{};
};
struct Update {
    std::optional<std::size_t> start;                       // first unoccupied PUMPn
    std::optional<std::pair<std::size_t, float>> influence; // (channel, value)
};
struct State {
    float value{}, filtered{};
    std::optional<std::size_t> channel;
    float peak{};

    Update update(float physics_pump, const std::array<bool, 5>& occupied, const Settings& s);
};

} // namespace skate3::anim::core::pumping_channel
