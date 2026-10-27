// Riding MotionGraph family (motion_family_riding).
// Usage: skate3_anim_motion_family_riding ASSET_ROOT GAME_DATA_DIR [COLLECTIONS_TSV]
//
// Ported Rust tests (expected values kept exactly):
//   skate-core animation/bump.rs bump_direction_scaling_thresholds_and_stance,
//   skate-core animation/tests/kickturn.rs (both tests),
//   skate-core tests/manual_input_animation.rs
//     manual_animation_limits_velocity_and_reversal_acceleration_per_update,
//   skate-core physics/board_motion_output.rs tiny_finite_vector_has_finite_nonzero_length
//     and inverse_root_covers_subnormal_range_without_changing_normal_arithmetic,
//   skate-game graph_host/tests/motion_bump.rs stock_bump_crash_regression (host
//     part: behaviours 3623/3624 in both stances; data-gated).
// Rust parity traces: crouching, body tilt, pumping channel, riding fakie, bump,
// asin slope and length/dot on synthetic inputs. The expected FNV-1a 64 hashes
// were produced by an external harness that depends on the read-only skate-core
// crate (synthetic inputs only, no game data).
// C++-only checks (no reference unit test; expectations follow the reference
// source by hand): KickTurnSteering and FakieHeadChannel lifecycles, and the
// host routing / producer requirements of every riding leaf and condition on
// the stock graph (data-gated).
// Data-gated: every riding settings struct loaded from db.big and compared word
// for word with the flattened reference JSON listing (collections.tsv).
// Proprietary data is only read at runtime, never embedded.
#include "skate3/anim/action/conditions.hpp"
#include "skate3/anim/core/board_motion_output.hpp"
#include "skate3/anim/core/bump.hpp"
#include "skate3/anim/motion_host.hpp"
#include "skate3/anim/stock_animation.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <bit>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <sstream>

using namespace skate3::anim;
namespace riding = skate3::anim::motion::riding;
namespace core = skate3::anim::core;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAIL %s\n", what.c_str());
        ++failures;
    }
}
std::uint32_t word(float v) { return std::bit_cast<std::uint32_t>(v); }
float bits(std::uint32_t w) { return std::bit_cast<float>(w); }
std::string hex(std::uint32_t w) {
    char buffer[16];
    std::snprintf(buffer, sizeof buffer, "0x%08x", w);
    return buffer;
}

template <class F>
std::string thrown(F&& f) {
    try {
        f();
    } catch (const std::exception& error) {
        return error.what();
    }
    return {};
}

template <std::size_t N>
input::PointGraph<N> graph(const std::array<float, N>& x, const std::array<float, N>& y) {
    input::PointGraph<N> g;
    g.x = x;
    g.y = y;
    return g;
}

// ---------------------------------------------------------------- bump.rs test
void bump_tests() {
    core::bump::Settings s;
    s.scale_x_acc = 2.f;
    s.min_bump_mag = 10.f;
    s.min_bump_blend_value = 0.2f;
    s.max_bump_mag = 30.f;
    const auto zero = core::bump::coefficients({0.f, 0.f, 0.f, 0.f}, false, s);
    check(zero[0] == 0.f && zero[1] == 0.f, "bump: zero acceleration");
    const std::array<std::pair<std::array<float, 4>, std::array<float, 2>>, 4> cases{{
        {{5.f, 0.f, 0.f, 99.f}, {0.2f, 0.f}},
        {{10.f, 0.f, 0.f, 0.f}, {0.6f, 0.f}},
        {{0.f, 0.f, -40.f, 0.f}, {0.f, -1.f}},
        {{0.0000001f, 0.f, 0.f, 0.f}, {0.f, 0.f}},
    }};
    for (const auto& [input, expected] : cases) {
        const auto result = core::bump::coefficients(input, false, s);
        const auto mirrored = core::bump::coefficients(input, true, s);
        for (std::size_t i = 0; i < 2; ++i) {
            check(std::fabs(result[i] - expected[i]) < 1e-6f, "bump: direction/scale case");
            check(mirrored[i] == -result[i], "bump: mirrored negates");
        }
    }
    const auto diagonal = core::bump::coefficients({12.f, 0.f, 18.f, 0.f}, false, s);
    check(std::fabs(diagonal[0] - 0.8f) < 1e-6f && std::fabs(diagonal[1] - 0.6f) < 1e-6f, "bump: diagonal");
}

// ---------------------------------------------------------------- kickturn.rs tests
core::kickturn::Settings kickturn_settings() {
    const std::array<float, 8> x{0.f, 0.125f, 0.25f, 0.375f, 0.5f, 0.625f, 0.75f, 1.f};
    core::kickturn::Settings s;
    s.spin = graph<8>(x, {0.f, 0.125f, 0.25f, 0.375f, 0.5f, 0.625f, 0.75f, 1.f});
    s.height = graph<8>(x, {2.f, 2.f, 2.f, 2.f, 2.f, 2.f, 2.f, 2.f});
    return s;
}

void kickturn_tests() {
    const auto settings = kickturn_settings();
    const core::kickturn::Parameters p{0.3f, 0.5f};
    {
        // first_update_uses_unscaled_height_seed_without_advancing_time
        core::kickturn::State state;
        state.begin(settings);
        state.capture_animation_length(1.f);
        const auto first = state.update(0.25f, -0.8f, p, settings);
        check(first == core::kickturn::Output{-0.3f, -0.0f}, "kickturn: first update output");
        check(!state.needs_animation_length(), "kickturn: length captured once");
        // Absent/zero input keeps the original negative intent direction.
        check(state.update(0.25f, 0.f, p, settings).spin == -0.125f, "kickturn: zero intent keeps sign");
        check(state.update(0.25f, -0.f, p, settings).spin == -0.25f, "kickturn: -0 intent keeps sign");
        state.begin(settings);
        state.capture_animation_length(1.f);
        check(word(state.update(0.25f, 0.f, p, settings).spin) == 0u, "kickturn: begin resets sign to +0");
    }
    {
        // phase_clamp_preserves_zero_length_and_end_behavior
        core::kickturn::State state;
        state.begin(settings);
        state.capture_animation_length(0.f);
        // 0/0 follows the original fsel path to phase 1, rather than phase 0.
        check(state.update(0.25f, 1.f, p, settings).spin == 0.5f, "kickturn: 0/0 phase selects 1");
        check(state.update(10.f, -1.f, p, settings).spin == -0.5f, "kickturn: phase clamps at 1");
    }
}

// ---------------------------------------------------------------- manual test
void manual_tests() {
    core::manual::Settings settings;
    // Independent fixture: a piecewise curve exercises both the dead band and
    // the signed response without requiring any private asset.
    settings.balance = graph<8>({0.f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.8f, 1.f}, {0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 1.f});
    settings.velocity_limit = 0.04f;
    settings.acceleration_limit = 0.02f;
    core::manual::State state;
    check(state.update(0.6f, settings) == 0.f, "manual: dead band");
    check(state.update(1.f, settings) == 0.02f, "manual: acceleration limit");
    check(state.update(1.f, settings) == 0.06f, "manual: second step");
    check(state.velocity == 0.04f, "manual: velocity limit");
    // Reversal initially continues forward while velocity decelerates.
    check(state.update(-1.f, settings) == 0.08f, "manual: reversal continues");
    check(state.velocity == 0.02f, "manual: reversal decelerates");
    check(state.update(-1.f, settings) == 0.08f, "manual: reversal stops");
    check(state.velocity == 0.f, "manual: reversal zero velocity");
    check(state.update(-1.f, settings) == 0.06f, "manual: reversal backwards");
    state.begin();
    check(state == core::manual::State{}, "manual: begin resets");
    check(state.update(std::nullopt, settings) == 0.f, "manual: absent intent");
}

// ---------------------------------------------------------------- board_motion_output tests
void board_motion_output_tests() {
    namespace bmo = core::board_motion_output;
    {
        // tiny_finite_vector_has_finite_nonzero_length
        const bmo::Vector3 v{1.6165965e-22f, 0.f, 4.2145673e-22f};
        const float actual = bmo::length(v);
        const float expected = static_cast<float>(
            std::sqrt(std::pow(static_cast<double>(v[0]), 2) + std::pow(static_cast<double>(v[2]), 2)));
        check(std::isfinite(actual) && actual > 0.f, "length: tiny vector finite and nonzero");
        check(std::fabs(actual / expected - 1.f) < 0.01f, "length: tiny vector accuracy");
    }
    {
        // inverse_root_covers_subnormal_range_without_changing_normal_arithmetic
        std::vector<float> samples{bits(1u), bits(0x007fffffu), std::numeric_limits<float>::min(),
                                   std::numeric_limits<float>::max()};
        for (int e = -149; e <= 127; ++e) samples.push_back(static_cast<float>(std::pow(2.0, e)));
        for (const float x : samples) {
            for (std::size_t steps = 0; steps <= 2; ++steps) {
                const float actual = bmo::inverse_length_squared(x, steps);
                const float expected = static_cast<float>(1.0 / std::sqrt(static_cast<double>(x)));
                check(std::isfinite(actual) && actual > 0.f, "inverse root finite for " + hex(word(x)));
                check(std::fabs(actual / expected - 1.f) < 3e-7f, "inverse root accuracy for " + hex(word(x)));
                if (std::isnormal(x)) {
                    float old = input::reciprocal_square_root_estimate(x);
                    for (std::size_t i = 0; i < steps; ++i) {
                        const float correction = std::fma(-x, old * old, 1.f);
                        old = std::fma(old * 0.5f, correction, old);
                    }
                    check(word(actual) == word(old), "inverse root normal path unchanged for " + hex(word(x)));
                }
            }
        }
        for (const float x : {0.f, -1.f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
            check(std::isnan(bmo::inverse_length_squared(x, 2)), "inverse root NaN for " + hex(word(x)));
    }
}

// ---------------------------------------------------------------- Rust parity traces
struct Trace {
    std::string name;
    std::uint64_t hash{0xcbf29ce484222325ull};
    std::vector<std::uint32_t> words;
    void push(std::uint32_t w) {
        for (int b = 0; b < 4; ++b) {
            hash ^= (w >> (8 * b)) & 0xffu;
            hash *= 0x00000100000001b3ull;
        }
        words.push_back(w);
    }
    void f(float v) { push(word(v)); }
    void expect(std::size_t count, std::uint64_t expected_hash, std::initializer_list<std::uint32_t> head) {
        bool ok = words.size() == count && hash == expected_hash;
        std::size_t i = 0;
        for (const auto w : head) ok = ok && i < words.size() && words[i++] == w;
        check(ok, "Rust trace " + name);
        if (!ok) {
            std::printf("  %s count=%zu hash=0x%016llx\n  ", name.c_str(), words.size(), static_cast<unsigned long long>(hash));
            for (const auto w : words) std::printf("0x%08x,", w);
            std::printf("\n");
        }
    }
};

core::crouching::Settings crouching_trace_settings() {
    core::crouching::Settings s;
    s.maximum_height = graph<8>({0.f, 1.f, 2.f, 3.f, 4.f, 5.f, 6.f, 8.f}, {0.95f, 0.96f, 0.98f, 1.f, 1.02f, 1.03f, 1.05f, 1.08f});
    s.absorption_upforce =
        graph<8>({0.f, 0.1f, 0.2f, 0.3f, 0.5f, 0.7f, 0.9f, 1.f}, {0.f, 0.01f, 0.02f, 0.04f, 0.06f, 0.08f, 0.1f, 0.12f});
    s.pump_maxspeed = graph<8>({0.f, 0.1f, 0.2f, 0.4f, 0.6f, 0.8f, 0.9f, 1.f}, {0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 1.f, 1.1f, 1.2f});
    s.minimum_height = 0.55f;
    s.maximum_ratio = 0.9f;
    s.maximum_delta_delta = 0.02f;
    s.maximum_delta = 0.08f;
    s.input_blend = 0.35f;
    s.pump_vertical_speed = 0.06f;
    s.maximum_crouch_from_deck = 0.3f;
    s.skateboard_damping = 0.8f;
    s.maximum_force = 400.f;
    s.maximum_ground_force = 900.f;
    s.absorption_factor = 0.25f;
    auto& a = s.auto_pump;
    a.maximum_crouch = graph<4>({0.f, 2.f, 4.f, 8.f}, {0.3f, 0.5f, 0.6f, 0.7f});
    a.sufficient_crouch = 0.2f;
    a.standing_threshold = 0.05f;
    a.rise_speed = 0.03f;
    a.pump_speed = 0.05f;
    a.potential_threshold = 0.5f;
    a.potential_blend = 0.2f;
    a.intent_magnitude_start = 0.6f;
    a.intent_angle_region = 0.4f;
    a.crouch_time = 0.3f;
    a.crouch_speed = 0.04f;
    return s;
}

core::crouching::Physical crouching_trace_physical(std::uint32_t i) {
    core::crouching::Physical p;
    p.body_84 = static_cast<float>(i % 7) * 0.5f - 1.5f;
    p.body_164 = 2.f + static_cast<float>(i % 5) * 0.75f;
    p.body_188 = static_cast<float>(i % 9) * 0.25f;
    p.force_516 = static_cast<float>(i % 11) * 60.f - 300.f;
    p.ground_force_520 = static_cast<float>(i % 13) * 150.f - 600.f;
    p.minimum_crouch_528 = 0.05f;
    p.deck_angle_532 = i % 10 == 0 ? 0.8f : 0.1f;
    p.animation_height_72 = 0.9f;
    return p;
}
core::crouching::Intents crouching_trace_intents(std::uint32_t i) {
    core::crouching::Intents intents;
    if (i % 17 != 16) {
        intents.auto_pump_angle = i % 16 < 12 ? 0.1f : -0.9f;
        intents.auto_pump_magnitude = i % 8 < 3 ? 0.2f : 0.8f;
    }
    if ((i / 6) % 3 == 1) intents.crouch = 0.7f;
    if (i % 5 == 2) intents.hard_turn_crouch = 0.4f;
    if (i % 4 == 0) intents.manual = -0.3f;
    else if (i % 4 == 1) intents.manual = 0.3f;
    intents.motion_flag_108 = (i / 12) % 2 == 1;
    return intents;
}

void reference_trace_tests() {
    {
        const auto s = crouching_trace_settings();
        Trace t{"crouching"};
        core::crouching::Physical begin;
        begin.body_164 = 3.5f;
        begin.minimum_crouch_528 = 0.05f;
        begin.animation_height_72 = 0.9f;
        auto state = core::crouching::State::begin(begin, s);
        t.f(state.fraction);
        for (std::uint32_t i = 0; i < 48; ++i) {
            const auto out = state.update(crouching_trace_physical(i), crouching_trace_intents(i), 0.05f, s);
            t.f(out.height);
            t.push(static_cast<std::uint32_t>(out.new_auto_pump) | (static_cast<std::uint32_t>(out.player_controlled_pump) << 1));
            t.f(state.fraction);
        }
        t.expect(145, 0xa36897df1f275da5ull, {0x3e74dea0u, 0x3f631a4cu, 0x00000000u, 0x3e75c290u});
    }
    {
        core::body_tilt::Settings s;
        s.body_spin_factor = graph<4>({0.f, 1.f, 2.f, 4.f}, {0.2f, 0.5f, 0.8f, 1.f});
        s.ground_velocity = 0.05f;
        s.ground_acceleration = 0.01f;
        s.air_velocity = 0.1f;
        s.air_acceleration = 0.02f;
        Trace t{"body_tilt"};
        core::body_tilt::State state;
        for (std::uint32_t i = 0; i < 40; ++i) {
            if (i % 10 == 9) {
                state.disable();
                t.push(0xfffffffeu);
                continue;
            }
            core::body_tilt::Physical p;
            p.lateral_tilt = static_cast<float>(i % 6) * 0.3f - 0.75f;
            p.body_spin_speed = static_cast<float>(i % 7) * 0.8f - 2.4f;
            p.filtered_category = i % 3 == 0 ? 2u : 1u;
            if (const auto v = state.update(i % 10 < 8, (i / 5) % 2 == 1, p, s)) t.f(*v);
            else t.push(0xffffffffu);
        }
        t.expect(40, 0x580899ff6b4068f1ull, {0x3ca3d70au, 0x3d4cccccu, 0x3d8f5c28u, 0x3d8f5c28u});
    }
    {
        core::pumping_channel::Settings s;
        s.amplify = graph<8>({0.f, 0.1f, 0.2f, 0.3f, 0.5f, 0.7f, 0.9f, 1.f}, {0.f, 0.05f, 0.15f, 0.3f, 0.55f, 0.75f, 0.9f, 1.f});
        s.input_blend = 0.4f;
        s.maximum_physics_pump = 6.f;
        s.new_pump_threshold = 0.35f;
        s.blend_in = 0.2f;
        s.blend_out = 0.3f;
        Trace t{"pumping"};
        core::pumping_channel::State state;
        for (std::uint32_t i = 0; i < 60; ++i) {
            const float pump = (static_cast<float>(i % 15) - 3.f) * 0.9f;
            std::array<bool, 5> occupied{};
            for (std::size_t k = 0; k < 5; ++k) occupied[k] = ((i / 7) + k) % 3 == 0;
            const auto update = state.update(pump, occupied, s);
            t.push(update.start ? static_cast<std::uint32_t>(*update.start) : 0xffffffffu);
            if (update.influence) {
                t.push(static_cast<std::uint32_t>(update.influence->first));
                t.f(update.influence->second);
            } else {
                t.push(0xffffffffu);
                t.push(0u);
            }
        }
        t.expect(180, 0x0943f4615ddab558ull, {0xffffffffu, 0xffffffffu, 0x00000000u, 0xffffffffu});
    }
    {
        const core::riding_fakie::Settings s{3.f, 1.f, 0.5f, 0.25f};
        Trace t{"riding_fakie"};
        core::riding_fakie::State state;
        const std::array<std::uint32_t, 10> categories{1, 1, 2, 1, 6, 6, 1, 3, 2, 1};
        for (std::uint32_t i = 0; i < 60; ++i) {
            core::riding_fakie::Physical p;
            p.category = i == 0 || i == 35 ? 5u : categories[i % 10];
            p.grind_state = i % 4 == 0 ? 503u : 0u;
            p.doing_trick = i % 11 == 10;
            p.board_axis = {0.f, 0.f, 1.f, 0.f};
            p.deck_velocity = {0.5f, 0.f, static_cast<float>(i % 5) * -0.5f + 0.25f, 0.f};
            p.external_velocity = {0.f, 0.f, static_cast<float>(i % 3) * -0.6f, 0.f};
            p.ground_projected_speed = static_cast<float>(i % 8) * 0.6f;
            const auto result = state.update(p, 0.1f, s);
            t.push(!result ? 0u : *result ? 2u : 1u);
        }
        t.expect(60, 0x7b72b5a3ef9289e6ull, {1u, 1u, 1u, 1u});
    }
    {
        core::bump::Settings s;
        s.scale_x_acc = 1.5f;
        s.min_bump_mag = 4.f;
        s.min_bump_blend_value = 0.25f;
        s.max_bump_mag = 20.f;
        Trace t{"bump"};
        for (std::uint32_t i = 0; i < 30; ++i) {
            const std::array<float, 4> acc{static_cast<float>(i % 7) * 3.f - 9.f, static_cast<float>(i % 3),
                                           static_cast<float>(i % 5) * 4.5f - 9.f, 7.f};
            const auto r = core::bump::coefficients(acc, i % 2 == 1, s);
            t.f(r[0]);
            t.f(r[1]);
        }
        t.expect(60, 0x2f48e285bfdb7293ull, {0xbf2f5014u, 0xbee9c01bu, 0x3ef47b3cu, 0x3e747b3cu});
    }
    {
        // motion_riding_conditions.rs slope: 90 - asin(up_y) * 0x42652EE1.
        Trace t{"slope"};
        for (const float y : {-1.f, -0.5f, 0.f, 0.25f, 0.5f, 0.70710677f, 0.9f, 0.99f, 1.f, 0.123f, -0.f, 0.999999f}) {
            t.f(action::native_asin(y));
            t.f(90.f - action::native_asin(y) * bits(0x42652ee1u));
        }
        t.expect(24, 0xa9ff09af91a186b7ull, {0xbfc90fd7u, 0x4333fffeu, 0xbf060a91u, 0x42f00000u});
    }
    {
        namespace bmo = core::board_motion_output;
        Trace t{"length"};
        const std::array<bmo::Vector3, 6> vectors{{{3.f, 4.f, 0.f},
                                                   {1.6165965e-22f, 0.f, 4.2145673e-22f},
                                                   {0.f, 0.f, 0.f},
                                                   {1.5f, -2.25f, 0.75f},
                                                   {1e-30f, 1e-30f, 1e-30f},
                                                   {-7.1f, 0.3f, 12.9f}}};
        const std::array<bmo::Vector3, 2> columns{{{0.6f, 0.f, 0.8f}, {-0.8f, 0.f, 0.6f}}};
        for (const auto& v : vectors) {
            t.f(bmo::length(v));
            for (const auto& c : columns) t.f(bmo::dot(v, c));
        }
        t.expect(18, 0x55fb8a3da50805d1ull, {0x40a00000u, 0x3fe66667u, 0xc019999au, 0x1c08b43du});
    }
}

// ---------------------------------------------------------------- KickTurn / FakieHead lifecycles
// A MotionAnimation whose factory builds a plain clip of `frames` at 30 fps for
// any requested name (length (frames - 1) / 30 s).
MotionAnimation test_animation(float frames = 31.f) {
    MotionAnimation animation([frames](const std::string& name, std::span<const std::pair<AttributeName, AttributeName>>) {
        return PlaybackTree{ClipNode{name, PlaybackClip(frames, 30.f, 1.f, 0, {})}};
    });
    animation.skater_animation_flags = 0u;
    return animation;
}

std::optional<float> packet(const MotionAnimation& animation, std::string_view name) {
    const auto key = encode_name(name);
    for (auto it = animation.motion_attributes.rbegin(); it != animation.motion_attributes.rend(); ++it)
        if (it->name == key) return it->value;
    return std::nullopt;
}

void kickturn_execute_tests() {
    using riding::kickturn::execute;
    const auto settings = std::optional<riding::kickturn::Settings>(kickturn_settings());
    const riding::kickturn::Parameters p{0.3f, 0.5f};
    auto animation = test_animation();
    riding::kickturn::State state;
    check(thrown([&] { execute(state, p, std::nullopt, animation, 0.25f, motion::begin_phase); }) ==
              "KickTurnSteering requires anim_motion/kickturn settings",
          "KickTurnSteering Begin requires settings");
    execute(state, p, std::nullopt, animation, 0.25f, motion::end_phase); // End 82B61BB8 is a no-op
    execute(state, p, settings, animation, 0.25f, motion::begin_phase);
    check(state.needs_animation_length() && state.previous_height == 2.f, "KickTurnSteering Begin seeds height");
    // No current tree: GetLength cannot be supplied.
    check(thrown([&] { execute(state, p, settings, animation, 0.25f, motion::update_phase); }) == "No current animation tree",
          "KickTurnSteering Update requires the base tree");
    PlaybackRequest request;
    request.animation = "KICK";
    request.transition.kind = 1; // play
    check(animation.play(request), "test tree plays");
    animation.motion_intents.insert("KickTurn", -0.8f);
    animation.begin_graph_update();
    execute(state, p, settings, animation, 0.25f, motion::update_phase);
    check(state.animation_length == 1.f && !state.needs_animation_length(), "KickTurnSteering captures tree length");
    check(animation.motion_attributes.size() == 2 && animation.motion_attributes[0].name == encode_name("Balance") &&
              animation.motion_attributes[1].name == encode_name("Spin"),
          "KickTurnSteering publishes Balance then Spin");
    check(packet(animation, "Balance") == -0.3f && packet(animation, "Spin") == 0.f, "KickTurnSteering first values");
    animation.motion_intents.clear();
    animation.begin_graph_update();
    execute(state, p, settings, animation, 0.25f, motion::update_phase);
    check(packet(animation, "Spin") == -0.125f, "KickTurnSteering absent intent keeps sign");
}

void fakie_head_tests() {
    auto animation = test_animation();
    riding::FakieHead head;
    head.update(animation, false, false, false);
    check(animation.channels.list().empty() && !animation.pending_parameter(encode_name("torso")),
          "FakieHead: riding regular emits nothing");
    head.update(animation, false, false, true);
    check(animation.channels.has("fakie"), "FakieHead: entering fakie transitions the fakie channel");
    check(animation.pending_parameter(encode_name("torso")) == 0.5f, "FakieHead: entry snaps to target 0.5");
    head.update(animation, true, false, true);
    check(animation.pending_parameter(encode_name("torso")) == 0.5f + bits(0x3c23d70au),
          "FakieHead: manual target rate-limited by 0x3C23D70A");
    head.update(animation, false, true, true);
    check(animation.pending_parameter(encode_name("torso")) == 0.5f + bits(0x3c23d70au) - bits(0x3c23d70au),
          "FakieHead: power slide target rate-limited");
    head.update(animation, false, false, false);
    check(head.was_fakie == false, "FakieHead: leaving fakie clears latch");
}

// ---------------------------------------------------------------- collections listing
// Lines: class, key, parent, field, type, kind, hex payload, items. Names
// compare as attrib numeric names (the listing spells unresolved ones Hash_X).
struct Listing {
    using Key = std::pair<std::uint64_t, std::uint64_t>;
    std::map<Key, std::uint64_t> parents;
    std::map<std::tuple<std::uint64_t, std::uint64_t, std::uint64_t>, std::string> payloads;

    explicit Listing(const std::filesystem::path& path) {
        std::ifstream in(path);
        std::string line;
        while (std::getline(in, line)) {
            std::vector<std::string> f;
            std::string part;
            std::istringstream row(line);
            while (std::getline(row, part, '	')) f.push_back(part);
            if (f.size() != 8) continue;
            const Key key{numeric_name(f[0]), numeric_name(f[1])};
            if (!f[2].empty()) parents[key] = numeric_name(f[2]);
            payloads[{key.first, key.second, numeric_name(f[3])}] = f[6];
        }
    }
    // Payload words of class/key/field, following the parent chain.
    std::vector<std::uint32_t> words(std::string_view c, std::string_view k, std::string_view field) const {
        Key key{numeric_name(c), numeric_name(k)};
        const auto f = numeric_name(field);
        for (int depth = 0; depth < 16; ++depth) {
            if (const auto it = payloads.find({key.first, key.second, f}); it != payloads.end()) {
                std::vector<std::uint32_t> out;
                for (std::size_t i = 0; i + 8 <= it->second.size(); i += 8)
                    out.push_back(static_cast<std::uint32_t>(std::stoul(it->second.substr(i, 8), nullptr, 16)));
                return out;
            }
            const auto parent = parents.find(key);
            if (parent == parents.end()) break;
            key.second = parent->second;
        }
        throw std::runtime_error("listing has no " + std::string(c) + "/" + std::string(k) + "/" + std::string(field));
    }
};

template <std::size_t N>
void check_graph(const input::PointGraph<N>& g, const std::vector<std::uint32_t>& w, std::size_t x, std::size_t y,
                 const std::string& what) {
    bool ok = w.size() >= std::max(x, y) + N;
    for (std::size_t i = 0; ok && i < N; ++i) ok = word(g.x[i]) == w[x + i] && word(g.y[i]) == w[y + i];
    check(ok, "listing: " + what);
}
void check_real(float value, const std::vector<std::uint32_t>& w, const std::string& what) {
    check(w.size() == 1 && word(value) == w[0], "listing: " + what);
}

void settings_tests(const std::filesystem::path& game_data, const std::filesystem::path& listing_path) {
    const auto db = game_data / "big" / "db.big";
    if (!std::filesystem::exists(db) || !std::filesystem::exists(listing_path)) {
        std::printf("skip settings: needs %s and %s\n", db.string().c_str(), listing_path.string().c_str());
        return;
    }
    const auto data = StockCollections::load(db);
    const Listing listing(listing_path);
    const auto L = [&](const char* c, const char* k, const char* f) { return listing.words(c, k, f); };

    const auto turning = riding::load_turning_settings(data);
    check_graph(turning.remaps[0].magnitude, L("anim_carving", "default", "quickMagMap"), 4, 20, "quickMagMap");
    check_graph(turning.remaps[0].angle, L("anim_carving", "default", "quickAngleMap"), 4, 20, "quickAngleMap");
    check_real(turning.remaps[0].angle_offset, L("anim_carving", "default", "quickAngleOffset"), "quickAngleOffset");
    check_graph(turning.remaps[1].magnitude, L("anim_carving", "default", "slowMagMap"), 4, 20, "slowMagMap");
    check_graph(turning.remaps[1].angle, L("anim_carving", "default", "slowAngleMap"), 4, 20, "slowAngleMap");
    check_real(turning.remaps[1].angle_offset, L("anim_carving", "default", "slowAngleOffset"), "slowAngleOffset");
    check_graph(turning.speed_tuck, L("anim_carving", "default", "speed_tuck"), 4, 12, "speed_tuck");
    check_graph(turning.blend, L("anim_carving", "default", "blend_lean_in"), 4, 12, "blend_lean_in");
    check_real(turning.speed_threshold, L("anim_carving", "default", "speed_tuck_start"), "speed_tuck_start");
    check_real(turning.maximum_delta, L("anim_carving", "default", "clamp_curr_lean"), "clamp_curr_lean");
    check_real(turning.override_turn, L("anim_motion", "power_slide", "slide_turn_value"), "slide_turn_value");

    const auto crouching = riding::load_crouching_settings(data);
    check_graph(crouching.maximum_height, L("anim_motion", "crouching", "crouching_max_height"), 4, 12, "crouching_max_height");
    check_graph(crouching.absorption_upforce, L("anim_motion", "crouching", "absorption_upforce"), 0, 8, "absorption_upforce");
    check_graph(crouching.pump_maxspeed, L("anim_motion", "crouching", "pump_maxspeed"), 0, 8, "pump_maxspeed");
    check_real(crouching.minimum_height, L("anim_motion", "crouching", "crouching_min_height"), "crouching_min_height");
    check_real(crouching.maximum_crouch_from_deck, L("anim_motion", "crouching", "MaxCrouchFromDeckAngle"),
               "MaxCrouchFromDeckAngle");
    check_real(crouching.absorption_factor, L("anim_motion", "crouching", "absorption_factor"), "absorption_factor");
    check_graph(crouching.auto_pump.maximum_crouch, L("anim_motion", "auto_pump", "auto_pump_max_crouch"), 4, 8,
                "auto_pump_max_crouch");
    check_real(crouching.auto_pump.intent_angle_region, L("anim_motion", "auto_pump", "auto_pump_intent_angle_region"),
               "auto_pump_intent_angle_region");
    check_real(crouching.auto_pump.crouch_speed, L("anim_motion", "auto_pump", "auto_pump_crouch_speed"),
               "auto_pump_crouch_speed");

    const auto tilt = riding::load_body_tilt_settings(data);
    check_graph(tilt.body_spin_factor, L("anim_motion", "body_tilt", "body_tilt_bodyspin_factor"), 4, 8,
                "body_tilt_bodyspin_factor");
    check_real(tilt.ground_velocity, L("anim_motion", "body_tilt", "body_tilt_ground_clamp_vel"), "body_tilt_ground_clamp_vel");
    check_real(tilt.air_acceleration, L("anim_motion", "body_tilt", "body_tilt_air_clamp_acc"), "body_tilt_air_clamp_acc");

    const auto pumping = riding::load_pumping_settings(data);
    check_graph(pumping.amplify, L("anim_motion", "anim_pump", "pump_amplify"), 0, 8, "pump_amplify");
    check_real(pumping.input_blend, L("anim_motion", "anim_pump", "pump_prop_blend"), "pump_prop_blend");
    check_real(pumping.new_pump_threshold, L("anim_motion", "anim_pump", "new_pump_thresh"), "new_pump_thresh");
    check_real(pumping.blend_out, L("anim_motion", "anim_pump", "pump_blendout"), "pump_blendout");

    const auto bump = riding::load_bump_settings(data);
    check_real(bump.scale_x_acc, L("anim_motion", "bumps", "scale_x_acc"), "scale_x_acc");
    check_real(bump.min_bump_mag, L("anim_motion", "bumps", "min_bump_mag"), "min_bump_mag");
    check_real(bump.max_bump_mag, L("anim_motion", "bumps", "max_bump_mag"), "max_bump_mag");
    check_real(bump.min_bump_blend_value, L("anim_motion", "bumps", "min_bump_blend_value"), "min_bump_blend_value");

    const auto kickturn = riding::load_kickturn_settings(data);
    check_graph(kickturn.spin, L("anim_motion", "kickturn", "kickturn_spin"), 4, 12, "kickturn_spin");
    check_graph(kickturn.height, L("anim_motion", "kickturn", "kickturn_balance"), 4, 12, "kickturn_balance");

    const auto manual = riding::load_manual_settings(data);
    check_graph(manual.balance, L("anim_motion", "manual", "manual_balance"), 0, 8, "manual_balance");
    check_real(manual.velocity_limit, L("anim_motion", "manual", "manual_clamp_vel"), "manual_clamp_vel");
    check_real(manual.acceleration_limit, L("anim_motion", "manual", "manual_clamp_acc"), "manual_clamp_acc");
    std::printf("riding settings: 7 loaders read from db.big and matched the reference listing\n");
}

// ---------------------------------------------------------------- stock graph (data-gated)
using Predicate = std::function<bool(const motion::MotionOperation&)>;
std::optional<std::size_t> find_behavior(const motion::MotionHost& host, const Predicate& predicate) {
    for (std::size_t b = 0; b < host.remap.behaviors.size(); ++b)
        if (predicate(host.operations[host.remap.behaviors[b]])) return b;
    return std::nullopt;
}
template <class T>
std::optional<std::size_t> find_behavior_of(const motion::MotionHost& host) {
    return find_behavior(host, [](const motion::MotionOperation& op) { return std::holds_alternative<T>(op); });
}
template <class T>
const T& operation_of(const motion::MotionHost& host, std::size_t behavior) {
    return std::get<T>(host.operations[host.remap.behaviors[behavior]]);
}

void set_turning_stock_test(motion::MotionHost& host, const graph::Frame& frame) {
    const auto b = find_behavior_of<motion::op::SetTurning>(host);
    check(b.has_value(), "stock graph has SetTurning");
    if (!b) return;
    const auto& names = operation_of<motion::op::SetTurning>(host, *b).names;
    host.allocate(*b, frame);
    host.physical.reset();
    check(thrown([&] { host.execute(*b, frame, motion::update_phase); }) ==
              "SetTurning requires actual PhysOutAnimation and stance outputs",
          "SetTurning requires PhysOutAnimation");
    motion::MotionPhysical physical;
    physical.turning = {0.25f, -0.4f, 0.6f, 0.3f, 0.7f, 6.5f};
    host.physical = physical;
    for (const bool fakie : {false, true}) {
        const bool right = !fakie;
        host.slide_latch.reset();
        host.animation.motion_intents.clear();
        host.animation.skater_animation_flags = static_cast<std::uint32_t>(fakie) << 29;
        host.execute(*b, frame, motion::begin_phase);
        auto* state = std::get_if<riding::turning::State>(&host.instance(*b));
        check(state && state->mode == 2 && state->elapsed == 0.f && state->smoothed == 0.f, "SetTurning Begin enter()");
        // The slide handlers' authored candidate/start bits (motion_slide.rs).
        host.slide_latch.set_candidate_enabled(true);
        host.slide_latch.set_start(right, true);
        host.animation.motion_intents.insert(fakie ? "LeftSlide" : "RightSlide", fakie ? -0.7f : 0.7f);
        // Reference replica of this update over copies of the same owners.
        input::set_turning::State expected_state{state->elapsed, state->smoothed, state->mode};
        auto expected_latch = host.slide_latch;
        std::vector<std::pair<input::set_turning::Attribute, float>> expected;
        input::set_turning::update(expected_state, expected_latch, physical.turning, {fakie, false}, frame.dt,
                                   *host.settings.turning,
                                   {std::nullopt, host.animation.motion_intent("LeftSlide"), host.animation.motion_intent("RightSlide")},
                                   [&](input::set_turning::Attribute a, float v) { expected.emplace_back(a, v); });
        host.animation.apply_parameters();
        host.animation.begin_graph_update();
        host.execute(*b, frame, motion::update_phase);
        check(state->mode == static_cast<std::uint32_t>(right) && state->mode == expected_state.mode &&
                  word(state->smoothed) == word(expected_state.smoothed) && state->elapsed == frame.dt,
              "SetTurning enters the started slide side");
        check(host.slide_latch.captured_fakie() == fakie && host.slide_latch == expected_latch, "SetTurning captures stance");
        bool parameters = expected.size() == 7;
        for (std::size_t i = 0; parameters && i < 5; ++i)
            parameters = host.animation.pending_parameter(names[i]) == expected[i].second;
        check(parameters, "SetTurning writes Angle/Direction/Quickness/Speed/Holding parameters");
        check(packet(host.animation, "Turn") == host.settings.turning->override_turn &&
                  expected.size() == 7 && packet(host.animation, "Turn") == expected[5].second,
              "SetTurning Turn packet uses the override turn");
        const float slide = fakie ? 1.f - 0.7f : 0.7f;
        check(packet(host.animation, "Slide") == slide && expected[6].second == slide, "SetTurning Slide packet");
        // Current stance changes after entry; the captured side remains authoritative.
        host.animation.skater_animation_flags = static_cast<std::uint32_t>(!fakie) << 29;
        host.execute(*b, frame, motion::update_phase);
        check(host.slide_latch.captured_fakie() == fakie && state->mode == static_cast<std::uint32_t>(right),
              "SetTurning keeps the captured stance");
        host.slide_latch.set_end(right, true);
        host.execute(*b, frame, motion::update_phase);
        check(state->mode == 2 && state->elapsed == frame.dt, "SetTurning leaves the slide on its end bit");
        host.execute(*b, frame, motion::end_phase);
    }
    host.slide_latch.reset();
    host.animation.motion_intents.clear();
    host.animation.skater_animation_flags = 0u;
}

void crouching_stock_test(motion::MotionHost& host, const graph::Frame& frame) {
    const auto b = find_behavior_of<motion::op::Crouching>(host);
    check(b.has_value(), "stock graph has Crouching");
    if (!b) return;
    const auto name = operation_of<motion::op::Crouching>(host, *b).name;
    host.allocate(*b, frame);
    host.crouching_physical.reset();
    check(thrown([&] { host.execute(*b, frame, motion::update_phase); }) == "Crouching updated before Begin",
          "Crouching Update before Begin");
    check(thrown([&] { host.execute(*b, frame, motion::begin_phase); }) == "Crouching Begin requires real physical height and speed",
          "Crouching Begin requires physical");
    const auto& settings = *host.settings.crouching;
    core::crouching::Physical begin;
    begin.body_164 = 3.f;
    begin.minimum_crouch_528 = 0.05f;
    begin.animation_height_72 = 0.85f;
    host.crouching_physical = begin;
    host.execute(*b, frame, motion::begin_phase);
    auto expected = core::crouching::State::begin(begin, settings);
    bool ok = true;
    for (std::uint32_t i = 0; i < 24; ++i) {
        const auto p = crouching_trace_physical(i);
        const auto intents = crouching_trace_intents(i);
        host.crouching_physical = p;
        host.is_power_sliding = intents.motion_flag_108;
        host.animation.motion_intents.clear();
        if (intents.auto_pump_angle) host.animation.motion_intents.insert("AutoPumpAngle", *intents.auto_pump_angle);
        if (intents.auto_pump_magnitude) host.animation.motion_intents.insert("AutoPumpMag", *intents.auto_pump_magnitude);
        if (intents.crouch) host.animation.motion_intents.insert("Crouch", *intents.crouch);
        if (intents.hard_turn_crouch) host.animation.motion_intents.insert("HardTurnCrouch", *intents.hard_turn_crouch);
        if (intents.manual) host.animation.motion_intents.insert("Manual", *intents.manual);
        host.animation.begin_graph_update();
        host.execute(*b, frame, motion::update_phase);
        const auto out = expected.update(p, intents, frame.dt, settings);
        ok = ok && host.animation.pending_parameter(name) == out.height &&
             packet(host.animation, "NewAutoPump").has_value() == out.new_auto_pump &&
             packet(host.animation, "PlayerControlledPump").has_value() == out.player_controlled_pump;
    }
    check(ok, "Crouching Update matches skate-core crouching with stock settings");
    host.is_power_sliding = false;
    host.animation.motion_intents.clear();
    host.crouching_physical.reset();
    check(thrown([&] { host.execute(*b, frame, motion::update_phase); }) == "Crouching requires actual physical outputs",
          "Crouching Update requires physical");
}

void body_tilt_stock_test(motion::MotionHost& host, const graph::Frame& frame) {
    const auto b = find_behavior_of<motion::op::SettingBodyTilt>(host);
    check(b.has_value(), "stock graph has SettingBodyTilt");
    if (!b) return;
    const auto name = operation_of<motion::op::SettingBodyTilt>(host, *b).name;
    host.allocate(*b, frame);
    host.body_tilt_physical.reset();
    host.applying_body_tilt = false;
    host.animation.apply_parameters();
    host.execute(*b, frame, motion::update_phase); // disabled: reads nothing
    check(!host.animation.pending_parameter(name), "SettingBodyTilt disabled emits nothing");
    host.applying_body_tilt = true;
    check(thrown([&] { host.execute(*b, frame, motion::update_phase); }) == "SettingBodyTilt needs actual PhysOut tilt and spin",
          "SettingBodyTilt requires physical");
    core::body_tilt::State expected;
    bool ok = true;
    for (std::uint32_t i = 0; i < 12; ++i) {
        core::body_tilt::Physical p{static_cast<float>(i % 6) * 0.3f - 0.75f, static_cast<float>(i % 7) * 0.8f - 2.4f,
                                    i % 3 == 0 ? 2u : 1u};
        host.body_tilt_physical = p;
        host.applying_body_tilt = i % 5 != 4;
        host.execute(*b, frame, motion::update_phase);
        if (host.applying_body_tilt) {
            const auto v = expected.update(true, *host.playback_context.is_mirrored, p, *host.settings.body_tilt);
            ok = ok && v && host.animation.pending_parameter(name) == *v;
        } else {
            expected.disable();
        }
    }
    check(ok, "SettingBodyTilt matches skate-core body_tilt with stock settings");
    host.applying_body_tilt = false;
}

void pumping_stock_test(motion::MotionHost& host, const graph::Frame& frame) {
    const auto b = find_behavior_of<motion::op::Pumping>(host);
    check(b.has_value(), "stock graph has Pumping");
    if (!b) return;
    host.allocate(*b, frame);
    host.allow_pumping = true;
    host.pumping_acceleration.reset();
    check(thrown([&] { host.execute(*b, frame, motion::update_phase); }) == "Pumping requires actual ground pumping acceleration",
          "Pumping requires acceleration");
    host.allow_pumping = false;
    host.execute(*b, frame, motion::update_phase); // DisallowPumping latch: no read
    host.allow_pumping = true;
    const auto& settings = *host.settings.pumping;
    host.pumping_acceleration = settings.maximum_physics_pump;
    bool started = false;
    for (int i = 0; i < 120 && !started; ++i) {
        host.execute(*b, frame, motion::update_phase);
        started = host.animation.channels.has("PUMP0");
    }
    check(started, "Pumping starts PUMP0 with B_PUMP at full physics pump");
    check(host.animation.channels.can_transition("PUMP0", false), "PUMP0 is not ending before End");
    host.execute(*b, frame, motion::end_phase);
    // EndChannelPrematurely: the blend-out clock runs from the next advance.
    host.animation.channels.advance(frame.dt, 0.f);
    check(host.animation.channels.has("PUMP0") && !host.animation.channels.can_transition("PUMP0", false),
          "Pumping End ends the PUMP channels");
    host.pumping_acceleration.reset();
}

void riding_fakie_stock_test(motion::MotionHost& host, const graph::Frame& frame) {
    const auto b = find_behavior_of<motion::op::UpdateRidingFakie>(host);
    check(b.has_value(), "stock graph has UpdateRidingFakie");
    if (!b) return;
    const auto settings = operation_of<motion::op::UpdateRidingFakie>(host, *b).settings;
    host.allocate(*b, frame);
    host.fakie_physical.reset();
    check(thrown([&] { host.execute(*b, frame, motion::update_phase); }) == "UpdateRidingFakie requires actual physical outputs",
          "UpdateRidingFakie requires physical");
    host.execute(*b, frame, motion::begin_phase); // Begin/End have no effect
    core::riding_fakie::Physical p;
    p.category = 1;
    p.board_axis = {0.f, 0.f, 1.f, 0.f};
    p.deck_velocity = {0.f, 0.f, -(settings.high_speed + 1.f), 0.f};
    p.ground_projected_speed = settings.high_speed + 1.f;
    host.fakie_physical = p;
    host.flags.doing_trick = false;
    host.animation.skater_animation_flags = 0u;
    core::riding_fakie::State expected;
    bool ok = true, fakie = false;
    for (int i = 0; i < 600 && ok; ++i) {
        host.execute(*b, frame, motion::update_phase);
        const auto r = expected.update(p, frame.dt, settings);
        const bool bit = (*host.animation.skater_animation_flags & 0x20000000u) != 0;
        ok = r.has_value() && bit == *r;
        fakie = bit;
    }
    check(ok && fakie, "UpdateRidingFakie sets SkaterAnim bit 29 after the teleport delay");
    host.flags.doing_trick = true; // allowed fails on a riding category: flag untouched
    host.execute(*b, frame, motion::update_phase);
    check((*host.animation.skater_animation_flags & 0x20000000u) != 0, "UpdateRidingFakie preserves the flag during tricks");
    host.flags.doing_trick = false;
    host.fakie_physical.reset();
    host.animation.skater_animation_flags = 0u;
}

void fakie_head_stock_test(motion::MotionHost& host, const graph::Frame& frame) {
    const auto b = find_behavior_of<motion::op::FakieHeadChannel>(host);
    check(b.has_value(), "stock graph has FakieHeadChannel");
    if (!b) return;
    host.allocate(*b, frame);
    host.animation.skater_animation_flags.reset();
    check(thrown([&] { host.execute(*b, frame, motion::update_phase); }) == "FakieHeadChannel requires actual animation flags",
          "FakieHeadChannel requires flags");
    host.animation.skater_animation_flags = 0x20000000u;
    host.flags.manualing = false;
    host.is_power_sliding = false;
    host.execute(*b, frame, motion::update_phase);
    check(host.animation.channels.has("fakie") && host.animation.pending_parameter(encode_name("torso")) == 0.5f,
          "FakieHeadChannel starts B_FAKIE_CHANNEL and writes torso");
    host.animation.skater_animation_flags = 0u;
    host.execute(*b, frame, motion::update_phase);
}

void kickturn_stock_test(motion::MotionHost& host, const graph::Frame& frame) {
    const auto b = find_behavior(host, [](const motion::MotionOperation& op) {
        const auto* k = std::get_if<riding::kickturn::Operation>(&op);
        return k && k->kind == riding::kickturn::Operation::Kind::Steering;
    });
    check(b.has_value(), "stock graph has KickTurnSteering");
    if (!b) return;
    const auto parameters = operation_of<riding::kickturn::Operation>(host, *b).parameters;
    host.allocate(*b, frame);
    host.execute(*b, frame, motion::begin_phase);
    host.animation.motion_intents.clear();
    host.animation.motion_intents.insert("KickTurn", 0.6f);
    host.animation.begin_graph_update();
    host.execute(*b, frame, motion::update_phase);
    core::kickturn::State expected;
    expected.begin(*host.settings.kickturn);
    expected.capture_animation_length(host.animation.current_length());
    const auto out = expected.update(frame.dt, 0.6f, parameters, *host.settings.kickturn);
    check(packet(host.animation, "Balance") == out.balance && packet(host.animation, "Spin") == out.spin,
          "KickTurnSteering publishes the skate-core output with stock curves");
    host.execute(*b, frame, motion::end_phase);
    host.animation.motion_intents.clear();
}

void conditions_stock_test(motion::MotionHost& host) {
    std::map<riding::MotionRidingCondition::Kind, std::size_t> seen;
    bool ok = true;
    riding::RidingConditionInputs inputs;
    inputs.com_velocity = {1.5f, -2.f, 3.25f, 0.f};
    inputs.skeleton_x = {0.6f, 0.f, 0.8f, 0.f};
    inputs.skeleton_z = {-0.8f, 0.f, 0.6f, 0.f};
    for (const auto& operation : host.operations) {
        const auto* leaf = std::get_if<motion::op::Condition>(&operation);
        const auto* c = leaf ? std::get_if<riding::MotionRidingCondition>(&leaf->condition) : nullptr;
        if (!c || c->kind == riding::MotionRidingCondition::Kind::Random) continue;
        ++seen[c->kind];
        host.riding_conditions.reset();
        ok = ok && thrown([&] { riding::evaluate(*c, host); }) == "MotionGraph requires the actual COM and slope publication";
        for (const float up : {1.f, 0.9f, 0.5f, 0.f, -0.3f}) {
            inputs.skate_up_y = up;
            inputs.surface_up_y = up * 0.5f;
            host.riding_conditions = inputs;
            float value = 0.f;
            switch (c->kind) {
            case riding::MotionRidingCondition::Kind::ComVelocity: {
                namespace bmo = core::board_motion_output;
                const bmo::Vector3 v{inputs.com_velocity[0], inputs.com_velocity[1], inputs.com_velocity[2]};
                switch (c->axis) {
                case riding::VelocityAxis::X: value = bmo::dot(v, {0.6f, 0.f, 0.8f}); break;
                case riding::VelocityAxis::Y: value = v[1]; break;
                case riding::VelocityAxis::Z: value = bmo::dot(v, {-0.8f, 0.f, 0.6f}); break;
                case riding::VelocityAxis::All: value = bmo::length(v); break;
                }
                break;
            }
            case riding::MotionRidingCondition::Kind::SkateSlope:
                value = 90.f - action::native_asin(inputs.skate_up_y) * bits(0x42652ee1u);
                break;
            case riding::MotionRidingCondition::Kind::SurfaceSlope:
                value = 90.f - action::native_asin(inputs.surface_up_y) * bits(0x42652ee1u);
                break;
            case riding::MotionRidingCondition::Kind::Random: break;
            }
            ok = ok && riding::evaluate(*c, host) == c->numeric.matches(value);
        }
    }
    check(ok, "riding conditions evaluate the reference values on the stock leaves");
    std::printf("riding conditions on the stock graph: ComVelCompare %zu, SkateSlope %zu, SurfaceSlope %zu\n",
                seen[riding::MotionRidingCondition::Kind::ComVelocity], seen[riding::MotionRidingCondition::Kind::SkateSlope],
                seen[riding::MotionRidingCondition::Kind::SurfaceSlope]);
    host.riding_conditions.reset();
}

bool finite(const Pose& pose) {
    if (pose.empty()) return false;
    for (const auto& bone : pose)
        for (const auto* lane : {&bone.scale, &bone.rotation, &bone.translation})
            for (const float v : *lane)
                if (!std::isfinite(v)) return false;
    return true;
}

// graph_host/tests/motion_bump.rs stock_bump_crash_regression, host part.
void bump_stock_test(motion::MotionHost& host, const StockAnimation& stock, const graph::Frame& frame) {
    check(host.remap.behaviors.size() > 3624, "stock graph has behaviours 3623/3624");
    if (host.remap.behaviors.size() <= 3624) return;
    const auto* play = std::get_if<PlayAnimation>(&host.operations[host.remap.behaviors[3623]]);
    std::string upper = play ? play->animation : "";
    for (auto& ch : upper) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    check(upper == "B_BUMP", "behaviour 3623 plays B_BUMP");
    const auto* bump = std::get_if<motion::op::SetBumpCoefficients>(&host.operations[host.remap.behaviors[3624]]);
    check(bump && bump->x == encode_name("BUMPX") && bump->y == encode_name("BUMPY"),
          "behaviour 3624 is SetBumpCoefficients(BUMPX, BUMPY)");
    if (!play || !bump) return;
    host.animation.set_hierarchy(stock.frames().bone_names, stock.frames().mirror_indices);
    const PoseEvaluator evaluator(stock);
    const Evaluation evaluation{0.01f, true};
    std::array<std::array<float, 2>, 2> written{};
    for (const bool mirrored : {false, true}) {
        host.animation.reset_from_stock();
        host.animation.skater_animation_flags = mirrored ? 0x40000000u : 0u;
        host.bump_acceleration = std::array<float, 4>{150.f, 0.f, -150.f, 0.f};
        host.allocate(3623, frame);
        host.allocate(3624, frame);
        host.execute(3623, frame, motion::begin_phase);
        host.execute(3624, frame, motion::begin_phase);
        const auto expected = riding::bump::coefficients(*host.settings.bump, *host.bump_acceleration, mirrored);
        const auto x = host.animation.pending_parameter(bump->x), y = host.animation.pending_parameter(bump->y);
        check(x == expected[0] && y == expected[1], "SetBumpCoefficients Begin writes BUMPX/BUMPY");
        written[mirrored ? 1 : 0] = {x.value_or(0.f), y.value_or(0.f)};
        host.animation.apply_parameters();
        host.animation.advance(1.f / 60.f, 0.f);
        host.animation.refresh_tree_attributes();
        check(finite(evaluator.evaluate(host.animation.evaluate_pose(evaluation))), "B_BUMP pose finite");
        // Update/End must not recapture the impact.
        host.bump_acceleration.reset();
        host.execute(3624, frame, motion::update_phase);
        host.execute(3624, frame, motion::end_phase);
        check(!host.animation.pending_parameter(bump->x), "SetBumpCoefficients Update/End write nothing");
    }
    check(written[1][0] == -written[0][0] && written[1][1] == -written[0][1], "SetBumpCoefficients mirrored stance negates");
    check(thrown([&] { host.execute(3624, frame, motion::begin_phase); }) == "SetBumpCoefficients requires completed acceleration",
          "SetBumpCoefficients requires acceleration");
    std::printf("Bump regression: behaviours 3623/3624 in both stances\n");
}

void stock_graph_tests(const std::filesystem::path& root, const std::filesystem::path& game_data) {
    const auto graph_path = root / "private" / "stock" / "data" / "state" / "MotionGraph_OnBoard.stategraph";
    const auto db = game_data / "big" / "db.big";
    if (!std::filesystem::exists(graph_path) || !std::filesystem::exists(root / "private" / "stock" / "data" / "anim" / "OnBoard.abin") ||
        !std::filesystem::exists(db)) {
        std::printf("skip stock graph: needs the stock graph, banks and %s\n", db.string().c_str());
        return;
    }
    const auto data = StockCollections::load(db);
    motion::MotionSettings settings;
    settings.turning = riding::load_turning_settings(data);
    settings.crouching = riding::load_crouching_settings(data);
    settings.body_tilt = riding::load_body_tilt_settings(data);
    settings.pumping = riding::load_pumping_settings(data);
    settings.bump = riding::load_bump_settings(data);
    settings.kickturn = riding::load_kickturn_settings(data);
    settings.manual = riding::load_manual_settings(data);
    const StockAnimation stock(root);
    const auto loaded = graph::load_graph(graph_path);
    PlaybackContext context;
    context.is_switch = false;
    context.is_mirrored = false;
    context.board_available = true;
    auto host = motion::MotionHost::from_graph(loaded, settings, std::make_shared<const AnimationMetadata>(stock.metadata()), context);
    host.animation.skater_animation_flags = 0u;
    const graph::Frame frame{1.f / 60.f, std::nullopt, std::nullopt, {}};
    bump_stock_test(host, stock, frame); // also selects a current tree for KickTurn
    set_turning_stock_test(host, frame);
    crouching_stock_test(host, frame);
    body_tilt_stock_test(host, frame);
    pumping_stock_test(host, frame);
    riding_fakie_stock_test(host, frame);
    fakie_head_stock_test(host, frame);
    kickturn_stock_test(host, frame);
    conditions_stock_test(host);
}

} // namespace

int main(int argc, char** argv) {
    try {
        bump_tests();
        kickturn_tests();
        manual_tests();
        board_motion_output_tests();
        reference_trace_tests();
        kickturn_execute_tests();
        fakie_head_tests();
        const std::filesystem::path root = argc > 1 ? argv[1] : "";
        const std::filesystem::path game_data = argc > 2 ? argv[2] : "";
        const std::filesystem::path listing =
            argc > 3 ? std::filesystem::path(argv[3])
                     : std::filesystem::path(__FILE__).parent_path() / ".." / ".." / ".." / "research" / "private" / "anim-collections" /
                           "collections.tsv";
        settings_tests(game_data, listing);
        stock_graph_tests(root, game_data);
    } catch (const std::exception& error) {
        std::printf("FAIL exception: %s\n", error.what());
        return 1;
    }
    if (failures) {
        std::printf("%d failures\n", failures);
        return 1;
    }
    std::printf("anim motion family riding: all passed\n");
    return 0;
}
