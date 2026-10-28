// skate-core animation/pumping_channel.rs (Pumping 82BAC1B0).
#include "skate3/anim/core/pumping_channel.hpp"
#include <cmath>

namespace skate3::anim::core::pumping_channel {

Update State::update(float physics_pump, const std::array<bool, 5>& occupied, const Settings& s) {
    const float previous = value;
    float input = physics_pump / s.maximum_physics_pump;
    const float lower = -input >= 0.0f ? 0.0f : input;
    input = 1.0f - lower >= 0.0f ? lower : 1.0f;
    // 82BAC2F8 is fmadds; preserve the single final rounding.
    filtered = std::fma(input, s.input_blend, (1.0f - s.input_blend) * filtered);
    value = s.amplify.evaluate(filtered);
    Update update;
    if (!(previous > s.new_pump_threshold) && value > s.new_pump_threshold) {
        for (std::size_t index = 0; index < occupied.size(); ++index) {
            if (!occupied[index]) {
                update.start = index;
                break;
            }
        }
    }
    if (update.start) {
        channel = *update.start;
        peak = value;
    }
    if (value >= previous && value >= peak && channel) {
        peak = value;
        update.influence = std::pair{*channel, value};
    }
    return update;
}

} // namespace skate3::anim::core::pumping_channel
