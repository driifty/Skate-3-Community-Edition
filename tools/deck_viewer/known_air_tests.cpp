// known_air_vs_rust: replays the private Rust reference trace
// (research/private/known-air-ref-stage, built from the read-only skate-core
// air/known functions driven through a recording KnownAirRuntime) against the
// deck viewer's KnownAir port (known_air.hpp): the stock settings, then per
// random case CalculateBodyFlipSpeed 82D35F40 (result, BeginBodyFlip request,
// flipping flag), CalculateBodySpinSpeed 82D360B0, InitTrajectoryInfo 82D35508
// (state), Update 82D35C58 (its UpdateAirStates call, BeginBodyFlip, state) and
// Enter 82D352D0 (state, one ResetBodyFlip). Every word must be equal.
// Usage: skate3_known_air_tests TRACE.txt DB.BIG (exit 0 "skip" when either is absent).
#include "known_air.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace ref = skate3::viewer::reference;
namespace ka = skate3::viewer::reference::known_air;
namespace tr = skate3::viewer::reference::trajectory;
using ref::V4;

namespace {
std::uint32_t w(float v) { return std::bit_cast<std::uint32_t>(v); }
float fl(std::uint32_t v) { return std::bit_cast<float>(v); }
struct Reader {
    const std::vector<std::uint32_t>& words;
    std::size_t at = 0;
    std::uint32_t u() { return words.at(at++); }
    float f() { return fl(u()); }
    V4 v() { return {f(), f(), f(), f()}; }
    tr::Trajectory t() {
        tr::Trajectory r;
        r.position = v();
        r.velocity = v();
        r.acceleration = v();
        r.duration = f();
        return r;
    }
    ka::State state() {
        ka::State s;
        s.landing_normal_64 = v(); s.landing_heading_80 = v(); s.trajectory_apex_96 = v(); s.collision_position_112 = v();
        s.selector_vector_128 = v(); s.trajectory_follow_offset_144 = v(); s.target_com_position_160 = v();
        s.collision_normal_speed_176 = f(); s.time_in_state_180 = f(); s.start_y_184 = f(); s.max_y_188 = f();
        s.com_max_y_192 = f(); s.collision_time_196 = f(); s.time_to_apex_200 = f(); s.body_flip_target_speed_204 = f();
        s.reached_apex_208 = u() != 0; s.landing_heading_valid_209 = u() != 0; s.start_flipped_210 = u() != 0;
        s.body_flipping_211 = u() != 0; s.grind_air_adjust_activated_212 = u() != 0; s.targeting_grind_213 = u() != 0;
        s.trajectory_index_216 = static_cast<std::int32_t>(u());
        return s;
    }
};
void push(std::vector<std::uint32_t>& o, const V4& v) { for (float x : v) o.push_back(w(x)); }
void push(std::vector<std::uint32_t>& o, const ka::State& s) {
    for (const V4* v : {&s.landing_normal_64, &s.landing_heading_80, &s.trajectory_apex_96, &s.collision_position_112,
                        &s.selector_vector_128, &s.trajectory_follow_offset_144, &s.target_com_position_160})
        push(o, *v);
    for (float x : {s.collision_normal_speed_176, s.time_in_state_180, s.start_y_184, s.max_y_188, s.com_max_y_192,
                    s.collision_time_196, s.time_to_apex_200, s.body_flip_target_speed_204})
        o.push_back(w(x));
    for (bool b : {s.reached_apex_208, s.landing_heading_valid_209, s.start_flipped_210, s.body_flipping_211,
                   s.grind_air_adjust_activated_212, s.targeting_grind_213})
        o.push_back(b ? 1u : 0u);
    o.push_back(static_cast<std::uint32_t>(s.trajectory_index_216));
}
std::vector<std::uint32_t> hex_words(std::istringstream& in) {
    std::vector<std::uint32_t> out;
    std::string token;
    while (in >> token) {
        if (token == "|") break;
        out.push_back(static_cast<std::uint32_t>(std::stoul(token, nullptr, 16)));
    }
    return out;
}
std::vector<std::uint32_t> graph_words(const ref::PointGraph<8>& g) {
    std::vector<std::uint32_t> o;
    for (float x : g.x) o.push_back(w(x));
    for (float y : g.y) o.push_back(w(y));
    return o;
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: skate3_known_air_tests TRACE.txt DB.BIG\n");
        return 2;
    }
    const std::filesystem::path trace = argv[1], db = argv[2];
    if (!std::filesystem::exists(trace) || !std::filesystem::exists(db)) {
        std::printf("skip known_air_vs_rust: needs %s and %s\n", trace.string().c_str(), db.string().c_str());
        return 0;
    }
    const auto collections = skate3::anim::StockCollections::load(db);
    const auto settings = ka::Settings::load(collections);
    std::array<ka::ModeSettings, 5> modes{};
    const char* keys[5] = {"easy", "normal", "hardcore", "motorized", "test"};
    for (std::size_t i = 0; i < 5; ++i) modes[i] = ka::ModeSettings::load(collections, keys[i]);

    std::ifstream file(trace);
    std::string text;
    std::size_t settings_equal = 0, settings_total = 0, cases = 0, compared = 0, mismatches = 0;
    while (std::getline(file, text)) {
        if (text.empty() || text[0] == '#') continue;
        std::istringstream in(text);
        std::string head;
        in >> head;
        if (head == "settings") {
            std::string name;
            in >> name;
            const auto expected = hex_words(in);
            std::vector<std::uint32_t> actual;
            if (name == "max_heading_adjust_vs_up_y") actual = graph_words(settings.max_heading_adjust_vs_up_y_160);
            else if (name == "landing_speed_scalar_vs_ground_normal_y") actual = graph_words(settings.landing_speed_scalar_vs_ground_normal_y_240);
            else if (name == "flip_start_collision_time_vs_normal_y") actual = graph_words(settings.flip_start_collision_time_vs_normal_y);
            else if (name == "scalars") {
                for (float x : {settings.trajectory_error_blend_away_time_384, settings.min_target_heading_velocity_420,
                                settings.min_auto_body_speed_424, settings.max_spin_speed_428, settings.frames_for_grind_air_assist_436,
                                settings.body_flip_min_grab_time_fraction_456, settings.flip_scalar})
                    actual.push_back(w(x));
            } else if (name == "modes") {
                for (const auto& m : modes) {
                    actual.push_back(m.upside_down_falling_wipeout_enabled_2 ? 1u : 0u);
                    actual.push_back(m.perfect_body_flips_28 ? 1u : 0u);
                    actual.push_back(w(m.body_spin_speed_limit_56));
                }
            }
            ++settings_total;
            if (actual == expected) ++settings_equal;
            else std::printf("settings %s differ\n", name.c_str());
            continue;
        }
        if (head != "K") continue;
        const auto input = hex_words(in);
        const auto expected = hex_words(in);
        Reader r{input};
        const auto& mode = modes.at(r.u());
        const ka::State s0 = r.state();
        ka::Frame f;
        f.start_flip_reference_96 = r.v();
        f.velocity_400 = r.v();
        f.start_height_484 = r.f();
        f.skater_up_544 = r.v();
        f.flags_2468 = r.u(); f.flags_2472 = r.u(); f.flags_2484 = r.u(); f.flags_2488 = r.u();
        f.delta_time_2604 = r.f();
        f.body_spin_input_2640 = r.f();
        f.selector_landing_normal_2656 = r.v();
        ka::ReckoningFields rk;
        rk.landing_normal_1152 = r.v();
        rk.heading_axis_1200 = r.v();
        rk.body_spin_angle_1568 = r.f();
        rk.body_spin_speed_1572 = r.f();
        ka::SelectionView sel;
        sel.prediction = r.t();
        sel.contact_time = r.f();
        sel.contact_frame = static_cast<std::int32_t>(r.u());
        sel.contact_position = r.v();
        sel.com_trajectory = r.t();
        sel.board_position_2848 = r.v();
        sel.just_changed = r.u() != 0;
        sel.targeting_grind = false;
        const float board_height = r.f();
        const V4 com = r.v();
        if (r.at != input.size()) {
            std::printf("case %zu: input layout mismatch (%zu of %zu words)\n", cases, r.at, input.size());
            return 1;
        }
        std::vector<std::uint32_t> actual;
        {
            ka::State s = s0;
            std::optional<bool> begin;
            const float flip = ka::calculate_body_flip_speed(s, f, settings, mode, rk, begin);
            actual.push_back(w(flip));
            actual.push_back(begin ? 1u : 0u);
            actual.push_back(begin && *begin ? 1u : 0u);
            actual.push_back(s.body_flipping_211 ? 1u : 0u);
        }
        actual.push_back(w(ka::calculate_body_spin_speed(s0, f, settings, mode, rk)));
        {
            ka::State s = s0;
            ka::init_trajectory_info(s, f, settings, mode, sel);
            push(actual, s);
        }
        {
            ka::State s = s0;
            const auto call = ka::update(s, f, settings, mode, rk, sel, board_height, com);
            push(actual, call.landing_normal);
            actual.push_back(w(call.alignment_weight));
            actual.push_back(w(call.body_spin_speed));
            actual.push_back(w(call.body_flip_speed));
            actual.push_back(call.begin_flip ? 1u : 0u);
            actual.push_back(call.begin_flip && *call.begin_flip ? 1u : 0u);
            push(actual, s);
        }
        {
            ka::State s = s0;
            ka::enter(s, f, settings, mode, sel, board_height, com);
            push(actual, s);
            actual.push_back(1u); // the caller's one ResetBodyFlip (82D8E9E0)
        }
        ++cases;
        compared += expected.size();
        if (actual.size() != expected.size()) {
            std::printf("case %zu: %zu output words, expected %zu\n", cases, actual.size(), expected.size());
            return 1;
        }
        for (std::size_t i = 0; i < actual.size(); ++i)
            if (actual[i] != expected[i]) {
                if (++mismatches <= 20)
                    std::printf("case %zu word %zu: %08x expected %08x (%g vs %g)\n", cases, i, actual[i], expected[i], fl(actual[i]),
                                fl(expected[i]));
            }
    }
    std::printf("known_air_vs_rust: settings %zu/%zu equal; %zu cases, %zu words compared, %zu mismatches\n", settings_equal,
                settings_total, cases, compared, mismatches);
    return settings_equal == settings_total && settings_total == 5 && cases > 0 && mismatches == 0 ? 0 : 1;
}
