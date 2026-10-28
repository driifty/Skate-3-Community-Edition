#pragma once
// Shared pose types for the animation modules (research/ANIMATION_GRAPH.md).
// Layout mirrors the reference's skate_core::animation::output::Sqt: four-lane
// scale, rotation quaternion (x, y, z, w) and translation, lane 3 of scale and
// translation 1.0. Values are raw single precision; nothing is renormalised here.
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace skate3::anim {

struct Sqt {
    std::array<float, 4> scale{1.f, 1.f, 1.f, 1.f};
    std::array<float, 4> rotation{0.f, 0.f, 0.f, 1.f};
    std::array<float, 4> translation{0.f, 0.f, 0.f, 1.f};
};

// Local (parent-relative) bone transforms in bank hierarchy order.
using Pose = std::vector<Sqt>;

// Ten decoded SQT words per bone as the VBR writer 82E88BA0 stores them:
// scale xyz, rotation xyzw, translation xyz (raw f32 bits).
using SqtWords = std::array<std::uint32_t, 10>;

// Words -> Sqt with lane 3 of scale and translation 1.0 (reference
// skate-game animation_pose.rs `sqt`). Channel weights are applied by playback.
inline Sqt sqt_from_words(const SqtWords& w) {
    const auto f = [&](std::size_t i) { return std::bit_cast<float>(w[i]); };
    Sqt s;
    s.scale = {f(0), f(1), f(2), 1.f};
    s.rotation = {f(3), f(4), f(5), f(6)};
    s.translation = {f(7), f(8), f(9), 1.f};
    return s;
}

} // namespace skate3::anim
