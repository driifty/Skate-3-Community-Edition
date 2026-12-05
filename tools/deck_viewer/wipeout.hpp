#pragma once
// TU3 wipeout owner for the deck viewer, ported from the Rust reference (read
// only), same arithmetic policy as the other viewer ports (riding_reference.hpp:
// exact IEEE reciprocal / rsqrt seeds with the recovered refinements, std::fma
// exactly where the reference uses mul_add, unfused products elsewhere):
//   requests            skate-core player/wipeout/{requests,common,ground,air}.rs
//                       (ClearRequests / IsWipeout 82DB9100 / IsRunout 82DB9188,
//                       Ground 82D8F9E0, GroundAnimation 82D8F918, Air 82D90358 /
//                       82D8FEE8, bad landing 82D90D08, plants 82D8FDC0)
//   grind_post_check    skate-core physics/grind_forces/post.rs (82D43098 -> 82D90898)
//   State               skate-core player/wipeout_state/data.rs (Reset 82D3B3A8)
//   math / orientation  wipeout_state/{math,orientation}.rs (82BD3D90, 8296EC98,
//                       8286CD88, alignment 82D3C770)
//   Skeleton ops        wipeout_state/{body,torque}.rs (82BE74C8, 82BE75B0, 82BE76B0,
//                       82BE32D0, 82BE3998, 82BEC0E8, 82BE3B58) and
//                       skeleton_body/runtime.rs ApplyDisplacementToPart 82BE7788
//   weights / profiles  wipeout_state/{weights,profiles}.rs (82D3BE04, 82D3C3F8, 82D3C928)
//   control_*           wipeout_state/control_{air,ground,profile_air}.rs
//                       (82D3DD40, 82D3D660, 82D3CB50)
//   response / recovery wipeout_state/{response,recovery}.rs (82D3E678, 82D3E348,
//                       82D3E8C0, 82D3EAE0, 82D3E980, 82D3E5E8, 82D3ED30)
//   output              wipeout_state/output.rs (Fill 82D3EEE8)
//   ragdoll drives      wipeout_state/drives.rs (UpdateRagdoll 82BEB0C8, 82BEB790)
//   contact responses   wipeout_state/contact_response{,/material10,/material11}.rs
//                       (82D91708..82D92440)
//   update_roots        wipeout_state/skeleton.rs (UpdateRootTransformsWipeout 82BDFBE8)
//   ragdoll limits      skate-game physics/wipeout_states/ragdoll/settings.rs
//   SkeletonController  skate-game physics/skeleton_controller.rs (82D911A8)
//   CollisionMode       skate-core physics/skeleton_body/collision_mode.rs
//                       (82BE7280, 82BE6D60, selector 82D913C0 modes 7..10)
//   travel_angle        skate-core physics/board_input_output.rs (82C030B8, Processed2736)
// Pure functions over plain values; the viewer's owner glue (wipeout_owner.hpp)
// moves the live skater's words in and out. Differential test: wipeout_vs_rust.cpp
// (CTest wipeout_vs_rust) against research/private/wipeout-ref-stage.
#include "skeleton_root.hpp"
#include "skate3/anim/action/conditions.hpp"
#include "skate3/anim/input/native_math.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>

namespace skate3::viewer::reference::wipeout {

using V = std::array<float, 4>;
using F = Frame; // native affine columns X, Y, Z, translation (AnimationPartTransform)

inline constexpr float kDt = 0.016666668f; // 0x3C888889 (820849C8)
static_assert(std::bit_cast<std::uint32_t>(kDt) == 0x3C888889u);
inline float flip_sign(float v) { return std::bit_cast<float>(std::bit_cast<std::uint32_t>(v) ^ 0x8000'0000u); }

// ============================================================ math.rs (all four lanes)
namespace math {
inline V add(const V& a, const V& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2], a[3] + b[3]}; }
inline V sub(const V& a, const V& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }
inline V scale(const V& a, float b) { return {a[0] * b, a[1] * b, a[2] * b, a[3] * b}; }
inline V madd(const V& a, float b, const V& c) {
    return {std::fma(a[0], b, c[0]), std::fma(a[1], b, c[1]), std::fma(a[2], b, c[2]), std::fma(a[3], b, c[3])};
}
inline float dot(const V& a, const V& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; } // native_arithmetic::dot3
inline V cross(const V& a, const V& b) {
    return {std::fma(-a[2], b[1], a[1] * b[2]), std::fma(-a[0], b[2], a[2] * b[0]), std::fma(-a[1], b[0], a[0] * b[1]),
            std::fma(-a[3], b[3], a[3] * b[3])};
}
inline float length(const V& a) {
    const float square = dot(a, a);
    return square == 0.f ? 0.f : square * inverse_length_squared(square, 2);
}
inline V normalize(const V& a) { return scale(a, inverse_length_squared(dot(a, a), 2)); }
// Original 830BD350 is splatted 358637BD.
inline V normalize_or(const V& a, const V& fallback) { return length(a) > bits(0x358637BDu) ? normalize(a) : fallback; }
inline float reciprocal(float v) {
    float inv = anim::input::reciprocal_estimate(v);
    for (int i = 0; i < 2; ++i) inv = std::fma(inv, std::fma(-inv, v, 1.f), inv);
    return inv;
}
inline float clamp(float v, float low, float high) {
    v = low - v >= 0.f ? low : v;
    return high - v >= 0.f ? v : high;
}
// 82BD3D90: short vectors retain all four lanes.
inline V limit_length(const V& v, float maximum) {
    const float len = length(v);
    if (!(len >= bits(0x37800000u))) return v;
    const float cap = maximum - len >= 0.f ? len : maximum;
    return scale(scale(v, cap), reciprocal(len));
}
inline float wrap_angle(float angle) {
    const float turns = angle * bits(0x3E22F983u);
    const float fraction = turns - std::floor(turns);
    const float centered = fraction > 0.5f ? fraction - 1.f : fraction;
    return centered * bits(0x40C90FDBu);
}
inline float acos(float v) { return native_acos(v); }                     // trigonometry.rs acos
inline float asin(float v) { return anim::action::native_asin(v); }       // trigonometry.rs asin
inline V transform(const F& frame, const V& v) { return madd(frame[2], v[2], madd(frame[1], v[1], scale(frame[0], v[0]))); }
} // namespace math

// ============================================================ orientation.rs
namespace orientation {
// 82D3C8CC..C8F8 / 82D3CF84..CFFC: the two fused cross stages.
inline V rotate(const V& q, const V& v) {
    const V first = math::cross(q, v);
    const V middle = math::madd(v, q[3], first);
    return math::madd(math::cross(q, middle), 2.f, v);
}
// 82D3C770: Euler X/Y degrees -> rotated up axis.
inline V alignment_up(float x_degrees, float y_degrees) {
    const float radians = bits(0x3C8EFA35u);
    const auto [sx, cx] = sin_cos((x_degrees * radians) * 0.5f);
    const auto [sy, cy] = sin_cos((y_degrees * radians) * 0.5f);
    const auto [sz, cz] = sin_cos(0.f);
    const float cxcz = cx * cz, sxcz = sx * cz, sxsz = sx * sz, cxsz = cx * sz;
    const float qy = std::fma(cy, sxsz, sy * cxcz); // 82D3C8B0
    const float qw = std::fma(cy, cxcz, sy * sxsz); // 82D3C8B4
    const float qz = cy * cxsz - sy * sxcz;
    const float qx = cy * sxcz - sy * cxsz;
    return rotate({qx, qy, qz, qw}, {0.f, 1.f, 0.f, 0.f});
}
// 8296EC98: both squared lengths > 0x38D1B717, one refinement each.
inline float signed_angle(const V& left, const V& right, const V& axis) {
    const float a = math::dot(left, left), b = math::dot(right, right);
    if (!(a > bits(0x38D1B717u) && b > bits(0x38D1B717u))) return 0.f;
    const V l = math::scale(left, inverse_length_squared(a, 1));
    const V r = math::scale(right, inverse_length_squared(b, 1));
    const float angle = math::acos(math::clamp(math::dot(l, r), -1.f, 1.f));
    return math::dot(math::cross(l, r), axis) < 0.f ? bits(0x40C90FDBu) - angle : angle;
}
// 8286CD88.
inline float projected_angle(const V& left, const V& right, const V& axis) {
    if (!(math::dot(left, left) * math::dot(right, right) > bits(0x37800000u))) return 0.f;
    return signed_angle(math::sub(left, math::scale(axis, math::dot(axis, left))),
                        math::sub(right, math::scale(axis, math::dot(axis, right))), axis);
}
} // namespace orientation

// ============================================================ player/wipeout requests
// Original request arrays 20/56, count 200, mode 208 and timers 192/196/204.
struct Requests {
    std::array<bool, 34> reasons{};
    std::array<float, 34> values{};
    std::uint32_t count{};
    float cooldown{};
    std::int32_t contact_frames{};
    float balance{};
    std::uint32_t mode{};

    void initialize_player() { cooldown = bits(0x3D23D70Au); } // Player init 82DB3024
    void teleport() { cooldown = bits(0x3ECCCCCDu); }         // Teleport 82DB8DB4
    void enter_ground() { if (mode != 1) { balance = 0.f; mode = 1; } }
    // A repeated request increments the original counter even if its bit was set.
    void request(std::size_t index, float value) { reasons[index] = true; values[index] = value; ++count; }
    void clear_after_selection() { reasons.fill(false); values.fill(0.f); count = 0; } // SystemLogic 82DB6000
    void reset_systems() { mode = 0; count = 0; }                                       // ResetSystems 82DB9354
    bool operator==(const Requests&) const = default;
};
struct RequestInput {
    std::uint32_t flags_2468{}, flags_2476{}, flags_2480{}, flags_2484{};
    float animation_up_y{};
    std::uint32_t category{};
};
// 82DB9188: count reflects individual triggers, not unique reasons.
inline bool requests_runout(const Requests& s, const RequestInput& f) {
    return (s.count == 1 && (s.reasons[2] || s.reasons[24] || s.reasons[10]) && (f.flags_2468 & (1u << 5)) == 0u &&
            (f.flags_2476 & (1u << 26)) == 0u && std::fabs(f.animation_up_y) > bits(0x3F4F5C29u)) ||
           ((f.flags_2484 & (1u << 12)) != 0u && f.category == 400u);
}
// 82DB9100 first excludes runout, then combines reason OR with 2480 bit 3.
inline bool requests_wipeout(const Requests& s, const RequestInput& f) {
    bool any = false;
    for (const bool r : s.reasons) any = any || r;
    return !requests_runout(s, f) && (any || (f.flags_2480 & (1u << 3)) != 0u);
}

// data.rs Frame: the actual observation values consumed by 82D8F9E0 / 82D90358.
struct Frame {
    std::uint32_t flags_2468{}, flags_2472{}, flags_2476{}, flags_2480{}, flags_2484{};
    std::uint32_t category{};
    float timestep{}, time_on_ground{}, speed{};
    V animation_up{};
    float landing_angle{};
    V deck_velocity{}, com_velocity{};
    std::int32_t jump_fix_frames{};
    F deck{}, input_board{}, world_to_animation{};
    V closing_velocity{};
    std::uint32_t board_material_flags{};
    bool board_contact{}, wheel_contact{};
    V board_contact_normal{};
    float opposing_contact{};
    std::array<float, 8> regions_force{};
    float maximum_skater_force{}, vehicle_force{};
    bool group_8{}, conflicting{}, compliant{};
    V highest_normal{};
    V pose_error{};
    float maximum_pose_error{};
    bool flip_active{};
    float flip_requested_speed{};
    float system_up_y{};
    bool grind_selected{}, grind_normal_valid{};
    V grind_normal{};
};
struct Mode {
    bool check_squash{}, check_bad_landing{};
    float ground_xz{}, bad_landing_scale{};
};
struct GroundSettings {
    float vehicle_scalar{}, vehicle_contact{}, skitch_contact{}, skitch_scalar{}, skitch_arms_scalar{}, skater_scalar{},
        max_squash{}, max_squash_coffin{}, max_displacement{}, max_contact{}, max_arm_contact{}, max_deck_error{},
        opposing_contact{}, y_acceleration{}, light_dmo_scalar{}, player_scalar{}, ai_scalar{}, skitch_acc_scalar{},
        balance_total{}, balance_min_speed{}, balance_base{};
};
struct AirSettings {
    float xz_trick{}, y_trick{}, xz_acceleration{}, y_acceleration{}, max_squash{}, max_displacement{}, max_contact{},
        max_arm_contact{}, body_flip_scalar{}, body_flip_acc_scalar{}, light_dmo_scalar{};
    std::int32_t ignore_danger_frames{};
    float max_landing_speed{}, max_stairs_speed{}, max_grind_speed{};
    PointGraph<8> max_landing_angle; // Layout0 PointNegGraph, X16 / Y48
};
struct Settings {
    GroundSettings ground;
    AirSettings air;
    float lean_contact_y{};
};

namespace detail {
inline float selected_max(float a, float b) { return a - b >= 0.f ? a : b; }
} // namespace detail
// 82BD88A0 reads the unweighted regional forces in this exact pair order.
inline bool regional_force(const Frame& frame, float body, float arms) {
    using detail::selected_max;
    const auto& f = frame.regions_force;
    const float a = selected_max(f[0], f[1]), b = selected_max(f[5], f[4]), c = selected_max(f[7], f[6]);
    return selected_max(selected_max(a, b), c) > body || selected_max(f[2], f[3]) > arms;
}
namespace detail {
inline void vehicle(Requests& state, const Settings& s, const Frame& f) {
    const float limit = (f.flags_2476 & 8u) != 0u ? s.ground.skitch_contact : s.ground.vehicle_contact;
    if (f.vehicle_force > limit) state.request(7, 0.f);
}
// 82D90AB8 rotates closing velocity 656 by the actual WorldToAnim basis.
inline void closing(Requests& state, const Frame& f, float xz, float y) {
    if (!f.board_contact) return;
    const V& v = f.closing_velocity;
    const F& m = f.world_to_animation;
    V local{};
    for (std::size_t i = 0; i < 4; ++i) local[i] = std::fma(m[2][i], v[2], std::fma(m[1][i], v[1], m[0][i] * v[0]));
    if (math::length({local[0], 0.f, local[2], local[3]}) > xz || std::fabs(local[1]) > y) {
        state.request(2, 0.f);
        if (regional_force(f, 1.f, 20.f)) state.request(0, 0.f);
    }
}
inline void leaning(Requests& state, const Settings& s, const Frame& f) {
    if (f.animation_up[1] < s.lean_contact_y && f.compliant && f.highest_normal[1] > bits(0x3F34FDF4u)) state.request(19, 0.f);
}
inline void bad_landing(Requests& state, const Settings& s, const Mode& mode, const Frame& f, bool use_com) {
    if (!mode.check_bad_landing || !f.board_contact) return;
    const V& velocity = use_com ? f.com_velocity : f.deck_velocity;
    V normal = f.board_contact_normal;
    if (f.grind_selected) {
        if (f.grind_normal_valid) normal = f.grind_normal;
        if (-math::dot(normal, velocity) > s.air.max_grind_speed * mode.bad_landing_scale) state.request(8, 0.f);
    } else {
        const float into = -math::dot(normal, velocity);
        V tangent{};
        for (std::size_t i = 0; i < 4; ++i) tangent[i] = std::fma(normal[i], into, velocity[i]);
        const float angle_limit = s.air.max_landing_angle.evaluate(math::length(tangent)) * mode.bad_landing_scale;
        if (std::fabs(f.landing_angle) > angle_limit) state.request(5, 0.f);
        const float limit = (f.board_material_flags & (1u << 31)) != 0u ? s.air.max_stairs_speed : s.air.max_landing_speed;
        if (into > limit * mode.bad_landing_scale) state.request(6, into);
    }
}
} // namespace detail

// 82D8F9E0, the complete ground checks.
inline void check_ground(Requests& state, const Settings& s, const Mode& mode, const Frame& f) {
    state.enter_ground();
    if (state.cooldown > 0.f) { state.cooldown -= f.timestep; return; }
    const auto& g = s.ground;
    const float vehicle = f.group_8 ? g.vehicle_scalar : 1.f;
    const float trick = (f.flags_2472 & (1u << 15)) != 0u ? bits(0x3E99999Au) : 1.f;
    const float skitch = (f.flags_2476 & 8u) != 0u ? g.skitch_scalar : 1.f;
    const float arms = (f.flags_2476 & 8u) != 0u ? g.skitch_arms_scalar : 1.f;
    const float skater = (f.flags_2472 & (1u << 28)) == 0u && f.maximum_skater_force > 0.f ? g.skater_scalar : 1.f;
    const float scale = ((vehicle * trick) * skitch) * skater;
    const float squash = (f.flags_2476 & (1u << 30)) != 0u ? g.max_squash_coffin : g.max_squash;
    const float displacement = g.max_displacement * scale;
    if ((mode.check_squash || f.time_on_ground > bits(0x3D4CCCCDu)) && f.maximum_pose_error > vehicle * squash) state.request(18, 0.f);
    else if (math::dot(f.pose_error, f.pose_error) > displacement * displacement) state.request(1, 0.f);
    else if (regional_force(f, g.max_contact * scale, g.max_arm_contact * arms)) state.request(0, 0.f);
    detail::vehicle(state, s, f);
    if ((f.flags_2484 & (1u << 21)) == 0u) {
        const float cosine = std::fmin(std::fmin(math::dot(f.deck[0], f.input_board[0]), math::dot(f.deck[1], f.input_board[1])),
                                       math::dot(f.deck[2], f.input_board[2]));
        if (math::acos(std::fmin(std::fmax(cosine, -1.f), 1.f)) > g.max_deck_error) state.request(3, 0.f);
    }
    float xz{}, y{};
    if ((f.flags_2472 & (1u << 15)) != 0u) {
        xz = s.air.xz_trick;
        y = s.air.y_trick;
    } else {
        xz = mode.ground_xz;
        y = g.y_acceleration;
        if ((f.board_material_flags & (1u << 30)) != 0u) {
            const float scalar = (f.flags_2472 & (1u << 28)) != 0u ? g.ai_scalar : g.player_scalar;
            xz *= scalar;
            y *= scalar;
        }
        if ((f.board_material_flags & (1u << 29)) != 0u) xz *= g.light_dmo_scalar;
        if ((f.flags_2476 & 8u) != 0u) { xz *= g.skitch_acc_scalar; y *= g.skitch_acc_scalar; }
        if ((f.flags_2484 & (1u << 21)) != 0u) { xz = 0.f; y = 0.f; }
    }
    detail::closing(state, f, xz, y);
    const float skitch_gate = (f.flags_2476 & (1u << 23)) != 0u ? 0.f : 1.f;
    const float slide_gate = (f.flags_2468 & (1u << 5)) != 0u ? 0.f : 1.f;
    const float speed = (g.balance_min_speed - f.speed) / g.balance_min_speed;
    const float amount = (speed * (1.f - f.animation_up[1])) * slide_gate;
    const float delta = std::fma(amount, skitch_gate, -g.balance_base);
    state.balance = delta > 0.f ? state.balance + delta : 0.f;
    if (state.balance > g.balance_total) state.request(11, 0.f);
    if (f.conflicting) state.request(16, 0.f);
    detail::leaning(state, s, f);
}
// GroundAnimation 82D8F918: the extra checks run even during the cooldown. Caller 82D34140 supplies scale 1.
inline void check_ground_animation(Requests& state, const Settings& s, const Mode& mode, const Frame& f, float scale) {
    check_ground(state, s, mode, f);
    if (regional_force(f, s.air.max_contact, s.air.max_arm_contact)) state.request(0, 0.f);
    if (f.opposing_contact > s.ground.opposing_contact * scale) state.request(20, 0.f);
}
// 82D8FEE8, the shared off-board air collision check.
inline void check_air_collision(Requests& state, const Settings& s, const Mode& mode, const Frame& f) {
    if (mode.check_squash && f.maximum_pose_error > s.air.max_squash) state.request(18, 0.f);
    else if (math::dot(f.pose_error, f.pose_error) > s.air.max_displacement * s.air.max_displacement) state.request(1, 0.f);
    else if (regional_force(f, s.air.max_contact, s.air.max_arm_contact)) state.request(0, 0.f);
}
// 82D90358 including the bad landing 82D90D08.
inline void check_air(Requests& state, const Settings& s, const Mode& mode, const Frame& f, bool use_com) {
    if (state.mode != 2) { state.mode = 2; state.contact_frames = 0; }
    if (f.board_contact) state.contact_frames = 4;
    if (state.contact_frames > 0) state.contact_frames -= 1;
    if (state.cooldown > 0.f) { state.cooldown -= f.timestep; return; }
    detail::vehicle(state, s, f);
    const auto& a = s.air;
    const bool body_flip = (f.flags_2476 & (1u << 26)) != 0u;
    const float scalar = body_flip ? a.body_flip_scalar : 1.f;
    const float deck_scalar = body_flip ? a.body_flip_acc_scalar : 1.f;
    float xz{}, y{};
    if ((f.flags_2472 & (1u << 15)) != 0u && f.jump_fix_frames > a.ignore_danger_frames) { xz = a.xz_trick; y = a.y_trick; }
    else if (f.wheel_contact) { xz = mode.ground_xz * deck_scalar; y = s.ground.y_acceleration; }
    else { xz = a.xz_acceleration * deck_scalar; y = a.y_acceleration; }
    if ((f.board_material_flags & (1u << 29)) != 0u) xz *= a.light_dmo_scalar;
    detail::closing(state, f, xz, y);
    const float displacement = a.max_displacement * scalar;
    if (mode.check_squash && f.maximum_pose_error > a.max_squash * scalar) state.request(18, 0.f);
    else if (math::dot(f.pose_error, f.pose_error) > displacement * displacement) state.request(1, 0.f);
    else if (regional_force(f, a.max_contact * scalar, a.max_arm_contact)) state.request(0, 0.f);
    if (f.flip_active && f.flip_requested_speed == 0.f && f.system_up_y < 0.f) state.request(4, 0.f);
    detail::bad_landing(state, s, mode, f, use_com);
    detail::leaning(state, s, f);
    // Two independent sensitive conditions can request 21 twice.
    if ((f.flags_2476 & (1u << 26)) != 0u && f.compliant) state.request(21, 0.f);
    if ((f.flags_2472 & (1u << 6)) != 0u && (f.compliant || f.board_contact)) state.request(21, 0.f);
}
// 82D8FDC0, FootPlant post-physics checks.
inline void check_plant(Requests& state, const Settings& s, const Frame& f) {
    state.mode = 3;
    if (f.maximum_pose_error > s.ground.max_squash) state.request(18, 0.f);
    else if (math::length(f.pose_error) > s.air.max_displacement) state.request(1, 0.f);
    else if (regional_force(f, s.air.max_contact, s.air.max_arm_contact)) state.request(0, 0.f);
    detail::closing(state, f, s.air.xz_trick, s.air.y_trick);
}

// grind_forces/post.rs: grind Post 82D43098 -> Wipeout 82D90898 (physics_wipeout layout 164..212).
struct GrindPostSettings {
    float max_arm_contact_164{}, max_body_contact_168{}, xz_acceleration_204{}, max_displacement_208{}, max_angular_deck_error_212{};
};
inline void grind_post_check(Requests& state, const GrindPostSettings& settings, const Frame& f) {
    state.mode = 5; // preserve balance, timers and existing requests
    if (math::dot(f.pose_error, f.pose_error) > settings.max_displacement_208 * settings.max_displacement_208) state.request(1, 0.f);
    else if (regional_force(f, settings.max_body_contact_168, settings.max_arm_contact_164)) state.request(0, 0.f);
    if (f.board_contact) { // 82D90AB8
        const V& v = f.closing_velocity;
        const F& m = f.world_to_animation;
        V local{};
        for (std::size_t i = 0; i < 4; ++i) local[i] = std::fma(m[2][i], v[2], std::fma(m[1][i], v[1], m[0][i] * v[0]));
        const V planar{local[0], 0.f, local[2], local[3]};
        const float square = math::dot(planar, planar);
        const float len = square == 0.f ? 0.f : square * inverse_length_squared(square, 2);
        if (len > settings.xz_acceleration_204 || std::fabs(local[1]) > 100.f) {
            state.request(2, 0.f);
            if (regional_force(f, 1.f, 20.f)) state.request(0, 0.f);
        }
    }
    // 82D909B0 always checks all three corresponding deck / input axes.
    const float cosine = std::fmin(std::fmin(math::dot(f.deck[0], f.input_board[0]), math::dot(f.deck[1], f.input_board[1])),
                                   math::dot(f.deck[2], f.input_board[2]));
    if (math::acos(std::fmin(std::fmax(cosine, -1.f), 1.f)) > settings.max_angular_deck_error_212) state.request(3, 0.f);
}

// ============================================================ board_input_output.rs travel angle 82C030B8
// Processed2736 (Skateboard172): the deck forward against the ground velocity about the reckoning ground up.
inline float travel_angle(const V& forward, const V& velocity, const V& normal, const V& ground_up) {
    const auto reject = [](const V& v, const V& n) {
        const float d = dot3(v, n);
        return V{v[0] - n[0] * d, v[1] - n[1] * d, v[2] - n[2] * d, 0.f};
    };
    V projected = reject(forward, normal);
    if (!(dot3(projected, velocity) > 0.f)) projected = {projected[0] * -1.f, projected[1] * -1.f, projected[2] * -1.f, 0.f};
    const float angle = dot3(projected, projected) * dot3(velocity, velocity) > bits(0x37800000u)
                            ? signed_angle(reject(projected, ground_up), reject(velocity, ground_up), ground_up)
                            : 0.f;
    const float turns = angle * bits(0x3E22F983u);
    const float fraction = turns - std::floor(turns);
    return (fraction - (fraction > 0.5f ? 1.f : 0.f)) * bits(0x40C90FDBu);
}

// ============================================================ wipeout_state/data.rs (Reset 82D3B3A8)
struct State {
    float time{}, settled_time{}, time_until_teleport{}, impaled_time{}, no_support_time{}, response_time{},
        extra_weight_zero_time{}, slow_time{}, surface_height{};                                  // 304..336
    V board_offset{}, forward{}, right{}, angular_velocity{}, retained_tilt{}, velocity{}, retained_velocity{},
        predicted_position{};                                                                    // 352..464
    bool over{}, slow{}, material_eleven_response{}, air_collision_mode{}, request_teleport{}, move_board{},
        special_surface{}, below_surface{}, retained_velocity_active{};                          // 480..488
    float sideways_input{}, forward_input{}, orientation{}, collision_weight{}, controlled_weight{}, control_time{},
        retained_sideways_input{}, retained_forward_input{}, response_scalar{};                  // 492..524
    float extra_weight{1.f}, maximum_speed{10.f}, response_start_speed{}, response_change{};   // 528..540
    std::uint32_t board_move_frames{}, response_count{};                                       // 544 / 548
    std::int32_t response_frames{-1}, airborne_frames{-1}, teleport_countdown{-1};             // 552..560
    bool prevent_manual{}, ignore_reset{}, reset_ever{}, ever_settled{}, recovery_eligible{}, teleport_pending{},
        ever_impaled{}, direction_initialized{}, material_ten_response{}, imminent_surface_twelve{};
    bool allow_retained_velocity{true}, response_finished{}, surface_query{};
    std::size_t profile{};                                                                     // 580
    float predicted_time{std::numeric_limits<float>::max()};                                  // 832
};

// ============================================================ the live skater the wipeout code touches
// SkeletonBody: the 26 parts' rates / inertia fields read or written here, and
// the physical record (Skeleton+1552..4480). Velocities keep W 0 (Vector3 rates).
struct Skeleton {
    std::array<V, 26> linear_velocity{};    // rates.linear_velocity (XYZ)
    std::array<V, 26> force_acceleration{}; // rates.force_acceleration (XYZ)
    std::array<bool, 26> cool_down_cleared{};
    std::array<float, 26> inverse_mass{}, linear_drag{}, angular_drag{};
    std::array<F, 26> pose{};               // record.pose
    std::array<V, 26> positions{}, velocities{};
    V centre_of_mass{}, centre_of_mass_velocity{};
    std::array<float, 24> fractional{};     // animation_masses.fractional (4656)

    // ApplyDisplacementToPart 82BE7788: the force accumulator, cool-down cleared.
    void apply_part_displacement(std::size_t part, const V& d) {
        const float step = kDt;
        float inverse_step = anim::input::reciprocal_estimate(step);
        for (int i = 0; i < 2; ++i) inverse_step = std::fma(inverse_step, std::fma(-inverse_step, step, 1.f), inverse_step);
        for (std::size_t k = 0; k < 3; ++k) force_acceleration[part][k] += (d[k] * inverse_step) * inverse_mass[part];
        cool_down_cleared[part] = true;
    }
};

// ============================================================ body.rs
namespace body {
inline void set_velocity(Skeleton& b, const V& v) { for (std::size_t i = 1; i < 24; ++i) b.linear_velocity[i] = {v[0], v[1], v[2], 0.f}; }
inline void add_velocity(Skeleton& b, const V& v) {
    for (std::size_t i = 1; i < 24; ++i) for (std::size_t k = 0; k < 3; ++k) b.linear_velocity[i][k] += v[k];
}
// 82BE74C8: upper parts retain a tenth of the normal component; lower parts zero it.
inline void remove_normal_velocity(Skeleton& b, const V& normal) {
    for (std::size_t i = 1; i < 24; ++i) {
        const V& c = b.linear_velocity[i];
        const V v{c[0], c[1], c[2], 0.f};
        const V projected = math::scale(normal, math::dot(normal, v));
        const V next = math::madd(projected, i < 15 ? 0.1f : 0.f, math::sub(v, projected));
        b.linear_velocity[i] = {next[0], next[1], next[2], 0.f};
    }
}
// 82BE75B0 then 82BD41B0: average with the requested velocity, limit distance 2.
inline void blend_velocity(Skeleton& b, const V& target) {
    for (std::size_t i = 1; i < 24; ++i) {
        const V& v = b.linear_velocity[i];
        const V average = math::madd(target, 0.5f, {v[0] * 0.5f, v[1] * 0.5f, v[2] * 0.5f, 0.f});
        const V delta = math::sub(average, target);
        const float len = math::length(delta);
        const V next = len <= 2.f ? average : math::madd(delta, 2.f / len, target);
        b.linear_velocity[i] = {next[0], next[1], next[2], 0.f};
    }
}
// 82BE76B0.
inline void limit_velocity(Skeleton& b, float maximum) {
    for (std::size_t i = 1; i < 24; ++i) {
        const V& c = b.linear_velocity[i];
        const V v{c[0], c[1], c[2], 0.f};
        if (math::dot(v, v) > maximum * maximum) {
            const V next = math::scale(v, math::reciprocal(math::length(v)) * maximum);
            b.linear_velocity[i] = {next[0], next[1], next[2], 0.f};
        }
    }
}
// 82D9CD60 / 82D9CE58: per-second drag into the live inertia of all 26 parts.
inline void set_drag(Skeleton& b, float linear, float angular) {
    for (std::size_t i = 0; i < 26; ++i) { b.linear_drag[i] = linear * bits(0x426FFFFFu); b.angular_drag[i] = angular * bits(0x426FFFFFu); }
}
inline void set_wipeout_drag(Skeleton& b, float drag) { set_drag(b, math::clamp(drag, 0.f, 1.f), math::clamp((drag + 1.f) * 0.5f, 0.f, 1.f)); } // 82BE32D0
// 82BE3998: cached record part depths, no world gate.
inline void special_surface(Skeleton& b, float height) {
    static constexpr std::array<float, 23> weights{1.7f, 1.5f, 1.2f, 1.f, 1.f, 1.f, 1.2f, 1.f, 1.f, 1.f, 1.2f, 1.f,
                                                   1.f, 1.f, 0.5f, 0.5f, 0.5f, 0.6f, 0.5f, 0.5f, 0.5f, 0.6f, 1.f};
    for (std::size_t i = 1; i < 24; ++i) {
        const float depth = (height + 0.1f) - b.pose[i][3][1];
        float drag = 0.005f;
        if (depth > 0.f) {
            b.apply_part_displacement(i, {0.f, std::fma(depth, 0.6f, 0.1f) * weights[i - 1], 0.f, 0.f});
            drag = 0.1f;
        }
        b.angular_drag[i] = drag * bits(0x426FFFFFu);
        b.linear_drag[i] = drag * bits(0x426FFFFFu);
    }
}
} // namespace body

// ============================================================ torque.rs
namespace torque {
// 82BEC0E8 with the 4656 fractional masses.
inline V angular_velocity(const Skeleton& b) {
    V result{};
    for (std::size_t part = 1; part < 24; ++part) {
        const V radial = math::sub(b.positions[part], b.centre_of_mass);
        const V velocity = math::sub(b.velocities[part], b.centre_of_mass_velocity);
        const float squared = math::dot(radial, radial);
        if (squared > bits(0x38D1B717u)) {
            const V term = math::scale(math::cross(radial, velocity), math::reciprocal(squared));
            result = math::madd(term, b.fractional[part], result);
        }
    }
    return result;
}
// 82BE3B58: control magnitude and direction into per-part displacement accumulators.
inline void apply(Skeleton& b, const V& physical_com, const V& control) {
    const float magnitude = math::length(control);
    for (std::size_t part = 1; part < 24; ++part) {
        const V radial = math::sub(b.pose[part][3], physical_com);
        if (math::dot(radial, radial) > 0.001f) {
            const V tangent = math::normalize_or(math::cross(control, radial), {});
            b.apply_part_displacement(part, math::scale(tangent, magnitude));
        }
    }
}
} // namespace torque

// ============================================================ weights.rs (Update 82D3BE04..82D3BFE8)
struct WeightSettings {
    float remove_target_time{}, remove_drives_time{};
    float collision_step{}, controlled_step{}; // per-update increments (native 352 / 348)
};
struct WeightOutput {
    float target_weight{}, start{}, end{}, controlled{}, extra{};
};
namespace detail {
inline float fade(float duration, float time) {
    const float divisor = duration == 0.f ? 0.01f : duration;
    return math::clamp((duration - time) / divisor, 0.f, 1.f);
}
} // namespace detail
inline WeightOutput update_weights(State& state, const WeightSettings& settings, bool contact, bool control_applied,
                                   std::uint32_t flags_2472, const std::array<float, 2>& gesture) {
    const float target_weight = detail::fade(settings.remove_target_time, state.time);
    if (state.special_surface || (std::fabs(gesture[0]) < 0.2f && std::fabs(gesture[1]) < 0.2f)) {
        const float step = contact ? settings.collision_step : -settings.collision_step;
        state.collision_weight = math::clamp(state.collision_weight + step, 0.f, 1.f);
    } else {
        state.collision_weight = 0.f;
    }
    const float drive_fade = detail::fade(settings.remove_drives_time, state.time);
    const float drive_fade_squared = drive_fade * drive_fade;
    const bool enabled = (control_applied || (flags_2472 & 0x0008'0000u) != 0u) && !state.special_surface;
    const float step = enabled ? settings.controlled_step : -settings.controlled_step;
    state.controlled_weight = math::clamp(state.controlled_weight + step, 0.f, 1.f);
    const float available = 1.f - state.collision_weight;
    const float start = available * drive_fade_squared;
    return {target_weight, start, state.collision_weight, (available - start) * state.controlled_weight, state.extra_weight * 0.03f};
}

// ============================================================ profiles.rs
// The five authored physics_wipeout_control profiles (free_fall, cannon_ball, judo_kick, swan_dive, torpedo).
struct Profile {
    V roll_axis{}, horizontal_axis{}, align_euler{};
    PointGraph<8> spin_vs_time; // source X64 / Y96
    float direction_follow{}, torque_velocity{}, torque_distance{}, spin_inertia{};
    bool roll_on_ground{};
    float ground_roll_torque{}, sideways_spin{}, forward_spin{};
    bool horizontal_directed{};
    float drift_maximum_speed{}, drift_forward{}, drift_sideways{};
    bool align_with_velocity{}, align_ground_with_velocity{};
    float ground_align_torque{}, tilt_degrees{}, drift_drag{};
    // ==== Realistic Mod ==== HOST (the player's profiles, Krinsher's Hall of Meat tunables): the drift's pull when the stick is pulled
    // BACK (TU3: drift_forward both ways), and no horizontal alignment in the air ("Remove Ragdoll Alignment")
    std::optional<float> host_drift_backward;
    bool host_no_horizontal = false;
};
using Profiles = std::array<Profile, 5>;
// 82D3C3F8.
inline void prepare_profile(State& state, const Profiles& profiles, const std::array<float, 2>& gesture, const std::array<float, 2>& input) {
    const float x = gesture[0], z = gesture[1];
    const std::size_t selected = std::fabs(x) < 0.2f && std::fabs(z) < 0.2f ? 0u
                                 : std::fabs(x) <= std::fabs(z)                ? (z <= 0.f ? 3u : 1u)
                                 : x <= 0.f                                    ? 4u
                                                                               : 2u;
    state.control_time += kDt;
    if (selected != state.profile) {
        state.control_time = 0.f;
        state.profile = selected;
        state.retained_sideways_input = 0.f;
        state.retained_forward_input = 0.f;
    }
    V flat = state.velocity;
    flat[1] = 0.f;
    const V normalized = math::normalize_or(flat, {});
    if (state.direction_initialized) {
        const float follow = profiles[selected].direction_follow;
        state.forward = math::normalize_or(math::madd(normalized, follow, math::scale(state.forward, 1.f - follow)), {});
    } else {
        state.direction_initialized = true;
        state.forward = normalized;
    }
    state.right = math::cross({0.f, 1.f, 0.f, 0.f}, state.forward);
    const V in{input[0], 0.f, input[1], 0.f};
    state.forward_input = math::dot(in, state.forward);
    state.sideways_input = math::dot(in, state.right);
}
// 82D3C928, after the air rotational control; preserves body velocity W.
inline void drift(const State& state, Skeleton& b, const Profile& p) {
    if (state.retained_velocity_active) return;
    const float forward_factor = p.host_drift_backward && state.forward_input < 0.f ? *p.host_drift_backward : p.drift_forward; // (==== Realistic Mod ====)
    const V desired = math::madd(state.right, p.drift_sideways * state.sideways_input, math::scale(state.forward, forward_factor * state.forward_input));
    V change{};
    for (std::size_t i = 0; i < 4; ++i) change[i] = flip_sign(state.velocity[i]) * p.drift_drag;
    change[0] *= 0.02f;
    change[2] *= 0.02f;
    if (math::dot(state.velocity, math::normalize_or(desired, {})) < p.drift_maximum_speed) change = math::add(change, desired);
    change = math::scale(change, kDt);
    for (std::size_t i = 1; i < 24; ++i) for (std::size_t k = 0; k < 3; ++k) b.linear_velocity[i][k] += change[k];
}

// ============================================================ control_air.rs (82D3DD40)
inline bool control_air(State& state, Skeleton& b, const V& physical_com, const std::array<float, 2>& input, bool contact) {
    const V up{0.f, 1.f, 0.f, 0.f};
    const V spine = math::normalize_or(math::sub(b.pose[11][3], b.pose[23][3]), {});
    state.angular_velocity = torque::angular_velocity(b);
    if (contact) return false;
    const V direction = math::normalize_or(state.velocity, {});
    V sideways = math::normalize_or(math::cross(up, spine), {});
    sideways[1] = 0.f;
    sideways = math::normalize_or(sideways, {});
    const V velocity_side = math::cross(up, direction);
    if (math::dot(velocity_side, sideways) < 0.f) sideways = math::scale(sideways, -1.f);
    const V plane_normal = math::normalize_or(velocity_side, {});
    const V projected = math::normalize_or(math::sub(spine, math::scale(plane_normal, math::dot(plane_normal, spine))), {});
    V automatic = math::scale(math::cross(spine, projected), 0.5f);
    const V hips_up = b.pose[23][1];
    if (std::fabs(input[0]) < 0.5f && hips_up[1] < 0.f) {
        const V p = math::normalize_or(math::sub(hips_up, math::scale(plane_normal, math::dot(plane_normal, hips_up))), {});
        automatic = math::madd(math::cross(hips_up, p), 0.5f, automatic);
    }
    const float limit = 8.f * bits(0x3C8EFA35u); // both original limits 820993E8 / EC are 8 degrees
    const V side = math::scale(sideways, limit * input[1]);
    V negative_spine{};
    for (std::size_t i = 0; i < 4; ++i) negative_spine[i] = flip_sign(spine[i]);
    V target = math::add(math::madd(negative_spine, limit * input[0], side), automatic);
    target = math::scale(target, bits(0x426FFFFFu));
    const V delta = math::scale(math::scale(math::sub(target, state.angular_velocity), bits(0x4019999Au)), kDt);
    torque::apply(b, physical_com, math::limit_length(delta, 0.5f));
    return true;
}

// ============================================================ control_ground.rs (82D3D660)
// `ground_axis_464`: ProcessedPhysIn+464 (Ground96 wheel normal), not WipeoutState+464.
inline void control_ground(State& state, Skeleton& b, const V& physical_com, const F& effective, const V& ground_axis_464,
                           const Profile& profile, const F& animation_to_world, const F& animation_hand_3, const F& animation_hand_7) {
    state.angular_velocity = torque::angular_velocity(b);
    const float speed = math::length(state.velocity);
    V rolling_axis{};
    for (std::size_t i = 0; i < 4; ++i) {
        const float x = effective[0][i] * profile.roll_axis[0];
        const float y = std::fma(effective[1][i], profile.roll_axis[1], x);
        rolling_axis[i] = std::fma(effective[2][i], profile.roll_axis[2], y);
    }
    rolling_axis = math::normalize_or(rolling_axis, {});
    const F h0 = compose_affine(animation_to_world, animation_hand_3), h1 = compose_affine(animation_to_world, animation_hand_7);
    const bool hands_close = math::length(math::sub(h0[3], h1[3])) <= 0.6f;
    V alignment{};
    if (profile.align_ground_with_velocity) {
        const V axis = math::normalize_or(math::cross(ground_axis_464, state.velocity), {});
        if (math::dot(rolling_axis, axis) < 0.f) rolling_axis = math::scale(rolling_axis, -1.f);
        const V perpendicular = math::cross(rolling_axis, axis);
        const float sine = math::clamp(math::length(perpendicular), -0.9999f, 0.9999f);
        const float angle = math::wrap_angle(math::asin(sine));
        const float magnitude = math::clamp(angle * 1.2f, 0.f, 1.f);
        if (speed > 2.f) {
            const V a = math::normalize_or(perpendicular, {});
            const V current = math::normalize_or(state.angular_velocity, {});
            alignment = math::scale(math::sub(math::scale(a, magnitude), math::scale(a, math::dot(current, a))), profile.ground_align_torque);
        }
    }
    V rolling{};
    if (hands_close && profile.roll_on_ground && speed > 2.f) {
        const V current = math::normalize_or(state.angular_velocity, {});
        rolling = math::scale(math::sub(math::scale(math::scale(rolling_axis, 1.5f), state.forward_input),
                                        math::scale(rolling_axis, math::dot(current, rolling_axis))),
                              profile.ground_roll_torque);
    }
    torque::apply(b, physical_com, math::add(alignment, rolling));
}

// ============================================================ control_profile_air.rs (82D3CB50)
namespace detail {
inline float retain_input(float input, float previous, float inertia) {
    return std::fabs(input) >= std::fabs(previous) ? input : (1.f - inertia) * input + previous * inertia;
}
inline V horizontal_alignment(const Profile& profile, const F& effective, const V& direction, const V& tilt) {
    const V up{0.f, 1.f, 0.f, 0.f};
    const V local = math::normalize_or(profile.horizontal_axis, {1.f, 0.f, 0.f, 0.f});
    const V world = math::transform(effective, local);
    V target = orientation::rotate(tilt, math::normalize_or(math::cross(direction, up), {}));
    if (!profile.horizontal_directed) target = math::scale(target, math::dot(world, target) > 0.f ? 1.f : -1.f);
    // 82D3D4F0 uses the normalized authored axis here, before world composition.
    const V axis = math::normalize_or(math::cross(local, target), {});
    if (!(math::dot(axis, axis) > 0.9f)) return {};
    const float angle = math::wrap_angle(orientation::projected_angle(world, target, axis));
    const float limit = bits(0x3F490FDBu);
    return math::scale(axis, math::clamp(angle, -limit, limit) * 0.8f);
}
} // namespace detail
inline void control_profile_air(State& state, Skeleton& b, const V& physical_com, const F& effective, const std::array<float, 2>& input,
                                const Profile& profile) {
    const V up{0.f, 1.f, 0.f, 0.f};
    state.angular_velocity = torque::angular_velocity(b);
    const float radians = bits(0x3C8EFA35u);
    const V tilt_input{(input[1] * profile.tilt_degrees) * radians, 0.f, (input[0] * profile.tilt_degrees) * -radians, 0.f};
    state.retained_tilt = math::madd(tilt_input, 0.05f, math::scale(state.retained_tilt, 0.95f));
    const float tilt_length = math::length(state.retained_tilt);
    V tilt_rotation{0.f, 0.f, 0.f, 1.f};
    if (tilt_length > 0.01f) {
        const auto [sine, cosine] = sin_cos(tilt_length * 0.5f);
        tilt_rotation = math::scale(math::scale(state.retained_tilt, math::reciprocal(tilt_length)), sine);
        tilt_rotation[3] = cosine;
    }
    const V desired = math::transform(effective, orientation::alignment_up(profile.align_euler[0], profile.align_euler[1]));
    const V side = math::normalize_or(state.right, {});
    const V projected_velocity = math::sub(state.velocity, math::scale(side, math::dot(state.velocity, side)));
    const V direction = math::dot(state.forward, projected_velocity) <= 0.f ? math::normalize(math::add(desired, {0.f, -100.f, 0.f, 0.f}))
                                                                            : math::normalize_or(projected_velocity, desired);
    const V tilted_direction = orientation::rotate(tilt_rotation, direction);
    const V axis = math::normalize_or(math::cross(tilted_direction, desired), desired);
    const float angle = math::wrap_angle(orientation::signed_angle(tilted_direction, desired, axis));
    const V distance_torque = profile.align_with_velocity ? math::scale(math::scale(axis, angle), profile.torque_distance) : V{};
    const V input_side_axis = orientation::rotate(tilt_rotation, desired);
    const V input_forward_axis = orientation::rotate(tilt_rotation, math::normalize_or(math::cross(direction, up), {}));
    state.retained_sideways_input = detail::retain_input(state.sideways_input, state.retained_sideways_input, profile.spin_inertia);
    state.retained_forward_input = detail::retain_input(state.forward_input, state.retained_forward_input, profile.spin_inertia);
    const float side_spin = profile.sideways_spin * state.retained_sideways_input;
    const float forward_spin = profile.forward_spin * state.retained_forward_input;
    V spin = math::madd(input_forward_axis, forward_spin, math::madd(input_side_axis, side_spin, {}));
    if (math::dot(spin, state.angular_velocity) <= 0.f) state.control_time = 0.f;
    spin = math::scale(spin, profile.spin_vs_time.evaluate(state.control_time));
    const V horizontal = !profile.host_no_horizontal && std::fabs(side_spin) <= 0.1f // (==== Realistic Mod ==== host_no_horizontal)
                             ? detail::horizontal_alignment(profile, effective, direction, tilt_rotation) : V{};
    const V control = math::add(math::madd(math::sub(spin, state.angular_velocity), profile.torque_velocity, distance_torque), horizontal);
    torque::apply(b, physical_com, control);
}

// ============================================================ drives.rs (UpdateRagdoll 82BEB0C8, 82BEB790)
struct RagdollDriveSettings {
    std::array<std::array<float, 5>, 24> bone{}; // SkeletonBody 748 + 36*part: start, normal, controlled, end, extra
    std::array<float, 4> root{};                 // root_drive_{start,,controlled,end}_scalar
    std::array<float, 2> strength{};             // animation/default DriveStrengthLocal, DriveStrengthRootLocal
    float hook_spring{}, hook_strength{}, hook_damping{}; // physics_animation HookSoftDsp / Str / Dmp
};
struct RagdollWeights {
    float start{}, end{}, controlled{};
    float upper_extra{}, lower_extra{}; // Processed2484 bits 5 / 4 select the supplied extra weight
};
struct RagdollBone {
    std::uint32_t mode{};
    std::array<float, 2> strengths{};
};
struct RagdollStrengths {
    std::array<RagdollBone, 24> bones{}; // parts 1..22
    float residual{};                    // retained residual 16, not clamped
};
// The mode / strength part of 82BEB0C8 (the caller then builds both channels' frames from the
// supplied animation-volume buffer and enables each active channel with these).
inline RagdollStrengths ragdoll_strengths(const RagdollDriveSettings& s, const RagdollWeights& w) {
    RagdollStrengths out;
    out.residual = ((1.f - w.start) - w.end) - w.controlled;
    const float residual = out.residual;
    for (std::size_t part = 1; part < 23; ++part) {
        const auto& c = s.bone[part];
        const bool upper = part >= 3 && part <= 10, lower = part >= 15 && part <= 22;
        auto& bone = out.bones[part];
        if ((upper && w.upper_extra > 0.f) || (lower && w.lower_extra > 0.f)) {
            bone.mode = 5;
            const float value = (upper ? w.upper_extra : w.lower_extra) * c[4];
            bone.strengths = {value * s.strength[0], value * s.strength[1]};
        } else {
            bone.mode = 4;
            const float start = c[0], normal = c[1], controlled = c[2], end = c[3];
            // 82BEB424..444: two distinct FMA accumulation orders.
            const float local = std::fma(controlled, w.controlled, std::fma(start, w.start, std::fma(normal, residual, end * w.end)));
            const float root_start = s.root[0] * start, root_normal = s.root[1] * normal, root_controlled = s.root[2] * controlled,
                        root_end = s.root[3] * end;
            const float root = std::fma(root_controlled, w.controlled,
                                        std::fma(root_start, w.start, std::fma(root_end, w.end, root_normal * residual)));
            bone.strengths = {local * s.strength[0], root * s.strength[1]};
        }
    }
    return out;
}
// RetailDriveParams words: spring_or_max_velocity, damping, max_strength, type (1 soft).
using DriveParams = std::array<float, 4>;
inline float unit_weight(float v) {
    const float lower = -v >= 0.f ? 0.f : v;
    return 1.f - lower >= 0.f ? lower : 1.f;
}
// 82BEB790: target 0's linear drive; damping uses the unscaled spring.
inline DriveParams linear_root(const RagdollDriveSettings& s, float weight) {
    weight = unit_weight(weight);
    const float spring = s.hook_spring;
    const float root = spring == 0.f ? 0.f : spring * inverse_length_squared(spring, 2);
    return {spring * weight, root * 2.f - spring * bits(0x3C83126Fu), (s.hook_strength * weight) * bits(0x4560FFFEu), 1.f};
}
// 82D3BE98..BF24: target 0's angular drive.
inline DriveParams angular_root(const RagdollDriveSettings& s, float weight) {
    weight = unit_weight(weight);
    return {s.hook_spring * weight, s.hook_damping, (s.hook_strength * weight) * bits(0x4560FFFEu), 1.f};
}

// ============================================================ response.rs
// 82D3C2B0: only upward collision / prediction normals are accepted.
inline V response_normal(const std::optional<V>& support, const std::optional<V>& prediction) {
    if (support && (*support)[1] > 0.f) return *support;
    if (prediction && (*prediction)[1] > 0.f) return *prediction;
    return {0.f, 1.f, 0.f, 0.f};
}
// response_strength 82D3E5E8.
inline float response_strength(const State& s) {
    const float speed = s.maximum_speed * 0.1f;
    const float count = static_cast<float>(static_cast<std::int32_t>(4u - s.response_count));
    const float remaining = (count + 1.f) * 0.5f;
    const float result = speed - remaining >= 0.f ? speed : remaining;
    return s.slow_time > 1.f || result <= 0.2f || s.special_surface || s.below_surface ? 0.f : result;
}
// 82D3E678.
inline void trigger_response(State& state, Skeleton& b, const V& normal, const std::array<float, 2>& input) {
    state.response_frames = 0;
    state.response_start_speed = math::length(state.velocity);
    float strength = response_strength(state);
    if (state.maximum_speed * 0.1f < 1.f) ++state.response_count;
    else state.response_count = 0;
    state.maximum_speed = 0.f;
    state.extra_weight = 0.f;
    state.response_scalar = 0.f;
    if (strength == 0.f) return;
    state.response_time = 0.f;
    strength = strength - 1.f >= 0.f ? 1.f : strength;
    state.response_scalar = strength;
    state.extra_weight = strength;
    V control{input[0], 0.f, input[1], 0.f};
    const float projection = math::dot(normal, control);
    if (projection < 0.f) control = math::sub(control, math::scale(normal, projection));
    // 82D3E868: raw vmadd A=normal, C=zero, B=control*1.25.
    const V velocity = math::scale(math::madd(normal, 0.f, math::scale(control, 1.25f)), strength);
    body::add_velocity(b, velocity);
}
inline void update_response_counter(State& state, bool contact) {
    state.response_finished = false;
    if (state.response_frames < 0) return;
    ++state.response_frames;
    if (state.response_frames == 3) {
        const float factor = state.response_start_speed < 1.f ? 1.f - state.response_start_speed : state.response_start_speed * 0.2f;
        state.response_change = (math::length(state.velocity) - state.response_start_speed) * (factor + 1.f);
    }
    if (state.response_frames == 8) {
        state.response_frames = -1;
        state.response_finished = true;
        if (!contact) state.response_change = std::fabs(state.response_change) * 2.f;
        state.response_change = math::clamp((state.response_change - 0.1f) * 0.2f, 0.f, 1.f);
    }
}
// 82D3E348 / 82D3E8C0. `set_linear_root(weight)` writes target 0's linear drive (82BEB790).
template <class LinearRoot>
void retained_velocity(State& state, Skeleton& b, LinearRoot&& set_linear_root, bool contact, std::uint32_t flags_2468,
                       const V& com_velocity) {
    const auto release = [&] {
        if (!state.retained_velocity_active) return;
        set_linear_root(0.f);
        body::set_velocity(b, state.retained_velocity);
        state.retained_velocity_active = false;
        state.velocity = {};
    };
    const bool requested = (flags_2468 & 8u) != 0u;
    if (state.retained_velocity_active || requested) {
        if (contact) {
            state.allow_retained_velocity = false;
            release();
        } else if (!requested) {
            release();
        } else if (!state.retained_velocity_active && state.allow_retained_velocity && com_velocity[1] < 2.f) {
            set_linear_root(1.f);
            state.retained_velocity_active = true;
            state.retained_velocity = state.velocity;
        }
    }
    if (state.retained_velocity_active) {
        state.velocity = state.retained_velocity;
        state.time -= kDt;
    }
}

// ============================================================ recovery.rs
struct RecoverySettings {
    float minimum_time{}, minimum_settled{}, maximum_time{}, fade_time{}, over_speed{}, over_minimum_time{};
};
namespace detail {
inline bool should_teleport(State& s, std::uint32_t flags_2472, std::uint32_t flags_2484, float timestep, const RecoverySettings& settings) {
    if (s.ever_impaled) s.impaled_time += kDt;
    if ((flags_2484 & 0x0040'0000u) != 0u) {
        s.ever_impaled = true;
        if (s.impaled_time > 0.5f) return true;
    }
    if (s.prevent_manual) return false;
    if (s.recovery_eligible && s.reset_ever && !s.ignore_reset) return true;
    if (s.teleport_pending) {
        s.time_until_teleport -= timestep;
        return s.time_until_teleport <= 0.f;
    }
    const bool automatic = (flags_2472 & 0x1000'0000u) != 0u
                               ? s.time > 8.f
                               : (s.time > settings.maximum_time && s.response_time > settings.maximum_time) ||
                                     (s.time > settings.minimum_time && s.settled_time > settings.minimum_settled &&
                                      s.response_time > settings.minimum_settled);
    if (automatic) {
        s.teleport_pending = true;
        s.time_until_teleport = settings.fade_time;
    }
    return false;
}
} // namespace detail
// 82D3EAE0 / 82D3E980.
inline void manage_recovery(State& s, std::uint32_t flags_2468, std::uint32_t flags_2472, std::uint32_t flags_2484, float timestep,
                            const RecoverySettings& settings) {
    s.prevent_manual = s.prevent_manual || (flags_2468 & 1u) != 0u;
    s.ignore_reset = s.ignore_reset || (flags_2472 & 0x8000'0000u) != 0u;
    s.reset_ever = s.reset_ever || (flags_2472 & 0x0010'0000u) != 0u;
    s.ever_settled = s.ever_settled || s.over;
    s.recovery_eligible = s.recovery_eligible || s.ever_settled || s.time > 1.6f;
    s.settled_time = s.over ? s.settled_time + kDt : 0.f;
    if (s.teleport_countdown < 0 && detail::should_teleport(s, flags_2472, flags_2484, timestep, settings)) s.teleport_countdown = 2;
    if (s.teleport_countdown == 0) s.request_teleport = true;
    else if (s.teleport_countdown > 0) --s.teleport_countdown;
}
// 82D3ED30.
inline void recovery_post_physics(State& s, const V& hips_velocity, const V& neck_velocity, bool support_contact,
                                  const RecoverySettings& settings) {
    const bool bypass_neck = s.extra_weight_zero_time > 0.5f;
    const float speed = bypass_neck ? settings.over_speed * 2.f : settings.over_speed;
    const bool minimum_time = s.time > settings.over_minimum_time;
    const float hips_squared = math::dot(hips_velocity, hips_velocity), neck_squared = math::dot(neck_velocity, neck_velocity);
    s.over = hips_squared < speed * speed && (neck_squared < speed * speed || bypass_neck) && minimum_time && response_strength(s) == 0.f;
    s.slow = hips_squared < 1.f && minimum_time;
    s.no_support_time = support_contact ? 0.f : s.no_support_time + kDt;
}

// ============================================================ output.rs (Fill 82D3EEE8)
// Optional fields are conditional writes, not instructions to clear the shared output.
struct Output {
    bool over_599{};
    float scalar_544{}, no_support_time_548{};
    bool can_leave_72{}, special_surface_81{}, below_surface_82{};
    float surface_height_32{};
    bool surface_height_valid_83{};
    float collision_time_144{};
    std::uint32_t profile_148{};
    float response_strength_580{}, extra_weight_584{}, time_until_teleport_576{};
    bool teleport_pending_604{}, material_ten_3479{}, material_eleven_3480{}, imminent_surface_twelve_3483{};
    V predicted_position_64{};
    std::optional<V> retained_air_velocity_160;
    std::optional<float> response_change_588;
    bool teleport_countdown_68{}, request_teleport_69{};
    float hips_right_angle_496{}, hips_up_angle_500{};
};
inline Output fill_output(const State& s, const F& hips, const V& normal) {
    const V right = hips[0];
    const V projected = math::sub(normal, math::scale(right, math::dot(normal, right)));
    Output o;
    o.hips_right_angle_496 = orientation::signed_angle(right, normal, {});
    o.hips_up_angle_500 = math::wrap_angle(orientation::signed_angle(projected, hips[1], right) + bits(0x40490FDBu));
    o.over_599 = s.over;
    o.scalar_544 = s.orientation;
    o.no_support_time_548 = s.no_support_time;
    o.can_leave_72 = s.recovery_eligible && !s.prevent_manual && !s.ignore_reset;
    o.special_surface_81 = s.special_surface;
    o.below_surface_82 = s.below_surface;
    o.surface_height_32 = s.surface_height;
    o.surface_height_valid_83 = true;
    o.collision_time_144 = s.predicted_time;
    o.profile_148 = static_cast<std::uint32_t>(s.profile);
    o.response_strength_580 = s.response_scalar;
    o.extra_weight_584 = s.extra_weight;
    o.time_until_teleport_576 = s.time_until_teleport;
    o.teleport_pending_604 = s.teleport_pending;
    o.material_ten_3479 = s.material_ten_response;
    o.material_eleven_3480 = s.material_eleven_response;
    o.imminent_surface_twelve_3483 = s.imminent_surface_twelve;
    o.predicted_position_64 = s.predicted_position;
    if (s.retained_velocity_active) o.retained_air_velocity_160 = s.retained_velocity;
    if (s.response_finished) o.response_change_588 = s.response_change;
    o.teleport_countdown_68 = s.teleport_countdown >= 0;
    o.request_teleport_69 = s.request_teleport;
    return o;
}

// ============================================================ contact_response (82D91708..82D92440)
struct ContactResponseInput {
    V com_velocity_608{};                // Processed608 snapshot, reused by both helpers
    std::optional<V> material10_normal;  // SkeletonCollision 4079 / 1168
    std::optional<V> material11_normal;  // SkeletonCollision 4080 / 1184
    V effective_axis_224{};              // Processed224 (effective animation transform Z)
    std::array<float, 2> wipeout_control_2824_2828{};
};
struct ContactResponseOutput {
    std::uint32_t material10_phase{};
    bool material10_finished_77{}, material11_active_73{};
};
namespace detail {
inline void apply_velocity_delta(Skeleton& b, const V& delta) {
    for (std::size_t i = 1; i < 24; ++i) for (std::size_t k = 0; k < 3; ++k) b.linear_velocity[i][k] += delta[k];
}
// 82E0A4E8.
inline V reject(const V& value, const V& direction) {
    const V normal = math::normalize_or(direction, {});
    return math::sub(value, math::scale(normal, math::dot(value, normal)));
}
// 82C1E170: positive test with the normalized direction, subtraction with the original.
inline V reject_positive(const V& value, const V& direction) {
    const float projection = math::dot(value, math::normalize_or(direction, {}));
    return projection > 0.f ? math::sub(value, math::scale(direction, projection)) : value;
}
} // namespace detail
struct Material10Response { // Reset 91708, Select 917A0, Update 91908
    V previous_velocity{}, normal{0.f, 1.f, 0.f, 0.f}, target_velocity{};
    float time{};
    std::uint32_t phase{};
    bool finished{};
    void reset() { *this = Material10Response{}; }
    void select(bool contact) {
        constexpr float duration = 0.033f; // 8208F5C0
        static_assert(std::bit_cast<std::uint32_t>(duration) == 0x3D072B02u);
        std::uint32_t next = phase;
        if (phase == 0 && contact) next = -math::dot(previous_velocity, normal) > 2.f ? 1u : 4u;
        else if (phase == 1 && time > duration) {
            const V twice_normal = math::scale(normal, 2.f);
            target_velocity = math::scale(math::sub(previous_velocity, math::scale(twice_normal, math::dot(previous_velocity, normal))),
                                          bits(0x3F666666u));
            next = 2;
        } else if (phase == 2 && time > duration) {
            finished = true;
            next = 3;
        } else if (phase == 3 && !contact) next = 0;
        if (next != phase) { phase = next; time = 0.f; }
    }
    void update(Skeleton& b, const V& velocity, const std::optional<V>& contact) {
        if (contact) normal = *contact;
        finished = false;
        select(contact.has_value());
        if (phase == 0) {
            const V difference = math::sub(velocity, previous_velocity);
            previous_velocity = time > bits(0x3C75C28Fu) && math::dot(difference, difference) > 1.f
                                    ? math::madd(velocity, bits(0x3D4CCCCDu), math::scale(previous_velocity, bits(0x3F733333u)))
                                    : velocity;
        } else if (phase == 1) {
            const V rejected = detail::reject_positive(math::scale(velocity, -0.5f), normal);
            detail::apply_velocity_delta(b, math::madd(normal, -1.f, rejected));
        } else if (phase == 2) {
            detail::apply_velocity_delta(b, math::scale(math::sub(target_velocity, velocity), 1.f));
            target_velocity = math::madd({0.f, bits(0xC11CCCCDu), 0.f, 0.f}, kDt, target_velocity);
        }
        time += kDt;
    }
};
struct Material11Response { // Reset 91BF8, Update 91C98, response 91DF8, controls 92160
    V normal{0.f, 1.f, 0.f, 0.f}, previous_velocity{}, velocity{};
    std::int32_t frames_since_contact{100}, active_frames{};
    bool contact_latched{}, active{};
    void reset() { const bool keep = active; *this = Material11Response{}; active = keep; } // byte 73 survives
    void update(Skeleton& b, const ContactResponseInput& in) {
        velocity = in.com_velocity_608;
        if (math::dot(velocity, velocity) > 0.25f && in.material11_normal) {
            frames_since_contact = 0;
            contact_latched = true;
            normal = *in.material11_normal;
            if (!active) previous_velocity = detail::reject(previous_velocity, normal);
        }
        active = contact_latched || frames_since_contact < 3;
        if (active) {
            apply_response(b);
            apply_control(b, in.effective_axis_224, in.wipeout_control_2824_2828);
            ++active_frames;
        } else {
            previous_velocity = velocity;
            active_frames = 0;
        }
        frames_since_contact = frames_since_contact <= 100 ? frames_since_contact + 1 : 100; // 100 -> 101 -> 100
    }
    void apply_response(Skeleton& b) const {
        V retained_delta{};
        if (active_frames < 3) {
            const V difference = detail::reject(math::sub(previous_velocity, velocity), normal);
            if (math::dot(difference, velocity) > 0.f) retained_delta = math::scale(difference, bits(0x3F666666u));
        }
        const V friction = detail::reject(math::scale(velocity, bits(0xBB03126Fu)), normal);
        V slope_delta{};
        if (normal[1] < bits(0x3F7851ECu)) { // 91F9C: skipped at / above normal.y 0.97
            const V across = math::cross({0.f, 1.f, 0.f, 0.f}, normal);
            V direction = math::normalize_or(math::cross(across, normal), {});
            if (direction[1] > 0.f) direction = math::scale(direction, -1.f);
            V horizontal_normal = normal;
            horizontal_normal[1] = 0.f;
            const V candidate = math::scale(direction, math::length(horizontal_normal) * bits(0x3DCCCCCDu));
            if (math::dot(candidate, velocity) > 0.f) slope_delta = candidate;
        }
        detail::apply_velocity_delta(b, math::add(math::add(friction, retained_delta), slope_delta));
    }
    void apply_control(Skeleton& b, const V& effective_axis, const std::array<float, 2>& control) const {
        const V planar_velocity = detail::reject(velocity, normal);
        const V planar_direction = math::normalize_or(planar_velocity, {});
        if (bits(0x3F7FBE77u) > math::dot({0.f, 1.f, 0.f, 0.f}, effective_axis)) {
            const float fraction = math::reciprocal(10.f) * std::fmin(10.f, math::length(planar_velocity));
            const V tangent = detail::reject({control[0], 0.f, control[1], 0.f}, normal);
            const V lateral = detail::reject(tangent, planar_direction);
            detail::apply_velocity_delta(b, math::scale(lateral, fraction * bits(0x3D4CCCCDu)));
        }
    }
};
struct ContactResponse {
    Material10Response material10;
    Material11Response material11;
    void reset() { material10.reset(); material11.reset(); } // Reset 82D3B3A8
    ContactResponseOutput update(Skeleton& b, const ContactResponseInput& in) {
        material10.update(b, in.com_velocity_608, in.material10_normal); // 82D3EC58..5C: selection precedes the update
        material11.update(b, in);
        return {material10.phase, material10.finished, material11.active};
    }
};

// ============================================================ skeleton.rs (UpdateRootTransformsWipeout 82BDFBE8)
struct WipeoutRoots {
    F animation_to_world{}, world_to_animation{};
};
inline WipeoutRoots update_roots(const F& animation_hips, const F& physical_hips, const V& hips_velocity, const V& physical_com,
                                 const V& com_velocity, float state_time) {
    const F inverse_hips = inverse_rigid(animation_hips);
    F predicted_hips = physical_hips;
    for (std::size_t i = 0; i < 4; ++i) predicted_hips[3][i] = std::fma(hips_velocity[i], kDt, physical_hips[3][i]);
    F root = compose_affine(predicted_hips, inverse_hips);
    float weight = state_time + kDt;
    weight = -weight >= 0.f ? 0.f : weight;
    weight = 1.f - weight >= 0.f ? weight : 1.f;
    V desired = physical_com;
    desired[1] += bits(0xBF4CCCCDu);
    for (std::size_t i = 0; i < 4; ++i) {
        const float predicted = std::fma(com_velocity[i], kDt, root[3][i]);
        root[3][i] = std::fma(desired[i], weight, predicted * (1.f - weight));
    }
    return {root, inverse_rigid(root)};
}

// ============================================================ ragdoll/settings.rs limits (normal 82BE58A8, ragdoll 82BE59A8)
// [swing, twist, cos(swing), cos(twist)] with the 0.01 floors; `cosine` is trigonometry.rs cos (82473930).
template <class Cosine>
std::array<float, 4> joint_limits(float swing, float twist, Cosine&& cosine) {
    swing = swing - 0.01f >= 0.f ? swing : 0.01f;
    twist = twist - 0.01f >= 0.f ? twist : 0.01f;
    return {swing, twist, cosine(swing), cosine(twist)};
}

// ============================================================ skeleton_controller.rs (82D911A8)
struct SkeletonController {
    std::uint32_t effective{}, requested{};
    bool has_request{}, override_enabled{}, flag_18{};
    // Returns the selector mode (effective - 1) or nullopt.
    std::optional<std::uint32_t> select_request(std::uint32_t request) {
        if (has_request && requested == request) return std::nullopt;
        std::uint32_t next{};
        if (override_enabled) {
            requested = request;
            has_request = true;
            if (request == 4) next = 1;
            else if (request >= 5 && request <= 7) next = 2;
            else if (request == 8) next = 3;
            else if (request >= 9 && request <= 11) next = request;
            else return std::nullopt;
        } else {
            if (effective >= 1 && effective <= 2) return std::nullopt;
            next = request;
        }
        effective = next;
        const std::uint32_t mode = next - 1u;
        if (mode > 10u) return std::nullopt;
        return mode;
    }
};

} // namespace skate3::viewer::reference::wipeout
