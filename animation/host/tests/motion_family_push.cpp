// Push + off-board MotionGraph family tests. Ports of the Rust reference tests:
//   skate-core riding/tests/push_behaviors.rs, graph/tests/conditions.rs
//     (push_brake_uses_ground_angle_and_skeleton_override),
//     player/offboard/twist_lean/tests.rs, player/offboard/toggle_board/tests.rs
//   skate-game graph_host/tests/pushing.rs, tests/pushing_metadata.rs,
//     motion_offboard/{runout,match_air_time,body_tweak,toggle_board}/tests.rs
// Expected values are the reference's. Assertions on the reference's
// test-only MotionAnimation::pending_parameter (the settable queue) have no C++
// counterpart (MotionAnimation exposes no read accessor for that queue); those
// tests check every other observable (MG packet records, state, channels).
// The data-gated test loads PushingSettings from the user's db.big and stock
// banks and compares fields with research/private/anim-collections/collections.tsv
// at runtime; nothing proprietary is embedded.
// Usage: skate3_anim_motion_family_push ASSET_ROOT GAME_DATA_DIR
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/motion/conditions.hpp"
#include "skate3/anim/motion/offboard.hpp"
#include "skate3/anim/motion/push.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace skate3::anim;
using namespace skate3::anim::motion;

namespace {

int failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                \
            ++failures;                                                                                                \
        }                                                                                                              \
    } while (0)

void check_near(float a, float b, int line) {
    if (!(std::fabs(a - b) < 0.000002f)) {
        std::printf("FAIL line %d: %.9g != %.9g\n", line, a, b);
        ++failures;
    }
}
#define NEAR(a, b) check_near((a), (b), __LINE__)

void run(const char* name, const std::function<void()>& test) {
    try {
        test();
    } catch (const std::exception& error) {
        std::printf("FAIL %s threw: %s\n", name, error.what());
        ++failures;
    }
}

template <class F>
std::string error_of(F&& f) {
    try {
        f();
    } catch (const std::exception& error) {
        return error.what();
    }
    return {};
}

// A clip tree for any name (301 frames at 30 fps), so channel creation works.
MotionAnimation test_animation() {
    MotionAnimation animation([](const std::string& name, std::span<const std::pair<AttributeName, AttributeName>>) {
        return PlaybackTree{ClipNode{name, PlaybackClip(301.f, 30.f, 1.f, 0, {})}};
    });
    return animation;
}

// ======================================================================
// skate-core riding/tests/push_behaviors.rs
namespace behaviors {
using namespace push;
PushAnimationCurves curves() {
    PointGraph<8> linear;
    for (std::size_t i = 0; i < 8; ++i) {
        linear.x[i] = static_cast<float>(i) / 7.0f;
        linear.y[i] = static_cast<float>(i);
    }
    PointGraph<8> constant;
    constant.x = linear.x;
    constant.y.fill(1.0f);
    return {constant, linear, constant, constant};
}
PushState state() {
    const PushBlendParameters zero{0.0f, 0.0f, 0.0f};
    return PushState{0.375f, 0.0f, zero, zero, false};
}
PushAttributes clips() {
    return PushAttributes::from_clips({PushClipMetrics{1.0f, 0.0f, 4.0f}, PushClipMetrics{2.0f, 4.0f, 8.0f},
                                       PushClipMetrics{1.0f, 0.0f, 1.0f}, PushClipMetrics{2.0f, 4.0f, 5.0f}});
}

void unequal_clip_lengths_require_distance_weighted_velocity_blend() {
    const auto target = clips().target(2.0f, 2.5f);
    NEAR(target.hstr_vel_b, 1.0f / 3.0f);
    NEAR(target.lstr_vel_b, 1.0f / 3.0f);
    NEAR(target.vel_e, 0.5f);
}
void authored_bounds_cap_begin_speed_and_strength_before_blending() {
    const auto attributes = clips();
    CHECK(attributes.minimum_begin_velocity == 0.0f);
    CHECK(attributes.maximum_begin_velocity == 4.0f);
    CHECK(attributes.minimum_delta_velocity == 1.0f);
    CHECK(attributes.maximum_delta_velocity == 4.0f);
    CHECK((attributes.target(-5.0f, -3.0f) == PushBlendParameters{0.0f, 0.0f, 0.0f}));
    CHECK((attributes.target(10.0f, 20.0f) == PushBlendParameters{1.0f, 1.0f, 1.0f}));
}
void out_factor_combines_normalized_speed_strength_then_caps_at_stock_limit() {
    NEAR(clips().out_factor(2.5f, 2.5f, 0.4f, 0.659f), 0.5f);
    CHECK(clips().out_factor(50.0f, 50.0f, 0.4f, 0.659f) == 0.659f);
    CHECK(clips().out_factor(-20.0f, -20.0f, 0.4f, 0.659f) == 0.0f);
}
void init_push_preserves_out_factor_and_marks_all_blends_uninitialized() {
    auto s = state();
    s.current_push_dv = 4.0f;
    s.continue_push = true;
    s.initialize_push();
    CHECK(s.out_factor == 0.375f);
    CHECK(s.current_push_dv == 0.0f);
    CHECK(!s.continue_push);
    CHECK(s.current == s.target);
    CHECK(s.current.vel_e == -1.0f);
}
void teleport_push_evaluates_previous_held_time_before_advancing() {
    auto first = FirstPushStrength::begin(0.1f, 0.5f);
    auto s = state();
    first.update(s, curves(), std::nullopt, 0.0f, 0.25f);
    CHECK(s.current_push_dv == 0.0f);
    CHECK(first.simulated_held_seconds == 0.25f);
    CHECK(!first.first_push && !first.first_update);
    first.update(s, curves(), std::nullopt, 0.0f, 0.25f);
    NEAR(s.current_push_dv, 1.75f);
}
void first_push_release_latches_until_fresh_activation() {
    auto first = FirstPushStrength::begin(0.5f, 0.5f);
    CHECK(!first.push_from_teleport);
    auto s = state();
    first.update(s, curves(), 0.25f, 0.0f, 0.1f);
    const float strength = s.current_push_dv;
    first.update(s, curves(), std::nullopt, 0.0f, 0.1f);
    first.update(s, curves(), 1.0f, 0.0f, 0.1f);
    CHECK(s.current_push_dv == strength);
}
void holding_first_cap_can_reduce_strength_but_next_hold_is_uncapped() {
    auto s = state();
    s.current_push_dv = 6.0f;
    auto cycle = PushCycle::begin(s, curves(), PushIntents{1.0f, false, true});
    cycle.update(s, curves(), PushIntents{1.0f, false, true}, 0.0f, 4.0f);
    CHECK(s.current_push_dv == 4.0f);
    cycle.update(s, curves(), PushIntents{}, 0.0f, 4.0f);
    CHECK(!s.continue_push);
    cycle.update(s, curves(), PushIntents{1.0f, true, true}, 0.0f, 4.0f);
    CHECK(s.current_push_dv == 7.0f);
    CHECK(cycle.phase == PushCyclePhase::HoldingNext);
    s.current_push_dv = 9.0f;
    cycle.update(s, curves(), PushIntents{}, 0.0f, 4.0f);
    CHECK(s.current_push_dv == 7.0f);
    CHECK(cycle.phase == PushCyclePhase::NextReleased);
    // Release does not clear the continuation set in the previous next-hold.
    CHECK(s.continue_push);
}
void released_first_and_new_push_checks_can_cascade_in_one_update() {
    auto s = state();
    auto cycle = PushCycle::begin(s, curves(), PushIntents{0.25f, false, true});
    cycle.update(s, curves(), PushIntents{std::nullopt, true, true}, 0.0f, 4.0f);
    CHECK(cycle.phase == PushCyclePhase::HoldingNext);
    CHECK(s.continue_push);
    CHECK(cycle.next_push_dv == 0.0f);
}
void out_distance_uses_live_foot_and_deck_axes_with_only_z_flipped() {
    PushFootFrame frame{{11.0f, 22.0f, 33.0f, 0.0f}, {14.0f, 25.0f, 36.0f, 0.0f}, {10.0f, 20.0f, 30.0f, 0.0f},
                        {0.0f, 1.0f, 0.0f, 0.0f},    {1.0f, 0.0f, 0.0f, 0.0f},    false};
    CHECK((frame.out_distance(false) == std::array<float, 2>{1.0f, 2.0f}));
    CHECK((frame.out_distance(true) == std::array<float, 2>{4.0f, 5.0f}));
    frame.skateboard_flipped = true;
    CHECK((frame.out_distance(true) == std::array<float, 2>{-4.0f, 5.0f}));
}
} // namespace behaviors

// ======================================================================
// skate-core graph/tests/conditions.rs
void push_brake_uses_ground_angle_and_skeleton_override() {
    const PushBrakeInputs ground{1.0f, false, 45.0f};
    CHECK(!ground.disabled());
    auto flat = ground;
    flat.ground_axis_y = 0.0f;
    CHECK(flat.disabled());
    auto skeleton = ground;
    skeleton.skeleton_disables_push_brake = true;
    CHECK(skeleton.disabled());
}

// ======================================================================
// skate-game graph_host/tests/pushing.rs
namespace pushing {
using namespace push;
PushingSettings settings() {
    PointGraph<8> curve;
    for (std::size_t i = 0; i < 8; ++i) curve.x[i] = static_cast<float>(i);
    curve.y.fill(1.0f);
    const auto regular = PushAttributes::from_clips({PushClipMetrics{1.0f, 0.0f, 4.0f}, PushClipMetrics{2.0f, 4.0f, 8.0f},
                                                     PushClipMetrics{1.0f, 0.0f, 1.0f}, PushClipMetrics{2.0f, 4.0f, 5.0f}});
    auto mongo_clips = regular.clips;
    for (auto& c : mongo_clips) {
        c.begin_velocity += 2.0f;
        c.end_velocity += 5.0f;
    }
    PushingSettings s;
    s.curves = {curve, curve, curve, curve};
    s.teleport_window = 0.5f;
    s.maximum_holding_acceleration = 4.0f;
    s.out_speed_weight = 0.4f;
    s.maximum_out_factor = 0.659f;
    s.regular = regular;
    s.mongo = PushAttributes::from_clips(mongo_clips);
    return s;
}
PushState state() {
    const PushBlendParameters unset{-1.0f, -1.0f, -1.0f};
    return PushState{0.375f, 2.5f, unset, unset, false};
}
PushContext context(const PushingSettings& s, PushState& shared, const IntentMap& intents) {
    return PushContext{s, shared, intents, 2.0f, 1.0f, 1.0f, false, std::nullopt};
}

void authored_defaults_match_tu3_factories() {
    const auto parse_named = [](const char* name) {
        const std::vector<graph::GraphAttribute> attributes{graph::GraphAttribute{"name", name, 0u, 0u}};
        return push::parse(graph::Attributes(attributes));
    };
    PushOperation cycle;
    cycle.kind = PushOperation::Kind::PushCycle;
    cycle.new_push_name = "LeftPush";
    PushOperation out;
    out.kind = PushOperation::Kind::PushOut;
    out.is_right_foot = true;
    PushOperation coefs;
    coefs.kind = PushOperation::Kind::SetPushCoefs;
    coefs.on_first_update_only = false;
    PushOperation deadline;
    deadline.kind = PushOperation::Kind::ComputeRepushDeadline;
    deadline.regular_attributes = true;
    CHECK(parse_named("PushCycle") == cycle);
    CHECK(parse_named("PushOut") == out);
    CHECK(parse_named("SetPushCoefs") == coefs);
    CHECK(parse_named("ComputeRepushDeadline") == deadline);
}
void first_update_only_blends_once_per_activation_and_publishes_in_source_order() {
    const auto s = settings();
    auto shared = state();
    const IntentMap intents;
    auto ctx = context(s, shared, intents);
    ctx.shared.target = PushBlendParameters{0.25f, 0.5f, 0.75f};
    PushOperation op;
    op.kind = PushOperation::Kind::SetPushCoefs;
    op.on_first_update_only = true;
    PushInstance node(op);
    PushAttributeList sink;
    node.begin(ctx, sink);
    CHECK(sink.entries.empty());
    node.update(ctx, sink);
    CHECK(sink.entries.size() == 3);
    if (sink.entries.size() == 3) {
        CHECK(sink.entries[0].name == "HStr_Vel_B");
        CHECK(sink.entries[1].name == "LStr_Vel_B");
        CHECK(sink.entries[2].name == "Vel_E");
    }
    for (const auto& a : sink.entries) CHECK(a.normalized && a.sequence_id == -1);
    const auto first = sink.entries;
    ctx.shared.target.vel_e = 0.1f;
    node.update(ctx, sink);
    CHECK(sink.entries == first);
    node.begin(ctx, sink);
    node.update(ctx, sink);
    CHECK(sink.entries.size() == 3 && sink.entries[2].value == 0.1f);
}
void target_and_out_factor_select_attributes_using_switch_state() {
    const auto s = settings();
    auto shared = state();
    const IntentMap intents;
    auto ctx = context(s, shared, intents);
    PushAttributeList sink;
    PushOperation target_op;
    target_op.kind = PushOperation::Kind::ComputeTargetCoefsFromSpeedAndStrength;
    target_op.regular_attributes = true;
    PushInstance target(target_op);
    target.update(ctx, sink);
    CHECK(ctx.shared.target == s.regular.target(2.0f, 2.5f));
    ctx.is_switch = true;
    target.update(ctx, sink);
    CHECK(ctx.shared.target == s.mongo.target(2.0f, 2.5f));
    CHECK(s.regular.target(2.0f, 2.5f) != s.mongo.target(2.0f, 2.5f));
    PushOperation out_op;
    out_op.kind = PushOperation::Kind::ComputeRepushDeadline;
    out_op.regular_attributes = true;
    PushInstance out(out_op);
    out.begin(ctx, sink);
    out.update(ctx, sink);
    CHECK(ctx.shared.out_factor == 0.375f);
    out.end(ctx);
    CHECK(ctx.shared.out_factor == s.mongo.out_factor(2.0f, 2.5f, 0.4f, 0.659f));
    CHECK(sink.entries.empty());
}
void push_out_projects_actual_selected_foot_and_publishes_only_on_begin() {
    const auto s = settings();
    auto shared = state();
    const IntentMap intents;
    auto ctx = context(s, shared, intents);
    ctx.foot_frame = PushFootFrame{{2.0f, 3.0f, 4.0f, 0.0f}, {5.0f, 6.0f, 7.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.0f},
                                   {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, true};
    PushOperation op;
    op.kind = PushOperation::Kind::PushOut;
    op.is_right_foot = true;
    PushInstance node(op);
    PushAttributeList sink;
    node.begin(ctx, sink);
    const std::vector<PushSettableAttribute> expected{{"OutDistanceX", -6.0f, false, -1}, {"OutDistanceY", 5.0f, false, -1}};
    CHECK(sink.entries == expected);
    ctx.foot_frame.reset();
    node.update(ctx, sink);
    node.end(ctx);
    CHECK(!sink.entries.empty() && sink.entries[0].value == -6.0f);
}
void settable_sink_updates_first_matching_name_and_sequence_without_reordering() {
    PushAttributeList sink;
    sink.entries = {{"Vel_E", 0.1f, true, 7}, {"Vel_E", 0.2f, true, -1}, {"Vel_E", 0.3f, true, -1}};
    sink.set_attribute({"Vel_E", 3.0f, false, -1});
    CHECK(sink.entries.size() == 3);
    CHECK(sink.entries[0].value == 0.1f && sink.entries[1].value == 3.0f && sink.entries[2].value == 0.3f);
    CHECK(!sink.entries[1].normalized);
}

struct Trees final : PushTreeSource {
    std::vector<std::string> requested;
    bool missing_end{};
    PushTreeMetadata metadata(std::string_view name, std::uint32_t mask) override {
        CHECK(mask == 15);
        requested.emplace_back(name);
        PushTreeMetadata tree;
        tree.length = 0.5f;
        tree.attributes = {{"HStr_Vel_B", 1.0f}, {"Unrelated", 50.0f}, {"LStr_Vel_B", 2.0f}};
        if (!missing_end) tree.attributes.push_back({"Vel_E", 6.0f});
        return tree;
    }
};
// The reference test's synthetic Collections: the four floats are 3F000000 and
// each Graph field is the twenty words (i as f32).to_bits().
struct Collections {
    float real(std::string_view cls, std::string_view key, std::string_view name) const {
        if (cls != "anim_motion" || key != "pushing") throw std::runtime_error("Missing stock collection");
        for (const char* field : {"pushing_usemaxpushfromteleporttime", "max_holding_acc", "dynamic_out_factor_speed_vs_acc",
                                  "last_push_out_time"})
            if (name == field) return std::bit_cast<float>(0x3F000000u);
        throw std::runtime_error("Missing stock field " + std::string(name));
    }
    template <std::size_t N>
    std::array<std::uint32_t, N> words(std::string_view cls, std::string_view key, std::string_view name) const {
        if (cls != "anim_motion" || key != "pushing") throw std::runtime_error("Missing stock collection");
        for (const char* field : {"button_time_max", "button_time_to_dv", "blend_speed_over_frames", "blend_acc_over_frames"})
            if (name == field) {
                if constexpr (N != 20) throw std::runtime_error("Expected 20 big-endian words");
                std::array<std::uint32_t, N> out{};
                for (std::size_t i = 0; i < N; ++i) out[i] = std::bit_cast<std::uint32_t>(static_cast<float>(i));
                return out;
            }
        throw std::runtime_error("Missing stock field " + std::string(name));
    }
};
void metadata_loader_uses_all_eight_authored_names_and_last_matching_attribute() {
    Trees trees;
    const auto s = detail::load_pushing_settings(Collections{}, trees);
    const std::vector<std::string> expected{"R_PUSHLSP_HSTR_N_0_CYC1",     "R_PUSHHSP_HSTR_N_0_CYC1",
                                            "R_PUSHLSP_LSTR_N_0_CYC1",     "R_PUSHHSP_LSTR_N_0_CYC1",
                                            "R_PUSHLSP_HSTR_MONGO_0_CYC1", "R_PUSHHSP_HSTR_MONGO_0_CYC1",
                                            "R_PUSHLSP_LSTR_MONGO_0_CYC1", "R_PUSHHSP_LSTR_MONGO_0_CYC1"};
    CHECK(trees.requested == expected);
    CHECK(s.regular.clips[0].begin_velocity == 2.0f);
    CHECK(s.regular.clips[0].end_velocity == 6.0f);
    CHECK((s.curves.button_time_max.x == std::array<float, 8>{4, 5, 6, 7, 8, 9, 10, 11}));
    CHECK((s.curves.button_time_max.y == std::array<float, 8>{12, 13, 14, 15, 16, 17, 18, 19}));
}
void missing_clip_metadata_is_reported_without_guessed_velocity() {
    Trees trees;
    trees.missing_end = true;
    const auto error = error_of([&] { detail::load_pushing_settings(Collections{}, trees); });
    CHECK(error.find("R_PUSHLSP_HSTR_N_0_CYC1: missing Vel_E") != std::string::npos);
}
} // namespace pushing

// ======================================================================
// skate-core player/offboard/twist_lean/tests.rs
namespace twist {
using offboard::TwistLeanObservation;
using offboard::TwistLeanState;
std::optional<TwistLeanObservation> observation(float right, float up, bool mirrored) {
    return TwistLeanObservation{right, up, mirrored};
}
void capture_preserves_twist_and_lean_after_physics_and_stance_change() {
    TwistLeanState state;
    state.begin(observation(0.25f, 0.75f, true));
    CHECK((state.update(false, observation(1.5f, 2.0f, false)) == TwistLeanState{-0.75f, 0.25f}));
    state.begin(observation(1.5f, 2.0f, false));
    CHECK((state.update(false, std::nullopt) == TwistLeanState{2.0f, 1.5f}));
}
void always_reads_live_angles_without_changing_capture() {
    TwistLeanState state;
    state.begin(observation(0.25f, 0.75f, false));
    CHECK((state.update(true, observation(1.5f, 2.0f, true)) == TwistLeanState{-2.0f, 1.5f}));
    CHECK((state.update(false, std::nullopt) == TwistLeanState{0.75f, 0.25f}));
}
void missing_original_components_preserve_capture_but_live_locals_start_zero() {
    TwistLeanState state;
    state.begin(observation(0.25f, 0.75f, false));
    state.begin(std::nullopt);
    CHECK((state.update(false, std::nullopt) == TwistLeanState{0.75f, 0.25f}));
    CHECK((state.update(true, std::nullopt) == TwistLeanState{}));
}
} // namespace twist

// ======================================================================
// skate-core player/offboard/toggle_board/tests.rs
namespace toggle {
using namespace offboard;
using namespace offboard::toggle_command;
ToggleBoardChannel live(float remaining, float elapsed) { return ToggleBoardChannel{true, remaining, elapsed}; }
ToggleBoardInput retrieve() {
    ToggleBoardInput input;
    input.retrieve_requested = true;
    input.retrieval_active = true;
    return input;
}
bool is_stop(const std::optional<ToggleBoardCommand>& c) { return c && std::holds_alternative<Stop>(*c); }
std::optional<ToggleBoardCommand> blend(ToggleBoardClip clip) { return ToggleBoardCommand{BlendTo{clip}}; }
std::optional<ToggleBoardCommand> sequence(ToggleBoardClip clip) { return ToggleBoardCommand{SequenceTo{clip}}; }

void retrieval_runs_into_cycle_and_out_with_pulse_only_on_cycle_entry() {
    ToggleBoardState state;
    auto input = retrieve();
    const auto start = state.update(input, ToggleBoardChannel{});
    CHECK(start.channel == blend(ToggleBoardClip::FrontInto));
    CHECK(start.retrieving && !start.retrieve);
    CHECK(!state.update(input, live(0.251f, 0.0f)).channel);
    const auto cycle = state.update(input, live(0.25f, 0.0f));
    CHECK(cycle.channel == sequence(ToggleBoardClip::FrontCycle));
    CHECK(cycle.retrieve);
    CHECK(!state.update(input, live(0.4f, 0.0f)).retrieve);
    CHECK(state.update(input, live(0.25f, 0.0f)).retrieve);
    input.holding_board = true;
    const auto out = state.update(input, live(0.4f, 0.0f));
    CHECK(out.channel == blend(ToggleBoardClip::FrontOut));
    CHECK(!out.retrieve);
    CHECK(!state.update(input, live(0.4f, 0.16666667f)).channel);
    const auto end = state.update(input, live(0.4f, 0.17f));
    CHECK((end.channel == std::optional<ToggleBoardCommand>{Stop{0.16666667f}}));
    CHECK(end.retrieving && end.yaw_pitch.has_value());
    CHECK(state.phase == ToggleBoardPhase::Idle);
    input.retrieve_requested = false;
    CHECK(state.update(input, ToggleBoardChannel{}) == ToggleBoardOutput{});
}
void drop_has_precedence_over_throw_and_playout_boundary_is_strict() {
    ToggleBoardState state;
    ToggleBoardInput input;
    input.holding_board = true;
    input.drop_requested = true;
    input.throw_requested = true;
    CHECK(state.update(input, ToggleBoardChannel{}).channel == blend(ToggleBoardClip::Drop));
    CHECK(!state.update(input, live(1.0f, 0.5f)).channel);
    CHECK(is_stop(state.update(input, live(1.0f, 0.5001f)).channel));
    input.drop_requested = false;
    CHECK(state.update(input, ToggleBoardChannel{}).channel == blend(ToggleBoardClip::Throw));
}
void physical_guards_prevent_new_requests_but_do_not_cancel_running_drop() {
    ToggleBoardState state;
    auto blocked = retrieve();
    blocked.retrieval_blocked = true;
    CHECK(state.update(blocked, ToggleBoardChannel{}) == ToggleBoardOutput{});
    auto grabbing = retrieve();
    grabbing.grabbing_object = true;
    CHECK(state.update(grabbing, ToggleBoardChannel{}) == ToggleBoardOutput{});
    auto holding = retrieve();
    holding.holding_board = true;
    CHECK(state.update(holding, ToggleBoardChannel{}) == ToggleBoardOutput{});
    ToggleBoardInput drop;
    drop.holding_board = true;
    drop.drop_requested = true;
    state.update(drop, ToggleBoardChannel{});
    auto grabbing_drop = drop;
    grabbing_drop.grabbing_object = true;
    const auto out = state.update(grabbing_drop, live(0.6f, 0.1f));
    CHECK(out.dropping);
    CHECK(state.phase == ToggleBoardPhase::DropPlaying);
}
void lost_retrieval_feedback_stops_before_possession_or_channel_checks() {
    ToggleBoardState state;
    state.update(retrieve(), ToggleBoardChannel{});
    state.update(retrieve(), live(0.25f, 0.0f));
    auto input = retrieve();
    input.retrieval_active = false;
    input.holding_board = true;
    const auto out = state.update(input, ToggleBoardChannel{});
    CHECK(is_stop(out.channel));
    CHECK(!out.retrieve);
}
void expired_into_channel_returns_idle_without_sending_stop() {
    for (const auto channel : {ToggleBoardChannel{}, live(0.0f, 1.0f)}) {
        ToggleBoardState state;
        state.update(retrieve(), ToggleBoardChannel{});
        const auto out = state.update(retrieve(), channel);
        CHECK(state.phase == ToggleBoardPhase::Idle);
        CHECK(!out.channel);
        CHECK(out.retrieving);
    }
}
void yaw_uses_back_selection_and_five_degree_per_update_limit() {
    ToggleBoardState state;
    auto input = retrieve();
    input.yaw_radians = -2.0f;
    input.pitch_radians = 0.5f;
    const auto out = state.update(input, ToggleBoardChannel{});
    CHECK(out.channel == blend(ToggleBoardClip::BackInto));
    const auto first = *out.yaw_pitch;
    CHECK((first == std::array<float, 2>{2.0f * 57.295776f, 0.5f * 57.295776f}));
    auto zero = input;
    zero.yaw_radians = 0.0f;
    const auto next = *state.update(zero, live(1.0f, 0.0f)).yaw_pitch;
    CHECK(next[0] == first[0] - 5.0f);
    state.begin();
    const auto reset = state.update(zero, ToggleBoardChannel{});
    CHECK(reset.channel == blend(ToggleBoardClip::FrontInto));
    CHECK((*reset.yaw_pitch)[0] == 0.0f);
}
void mirrored_yaw_applies_native_asymmetric_rear_sector_rule() {
    auto input = retrieve();
    input.yaw_radians = 2.0f;
    ToggleBoardState normal;
    const auto out = normal.update(input, ToggleBoardChannel{});
    CHECK((*out.yaw_pitch)[0] == -90.0f);
    CHECK(out.channel == blend(ToggleBoardClip::FrontInto));
    ToggleBoardState mirrored;
    auto mirrored_input = input;
    mirrored_input.mirrored = true;
    const auto mirrored_out = mirrored.update(mirrored_input, ToggleBoardChannel{});
    CHECK((*mirrored_out.yaw_pitch)[0] == 2.0f * 57.295776f);
    CHECK(mirrored_out.channel == blend(ToggleBoardClip::BackInto));
    ToggleBoardState rear;
    auto rear_input = input;
    rear_input.yaw_radians = 3.0f;
    CHECK((*rear.update(rear_input, ToggleBoardChannel{}).yaw_pitch)[0] == 180.0f);
}

// graph_host motion_offboard/toggle_board/tests.rs
ToggleBoardPhysical physical() {
    ToggleBoardPhysical p;
    p.holding_board = true;
    return p;
}
void dropping_terminal_tick_publishes_physical_attribute_and_animation_parameter() {
    ToggleBoardState state;
    state.phase = ToggleBoardPhase::DropPlaying;
    auto animation = test_animation();
    toggle_board(state, animation, BoardControls{}, physical(), false, update_phase);
    CHECK(animation.motion_attributes.size() == 1);
    if (!animation.motion_attributes.empty()) {
        CHECK(animation.motion_attributes[0].name == encode_name("OB_DroppingBoard"));
        CHECK(animation.motion_attributes[0].value == 1.0f);
    }
    CHECK(!animation.motion_intents.contains("OB_DroppingBoard"));
    // (pending_parameter(OB_DroppingBoard) == 1.0: settable queue not observable in C++.)
    CHECK(state.phase == ToggleBoardPhase::Idle);
}
void all_toggle_publications_reach_physics_attributes_and_animation_parameters() {
    // The reference calls its private publish/attribute helpers directly; here
    // the same three pulses are driven through the lifecycle (drop, retrieval
    // start, cycle entry) and their MG packet records checked in order.
    auto animation = test_animation();
    animation.skater_animation_flags = 0u;
    ToggleBoardState state;
    BoardControls drop;
    drop.drop_requested = true;
    toggle_board(state, animation, drop, physical(), false, update_phase);
    CHECK(animation.motion_attributes.size() == 1 && animation.motion_attributes.back().name == encode_name("OB_DroppingBoard"));
    animation.begin_graph_update();
    CHECK(animation.motion_attributes.empty());
    ToggleBoardState retrieval;
    auto loose = physical();
    loose.holding_board = false;
    loose.retrieval_active = true;
    BoardControls request;
    request.retrieve_requested = true;
    toggle_board(retrieval, animation, request, loose, false, update_phase); // start: into channel
    CHECK(animation.motion_attributes.size() == 1 &&
          animation.motion_attributes[0].name == encode_name("OB_RetrievingBoard"));
    CHECK(animation.channels.has(toggle_board_channel));
    animation.begin_graph_update();
    // Advance the into clip to its last quarter second, then enter the cycle.
    animation.channels.advance(9.8f, 0.0f);
    toggle_board(retrieval, animation, request, loose, false, update_phase);
    CHECK(retrieval.phase == ToggleBoardPhase::RetrieveCycle);
    CHECK(animation.motion_attributes.size() == 2);
    if (animation.motion_attributes.size() == 2) {
        CHECK(animation.motion_attributes[0].name == encode_name("OB_RetrievingBoard"));
        CHECK(animation.motion_attributes[1].name == encode_name("OB_RetrieveBoard"));
        for (const auto& a : animation.motion_attributes) CHECK(a.value == 1.0f);
    }
    // Yaw/pitch parameterize the retrieval tree; they are not MG packet records.
    for (const auto& a : animation.motion_attributes)
        CHECK(a.name != encode_name("yaw") && a.name != encode_name("pitch"));
    CHECK(!animation.motion_intents.contains("OB_RetrieveBoard"));
    animation.begin_graph_update();
    CHECK(animation.motion_attributes.empty());
}
void lifecycle_end_leaves_persistent_channel_and_begin_resets_state() {
    auto animation = test_animation();
    ChannelSettings settings;
    settings.priority = 0;
    settings.keep_alive = true;
    settings.mirrored = false;
    settings.speed = 1.0f;
    settings.blend_in = 0.0f;
    settings.blend_out = 0.0f;
    settings.hold_during_blend_in = false;
    settings.hold_during_blend_out = false;
    settings.use_attributes = false;
    animation.channels.insert(std::string(toggle_board_channel),
                              PlaybackTree{ClipNode{"test", PlaybackClip(301.f, 30.f, 1.f, 0, {})}}, settings);
    animation.channels.advance(0.3f, 0.0f);
    CHECK(std::fabs(animation.channels.elapsed(toggle_board_channel) - 0.3f) < 0.00001f);
    CHECK(animation.channels.elapsed("missing") == 0.0f);
    ToggleBoardState state;
    state.phase = ToggleBoardPhase::DropPlaying;
    toggle_board(state, animation, BoardControls{}, std::nullopt, std::nullopt, end_phase);
    CHECK(state.phase == ToggleBoardPhase::DropPlaying);
    toggle_board(state, animation, BoardControls{}, std::nullopt, std::nullopt, begin_phase);
    CHECK(state.phase == ToggleBoardPhase::Idle);
    animation.channels.advance(1.0f, 0.0f);
    animation.channels.retire();
    CHECK(animation.channels.has(toggle_board_channel));
}
void update_requires_completed_physical_and_mirror_owners() {
    // Reference error texts for an absent producer (not a reference test).
    auto animation = test_animation();
    ToggleBoardState state;
    CHECK(error_of([&] { toggle_board(state, animation, BoardControls{}, std::nullopt, false, update_phase); }) ==
          "ToggleBoard requires completed board-possession output (OffBoard36/40/304/311/313 and bundle28 byte87)");
    CHECK(error_of([&] { toggle_board(state, animation, BoardControls{}, physical(), std::nullopt, update_phase); }) ==
          "ToggleBoard requires the actual animation mirror state");
}
} // namespace toggle

// ======================================================================
// graph_host motion_offboard/runout/tests.rs
namespace runout {
using namespace offboard;
RunoutObservation observation() {
    return RunoutObservation{true,
                             {3.0f, 0.0f, 4.0f, 91.0f},
                             {0.0f, 0.0f, 2.0f, 0.0f},
                             {0.0f, 1.0f, 0.0f, 0.0f},
                             {0.0f, 0.0f, 1.0f, 0.0f},
                             false};
}
void offboard_selection_and_mirror_are_sampled_at_begin() {
    RunoutState state;
    runout_begin(state, observation());
    CHECK(state.speed_12 && std::fabs(*state.speed_12 - 5.0f) < 0.0001f);
    const float angle = state.angle_degrees_8;
    CHECK(angle > 36.0f && angle < 38.0f);
    auto mirrored = observation();
    mirrored.animation_mirrored = true;
    runout_begin(state, mirrored);
    CHECK(std::fabs(state.angle_degrees_8 + angle) < 0.0001f);
    mirrored.offboard_flag_331 = false;
    runout_begin(state, mirrored);
    CHECK(state.speed_12 && std::fabs(*state.speed_12 - 2.0f) < 0.0001f);
    CHECK(std::fabs(state.angle_degrees_8) < 0.01f);
}
void update_reuses_capture_and_preserves_queue_order_and_flags() {
    // Queue contents (BipedStartAngle then BipedSpeed) are not observable on
    // the C++ MotionAnimation; the capture reuse is.
    RunoutState state;
    runout_begin(state, observation());
    const RunoutState captured = state;
    auto animation = test_animation();
    runout_update(state, &animation);
    runout_begin(state, std::nullopt);
    runout_update(state, &animation);
    CHECK(state == captured);
}
void absent_begin_does_not_fabricate_speed_and_stationary_begin_is_valid() {
    RunoutState state;
    auto animation = test_animation();
    CHECK(error_of([&] { runout_update(state, &animation); }) == "AddRunoutAttribs speed12 has no successful Begin observation");
    runout_update(state, nullptr);
    auto input = observation();
    input.offboard_velocity_128 = {0.0f, 0.0f, 0.0f, 0.0f};
    runout_begin(state, input);
    CHECK(state.angle_degrees_8 == 0.0f);
    CHECK(state.speed_12 == std::optional<float>(0.0f));
    runout_update(state, &animation);
}
} // namespace runout

// ======================================================================
// graph_host motion_offboard/match_air_time/tests.rs
namespace air_time {
using namespace offboard;
void match_air_time_first_update_and_reentry_skip_seek_then_use_remaining_over_total() {
    MatchAirTimeState state;
    state.begin(0.4f, 0.8f, {0.0f, 0.0f, 0.0f, 0.0f});
    CHECK(!state.seek_fraction(0.4f, 0.8f));
    state.first_update = false;
    CHECK(state.seek_fraction(0.4f, 0.8f) == std::optional<float>(0.5f));
    CHECK(state.seek_fraction(1.0f, 0.8f) == std::optional<float>(0.0f));
    CHECK(state.seek_fraction(-0.1f, 0.8f) == std::optional<float>(1.0f));
    CHECK(!state.seek_fraction(0.0f, 0.0f));
    state.begin(0.8f, 1.0f, {1.0f, 1.0f, 1.0f, 1.0f});
    CHECK(!state.seek_fraction(0.4f, 1.0f));
}
void match_air_time_bounds_displacement_by_xyz_length_and_scales_all_lanes() {
    CHECK((bounded_translation({0.0f, 0.0f, 0.0f, 0.0f}) == std::array<float, 4>{0.0f, 0.0f, 0.0f, 0.0f}));
    CHECK((bounded_translation({0.001f, 0.0f, 0.0f, 7.0f}) == std::array<float, 4>{0.001f, 0.0f, 0.0f, 7.0f}));
    const auto bounded = bounded_translation({0.0f, 3.0f, 4.0f, 10.0f});
    const std::array<float, 4> expected{0.0f, 1.2f, 1.6f, 4.0f};
    for (std::size_t i = 0; i < 4; ++i) CHECK(std::fabs(bounded[i] - expected[i]) < 0.00001f);
}
void match_air_time_publishes_five_selection_parameters_from_correct_owners() {
    // The five queued values are not observable on the C++ MotionAnimation;
    // the latch and the retained owners are.
    auto animation = test_animation();
    MatchAirTimeState state;
    state.begin(0.3f, 0.7f, {1.0f, 1.0f, 1.0f, 1.0f});
    state.update(animation, 0.6f, 0.9f, {0.0f, 0.5f, 1.0f, 0.0f});
    CHECK(state.cadence_start == 0.3f && state.duration == 0.9f);
    CHECK((state.translation == std::array<float, 4>{0.0f, 0.5f, 1.0f, 0.0f}));
    CHECK(!state.first_update);
}
} // namespace air_time

// ======================================================================
// graph_host motion_offboard/body_tweak/tests.rs
namespace body_tweak {
using namespace offboard;
void native_air_tweak_release_latch_keeps_signed_axes_and_strict_counter() {
    BodyTweakState state;
    CHECK((state.gates(1.0f, 0.0f, false, 0.0f) == std::pair<bool, bool>{false, false}));
    state.ticks = 80;
    CHECK(!state.gates(1.0f, 0.0f, false, 0.0f).first);
    state.ticks = 81;
    CHECK(state.gates(1.0f, 0.0f, false, 0.0f).first);
    state.begin();
    CHECK(state.gates(-1.0f, 0.0f, false, 0.0f).first);
    state.begin();
    CHECK(!state.gates(std::nullopt, 0.0f, false, 0.0f).first);
    CHECK(!state.released); // both native intent lookups must succeed to release
    CHECK((state.gates(0.0f, 0.0f, false, 4.0f) == std::pair<bool, bool>{false, false}));
    CHECK((state.gates(0.0f, 0.0f, false, 4.01f) == std::pair<bool, bool>{false, true}));
    CHECK((state.gates(1.0f, 0.0f, true, 0.0f) == std::pair<bool, bool>{true, true}));
}
void native_air_tweak_begin_preserves_filters_and_center_request_decays_them() {
    BodyTweakState state;
    state.filter(1.0f, -1.0f, false);
    CHECK((state.axes == std::array<float, 2>{0.15f, -0.15f}));
    state.begin();
    CHECK((state.axes == std::array<float, 2>{0.15f, -0.15f}));
    state.filter(-1.0f, 1.0f, true);
    CHECK((state.axes == std::array<float, 2>{0.15f * 0.85f, -0.15f * 0.85f}));
    CHECK(state.ticks == 0);
    CHECK(!state.released && !state.into_started && !state.cycle_started);
}
void synthetic_center_request_starts_into_channel_and_sets_owner_bits() {
    // Not a reference test: one synthetic Update through the channel owner.
    auto animation = test_animation();
    const auto settings = [] {
        const std::vector<graph::GraphAttribute> none;
        return parse_body_tweak(graph::Attributes(none));
    }();
    wipeout::Controls controls;
    BodyTweakState state;
    state.begin();
    animation.motion_intents.insert("OB_DoAirBodyTweak", 1.0f);
    // Absent SkaterAnim flag owner: channel tree construction (AddBindPose) fails first.
    CHECK(error_of([&] { state.update(settings, animation, controls, BodyTweakPhysical{2.0f, 0.0f, false}); }) ==
          "Animation construction requires actual SkaterAnim flags");
    animation.skater_animation_flags = 0u;
    state.begin();
    state.update(settings, animation, controls, BodyTweakPhysical{2.0f, 0.0f, false});
    CHECK(state.into_started && !state.cycle_started);
    CHECK(animation.channels.has(body_tweak_channel));
    CHECK(controls.seed_from_air_tweak);
    CHECK((*animation.skater_animation_flags & 0x8000u) != 0);
    CHECK(state.ticks == 1);
    // Near landing: one-frame request bit 16 only.
    state.update(settings, animation, controls, BodyTweakPhysical{0.05f, 0.0f, false});
    CHECK((*animation.skater_animation_flags & 0x10000u) != 0);
    state.end(animation);
}
} // namespace body_tweak

// ======================================================================
// graph_host tests/pushing_metadata.rs (data-gated), plus a field check
// against the flattened reference collections listing.
std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> out;
    std::string part;
    std::istringstream in(line);
    while (std::getline(in, part, '\t')) out.push_back(part);
    return out;
}
std::vector<std::uint32_t> hex_words(const std::string& hex) {
    std::vector<std::uint32_t> words;
    for (std::size_t i = 0; i + 8 <= hex.size(); i += 8) words.push_back(static_cast<std::uint32_t>(std::stoul(hex.substr(i, 8), nullptr, 16)));
    return words;
}

void stock_push_metrics_load_through_the_runtime_data_path(const std::filesystem::path& asset_root,
                                                           const std::filesystem::path& game_data) {
    const auto db = game_data / "big" / "db.big";
    const auto bank = asset_root / "private" / "stock" / "data" / "anim" / "OnBoard.abin";
    if (!std::filesystem::exists(db) || !std::filesystem::exists(bank)) {
        std::printf("skip stock PushingSettings: needs %s and %s\n", db.string().c_str(), bank.string().c_str());
        return;
    }
    const auto collections = StockCollections::load(db);
    const AnimationMetadata metadata = AnimationBanks::load(asset_root).metadata();
    const auto settings = push::load_pushing_settings(collections, metadata);
    for (const auto* group : {&settings.regular, &settings.mongo})
        for (const auto& clip : group->clips) {
            CHECK(std::isfinite(clip.length) && clip.length > 0.0f);
            CHECK(clip.end_velocity > clip.begin_velocity);
        }
    // Distinct authored timings must survive data conversion and dispatch.
    CHECK(settings.regular.clips[0].length != settings.mongo.clips[0].length);
    for (const auto* group : {&settings.regular, &settings.mongo}) {
        std::printf("%s:", group == &settings.regular ? "regular" : "mongo");
        for (const auto& c : group->clips) std::printf(" {%.9g %.9g %.9g}", c.length, c.begin_velocity, c.end_velocity);
        std::printf("\n");
    }

    // The same tree source through the trait object path.
    push::MetadataPushTrees trees(metadata);
    CHECK(push::load_pushing_settings(collections, trees).mongo == settings.mongo);

    const auto listing = std::filesystem::path(__FILE__).parent_path() / ".." / ".." / ".." / "research" / "private" /
                         "anim-collections" / "collections.tsv";
    std::ifstream in(listing);
    if (!in) {
        std::printf("skip collections.tsv field check: %s absent\n", listing.string().c_str());
        return;
    }
    std::map<std::string, std::string> payload;
    for (std::string line; std::getline(in, line);) {
        const auto columns = split(line);
        if (columns.size() >= 7 && columns[0] == "anim_motion" && columns[1] == "pushing") payload[columns[3]] = columns[6];
    }
    const auto float_field = [&](const char* name, float value) {
        const auto it = payload.find(name);
        CHECK(it != payload.end());
        if (it == payload.end()) return;
        const auto words = hex_words(it->second);
        CHECK(words.size() == 1 && words[0] == std::bit_cast<std::uint32_t>(value));
    };
    float_field("pushing_usemaxpushfromteleporttime", settings.teleport_window);
    float_field("max_holding_acc", settings.maximum_holding_acceleration);
    float_field("dynamic_out_factor_speed_vs_acc", settings.out_speed_weight);
    float_field("last_push_out_time", settings.maximum_out_factor);
    const auto graph_field = [&](const char* name, const PointGraph<8>& graph) {
        const auto it = payload.find(name);
        CHECK(it != payload.end());
        if (it == payload.end()) return;
        const auto words = hex_words(it->second);
        CHECK(words.size() == 20);
        if (words.size() != 20) return;
        for (std::size_t i = 0; i < 8; ++i) {
            CHECK(words[4 + i] == std::bit_cast<std::uint32_t>(graph.x[i]));
            CHECK(words[12 + i] == std::bit_cast<std::uint32_t>(graph.y[i]));
        }
    };
    graph_field("button_time_max", settings.curves.button_time_max);
    graph_field("button_time_to_dv", settings.curves.button_time_to_dv);
    graph_field("blend_speed_over_frames", settings.curves.blend_speed_over_frames);
    graph_field("blend_acc_over_frames", settings.curves.blend_acc_over_frames);
    std::printf("stock PushingSettings checked against %zu anim_motion/pushing listing fields\n", payload.size());
}

} // namespace

int main(int argc, char** argv) {
#define RUN(f) run(#f, f)
    RUN(behaviors::unequal_clip_lengths_require_distance_weighted_velocity_blend);
    RUN(behaviors::authored_bounds_cap_begin_speed_and_strength_before_blending);
    RUN(behaviors::out_factor_combines_normalized_speed_strength_then_caps_at_stock_limit);
    RUN(behaviors::init_push_preserves_out_factor_and_marks_all_blends_uninitialized);
    RUN(behaviors::teleport_push_evaluates_previous_held_time_before_advancing);
    RUN(behaviors::first_push_release_latches_until_fresh_activation);
    RUN(behaviors::holding_first_cap_can_reduce_strength_but_next_hold_is_uncapped);
    RUN(behaviors::released_first_and_new_push_checks_can_cascade_in_one_update);
    RUN(behaviors::out_distance_uses_live_foot_and_deck_axes_with_only_z_flipped);
    RUN(push_brake_uses_ground_angle_and_skeleton_override);
    RUN(pushing::authored_defaults_match_tu3_factories);
    RUN(pushing::first_update_only_blends_once_per_activation_and_publishes_in_source_order);
    RUN(pushing::target_and_out_factor_select_attributes_using_switch_state);
    RUN(pushing::push_out_projects_actual_selected_foot_and_publishes_only_on_begin);
    RUN(pushing::settable_sink_updates_first_matching_name_and_sequence_without_reordering);
    RUN(pushing::metadata_loader_uses_all_eight_authored_names_and_last_matching_attribute);
    RUN(pushing::missing_clip_metadata_is_reported_without_guessed_velocity);
    RUN(twist::capture_preserves_twist_and_lean_after_physics_and_stance_change);
    RUN(twist::always_reads_live_angles_without_changing_capture);
    RUN(twist::missing_original_components_preserve_capture_but_live_locals_start_zero);
    RUN(toggle::retrieval_runs_into_cycle_and_out_with_pulse_only_on_cycle_entry);
    RUN(toggle::drop_has_precedence_over_throw_and_playout_boundary_is_strict);
    RUN(toggle::physical_guards_prevent_new_requests_but_do_not_cancel_running_drop);
    RUN(toggle::lost_retrieval_feedback_stops_before_possession_or_channel_checks);
    RUN(toggle::expired_into_channel_returns_idle_without_sending_stop);
    RUN(toggle::yaw_uses_back_selection_and_five_degree_per_update_limit);
    RUN(toggle::mirrored_yaw_applies_native_asymmetric_rear_sector_rule);
    RUN(toggle::dropping_terminal_tick_publishes_physical_attribute_and_animation_parameter);
    RUN(toggle::all_toggle_publications_reach_physics_attributes_and_animation_parameters);
    RUN(toggle::lifecycle_end_leaves_persistent_channel_and_begin_resets_state);
    RUN(toggle::update_requires_completed_physical_and_mirror_owners);
    RUN(runout::offboard_selection_and_mirror_are_sampled_at_begin);
    RUN(runout::update_reuses_capture_and_preserves_queue_order_and_flags);
    RUN(runout::absent_begin_does_not_fabricate_speed_and_stationary_begin_is_valid);
    RUN(air_time::match_air_time_first_update_and_reentry_skip_seek_then_use_remaining_over_total);
    RUN(air_time::match_air_time_bounds_displacement_by_xyz_length_and_scales_all_lanes);
    RUN(air_time::match_air_time_publishes_five_selection_parameters_from_correct_owners);
    RUN(body_tweak::native_air_tweak_release_latch_keeps_signed_axes_and_strict_counter);
    RUN(body_tweak::native_air_tweak_begin_preserves_filters_and_center_request_decays_them);
    RUN(body_tweak::synthetic_center_request_starts_into_channel_and_sets_owner_bits);
    if (argc >= 3) {
        run("stock_push_metrics_load_through_the_runtime_data_path",
            [&] { stock_push_metrics_load_through_the_runtime_data_path(argv[1], argv[2]); });
    } else {
        std::printf("skip stock PushingSettings: usage %s ASSET_ROOT GAME_DATA_DIR\n", argv[0]);
    }
    if (failures != 0) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("all passed\n");
    return 0;
}
