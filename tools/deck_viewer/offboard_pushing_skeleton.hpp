#pragma once
// ==== retail object moving ==== Skeleton::UpdateOffBoardPushing (TU3 82BDF268), the skeleton half of PhysState_OffBoard_Pushing's
// Update (82D44A10 calls it at 82D451A0 while grabbing and at 82D45260 with zero motion otherwise), and the root update it alone
// calls, UpdateRootTransformsOffBoard (82BE1058; the Skate 2 port's 82B4492C, physical_player_offboard_feet_ik_session.rs
// try_update_pair_generic_offboard_roots). Transcribed from the TU3 listings 2026-11-06; research/OBJECT_DROPPER.md.
//
// 82BDF268(skeleton, Processed, turn f1, &motion r5, &hold point r7):
//   1. 82BDEE08: skate root 15760 = root 11920 x the record board 6480 (the viewer's biped_targets builds it from the OLD root).
//   2. 82BD41B0 + 82BDE310: the COM frame (15824 / 15872) is placed at the hold point, clamped to within 0.3 m (820D06C0) of the
//      previous COM position moved by the motion, with lift height 0 (wipeout_owner::ComLift::update on the OLD root).
//   3. 82BE1058 with the trajectory = identity rotation + world-to-animation rotation x motion, the turn, a zero correction and a
//      zero COM-velocity blend (`update_root`).
//   4. 82BDF3C0..82BDF474: Processed2468 |= 0x80000; Processed0..48 (and Skeleton15952) = root x drive frame 0 (12624, the mapped
//      record board): the board target.
//   5. Processed2480 bit 15 (0x8000): the held-board animation 82C041C0 (skeleton 11696 vt+116's frame, blended into 12496).
//   6. GeneralUpdate 82BDCA38 (the caller's existing IK / drives / targets path), then the next trajectory 12176 = identity.
#include "skeleton_root.hpp"
#include "foot_ik.hpp" // interpolate_affine 82E0A570

#include <cmath>

namespace offboard_pushing_skeleton {
namespace rf = skate3::viewer::reference;
using Frame = rf::Frame;
using V4 = rf::V4;

inline V4 add(const V4& a, const V4& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2], a[3] + b[3]}; }
inline V4 sub(const V4& a, const V4& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }
inline V4 scale(const V4& a, float k) { return {a[0] * k, a[1] * k, a[2] * k, a[3] * k}; }
inline V4 madd(const V4& a, float k, const V4& b) {
    return {std::fma(a[0], k, b[0]), std::fma(a[1], k, b[1]), std::fma(a[2], k, b[2]), std::fma(a[3], k, b[3])};
}
inline V4 cross(const V4& a, const V4& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0], 0.f}; }
// The two-refinement vector length the listings use (vrsqrtefp + two Newton steps; exactly 0 for 0).
inline float length(const V4& v) {
    const float squared = rf::dot3(v, v);
    return squared == 0.f ? 0.f : squared * rf::inverse_length_squared(squared, 2);
}

constexpr float kVecFloatSmall = std::bit_cast<float>(0x37800000u);  // Math::VECFLOAT_SMALL (830BD300, set at runtime)
constexpr float kPlaceRadius = std::bit_cast<float>(0x3E99999Au);    // 820D06C0: 0.3
constexpr float kMaxSkeletonDisp = std::bit_cast<float>(0x3C23D70Au); // 820D0330: 0.01
constexpr float kCollisionPushFraction = std::bit_cast<float>(0x3E4CCCCDu); // 820D0334: 0.2

// 82BD41B0: `point` if it lies within `maximum` of `origin`, else pulled onto that sphere (r4 = point, r5 = origin).
inline V4 clamp_point(const V4& point, const V4& origin, float maximum) {
    const V4 delta = sub(point, origin);
    const float distance = length(delta);
    if (maximum >= distance) return point;
    return madd(delta, maximum / distance, origin);
}

// 82BE0CC0 on the root: when its Y axis has left world up, blend 10 % (820641A8) towards the upright frame with the same Z
// heading (82E0A570), each step skipped on its own VECFLOAT_SMALL degeneracy test.
inline Frame world_up_correction(Frame frame) {
    constexpr V4 up{0.f, 1.f, 0.f, 0.f};
    const V4 deviation = cross(frame[1], up);
    if (!(rf::dot3(deviation, deviation) > kVecFloatSmall)) return frame;
    V4 right = cross(up, frame[2]);
    const float squared = rf::dot3(right, right);
    if (!(squared > kVecFloatSmall)) return frame;
    right = scale(right, rf::inverse_length_squared(squared, 2));
    const Frame target{right, up, cross(right, up), frame[3]};
    return skate3::viewer::reference::foot_ik::interpolate_affine(frame, target, std::bit_cast<float>(0x3DCCCCCDu));
}

// 82BDF2F8..82BDF3B4: the trajectory = identity rotation, translation = the world-to-animation rotation x the world motion.
inline Frame pushing_trajectory(const Frame& world_to_animation, const V4& motion) {
    Frame t = rf::kIdentity;
    V4 r{};
    for (std::size_t i = 0; i < 4; ++i)
        r[i] = std::fma(world_to_animation[2][i], motion[2], std::fma(world_to_animation[1][i], motion[1], world_to_animation[0][i] * motion[0]));
    t[3] = r;
    return t;
}

// 82BE1058 with pushing's arguments (correction 0, COM-velocity blend 0 so its 82BE13BC..82BE14E8 step never runs). `hook` is
// Skeleton16272, the skeleton collision's normal-error impulse.
struct RootTrace {
    bool hook_corrected{};
};
inline RootTrace update_root(rf::SkeletonRootFrames& roots, const Frame& trajectory, float turn, const V4& hook) {
    RootTrace trace;
    const V4 prior = roots.animation_to_world[3];           // 82BE108C: the translation before the update
    const auto [sine, cosine] = rf::sin_cos(turn);          // 82473A08
    const Frame yaw{V4{cosine, 0.f, -sine, 0.f}, V4{0.f, 1.f, 0.f, 0.f}, V4{sine, 0.f, cosine, 0.f}, V4{}}; // 822FB890 permutes
    roots.animation_to_world = world_up_correction(roots.animation_to_world); // 82BE1108: 82BE0CC0 on the root
    // 82BE110C..82BE1220: root x (trajectory x yaw), then 825C5710.
    Frame root = rf::orthonormalize(rf::compose_affine(roots.animation_to_world, rf::compose_affine(trajectory, yaw)));
    // 82BE1230..82BE13B8: the hook-to-hips correction. When the impulse is longer than 0.01, the root's move along it is raised so
    // the impulse is followed by at least 0.2 of what the move left uncovered.
    const float hook_length = length(hook);
    if (hook_length > kMaxSkeletonDisp) {
        const V4 direction = scale(hook, 1.f / hook_length);
        const V4 delta = sub(root[3], prior);
        const float along = rf::dot3(direction, delta);
        if (hook_length > along) {
            const float back = 0.f > along ? -along : 0.f;
            const float uncovered = 0.f > along ? hook_length : hook_length - along;
            root[3] = add(prior, madd(direction, std::fma(uncovered, kCollisionPushFraction, back), delta));
            trace.hook_corrected = true;
        }
    }
    // 82BE158C..82BE15AC: + (0, -0, 0) (822F88B4) + the zero correction; 82BE15B0..82BE1604: world-to-animation = rigid inverse.
    roots.animation_to_world = root;
    roots.world_to_animation = rf::inverse_rigid(root);
    return trace;
}

// Steps 2 and 3 of 82BDF268. Returns the COM placement for ComLift::update (the caller runs it on the OLD root first, as TU3 does
// before 82BE1058).
inline V4 com_placement(const V4& previous_com, const V4& motion, const V4& hold) {
    return clamp_point(hold, add(previous_com, motion), kPlaceRadius);
}

} // namespace offboard_pushing_skeleton
