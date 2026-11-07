#pragma once
// ==== retail object moving: Sk8::Physics::PhysState_OffBoard_Pushing (TU3 82D43B90..82D47278, vtable 82327364) ====
// research/OBJECT_DROPPER.md "seventh pass". Labels:
//   RECOVERED   read from TU3 code or the user's db.big (physics_state_offboard_pushing/default, physics_state_offboard/default).
//   INFERRED    structure taken from the Skate 2 Rust port (MoveObject 82D923D0) and checked against the TU3 listing order.
//   PROVISIONAL host stand-ins for pieces not yet recovered (marked at the use).
//
// What is transcribed: Reset (Skate 2 82D91D70 field set), the first-grab part of UpdateSpline (mass / tensor curves,
// grip offset clamp, spline orientation swap), ComputePushNormal, and MoveObject (82D45318, re-transcribed from the TU3 listing
// on 2026-11-06, every step cited at the use). TU3's MoveObject differs from the Skate 2 port the first pass followed: the
// mass curve's force scale multiplies the speed limits (not the output force), there is no correction torque, no idle-force
// fade and no torque scale, the jerk limit acts on the applied force (+672) instead of an acceleration, and a record flag can
// double the target velocity. The keys it loads: forward 0x2258.., backward 0xF1C0.., sideways 0x096A.., rotation curves
// 0xE4FF.. / 0xBFB3.., maximum torque 0xAD32.., maximum force 0x7914.., normal tolerance 0x557F.., height scale 0xFDE8...
//
// 2026-11-06 (second pass): ComputeTargetHandIK (82D45D30), Start / UpdateTargetHandIKBlend (82D46218 / 82D463D8) and the full
// CalculateSkeletonPosition (82D46610: raw-hand midpoint, crouch integrator, initial-grab blend curves, hand IK targets,
// alignment angle, movement / max-speed clamp, height term, minimum-delta blend) with TU3's folded constants (`Cvars`).
// MoveObjectZ / X / Rot now come from the graph (`Controls`).
//
// The skeleton update the State's outputs feed is Skeleton::UpdateOffBoardPushing 82BDF268 (offboard_pushing_skeleton.hpp, run by
// main.cpp's OffBoardPushing case), with the hold point, CalculateCollisionResponse and ConsiderEmergencyExit below.
// Not transcribed (PROVISIONAL / missing): Update's re-grab of another spline (so StartTargetHandIKBlend is never reached here),
// the grab hand IK that consumes the hand targets, and Enter's board drop.
#include "foot_ik.hpp" // interpolate_affine (82E0A570), the affine blend UpdateTargetHandIKBlend uses
#include "skate3/anim/stock_collections.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace offboard_pushing {

using V = std::array<float, 4>;
inline V add(const V& a, const V& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2], 0.f}; }
inline V sub(const V& a, const V& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], 0.f}; }
inline V scale(const V& a, float k) { return {a[0] * k, a[1] * k, a[2] * k, 0.f}; }
inline V madd(const V& a, float k, const V& b) { return {std::fma(a[0], k, b[0]), std::fma(a[1], k, b[1]), std::fma(a[2], k, b[2]), 0.f}; }
inline float dot(const V& a, const V& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline V cross(const V& a, const V& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0], 0.f}; }
inline V neg(const V& a) { return scale(a, -1.f); }
inline float fsel(float c, float a, float b) { return c >= 0.f ? a : b; }
inline V clamp_length(const V& v, float limit) {
    const float l = std::sqrt(dot(v, v));
    return l > limit && l > 0.f ? scale(v, limit / l) : v;
}
inline V normalize_safe(const V& v, const V& fallback) {
    const float l = std::sqrt(dot(v, v));
    return l > 1e-6f ? scale(v, 1.f / l) : fallback;
}
// The angle wrapped into (-pi, pi] as TU3 does it (MoveObject 82D4565C..82D45670 / 82D45C10..82D45C24, CSP's alignment): turns
// = angle x 0x3E22F983, the fraction above floor, minus 1 above one half, x 2 pi (0x40C90FDB).
inline float wrap(float radians) {
    const float turns = radians * std::bit_cast<float>(0x3E22F983u);
    const float fraction = turns - std::floor(turns);
    return (fraction - (fraction > .5f ? 1.f : 0.f)) * std::bit_cast<float>(0x40C90FDBu);
}
inline float unsigned_angle(const V& a, const V& b) {
    const float la = std::sqrt(dot(a, a)), lb = std::sqrt(dot(b, b));
    if (!(la > 0.f && lb > 0.f)) return 0.f;
    return std::acos(std::clamp(dot(a, b) / (la * lb), -1.f, 1.f));
}
// try_signed_angle(a, b, J): positive for a counter-clockwise turn about +Y.
inline float signed_angle_y(const V& a, const V& b) {
    const float angle = unsigned_angle(a, b);
    return cross(a, b)[1] < 0.f ? -angle : angle;
}

// Sk8::PointNegGraphData8 (20 words: 4 header, x[8], y[8]), evaluated as the port's PointGraph<8>: clamped piecewise linear.
// Evaluated with TU3's PointGraph scalar evaluator 0x82481E10 (skate3/anim/input/native_math.hpp), as every pushing curve call
// in the TU3 listings is `bl 82481E10` with count 8.
struct Graph {
    std::array<float, 4> header{}; // the four header words (CSP compares word 2 of two curves: the end of the grab blend)
    std::array<float, 8> x{}, y{};
    float operator()(float input) const { return skate3::anim::input::PointGraph<8>{x, y}.evaluate(input); }
};

// RECOVERED: every value from the user's db.big (keys checked present, 2026-11-04).
struct Tuning {
    float forward_limit{}, backward_limit{}, sideways_limit{}, maximum_torque{}, maximum_force{}, normal_tolerance{}, height_scale{},
        skeleton_distance{}, repush_delay{}, end_exclusion{};
    Graph rotation_from_push, rotation_speed, force_mass_scale, torque_scale, max_rot_speed, skeleton_movement;
    float skeleton_max_speed{};
    // CalculateSkeletonPosition 82D46610 (key order 96EC.. twice, 702F.., 1348.., in the initial-grab branch 1348.. then 702F..,
    // 023D.., 4E91.., 4243..) and Enter 82D442D0 (world grab Z / Y at 82D44438 / 82D44478).
    Graph grab_position_blend, grab_direction_blend, alignment;
    float world_grab_z{}, world_grab_y{};
    std::array<float, 4> velocity_pid{}, angular_pid{}; // PhysicsControllerData {P, I, D, integral blend}
    static Tuning load(const skate3::anim::StockCollections& d) {
        const auto f = [&](const char* key) { return d.real("physics_state_offboard_pushing", "default", key); };
        const auto g = [&](const char* key) {
            const auto w = d.words<20>("physics_state_offboard_pushing", "default", key);
            Graph out;
            for (std::size_t i = 0; i < 4; ++i) out.header[i] = std::bit_cast<float>(w[i]);
            for (std::size_t i = 0; i < 8; ++i) { out.x[i] = std::bit_cast<float>(w[4 + i]); out.y[i] = std::bit_cast<float>(w[12 + i]); }
            return out;
        };
        const auto pid = [&](const char* key) {
            const auto w = d.words<4>("physics_state_offboard_pushing", "default", key);
            return std::array<float, 4>{std::bit_cast<float>(w[0]), std::bit_cast<float>(w[1]), std::bit_cast<float>(w[2]), std::bit_cast<float>(w[3])};
        };
        Tuning t;
        t.forward_limit = f("0x2258076B612569A9");
        t.backward_limit = f("0xF1C038722EC7D0C6");
        t.sideways_limit = f("0x096A4FA6489E5541");
        t.maximum_torque = f("0xAD327350D151B1E3");
        t.maximum_force = f("0x791421DDAF54C2D5");
        t.normal_tolerance = f("0x557FA142008FD7CE");
        t.height_scale = f("0xFDE807D9B85A6AC2");
        t.skeleton_distance = f("0x96ECC98838ECCC11");
        t.repush_delay = f("0xB6730894F9DFE0B3");
        t.end_exclusion = d.real("physics_state_offboard", "default", "0x25236F554677F74F");
        t.rotation_from_push = g("0xE4FF0185DA44CDBD");
        t.rotation_speed = g("0xBFB3BEF0BB2661C0");
        t.force_mass_scale = g("0x57D37D696363167E");
        t.torque_scale = g("0x1CECE1CC07C5CD94");
        t.max_rot_speed = g("0xEABFCC79873A2859");
        t.skeleton_movement = g("0x4E91B4A605E54CC2");
        t.skeleton_max_speed = f("0x42438D4C6B209C09");
        t.grab_position_blend = g("0x702F25BA3A5AAA56");
        t.grab_direction_blend = g("0x1348E9A1F213B42D");
        t.alignment = g("0x023D73966B8669A5");
        t.world_grab_z = f("0x5E35DB02BE697A58");
        t.world_grab_y = f("0x02F03DA51050C8B3");
        t.velocity_pid = pid("0xDF79539DBDA006EE");
        t.angular_pid = pid("0xB46764285AD1DC5F");
        return t;
    }
};

// RECOVERED: the Skate 2 port's Physics_States_OffBoard_Pushing input cvars do not exist in TU3. The release build folded them
// into image literals (no cvar strings, initializers or storage; the functions lfs straight from .rdata), a few pre-squared.
// Every value equals the Skate 2 initial value. Address = the literal, then the TU3 instruction that reads it.
struct Cvars {
    float force_smoothing = 0.1f;          // kMOVOBJ_ForceSmoothing 820641A8 (0.9 at 820997B8), MoveObject 82D45A70 / 82D45A88
    float push_from_turn = -0.25f;         // kPushFromTurnScalar 8208ED00, MoveObject 82D4556C
    float max_jerk_per_frame = 4.f;        // kMaxJerkPerFrame 82257308, MoveObject 82D45A54
    float approx_speed_blend = 0.15f;      // kMOVOBJ_ApproxSpeedBlend 820994B4 (0.85 at 822250F8), CSP 82D467E4 / 82D467F4
    float no_speed_timeout = 0.1f;         // kMOVOBJ_NoSpeedTimeout 820641A8, CSP 82D46C9C (state timer < 0.1 zeroes the speed)
    float crouch_scalar = 0.1f;            // kMOVOBJ_Crouch_Scalar 820641A8, CSP 82D46B60
    float crouch_scalar_initial = 0.5f;    // kMOVOBJ_Crouch_Scalar_Initial 8209975C, CSP 82D46B64
    float hands_z_offset = 0.125f;         // kMOVOBJ_HandsZOffset 820998F0, CSP 82D46AC8
    float max_height_above_ground = 0.025f; // kMOVOBJ_MaxHeightAboveGround -0.025 822F919C / +0.025 8208E9D8, CSP 82D466B8 / 82D46710
    // kMOVOBJ_HandsLevelToBeginIKBlend: INFERRED 0.1 (820641A8; the 82D46B90..82D46C80 compare, not confirmed on its own).
    float hands_level_to_begin_ik_blend = 0.1f;
    float world_position_min_delta_squared = std::bit_cast<float>(0x38D1B717u); // 0.01 squared, 8209BE90, CSP 82D46ED8
    float world_position_min_blend = 0.1f; // kMOVOBJ_worldPositionMinBlend 820641A8, CSP 82D46F24
    float hand_ik_blend_step = std::bit_cast<float>(0x3E4CCCCDu); // Update's hand IK blend ramp per tick (0.2)
};
constexpr float kUpdateTime = std::bit_cast<float>(0x3C888889u); // 1/60 (820849C8)
constexpr float kUpdateRate = std::bit_cast<float>(0x426FFFFFu); // 1/kUpdateTime as the port's reciprocal gives it (59.999996)

// PIDController<Vector3>::Update (Skate 2 82D89B98, INFERRED): the input is the error; the output accumulates.
struct VectorPid {
    std::array<float, 4> control{};
    V output{}, last_error{}, integral{}, derivative{};
    V update(const V& error) {
        integral = madd(integral, 1.f - control[3], scale(error, control[3]));
        derivative = sub(error, last_error);
        last_error = error;
        const V p_i = madd(error, control[0], scale(integral, control[1]));
        output = add(output, madd(derivative, control[2], p_i));
        return output;
    }
    void reset() { output = last_error = integral = derivative = V{}; }
};
struct ScalarPid {
    std::array<float, 4> control{};
    float output{}, last_error{}, integral{}, derivative{};
    void reset() { output = last_error = integral = derivative = 0.f; }
};

// The grab spline as MoveObject reads it (GrabSpline / PlayerGrabSpline record, world space).
struct Spline {
    V p1{}, p2{};          // endpoints (record +64 / +80), reordered by UpdateSpline
    V body_position{};     // the object's body position
    V velocity{};          // the spline's velocity (body velocity at the grip)
    float length{};        // record +176
    std::vector<V> points; // the authored points in order (world), walked by position_at
    std::uint32_t word_272{}; // record +272 (GrabSpline::Init's last argument): nonzero doubles MoveObject's target velocity
};

// MoveObjectZ / MoveObjectX / MoveObjectRot: Processed 2784 / 2788 / 2792 (RECOVERED). The input listener's 8259C4B0 maps the
// sticks through inputlistener/default's curves (skate3/anim/input/intentions.hpp produce_object_move) and the graphs carry
// them to the OB_ObjectMvZ / X / Rot animation attributes.
struct Controls { float move_z{}, move_x{}, move_rot{}; };

struct ApplyForce { V force{}, position{}, torque{}; }; // ApplyForceToGrabSplineObjectDeferred 8275FF00 payload

using M = std::array<V, 4>; // affine columns X, Y, Z, translation (the native PlayerGrabSpline hands transforms)
inline const M kIdentity{V{1.f, 0.f, 0.f, 0.f}, V{0.f, 1.f, 0.f, 0.f}, V{0.f, 0.f, 1.f, 0.f}, V{0.f, 0.f, 0.f, 1.f}};
inline const V kUp{0.f, 1.f, 0.f, 0.f};
// The Skate 2 port's transform_point / inverse_transform_point (82D83884..82D83908 order): rows applied X, Y, Z onto the
// translation; the inverse transposes the axes and forms the inverse translation Z, Y, X first.
inline V transform_point(const M& m, const V& p) { return madd(m[2], p[2], madd(m[1], p[1], madd(m[0], p[0], m[3]))); }
inline V inverse_transform_point(const M& m, const V& p) {
    const V x{m[0][0], m[1][0], m[2][0], 0.f}, y{m[0][1], m[1][1], m[2][1], 0.f}, z{m[0][2], m[1][2], m[2][2], 0.f};
    const V t = sub(V{}, m[3]);
    const V inverse_translation = madd(x, t[0], madd(y, t[1], scale(z, t[2])));
    return madd(z, p[2], madd(y, p[1], madd(x, p[0], inverse_translation)));
}
// plane_angle (Skate 2 skeleton_fill_suffix.rs): the signed angle a -> b about +Y of the projections onto the ground plane,
// 0 unless |a|^2 |b|^2 > 0x37800000.
inline float plane_angle_y(V a, V b) {
    const float aa = dot(a, a), bb = dot(b, b);
    a[1] = 0.f;
    b[1] = 0.f;
    return aa * bb > std::bit_cast<float>(0x37800000u) ? signed_angle_y(a, b) : 0.f;
}

struct State {
    Tuning tuning;
    Cvars cvars;
    VectorPid pid_object_vel;
    ScalarPid pid_object_angular_vel;
    V reach_base{}, spline_dir{}, target_push_normal{}, last_push_normal{}, target_x_direction{}, smoothed_force{}, applied_force{};
    V skeleton_collision_offset{}; // +656, CalculateCollisionResponse's offset from Skeleton16304
    V hold_point{}; // +416: Update's smoothed hold point, the COM placement Skeleton::UpdateOffBoardPushing clamps towards
    V hands_position{}; // the blended hands translation (MoveObject reads it as +100): the grip point
    // ComputeTargetHandIK / the blend: previous, current and blended spline hands transforms with the hand offsets in them.
    M previous_hands = kIdentity, current_hands = kIdentity, hands = kIdentity; // `hands` = the blended one (TU3 +208)
    V previous_left_offset{}, previous_right_offset{}, current_left_offset{}, current_right_offset{}, blended_left_offset{},
        blended_right_offset{};
    V hand_l_raw{}, hand_r_raw{}, hand_left_target{}, hand_right_target{}, hands_dir{}, world_position_delta{};
    float spline_length{}, grip_offset{}, object_mass = 1.f, force_mass_scale = 1.f, object_y_tensor = 1.f, torque_scale = 1.f,
          max_rot_speed{}, time_without_forces{}, time_grabbing{};
    float spline_blend_coeff = -1.f, spline_blend_adjust = -1.f, ik_blend_value{}, align_angle{}, world_grab_z{}, world_grab_y{};
    // CalculateSkeletonPosition's approximate skeleton position / speed and the animation crouch (TU3 +1136) FillPhysOut publishes.
    V approximate_skeleton_position{}, approximate_skeleton_speed{};
    float anim_crouch = .5f;
    float angular_speed{}, boosted_speed{}; // MoveObject's +1192 (|turn rate|) and +1196 (FillPhysOut OffBoard +0x10 / +0x14)
    bool grab_object{}, swapped{}, is_blending_spline{}, hand_ik_targets_valid{}, hand_ik_targets_locked{};
    bool boosted{}, collision_offset_active{}, emergency_exit{}; // +1200 bit 0 (FillPhysOut OffBoard byte 332), bit 4, the exit latch
    std::uint64_t updates{};

    explicit State(Tuning t) : tuning(std::move(t)) {
        pid_object_vel.control = tuning.velocity_pid;
        pid_object_angular_vel.control = tuning.angular_pid;
    }
    // Reset (TU3 82D43D70; the field set and values of the Skate 2 port's 82D91D70): PID histories cleared, controls kept.
    void reset() {
        reach_base = spline_dir = target_push_normal = last_push_normal = target_x_direction = smoothed_force = applied_force = hands_position = V{};
        skeleton_collision_offset = hold_point = V{};
        angular_speed = boosted_speed = 0.f;
        boosted = collision_offset_active = emergency_exit = false;
        previous_hands = current_hands = hands = kIdentity;
        previous_left_offset = previous_right_offset = current_left_offset = current_right_offset = blended_left_offset =
            blended_right_offset = V{};
        hand_l_raw = hand_r_raw = hand_left_target = hand_right_target = hands_dir = world_position_delta = V{};
        pid_object_vel.reset();
        pid_object_angular_vel.reset();
        spline_length = grip_offset = 0.f;
        object_mass = force_mass_scale = object_y_tensor = torque_scale = 1.f;
        max_rot_speed = time_without_forces = time_grabbing = 0.f;
        spline_blend_coeff = spline_blend_adjust = -1.f;
        ik_blend_value = align_angle = world_grab_z = world_grab_y = 0.f;
        grab_object = swapped = is_blending_spline = hand_ik_targets_valid = hand_ik_targets_locked = false;
        approximate_skeleton_position = approximate_skeleton_speed = V{};
        anim_crouch = .5f;
    }
    // ComputePushNormal (82D448D8 in TU3; Skate 2 82D87678): the horizontal spline normal, flipped to face the reach base.
    V push_normal(const V& p1, const V& p2) const {
        V along = sub(p2, p1);
        along[1] = 0.f;
        V normal = normalize_safe(cross(along, kUp), V{0.f, 0.f, 1.f, 0.f});
        V toward = sub(scale(add(p1, p2), .5f), reach_base);
        toward[1] = 0.f;
        return dot(normal, toward) > 0.f ? neg(normal) : normal;
    }
    // GrabSpline position at an arc length (Skate 2 position_at_spline_length): walks the authored points, reversed while the
    // spline is swapped (status 0x20); 0 or less, or a single point, is p1.
    V position_at(const Spline& s, float offset) const {
        const std::size_t n = s.points.size();
        if (n <= 1 || 0.f >= offset) return s.p1;
        const auto at = [&](std::size_t i) { return s.points[swapped ? n - 1 - i : i]; };
        float total = 0.f;
        for (std::size_t i = 1; i < n; ++i) {
            const V delta = sub(at(i), at(i - 1));
            const float segment = std::sqrt(dot(delta, delta));
            if (total + segment >= offset && segment > 0.f) return madd(delta, (offset - total) / segment, at(i - 1));
            total += segment;
        }
        return at(n - 1);
    }
    // UpdateSpline (82D444A0): the first-grab object curves and grip offset, then the reversal so the skater's side is consistent.
    void update_spline(Spline& s, const V& hips, bool first, float mass, float y_tensor) {
        reach_base = hips;
        if (first) {
            spline_length = s.length;
            object_mass = mass;                                   // 1 / inverse mass of the body
            force_mass_scale = tuning.force_mass_scale(object_mass);
            object_y_tensor = y_tensor;                           // 1 / inverse tensor Y
            torque_scale = tuning.torque_scale(object_y_tensor);
            max_rot_speed = tuning.max_rot_speed(object_y_tensor);
            const V d = sub(s.p2, s.p1);
            const float l2 = dot(d, d);
            const float t = l2 > 0.f ? std::clamp(dot(sub(hips, s.p1), d) / l2, 0.f, 1.f) : 0.f;
            const float exclusion = std::min(tuning.end_exclusion, s.length * .5f);
            grip_offset = std::min(s.length - exclusion, std::max(exclusion, t * s.length));
            swapped = false;
            hand_ik_targets_valid = hand_ik_targets_locked = false;
        }
        // The retained spline keeps an earlier reversal (TU3 stores the swapped spline; the host rebuilds it from the prop
        // every tick, so re-apply it here, otherwise the reversal below toggles the grip offset on alternate ticks).
        if (!first && swapped) std::swap(s.p1, s.p2);
        if (cross(sub(s.p1, reach_base), sub(s.p2, reach_base))[1] < 0.f) {
            std::swap(s.p1, s.p2);
            grip_offset = spline_length - grip_offset;
            swapped = !swapped;
        }
    }
    // ComputeTargetHandIK (TU3 82D45D30, same as the Skate 2 port's 82D92F30): the spline points half the raw hand span either
    // side of the grip, the hands frame (X along the hands, Z = -push normal, origin at the grip), the hand offsets in it, and
    // the flat spline direction. The latch keeps the first side order.
    void compute_target_hand_ik(const Spline& s, const V& raw_left, const V& raw_right, const V& effective_x) {
        hand_l_raw = raw_left;
        hand_r_raw = raw_right;
        const V span = sub(raw_left, raw_right);
        const float half_span = .5f * std::sqrt(dot(span, span));
        const float plus = std::min(spline_length, std::max(0.f, half_span + grip_offset));
        const float minus = std::min(spline_length, std::max(0.f, grip_offset - half_span));
        V p1 = position_at(s, plus), p2 = position_at(s, minus);
        V difference = sub(p1, p2);
        constexpr float degenerate = std::bit_cast<float>(0x38D1B717u);
        if (degenerate > dot(difference, difference)) {
            const V from_reach = sub(p1, reach_base);
            difference = degenerate > dot(from_reach, from_reach) ? effective_x : cross(kUp, from_reach);
        }
        V x = normalize_safe(difference, V{});
        if (0.f > cross(sub(p2, reach_base), sub(p1, reach_base))[1]) {
            if (hand_ik_targets_locked) {
                std::swap(p1, p2);
                x = neg(x);
            }
        } else {
            hand_ik_targets_locked = true;
        }
        const V z = neg(push_normal(p1, p2));
        V origin = position_at(s, grip_offset);
        origin[3] = 1.f;
        current_hands = {x, cross(z, x), z, origin};
        current_left_offset = inverse_transform_point(current_hands, p1);
        current_right_offset = inverse_transform_point(current_hands, p2);
        p1[1] = 0.f;
        p2[1] = 0.f;
        spline_dir = normalize_safe(sub(p1, p2), V{});
    }
    // UpdateTargetHandIKBlend (TU3 82D463D8): the spline blend coefficient steps by its adjust, clamped to [0, 1], and the blend
    // ends below adjust * 0.001 (0x3A83126F); while blending, the hands are 82E0A570's affine blend previous -> current and the
    // offsets a linear blend, otherwise the current ones. TU3 has no negative-coefficient assertion.
    void update_target_hand_ik_blend() {
        if (is_blending_spline) {
            const float sum = spline_blend_adjust + spline_blend_coeff;
            const float low = fsel(-sum, 0.f, sum);
            spline_blend_coeff = fsel(1.f - low, low, 1.f);
            if (spline_blend_coeff < spline_blend_adjust * std::bit_cast<float>(0x3A83126Fu)) {
                spline_blend_coeff = -1.f;
                is_blending_spline = false;
            }
        }
        if (is_blending_spline) {
            const float c = spline_blend_coeff;
            hands = skate3::viewer::reference::foot_ik::interpolate_affine(previous_hands, current_hands, 1.f - c);
            blended_left_offset = madd(previous_left_offset, c, scale(current_left_offset, 1.f - c));
            blended_right_offset = madd(previous_right_offset, c, scale(current_right_offset, 1.f - c));
        } else {
            hands = current_hands;
            blended_left_offset = current_left_offset;
            blended_right_offset = current_right_offset;
        }
        hands_position = hands[3];
    }
    // StartTargetHandIKBlend (TU3 82D46218): from the blended hands to the new current ones over distance / (speed * 60) frames.
    // `speed` is the OffBoard attribute TU3 reads at +448 of its cached block (the Skate 2 port's key 0x1B8F17A8DA7B75AA; the TU3
    // key is not resolved). Unlike the Skate 2 port, fewer than one frame also clears the blend flag (82D463B0..82D463C8). Only
    // Update's re-grab of another spline calls it, which the viewer does not run.
    void start_target_hand_ik_blend(float speed) {
        previous_hands = hands;
        previous_left_offset = blended_left_offset;
        previous_right_offset = blended_right_offset;
        spline_blend_coeff = 1.f;
        const V moved = sub(current_hands[3], hands[3]);
        const float frames = std::sqrt(dot(moved, moved)) / (speed * kUpdateRate);
        if (frames >= 1.f) {
            is_blending_spline = true;
            spline_blend_adjust = -1.f / frames;
        } else {
            spline_blend_coeff = spline_blend_adjust = -1.f;
            is_blending_spline = false;
        }
        update_target_hand_ik_blend();
    }
    // Enter (82D442D0): reset, the hold point from the skeleton's COM position (82D442F4: Skeleton15872), the first UpdateSpline,
    // ComputeTargetHandIK, the target normals from the current hands, and the world grab Z / Y (+1180 / +1184).
    void enter(Spline& s, const V& hips, float mass, float y_tensor, const V& raw_left, const V& raw_right, const V& effective_x,
               const V& com_position) {
        reset();
        hold_point = com_position;
        update_spline(s, hips, true, mass, y_tensor);
        grab_object = true;
        compute_target_hand_ik(s, raw_left, raw_right, effective_x);
        target_push_normal = last_push_normal = neg(current_hands[2]);
        target_x_direction = neg(current_hands[0]);
        world_grab_z = tuning.world_grab_z;
        world_grab_y = tuning.world_grab_y;
        // The first UpdateSpline seeds the approximate position (PROVISIONAL: the grip stands in for the spline's nearest point
        // to the reach base), moved out along the push normal; CSP zeroes the speed for the first kMOVOBJ_NoSpeedTimeout anyway.
        approximate_skeleton_position = madd(target_push_normal, tuning.skeleton_distance, position_at(s, grip_offset));
        approximate_skeleton_position[1] = 0.f;
    }
    // CalculateSkeletonPosition (TU3 82D46610; compared instruction by instruction with the Skate 2 port's 82D93690: the same
    // except that TU3 never adds the collision offset here). `effective` = Processed+192, `state_timer` = Processed+2664,
    // `height_above_ground` = the OffBoard FeetIK +296. Writes the hand IK targets, the approximate skeleton position / speed,
    // the crouch, the alignment angle and the world position delta.
    void calculate_skeleton_position(const M& effective, float state_timer, float height_above_ground) {
        const Cvars& k = cvars;
        const Tuning& t = tuning;
        hand_left_target = transform_point(hands, blended_left_offset);
        hand_right_target = transform_point(hands, blended_right_offset);
        const V left = hand_l_raw, right = hand_r_raw;
        V flat_left = left, flat_right = right;
        flat_left[1] = 0.f;
        flat_right[1] = 0.f;
        const V flat_mid = scale(add(flat_left, flat_right), .5f);
        const float lower = fsel(-k.max_height_above_ground - height_above_ground, -k.max_height_above_ground, height_above_ground);
        const float height = fsel(k.max_height_above_ground - lower, lower, k.max_height_above_ground);
        hands_dir = effective[0];
        const float distance = t.skeleton_distance;
        const V normal = target_push_normal;
        V new_position = madd(normal, distance, hands[3]);
        new_position[1] = 0.f;
        const V moved = scale(sub(new_position, approximate_skeleton_position), k.approx_speed_blend);
        approximate_skeleton_speed = madd(approximate_skeleton_speed, 1.f - k.approx_speed_blend, scale(moved, kUpdateRate));
        approximate_skeleton_position = new_position;
        // The raw-hand midpoint moves to the grip; the crouch integrates the grip's height below the hands.
        const V full_mid = scale(add(left, right), .5f);
        const V anchor = sub(new_position, scale(normal, distance));
        V correction = sub(anchor, flat_mid);
        float crouch_delta = -(k.crouch_scalar * sub(hands[3], full_mid)[1]);
        const float end = fsel(t.grab_direction_blend.header[2] - t.grab_position_blend.header[2], t.grab_direction_blend.header[2],
                               t.grab_position_blend.header[2]);
        if (world_grab_z > 0.f && !(state_timer > end)) { // the initial grab: blend from the authored reach point
            const float direction_blend = t.grab_direction_blend(state_timer);
            const float position_blend = t.grab_position_blend(state_timer);
            const V initial_hand = transform_point(effective, V{0.f, world_grab_y, world_grab_z + k.hands_z_offset, 0.f});
            hands_dir = madd(hands_dir, 1.f - direction_blend, scale(effective[0], direction_blend));
            correction = madd(correction, 1.f - direction_blend, scale(sub(anchor, initial_hand), direction_blend));
            correction[1] = 0.f;
            const float remaining = 1.f - position_blend;
            crouch_delta = std::fma(k.crouch_scalar_initial * -sub(initial_hand, full_mid)[1], position_blend, remaining * crouch_delta);
            if (remaining > k.hands_level_to_begin_ik_blend) {
                hand_left_target = madd(hand_left_target, remaining, scale(left, position_blend));
                hand_right_target = madd(hand_right_target, remaining, scale(right, position_blend));
                hand_ik_targets_valid = true;
            }
        }
        if (state_timer < k.no_speed_timeout) approximate_skeleton_speed = V{};
        anim_crouch = anim_crouch + crouch_delta;
        const float crouch_low = fsel(-anim_crouch, 0.f, anim_crouch);
        anim_crouch = fsel(1.f - crouch_low, crouch_low, 1.f);
        align_angle = wrap(plane_angle_y(hands_dir, spline_dir)) * t.alignment(time_grabbing);
        world_position_delta = clamp_length(scale(correction, t.skeleton_movement(time_grabbing)), t.skeleton_max_speed * kUpdateTime);
        world_position_delta = add(world_position_delta, V{0.f, -height, 0.f, 0.f});
        if (k.world_position_min_delta_squared > dot(world_position_delta, world_position_delta))
            world_position_delta = scale(world_position_delta, k.world_position_min_blend);
    }
    // Update 82D4508C..82D45180, after SetGrabHandTargets: the hold point (+416) moves towards the current grip (+192) 0.65 m
    // (820BB0EC) out along the target push normal, at the effective root's height (Processed+240 y) + 0.72 (8220E144). Each tick
    // it takes the approximate skeleton speed's step (x 1/60) and at most 0.1 m (820641A8) more (82BD41B0: point = the error,
    // origin = the step).
    void update_hold_point(float effective_y) {
        V target = madd(target_push_normal, std::bit_cast<float>(0x3F266666u), current_hands[3]);
        target[1] = effective_y + std::bit_cast<float>(0x3F3851ECu);
        const V error = sub(target, hold_point);
        const V step = scale(approximate_skeleton_speed, kUpdateTime);
        const V away = sub(error, step);
        const float distance = std::sqrt(dot(away, away));
        const float limit = std::bit_cast<float>(0x3DCCCCCDu);
        hold_point = add(hold_point, limit >= distance ? error : madd(away, limit / distance, step));
    }
    // ConsiderEmergencyExit (inlined in Update 82D44A28..82D44A9C): HookToHips (Processed736) longer than 0.2 m (|h|^2 > 0.04,
    // 822F92D4) latches the exit (+1200 bit; Reset clears it), which ends the grab at the continue decision. TU3 tests no cvar.
    void consider_emergency_exit(const V& hook_to_hips) {
        if (dot(hook_to_hips, hook_to_hips) > std::bit_cast<float>(0x3D23D70Bu)) emergency_exit = true;
    }
    // CalculateCollisionResponse (inlined in Update 82D44D3C..82D44DF0): the skeleton collision offset (+656) = offset x 0.95
    // (82072818) + Skeleton16304 x 0.5 (8209975C); active (+1200 bit 4, MoveObject's collision projection) while |offset|^2 >
    // 2.5e-5 (0.005 squared, 822F8BE0).
    void calculate_collision_response(const V& skeleton_16304) {
        skeleton_collision_offset = madd(skeleton_collision_offset, std::bit_cast<float>(0x3F733333u), scale(skeleton_16304, .5f));
        collision_offset_active = dot(skeleton_collision_offset, skeleton_collision_offset) > std::bit_cast<float>(0x37D1B717u);
    }
    // Update's hand IK blend value after MoveObject: +-0.2 per tick by hand_ik_targets_valid, clamped to [0, 1].
    float step_hand_ik_blend() {
        if (hand_ik_targets_valid) {
            ik_blend_value += cvars.hand_ik_blend_step;
            ik_blend_value = fsel(ik_blend_value - 1.f, 1.f, ik_blend_value);
        } else {
            ik_blend_value -= cvars.hand_ik_blend_step;
            ik_blend_value = fsel(ik_blend_value, ik_blend_value, 0.f);
        }
        return ik_blend_value;
    }
    // FillPhysOut (TU3 82D46FD0) OffBoard +0 / +4 / +8 / +C / +1C: the approximate speed and the smoothed force along the
    // BLENDED hands' Z and -X axes, then the crouch.
    std::array<float, 5> anim_object_record() const {
        return {dot(approximate_skeleton_speed, hands[2]), dot(approximate_skeleton_speed, neg(hands[0])),
                dot(smoothed_force, hands[2]), dot(smoothed_force, neg(hands[0])), anim_crouch};
    }
    // MoveObject (TU3 82D45318), transcribed from the listing (2026-11-06; replaces the Skate 2 port's 82D923D0 structure).
    // `ground_y`: Processed+496 Y (the processed ground position), the height of the force point.
    ApplyForce move_object(const Spline& spline, const Controls& c, float ground_y) {
        const Tuning& t = tuning;
        ++updates;
        // 82D45358..82D45468: the three speed limits times the mass curve's force scale (+1152, UpdateSpline 82D445A4). TU3
        // scales the target velocity by it, not the output force.
        const float forward_limit = t.forward_limit * force_mass_scale;
        const float backward_limit = t.backward_limit * force_mass_scale;
        const float sideways_limit = force_mass_scale * t.sideways_limit;
        // 82D4540C..82D45484: the lever arm of the body (+880) about the blended grip (+256) along -spline direction (+320).
        const float lever = dot(neg(spline_dir), sub(spline.body_position, hands_position));
        const float sign = fsel(lever, 1.f, -1.f);
        const float unsigned_lever = lever * sign;
        // 82D454C8..82D454E8: rotation from push (E4FF..) folds the push into the turn input, clamped above at 1.
        const float rotation_from_push = t.rotation_from_push(unsigned_lever) * sign;
        float rotation_input = std::fma(rotation_from_push, c.move_z, c.move_rot);
        rotation_input = fsel(1.f - rotation_input, rotation_input, 1.f);
        // 82D4552C..82D45548: rotation speed (BFB3..) x max rotation speed (+1160).
        const float rotation_speed = -((t.rotation_speed(unsigned_lever) * rotation_input) * max_rot_speed);
        const float lever_velocity = lever * rotation_speed;
        // 82D4553C..82D45570: `ble` takes the backward limit for Z <= 0 (unordered: forward); the turn pushes back (fnmsubs).
        float forward = !(c.move_z <= 0.f) ? c.move_z * forward_limit : c.move_z * backward_limit;
        const float sideways = c.move_x * sideways_limit;
        forward = -std::fma(lever_velocity, cvars.push_from_turn, -forward);
        // 82D455E0..82D45738: small turn (|rotation speed| not >= 0.1; unordered lands here too) re-latches the target normal
        // only when the current normal has drifted past the tolerance (557F..); a large turn always latches. TU3 computes no
        // correction torque.
        const V current_normal = neg(current_hands[2]);
        bool turning;
        if (!(std::fabs(rotation_speed) >= 0.1f)) {
            if (std::fabs(wrap(unsigned_angle(current_normal, target_push_normal))) > t.normal_tolerance) {
                target_push_normal = current_normal;
                target_x_direction = neg(current_hands[0]);
            }
            turning = false;
        } else {
            target_push_normal = current_normal;
            target_x_direction = neg(current_hands[0]);
            turning = true;
        }
        // 82D4573C..82D45864: the target velocity; a grab spline whose record word 272 is set doubles it and publishes its
        // speed (+1196, flag +1200 bit 0). The DMO provider passes 0 there (82589130: GrabSpline::Init with r10 = 0 at
        // 8258946C), so dropped props never take it.
        boosted = false;
        boosted_speed = 0.f;
        V velocity = madd(neg(target_push_normal), forward, scale(target_x_direction, sideways));
        if (spline.word_272 != 0u) {
            boosted = true;
            velocity = scale(velocity, 2.f); // 82060C50
            boosted_speed = std::sqrt(dot(velocity, velocity));
        }
        // 82D45868..82D458F0: the time without a force request (+1172). Nothing in TU3 reads it: there is no idle-force fade.
        const bool moving = !(std::bit_cast<float>(0x38D1B717u) > dot(velocity, velocity));
        if (turning || moving) time_without_forces = 0.f;
        else time_without_forces += kUpdateTime;
        // 82D458F4..82D459D0: with an active collision response (+1200 bit 4), the velocity along half the skeleton collision
        // offset (+656) is raised to at least that offset's length, then flattened.
        if (collision_offset_active) {
            const V offset = scale(skeleton_collision_offset, .5f); // 8209975C
            const float length = std::sqrt(dot(offset, offset));
            const V direction = length > 1e-6f ? scale(offset, 1.f / length) : V{}; // 830BD350
            const float along = dot(velocity, direction);
            velocity = madd(direction, std::max(along, dot(offset, direction)), sub(velocity, scale(direction, along)));
            velocity[1] = 0.f;
        }
        // 82D459D4..82D45AD8: the vector PID (82D4E118) on velocity - spline velocity (+848), flattened, clamped to the maximum
        // force (7914..), then the change from the last applied force (+672) clamped to the jerk limit (4 N per tick), the
        // smoothing 0.1 / 0.9 (+640), and the PID output (+1024) set to the applied force.
        V force = pid_object_vel.update(sub(velocity, spline.velocity));
        force[1] = 0.f;
        force = clamp_length(force, t.maximum_force);
        force = add(applied_force, clamp_length(sub(force, applied_force), cvars.max_jerk_per_frame));
        applied_force = force;
        smoothed_force = madd(force, cvars.force_smoothing, scale(smoothed_force, std::bit_cast<float>(0x3F666666u)));
        pid_object_vel.output = force;
        // 82D45ADC..82D45BC0: the force point's height (height scale FDE8..).
        const float body_height = ground_y - spline.body_position[1];
        const V force_position{0.f, body_height * t.height_scale, 0.f, 0.f};
        // 82D45BC4..82D45C38: this tick's turn of the push normal (signed about +Y, 8296EC98) and its rate (+1192 = |rate|).
        const float turn = wrap(signed_angle_y(last_push_normal, current_normal));
        last_push_normal = current_normal;
        const float turn_rate = turn * kUpdateRate; // 822F860C
        angular_speed = std::fabs(turn_rate);
        // 82D45C3C..82D45CC4: the inline scalar PID on yaw rate (+1088: P, I, D, blend; output +1104, last error +1108,
        // integral +1112, derivative +1116), clamped to the maximum torque.
        ScalarPid& pid = pid_object_angular_vel;
        const float error_value = rotation_speed - turn_rate;
        const float derivative = error_value - pid.last_error;
        pid.derivative = derivative;
        pid.integral = std::fma(1.f - pid.control[3], pid.integral, pid.control[3] * error_value);
        pid.last_error = error_value;
        const float d_i = std::fma(pid.control[1], pid.integral, pid.control[2] * derivative);
        pid.output = std::fma(pid.control[0], error_value, d_i) + pid.output;
        const float lower = fsel(-t.maximum_torque - pid.output, -t.maximum_torque, pid.output);
        pid.output = fsel(t.maximum_torque - lower, lower, t.maximum_torque);
        // 82D45CD0..82D45D08: the torque (clamped again as a vector), sent with the force and its point to the grab spline's
        // object (deferred ApplyForce). TU3 applies neither the torque scale (+1156 is never read) nor the force scale here.
        const V torque = clamp_length(V{0.f, pid.output, 0.f, 0.f}, t.maximum_torque);
        time_grabbing += kUpdateTime; // Update 82D44A10 does this last; nothing after MoveObject reads it
        return {force, force_position, torque};
    }
};

// ==== DMO physics body (PROVISIONAL host solver) ====
// Retail hands the force to the object's rw::physics assembly (ApplyForceToGrabSplineObject 82760710); no DMO body solver is
// recovered in either reference. The model's RW objects 0x00080001 / 0x00080002 turned out to be the collision Volume and its
// AggregateVolume of boxes (no mass), and db.big livingworld_dynamicobject_characteristics has only one generic collection,
// so the mass is PROVISIONAL: the render bounds' volume at a host density, clamped into the mass curve's 5..200 kg range.
// The body moves in the ground plane (y snapped to the static ground by the caller), yaw only; Freeze (82D47108 exit message)
// stops it.
struct Body {
    float mass = 20.f, inertia_y = 10.f;
    V position{}, velocity{};
    float yaw{}, yaw_rate{};
    static constexpr float host_density = 20.f; // kg / m^3, PROVISIONAL
    static Body from_bounds(const std::array<float, 3>& lo, const std::array<float, 3>& hi) {
        Body b;
        const float w = std::max(hi[0] - lo[0], .05f), h = std::max(hi[1] - lo[1], .05f), d = std::max(hi[2] - lo[2], .05f);
        b.mass = std::clamp(w * h * d * host_density, 5.f, 200.f);
        b.inertia_y = b.mass * (w * w + d * d) / 12.f;
        return b;
    }
    // Velocity of the body at a world point (the spline velocity MoveObject reads).
    V point_velocity(const V& at) const {
        const V r = sub(at, position);
        return add(velocity, cross(V{0.f, yaw_rate, 0.f, 0.f}, r));
    }
    void apply(const ApplyForce& a, float dt) {
        V acceleration = scale(a.force, 1.f / mass);
        acceleration[1] = 0.f;
        velocity = madd(acceleration, dt, velocity);
        yaw_rate += a.torque[1] / inertia_y * dt;
        position = madd(velocity, dt, position);
        yaw += yaw_rate * dt;
    }
    void freeze() { velocity = V{}; yaw_rate = 0.f; }
};

} // namespace offboard_pushing
