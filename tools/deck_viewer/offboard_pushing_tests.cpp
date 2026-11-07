// ==== retail object moving ==== Units for offboard_pushing.hpp (TU3 PhysState_OffBoard_Pushing): ComputeTargetHandIK 82D45D30,
// Start / UpdateTargetHandIKBlend 82D46218 / 82D463D8, CalculateSkeletonPosition 82D46610, the hand IK blend step, FillPhysOut's
// record and MoveObject 82D45318, the skeleton update (offboard_pushing_skeleton.hpp) and Enter's board drop 82D44300..44364
// (offboard_possession.hpp pushing_board::enter). Synthetic (no game data), plus `--stock DB.BIG`: the TU3 attribute keys these
// read are present in the user's db.big.
//   skate3_offboard_pushing_tests                 synthetic checks
//   skate3_offboard_pushing_tests --stock DB.BIG  stock tuning (skips, exit 0, without db.big)
#include "offboard_pushing.hpp"
#include "offboard_pushing_skeleton.hpp"
#include "offboard_possession.hpp" // pushing_board::enter (Pushing::Enter 82D44300..44364)

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace op = offboard_pushing;
namespace {
int failures = 0, checks = 0;
void check(bool ok, const char* what) {
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}
bool near(float a, float b, float tolerance = 1e-4f) { return std::fabs(a - b) <= tolerance; }
bool near(const op::V& a, const op::V& b, float tolerance = 1e-4f) {
    return near(a[0], b[0], tolerance) && near(a[1], b[1], tolerance) && near(a[2], b[2], tolerance);
}
op::Graph constant(float value, float end = 1.f) {
    op::Graph g;
    g.header = {0.f, 0.f, end, 1.f};
    for (std::size_t i = 0; i < 8; ++i) {
        g.x[i] = end * static_cast<float>(i) / 7.f;
        g.y[i] = value;
    }
    return g;
}
op::Tuning tuning() {
    op::Tuning t;
    t.skeleton_distance = .7f;
    t.skeleton_max_speed = 8.f;
    t.end_exclusion = .25f;
    t.skeleton_movement = constant(.25f, .7f);
    t.alignment = constant(1.f, .5f);
    t.grab_position_blend = constant(0.f, .35f);
    t.grab_direction_blend = constant(0.f, 1.f);
    t.force_mass_scale = t.torque_scale = t.max_rot_speed = constant(1.f);
    return t;
}
// A straight 4 m rail along +X at height 0.5, the skater 0.9 m in front of it (-Z side).
op::Spline rail() {
    op::Spline s;
    for (int i = 0; i <= 4; ++i) s.points.push_back(op::V{static_cast<float>(i), .5f, 0.f, 0.f});
    s.p1 = s.points.front();
    s.p2 = s.points.back();
    s.length = 4.f;
    return s;
}
const op::V hips{1.5f, .9f, -.9f, 0.f};
const op::V left_hand{1.8f, .9f, -.3f, 0.f}, right_hand{1.4f, .9f, -.3f, 0.f};

void transforms() {
    const op::M m{op::V{0.f, 0.f, -1.f, 0.f}, op::V{0.f, 1.f, 0.f, 0.f}, op::V{1.f, 0.f, 0.f, 0.f}, op::V{3.f, 1.f, 2.f, 1.f}};
    const op::V p{.25f, -.5f, 2.f, 0.f};
    check(near(op::inverse_transform_point(m, op::transform_point(m, p)), p), "inverse_transform_point undoes transform_point");
    check(near(op::transform_point(m, op::V{1.f, 0.f, 0.f, 0.f}), op::V{3.f, 1.f, 1.f, 0.f}), "transform_point: X column plus translation");
    check(near(op::plane_angle_y(op::V{1.f, 0.f, 0.f, 0.f}, op::V{0.f, 0.f, -1.f, 0.f}), 1.5707964f), "plane angle +X -> -Z is +90 degrees about +Y");
    check(op::plane_angle_y(op::V{1.f, 0.f, 0.f, 0.f}, op::V{}) == 0.f, "plane angle of a zero vector is 0");
}

void position_and_hands() {
    op::State s(tuning());
    auto spline = rail();
    s.update_spline(spline, hips, true, 50.f, 100.f);
    check(near(s.grip_offset, 1.5f), "first UpdateSpline: grip at the hips' projection");
    check(!s.swapped, "skater on the consistent side: no reversal");
    check(near(s.position_at(spline, 2.25f), op::V{2.25f, .5f, 0.f, 0.f}), "position_at walks the authored points");
    check(near(s.position_at(spline, -1.f), spline.p1), "position_at below 0 is p1");
    s.compute_target_hand_ik(spline, left_hand, right_hand, op::V{1.f, 0.f, 0.f, 0.f});
    const auto& h = s.current_hands;
    check(near(h[3], op::V{1.5f, .5f, 0.f, 0.f}), "hands origin at the grip");
    check(near(h[0], op::V{1.f, 0.f, 0.f, 0.f}), "hands X from the minus to the plus side");
    check(near(h[2], op::V{0.f, 0.f, 1.f, 0.f}), "hands Z = -push normal (towards the rail from the skater)");
    check(near(h[1], op::V{0.f, 1.f, 0.f, 0.f}), "hands Y = Z x X");
    check(near(s.current_left_offset, op::V{.2f, 0.f, 0.f, 0.f}) && near(s.current_right_offset, op::V{-.2f, 0.f, 0.f, 0.f}),
          "hand offsets half the raw hand span either side");
    check(s.hand_ik_targets_locked, "the side latch is set");
    check(near(s.spline_dir, op::V{1.f, 0.f, 0.f, 0.f}), "flat spline direction minus -> plus");
    s.update_target_hand_ik_blend();
    check(near(s.hands[3], h[3]) && near(s.hands_position, h[3]) && near(s.blended_left_offset, s.current_left_offset),
          "not blending: the blended hands are the current ones");
    // A reversed spline walks its points backwards.
    s.swapped = true;
    check(near(s.position_at(spline, 1.f), op::V{3.f, .5f, 0.f, 0.f}), "position_at walks a swapped spline from the far end");
}

void hand_blend() {
    op::State s(tuning());
    auto spline = rail();
    s.update_spline(spline, hips, true, 50.f, 100.f);
    s.compute_target_hand_ik(spline, left_hand, right_hand, op::V{1.f, 0.f, 0.f, 0.f});
    s.update_target_hand_ik_blend();
    // Move to a grip 1 m further: at 0.2 m/s * 60 = 12 m/s the blend takes 1 / 12 s, i.e. under one frame -> no blend (TU3 also
    // clears the flag, unlike the Skate 2 port).
    s.grip_offset = 2.5f;
    s.compute_target_hand_ik(spline, left_hand, right_hand, op::V{1.f, 0.f, 0.f, 0.f});
    s.is_blending_spline = true;
    s.start_target_hand_ik_blend(.2f);
    check(!s.is_blending_spline && s.spline_blend_coeff == -1.f && near(s.hands[3], s.current_hands[3]),
          "StartTargetHandIKBlend: under one frame ends the blend and takes the current hands");
    // A slow blend: 1 m / (speed * 60) = 40 frames -> adjust -1/40.
    s.grip_offset = 3.5f;
    s.compute_target_hand_ik(spline, left_hand, right_hand, op::V{1.f, 0.f, 0.f, 0.f});
    s.start_target_hand_ik_blend(1.f / (40.f * op::kUpdateRate));
    check(s.is_blending_spline && near(s.spline_blend_adjust, -1.f / 40.f, 1e-3f), "StartTargetHandIKBlend: 40 frames");
    check(near(s.spline_blend_coeff, 1.f - 1.f / 40.f, 1e-3f), "the start steps the coefficient once");
    check(near(s.hands[3][0], 2.5f + 1.f / 40.f, 2e-3f), "the blended hands move 1/40 of the way");
    for (int i = 0; i < 60; ++i) s.update_target_hand_ik_blend();
    // The authored end test is signed (coefficient < adjust * 0.001, with adjust < 0): the clamped coefficient stops at 0, the
    // flag stays set and the blend keeps producing the current hands.
    check(s.spline_blend_coeff == 0.f && s.is_blending_spline && near(s.hands[3], s.current_hands[3]), "the blend settles on the current hands");
}

void skeleton_position() {
    op::State s(tuning());
    auto spline = rail();
    const op::M effective{op::V{-1.f, 0.f, 0.f, 0.f}, op::V{0.f, 1.f, 0.f, 0.f}, op::V{0.f, 0.f, 1.f, 0.f}, op::V{1.5f, 0.f, -.9f, 1.f}};
    s.enter(spline, hips, 50.f, 100.f, left_hand, right_hand, effective[0], op::V{1.5f, .9f, -.9f, 0.f});
    check(near(s.target_push_normal, op::V{0.f, 0.f, -1.f, 0.f}), "Enter: target push normal towards the skater");
    s.world_grab_z = 0.f; // skip the initial-grab blend for the plain terms
    s.update_target_hand_ik_blend();
    s.time_grabbing = .35f;
    s.calculate_skeleton_position(effective, .05f, .5f);
    // The hands' flat midpoint (1.6, -0.3) moves to the grip (1.5, 0): correction (-0.1, 0, 0.3) * movement 0.25.
    check(near(s.world_position_delta, op::V{-.025f, -.025f, .075f, 0.f}), "delta: movement * (grip - flat hands mid), minus the clamped height");
    check(near(s.anim_crouch, .5f + .04f), "crouch integrates -0.1 * (grip y - hands mid y)");
    check(near(s.approximate_skeleton_speed, op::V{}), "speed zero inside kMOVOBJ_NoSpeedTimeout");
    check(near(s.align_angle, 3.1415927f) || near(s.align_angle, -3.1415927f), "align: hands direction -X against the spline +X");
    check(near(s.hand_left_target, op::V{1.7f, .5f, 0.f, 0.f}) && near(s.hand_right_target, op::V{1.3f, .5f, 0.f, 0.f}),
          "hand IK targets: the blended hands' offsets on the spline");
    check(!s.hand_ik_targets_valid, "no initial grab: the targets are not marked valid");
    // Max speed clamp: 8 m/s * 1/60.
    s.tuning.skeleton_movement = op::Graph{};
    s.tuning.skeleton_movement = constant(100.f, .7f);
    s.calculate_skeleton_position(effective, .5f, 0.f);
    const op::V flat{s.world_position_delta[0], 0.f, s.world_position_delta[2], 0.f};
    check(near(std::sqrt(op::dot(flat, flat)), 8.f * op::kUpdateTime, 1e-5f), "delta clamped to the maximum skeleton speed");
    // The minimum delta: below 0.01 m the delta is scaled by 0.1.
    s.tuning.skeleton_movement = constant(.01f, .7f);
    s.calculate_skeleton_position(effective, .5f, 0.f);
    check(near(s.world_position_delta, op::V{-.0001f, 0.f, .0003f, 0.f}, 1e-6f), "below kMOVOBJ_worldPositionMinDelta the delta is scaled by 0.1");
    // The crouch clamps to [0, 1].
    s.anim_crouch = .995f;
    s.calculate_skeleton_position(effective, .5f, 0.f);
    check(s.anim_crouch == 1.f, "crouch clamps at 1");
    // Speed after the timeout: the blended finite difference of the target point.
    s.approximate_skeleton_position = op::V{1.5f, 0.f, -.6f, 0.f};
    s.approximate_skeleton_speed = op::V{};
    s.calculate_skeleton_position(effective, .5f, 0.f);
    check(near(s.approximate_skeleton_speed, op::V{0.f, 0.f, -.1f * .15f * op::kUpdateRate, 0.f}, 1e-3f), "speed: 0.15 of the move per tick * 60");
    const auto r = s.anim_object_record();
    check(near(r[0], s.approximate_skeleton_speed[2]) && near(r[1], 0.f) && r[4] == s.anim_crouch, "FillPhysOut record: speed along hands Z, crouch");
}

void initial_grab() {
    op::State s(tuning());
    s.tuning.grab_position_blend = constant(1.f, .35f);
    s.tuning.grab_direction_blend = constant(1.f, 1.f);
    s.tuning.world_grab_z = .72f;
    s.tuning.world_grab_y = 1.2f;
    auto spline = rail();
    const op::M effective{op::V{-1.f, 0.f, 0.f, 0.f}, op::V{0.f, 1.f, 0.f, 0.f}, op::V{0.f, 0.f, 1.f, 0.f}, op::V{1.5f, 0.f, -.9f, 1.f}};
    s.enter(spline, hips, 50.f, 100.f, left_hand, right_hand, effective[0], op::V{1.5f, .9f, -.9f, 0.f});
    s.update_target_hand_ik_blend();
    s.calculate_skeleton_position(effective, 0.f, 0.f);
    // initial hand = effective * (0, 1.2, 0.72 + 0.125) = (1.5, 1.2, -0.055); the anchor (grip) is (1.5, 0.5, 0).
    check(near(s.world_position_delta, op::V{0.f, 0.f, .055f * .25f, 0.f}), "initial grab: the authored reach point stands in for the hands");
    check(near(s.anim_crouch, .35f), "initial grab: crouch 0.5 - 0.5 * (1.2 - 0.9)");
    check(s.hand_ik_targets_valid == false, "position blend 1: remaining 0 is not above the IK level");
    s.calculate_skeleton_position(effective, 1.5f, 0.f);
    check(near(s.world_position_delta, op::V{-.025f, 0.f, .075f, 0.f}), "after the blend's end the raw-hand midpoint is used");
}

// MoveObject 82D45318 as TU3 does it (re-transcribed 2026-11-06).
op::State pusher() {
    op::Tuning t = tuning();
    t.forward_limit = 3.f;
    t.backward_limit = 2.f;
    t.sideways_limit = 2.5f;
    t.maximum_force = 20.f;
    t.maximum_torque = 6.f;
    t.normal_tolerance = .1f;
    t.velocity_pid = t.angular_pid = {20.f, 0.f, 40.f, .1f};
    t.rotation_from_push = constant(0.f);
    t.rotation_speed = constant(1.f);
    t.force_mass_scale = constant(.5f, 300.f);
    op::State s(t);
    auto spline = rail();
    const op::M effective{op::V{-1.f, 0.f, 0.f, 0.f}, op::V{0.f, 1.f, 0.f, 0.f}, op::V{0.f, 0.f, 1.f, 0.f}, op::V{1.5f, 0.f, -.9f, 1.f}};
    s.enter(spline, hips, 50.f, 100.f, left_hand, right_hand, effective[0], op::V{1.5f, .9f, -.9f, 0.f});
    s.update_target_hand_ik_blend();
    return s;
}
void move_object() {
    check(near(op::wrap(3.1415927f), 3.1415927f) && near(op::wrap(-3.1415927f), 3.1415927f), "wrap: half a turn stays +pi (floor form)");
    check(near(op::wrap(4.712389f), -1.5707964f), "wrap: three quarters of a turn is -pi/2");
    auto spline = rail();
    spline.body_position = op::V{2.f, .5f, 0.f, 0.f}; // lever -0.5 about the grip
    {
        op::State s = pusher();
        check(near(s.force_mass_scale, .5f), "UpdateSpline: the mass curve's force scale (+1152)");
        // Forward: 1 x 3 x 0.5 towards the rail; PID 20 / 40 on 1.5 m/s = 90 N, clamped to 20, then 4 N per tick from 0.
        auto f = s.move_object(spline, op::Controls{1.f, 0.f, 0.f}, 0.f);
        check(near(s.pid_object_vel.last_error, op::V{0.f, 0.f, 1.5f, 0.f}), "target velocity: forward limit x force scale");
        check(near(f.force, op::V{0.f, 0.f, 4.f, 0.f}) && near(s.applied_force, f.force), "jerk limit: 4 N per tick on the applied force");
        check(near(s.smoothed_force, op::V{0.f, 0.f, .4f, 0.f}), "smoothing 0.1 / 0.9");
        check(near(s.pid_object_vel.output, f.force), "the PID output is set to the applied force");
        f = s.move_object(spline, op::Controls{1.f, 0.f, 0.f}, 0.f);
        check(near(f.force, op::V{0.f, 0.f, 8.f, 0.f}), "jerk limit: second tick 8 N");
        check(s.time_without_forces == 0.f, "a force request resets the idle time");
        check(near(f.torque, op::V{}), "no turn: no torque");
        // Backward uses the backward limit.
        s.move_object(spline, op::Controls{-1.f, 0.f, 0.f}, 0.f);
        check(near(s.pid_object_vel.last_error, op::V{0.f, 0.f, -1.f, 0.f}), "backward limit x force scale");
    }
    {   // Turning: rotation speed -1 (curve 1 x input 1 x max rotation 1) latches the normal; the lever pushes back 0.5 x 0.25.
        op::State s = pusher();
        const auto f = s.move_object(spline, op::Controls{0.f, 0.f, 1.f}, 0.f);
        check(near(s.pid_object_vel.last_error, op::V{0.f, 0.f, .125f, 0.f}), "push from turn: -lever velocity x -0.25");
        check(near(f.torque, op::V{0.f, -6.f, 0.f, 0.f}), "yaw PID clamped to the maximum torque, no torque scale");
        check(near(s.angular_speed, 0.f), "no turn of the hands normal yet: +1192 = 0");
    }
    {   // Idle: no force request counts the idle time, and TU3 applies no fade: a drifting object is braked by the full PID
        // force (20 x -0.05 + 40 x -0.05 = -3 N, inside the 4 N jerk limit).
        op::State s = pusher();
        auto drifting = spline;
        drifting.velocity = op::V{0.f, 0.f, .05f, 0.f};
        const auto f = s.move_object(drifting, op::Controls{}, 0.f);
        check(near(s.time_without_forces, op::kUpdateTime), "idle time counts up");
        check(near(f.force, op::V{0.f, 0.f, -3.f, 0.f}), "no idle fade: the full PID force brakes the object");
    }
    {   // The record flag at +272 doubles the target velocity and publishes its speed.
        op::State s = pusher();
        auto flagged = spline;
        flagged.word_272 = 1u;
        s.move_object(flagged, op::Controls{1.f, 0.f, 0.f}, 0.f);
        check(s.boosted && near(s.boosted_speed, 3.f) && near(s.pid_object_vel.last_error, op::V{0.f, 0.f, 3.f, 0.f}),
              "record word 272: velocity x 2, speed published");
        s.move_object(spline, op::Controls{1.f, 0.f, 0.f}, 0.f);
        check(!s.boosted && s.boosted_speed == 0.f, "the flag clears each tick");
    }
    {   // An active collision response raises the velocity along half the collision offset to at least its length.
        op::State s = pusher();
        s.collision_offset_active = true;
        s.skeleton_collision_offset = op::V{0.f, 0.f, -1.f, 0.f};
        s.move_object(spline, op::Controls{1.f, 0.f, 0.f}, 0.f);
        check(near(s.pid_object_vel.last_error, op::V{0.f, 0.f, -.5f, 0.f}), "collision response: the velocity along the offset is at least 0.5");
    }
    {   // Small drift of the hands normal below the tolerance keeps the target normal; past it, the target follows.
        op::State s = pusher();
        const op::V before = s.target_push_normal;
        s.current_hands[2] = op::V{std::sin(.05f), 0.f, std::cos(.05f), 0.f};
        s.move_object(spline, op::Controls{}, 0.f);
        check(near(s.target_push_normal, before), "drift 0.05 rad < tolerance 0.1: target kept");
        s.current_hands[2] = op::V{std::sin(.2f), 0.f, std::cos(.2f), 0.f};
        s.move_object(spline, op::Controls{}, 0.f);
        check(near(s.target_push_normal, op::neg(s.current_hands[2])), "drift 0.2 rad > tolerance: target re-latched");
        check(near(s.angular_speed, .15f * op::kUpdateRate, .05f), "+1192: |turn of the push normal| x 60");
    }
}

// Update's hold point (82D4508C..82D45180) and Skeleton::UpdateOffBoardPushing 82BDF268 / UpdateRootTransformsOffBoard 82BE1058.
void skeleton_update() {
    namespace ops = offboard_pushing_skeleton;
    {   // The hold point: target = current grip + 0.65 x target push normal at effective y + 0.72, approached by the speed step
        // plus at most 0.1 m per tick.
        op::State s = pusher();
        s.hold_point = op::V{1.5f, .9f, -2.f, 0.f};
        s.approximate_skeleton_speed = op::V{};
        s.update_hold_point(0.f);
        // target (1.5, 0.72, -0.65); error (0, -0.18, 1.35); no step, so 0.1 m along the error.
        const float n = std::sqrt(.18f * .18f + 1.35f * 1.35f);
        check(near(s.hold_point, op::V{1.5f, .9f - .1f * .18f / n, -2.f + .1f * 1.35f / n, 0.f}), "hold point: 0.1 m per tick towards the target");
        s.hold_point = op::V{1.5f, .72f, -.6f, 0.f};
        s.update_hold_point(0.f);
        check(near(s.hold_point, op::V{1.5f, .72f, -.65f, 0.f}), "hold point: within reach it lands on the target");
        s.hold_point = op::V{1.5f, .72f, -2.f, 0.f};
        s.approximate_skeleton_speed = op::V{0.f, 0.f, 6.f, 0.f}; // 0.1 m per tick
        s.update_hold_point(0.f);
        check(near(s.hold_point, op::V{1.5f, .72f, -1.8f, 0.f}), "hold point: the speed step plus 0.1 m");
    }
    {   // CalculateCollisionResponse: offset x 0.95 + Skeleton16304 x 0.5, active above 0.005 m; ConsiderEmergencyExit above 0.2 m.
        op::State s = pusher();
        s.calculate_collision_response(op::V{0.f, 0.f, .002f, 0.f});
        check(near(s.skeleton_collision_offset, op::V{0.f, 0.f, .001f, 0.f}) && !s.collision_offset_active, "collision response below 0.005 m: inactive");
        s.calculate_collision_response(op::V{0.f, 0.f, .02f, 0.f});
        check(near(s.skeleton_collision_offset, op::V{0.f, 0.f, .00095f + .01f, 0.f}) && s.collision_offset_active, "collision response: blend 0.95 / 0.5");
        s.consider_emergency_exit(op::V{0.f, .19f, 0.f, 0.f});
        check(!s.emergency_exit, "emergency exit: 0.19 m is not enough");
        s.consider_emergency_exit(op::V{0.f, .21f, 0.f, 0.f});
        s.consider_emergency_exit(op::V{});
        check(s.emergency_exit, "emergency exit: latched past 0.2 m");
    }
    using V4 = ops::V4;
    check(near(ops::clamp_point(V4{3.f, 0.f, 0.f, 0.f}, V4{}, 1.f), op::V{1.f, 0.f, 0.f, 0.f}) &&
              near(ops::clamp_point(V4{.5f, 0.f, 0.f, 0.f}, V4{}, 1.f), op::V{.5f, 0.f, 0.f, 0.f}),
          "82BD41B0 clamp_point");
    check(near(ops::com_placement(V4{0.f, 1.f, 0.f, 1.f}, V4{.1f, 0.f, 0.f, 0.f}, V4{1.f, 1.f, 0.f, 0.f}), op::V{.4f, 1.f, 0.f, 0.f}),
          "COM placement: the hold point within 0.3 m of the moved COM");
    {   // 82BE1058: the motion moves the root in world space whatever its heading; the turn yaws it about its Y.
        skate3::viewer::reference::SkeletonRootFrames roots;
        const float c = std::cos(.5f), sn = std::sin(.5f);
        roots.animation_to_world = {V4{c, 0.f, -sn, 0.f}, V4{0.f, 1.f, 0.f, 0.f}, V4{sn, 0.f, c, 0.f}, V4{2.f, 0.f, 3.f, 1.f}};
        roots.world_to_animation = ops::rf::inverse_rigid(roots.animation_to_world);
        const V4 motion{.1f, 0.f, -.2f, 0.f};
        const auto trace = ops::update_root(roots, ops::pushing_trajectory(roots.world_to_animation, motion), .25f, V4{});
        check(near(roots.animation_to_world[3], op::V{2.1f, 0.f, 2.8f, 0.f}), "root update: world motion added to the root translation");
        const float heading = std::atan2(roots.animation_to_world[2][0], roots.animation_to_world[2][2]);
        check(near(heading, .75f, 1e-3f), "root update: the turn adds to the heading about +Y");
        check(!trace.hook_corrected, "no impulse: no hook correction");
        check(near(ops::rf::compose_affine(roots.animation_to_world, roots.world_to_animation)[3], op::V{}), "world-to-animation is the inverse");
        // A skeleton collision impulse longer than 0.01 m: the root's move along it is raised to cover 0.2 of the rest.
        const V4 before = roots.animation_to_world[3];
        const auto t2 = ops::update_root(roots, ops::pushing_trajectory(roots.world_to_animation, V4{}), 0.f, V4{0.f, 0.f, .5f, 0.f});
        check(t2.hook_corrected && near(roots.animation_to_world[3], op::V{before[0], before[1], before[2] + .1f, 0.f}),
              "hook correction: 0.2 of the 0.5 m impulse");
        // A tilted root is pulled 10 % back towards upright (82BE0CC0).
        roots.animation_to_world = ops::rf::orthonormalize({V4{1.f, 0.f, 0.f, 0.f}, V4{0.f, std::cos(.2f), std::sin(.2f), 0.f},
                                                            V4{0.f, -std::sin(.2f), std::cos(.2f), 0.f}, V4{0.f, 0.f, 0.f, 1.f}});
        ops::update_root(roots, ops::pushing_trajectory(roots.world_to_animation, V4{}), 0.f, V4{});
        const float tilt = std::acos(std::clamp(roots.animation_to_world[1][1], -1.f, 1.f));
        check(tilt < .2f && tilt > .15f, "world-up correction: 10 % back towards upright per update");
    }
}

void ik_blend() {
    op::State s(tuning());
    s.hand_ik_targets_valid = true;
    for (int i = 0; i < 4; ++i) s.step_hand_ik_blend();
    check(near(s.ik_blend_value, .8f), "IK blend ramps by 0.2");
    for (int i = 0; i < 4; ++i) s.step_hand_ik_blend();
    check(s.ik_blend_value == 1.f, "IK blend clamps at 1");
    s.hand_ik_targets_valid = false;
    for (int i = 0; i < 7; ++i) s.step_hand_ik_blend();
    check(s.ik_blend_value == 0.f, "IK blend falls to 0");
}

// Pushing::Enter's board drop (82D44300..82D44364): offboard_possession.hpp pushing_board::enter on the SkateboardController.
namespace obr = skate3::viewer::reference::offboard;
struct DropRecorder { // the board / solver effects, in call order (collision volumes: +6 on, -6 off)
    std::vector<int> calls;
    void enable_animation_soft() { calls.push_back(0); }
    void enable_animation_angular_only() { calls.push_back(1); }
    void disable_animation() { calls.push_back(2); }
    void disable_linear_drive() { calls.push_back(3); }
    void standard_board() { calls.push_back(4); }
    void released_board() { calls.push_back(5); }
    void collision_volumes(bool enabled) { calls.push_back(enabled ? 6 : -6); }
    void clear_alignment() { calls.push_back(7); }
    template <class T> void alignment(const T&) { calls.push_back(8); }
    template <class T> void velocity(const T&) { calls.push_back(9); }
    template <class T> void position(const T&) { calls.push_back(10); }
    template <class T> void hook_frame(const T&) { calls.push_back(11); }
    template <class T> void target_position_velocity(const T&) { calls.push_back(12); }
    template <class T> void torque(const T&) { calls.push_back(13); }
};
void board_drop() {
    using Fields = obr::player_lifecycle::SkateboardControllerFields;
    obr::board_manager::Owner owner{};
    obr::board_possession::lifecycle::Observation o{};
    o.processed.board_frame_64 = obr::IDENTITY;
    o.processed.board_frame_64[3] = {1.f, .1f, 2.f, 1.f};
    int observed = 0;
    const auto observe = [&] { ++observed; return o; };
    for (const std::uint32_t held : {0u, 1u, 5u}) { // stopped / held / carried
        owner.state.selected_hand_424 = 0;
        Fields f{5, held, true};
        DropRecorder e;
        const bool ran = obr::pushing_board::enter(f, owner, observe, e);
        check(ran && f.state_448 == 2 && f.word_444 == 0 && f.system_on_452, "board drop: stopped / held / carried -> let go, 448 = 2");
        check((e.calls == std::vector<int>{2, 5, 6, 7}), "board drop: LetGoOfSkateboard 82D75440's effects in order");
        check(owner.state.selected_hand_424 == 2, "board drop: the hand drive is released");
    }
    { // returning -> the hide 82D755E0
        owner.state.selected_hand_424 = 1;
        owner.state.retrieval.elapsed_192 = 1.f;
        Fields f{5, 4, true};
        DropRecorder e;
        const bool ran = obr::pushing_board::enter(f, owner, observe, e);
        check(ran && f.state_448 == 3 && f.word_444 == 0, "board drop: returning -> hidden, 448 = 3");
        check((e.calls == std::vector<int>{-6, 3, 7, 1}), "board drop: the hide's effects in order (volumes off first)");
        check(owner.state.selected_hand_424 == 2 && owner.state.retrieval.elapsed_192 == 0.f &&
                  owner.state.retrieval.initial_0[3] == o.processed.board_frame_64[3],
              "board drop: the hide restarts retrieval from the board frame");
    }
    for (const std::uint32_t kept : {2u, 3u, 6u}) { // free / hiding / out of the switch
        const int before = observed;
        Fields f{5, kept, true};
        DropRecorder e;
        const bool ran = obr::pushing_board::enter(f, owner, observe, e);
        check(!ran && f.state_448 == kept && f.word_444 == 5 && e.calls.empty() && observed == before,
              "board drop: free / hiding / other states untouched (word444 kept, nothing observed)");
    }
}

int stock(const std::filesystem::path& db) {
    if (!std::filesystem::exists(db)) {
        std::printf("SKIP: %s absent\n", db.string().c_str());
        return 0;
    }
    const auto data = skate3::anim::StockCollections::load(db);
    const auto t = op::Tuning::load(data);
    std::printf("pushing stock: distance %g, max speed %g, world grab z %g y %g, ends: position %g direction %g alignment %g movement %g\n",
                t.skeleton_distance, t.skeleton_max_speed, t.world_grab_z, t.world_grab_y, t.grab_position_blend.header[2],
                t.grab_direction_blend.header[2], t.alignment.header[2], t.skeleton_movement.header[2]);
    check(near(t.skeleton_distance, .7f) && near(t.skeleton_max_speed, 8.f), "stock skeleton distance 0.7 / max speed 8");
    check(near(t.world_grab_z, .7216f, 1e-3f) && near(t.world_grab_y, 1.2f), "stock world grab Z / Y (Enter 82D44438 / 82D44478)");
    check(t.grab_position_blend.header[2] > 0.f && t.grab_direction_blend.header[2] >= t.grab_position_blend.header[2],
          "stock initial-grab curve ends: direction 1.0 >= position 0.35");
    check(near(t.alignment(t.alignment.header[2]), 1.f, 1e-3f), "stock alignment reaches 1 at its end");
    // inputlistener/default's object-move curves (TU3 8259C4B0): the left-stick rotation curve is all zero, so only right
    // stick X turns a pushed object.
    const auto rotate = data.words<36>("inputlistener", "default", "0x9ADFC2E222938C1E");
    bool zero = true;
    for (std::size_t i = 20; i < 36; ++i) zero = zero && rotate[i] == 0u;
    check(zero, "stock object-move rotation curve is zero (right stick X is the only turn input)");
    return failures == 0 ? 0 : 1;
}
} // namespace

int main(int argc, char** argv) {
    if (argc >= 3 && std::string(argv[1]) == "--stock") {
        const int r = stock(argv[2]);
        std::printf("%s %d of %d pushing stock checks\n", r == 0 ? "PASS" : "FAILED", checks - failures, checks);
        return r;
    }
    transforms();
    position_and_hands();
    hand_blend();
    skeleton_position();
    initial_grab();
    ik_blend();
    move_object();
    skeleton_update();
    board_drop();
    if (failures != 0) {
        std::printf("FAILED %d of %d pushing checks\n", failures, checks);
        return 1;
    }
    std::printf("PASS %d pushing checks (TU3 82D45D30 / 82D46218 / 82D463D8 / 82D46610 / 82D45318 / 82D44300; synthetic)\n", checks);
    return 0;
}
