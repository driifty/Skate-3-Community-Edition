#pragma once
// ==== retail object moving: Sk8::Physics::PhysState_OffBoard_Pushing (TU3 82D43B90..82D47278, vtable 82327364) ====
// research/OBJECT_DROPPER.md "seventh pass". Labels:
//   RECOVERED   read from TU3 code or the user's db.big (physics_state_offboard_pushing/default, physics_state_offboard/default).
//   INFERRED    structure taken from the Skate 2 Rust port (MoveObject 82D923D0) and checked against the TU3 listing order.
//   PROVISIONAL host stand-ins for pieces not yet recovered (marked at the use).
//
// What is transcribed: Reset (Skate 2 82D91D70 field set), the first-grab part of UpdateSpline (mass / tensor curves,
// grip offset clamp, spline orientation swap), ComputePushNormal, and MoveObject (82D45318): the stick-driven target
// velocity, the push-from-turn coupling, the large-turn / small-turn normal latch, the idle-force fade, the vector PID on the
// object velocity, the force clamp, the jerk limit, the smoothing, and the inline scalar PID on yaw rate with its torque clamp.
// TU3 check (private/pushing/MoveObject_82D45318.asm): the attribute loads appear in the same order as the Skate 2 port
// (forward 0x2258.., backward 0xF1C0.., sideways 0x096A.., rotation curves 0xE4FF.. / 0xBFB3.., maximum torque 0xAD32..,
// maximum force 0x7914.., normal tolerance 0x557F.., height scale 0xFDE8..). The Skate 2 correction-strength load (0xD982..)
// is not in the TU3 listing; its db.big value is 0, so the correction torque is zero either way.
//
// Not transcribed (PROVISIONAL / missing): ComputeTargetHandIK, the hand IK blends, CalculateSkeletonPosition's crouch /
// alignment curves (the skater keeps walking with the Biped controller), CalculateCollisionResponse, the emergency exit, and
// the animation graph's MoveObjectZ / X / Rot outputs (the stick is mapped directly, see `Controls`).
#include "skate3/anim/stock_collections.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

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
// wrap_turns_to_radians(angle * 1/2pi): the angle wrapped into [-pi, pi].
inline float wrap(float radians) {
    constexpr float tau = 6.28318530718f;
    const float turns = radians * 0.159154943f;
    return (turns - std::round(turns)) * tau;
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
struct Graph {
    std::array<float, 8> x{}, y{};
    float operator()(float input) const {
        if (!(input > x[0])) return y[0];
        for (std::size_t i = 1; i < 8; ++i)
            if (input <= x[i]) {
                const float span = x[i] - x[i - 1];
                return span > 0.f ? y[i - 1] + (y[i] - y[i - 1]) * (input - x[i - 1]) / span : y[i];
            }
        return y[7];
    }
};

// RECOVERED: every value from the user's db.big (keys checked present, 2026-11-04).
struct Tuning {
    float forward_limit{}, backward_limit{}, sideways_limit{}, maximum_torque{}, maximum_force{}, normal_tolerance{}, height_scale{},
        correction_strength{}, skeleton_distance{}, repush_delay{}, end_exclusion{};
    Graph rotation_from_push, rotation_speed, idle_force, force_mass_scale, torque_scale, max_rot_speed, skeleton_movement;
    float skeleton_max_speed{};
    std::array<float, 4> velocity_pid{}, angular_pid{}; // PhysicsControllerData {P, I, D, integral blend}
    static Tuning load(const skate3::anim::StockCollections& d) {
        const auto f = [&](const char* key) { return d.real("physics_state_offboard_pushing", "default", key); };
        const auto g = [&](const char* key) {
            const auto w = d.words<20>("physics_state_offboard_pushing", "default", key);
            Graph out;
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
        t.correction_strength = f("0xD9821C963B1AF858");
        t.skeleton_distance = f("0x96ECC98838ECCC11");
        t.repush_delay = f("0xB6730894F9DFE0B3");
        t.end_exclusion = d.real("physics_state_offboard", "default", "0x25236F554677F74F");
        t.rotation_from_push = g("0xE4FF0185DA44CDBD");
        t.rotation_speed = g("0xBFB3BEF0BB2661C0");
        t.idle_force = g("0x456327819B750B4E");
        t.force_mass_scale = g("0x57D37D696363167E");
        t.torque_scale = g("0x1CECE1CC07C5CD94");
        t.max_rot_speed = g("0xEABFCC79873A2859");
        t.skeleton_movement = g("0x4E91B4A605E54CC2");
        t.skeleton_max_speed = f("0x42438D4C6B209C09");
        t.velocity_pid = pid("0xDF79539DBDA006EE");
        t.angular_pid = pid("0xB46764285AD1DC5F");
        return t;
    }
};

// PROVISIONAL: Physics_States_OffBoard_Pushing input cvars at their Skate 2 initial values (initializers 82F93320.. in the Skate 2
// image). The TU3 initializers are not yet read; TU3 MoveObject does load cvar references at the same points.
struct Cvars {
    float force_smoothing = 0.1f;        // kMOVOBJ_ForceSmoothing (0x3DCCCCCD)
    float push_from_turn = -0.25f;       // kPushFromTurnScalar (0xBE800000)
    float max_jerk_per_frame = 4.f;      // kMaxJerkPerFrame (0x40800000)
};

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
};

// The animation graph's MoveObjectZ / MoveObjectX / MoveObjectRot outputs. PROVISIONAL: the stick mapped directly
// (left stick Y = Z, left stick X = Rot, X = 0) until the anim_moveobjects graph node is transcribed.
struct Controls { float move_z{}, move_x{}, move_rot{}; };

struct ApplyForce { V force{}, position{}, torque{}; }; // ApplyForceToGrabSplineObjectDeferred 8275FF00 payload

struct State {
    Tuning tuning;
    Cvars cvars;
    VectorPid pid_object_vel;
    ScalarPid pid_object_angular_vel;
    V reach_base{}, spline_dir{}, target_push_normal{}, last_push_normal{}, target_x_direction{}, smoothed_force{}, acceleration{};
    V hands_position{};     // blended spline hands translation (+100): the grip point on the spline
    std::array<V, 4> hands{}; // current spline hands transform: [0] x, [2] = -push normal
    float spline_length{}, grip_offset{}, object_mass = 1.f, force_mass_scale = 1.f, object_y_tensor = 1.f, torque_scale = 1.f,
          max_rot_speed{}, time_without_forces{}, time_grabbing{};
    bool grab_object{}, swapped{};
    std::uint64_t updates{};

    explicit State(Tuning t) : tuning(std::move(t)) {
        pid_object_vel.control = tuning.velocity_pid;
        pid_object_angular_vel.control = tuning.angular_pid;
    }
    // Reset (Skate 2 82D91D70, INFERRED field set): PID histories cleared, controls kept.
    void reset() {
        reach_base = spline_dir = target_push_normal = last_push_normal = target_x_direction = smoothed_force = acceleration = hands_position = V{};
        hands = {};
        pid_object_vel.reset();
        pid_object_angular_vel.reset();
        spline_length = grip_offset = 0.f;
        object_mass = force_mass_scale = object_y_tensor = torque_scale = 1.f;
        max_rot_speed = time_without_forces = time_grabbing = 0.f;
        grab_object = swapped = false;
    }
    // ComputePushNormal (82D448D8 in TU3; Skate 2 82D87678): the horizontal spline normal, flipped to face the reach base.
    V push_normal(const V& p1, const V& p2) const {
        V along = sub(p2, p1);
        along[1] = 0.f;
        V normal = normalize_safe(cross(along, V{0.f, 1.f, 0.f, 0.f}), V{0.f, 0.f, 1.f, 0.f});
        V toward = sub(scale(add(p1, p2), .5f), reach_base);
        toward[1] = 0.f;
        return dot(normal, toward) > 0.f ? neg(normal) : normal;
    }
    // UpdateSpline (82D444A0): the spline reorder by the reach side, the grip point, the hands frame.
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
        }
        if (cross(sub(s.p1, reach_base), sub(s.p2, reach_base))[1] < 0.f) { // reversal so the skater's side is consistent
            std::swap(s.p1, s.p2);
            grip_offset = spline_length - grip_offset;
            swapped = !swapped;
        }
        const V along = normalize_safe(sub(s.p2, s.p1), V{1.f, 0.f, 0.f, 0.f});
        spline_dir = along;
        const float t = s.length > 0.f ? grip_offset / s.length : .5f;
        hands_position = madd(sub(s.p2, s.p1), t, s.p1);
        const V normal = push_normal(s.p1, s.p2);
        hands[2] = neg(normal);
        hands[1] = V{0.f, 1.f, 0.f, 0.f};
        hands[0] = cross(hands[1], hands[2]);
        hands[3] = hands_position;
    }
    // Enter (82D442D0): the first spline update, then the target normals from the current hands.
    void enter(Spline& s, const V& hips, float mass, float y_tensor) {
        reset();
        update_spline(s, hips, true, mass, y_tensor);
        grab_object = true;
        target_push_normal = last_push_normal = neg(hands[2]);
        target_x_direction = neg(hands[0]);
    }
    // MoveObject (82D45318). `ground_y`: processed ground position (all states) Y.
    ApplyForce move_object(const Spline& spline, const Controls& c, float ground_y) {
        const Tuning& t = tuning;
        ++updates;
        const V relative_body = sub(spline.body_position, hands_position);
        const V lateral = neg(spline_dir);
        const float lever = dot(lateral, relative_body);
        const float sign = fsel(lever, 1.f, -1.f);
        const float unsigned_lever = lever * sign;
        const float rotation_from_push = t.rotation_from_push(unsigned_lever) * sign;
        float rotation_input = c.move_rot + rotation_from_push * c.move_z;
        rotation_input = fsel(1.f - rotation_input, rotation_input, 1.f); // upper clamp only (native fsel)
        const float rotation_speed = -((t.rotation_speed(unsigned_lever) * rotation_input) * max_rot_speed);
        const float lever_velocity = lever * rotation_speed;
        float forward = c.move_z * (c.move_z > 0.f ? t.forward_limit : t.backward_limit);
        const float sideways = c.move_x * t.sideways_limit;
        forward = -std::fma(cvars.push_from_turn, lever_velocity, -forward); // fnmsubs
        const V current_normal = neg(hands[2]);
        V correction_torque{};
        bool turning;
        if (std::fabs(rotation_speed) < 0.1f) { // 0x3DCCCCCD; unordered takes the large-turn path
            const float angle = wrap(unsigned_angle(current_normal, target_push_normal));
            if (t.normal_tolerance > std::fabs(angle)) {
                correction_torque = scale(cross(target_push_normal, current_normal), t.correction_strength * force_mass_scale);
                correction_torque[0] = correction_torque[2] = 0.f;
            } else {
                target_push_normal = current_normal;
                target_x_direction = neg(hands[0]);
            }
            turning = false;
        } else {
            target_push_normal = current_normal;
            target_x_direction = neg(hands[0]);
            turning = true;
        }
        V velocity = madd(neg(target_push_normal), forward, scale(target_x_direction, sideways));
        const bool moving = !(1e-4f > dot(velocity, velocity)); // 0x38D1B717
        float force_blend;
        if (turning || moving) {
            time_without_forces = 0.f;
            force_blend = 1.f;
        } else {
            time_without_forces += 1.f / 60.f; // 0x3C888889
            force_blend = t.idle_force(time_without_forces);
        }
        correction_torque = scale(correction_torque, force_blend);
        // CalculateCollisionResponse's skeleton offset term: not ported (collision_offset_active stays false).
        V force = pid_object_vel.update(sub(velocity, spline.velocity));
        force[1] = 0.f;
        force = clamp_length(force, t.maximum_force);
        force = scale(force, force_blend);
        const V desired_acceleration = scale(scale(force, force_mass_scale), 1.f / object_mass);
        const V change = clamp_length(sub(desired_acceleration, acceleration), cvars.max_jerk_per_frame);
        acceleration = add(acceleration, change);
        force = scale(scale(acceleration, object_mass), 1.f / force_mass_scale);
        smoothed_force = madd(force, cvars.force_smoothing, scale(smoothed_force, 1.f - cvars.force_smoothing));
        pid_object_vel.output = force; // fed back into the velocity PID (+3C0)
        const float body_height = ground_y - spline.body_position[1];
        const V force_position{0.f, body_height * t.height_scale, 0.f, 0.f};
        const float turn = wrap(signed_angle_y(last_push_normal, current_normal));
        last_push_normal = current_normal;
        ScalarPid& pid = pid_object_angular_vel;
        const float integral_keep = 1.f - pid.control[3];
        const float error_value = -std::fma(turn, 59.9999962f, -rotation_speed); // 0x426FFFFF
        const float derivative = error_value - pid.last_error;
        pid.last_error = error_value;
        pid.derivative = derivative;
        pid.integral = std::fma(integral_keep, pid.integral, pid.control[3] * error_value);
        const float d_i = std::fma(pid.control[2], derivative, pid.control[1] * pid.integral);
        pid.output = std::fma(pid.control[0], error_value, d_i) + pid.output;
        const float lower = fsel(-t.maximum_torque - pid.output, -t.maximum_torque, pid.output);
        pid.output = fsel(t.maximum_torque - lower, lower, t.maximum_torque) * force_blend;
        V torque = clamp_length(add(V{0.f, pid.output, 0.f, 0.f}, correction_torque), t.maximum_torque);
        torque = scale(torque, torque_scale);
        time_grabbing += 1.f / 60.f;
        return {scale(force, force_mass_scale), force_position, torque};
    }
};

// CalculateSkeletonPosition (TU3 82D46610; Skate 2 82D93690) reduced to its anchor term (PROVISIONAL): the skater moves so the
// grip sits `skeleton_distance` (0.7 m, RECOVERED) ahead along the push normal, scaled by the RECOVERED movement curve of the
// time on this spline and clamped to the RECOVERED maximum speed (8 m/s) per 1/60 s. Not ported: the crouch, the raw-hand
// midpoint (the hips stand in), the initial grab blend curves, the collision offset and the height term.
inline V skeleton_delta(const State& s, const V& hips) {
    const V normal = neg(s.hands[2]); // towards the skater
    V target = madd(normal, s.tuning.skeleton_distance, s.hands_position);
    V correction = sub(target, hips);
    correction[1] = 0.f;
    return clamp_length(scale(correction, s.tuning.skeleton_movement(s.time_grabbing)), s.tuning.skeleton_max_speed / 60.f);
}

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
