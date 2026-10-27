#pragma once
// TU3 BoardAdjust instance (+8 wrap, +12 previous angle). Port of skate-game
// graph_host/action_board_adjust.rs.
//
// VERIFIED in the TU3 listing:
//   Begin  82BA2BA8: +8 = 0, +12 = 0.0 (82165A10).
//   Update 82BA2BC8: looks up BoardAdjustAngle and BoardAdjustMag (both
//     required; otherwise 82BA2E88 removes both outputs and resets +8/+12);
//     publishes the magnitude, applies angleFilter (82BA0C20) when <= 7, then
//     negates through filter 1 when negateOnMirror and the actor is mirrored;
//     82BA2D70 seam test: previous*angle < 0 (fcmpu, unordered = no cross) and
//     |previous| > pi/2 (822538BC = 3FC90FDB); wrap 0 -> 1 (previous < 0) / 2
//     (previous > 0); 1 -> 0 on a cross with previous > 0; 2 -> 0 on a cross
//     with previous < 0; ordinals >= 3 unchanged. +12 stores the filtered
//     angle; the published angle is -pi (822F8908) for wrap 1, pi (82060C44)
//     for wrap 2, else the filtered angle.
//   End    82BA2EB8: removes MGIntentMag then MGIntentAngle; no reset.
#include <cstdint>
#include <optional>
#include <utility>

namespace skate3::anim::action {

class BoardAdjustState {
public:
    void begin() { *this = BoardAdjustState{}; }
    // Some((magnitude, angle)) publishes both; nullopt removes both outputs
    // (and has reset the instance).
    std::optional<std::pair<float, float>> update(std::optional<float> magnitude, std::optional<float> angle,
                                                  std::uint32_t filter, bool negate_on_mirror, bool mirrored);

private:
    std::uint32_t wrap_{};
    float previous_angle_{};
};

} // namespace skate3::anim::action
