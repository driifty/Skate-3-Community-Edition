// Tricks + landing + native + intent filter + stock gameplay family tests
// (skate-game graph_host motion_tricks.rs, motion_landing*.rs, motion_native.rs,
// motion_intent_filter.rs / motion_filter_execute.rs, motion_stock_*.rs and the
// skate-core intent_filter / landing_quality helpers).
//
// Ported Rust tests (expected values kept exactly):
//   skate-core animation/intent_filter/tests.rs (all five);
//   skate-game motion_stock_conditions/tests.rs (enough_distance; the stock
//   stop-clip query, run on the stock banks because the C++ metadata has no
//   JSON constructor);
//   skate-core tests/manual_input_animation.rs (animation part, driven through
//   the stock SetManualAngle node);
//   skate-game graph_host/tests/motion_tricks.rs (stock 360-flip pipeline; the
//   reference file is stale and not compiled there: its score assertion is
//   adapted to ScorePacket::trick_names and the riding manual-out-timer
//   preamble, another family, is left out);
//   skate-game graph_host/tests/motion_board_adjust.rs (stock intent filters).
// Parity digests: FNV-1a over deterministic sweeps, produced by an external
// Cargo harness that depends read-only on the reference skate-core
// (landing_quality, intent_filter) and on a verbatim copy of the pub(super)
// select_grab_score. Inputs and curves are synthetic (no game data).
//
// Usage: skate3_anim_motion_family_tricks ASSET_ROOT GAME_DATA_DIR. Stock-data
// sections are skipped (reported) when the data is absent.
#include "skate3/anim/core/intent_filter.hpp"
#include "skate3/anim/core/landing_quality.hpp"
#include "skate3/anim/motion_host.hpp"
#include "skate3/anim/stock_animation.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>

using namespace skate3::anim;
namespace fs = std::filesystem;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAIL %s\n", what.c_str());
        ++failures;
    }
}
template <class F>
std::string error_of(F&& f) {
    try {
        f();
    } catch (const std::runtime_error& error) {
        return error.what();
    }
    return {};
}
float bits(std::uint32_t word) { return std::bit_cast<float>(word); }

// The harness generator (xorshift32) and digest (FNV-1a over 32-bit words).
struct Rng {
    std::uint32_t state;
    std::uint32_t next() {
        std::uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }
    float unit() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }
    float range(float a, float b) {
        const float t = unit();
        return a + (b - a) * t;
    }
    bool chance(std::uint32_t n) { return next() % n == 0; }
};
struct Digest {
    std::uint64_t value{0xcbf29ce484222325ull};
    void word(std::uint32_t w) {
        value ^= w;
        value *= 0x100000001b3ull;
    }
    void f(float v) { word(std::bit_cast<std::uint32_t>(v)); }
};

TreeFactory no_trees() {
    return [](const std::string& name, std::span<const std::pair<AttributeName, AttributeName>>) -> PlaybackTree {
        throw MissingAnimation("no tree " + name);
    };
}

bool has_construction(const MotionAnimation& animation, std::string_view key, std::string_view value) {
    const auto k = encode_name(key);
    const auto v = encode_name(value);
    return std::any_of(animation.construction_values.begin(), animation.construction_values.end(),
                       [&](const auto& e) { return e.first == k && e.second == v; });
}
bool has_construction_key(const MotionAnimation& animation, std::string_view key) {
    const auto k = encode_name(key);
    return std::any_of(animation.construction_values.begin(), animation.construction_values.end(),
                       [&](const auto& e) { return e.first == k; });
}

// ---------------------------------------------------------------- skate-core intent_filter/tests.rs
core::intent_filter::Settings filter_settings() {
    core::intent_filter::Settings s;
    s.starting_value = 0.0f;
    s.default_value = 0.0f;
    s.scale = 1.0f;
    s.filters = {0, 0, 0, 0};
    s.ramp_time = std::nullopt;
    s.blend_rising = 0.5f;
    s.blend_falling = 0.25f;
    s.blend_out = 0.125f;
    s.clamp_velocity = std::nullopt;
    s.clamp_acceleration = std::nullopt;
    return s;
}

void intent_filter_tests() {
    using namespace core::intent_filter;
    { // starting_value_bypasses_scale_and_filters_and_reentry_resets_history
        State s{4.0f, 9.0f, 7.0f};
        auto p = filter_settings();
        p.starting_value = 2.0f;
        p.scale = 3.0f;
        p.filters = {1, 1, 1, 1};
        check(begin(s, p) == 2.0f, "filter begin publishes startingValue");
        check(s.elapsed == 0.0f && s.previous_delta == 0.0f, "filter begin resets history");
    }
    { // missing_input_uses_blend_out_without_ramp_and_zero_is_present
        auto p = filter_settings();
        p.ramp_time = 8.0f;
        State s{};
        s.value = 1.0f;
        check(update(s, p, std::nullopt, 1.0f, {false, false}) == 0.875f, "missing input uses blendOut");
        s = State{};
        s.value = 1.0f;
        check(update(s, p, 0.0f, 1.0f, {false, false}) == 0.96875f, "zero input is present and ramps");
    }
    { // acceleration_precedes_velocity_and_limits_are_not_scaled_by_dt
        auto p = filter_settings();
        p.blend_rising = 1.0f;
        p.clamp_acceleration = 0.25f;
        p.clamp_velocity = 0.125f;
        State s{};
        check(update(s, p, 4.0f, 0.0f, {false, false}) == 0.125f, "acceleration/velocity limit 1");
        check(update(s, p, 4.0f, 3.0f, {false, false}) == 0.25f, "acceleration/velocity limit 2");
        check(update(s, p, -4.0f, 0.0f, {false, false}) == 0.125f, "acceleration/velocity limit 3");
    }
    { // scale_and_ordered_filters_use_live_stance
        auto p = filter_settings();
        p.blend_rising = 1.0f;
        p.blend_falling = 1.0f;
        p.scale = 2.0f;
        p.filters = {1, 2, 3, 1};
        State s{};
        check(update(s, p, 0.125f, 0.0f, {false, false}) == 0.25f, "ordered filters without stance");
        check(update(s, p, 0.125f, 0.0f, {true, true}) == -0.75f, "ordered filters with live stance");
    }
    { // ramp_has_native_endpoint_and_signed_bit_ordering
        check(ramp(0.0f, 2.0f) == 0.0f, "ramp(0,2)");
        check(ramp(0.5f, 2.0f) == 0.25f, "ramp(0.5,2)");
        check(ramp(2.0f, 2.0f) == 1.0f, "ramp(2,2)");
        check(ramp(3.0f, 2.0f) == 1.0f, "ramp(3,2)");
        check(ramp(-1.0f, 2.0f) == 0.0f, "ramp(-1,2)");
        check(ramp(0.0f, 0.0f) == 0.0f, "ramp(0,0)");
        check(ramp(1.0f, 0.0f) == 1.0f, "ramp(1,0)");
    }
}

void intent_filter_parity() {
    using namespace core::intent_filter;
    Rng rng{0x9e3779b9u};
    Digest d;
    for (int i = 0; i < 1000; ++i) {
        Settings s;
        for (auto& filter : s.filters) filter = rng.next() % 9;
        s.starting_value = rng.range(-1.0f, 1.0f);
        s.default_value = rng.range(-1.0f, 1.0f);
        s.scale = rng.range(-2.0f, 2.0f);
        if (rng.chance(2)) s.ramp_time = rng.range(0.0f, 0.5f);
        s.blend_rising = rng.range(0.0f, 1.0f);
        s.blend_falling = rng.range(0.0f, 1.0f);
        if (rng.chance(2)) s.blend_out = rng.range(0.0f, 1.0f);
        if (rng.chance(2)) s.clamp_velocity = rng.range(0.0f, 0.2f);
        if (rng.chance(2)) s.clamp_acceleration = rng.range(0.0f, 0.05f);
        State state{};
        d.f(begin(state, s));
        for (int k = 0; k < 12; ++k) {
            std::optional<float> input;
            if (!rng.chance(4)) input = rng.range(-4.0f, 4.0f);
            const float dt = rng.range(0.0f, 0.05f);
            const bool fakie = rng.chance(2);
            const bool mirrored = rng.chance(2);
            d.f(update(state, s, input, dt, {fakie, mirrored}));
            d.f(state.previous_delta);
            d.f(state.elapsed);
        }
    }
    check(d.value == 0xd812bec6badbd8c8ull, "intent_filter sweep matches the Rust reference digest");
}

// ---------------------------------------------------------------- landing_quality (no Rust unit tests)
void landing_quality_parity() {
    using namespace core::landing_quality;
    Rng rng{0x12345678u};
    Digest d;
    Settings settings;
    settings.twist_spin.x = {0.0f, 0.3f, 0.6f, 1.0f};
    settings.twist_spin.y = {0.0f, 0.2f, 0.7f, 1.0f};
    settings.side_speed.x = {0.0f, 0.25f, 0.5f, 1.0f};
    settings.side_speed.y = {0.1f, 0.4f, 0.6f, 0.9f};
    Output out;
    std::array<std::size_t, 4> kinds{};
    for (int i = 0; i < 4000; ++i) {
        Input input;
        input.previous_filtered_state = rng.chance(4) ? 1u : 0u;
        input.filtered_state = 1u;
        if (rng.chance(5)) input.filtered_state = rng.next() % 3;
        input.ground_normal[0] = rng.range(-0.3f, 0.3f);
        input.ground_normal[1] = rng.range(0.7f, 1.0f);
        input.ground_normal[2] = rng.range(-0.3f, 0.3f);
        input.ground_normal[3] = rng.range(-0.1f, 0.1f);
        input.deck_velocity[0] = rng.range(-12.0f, 12.0f);
        input.deck_velocity[1] = rng.range(-4.0f, 4.0f);
        input.deck_velocity[2] = rng.range(-12.0f, 12.0f);
        input.deck_velocity[3] = rng.range(-1.0f, 1.0f);
        input.reckoning_forward[0] = rng.range(-1.0f, 1.0f);
        input.reckoning_forward[1] = rng.range(-0.2f, 0.2f);
        input.reckoning_forward[2] = rng.range(-1.0f, 1.0f);
        input.reckoning_forward[3] = 0.0f;
        const std::uint32_t mode = rng.next() % 8;
        if (mode == 0) {
            for (auto& v : input.deck_velocity) v = v * 1e-20f;
        } else if (mode == 1) {
            for (auto& v : input.deck_velocity) v = v * 0.05f;
        } else if (mode == 2) {
            input.reckoning_forward = {input.deck_velocity[0], input.deck_velocity[1] * 0.5f, input.deck_velocity[2], 0.0f};
        }
        input.flipped = rng.chance(2);
        if (rng.chance(6)) input.air_spin = rng.range(-0.1f, 0.1f);
        else input.air_spin = rng.range(-12.0f, 12.0f);
        out.update(input, settings);
        d.f(out.landing_adjust_80);
        d.f(out.sideways_speed_84);
        d.f(out.forward_speed_88);
        d.f(out.spin_92);
        d.word(out.landing_type_96);
        d.word(out.landing_data_167 ? 1u : 0u);
        ++kinds[out.landing_type_96 & 3u];
    }
    check(kinds[0] && kinds[1] && kinds[2] && kinds[3], "landing_quality sweep reaches every landing type");
    check(d.value == 0xa9bbd1b3356ec639ull, "landing_quality sweep matches the Rust reference digest");

    // Nonlanding frames preserve every field, including the valid-data latch.
    const Output before = out;
    Input idle;
    idle.previous_filtered_state = 1;
    idle.filtered_state = 1;
    out.update(idle, settings);
    check(out == before, "landing_quality preserves its output outside the landing edge");
}

// ---------------------------------------------------------------- grab score selection 82BBF180
void grab_score_tests() {
    using motion::stock::select_grab_score;
    using Dirs = std::array<std::optional<std::string_view>, 4>;
    const Dirs all{"U", "L", "D", "R"};
    check(select_grab_score("B", all, 0.3f, 0.4f) == "B", "radius 0.5 keeps the base name");
    check(select_grab_score("B", all, 0.0f, 1.0f) == "U", "90 degrees selects up");
    check(select_grab_score("B", all, -1.0f, 0.0f) == "L", "180 degrees selects left");
    check(select_grab_score("B", all, 0.0f, -1.0f) == "D", "270 degrees selects down");
    check(select_grab_score("B", all, 1.0f, 0.0f) == "R", "0 degrees selects right");
    // Absent neighbours widen the windows: up alone spans 359..181 degrees.
    check(select_grab_score("B", Dirs{"U", std::nullopt, std::nullopt, std::nullopt}, 1.0f, 0.0f) == "U",
          "up without right covers 0 degrees");
    check(select_grab_score("B", Dirs{"U", std::nullopt, std::nullopt, std::nullopt}, 0.0f, -1.0f) == "B",
          "an uncovered sector keeps the base name");

    Rng rng{0x0badf00du};
    Digest d;
    const std::array<std::string_view, 5> names{"B", "U", "L", "D", "R"};
    for (int i = 0; i < 20000; ++i) {
        const std::uint32_t mask = rng.next() % 16;
        Dirs directions;
        for (std::size_t k = 0; k < 4; ++k)
            if (mask & (1u << k)) directions[k] = names[k + 1];
        float x, y;
        if (rng.chance(2)) {
            const float first = rng.range(-7.0f, 7.0f);
            const float second = rng.range(0.0f, 1.5f);
            x = second * std::sin(first);
            const float polar_y = second * std::cos(first);
            y = rng.chance(2) ? -polar_y : polar_y;
        } else {
            x = rng.range(-1.5f, 1.5f);
            y = rng.range(-1.5f, 1.5f);
            switch (rng.next() % 6) {
            case 0: y = 0.0f; break;
            case 1: x = 0.0f; break;
            case 2: y = x; break;
            case 3: y = -x; break;
            default: break;
            }
        }
        d.f(x);
        d.f(y);
        const auto selected = select_grab_score("B", directions, x, y);
        d.word(static_cast<std::uint32_t>(std::find(names.begin(), names.end(), selected) - names.begin()));
    }
    check(d.value == 0x49ad52e94277ea5cull, "grab score sweep matches the Rust reference digest");
}

// ---------------------------------------------------------------- motion_stock_conditions/tests.rs
void enough_distance_tests() {
    using motion::stock::enough_distance;
    check(!enough_distance(0.49f, 0.2f), "enough_distance(0.49, 0.2)");
    check(enough_distance(0.5f, 0.2f), "enough_distance(0.5, 0.2)");
    check(enough_distance(0.51f, 0.2f), "enough_distance(0.51, 0.2)");
    check(!enough_distance(0.29f, 0.0f), "enough_distance(0.29, 0.0)");
    check(enough_distance(0.3f, 0.0f), "enough_distance(0.3, 0.0)");
    // Native fcmpu/blt; this leaf does not substitute a finite-value guard.
    check(enough_distance(std::numeric_limits<float>::quiet_NaN(), 0.2f), "enough_distance(NaN, 0.2)");
}

// ---------------------------------------------------------------- motion_landing_execute.rs
void landing_tests() {
    using namespace motion::landing;
    using motion::begin_phase, motion::update_phase, motion::end_phase;
    MotionAnimation animation(no_trees());
    motion::riding::MotionRandom random;
    Flags flags;
    State state;
    const float dt = 0.25f;
    const auto run = [&](Operation::Kind kind, motion::Phase phase, std::optional<Physical> physical = std::nullopt,
                         std::optional<bool> mirrored = std::nullopt) {
        Operation op;
        op.kind = kind;
        op.length = 0.5f;
        op.count = 3;
        execute(op, state, flags, animation, random, physical, mirrored, dt, phase);
    };
    // CA4 flag lifecycles: Begin sets, Update leaves, End clears.
    const std::array<std::pair<Operation::Kind, bool Flags::*>, 4> flag_ops{{
        {Operation::Kind::IsAnticipating, &Flags::anticipating},
        {Operation::Kind::IsLanding, &Flags::landing},
        {Operation::Kind::IsManualing, &Flags::manualing},
        {Operation::Kind::IsDoingTrick, &Flags::doing_trick},
    }};
    for (const auto& [kind, member] : flag_ops) {
        run(kind, begin_phase);
        check(flags.*member, "landing flag set on Begin");
        run(kind, update_phase);
        check(flags.*member, "landing flag kept on Update");
        run(kind, end_phase);
        check(!(flags.*member), "landing flag cleared on End");
    }

    // SetLandingData requires both publications; Begin stores the height.
    check(error_of([&] { run(Operation::Kind::SetLandingData, begin_phase, std::nullopt, false); }) ==
              "SetLandingData requires actual landing publication",
          "SetLandingData without the landing publication");
    const Physical physical{1.25f, 0.5f, 2u, 3.0f};
    check(error_of([&] { run(Operation::Kind::SetLandingData, begin_phase, physical, std::nullopt); }) ==
              "SetLandingData requires animation stance",
          "SetLandingData without the animation stance");
    state = State{};
    run(Operation::Kind::SetLandingData, begin_phase, physical, true);
    check(state.value == 1.25f, "SetLandingData Begin stores the landing height");
    run(Operation::Kind::SetLandingData, update_phase);
    run(Operation::Kind::SetLandingData, end_phase);
    check(state.value == 1.25f, "SetLandingData Update/End keep the height");

    // DisableTricks: strict comparison against the countdown.
    state = State{};
    run(Operation::Kind::DisableTricks, begin_phase);
    check(!flags.tricks_allowed && state.value == 0.5f && !state.complete, "DisableTricks Begin");
    run(Operation::Kind::DisableTricks, update_phase);
    run(Operation::Kind::DisableTricks, update_phase);
    check(!flags.tricks_allowed && state.value == 0.0f, "DisableTricks reaching zero is not yet complete");
    run(Operation::Kind::DisableTricks, update_phase);
    check(flags.tricks_allowed && state.complete && state.value == -0.25f, "DisableTricks completes below zero");
    flags.tricks_allowed = false;
    run(Operation::Kind::DisableTricks, update_phase);
    check(!flags.tricks_allowed && state.value == -0.25f, "DisableTricks stops counting once complete");
    run(Operation::Kind::DisableTricks, end_phase);
    check(flags.tricks_allowed, "DisableTricks End re-enables unconditionally");

    // ChooseRandomLanding: the first draw of the seeded generator is 0x559A51ED
    // (82970628 over 821642B0), 1436176877 % 3 == 2.
    {
        Operation bad;
        bad.kind = Operation::Kind::ChooseRandomLanding;
        bad.count = 0;
        check(error_of([&] { execute(bad, state, flags, animation, random, std::nullopt, std::nullopt, dt, begin_phase); }) ==
                  "ChooseRandomLanding requires numlandings > 0",
              "ChooseRandomLanding rejects a nonpositive count before drawing");
    }
    run(Operation::Kind::ChooseRandomLanding, begin_phase);
    check(has_construction(animation, "Random", "2"), "ChooseRandomLanding Begin selects Random=2 from the first draw");
    run(Operation::Kind::ChooseRandomLanding, update_phase);
    check(has_construction(animation, "Random", "2"), "ChooseRandomLanding Update is empty");
    run(Operation::Kind::ChooseRandomLanding, end_phase);
    check(!has_construction_key(animation, "Random"), "ChooseRandomLanding End erases the key");
}

// ---------------------------------------------------------------- motion_native.rs LandingData
void store_landing_data_tests() {
    using namespace motion::native;
    LandingData state;
    motion::riding::RidingState riding;
    riding.last_good_landing_velocity = 5.0f;
    Physical p{};
    p.system_up = {0.0f, 1.0f, 0.0f, 0.0f};
    p.centre_of_mass_velocity = {0.0f, -3.0f, 0.0f, 7.0f}; // lane 3 is not part of dot3
    store_landing_data(state, 2, p, riding);
    check(riding.last_good_landing_velocity == 3.0f && state.was_air && state.previous_velocity == -3.0f,
          "StoreLandingData air entry clears, then stores the descending speed");
    p.centre_of_mass_velocity = {0.0f, -2.0f, 0.0f, 0.0f};
    store_landing_data(state, 2, p, riding);
    check(riding.last_good_landing_velocity == 3.0f && state.previous_velocity == -2.0f,
          "StoreLandingData keeps the value while descent slows");
    p.centre_of_mass_velocity = {1.0f, -4.0f, 0.0f, 0.0f};
    store_landing_data(state, 0, p, riding);
    check(riding.last_good_landing_velocity == 4.0f && !state.was_air, "StoreLandingData stores a faster descent");
    p.centre_of_mass_velocity = {0.0f, 1.0f, 0.0f, 0.0f};
    store_landing_data(state, 2, p, riding);
    check(riding.last_good_landing_velocity == 0.0f && state.was_air && state.previous_velocity == 1.0f,
          "StoreLandingData air re-entry clears the velocity");
}

// ---------------------------------------------------------------- stock graph sections
struct Stock {
    graph::LoadedGraph graph;
    std::shared_ptr<const StockAnimation> animation;
    std::optional<StockCollections> collections;
};

motion::MotionHost make_host(const Stock& stock, motion::MotionSettings settings) {
    PlaybackContext context;
    context.is_switch = false;
    context.is_mirrored = false;
    context.board_available = true;
    context.pro_skater = encode_name("");
    auto host = motion::MotionHost::from_graph(stock.graph, std::move(settings),
                                               std::make_shared<const AnimationMetadata>(stock.animation->metadata()), context);
    host.animation.set_hierarchy(stock.animation->frames().bone_names, stock.animation->frames().mirror_indices);
    return host;
}

template <class P>
std::optional<std::size_t> find_behavior(const motion::MotionHost& host, P predicate) {
    for (std::size_t b = 0; b < host.remap.behaviors.size(); ++b)
        if (predicate(host.operations[host.remap.behaviors[b]])) return b;
    return std::nullopt;
}

bool pose_finite(const Pose& pose) {
    for (const auto& bone : pose) {
        for (const float v : bone.rotation)
            if (!std::isfinite(v)) return false;
        for (const float v : bone.translation)
            if (!std::isfinite(v)) return false;
    }
    return true;
}

// motion_manual.rs settings (anim_motion/manual).
motion::riding::manual::Settings stock_manual_settings(const StockCollections& data) {
    const auto words = data.words<16>("anim_motion", "manual", "manual_balance");
    motion::riding::manual::Settings settings;
    for (std::size_t i = 0; i < 8; ++i) {
        settings.balance.x[i] = bits(words[i]);
        settings.balance.y[i] = bits(words[8 + i]);
    }
    settings.velocity_limit = data.real("anim_motion", "manual", "manual_clamp_vel");
    settings.acceleration_limit = data.real("anim_motion", "manual", "manual_clamp_acc");
    return settings;
}

// graph_host/tests/motion_tricks.rs stock_360_crouch_takeoff_and_air_animation_pipeline.
void stock_360_flip(const Stock& stock) {
    auto host = make_host(stock, {});
    const PoseEvaluator evaluator(*stock.animation);
    const graph::Frame frame{1.0f / 60.0f, std::nullopt, std::nullopt, {}};
    const auto& binding = stock.graph.binding;
    const auto find = [&](std::string_view suffix, auto predicate) -> std::size_t {
        for (std::size_t id = 0; id < binding.operations.size(); ++id) {
            const auto& source = binding.operations[id];
            if (source.parent.kind != graph::NodeKind::State) continue;
            std::vector<std::string> names;
            for (std::optional<std::size_t> state = source.parent.index; state; state = binding.states[*state].parent)
                names.push_back(binding.states[*state].name);
            std::string path;
            for (auto it = names.rbegin(); it != names.rend(); ++it) path += (path.empty() ? "" : ".") + *it;
            if (!path.ends_with(suffix)) continue;
            const auto runtime = std::find(host.remap.behaviors.begin(), host.remap.behaviors.end(), id);
            if (runtime == host.remap.behaviors.end()) continue;
            if (predicate(host.operations[id])) return static_cast<std::size_t>(runtime - host.remap.behaviors.begin());
        }
        throw std::runtime_error("Missing " + std::string(suffix));
    };
    const auto is_play = [](const motion::MotionOperation& op) { return std::holds_alternative<PlayAnimation>(op); };
    const auto is_trick = [](motion::tricks::Operation::Kind kind) {
        return [kind](const motion::MotionOperation& op) {
            const auto* trick = std::get_if<motion::tricks::Operation>(&op);
            return trick && trick->kind == kind;
        };
    };
    using Kind = motion::tricks::Operation::Kind;
    const std::size_t crouch = find("Anticipation.AnticInto.AnticTail", is_play);
    const std::size_t scoop = find("Anticipation.AnticCyc.360PopShuvitAnticCycle", is_play);
    const std::size_t ground = find("TailTrick.360Flip.Takeoff.FromAntic", is_play);
    const std::size_t height = find("TailTrick.360Flip.Takeoff.FromAntic", is_trick(Kind::Height));
    const std::size_t air = find("TailTrick.360Flip.LeftGround", is_play);
    const std::size_t attr = find("TailTrick.360Flip", is_trick(Kind::Attribute));
    const std::size_t score = find("TailTrick.360Flip", [](const motion::MotionOperation& op) {
        return std::holds_alternative<motion::native::ScoringTrick>(op);
    });
    const std::size_t monitor = find("TailTrick.360Flip", is_trick(Kind::MonitorUnderflip));
    const Evaluation evaluation{0.01f, true};
    const auto pose = [&] { return evaluator.evaluate(host.animation.evaluate_pose(evaluation)); };
    for (const bool mirrored : {false, true}) {
        const std::string stance = mirrored ? " (mirrored)" : " (regular)";
        host.animation.reset_from_stock();
        host.animation.skater_animation_flags = mirrored ? 0x40000000u : 0u;
        host.playback_context.is_mirrored = mirrored;
        host.animation.filtered_intents.insert("Compression", 1.0f);
        for (const auto& [behavior, duration] : {std::pair{crouch, 0.25f}, std::pair{scoop, 0.5f}}) {
            host.execute(behavior, frame, motion::begin_phase);
            host.animation.apply_parameters();
            host.animation.advance(duration, 0.0f);
            host.animation.refresh_tree_attributes();
            check(pose_finite(pose()), "crouch/scoop pose is finite" + stance);
        }
        const auto antic = host.animation.last_attribute(encode_name("AnticStrength"));
        check(antic && antic->payload[0] && bits(*antic->payload[0]) > 0.0f, "stock crouch supplies AnticStrength" + stance);
        host.animation.motion_intents.insert("GestureSpeed", 1.0f);
        host.score_packet = motion::native::ScorePacket{};
        for (const std::size_t behavior : {attr, score, monitor, ground, height}) host.execute(behavior, frame, motion::begin_phase);
        host.execute(score, frame, motion::update_phase);
        check(host.score_packet.trick_names.first == encode_name("360Flip") &&
                  host.score_packet.trick_names.second == encode_name("360Flip") &&
                  (host.score_packet.flags & 0x01000000u) != 0,
              "ScoringTrick publishes 360Flip" + stance);
        check(has_construction(host.animation, "Trick", "360Flip"), "SetTrickAttr sets Trick=360Flip" + stance);
        const auto jump = std::find_if(host.animation.motion_attributes.begin(), host.animation.motion_attributes.end(),
                                       [](const auto& a) { return a.name == encode_name("JumpHeightOverride"); });
        check(jump != host.animation.motion_attributes.end(), "SetTrickHeight emits JumpHeightOverride" + stance);
        host.animation.apply_parameters();
        host.animation.advance(0.1f, 0.0f);
        host.animation.refresh_tree_attributes();
        check(host.animation.last_attribute(encode_name("TrickHeight")).has_value(), "TrickHeight attribute present" + stance);
        check(pose_finite(pose()), "takeoff pose is finite" + stance);
        host.execute(air, frame, motion::begin_phase);
        host.animation.apply_parameters();
        host.animation.advance(0.1f, 0.0f);
        host.animation.refresh_tree_attributes();
        check(pose_finite(pose()), "air pose is finite" + stance);
        host.execute(monitor, frame, motion::update_phase);
        check(!host.trick_requests.dark_catch, "MonitorUnderflip first update requests nothing" + stance);
        host.execute(monitor, frame, motion::end_phase);
        host.animation.begin_graph_update();
    }
}

// graph_host/tests/motion_board_adjust.rs board_adjust_stock_release_keeps_the_authored_air_blend.
void stock_board_adjust(const Stock& stock) {
    auto host = make_host(stock, {});
    host.animation.skater_animation_flags = 0u;
    const auto find = [&](auto predicate) {
        const auto b = find_behavior(host, predicate);
        if (!b) throw std::runtime_error("board adjust: missing stock behaviour");
        return *b;
    };
    const std::size_t adjust = find([](const motion::MotionOperation& op) {
        const auto* p = std::get_if<PlayAnimation>(&op);
        return p && p->animation == "BLEND_ADJUST_RIGHT";
    });
    const std::size_t air = find([](const motion::MotionOperation& op) {
        const auto* p = std::get_if<PlayAnimation>(&op);
        return p && p->animation == "B_AIR_CYC" && p->transition.kind == 2 && p->transition.under == 1;
    });
    std::array<std::size_t, 2> filters{};
    const std::array<std::string_view, 2> filter_names{"RightBoardAdjustMag", "RightBoardAdjustAngle"};
    for (std::size_t i = 0; i < 2; ++i)
        filters[i] = find([&](const motion::MotionOperation& op) {
            const auto* p = std::get_if<motion::filter::Operation>(&op);
            return p && p->intent == filter_names[i] && p->settings.blend_out == 0.08f;
        });
    const graph::Frame frame{1.0f / 60.0f, std::nullopt, std::nullopt, {}};
    for (const auto id : filters) {
        host.allocate(id, frame);
        host.execute(id, frame, motion::begin_phase);
    }
    host.allocate(adjust, frame);
    host.execute(adjust, frame, motion::begin_phase);
    for (int i = 0; i < 60; ++i) {
        host.animation.advance(frame.dt, 0.0f);
        host.animation.motion_intents.insert("RightBoardAdjustMag", 0.9f);
        host.animation.motion_intents.insert("RightBoardAdjustAngle", 0.6f);
        for (const auto id : filters) host.execute(id, frame, motion::update_phase);
        host.execute(adjust, frame, motion::update_phase);
        host.animation.apply_parameters();
    }
    host.animation.motion_intents.remove("RightBoardAdjustMag");
    host.animation.motion_intents.remove("RightBoardAdjustAngle");
    bool reached_exit = false;
    for (int i = 0; i < 120; ++i) {
        host.animation.advance(frame.dt, 0.0f);
        for (const auto id : filters) host.execute(id, frame, motion::update_phase);
        host.execute(adjust, frame, motion::update_phase);
        host.animation.apply_parameters();
        const auto mag = host.animation.filtered_intents.get("BoardAdjustMag");
        const auto angle = host.animation.filtered_intents.get("BoardAdjustAngle");
        if (!mag || !angle) throw std::runtime_error("board adjust: filtered intents missing");
        if (std::fabs(*mag) < 0.4f && std::fabs(*angle) < 0.4f) {
            reached_exit = true;
            break;
        }
    }
    check(reached_exit, "board adjust filters decay below the exit threshold");
    host.animation.refresh_tree_attributes();
    host.execute(adjust, frame, motion::end_phase);
    for (const auto id : filters) host.execute(id, frame, motion::end_phase);
    check(!host.animation.filtered_intents.contains("BoardAdjustMag") && !host.animation.filtered_intents.contains("BoardAdjustAngle"),
          "FilterMotionGraphIntent End removes the filtered keys");
    host.allocate(air, frame);
    host.execute(air, frame, motion::begin_phase);
    host.animation.apply_parameters();
    const Evaluation evaluation{0.0f, false};
    auto commands = host.animation.evaluate_pose(evaluation);
    check(!commands.empty() && commands.back().kind == PoseCommand::Kind::Blend && commands.back().weight == 0.0f,
          "new air tree must not replace the outgoing pose");
    float previous = 0.0f;
    bool ok = true;
    for (int i = 0; i < 12; ++i) {
        host.animation.advance(frame.dt, 0.0f);
        commands = host.animation.evaluate_pose(evaluation);
        if (commands.empty() || commands.back().kind != PoseCommand::Kind::Blend) {
            ok = false;
            break;
        }
        const float weight = commands.back().weight;
        ok = ok && weight >= previous && weight <= 1.0f;
        previous = weight;
    }
    check(ok && previous > 0.999f, "authored 0.2s air blend rises monotonically to one");
}

// Remaining stock leaves of this family through the MotionHost.
void stock_leaves(const Stock& stock) {
    motion::MotionSettings settings;
    // skate-core tests/manual_input_animation.rs fixture.
    motion::riding::manual::Settings fixture;
    fixture.balance.x = {0.0f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.8f, 1.0f};
    fixture.balance.y = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
    fixture.velocity_limit = 0.04f;
    fixture.acceleration_limit = 0.02f;
    settings.manual = fixture;
    auto host = make_host(stock, settings);
    host.animation.skater_animation_flags = 0u;
    const graph::Frame frame{1.0f / 60.0f, std::nullopt, std::nullopt, {}};

    // ---- SetManualAngle (manual_animation_limits_velocity_and_reversal_acceleration_per_update)
    if (const auto b = find_behavior(host, [](const motion::MotionOperation& op) {
            const auto* s = std::get_if<motion::stock::Operation>(&op);
            return s && s->kind == motion::stock::Operation::Kind::SetManualAngle;
        })) {
        host.allocate(*b, frame);
        auto state = [&]() -> motion::riding::manual::State& { return std::get<motion::riding::manual::State>(host.instances[*b]); };
        host.execute(*b, frame, motion::begin_phase);
        const auto step = [&](std::optional<float> manual) {
            if (manual) host.animation.motion_intents.insert("Manual", *manual);
            else host.animation.motion_intents.remove("Manual");
            host.execute(*b, frame, motion::update_phase);
            return state().angle;
        };
        check(step(0.6f) == 0.0f, "manual 0.6 stays in the dead band");
        check(step(1.0f) == 0.02f, "manual acceleration limit");
        check(step(1.0f) == 0.06f && state().velocity == 0.04f, "manual velocity limit");
        check(step(-1.0f) == 0.08f && state().velocity == 0.02f, "manual reversal decelerates first");
        check(step(-1.0f) == 0.08f && state().velocity == 0.0f, "manual reversal reaches zero velocity");
        check(step(-1.0f) == 0.06f, "manual reversal moves back");
        host.execute(*b, frame, motion::end_phase);
        check(state().angle == 0.06f, "SetManualAngle End is empty");
        host.execute(*b, frame, motion::begin_phase);
        check(state().angle == 0.0f && state().velocity == 0.0f, "SetManualAngle Begin resets the state");
        check(step(std::nullopt) == 0.0f, "an absent Manual intent leaves the angle zero");
        if (stock.collections) {
            host.settings.manual = stock_manual_settings(*stock.collections);
            host.execute(*b, frame, motion::begin_phase);
            for (const float manual : {0.3f, 0.7f, 1.0f, -1.0f, -0.4f}) check(std::isfinite(step(manual)), "stock manual settings stay finite");
        }
        host.settings.manual.reset();
        check(error_of([&] { host.execute(*b, frame, motion::update_phase); }) == "SetManualAngle requires anim_motion manual settings",
              "SetManualAngle reports absent settings");
        host.animation.motion_intents.remove("Manual");
    } else {
        check(false, "stock graph has SetManualAngle");
    }

    // ---- ScoringGrabs (82BBEF60): name and vector from the filtered intents.
    std::size_t grabs = 0, unauthored_intents = 0;
    for (std::size_t b = 0; b < host.remap.behaviors.size(); ++b) {
        const auto* s = std::get_if<motion::stock::Operation>(&host.operations[host.remap.behaviors[b]]);
        if (!s || s->kind != motion::stock::Operation::Kind::ScoringGrabs) continue;
        ++grabs;
        const auto op = *s;
        host.animation.filtered_intents.clear();
        host.score_packet.grab.reset();
        host.execute(b, frame, motion::begin_phase);
        check(!host.score_packet.grab, "ScoringGrabs Begin publishes nothing");
        const std::array<std::optional<std::string_view>, 4> directions{
            op.up ? std::optional<std::string_view>(*op.up) : std::nullopt,
            op.left ? std::optional<std::string_view>(*op.left) : std::nullopt,
            op.down ? std::optional<std::string_view>(*op.down) : std::nullopt,
            op.right ? std::optional<std::string_view>(*op.right) : std::nullopt};
        // Absent filtered intents read as zero: the base name and a zero vector.
        host.execute(b, frame, motion::update_phase);
        check(host.score_packet.grab && host.score_packet.grab->first == encode_name(op.grab_name) &&
                  host.score_packet.grab->second == std::array<float, 2>{0.0f, 0.0f},
              "ScoringGrabs without filtered intents keeps " + op.grab_name);
        // Stock nodes author no intentX/angle/intentY/magnitude: both reads use
        // the empty name, one aliased key, exactly as the reference reads it.
        if (op.intent_x.empty() && op.intent_y.empty()) ++unauthored_intents;
        host.animation.filtered_intents.insert(op.intent_x, 0.5f);
        host.animation.filtered_intents.insert(op.intent_y, 1.0f);
        host.execute(b, frame, motion::update_phase);
        const float first = host.animation.filtered_intents.get(op.intent_x).value_or(0.0f);
        const float second = host.animation.filtered_intents.get(op.intent_y).value_or(0.0f);
        float x = first;
        float y = second;
        if (op.polar) {
            x = second * std::sin(first);
            const float polar_y = second * std::cos(first);
            y = op.invert_y ? -polar_y : polar_y;
        }
        const auto expected = encode_name(motion::stock::select_grab_score(op.grab_name, directions, x, y));
        check(host.score_packet.grab && host.score_packet.grab->first == expected &&
                  host.score_packet.grab->second == std::array<float, 2>{x, y},
              "ScoringGrabs publishes the selected name and vector for " + op.grab_name);
        host.execute(b, frame, motion::end_phase);
    }
    std::printf("stock ScoringGrabs nodes: %zu (%zu without authored intents)\n", grabs, unauthored_intents);
    host.animation.filtered_intents.clear();

    // ---- tricks leaves on stock nodes
    const auto trick = [&](motion::tricks::Operation::Kind kind) {
        return find_behavior(host, [kind](const motion::MotionOperation& op) {
            const auto* t = std::get_if<motion::tricks::Operation>(&op);
            return t && t->kind == kind;
        });
    };
    using Kind = motion::tricks::Operation::Kind;
    if (const auto b = trick(Kind::MonitorUnderflip)) {
        auto& updates = [&]() -> std::int32_t& { return std::get<motion::instance::Trick>(host.instances[*b]).updates; }();
        host.execute(*b, frame, motion::begin_phase);
        check(updates == 0, "MonitorUnderflip Begin resets the counter");
        host.animation.motion_intents.insert("U_Kickflip", 1.0f);
        host.execute(*b, frame, motion::update_phase);
        check(updates == 1 && !host.trick_requests.underflip, "MonitorUnderflip ignores the first update");
        host.execute(*b, frame, motion::update_phase);
        check(updates == 2 && host.trick_requests.underflip && !host.trick_requests.dark_catch, "MonitorUnderflip requests underflip");
        host.animation.motion_intents.remove("U_Kickflip");
        host.animation.motion_intents.insert("DarkCatch", 1.0f);
        host.execute(*b, frame, motion::update_phase);
        check(host.trick_requests.dark_catch, "MonitorUnderflip requests the dark catch");
        host.execute(*b, frame, motion::end_phase);
        check(!host.trick_requests.underflip && !host.trick_requests.dark_catch, "MonitorUnderflip End clears requests");
        host.animation.motion_intents.remove("DarkCatch");
    } else {
        check(false, "stock graph has MonitorUnderflip");
    }
    if (const auto b = trick(Kind::Dark)) {
        host.animation.begin_graph_update();
        host.execute(*b, frame, motion::begin_phase);
        check(host.riding.dark && host.animation.motion_attributes.empty(), "SetDark Begin");
        host.execute(*b, frame, motion::update_phase);
        check(host.riding.dark && host.animation.motion_attributes.size() == 1 &&
                  host.animation.motion_attributes[0].name == encode_name("IsDark") && host.animation.motion_attributes[0].value == 1.0f,
              "SetDark Update emits IsDark");
        host.execute(*b, frame, motion::end_phase);
        check(!host.riding.dark, "SetDark End");
        host.animation.begin_graph_update();
    }
    if (const auto b = trick(Kind::WeightOnNose)) {
        host.animation.skater_animation_flags = 0x40000000u;
        host.execute(*b, frame, motion::begin_phase);
        check(*host.animation.skater_animation_flags == 0x50000000u, "UpdateIsWeightOnNose Begin sets bit 28");
        host.execute(*b, frame, motion::update_phase);
        check(*host.animation.skater_animation_flags == 0x50000000u, "UpdateIsWeightOnNose Update is empty");
        host.execute(*b, frame, motion::end_phase);
        check(*host.animation.skater_animation_flags == 0x40000000u, "UpdateIsWeightOnNose End clears bit 28");
        host.animation.skater_animation_flags.reset();
        check(error_of([&] { host.execute(*b, frame, motion::begin_phase); }) == "UpdateIsWeightOnNose requires live ISkaterAnim",
              "UpdateIsWeightOnNose requires the flags owner");
        host.animation.skater_animation_flags = 0u;
    }
    if (const auto b = trick(Kind::HandplantAntic)) {
        host.gameplay_conditions.reset();
        // Both stock clips resolve before the physical requirement.
        check(error_of([&] { host.execute(*b, frame, motion::begin_phase); }) == "Handplant antic requires physical output",
              "SetHandPlantAnticLength reads both stock clips, then requires the physical output");
        motion::stock::GameplayConditions p{};
        p.handplant_thresholds = {0.1f, 0.2f, 0.3f};
        p.handplant_time = 0.1f;
        host.gameplay_conditions = p;
        check(error_of([&] { host.execute(*b, frame, motion::begin_phase); }).empty(), "SetHandPlantAnticLength Begin");
        host.gameplay_conditions.reset();
        host.execute(*b, frame, motion::update_phase); // Update/End are empty
        host.execute(*b, frame, motion::end_phase);
    }
    if (const auto b = trick(Kind::FootPlantAbsorb)) {
        host.gameplay_conditions.reset();
        host.execute(*b, frame, motion::begin_phase);
        check(error_of([&] { host.execute(*b, frame, motion::update_phase); }) == "FootPlantAbsorb requires physical output",
              "FootPlantAbsorb Update requires the physical output");
    }
    if (const auto b = trick(Kind::HandplantScore)) {
        const auto op = std::get<motion::tricks::Operation>(host.operations[host.remap.behaviors[*b]]);
        host.score_packet.handplant.reset();
        host.animation.filtered_intents.insert(op.intents[0], -1.0f);
        host.animation.filtered_intents.insert(op.intents[1], 0.0f);
        host.execute(*b, frame, motion::update_phase);
        std::array<std::optional<std::string_view>, 4> directions;
        for (std::size_t i = 0; i < 4; ++i)
            if (op.directions[i]) directions[i] = *op.directions[i];
        const auto expected = encode_name(motion::stock::select_grab_score(op.base, directions, -1.0f, 0.0f));
        check(host.score_packet.handplant && host.score_packet.handplant->first == expected &&
                  host.score_packet.handplant->second == std::array<float, 2>{-1.0f, 0.0f},
              "ScoringHandPlants publishes the selected handplant name");
        host.animation.filtered_intents.clear();
    }
    if (const auto b = trick(Kind::Attribute)) {
        const auto op = std::get<motion::tricks::Operation>(host.operations[host.remap.behaviors[*b]]);
        host.animation.reset_from_stock();
        host.animation.skater_animation_flags = 0u;
        host.execute(*b, frame, motion::begin_phase);
        check(std::any_of(host.animation.construction_values.begin(), host.animation.construction_values.end(),
                          [&](const auto& e) { return e.first == encode_name("Trick") && e.second == op.trick; }),
              "SetTrickAttr Begin sets the Trick construction value");
        host.execute(*b, frame, motion::end_phase); // no defaultcyc attribute without a tree
        check(has_construction_key(host.animation, "Trick"), "SetTrickAttr End keeps Trick without defaultcyc");
    }

    // ---- intent filter lifecycle errors
    if (const auto b = find_behavior(host, [](const motion::MotionOperation& op) { return std::holds_alternative<motion::filter::Operation>(op); })) {
        const auto op = std::get<motion::filter::Operation>(host.operations[host.remap.behaviors[*b]]);
        host.allocate(*b, frame);
        host.execute(*b, frame, motion::begin_phase);
        check(host.animation.filtered_intents.get(op.filtered_intent) == op.settings.starting_value,
              "FilterMotionGraphIntent Begin publishes startingValue");
        host.animation.skater_animation_flags.reset();
        check(error_of([&] { host.execute(*b, frame, motion::update_phase); }) ==
                  "FilterMotionGraphIntent requires live animation stance flags",
              "FilterMotionGraphIntent Update requires live stance flags");
        host.animation.skater_animation_flags = 0u;
        host.execute(*b, frame, motion::end_phase);
        check(!host.animation.filtered_intents.contains(op.filtered_intent), "FilterMotionGraphIntent End removes the key");
    }

    // ---- landing family on the stock host (StoreLandingData routing)
    if (const auto b = find_behavior(host, [](const motion::MotionOperation& op) {
            const auto* n = std::get_if<motion::native::Operation>(&op);
            return n && n->kind == motion::native::Operation::Kind::StoreLandingData;
        })) {
        host.allocate(*b, frame);
        // Reference order: the category requirement is reported first.
        check(error_of([&] { host.execute(*b, frame, motion::update_phase); }) == "StoreLandingData requires physical category",
              "StoreLandingData requires the physical category first");
        host.condition_inputs.physical_state = motion::PhysicalStateInputs{};
        check(error_of([&] { host.execute(*b, frame, motion::update_phase); }) ==
                  "StoreLandingData requires raw physical COM velocity/up",
              "StoreLandingData then requires the raw COM velocity/up");
        host.condition_inputs.physical_state.reset();
    }
}

// motion_stock_conditions/tests.rs stock_stop_clips_drive_obstacle_distance_predicate
// plus the stop_animation_query database/missing cases on stock clips.
void stock_obstacle_distance(const Stock& stock) {
    const auto& metadata = stock.animation->metadata();
    using motion::stock::enough_distance;
    using motion::stock::stock_clip_translation_z;
    for (const char* prefix : {"WALK", "RUN"})
        for (const int phase : {0, 25, 50, 75}) {
            const std::string name = std::string("BR_") + prefix + "_FWD_" + std::to_string(phase) + "_INTO_STAND_0";
            const auto& clip = metadata.clip(name);
            const auto attribute = std::find_if(clip.attributes.begin(), clip.attributes.end(), [](const ClipAttribute& a) {
                std::string upper = a.name;
                for (char& c : upper) c = static_cast<char>(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c);
                return upper == "ANIMTRANSZ";
            });
            if (attribute == clip.attributes.end()) {
                check(false, "authored stopping displacement in " + name);
                continue;
            }
            check(attribute->type_id == 0, name + " AnimTransZ type");
            const float displacement = bits(attribute->payload_words.at(0));
            check(stock_clip_translation_z(metadata, "OffBoard", name) == displacement, name + " stock query");
            std::string lower = name;
            for (char& c : lower) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
            check(stock_clip_translation_z(metadata, "offboard", lower) == displacement, name + " case-insensitive query");
            check(stock_clip_translation_z(metadata, "OnBoard", name) == 0.0f, name + " other database leaves zero");
            const float boundary = displacement + bits(0x3e99999au);
            check(enough_distance(boundary, displacement), name + " boundary");
            check(!enough_distance(boundary - 0.001f, displacement), name + " below boundary");
        }
    check(stock_clip_translation_z(metadata, "OffBoard", "MISSING_STOP") == 0.0f, "missing clip leaves zero");

    // The authored condition nodes through the MotionHost.
    auto host = make_host(stock, {});
    std::size_t evaluated = 0;
    for (const auto& operation : host.operations) {
        const auto* leaf = std::get_if<motion::op::Condition>(&operation);
        const auto* condition = leaf ? std::get_if<motion::stock::Condition>(&leaf->condition) : nullptr;
        if (!condition || condition->kind != motion::stock::Condition::Kind::EnoughDistToObstacle) continue;
        host.gameplay_conditions.reset();
        check(error_of([&] { motion::stock::evaluate(*condition, host); }) == "stock gameplay condition requires physical publication",
              "EnoughDistToObstacle requires the physical publication");
        const float translation = stock_clip_translation_z(metadata, condition->database, condition->animation);
        motion::stock::GameplayConditions p{};
        p.offboard_obstacle_distance = translation + bits(0x3e99999au);
        host.gameplay_conditions = p;
        check(motion::stock::evaluate(*condition, host), "EnoughDistToObstacle at the boundary for " + condition->animation);
        p.offboard_obstacle_distance = translation;
        host.gameplay_conditions = p;
        check(!motion::stock::evaluate(*condition, host), "EnoughDistToObstacle below the boundary for " + condition->animation);
        ++evaluated;
    }
    std::printf("stock EnoughDistToObstacle conditions evaluated: %zu\n", evaluated);
}
} // namespace

int main(int argc, char** argv) {
    try {
        intent_filter_tests();
        intent_filter_parity();
        landing_quality_parity();
        grab_score_tests();
        enough_distance_tests();
        landing_tests();
        store_landing_data_tests();

        const fs::path root = argc > 1 ? fs::path(argv[1]) : fs::path();
        const fs::path data_dir = argc > 2 ? fs::path(argv[2]) : fs::path();
        const auto state_dir = root / "private" / "stock" / "data" / "state";
        if (!root.empty() && fs::exists(state_dir / "MotionGraph_OnBoard.stategraph") &&
            fs::exists(root / "private" / "stock" / "data" / "anim" / "OnBoard.abin")) {
            Stock stock{graph::load_graph(state_dir / "MotionGraph_OnBoard.stategraph"),
                        std::make_shared<const StockAnimation>(root), std::nullopt};
            if (!data_dir.empty() && fs::exists(data_dir / "big" / "db.big")) {
                stock.collections = StockCollections::load(data_dir / "big" / "db.big");
                // physics/landing_quality.rs load: the stock curves must decode.
                const auto settings = core::landing_quality::load_settings(*stock.collections);
                check(std::isfinite(settings.twist_spin.evaluate(0.5f)) && std::isfinite(settings.side_speed.evaluate(0.5f)),
                      "stock landing quality curves load");
            } else {
                std::printf("skipped: stock collections (needs GAME_DATA_DIR/big/db.big)\n");
            }
            stock_360_flip(stock);
            stock_board_adjust(stock);
            stock_leaves(stock);
            stock_obstacle_distance(stock);
        } else {
            std::printf("skipped: stock graph/bank sections (needs ASSET_ROOT private stock data)\n");
        }
    } catch (const std::exception& error) {
        std::printf("FAIL exception: %s\n", error.what());
        return 1;
    }
    if (failures) {
        std::printf("%d failures\n", failures);
        return 1;
    }
    std::printf("anim motion family tricks: all passed\n");
    return 0;
}
