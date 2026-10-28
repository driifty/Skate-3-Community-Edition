// TU3 BoardAdjust Update 82BA2BC8 (skate-game graph_host/action_board_adjust.rs).
// VERIFIED in the listing; see the header.
#include "skate3/anim/action/board_adjust.hpp"
#include "skate3/anim/input/graph_intents.hpp"
#include <bit>
#include <cmath>

namespace skate3::anim::action {

std::optional<std::pair<float, float>> BoardAdjustState::update(std::optional<float> magnitude, std::optional<float> angle,
                                                                std::uint32_t filter, bool negate_on_mirror, bool mirrored) {
    if (!magnitude || !angle) {
        // 82BA2E88: remove both outputs and reset both instance fields.
        begin();
        return std::nullopt;
    }
    float value = *angle;
    if (filter <= 7) value = input::apply_filter(value, filter);
    if (negate_on_mirror && mirrored) value *= -1.0f; // 82BA2D68: filter 1
    // 82BA2D70: crossing the +/-pi seam retains the previous side until the
    // raw (filtered, not wrapped) angle crosses back.
    const bool crossed = previous_angle_ * value < 0.0f && std::fabs(previous_angle_) > std::bit_cast<float>(0x3fc90fdbu);
    switch (wrap_) {
    case 0:
        if (crossed && previous_angle_ < 0.0f) wrap_ = 1;
        else if (crossed && previous_angle_ > 0.0f) wrap_ = 2;
        break;
    case 1:
        if (crossed && previous_angle_ > 0.0f) wrap_ = 0;
        break;
    case 2:
        if (crossed && previous_angle_ < 0.0f) wrap_ = 0;
        break;
    default: break;
    }
    previous_angle_ = value;
    const float output = wrap_ == 1 ? std::bit_cast<float>(0xc0490fdbu)   // 822F8908
                       : wrap_ == 2 ? std::bit_cast<float>(0x40490fdbu)   // 82060C44
                                    : value;
    return std::pair{*magnitude, output};
}

} // namespace skate3::anim::action
