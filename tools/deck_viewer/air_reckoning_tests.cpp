// air_reckoning_vs_rust: replays the private Rust reference trace
// (research/private/air-reckoning-ref-stage, built from the read-only skate-core
// air reckoning, BodySpin, BodyFlip, ground orientation and frames) through
// tools/deck_viewer/air_reckoning.hpp and requires every output word to be
// bit-identical. Settings are loaded here from db.big (StockCollections) and
// must equal, word for word, the ones the Rust harness loaded from the converted
// stock vault. Skips (exit 0) when the trace or db.big is absent.
// Usage: skate3_air_reckoning_tests TRACE.txt DB.BIG
#include "air_reckoning.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {
namespace ref = skate3::viewer::reference;
using ref::V4;
using Words = std::vector<std::uint32_t>;

std::uint32_t w(float v) { return std::bit_cast<std::uint32_t>(v); }
float f(std::uint32_t v) { return std::bit_cast<float>(v); }
void push(Words& out, const V4& v, std::size_t lanes = 4) { for (std::size_t i = 0; i < lanes; ++i) out.push_back(w(v[i])); }
void push(Words& out, const ref::Frame& m) { for (const auto& c : m) push(out, c); }
Words graph_words(const ref::PointGraph<8>& g) {
    Words out;
    for (float x : g.x) out.push_back(w(x));
    for (float y : g.y) out.push_back(w(y));
    return out;
}

struct World {
    ref::AirReckoningSettings air;
    ref::AirPhaseSettings phase;
    ref::GroundOrientationSettings ground;
    ref::PointGraph<8> tilt_rotation, tilt_slope;
};
struct Sim {
    ref::GroundOrientation orientation;
    ref::ReckoningFrames frames;
    ref::BodySpinState spin;
    ref::AirState air;
    explicit Sim(const World& world) : orientation(world.ground) {}
};

std::map<std::string, Words> settings_words(const World& world) {
    std::map<std::string, Words> s;
    const auto& a = world.air;
    push(s["air.ground_normal_smoothing"], a.ground_normal_smoothing);
    s["air.max_up_angle_delta"] = graph_words(a.max_up_angle_delta);
    s["air.tilt_vs_rotation"] = graph_words(a.tilt_vs_rotation);
    s["air.tilt_vs_slope"] = graph_words(a.tilt_vs_slope);
    s["bodyspin.scalars"] = {w(a.body_spin.derivative_floor), w(a.body_spin.acceleration_limit)};
    for (std::size_t i = 0; i < 7; ++i) s["bodyspin.curve" + std::to_string(i)] = graph_words(a.body_spin.curves[i]);
    push(s["bodyspin.input_fade_threshold"], a.body_spin.input_fade_threshold);
    s["bodyflip"] = {w(a.body_flip.smoothing.value()), w(a.body_flip.maximum_speed.value()), w(a.body_flip.spin_scale.value()),
                     w(a.body_flip.missing_attribute_value)};
    for (const auto& m : a.modes) {
        s["modes"].push_back(m.easy_body_spins ? 1u : 0u);
        s["modes"].push_back(m.perfect_body_flips ? 1u : 0u);
    }
    s["airphase.body_spin_over_time"] = graph_words(world.phase.body_spin_over_time_320);
    s["airphase.scalars"] = {w(world.phase.landing_normal_blend_388), w(world.phase.body_spin_scale_428),
                             w(world.phase.landing_normal_angle_limit_444)};
    const auto& g = world.ground;
    push(s["ground.controls"], g.ground_normal_smoothing);
    push(s["ground.controls"], g.up_vector_smoothing_slow);
    push(s["ground.controls"], g.up_vector_smoothing_fast);
    for (const auto* c : {&g.dynamic_up_vs_ground_y, &g.ground_vector_blend, &g.deck_angle_usage_vs_speed, &g.up_vector_smoothing_vs_speed,
                          &g.up_vector_max_delta_vs_speed}) {
        const auto words = graph_words(*c);
        s["ground.curves"].insert(s["ground.curves"].end(), words.begin(), words.end());
    }
    s["ground.scalars"] = {w(g.ground_blend_max_delta), w(g.up_vector_max_acceleration), w(g.anti_wobble_damping), w(g.extra_side_damping),
                           static_cast<std::uint32_t>(g.minimum_wheels_for_ground_blend)};
    s["ground.tilt"] = graph_words(world.tilt_rotation);
    const auto slope = graph_words(world.tilt_slope);
    s["ground.tilt"].insert(s["ground.tilt"].end(), slope.begin(), slope.end());
    return s;
}

// The harness's 177-word state layout (orientation, frames, BodySpin, AirState).
Words state_words(const Sim& sim) {
    Words out;
    const auto& o = sim.orientation;
    for (const V4* v : {&o.dynamic_up, &o.up, &o.target, &o.up_velocity, &o.ground_normal}) push(out, *v, 3);
    out.push_back(w(o.ground_blend));
    const auto& fr = sim.frames;
    for (const ref::Frame* m : {&fr.ground, &fr.system, &fr.unflipped, &fr.inverse_system, &fr.body_flip}) push(out, *m);
    push(out, fr.heading);
    out.push_back(w(fr.target_lean_angle));
    push(out, fr.lateral_tilt);
    out.insert(out.end(), sim.spin.words.begin(), sim.spin.words.end());
    const auto& a = sim.air;
    for (float v : {a.spin_angle, a.spin_speed, a.secondary_lean_angle, a.flip_angle, a.flip_speed, a.flip_requested_speed}) out.push_back(w(v));
    push(out, a.spin_transform);
    push(out, a.flip_axis);
    out.push_back(a.flip_active ? 1u : 0u);
    out.push_back(a.flip_side ? 1u : 0u);
    return out;
}
std::vector<std::string> state_names() {
    std::vector<std::string> n;
    const auto vec = [&](const std::string& name, int lanes) { for (int i = 0; i < lanes; ++i) n.push_back(name + "[" + std::to_string(i) + "]"); };
    for (const char* v : {"dynamic_up", "up", "target", "up_velocity", "ground_normal"}) vec(std::string("orientation.") + v, 3);
    n.push_back("orientation.ground_blend");
    for (const char* m : {"ground", "system", "unflipped", "inverse_system", "body_flip"})
        for (int c = 0; c < 4; ++c) vec(std::string("frames.") + m + "[" + std::to_string(c) + "]", 4);
    vec("frames.heading", 4);
    n.push_back("frames.target_lean_angle");
    vec("frames.lateral_tilt", 4);
    for (int i = 0; i < 44; ++i) n.push_back("body_spin.word[" + std::to_string(i) + "] (+" + std::to_string(i * 4) + ")");
    for (const char* s : {"spin_angle", "spin_speed", "secondary_lean_angle", "flip_angle", "flip_speed", "flip_requested_speed"})
        n.push_back(std::string("air.") + s);
    for (int c = 0; c < 4; ++c) vec("air.spin_transform[" + std::to_string(c) + "]", 4);
    vec("air.flip_axis", 4);
    n.push_back("air.flip_active");
    n.push_back("air.flip_side");
    return n;
}

void apply_events(Sim& sim, std::uint32_t events, const V4& flip_axis) {
    if (events & 1u) sim.air.reset_spin();
    if (events & 2u) {
        sim.frames.body_flip = ref::kIdentity;
        sim.air.flip_speed = 0.f;
        sim.air.flip_angle = 0.f;
        sim.air.flip_axis = flip_axis;
        sim.air.flip_side = (events & 8u) != 0;
        sim.air.flip_active = true;
    }
    if (events & 4u) {
        sim.frames.body_flip = ref::kIdentity;
        sim.air.flip_active = false;
        sim.air.flip_speed = 0.f;
        sim.air.flip_side = false;
        sim.air.flip_angle = 0.f;
    }
}

struct Reader {
    const Words& in;
    std::size_t at = 0;
    std::uint32_t word() { return in.at(at++); }
    float real() { return f(word()); }
    bool flag() { return word() != 0; }
    V4 v3() { const float x = real(), y = real(), z = real(); return {x, y, z, 0.f}; }
    V4 v4() { const float x = real(), y = real(), z = real(), q = real(); return {x, y, z, q}; }
    ref::Frame frame() { ref::Frame m{}; for (auto& c : m) c = v4(); return m; }
};

} // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: skate3_air_reckoning_tests TRACE.txt DB.BIG\n");
        return 2;
    }
    const std::filesystem::path trace = argv[1], db = argv[2];
    if (!std::filesystem::exists(trace) || !std::filesystem::exists(db)) {
        std::printf("skip air_reckoning_vs_rust: needs %s and %s\n", trace.string().c_str(), db.string().c_str());
        return 0;
    }
    World world;
    try {
        const auto data = skate3::anim::StockCollections::load(db);
        world.air = ref::AirReckoningSettings::load(data);
        world.phase = ref::AirPhaseSettings::load(data);
        world.ground = ref::GroundOrientationSettings::load(data);
        world.tilt_rotation = ref::graph16(data, "physics_reckoning", "TiltVsRotGround");
        world.tilt_slope = ref::graph16(data, "physics_reckoning", "TiltVsSlopeGround");
    } catch (const std::exception& e) {
        std::printf("FAIL loading settings from %s: %s\n", db.string().c_str(), e.what());
        return 1;
    }
    // ==== bug-scan ==== TU3: Reckoning+1580 is one float, the air (82D8DC24) and plant (82D8E234) updates zero the
    // ground update's blend accumulator. The Rust recording below predates that (it keeps the blend through the air).
    std::size_t tu3_failures = 0;
    {
        Sim tu3(world);
        tu3.orientation.ground_blend = 0.5f;
        ref::AirReckoningInput a;
        a.timestep = 1.f / 60.f;
        a.landing_normal = {0.f, 1.f, 0.f, 0.f};
        ref::air_reckoning_update(tu3.orientation, tu3.frames, tu3.spin, tu3.air, world.air, a);
        if (tu3.orientation.ground_blend != 0.f) { std::puts("FAIL TU3 82D8DC24: air update keeps the ground blend"); ++tu3_failures; }
        tu3.orientation.ground_blend = 0.5f;
        ref::air_reckoning_plant(tu3.orientation, tu3.frames, tu3.spin, tu3.air, world.air, {0.f, 1.f, 0.f, 0.f}, {0.f, 0.f, 1.f, 0.f}, false);
        if (tu3.orientation.ground_blend != 0.f) { std::puts("FAIL TU3 82D8E234: plant update keeps the ground blend"); ++tu3_failures; }
    }
    ref::rust_parity::keep_ground_blend_in_air = true;
    const auto expected_settings = settings_words(world);
    const auto names = state_names();
    std::ifstream file(trace);
    std::string line, scenario = "(none)";
    std::optional<Sim> sim;
    ref::BodySpinState sweep_spin;
    std::size_t index = 0, settings_checked = 0, settings_failed = 0, mismatches = 0, words_compared = 0, signed_zero_only = 0;
    std::map<char, std::size_t> ticks;
    std::size_t reported = 0;
    const auto report = [&](char kind, std::size_t field, const std::string& name, std::uint32_t want, std::uint32_t got) {
        ++mismatches;
        if (reported++ < 25)
            std::printf("MISMATCH %s tick %zu %c field %zu %s: rust %08x (%.9g) c++ %08x (%.9g)\n", scenario.c_str(), index, kind, field,
                        name.c_str(), want, f(want), got, f(got));
    };
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream row(line);
        std::string head;
        row >> head;
        if (head == "settings") {
            std::string name;
            row >> name;
            Words words;
            std::string token;
            while (row >> token) words.push_back(static_cast<std::uint32_t>(std::stoul(token, nullptr, 16)));
            ++settings_checked;
            const auto it = expected_settings.find(name);
            if (it == expected_settings.end() || it->second != words) {
                ++settings_failed;
                std::printf("SETTINGS MISMATCH %s (db.big vs the reference's converted vault)\n", name.c_str());
            }
            continue;
        }
        if (head == "begin") {
            row >> scenario;
            sim.emplace(world);
            sweep_spin = {};
            index = 0;
            continue;
        }
        if (head.size() != 1) {
            std::printf("FAIL unknown line: %s\n", line.substr(0, 40).c_str());
            return 1;
        }
        const char kind = head[0];
        Words in, want;
        bool outputs = false;
        std::string token;
        while (row >> token) {
            if (token == "|") { outputs = true; continue; }
            (outputs ? want : in).push_back(static_cast<std::uint32_t>(std::stoul(token, nullptr, 16)));
        }
        if (!sim) sim.emplace(world);
        Reader r{in};
        Words got;
        std::vector<std::string> field_names;
        switch (kind) {
        case 'G': { // riding_outputs.rs order: heading, BodySpin ground, GroundOrientation, frames
            const std::uint32_t events = r.word();
            const float physical = r.real();
            const V4 heading = r.v4();
            ref::GroundOrientationInput g;
            g.com_to_deck = r.v3();
            g.ground_normal = r.v3();
            g.dynamic_up = r.v3();
            g.speed = r.real();
            g.wheel_contact_count = static_cast<std::int32_t>(r.word());
            g.animation_balance = r.real();
            g.deck_angle_curve_input = r.real();
            g.board_up = r.v3();
            g.board_forward = r.v3();
            g.effective_board_forward = r.v3();
            g.previous_reckoning_right = r.v3();
            g.prevent_up_behind_board = r.flag();
            const bool reverse = r.flag();
            apply_events(*sim, events, {});
            sim->frames.heading = heading;
            ref::body_spin_update_ground(sim->spin, physical);
            sim->orientation.update(world.ground, g);
            const V4 up = sim->orientation.up;
            // The viewer's ground form (identity flip) must equal the complete
            // transform in value; only the sign of a zero may differ.
            ref::ReckoningFrames ground_form = sim->frames;
            ground_form.calculate_transform(up, sim->orientation.ground_normal);
            ref::calculate_flipped_transform(sim->frames, up, sim->orientation.ground_normal);
            if (sim->frames.body_flip == ref::kIdentity)
                for (std::size_t c = 0; c < 4; ++c)
                    for (std::size_t k = 0; k < 4; ++k)
                        for (const auto& [a, b] : {std::pair{ground_form.system[c][k], sim->frames.system[c][k]},
                                                   std::pair{ground_form.ground[c][k], sim->frames.ground[c][k]}}) {
                            if (a != b) report(kind, 0, "ground-form transform value", w(b), w(a));
                            else if (w(a) != w(b)) ++signed_zero_only;
                        }
            sim->frames.calculate_dynamic_lean(up, sim->orientation.dynamic_up);
            sim->frames.calculate_tilt(reverse, world.tilt_rotation, world.tilt_slope);
            got = state_words(*sim);
            field_names = names;
            break;
        }
        case 'A': { // skate-game air_phase.rs advance -> UpdateAirStates 82D8DBD8
            const std::uint32_t events = r.word();
            const V4 flip_axis = r.v4();
            const bool has_suggested = r.flag();
            const V4 suggested = r.v4();
            const float state_timer = r.real(), body_spin_input = r.real(), time_in_state = r.real(), physical = r.real();
            const V4 com_to_deck = r.v4();
            ref::AirReckoningInput a;
            a.timestep = r.real();
            a.flip_request = r.real();
            a.grind_adjusted_body_spin = r.real();
            a.additive_spin = r.flag();
            a.direct_spin = r.flag();
            a.reverse_stance = r.flag();
            a.easy_body_spins = r.flag();
            a.perfect_body_flips = r.flag();
            apply_events(*sim, events, flip_axis);
            const auto phase = ref::air_phase_reckoning_inputs(world.phase, ref::lanes3(sim->orientation.up),
                                                               has_suggested ? std::optional<V4>(suggested) : std::nullopt, state_timer,
                                                               body_spin_input, time_in_state);
            a.landing_normal = phase.landing_normal;
            a.normal_blend = phase.normal_blend;
            a.target_spin = phase.target_spin;
            a.com_to_deck = com_to_deck;
            a.physical_body_spin = physical;
            ref::air_reckoning_update(sim->orientation, sim->frames, sim->spin, sim->air, world.air, a);
            got = state_words(*sim);
            push(got, phase.landing_normal);
            got.push_back(w(phase.normal_blend));
            got.push_back(w(phase.target_spin));
            field_names = names;
            for (const char* e : {"landing_normal[0]", "landing_normal[1]", "landing_normal[2]", "landing_normal[3]", "normal_blend", "target_spin"})
                field_names.push_back(std::string("air_phase.") + e);
            break;
        }
        case 'P': { // update_plant 82D8E1C0
            const std::uint32_t events = r.word();
            const V4 up = r.v4(), heading = r.v4();
            const bool reverse = r.flag();
            apply_events(*sim, events, {});
            ref::air_reckoning_plant(sim->orientation, sim->frames, sim->spin, sim->air, world.air, up, heading, reverse);
            got = state_words(*sim);
            field_names = names;
            break;
        }
        case 'S': { // BodySpin::Update 82D8BF58 alone
            const float input = r.real(), auto_spin = r.real();
            const bool in_air = r.flag();
            const auto mode = static_cast<std::uint8_t>(r.word());
            ref::body_spin_update(sweep_spin, world.air.body_spin, input, auto_spin, in_air, mode);
            got.assign(sweep_spin.words.begin(), sweep_spin.words.end());
            for (int i = 0; i < 44; ++i) field_names.push_back("body_spin.word[" + std::to_string(i) + "]");
            break;
        }
        case 'F': { // UpdateBodyFlip 82D8EC70 alone
            ref::BodyFlipState state;
            state.angle = r.real();
            state.speed = r.real();
            state.requested_speed = r.real();
            state.spin_transform = r.frame();
            state.combined_transform = r.frame();
            ref::BodyFlipSettings settings;
            for (auto* o : {&settings.smoothing, &settings.maximum_speed, &settings.spin_scale}) {
                const bool present = r.flag();
                const float value = r.real();
                if (present) *o = value;
            }
            settings.missing_attribute_value = r.real();
            ref::BodyFlipInput input;
            input.requested_speed = r.real();
            input.spin_angle = r.real();
            input.normal = r.v4();
            input.flip_axis = r.v4();
            input.timestep = r.real();
            input.perfect_body_flips = r.flag();
            ref::body_flip_update(state, settings, input);
            for (float v : {state.angle, state.speed, state.requested_speed}) got.push_back(w(v));
            push(got, state.spin_transform);
            push(got, state.combined_transform);
            for (const char* s : {"angle", "speed", "requested_speed"}) field_names.push_back(s);
            for (int i = 0; i < 16; ++i) field_names.push_back("spin_transform[" + std::to_string(i / 4) + "][" + std::to_string(i % 4) + "]");
            for (int i = 0; i < 16; ++i) field_names.push_back("combined_transform[" + std::to_string(i / 4) + "][" + std::to_string(i % 4) + "]");
            break;
        }
        case 'L': { // limit_angle 82BD3E78 alone
            const V4 target = r.v4(), from = r.v4();
            const float maximum = r.real();
            push(got, ref::limit_angle(target, from, maximum));
            for (int i = 0; i < 4; ++i) field_names.push_back("limited[" + std::to_string(i) + "]");
            break;
        }
        default:
            std::printf("FAIL unknown tick kind %c\n", kind);
            return 1;
        }
        if (r.at != in.size() || got.size() != want.size()) {
            std::printf("FAIL %s tick %zu %c: layout (inputs read %zu of %zu, outputs %zu vs %zu)\n", scenario.c_str(), index, kind, r.at,
                        in.size(), got.size(), want.size());
            return 1;
        }
        for (std::size_t i = 0; i < want.size(); ++i)
            if (want[i] != got[i]) report(kind, i, i < field_names.size() ? field_names[i] : "?", want[i], got[i]);
        words_compared += want.size();
        ++ticks[kind];
        ++index;
    }
    std::printf("air_reckoning_vs_rust: settings %zu/%zu equal; ticks G %zu A %zu P %zu, sweeps S %zu F %zu L %zu; %zu words compared, %zu "
                "mismatches; ground-form transform signed-zero-only differences %zu\n",
                settings_checked - settings_failed, settings_checked, ticks['G'], ticks['A'], ticks['P'], ticks['S'], ticks['F'], ticks['L'],
                words_compared, mismatches, signed_zero_only);
    const bool complete = settings_checked == expected_settings.size() && ticks['A'] > 0;
    if (!complete) std::printf("FAIL incomplete trace\n");
    return settings_failed == 0 && mismatches == 0 && complete && tu3_failures == 0 ? 0 : 1;
}
