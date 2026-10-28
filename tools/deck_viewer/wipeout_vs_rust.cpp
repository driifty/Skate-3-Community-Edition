// wipeout_vs_rust: replays the private Rust reference trace
// (research/private/wipeout-ref-stage: the read-only skate-core player/wipeout
// request checks, grind post check, player/wipeout_state functions, the ragdoll
// drives, the contact responses, SkeletonCollision feedback / pose errors, the
// contact spy and BoardGround, plus the stock settings through the skate-game
// loaders) through tools/deck_viewer/wipeout.hpp, skeleton_feedback.hpp and
// wipeout_owner.hpp, requiring every output word to be bit-identical. Skips
// (exit 0) when the trace is absent; the settings section needs db.big and the
// skater profile (skipped without them).
#include "wipeout_owner.hpp"
#include "skate3/skater_profile.hpp"
#include "skate3/skater_drives.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {
namespace rf = skate3::viewer::reference;
namespace wo = rf::wipeout;
namespace fb = rf::feedback;
namespace wpo = skate3::viewer::wipeout_owner;
using Words = std::vector<std::uint32_t>;
using wo::V;
using F = rf::Frame;

struct Reader {
    const Words& w;
    std::size_t i = 0;
    std::uint32_t u() {
        if (i >= w.size()) throw std::runtime_error("trace line too short");
        return w[i++];
    }
    std::int32_t s() { return static_cast<std::int32_t>(u()); }
    float f() { return std::bit_cast<float>(u()); }
    bool b() { return u() != 0u; }
    V v() { return {f(), f(), f(), f()}; }
    V v3() { return {f(), f(), f(), 0.f}; }
    F t() { return {v(), v(), v(), v()}; }
    rf::PointGraph<8> g() {
        rf::PointGraph<8> out;
        for (auto& x : out.x) x = f();
        for (auto& y : out.y) y = f();
        return out;
    }
};
struct Writer {
    Words w;
    void u(std::uint32_t x) { w.push_back(x); }
    void s(std::int32_t x) { w.push_back(static_cast<std::uint32_t>(x)); }
    void f(float x) { w.push_back(std::bit_cast<std::uint32_t>(x)); }
    void b(bool x) { w.push_back(x ? 1u : 0u); }
    void v(const V& x) { for (const float y : x) f(y); }
    void v3(const V& x) { f(x[0]); f(x[1]); f(x[2]); }
    void t(const F& x) { for (const auto& c : x) v(c); }
    void g(const rf::PointGraph<8>& x) { for (float y : x.x) f(y); for (float y : x.y) f(y); }
};

struct Totals {
    std::size_t lines = 0, words = 0, mismatched_words = 0, mismatched_lines = 0;
    std::string first;
};
void compare(Totals& totals, const std::string& tag, std::size_t line, const Words& expected, const Words& actual) {
    ++totals.lines;
    totals.words += expected.size();
    std::size_t bad = expected.size() == actual.size() ? 0 : 1;
    std::size_t first = expected.size();
    for (std::size_t i = 0; i < std::min(expected.size(), actual.size()); ++i)
        if (expected[i] != actual[i]) {
            ++bad;
            if (first == expected.size()) first = i;
        }
    if (bad) {
        totals.mismatched_words += bad;
        ++totals.mismatched_lines;
        if (totals.first.empty()) {
            char text[220];
            std::snprintf(text, sizeof text, "%s line %zu word %zu: expected %08X, got %08X (sizes %zu / %zu)", tag.c_str(), line, first,
                          first < expected.size() ? expected[first] : 0u, first < actual.size() ? actual[first] : 0u, expected.size(),
                          actual.size());
            totals.first = text;
        }
    }
}

// ---------------------------------------------------------------- shared readers / writers
wo::Settings read_settings(Reader& r) {
    wo::Settings s;
    auto& g = s.ground;
    for (float* p : {&g.vehicle_scalar, &g.vehicle_contact, &g.skitch_contact, &g.skitch_scalar, &g.skitch_arms_scalar, &g.skater_scalar,
                     &g.max_squash, &g.max_squash_coffin, &g.max_displacement, &g.max_contact, &g.max_arm_contact, &g.max_deck_error,
                     &g.opposing_contact, &g.y_acceleration, &g.light_dmo_scalar, &g.player_scalar, &g.ai_scalar, &g.skitch_acc_scalar,
                     &g.balance_total, &g.balance_min_speed, &g.balance_base})
        *p = r.f();
    auto& a = s.air;
    for (float* p : {&a.xz_trick, &a.y_trick, &a.xz_acceleration, &a.y_acceleration, &a.max_squash, &a.max_displacement, &a.max_contact,
                     &a.max_arm_contact, &a.body_flip_scalar, &a.body_flip_acc_scalar, &a.light_dmo_scalar})
        *p = r.f();
    a.ignore_danger_frames = r.s();
    a.max_landing_speed = r.f();
    a.max_stairs_speed = r.f();
    a.max_grind_speed = r.f();
    a.max_landing_angle = r.g();
    s.lean_contact_y = r.f();
    return s;
}
void write_settings(Writer& w, const wo::Settings& s) {
    const auto& g = s.ground;
    for (float v : {g.vehicle_scalar, g.vehicle_contact, g.skitch_contact, g.skitch_scalar, g.skitch_arms_scalar, g.skater_scalar, g.max_squash,
                    g.max_squash_coffin, g.max_displacement, g.max_contact, g.max_arm_contact, g.max_deck_error, g.opposing_contact,
                    g.y_acceleration, g.light_dmo_scalar, g.player_scalar, g.ai_scalar, g.skitch_acc_scalar, g.balance_total,
                    g.balance_min_speed, g.balance_base})
        w.f(v);
    const auto& a = s.air;
    for (float v : {a.xz_trick, a.y_trick, a.xz_acceleration, a.y_acceleration, a.max_squash, a.max_displacement, a.max_contact,
                    a.max_arm_contact, a.body_flip_scalar, a.body_flip_acc_scalar, a.light_dmo_scalar})
        w.f(v);
    w.s(a.ignore_danger_frames);
    w.f(a.max_landing_speed);
    w.f(a.max_stairs_speed);
    w.f(a.max_grind_speed);
    w.g(a.max_landing_angle);
    w.f(s.lean_contact_y);
}
wo::Frame read_frame(Reader& r) {
    wo::Frame f;
    f.flags_2468 = r.u(); f.flags_2472 = r.u(); f.flags_2476 = r.u(); f.flags_2480 = r.u(); f.flags_2484 = r.u(); f.category = r.u();
    f.timestep = r.f(); f.time_on_ground = r.f(); f.speed = r.f();
    f.animation_up = r.v(); f.landing_angle = r.f(); f.deck_velocity = r.v(); f.com_velocity = r.v(); f.jump_fix_frames = r.s();
    f.deck = r.t(); f.input_board = r.t(); f.world_to_animation = r.t(); f.closing_velocity = r.v(); f.board_material_flags = r.u();
    f.board_contact = r.b(); f.wheel_contact = r.b(); f.board_contact_normal = r.v(); f.opposing_contact = r.f();
    for (auto& x : f.regions_force) x = r.f();
    f.maximum_skater_force = r.f(); f.vehicle_force = r.f(); f.group_8 = r.b(); f.conflicting = r.b(); f.compliant = r.b();
    f.highest_normal = r.v(); f.pose_error = r.v(); f.maximum_pose_error = r.f(); f.flip_active = r.b(); f.flip_requested_speed = r.f();
    f.system_up_y = r.f(); f.grind_selected = r.b(); f.grind_normal_valid = r.b(); f.grind_normal = r.v();
    return f;
}
wo::Requests read_requests(Reader& r) {
    wo::Requests q;
    for (auto& b : q.reasons) b = r.b();
    for (auto& v : q.values) v = r.f();
    q.count = r.u(); q.cooldown = r.f(); q.contact_frames = r.s(); q.balance = r.f(); q.mode = r.u();
    return q;
}
void write_requests(Writer& w, const wo::Requests& q) {
    for (bool b : q.reasons) w.b(b);
    for (float v : q.values) w.f(v);
    w.u(q.count); w.f(q.cooldown); w.s(q.contact_frames); w.f(q.balance); w.u(q.mode);
}
struct Body {
    wo::Skeleton s;
    std::array<std::uint32_t, 26> cool{};
};
Body read_body(Reader& r) {
    Body b;
    for (std::size_t i = 0; i < 26; ++i) {
        b.s.linear_velocity[i] = r.v3();
        b.s.force_acceleration[i] = r.v3();
        b.cool[i] = r.u();
        b.s.inverse_mass[i] = r.f(); b.s.linear_drag[i] = r.f(); b.s.angular_drag[i] = r.f();
    }
    for (auto& t : b.s.pose) t = r.t();
    for (auto& p : b.s.positions) p = r.v();
    for (auto& v : b.s.velocities) v = r.v();
    b.s.centre_of_mass = r.v();
    b.s.centre_of_mass_velocity = r.v();
    for (auto& f : b.s.fractional) f = r.f();
    return b;
}
void write_body(Writer& w, const Body& b) {
    for (std::size_t i = 0; i < 26; ++i) {
        w.v3(b.s.linear_velocity[i]);
        w.v3(b.s.force_acceleration[i]);
        w.u(b.s.cool_down_cleared[i] ? 0u : b.cool[i]);
        w.f(b.s.inverse_mass[i]); w.f(b.s.linear_drag[i]); w.f(b.s.angular_drag[i]);
    }
}
wo::State read_state(Reader& r) {
    wo::State s;
    for (float* p : {&s.time, &s.settled_time, &s.time_until_teleport, &s.impaled_time, &s.no_support_time, &s.response_time,
                     &s.extra_weight_zero_time, &s.slow_time, &s.surface_height})
        *p = r.f();
    for (V* p : {&s.board_offset, &s.forward, &s.right, &s.angular_velocity, &s.retained_tilt, &s.velocity, &s.retained_velocity,
                 &s.predicted_position})
        *p = r.v();
    for (bool* p : {&s.over, &s.slow, &s.material_eleven_response, &s.air_collision_mode, &s.request_teleport, &s.move_board,
                    &s.special_surface, &s.below_surface, &s.retained_velocity_active})
        *p = r.b();
    for (float* p : {&s.sideways_input, &s.forward_input, &s.orientation, &s.collision_weight, &s.controlled_weight, &s.control_time,
                     &s.retained_sideways_input, &s.retained_forward_input, &s.response_scalar, &s.extra_weight, &s.maximum_speed,
                     &s.response_start_speed, &s.response_change})
        *p = r.f();
    s.board_move_frames = r.u(); s.response_count = r.u(); s.response_frames = r.s(); s.airborne_frames = r.s(); s.teleport_countdown = r.s();
    for (bool* p : {&s.prevent_manual, &s.ignore_reset, &s.reset_ever, &s.ever_settled, &s.recovery_eligible, &s.teleport_pending,
                    &s.ever_impaled, &s.direction_initialized, &s.material_ten_response, &s.imminent_surface_twelve,
                    &s.allow_retained_velocity, &s.response_finished, &s.surface_query})
        *p = r.b();
    s.profile = r.u();
    s.predicted_time = r.f();
    return s;
}
void write_state(Writer& w, const wo::State& s) {
    for (float v : {s.time, s.settled_time, s.time_until_teleport, s.impaled_time, s.no_support_time, s.response_time,
                    s.extra_weight_zero_time, s.slow_time, s.surface_height})
        w.f(v);
    for (const V& v : {s.board_offset, s.forward, s.right, s.angular_velocity, s.retained_tilt, s.velocity, s.retained_velocity,
                       s.predicted_position})
        w.v(v);
    for (bool b : {s.over, s.slow, s.material_eleven_response, s.air_collision_mode, s.request_teleport, s.move_board, s.special_surface,
                   s.below_surface, s.retained_velocity_active})
        w.b(b);
    for (float v : {s.sideways_input, s.forward_input, s.orientation, s.collision_weight, s.controlled_weight, s.control_time,
                    s.retained_sideways_input, s.retained_forward_input, s.response_scalar, s.extra_weight, s.maximum_speed,
                    s.response_start_speed, s.response_change})
        w.f(v);
    w.u(s.board_move_frames); w.u(s.response_count); w.s(s.response_frames); w.s(s.airborne_frames); w.s(s.teleport_countdown);
    for (bool b : {s.prevent_manual, s.ignore_reset, s.reset_ever, s.ever_settled, s.recovery_eligible, s.teleport_pending, s.ever_impaled,
                   s.direction_initialized, s.material_ten_response, s.imminent_surface_twelve, s.allow_retained_velocity,
                   s.response_finished, s.surface_query})
        w.b(b);
    w.u(static_cast<std::uint32_t>(s.profile));
    w.f(s.predicted_time);
}
wo::Profile read_profile(Reader& r) {
    wo::Profile p;
    p.roll_axis = r.v(); p.horizontal_axis = r.v(); p.align_euler = r.v(); p.spin_vs_time = r.g();
    p.direction_follow = r.f(); p.torque_velocity = r.f(); p.torque_distance = r.f(); p.spin_inertia = r.f();
    p.roll_on_ground = r.b(); p.ground_roll_torque = r.f(); p.sideways_spin = r.f(); p.forward_spin = r.f(); p.horizontal_directed = r.b();
    p.drift_maximum_speed = r.f(); p.drift_forward = r.f(); p.drift_sideways = r.f();
    p.align_with_velocity = r.b(); p.align_ground_with_velocity = r.b();
    p.ground_align_torque = r.f(); p.tilt_degrees = r.f(); p.drift_drag = r.f();
    return p;
}
void write_profile(Writer& w, const wo::Profile& p) {
    w.v(p.roll_axis); w.v(p.horizontal_axis); w.v(p.align_euler); w.g(p.spin_vs_time);
    for (float v : {p.direction_follow, p.torque_velocity, p.torque_distance, p.spin_inertia}) w.f(v);
    w.b(p.roll_on_ground); w.f(p.ground_roll_torque); w.f(p.sideways_spin); w.f(p.forward_spin); w.b(p.horizontal_directed);
    for (float v : {p.drift_maximum_speed, p.drift_forward, p.drift_sideways}) w.f(v);
    w.b(p.align_with_velocity); w.b(p.align_ground_with_velocity);
    for (float v : {p.ground_align_torque, p.tilt_degrees, p.drift_drag}) w.f(v);
}
wo::RagdollDriveSettings read_drive_settings(Reader& r) {
    wo::RagdollDriveSettings s;
    for (auto& b : s.bone) for (auto& v : b) v = r.f();
    for (auto& v : s.root) v = r.f();
    for (auto& v : s.strength) v = r.f();
    s.hook_spring = r.f(); s.hook_strength = r.f(); s.hook_damping = r.f();
    return s;
}
void write_params(Writer& w, const wo::DriveParams& p) { w.f(p[0]); w.f(p[1]); w.f(p[2]); w.u(static_cast<std::uint32_t>(p[3])); }

// ---------------------------------------------------------------- sections
Words replay_rq(const Words& in) {
    Reader r{in};
    Writer w;
    const std::uint32_t op = r.u();
    const auto settings = read_settings(r);
    wo::Mode mode;
    mode.check_squash = r.b(); mode.check_bad_landing = r.b(); mode.ground_xz = r.f(); mode.bad_landing_scale = r.f();
    const auto frame = read_frame(r);
    auto state = read_requests(r);
    const float scale = r.f();
    const bool use_com = r.b();
    wo::GrindPostSettings gp;
    gp.max_arm_contact_164 = r.f(); gp.max_body_contact_168 = r.f(); gp.xz_acceleration_204 = r.f(); gp.max_displacement_208 = r.f();
    gp.max_angular_deck_error_212 = r.f();
    wo::RequestInput ri;
    ri.flags_2468 = r.u(); ri.flags_2476 = r.u(); ri.flags_2480 = r.u(); ri.flags_2484 = r.u(); ri.animation_up_y = r.f(); ri.category = r.u();
    switch (op) {
    case 0: wo::check_ground(state, settings, mode, frame); break;
    case 1: wo::check_ground_animation(state, settings, mode, frame, scale); break;
    case 2: wo::check_air(state, settings, mode, frame, use_com); break;
    case 3: wo::check_air_collision(state, settings, mode, frame); break;
    case 4: wo::check_plant(state, settings, frame); break;
    default: wo::grind_post_check(state, gp, frame); break;
    }
    write_requests(w, state);
    w.b(wo::requests_runout(state, ri));
    w.b(wo::requests_wipeout(state, ri));
    if (r.i != in.size()) throw std::runtime_error("RQ input not fully consumed");
    return w.w;
}
// Expected words of a WS line are everything after its inputs: record where the inputs end.
Words replay_ws(const Words& in, std::size_t& inputs_end) {
    Reader r{in};
    Writer w;
    const std::uint32_t op = r.u();
    Body b = read_body(r);
    auto s = read_state(r);
    auto& k = b.s;
    switch (op) {
    case 0: { const V v = r.v(); inputs_end = r.i; wo::body::set_velocity(k, v); break; }
    case 1: { const V v = r.v(); inputs_end = r.i; wo::body::add_velocity(k, v); break; }
    case 2: { const V n = r.v(); inputs_end = r.i; wo::body::remove_normal_velocity(k, n); break; }
    case 3: { const V v = r.v(); inputs_end = r.i; wo::body::blend_velocity(k, v); break; }
    case 4: { const float m = r.f(); inputs_end = r.i; wo::body::limit_velocity(k, m); break; }
    case 5: { const float d = r.f(); inputs_end = r.i; wo::body::set_wipeout_drag(k, d); break; }
    case 6: { const float h = r.f(); inputs_end = r.i; wo::body::special_surface(k, h); break; }
    case 7: { inputs_end = r.i; w.v(wo::torque::angular_velocity(k)); break; }
    case 8: { const V com = r.v(), c = r.v(); inputs_end = r.i; wo::torque::apply(k, com, c); break; }
    case 9: {
        wo::WeightSettings st;
        st.remove_target_time = r.f(); st.remove_drives_time = r.f(); st.collision_step = r.f(); st.controlled_step = r.f();
        const bool contact = r.b(), applied = r.b();
        const std::uint32_t flags = r.u();
        const std::array<float, 2> g{r.f(), r.f()};
        inputs_end = r.i;
        const auto o = wo::update_weights(s, st, contact, applied, flags, g);
        for (float v : {o.target_weight, o.start, o.end, o.controlled, o.extra}) w.f(v);
        break;
    }
    case 10: {
        wo::Profiles ps{};
        for (auto& p : ps) p = read_profile(r);
        const std::array<float, 2> g{r.f(), r.f()}, i{r.f(), r.f()};
        inputs_end = r.i;
        wo::prepare_profile(s, ps, g, i);
        break;
    }
    case 11: { const auto p = read_profile(r); inputs_end = r.i; wo::drift(s, k, p); break; }
    case 12: {
        const V com = r.v();
        const std::array<float, 2> i{r.f(), r.f()};
        const bool c = r.b();
        inputs_end = r.i;
        w.b(wo::control_air(s, k, com, i, c));
        break;
    }
    case 13: {
        const V com = r.v();
        const F eff = r.t();
        const auto p = read_profile(r);
        const F a2w = r.t(), h3 = r.t(), h7 = r.t();
        const V axis = r.v();
        inputs_end = r.i;
        wo::control_ground(s, k, com, eff, axis, p, a2w, h3, h7);
        break;
    }
    case 14: {
        const V com = r.v();
        const F eff = r.t();
        const std::array<float, 2> i{r.f(), r.f()};
        const auto p = read_profile(r);
        inputs_end = r.i;
        wo::control_profile_air(s, k, com, eff, i, p);
        break;
    }
    case 15: {
        const V n = r.v();
        const std::array<float, 2> i{r.f(), r.f()};
        inputs_end = r.i;
        wo::trigger_response(s, k, n, i);
        break;
    }
    case 16: { const bool c = r.b(); inputs_end = r.i; wo::update_response_counter(s, c); break; }
    case 17: {
        const auto ds = read_drive_settings(r);
        const bool c = r.b();
        const std::uint32_t flags = r.u();
        const V cv = r.v();
        inputs_end = r.i;
        wo::DriveParams params{7.f, 8.f, 9.f, 2.f};
        wo::retained_velocity(s, k, [&](float weight) { params = wo::linear_root(ds, weight); }, c, flags, cv);
        write_params(w, params);
        break;
    }
    case 18: {
        wo::RecoverySettings st;
        st.minimum_time = r.f(); st.minimum_settled = r.f(); st.maximum_time = r.f(); st.fade_time = r.f(); st.over_speed = r.f();
        st.over_minimum_time = r.f();
        const std::uint32_t f0 = r.u(), f1 = r.u(), f2 = r.u();
        inputs_end = r.i;
        wo::manage_recovery(s, f0, f1, f2, wo::kDt, st);
        break;
    }
    case 19: {
        wo::RecoverySettings st;
        st.minimum_time = r.f(); st.minimum_settled = r.f(); st.maximum_time = r.f(); st.fade_time = r.f(); st.over_speed = r.f();
        st.over_minimum_time = r.f();
        const V h = r.v(), n = r.v();
        const bool c = r.b();
        inputs_end = r.i;
        wo::recovery_post_physics(s, h, n, c, st);
        break;
    }
    case 20: { inputs_end = r.i; w.f(wo::response_strength(s)); break; }
    case 21: {
        const F hips = r.t();
        const V n = r.v();
        inputs_end = r.i;
        const auto o = wo::fill_output(s, hips, n);
        w.b(o.over_599); w.f(o.scalar_544); w.f(o.no_support_time_548); w.b(o.can_leave_72); w.b(o.special_surface_81);
        w.b(o.below_surface_82); w.f(o.surface_height_32); w.b(o.surface_height_valid_83); w.f(o.collision_time_144);
        w.u(o.profile_148); w.f(o.response_strength_580); w.f(o.extra_weight_584); w.f(o.time_until_teleport_576);
        w.b(o.teleport_pending_604); w.b(o.material_ten_3479); w.b(o.material_eleven_3480); w.b(o.imminent_surface_twelve_3483);
        w.v(o.predicted_position_64); w.b(o.retained_air_velocity_160.has_value()); w.v(o.retained_air_velocity_160.value_or(V{}));
        w.b(o.response_change_588.has_value()); w.f(o.response_change_588.value_or(0.f)); w.b(o.teleport_countdown_68);
        w.b(o.request_teleport_69); w.f(o.hips_right_angle_496); w.f(o.hips_up_angle_500);
        break;
    }
    case 22: {
        const F ah = r.t(), ph = r.t();
        const V hv = r.v(), com = r.v(), cv = r.v();
        const float t = r.f();
        inputs_end = r.i;
        const auto roots = wo::update_roots(ah, ph, hv, com, cv, t);
        w.t(roots.animation_to_world);
        w.t(roots.world_to_animation);
        break;
    }
    case 23: {
        const V n = r.v();
        const bool s1 = r.b(), p1 = r.b();
        const V pn = r.v();
        inputs_end = r.i;
        w.v(wo::response_normal(s1 ? std::optional<V>(n) : std::nullopt, p1 ? std::optional<V>(pn) : std::nullopt));
        break;
    }
    case 24: {
        const V a = r.v(), bv = r.v(), ax = r.v();
        const float lm = r.f(), ang = r.f(), x = r.f(), y = r.f();
        const V q = r.v();
        const float rv = r.f();
        const V fallback = r.v(), tiny = r.v();
        inputs_end = r.i;
        w.v(wo::math::limit_length(a, lm)); w.f(wo::math::wrap_angle(ang)); w.v(wo::math::normalize_or(tiny, fallback));
        w.f(wo::math::reciprocal(rv)); w.v(wo::orientation::alignment_up(x, y)); w.v(wo::orientation::rotate(q, a));
        w.f(wo::orientation::signed_angle(a, bv, ax)); w.f(wo::orientation::projected_angle(a, bv, ax));
        w.f(wo::math::clamp(rv, -1.f, 1.f)); w.v(wo::math::cross(a, bv));
        break;
    }
    default: { // 25: the trace sets the count and maximum speed after the state input
        s.response_count = r.u();
        s.maximum_speed = r.f();
        inputs_end = r.i;
        w.f(wo::response_strength(s));
        break;
    }
    }
    write_body(w, b);
    write_state(w, s);
    return w.w;
}

skate3::research::SkaterDriveSettings bone_drive_settings(Reader& r) {
    skate3::research::SkaterDriveSettings s;
    const auto word = [&] { return r.u(); };
    for (auto& channel : s.animation) for (auto& v : channel) v = word();
    for (auto& v : s.soft) v = word();
    for (auto& v : s.transition) v = word();
    s.transition_calls = word();
    s.enabled = true;
    s.strength = {0x3f800000u, 0x3f800000u};
    return s;
}
Words replay_dr(const Words& in, Words& expected) {
    Reader r{in};
    Writer w;
    Writer e; // the Rust outputs, picked out of the line
    // The Rust reference's host arithmetic (exact rsqrt / reciprocal seeds), as the other skater
    // drive differentials use; the viewer runs the native candidate.
    const auto ops = skate3::research::rust_policy_skater_spawn_candidate();
    const auto bone_settings = bone_drive_settings(r);
    const auto settings = read_drive_settings(r);
    static constexpr std::array<int, 24> parents{-1, 2, 11, 4, 5, 6, 11, 8, 9, 10, 11, 12, 13, 14, 23, 16, 17, 18, 23, 20, 21, 22, 23, -1};
    std::array<skate3::research::SkaterBoneDriveDynamics, 24> dynamics{};
    for (std::size_t part = 1; part < 23; ++part) { // Init 82BED180: LOCAL mode 2, LOCAL_ROOT mode 0
        auto& d = dynamics[part];
        d.mode = 2;
        skate3::research::enable_skater_bone_drive(d, 0, 0x3f800000u, bone_settings, ops, skate3::research::DriveInterpolationPolicy::rust_reference);
        d.mode = 0;
        skate3::research::enable_skater_bone_drive(d, 1, 0x3f800000u, bone_settings, ops, skate3::research::DriveInterpolationPolicy::rust_reference);
    }
    const std::uint32_t updates = r.u();
    for (std::uint32_t u = 0; u < updates; ++u) {
        std::array<F, 24> pose{};
        for (auto& t : pose) t = r.t();
        wo::RagdollWeights weights;
        weights.start = r.f(); weights.end = r.f(); weights.controlled = r.f(); weights.upper_extra = r.f(); weights.lower_extra = r.f();
        const auto strengths = wo::ragdoll_strengths(settings, weights);
        w.f(strengths.residual);
        e.u(r.u());
        std::array<skate3::research::PoseWords, 24> words{}, inverses{};
        for (std::size_t part = 0; part < 24; ++part) words[part] = wpo::words_of(pose[part]);
        for (std::size_t part = 1; part < 24; ++part) inverses[part] = wpo::words_of(rf::foot_ik::inverse_affine(pose[part]));
        for (std::size_t part = 1; part < 23; ++part) {
            auto& d = dynamics[part];
            d.mode = strengths.bones[part].mode;
            for (std::size_t c = 0; c < 2; ++c) d.strengths[c] = std::bit_cast<std::uint32_t>(strengths.bones[part].strengths[c]);
            std::array<skate3::research::SkaterDriveFrames, 2> frames{};
            for (unsigned channel = 0; channel < 2; ++channel) {
                const std::size_t parent = channel == 0 ? static_cast<std::size_t>(parents[part]) : 23u;
                frames[channel] = skate3::research::skater_bone_drive_frames(words[part], inverses[part], inverses[parent], ops);
                skate3::research::enable_skater_bone_drive(d, channel, d.strengths[channel], bone_settings, ops,
                                                           skate3::research::DriveInterpolationPolicy::rust_reference);
            }
            w.u(d.mode); w.u(d.strengths[0]); w.u(d.strengths[1]);
            for (std::size_t k = 0; k < 3; ++k) e.u(r.u());
            for (unsigned channel = 0; channel < 2; ++channel) {
                for (std::size_t k = 0; k < 8; ++k) w.u(d.channels[channel][k]);
                for (std::size_t k = 0; k < 7; ++k) w.u(frames[channel][k]);
                for (std::size_t k = 8; k < 15; ++k) w.u(frames[channel][k]);
                for (std::size_t k = 0; k < 22; ++k) e.u(r.u());
            }
        }
    }
    const float wl = r.f(), wa = r.f();
    write_params(w, wo::linear_root(settings, wl));
    write_params(w, wo::angular_root(settings, wa));
    for (std::size_t k = 0; k < 8; ++k) e.u(r.u());
    if (r.i != in.size()) throw std::runtime_error("DR line not fully consumed");
    expected = e.w;
    return w.w;
}

Words replay_cr(const Words& in, Words& expected) {
    Reader r{in};
    Writer w, e;
    wo::ContactResponse cr;
    const std::uint32_t steps = r.u();
    for (std::uint32_t step = 0; step < steps; ++step) {
        Body b = read_body(r);
        wo::ContactResponseInput input;
        input.com_velocity_608 = r.v();
        const bool m10 = r.b();
        const V n10 = r.v();
        const bool m11 = r.b();
        const V n11 = r.v();
        if (m10) input.material10_normal = n10;
        if (m11) input.material11_normal = n11;
        input.effective_axis_224 = r.v();
        input.wipeout_control_2824_2828 = {r.f(), r.f()};
        const auto o = cr.update(b.s, input);
        w.u(o.material10_phase); w.b(o.material10_finished_77); w.b(o.material11_active_73);
        write_body(w, b);
        const std::size_t count = 3 + 26 * 10;
        for (std::size_t k = 0; k < count; ++k) e.u(r.u());
    }
    if (r.i != in.size()) throw std::runtime_error("CR line not fully consumed");
    expected = e.w;
    return w.w;
}

void write_feedback(Writer& w, const fb::CollisionFeedback& f) {
    for (float v : f.contact_age) w.f(v);
    for (float v : f.priority) w.f(v);
    for (bool v : f.compliant) w.b(v);
    for (bool v : f.current) w.b(v);
    for (const auto& b : f.bones) {
        for (const V& v : {b.normal, b.specific_normal, b.tangent, b.specific_tangent, b.point}) w.v(v);
        w.f(b.force); w.f(b.specific_force); w.u(b.tag); w.u(b.specific_tag);
        for (bool g : b.groups) w.b(g);
    }
    for (const auto& r : f.regions) {
        w.f(r.force); w.f(r.weighted_force); w.f(r.tangent_speed); w.u(r.material_flags); w.v(r.normal);
        w.u(r.part ? static_cast<std::uint32_t>(*r.part) : 0xFFFFFFFFu);
    }
    w.u(static_cast<std::uint32_t>(f.planes.size()));
    for (const auto& p : f.planes) { w.v(p.normal); w.u(static_cast<std::uint32_t>(p.part)); }
    for (const auto& s : f.specific) { w.v(s.world_point); w.b(s.current); w.b(s.recent); }
    w.v(f.highest_normal); w.v(f.foot_normal); w.v(f.material_normals[0]); w.v(f.material_normals[1]);
    w.f(f.timer); w.f(f.drive_weight); w.f(f.maximum_priority);
    for (float v : f.wipeout_times) w.f(v);
    w.f(f.maximum_skater_force); w.s(f.other_skater); w.f(f.maximum_group_8_force); w.f(f.maximum_group_11_force); w.f(f.material_12_height);
    const auto& x = f.flags;
    for (bool b : {x.material_6, x.noncompliant, x.compliant, x.recovering, x.group_8, x.nonboard, x.ragdoll, x.conflicting, x.impaled,
                   x.has_impulse, x.foot_board, x.material_10, x.material_11, x.material_12, x.any})
        w.b(b);
}
Words replay_fb(const Words& in, Words& expected) {
    Reader r{in};
    Writer w, e;
    fb::FeedbackSettings settings;
    for (auto& c : settings.body.compliant) c = r.b();
    for (auto& p : settings.body.priority) p = r.f();
    settings.body.effect_time = r.f();
    settings.response.force_scale = r.f(); settings.response.velocity_scale = r.f(); settings.response.divisor = r.f();
    settings.response.region_scale = r.f(); settings.small_object_mass = r.f(); settings.ground_plane_max_distance = r.f();
    settings.ground_plane_max_angle = r.f(); settings.skater_scalar = r.f(); settings.ai_scalar = r.f();
    settings.groin_offset = r.v(); settings.face_offset = r.v(); settings.groin_radius = r.f(); settings.face_radius = r.f();
    fb::CollisionFeedback feedback(settings);
    if (r.b()) feedback.set_up_normal();
    const std::uint32_t steps = r.u();
    for (std::uint32_t step = 0; step < steps; ++step) {
        std::array<F, 26> pose{}, frames{};
        std::array<V, 26> velocities{};
        std::array<float, 24> weights{};
        for (auto& t : pose) t = r.t();
        for (auto& v : velocities) v = r.v();
        for (auto& t : frames) t = r.t();
        for (auto& x : weights) x = r.f();
        fb::CollisionInput ci;
        ci.dt = wo::kDt;
        ci.plane_point = r.v(); ci.plane_normal = r.v(); ci.reference_velocity = r.v(); ci.com_velocity = r.v();
        ci.ragdoll = r.b(); ci.disable_ground_filter = r.b(); ci.ai_collision_scalar = r.b(); ci.offboard = r.b();
        ci.entering_offboard = r.b(); ci.category_600 = r.b(); ci.request_partial_ragdoll = r.b();
        ci.pose = &pose; ci.velocities = &velocities; ci.part_weights = &weights; ci.body_frames = &frames;
        const std::uint32_t count = r.u();
        std::vector<fb::ContactReport> reports(count);
        for (auto& p : reports) {
            p.part = r.u(); p.normal = r.v(); p.point = r.v(); p.tag = r.u(); p.other_group = r.u();
            const bool entity = r.b();
            const std::int32_t value = r.s();
            if (entity) p.other_entity = value;
            for (auto* c : {&p.body_a, &p.body_b}) { c->state_flags = r.u(); c->inverse_mass = r.f(); c->linear_velocity = r.v(); }
            p.side_a = r.b(); p.solved_vector = r.v();
        }
        feedback.update(ci, reports);
        const auto response = feedback.fill_response(velocities, weights);
        const std::size_t before = w.w.size();
        write_feedback(w, feedback);
        for (float v : response) w.f(v);
        const std::size_t feedback_words = w.w.size() - before;
        for (std::size_t k = 0; k < feedback_words; ++k) e.u(r.u());
        fb::PoseErrors errors;
        for (auto& t : errors.targets) t = r.v();
        const F a2w = r.t();
        std::array<F, 24> drive{};
        for (auto& t : drive) t = r.t();
        errors.update(pose, a2w, drive);
        const std::size_t before_errors = w.w.size();
        for (const auto& p : errors.parts) w.v(p);
        for (const auto& p : errors.extra) w.v(p);
        for (std::size_t k = 0; k < w.w.size() - before_errors; ++k) e.u(r.u());
        const V support = r.v();
        const auto n = errors.normal_response(feedback, support);
        const auto pr = errors.partial_response();
        w.v(n.impulse); w.f(n.maximum_error);
        w.v(pr.impulse); w.v(pr.extra[0]); w.v(pr.extra[1]); w.f(pr.maximum_error);
        for (std::size_t k = 0; k < 4 + 1 + 4 + 8 + 1; ++k) e.u(r.u());
        if (r.b()) feedback.reset();
    }
    if (r.i != in.size()) throw std::runtime_error("FB line not fully consumed");
    expected = e.w;
    return w.w;
}

Words replay_sp(const Words& in, Words& expected) {
    Reader r{in};
    Writer w, e;
    const std::uint32_t count = r.u();
    std::vector<std::array<std::uint32_t, 64>> rows(count);
    std::vector<std::uint32_t> storage;
    for (auto& row : rows) for (auto& x : row) { x = r.u(); storage.push_back(x); }
    std::array<V, 12> centers{};
    for (auto& c : centers) c = r.v();
    const float frequency = r.f();
    const auto spies = fb::spy_contact_jacobians(rows, frequency, [&](std::uint32_t id) { return centers[id]; });
    // The native spy compacts in place over the row storage (word 27 of each record keeps the old word).
    for (std::size_t k = 0; k < spies.size(); ++k) {
        const auto& s = spies[k];
        auto* out = storage.data() + 28 * k;
        for (std::size_t i = 0; i < 4; ++i) {
            out[i] = std::bit_cast<std::uint32_t>(s.normal[i]);
            out[4 + i] = std::bit_cast<std::uint32_t>(s.tangent0[i]);
            out[8 + i] = std::bit_cast<std::uint32_t>(s.tangent1[i]);
            out[12 + i] = std::bit_cast<std::uint32_t>(s.position[i]);
            out[16 + i] = std::bit_cast<std::uint32_t>(s.normal_force[i]);
            out[20 + i] = std::bit_cast<std::uint32_t>(s.friction_force[i]);
        }
        out[24] = s.body_a; out[25] = s.body_b; out[26] = s.tag;
    }
    w.u(static_cast<std::uint32_t>(spies.size()));
    for (std::size_t k = 0; k < spies.size() * 28; ++k) w.u(storage[k]);
    const std::uint32_t expected_count = r.u();
    e.u(expected_count);
    for (std::size_t k = 0; k < expected_count * 28u; ++k) e.u(r.u());
    if (r.i != in.size()) throw std::runtime_error("SP line not fully consumed");
    expected = e.w;
    return w.w;
}

Words replay_bg(const Words& in, Words& expected) {
    Reader r{in};
    Writer w, e;
    fb::BoardGround g;
    const std::uint32_t steps = r.u();
    for (std::uint32_t step = 0; step < steps; ++step) {
        std::array<V, 7> velocities{};
        for (auto& v : velocities) v = r.v3();
        g.sample_velocities(velocities);
        fb::WheelLineState lines;
        for (std::size_t i = 0; i < 4; ++i) { lines.normals[i] = r.v3(); lines.distances[i] = r.f(); lines.physics_surfaces[i] = r.u(); }
        const std::uint32_t n = r.u();
        std::vector<fb::BoardContactReport> reports(n);
        for (auto& p : reports) {
            p.part = r.u(); p.normal = r.v3(); p.position = r.v3(); p.relative_linear_velocity = r.v3();
            p.other_surface = static_cast<std::uint16_t>(r.u());
        }
        const V up = r.v();
        const float angle = r.f();
        const bool wiping = r.b();
        g.update(reports, lines, up, angle, wiping);
        const std::size_t before = w.w.size();
        for (const auto& p : g.parts) { w.b(p.in_contact); w.v3(p.normal); w.v3(p.point); w.v3(p.relative_velocity); }
        w.v3(g.closing_velocity); w.f(g.maximum_closing_speed); w.f(g.opposing_contact); w.f(g.surface_twelve_height); w.u(g.collision_flags);
        w.v3(g.overall_normal); w.v3(g.wheel_normal);
        for (bool v : g.valid_wheel_normals) w.b(v);
        w.u(g.part_contact_count); w.u(g.wheel_contact_count);
        for (float v : g.wheel_angular_drag) w.f(v);
        for (auto v : g.part_audio_surfaces) w.u(v);
        for (std::size_t k = 0; k < w.w.size() - before; ++k) e.u(r.u());
    }
    if (r.i != in.size()) throw std::runtime_error("BG line not fully consumed");
    expected = e.w;
    return w.w;
}

// The settings section in the trace order (wipeout_owner.hpp StockSettings).
Words settings_words(const wpo::StockSettings& s) {
    Writer w;
    write_settings(w, s.requests);
    for (const auto& m : s.modes) { w.b(m.check_squash); w.b(m.check_bad_landing); w.f(m.ground_xz); w.f(m.bad_landing_scale); }
    const auto& g = s.grind_post;
    for (float v : {g.max_arm_contact_164, g.max_body_contact_168, g.xz_acceleration_204, g.max_displacement_208, g.max_angular_deck_error_212})
        w.f(v);
    const auto& r = s.recovery;
    for (float v : {r.minimum_time, r.minimum_settled, r.maximum_time, r.fade_time, r.over_speed, r.over_minimum_time,
                    s.weights.remove_target_time, s.weights.remove_drives_time, s.weights.collision_step, s.weights.controlled_step,
                    s.board_restitution, s.board_friction, s.deck_angular_drag, s.push_force})
        w.f(v);
    for (const auto& m : s.standard_materials) { w.f(m.static_friction); w.f(m.dynamic_friction); w.f(m.restitution); }
    for (const auto& p : s.profiles) write_profile(w, p);
    for (std::size_t part = 1; part < 24; ++part) for (float v : s.drives.bone[part]) w.f(v);
    for (float v : s.drives.root) w.f(v);
    for (float v : s.drives.strength) w.f(v);
    w.f(s.drives.hook_spring); w.f(s.drives.hook_strength); w.f(s.drives.hook_damping);
    for (std::size_t j = 0; j < 22; ++j) {
        for (float v : s.normal_limits[j]) w.f(v);
        for (float v : s.ragdoll_limits[j]) w.f(v);
    }
    w.b(s.inverse_mass); w.b(s.inverse_inertia); w.f(s.ragdoll_drag[0]); w.f(s.ragdoll_drag[1]);
    for (const auto& m : s.ragdoll_materials) { w.f(m.static_friction); w.f(m.dynamic_friction); w.f(m.restitution); }
    const auto& b = s.feedback.body;
    w.b(b.enabled); w.f(b.normal_material.static_friction); w.f(b.normal_material.dynamic_friction); w.f(b.normal_material.restitution);
    for (bool c : b.compliant) w.b(c);
    for (float p : b.priority) w.f(p);
    w.f(b.effect_time);
    const auto& f = s.feedback;
    for (float v : {f.response.force_scale, f.response.velocity_scale, f.response.divisor, f.response.region_scale, f.small_object_mass,
                    f.ground_plane_max_distance, f.ground_plane_max_angle, f.skater_scalar, f.ai_scalar})
        w.f(v);
    w.v(f.groin_offset); w.v(f.face_offset); w.f(f.groin_radius); w.f(f.face_radius);
    w.f(s.maximum_ground_angle_degrees); w.f(s.air_falling_min_up_y_260); w.f(s.air_falling_max_angle_264);
    return w.w;
}
} // namespace

int wipeout_vs_rust(const std::filesystem::path& trace, const std::filesystem::path& db, const std::filesystem::path& profile) {
    std::ifstream in(trace);
    if (!in) {
        std::printf("SKIP: %s absent\n", trace.string().c_str());
        return 0;
    }
    std::optional<wpo::StockSettings> stock;
    if (std::filesystem::exists(db) && std::filesystem::exists(profile)) {
        const auto data = skate3::anim::StockCollections::load(db);
        const auto skater = skate3::research::SkaterProfile::read(profile);
        wpo::BoneInputs bones;
        for (std::size_t i = 0; i < 24; ++i) {
            bones.names[i] = skater.bones[i].name;
            bones.limit_words[i] = {skater.bones[i].words[21], skater.bones[i].words[20]};
        }
        stock = wpo::StockSettings::load(data, bones);
    } else {
        std::printf("settings section skipped (db.big or the skater profile absent)\n");
    }
    std::map<std::string, Totals> totals;
    std::string line;
    std::size_t number = 0;
    while (std::getline(in, line)) {
        ++number;
        if (line.empty() || line[0] == '#') continue;
        std::istringstream row(line);
        std::string tag;
        row >> tag;
        Words words;
        std::string hex;
        while (row >> hex) words.push_back(static_cast<std::uint32_t>(std::stoul(hex, nullptr, 16)));
        try {
            if (tag == "S") {
                if (stock) compare(totals["settings"], tag, number, words, settings_words(*stock));
            } else if (tag == "RQ") {
                const auto actual = replay_rq(Words(words.begin(), words.end() - 34 - 34 - 5 - 2));
                compare(totals["requests"], tag, number, Words(words.end() - static_cast<std::ptrdiff_t>(actual.size()), words.end()), actual);
            } else if (tag == "WS") {
                std::size_t end = 0;
                const auto actual = replay_ws(words, end);
                const Words expected(words.begin() + static_cast<std::ptrdiff_t>(end), words.end());
                compare(totals["wipeout_state op " + std::to_string(words[0])], tag, number, expected, actual);
            } else {
                Words expected;
                Words actual;
                if (tag == "DR") actual = replay_dr(words, expected);
                else if (tag == "CR") actual = replay_cr(words, expected);
                else if (tag == "FB") actual = replay_fb(words, expected);
                else if (tag == "SP") actual = replay_sp(words, expected);
                else if (tag == "BG") actual = replay_bg(words, expected);
                else throw std::runtime_error("unknown trace tag " + tag);
                compare(totals[tag], tag, number, expected, actual);
            }
        } catch (const std::exception& error) {
            std::fprintf(stderr, "line %zu (%s): %s\n", number, tag.c_str(), error.what());
            return 1;
        }
    }
    std::size_t all_lines = 0, all_words = 0, bad = 0;
    for (const auto& [name, t] : totals) {
        std::printf("%-26s %7zu lines %10zu words %6zu mismatched words\n", name.c_str(), t.lines, t.words, t.mismatched_words);
        if (!t.first.empty()) std::printf("  first: %s\n", t.first.c_str());
        all_lines += t.lines;
        all_words += t.words;
        bad += t.mismatched_words;
    }
    std::printf("wipeout_vs_rust: %zu lines, %zu words, %zu mismatches\n", all_lines, all_words, bad);
    return bad == 0 ? 0 : 1;
}
