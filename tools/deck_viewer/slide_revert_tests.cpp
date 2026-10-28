// SlideGround 101 / RevertGround 102 port (slide_revert.hpp).
//   skate3_slide_revert_tests                      the Rust unit tests of revert_state.rs and
//                                                  player/slide_state/forces.rs, ported
//   skate3_slide_revert_tests --stock DB.BIG       RevertSettings / SlideStock load the stock db.big
//   skate3_slide_revert_tests --vs-rust TRACE DB   replays the private Rust trace
//       (research/private/slide-revert-ref-stage: RevertState::correction and the Update board
//       order, the revert pumping, angular_correction, sliding_force and the Slide board order,
//       the stock settings through Collections) and requires every output word to be
//       bit-identical; with DB the stock settings line is compared with StockCollections on
//       db.big. NaN results equal any NaN (payload bits are not part of the claim). Skips
//       (exit 0) when the trace is absent.
#include "slide_revert.hpp"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace {
namespace ref = skate3::viewer::reference;
namespace gr = ref::ground;
namespace sr = ref::slide_revert;
using ref::V4;

std::uint32_t wd(float v) { return std::bit_cast<std::uint32_t>(v); }
bool nan_word(std::uint32_t w) { return (w & 0x7F800000u) == 0x7F800000u && (w & 0x007FFFFFu) != 0u; }

// ------------------------------------------------------------------ word reader (ground_riding_tests.cpp layout)
struct Reader {
    const char* p{};
    const char* e{};
    bool bad{};
    std::uint32_t u() {
        while (p < e && *p == ' ') ++p;
        std::uint32_t v = 0;
        int n = 0;
        while (p < e && n < 8) {
            const char c = *p;
            const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (d < 0) break;
            v = (v << 4) | static_cast<std::uint32_t>(d);
            ++p;
            ++n;
        }
        if (n != 8) bad = true;
        return v;
    }
    float f() { return std::bit_cast<float>(u()); }
    bool b() { return u() != 0u; }
    V4 v4() {
        V4 o{};
        for (auto& x : o) x = f();
        return o;
    }
    template <std::size_t N>
    ref::PointGraph<N> graph() {
        ref::PointGraph<N> g;
        for (auto& x : g.x) x = f();
        for (auto& y : g.y) y = f();
        return g;
    }
    bool done() {
        while (p < e && (*p == ' ' || *p == '\r')) ++p;
        return p == e;
    }
};

struct Stat {
    std::string name;
    std::uint64_t cases{}, words{}, mismatches{}, nans{};
};
std::uint64_t g_printed = 0;
struct Check {
    Stat* stat{};
    std::uint64_t case_id{};
    int tick{-1};
    void word(const char* what, long index, std::uint32_t expected, std::uint32_t actual) {
        ++stat->words;
        if (expected == actual) return;
        if (nan_word(expected) && nan_word(actual)) {
            ++stat->nans;
            return;
        }
        ++stat->mismatches;
        if (g_printed++ < 20)
            std::printf("MISMATCH %s case %llu tick %d %s[%ld]: rust %08X cpp %08X\n", stat->name.c_str(), static_cast<unsigned long long>(case_id),
                        tick, what, index, expected, actual);
    }
    void f(const char* what, Reader& r, float actual) { word(what, -1, r.u(), wd(actual)); }
    void b(const char* what, Reader& r, bool actual) { word(what, -1, r.u(), actual ? 1u : 0u); }
    void u(const char* what, Reader& r, std::uint32_t actual) { word(what, -1, r.u(), actual); }
    void v4(const char* what, Reader& r, const V4& actual) {
        for (long i = 0; i < 4; ++i) word(what, i, r.u(), wd(actual[static_cast<std::size_t>(i)]));
    }
    void f8(const char* what, Reader& r, const std::array<float, 8>& actual) {
        for (long i = 0; i < 8; ++i) word(what, i, r.u(), wd(actual[static_cast<std::size_t>(i)]));
    }
    void queued(const char* what, Reader& r, const gr::QueuedForce& q) {
        word(what, -2, r.u(), q.tag);
        word(what, 0, r.u(), wd(q.force_world.x));
        word(what, 1, r.u(), wd(q.force_world.y));
        word(what, 2, r.u(), wd(q.force_world.z));
        word(what, 3, r.u(), wd(q.point_body.x));
        word(what, 4, r.u(), wd(q.point_body.y));
        word(what, 5, r.u(), wd(q.point_body.z));
    }
    template <std::size_t N>
    void graph(const char* what, Reader& r, const ref::PointGraph<N>& g) {
        for (std::size_t i = 0; i < N; ++i) word(what, static_cast<long>(i), r.u(), wd(g.x[i]));
        for (std::size_t i = 0; i < N; ++i) word(what, static_cast<long>(N + i), r.u(), wd(g.y[i]));
    }
};

// ------------------------------------------------------------------ ground readers (mirror the ground harness ser.rs)
gr::manual::Settings read_manual_settings(Reader& r) {
    gr::manual::Settings s;
    s.noise_vs_speed = r.graph<8>();
    s.torque_scale_without_contact = r.f();
    s.torque_bleed_without_contact = r.f();
    s.start_torque_scale = r.f();
    s.procedural_noise_scale = r.f();
    s.procedural_noise_frequency = r.f();
    s.powerslide.proportional = r.f();
    s.powerslide.integral = r.f();
    s.powerslide.derivative = r.f();
    s.manual.proportional = r.f();
    s.manual.integral = r.f();
    s.manual.derivative = r.f();
    s.maximum_tilt_degrees = r.f();
    s.maximum_angle_error = r.f();
    s.derivative_limit = r.f();
    s.brake_tilt_degrees = r.f();
    s.animation_noise_scale = r.f();
    return s;
}
gr::manual::Mode read_mode(Reader& r) {
    gr::manual::Mode m;
    m.correction_angular_speed_threshold = r.f();
    m.corrective_force_enabled = r.b();
    return m;
}
gr::manual::State read_manual_state(Reader& r) {
    gr::manual::State s;
    s.filtered_angle_error = r.f();
    s.target_angle = r.f();
    s.measured_angle = r.f();
    s.angular_correction = r.f();
    s.elapsed = r.f();
    return s;
}
void cmp_manual_state(Check& c, Reader& r, const gr::manual::State& s) {
    c.f("manual.filtered_angle_error", r, s.filtered_angle_error);
    c.f("manual.target_angle", r, s.target_angle);
    c.f("manual.measured_angle", r, s.measured_angle);
    c.f("manual.angular_correction", r, s.angular_correction);
    c.f("manual.elapsed", r, s.elapsed);
}
void cmp_effect(Check& c, Reader& r, const gr::manual::Effect& e) {
    c.v4("effect.angular_displacement", r, e.angular_displacement);
    c.v4("effect.force_world", r, e.force_world);
    c.v4("effect.force_point_body", r, e.force_point_body);
    c.v4("effect.corrective_force_world", r, e.corrective_force_world);
    c.v4("effect.corrective_point_body", r, e.corrective_point_body);
    c.b("effect.correction_active", r, e.correction_active);
    c.b("effect.opposing_motion_without_correction", r, e.opposing_motion_without_correction);
}
gr::manual::Input read_manual_input(Reader& r) {
    gr::manual::Input in;
    in.balance = r.f();
    in.flipped_controls = r.f();
    in.procedural_noise_time = r.f();
    in.absolute_speed = r.f();
    in.animation_noise = r.f();
    in.timestep = r.f();
    in.powersliding = r.b();
    in.braking = r.b();
    in.positive_balance_contact = r.b();
    in.negative_balance_contact = r.b();
    in.reversed_point_selection = r.b();
    in.reference_x = r.v4();
    in.reference_z = r.v4();
    in.deck_z = r.v4();
    in.velocity_frame_z = r.v4();
    in.angular_velocity_world = r.v4();
    in.correction_point_7888 = r.v4();
    in.correction_point_7952 = r.v4();
    return in;
}
gr::AntiFlipSettings read_anti_flip_settings(Reader& r) {
    gr::AntiFlipSettings s;
    s.axis_96_response = r.graph<8>();
    s.axis_64_response = r.graph<8>();
    s.normal_threshold = r.v4();
    return s;
}
gr::AntiFlipInput read_anti_flip_input(Reader& r) {
    gr::AntiFlipInput in;
    in.flags_2468 = r.u();
    in.balance = r.f();
    in.axis_96 = r.v4();
    in.axis_64 = r.v4();
    in.projection_axis_544 = r.v4();
    return in;
}
gr::PumpForceInput read_pump_input(Reader& r) {
    gr::PumpForceInput in;
    in.flags_2476 = r.u();
    in.mode_multiplier = r.f();
    in.pumping_scalar = r.f();
    in.input_scalar_2660 = r.f();
    in.timestep = r.f();
    in.direction_432 = r.v4();
    in.normal_threshold = r.v4();
    return in;
}
gr::GroundForceSettings read_force_settings(Reader& r) {
    gr::GroundForceSettings s;
    s.range_1220 = r.f();
    s.speed_scale_1224 = r.f();
    s.scale_1228 = r.f();
    s.normal_threshold = r.v4();
    return s;
}
gr::GroundForceFrame read_force_frame(Reader& r) {
    gr::GroundForceFrame f;
    f.argument_1_2752 = r.f();
    f.processed_2776 = r.f();
    f.processed_2780 = r.f();
    f.previous_state_scalar_56 = r.f();
    f.ground_scalar_1216 = r.f();
    f.ground_scalar_1232 = r.f();
    f.ground_scalar_1236 = r.f();
    f.ground_scalar_1240 = r.f();
    f.balance_2720 = r.f();
    f.surface_speed_2656 = r.f();
    f.axis_384 = r.v4();
    f.velocity_400 = r.v4();
    f.axis_544 = r.v4();
    return f;
}
ref::SteeringSettings read_steering_settings(Reader& r) {
    ref::SteeringSettings s;
    s.hard_turn_increase = r.f();
    s.damping = r.f();
    s.speed_graph_max_speed = r.f();
    s.push_scalar_increment = r.f();
    s.push_scalar_decrement = r.f();
    s.push_scalar_min = r.f();
    s.manual_scalar = r.f();
    s.general_scalar = r.f();
    s.tight_trucks_scalar = r.f();
    s.speed_graph = r.graph<8>();
    s.input_graph = r.graph<8>();
    s.tilt_blending = r.f();
    return s;
}
ref::SteeringInput read_steering_input(Reader& r) {
    ref::SteeringInput in;
    in.turn = r.f();
    in.hard_turn = r.f();
    in.absolute_body_speed = r.f();
    in.flipped_controls_scalar = r.f();
    in.balance = r.f();
    in.truck_tightness = r.f();
    in.pushing = r.b();
    return in;
}
ref::TruckSteeringState read_truck(Reader& r) {
    ref::TruckSteeringState s;
    s.deck_tilt = r.f();
    s.targets[0] = r.f();
    s.targets[1] = r.f();
    s.activation_time[0] = r.f();
    s.activation_time[1] = r.f();
    return s;
}
void cmp_truck(Check& c, Reader& r, const ref::TruckSteeringState& s) {
    c.f("truck.deck_tilt", r, s.deck_tilt);
    c.f("truck.targets[0]", r, s.targets[0]);
    c.f("truck.targets[1]", r, s.targets[1]);
    c.f("truck.activation_time[0]", r, s.activation_time[0]);
    c.f("truck.activation_time[1]", r, s.activation_time[1]);
}

// ------------------------------------------------------------------ slide / revert readers (this harness)
sr::RevertSettings read_revert_settings(Reader& r) {
    sr::RevertSettings s;
    s.speed = r.graph<8>();
    s.tolerance = r.graph<4>();
    s.gain = r.f();
    s.delay = r.f();
    s.duration = r.f();
    return s;
}
sr::RevertState read_revert_state(Reader& r) {
    sr::RevertState s;
    s.direction = r.f();
    s.travel_sign = r.f();
    s.velocity = r.v4();
    s.elapsed = r.f();
    s.captured = r.b();
    s.active = r.b();
    return s;
}
void cmp_revert_state(Check& c, Reader& r, const sr::RevertState& s) {
    c.f("revert.direction", r, s.direction);
    c.f("revert.travel_sign", r, s.travel_sign);
    c.v4("revert.velocity", r, s.velocity);
    c.f("revert.elapsed", r, s.elapsed);
    c.b("revert.captured", r, s.captured);
    c.b("revert.active", r, s.active);
}
sr::SlideSettings read_slide_settings(Reader& r) {
    sr::SlideSettings s;
    s.input_remap = r.graph<8>();
    s.remap_vs_speed = r.graph<8>();
    s.force_vs_angle = r.graph<8>();
    s.force_vs_speed = r.graph<8>();
    s.softest_wheel_force = r.f();
    s.softest_wheel_spin = r.f();
    s.angular_force = r.f();
    s.force_y_offset = r.f();
    return s;
}
sr::SlideSurface read_surface(Reader& r) {
    sr::SlideSurface s;
    s.speed_to_force = r.graph<8>();
    s.yaw_strength = r.f();
    s.yaw_damping = r.f();
    return s;
}
sr::SlideInput read_slide_input(Reader& r) {
    sr::SlideInput p;
    p.velocity = r.v4();
    p.normal = r.v4();
    p.side = r.v4();
    p.effective_forward = r.v4();
    p.reference_forward = r.v4();
    p.angular_velocity = r.v4();
    p.absolute_speed = r.f();
    p.surface_speed = r.f();
    p.slide = r.f();
    p.elapsed = r.f();
    p.wheel_hardness = r.f();
    return p;
}
ref::PumpingSettings read_pumping_settings(Reader& r) {
    ref::PumpingSettings s;
    s.pump_vs_speed = r.graph<8>();
    s.pump_vs_time = r.graph<8>();
    s.min_crouch_vs_ground_angle = r.graph<8>();
    s.compression_vs_ground_angle = r.graph<8>();
    s.compression_vs_deck_angle = r.graph<8>();
    s.height_change_damping = r.f();
    s.minimum_height_change = r.f();
    s.maximum_height_change = r.f();
    s.ground_compression_scale = r.f();
    s.deck_compression_scale = r.f();
    s.angular_speed_damping = r.f();
    return s;
}
ref::PumpingMode read_pumping_mode(Reader& r) {
    ref::PumpingMode m;
    m.maximum_absorption_per_second = r.f();
    m.maximum_acceleration_per_second = r.f();
    m.absorption_factor = r.f();
    m.acceleration_factor = r.f();
    return m;
}
void cmp_pumping_state(Check& c, Reader& r, const ref::PumpingState& s) {
    c.v4("pump.previous_position", r, s.previous_position);
    c.v4("pump.previous_normal", r, s.previous_normal);
    c.f("pump.smoothed_height_change", r, s.smoothed_height_change);
    c.f("pump.pumping_time", r, s.pumping_time);
    c.f("pump.previous_height", r, s.previous_height);
    c.f("pump.pumping", r, s.pumping);
    c.f("pump.pump_acceleration", r, s.pump_acceleration);
    c.f("pump.angular_speed", r, s.angular_speed);
    c.f("pump.absorption", r, s.absorption);
    c.f("pump.ground_normal_absorption", r, s.ground_normal_absorption);
    c.f("pump.minimum_crouch", r, s.minimum_crouch);
    c.f("pump.deck_angle_absorption", r, s.deck_angle_absorption);
    c.b("pump.record_valid", r, s.record_valid);
    c.u("pump.intentional_pumping", r, s.intentional_pumping);
}
const auto angle_between = [](const V4& a, const V4& b, const V4& axis) { return ref::signed_angle(a, b, axis); }; // 8296EC98

// ------------------------------------------------------------------ trace cases
void case_rc(Reader& r, Check& c) {
    const auto settings = read_revert_settings(r);
    auto state = read_revert_state(r);
    const V4 forward = r.v4(), normal = r.v4(), angular = r.v4();
    const V4 out = state.correction(settings, forward, normal, angular);
    c.v4("correction", r, out);
    cmp_revert_state(c, r, state);
}
void case_rb(Reader& r, Check& c) {
    const auto settings = read_revert_settings(r);
    const auto anti = read_anti_flip_settings(r);
    const auto ms = read_manual_settings(r);
    const auto mode = read_mode(r);
    auto manual = read_manual_state(r);
    sr::RevertState state = read_revert_state(r); // the retained owner before Enter (travel sign survives Enter)
    const float direction = r.f();
    state.enter(direction);
    const std::uint32_t ticks = r.u();
    for (std::uint32_t t = 0; t < ticks && !r.bad; ++t) {
        c.tick = static_cast<int>(t);
        sr::RevertBoardInput in;
        in.velocity_400 = r.v4();
        in.deck_z_96 = r.v4();
        in.normal_464 = r.v4();
        in.angular_720 = r.v4();
        in.anti_flip = read_anti_flip_input(r);
        in.pump = read_pump_input(r);
        in.manual = read_manual_input(r);
        const float dt = r.f();
        const auto out = sr::revert_board(state, settings, anti, ms, mode, manual, in, angle_between);
        c.v4("correction", r, out.correction);
        c.v4("anti_flip", r, out.anti_flip);
        c.f8("pump", r, out.pump);
        cmp_effect(c, r, out.manual);
        cmp_manual_state(c, r, manual);
        state.advance(settings, dt);
        cmp_revert_state(c, r, state);
    }
}
void case_rp(Reader& r, Check& c) {
    const auto s = read_pumping_settings(r);
    const auto mode = read_pumping_mode(r);
    ref::PumpingState state{};
    const std::uint32_t ticks = r.u();
    for (std::uint32_t t = 0; t < ticks && !r.bad; ++t) {
        c.tick = static_cast<int>(t);
        const V4 position = r.v4(), normal = r.v4(), com = r.v4(), deck_z = r.v4(), up = r.v4();
        const float balance = r.f();
        const std::uint32_t intentional = r.u();
        const float timestep = r.f();
        const float deck_angle = sr::revert_pumping_deck_angle(balance, deck_z, up);
        state.update(s, mode, {position, normal, com, deck_angle, static_cast<std::uint8_t>(intentional)}, timestep);
        c.f("deck_angle", r, deck_angle);
        cmp_pumping_state(c, r, state);
    }
}
void case_sa(Reader& r, Check& c) {
    const auto s = read_slide_settings(r);
    const auto surface = read_surface(r);
    const auto p = read_slide_input(r);
    c.v4("angular_correction", r, sr::angular_correction(s, surface, p));
}
void case_sf(Reader& r, Check& c) {
    const auto s = read_slide_settings(r);
    const auto surface = read_surface(r);
    const auto p = read_slide_input(r);
    c.queued("sliding_force", r, sr::sliding_force(s, surface, p));
}
void case_sb(Reader& r, Check& c) {
    sr::SlideStock stock;
    stock.settings = read_slide_settings(r);
    const auto surface = read_surface(r);
    stock.manual_scalar = r.f();
    const auto force = read_force_settings(r);
    const auto ms = read_manual_settings(r);
    const auto mode = read_mode(r);
    auto manual = read_manual_state(r);
    const auto ss = read_steering_settings(r);
    auto trucks = read_truck(r);
    sr::SlideState state;
    state.steering_push = r.f();
    state.damped_turn = r.f();
    const float speed = r.f();
    state.enter(speed);
    c.f("enter.start_speed", r, state.start_speed);
    c.f("enter.steering_push", r, state.steering_push);
    c.f("enter.damped_turn", r, state.damped_turn);
    c.b("enter.flag48", r, state.flag48);
    c.b("enter.wall_riding", r, state.wall_riding);
    const std::uint32_t ticks = r.u();
    for (std::uint32_t t = 0; t < ticks && !r.bad; ++t) {
        c.tick = static_cast<int>(t);
        const std::uint32_t f2468 = r.u(), f2472 = r.u();
        const auto steering = read_steering_input(r);
        sr::SlideBoardInput in;
        in.manual = read_manual_input(r);
        in.slide = read_slide_input(r);
        in.force = read_force_frame(r);
        // The steering prefix of 82D3A900 (the graph skater runs it in the viewer).
        const float tilt = ref::calculate_tilt(ss, steering, &state.steering_push, &state.damped_turn);
        trucks.update(tilt, ss.tilt_blending, f2468, f2472);
        const auto out = sr::slide_board(stock, surface, force, ms, mode, manual, in, angle_between);
        state.wall_riding = false; // the reset contact response
        c.f("tilt", r, tilt);
        cmp_truck(c, r, trucks);
        cmp_effect(c, r, out.manual);
        cmp_manual_state(c, r, manual);
        c.v4("angular", r, out.angular);
        c.v4("manual_scaled", r, out.manual_scaled);
        c.f8("front", r, out.front);
        c.f8("rear", r, out.rear);
        c.queued("sliding", r, out.sliding);
        c.f("steering_push", r, state.steering_push);
        c.f("damped_turn", r, state.damped_turn);
    }
    c.tick = -1;
    state.exit();
    c.f("exit.start_speed", r, state.start_speed);
    c.f("exit.steering_push", r, state.steering_push);
    c.f("exit.damped_turn", r, state.damped_turn);
    c.b("exit.flag48", r, state.flag48);
    c.b("exit.wall_riding", r, state.wall_riding);
}
void case_settings(Reader& r, Check& c, const std::filesystem::path& db) {
    const auto collections = skate3::anim::StockCollections::load(db);
    const auto revert = sr::RevertSettings::load(collections);
    const auto slide = sr::SlideStock::load(collections);
    c.graph("revert.speed", r, revert.speed);
    c.graph("revert.tolerance", r, revert.tolerance);
    c.f("revert.gain", r, revert.gain);
    c.f("revert.delay", r, revert.delay);
    c.f("revert.duration", r, revert.duration);
    const auto& s = slide.settings;
    c.graph("slide.input_remap", r, s.input_remap);
    c.graph("slide.remap_vs_speed", r, s.remap_vs_speed);
    c.graph("slide.force_vs_angle", r, s.force_vs_angle);
    c.graph("slide.force_vs_speed", r, s.force_vs_speed);
    c.f("slide.softest_wheel_force", r, s.softest_wheel_force);
    c.f("slide.softest_wheel_spin", r, s.softest_wheel_spin);
    c.f("slide.angular_force", r, s.angular_force);
    c.f("slide.force_y_offset", r, s.force_y_offset);
    for (std::size_t i = 0; i < 5; ++i) {
        c.graph("surface.speed_to_force", r, slide.surfaces[i].speed_to_force);
        c.f("surface.yaw_strength", r, slide.surfaces[i].yaw_strength);
        c.f("surface.yaw_damping", r, slide.surfaces[i].yaw_damping);
        for (std::size_t k = 0; k < 3; ++k) c.u("surface.material", r, slide.materials[i][k]);
    }
    c.f("manual_scalar", r, slide.manual_scalar);
}

int vs_rust(const std::filesystem::path& trace, const std::filesystem::path& db) {
    if (!std::filesystem::exists(trace)) {
        std::printf("slide_revert_vs_rust: trace %s absent; skipped\n", trace.string().c_str());
        return 0;
    }
    std::ifstream in(trace, std::ios::binary);
    std::map<std::string, Stat> stats;
    std::string line;
    std::uint64_t parse_errors = 0;
    bool settings_seen = false;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        const auto space = line.find(' ');
        if (space == std::string::npos) continue;
        const std::string tag = line.substr(0, space);
        const std::uint64_t case_id = std::strtoull(line.c_str() + space + 1, nullptr, 10);
        const auto words = line.find(' ', space + 1); // after the case number
        Reader r{line.data() + (words == std::string::npos ? line.size() : words), line.data() + line.size()};
        auto& stat = stats[tag];
        stat.name = tag;
        ++stat.cases;
        Check c{&stat, case_id};
        const std::string base = !tag.empty() && tag.back() == 'N' ? tag.substr(0, tag.size() - 1) : tag;
        if (base == "S") {
            if (db.empty() || !std::filesystem::exists(db)) {
                std::printf("slide_revert_vs_rust: db.big absent; stock settings line not compared\n");
                --stat.cases;
                continue;
            }
            case_settings(r, c, db);
            settings_seen = true;
        } else if (base == "RC") case_rc(r, c);
        else if (base == "RB") case_rb(r, c);
        else if (base == "RP") case_rp(r, c);
        else if (base == "SA") case_sa(r, c);
        else if (base == "SF") case_sf(r, c);
        else if (base == "SB") case_sb(r, c);
        else {
            std::printf("unknown tag %s\n", tag.c_str());
            ++parse_errors;
            continue;
        }
        if (r.bad || !r.done()) {
            ++parse_errors;
            if (parse_errors < 10) std::printf("PARSE %s case %llu: %s\n", tag.c_str(), static_cast<unsigned long long>(case_id), r.bad ? "short line" : "trailing words");
        }
    }
    std::uint64_t words = 0, mismatches = 0, cases = 0;
    for (const auto& [tag, s] : stats) {
        std::printf("%-4s %8llu cases %11llu words %llu mismatches (%llu NaN pairs)\n", tag.c_str(), static_cast<unsigned long long>(s.cases),
                    static_cast<unsigned long long>(s.words), static_cast<unsigned long long>(s.mismatches), static_cast<unsigned long long>(s.nans));
        words += s.words;
        mismatches += s.mismatches;
        cases += s.cases;
    }
    std::printf("slide_revert_vs_rust: %llu cases, %llu words, %llu mismatches, %llu parse errors%s\n", static_cast<unsigned long long>(cases),
                static_cast<unsigned long long>(words), static_cast<unsigned long long>(mismatches), static_cast<unsigned long long>(parse_errors),
                settings_seen ? "" : " (stock settings not compared)");
    return mismatches == 0 && parse_errors == 0 ? 0 : 1;
}

// ------------------------------------------------------------------ the Rust unit tests, ported
int g_failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", what);
    }
}
bool near(float a, float b, float tolerance) { return std::fabs(a - b) < tolerance; }
void unit_tests() {
    // revert_state.rs tests::state
    const auto make = [](float direction) {
        sr::RevertSettings s;
        s.speed.x = {0.0f, 0.1f, 0.2f, 0.3f, 1.0f, 2.0f, 3.0f, 7.0f};
        s.speed.y.fill(5.0f);
        s.tolerance.x = {0.0f, 0.2f, 0.6f, 1.0f};
        s.tolerance.y.fill(8.0f);
        s.gain = 0.06f;
        s.delay = 0.0f;
        s.duration = 1.0f;
        sr::RevertState r;
        r.direction = direction;
        r.travel_sign = -1.0f;
        r.velocity = {0.0f, 0.0f, 6.0f, 0.0f};
        r.elapsed = 0.0f;
        r.captured = true;
        r.active = true;
        return std::pair{s, r};
    };
    // revert_steers_both_directions_and_does_not_brake_faster_matching_spin
    for (const float direction : {-1.0f, 1.0f}) {
        auto [s, r] = make(direction);
        const V4 correction = r.correction(s, {0.f, 0.f, 1.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {});
        expect(near(correction[1], 0.3f * direction, 0.00001f), "revert steers in its direction");
        expect(r.active, "revert stays active");
        const V4 none = r.correction(s, {0.f, 0.f, 1.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {0.f, 6.0f * direction, 0.f, 0.f});
        expect(none == V4{}, "revert does not brake a faster matching spin");
    }
    // revert_completes_when_board_faces_captured_reverse_heading
    {
        auto [s, r] = make(1.0f);
        (void)r.correction(s, {0.f, 0.f, -1.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {});
        expect(!r.active, "revert completes facing the captured reverse heading");
        r.velocity = {};
        expect(r.correction(s, {0.f, 0.f, 1.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {}) == V4{}, "zero captured velocity gives no correction");
    }
    // forces.rs tests
    const auto curve = [](float value) {
        ref::PointGraph<8> g;
        g.x = {0.f, 1.f, 2.f, 3.f, 4.f, 5.f, 6.f, 7.f};
        g.y.fill(value);
        return g;
    };
    sr::SlideSettings s;
    s.input_remap = curve(0.f);
    s.remap_vs_speed = curve(0.f);
    s.force_vs_angle = curve(0.f);
    s.force_vs_speed = curve(0.f);
    s.softest_wheel_force = 0.25f;
    s.softest_wheel_spin = 1.0f;
    s.angular_force = 0.1f;
    s.force_y_offset = -0.12f;
    sr::SlideInput p;
    p.velocity = {4.f, 0.f, 3.f, 0.f};
    p.normal = {0.f, 1.f, 0.f, 0.f};
    p.side = {1.f, 0.f, 0.f, 0.f};
    p.effective_forward = {0.f, 0.f, 1.f, 0.f};
    p.reference_forward = {0.f, 0.f, 1.f, 0.f};
    p.angular_velocity = {};
    p.absolute_speed = 5.f;
    p.surface_speed = 5.f;
    p.slide = 0.f;
    p.elapsed = 0.f;
    p.wheel_hardness = 0.5f;
    // negative_slide_force_bypasses_wheel_softness_and_reverses_application_height
    {
        sr::SlideSurface surface{curve(2.f), 0.f, 0.f};
        const auto positive = sr::sliding_force(s, surface, p);
        expect(near(positive.force_world.x, 3.2f, 0.00001f) && near(positive.force_world.z, 2.4f, 0.00001f), "positive sliding force");
        expect(positive.point_body.y == -0.12f, "positive sliding force height");
        surface.speed_to_force = curve(-2.f);
        const auto negative = sr::sliding_force(s, surface, p);
        expect(near(negative.force_world.x, -5.12f, 0.00001f) && near(negative.force_world.z, -3.84f, 0.00001f), "negative sliding force");
        expect(negative.point_body.y == 0.12f, "negative sliding force height");
    }
    // slide_yaw_past_ninety_degrees_uses_signed_ground_axis
    {
        auto q = p;
        q.velocity = {0.f, 0.f, 4.f, 0.f};
        q.angular_velocity = {9.f, -2.f, 5.f, 0.f};
        q.slide = 0.75f;
        const sr::SlideSurface surface{curve(0.f), 2.f, 0.3f};
        const V4 positive = sr::angular_correction(s, surface, q);
        expect(near(positive[1], 0.14f, 0.00001f) && positive[0] == 0.f && positive[2] == 0.f, "slide yaw past 90 degrees (+)");
        q.slide = -0.75f;
        const V4 negative = sr::angular_correction(s, surface, q);
        expect(near(negative[1], -0.26f, 0.00001f), "slide yaw past 90 degrees (-)");
    }
    // SlideState enter / exit and the foot-force factor branches (update.rs 82D3AEC0..AF10).
    {
        sr::SlideState st;
        st.steering_push = 0.3f;
        st.damped_turn = 0.4f;
        st.wall_riding = true;
        st.enter(3.5f);
        expect(st.start_speed == 3.5f && st.steering_push == 1.f && st.damped_turn == 0.f && !st.wall_riding, "SlideState enter");
        expect(sr::slide_front_factor(0.5f) == 0.f && sr::slide_front_factor(0.f) == 1.f && sr::slide_front_factor(-0.5f) == 2.f, "front factor");
        expect(sr::slide_rear_factor(0.5f) == 2.f && sr::slide_rear_factor(0.f) == 1.f && sr::slide_rear_factor(-0.5f) == 0.f, "rear factor");
    }
    std::printf("slide_revert_rust_tests: %d failures\n", g_failures);
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc >= 3 && std::strcmp(argv[1], "--stock") == 0) {
            const std::filesystem::path db = argv[2];
            if (!std::filesystem::exists(db)) {
                std::printf("slide_revert_stock_settings: %s absent; skipped\n", db.string().c_str());
                return 0;
            }
            const auto collections = skate3::anim::StockCollections::load(db);
            const auto revert = sr::RevertSettings::load(collections);
            const auto slide = sr::SlideStock::load(collections);
            std::printf("slide_revert_stock_settings: revert gain %g delay %g duration %g speed(0..%g) tolerance(%g..%g deg); slide AngularForceScalar %g "
                        "PowerSlideForceYOffset %g PowerSlideScalar %g smooth yaw %g / %g\n",
                        revert.gain, revert.delay, revert.duration, revert.speed.x[7], revert.tolerance.y[0], revert.tolerance.y[3],
                        slide.settings.angular_force, slide.settings.force_y_offset, slide.manual_scalar, slide.surfaces[0].yaw_strength,
                        slide.surfaces[0].yaw_damping);
            return 0;
        }
        if (argc >= 3 && std::strcmp(argv[1], "--vs-rust") == 0) return vs_rust(argv[2], argc >= 4 ? argv[3] : "");
        unit_tests();
        return g_failures == 0 ? 0 : 1;
    } catch (const std::exception& e) {
        std::printf("slide_revert_tests: %s\n", e.what());
        return 1;
    }
}
