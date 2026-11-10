// Grind + sliding + wipeout + hand (Shove) MotionGraph families (motion_family_grind).
// Usage: skate3_anim_motion_family_grind ASSET_ROOT GAME_DATA_DIR [COLLECTIONS_TSV]
//
// Ported Rust tests (expected values kept exactly):
//   skate-core animation/grind_control/tests.rs (all five),
//   skate-game graph_host/motion_grind/tests.rs (all six), tests/conditions.rs
//   (both), tests/routing.rs (both), animation_owner_tests.rs (both),
//   motion_hand_services/tests.rs (all five),
//   graph_host/tests/motion_slide.rs slide_direction_preserves_native_unordered_threshold_branch
//   and (data-gated: stock graph, banks and db.big)
//   stock_slide_lifecycle_shares_turning_latch_and_captured_stance and
//   stock_slide_deceleration_uses_ground_frame_and_resets_on_entry.
// C++-only checks (the reference has no unit tests for these paths): Shove
// channel lifecycle and wipeout lifecycle structure (no invented numeric
// expectations), grind host routing on the stock graph.
// Data-gated: the grind / power_slide / wipeout settings loaded from db.big and
// compared word for word with the flattened reference JSON listing.
// Proprietary data is only read at runtime, never embedded.
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/motion_host.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <numbers>
#include <sstream>
#include <tuple>

using namespace skate3::anim;
namespace motion = skate3::anim::motion;
namespace grind = skate3::anim::motion::grind;
namespace sliding = skate3::anim::motion::sliding;
namespace wipeout = skate3::anim::motion::wipeout;
namespace hand = skate3::anim::motion::hand;
namespace control = skate3::anim::core::grind_control;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAIL %s\n", what.c_str());
        ++failures;
    }
}
std::uint32_t word(float v) { return std::bit_cast<std::uint32_t>(v); }

template <class F>
bool throws(F&& f) {
    try {
        f();
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

std::vector<graph::GraphAttribute> attributes(std::initializer_list<std::pair<const char*, const char*>> pairs) {
    std::vector<graph::GraphAttribute> out;
    for (const auto& [name, text] : pairs) out.push_back(graph::GraphAttribute{name, text, 0, 0});
    return out;
}

// ---------------------------------------------------------------- skate-core grind_control/tests.rs
control::FadeSettings fade_settings() { return control::FadeSettings{1.0f, 1.0f, 0.25f, 0.5f}; }

void grind_control_tests() {
    {   // fade_skips_first_update_then_accelerates_and_reverses_without_dt_scaling
        control::Fade a{};
        check(a.begin(-1.0f, 1.0f, 0.0f) == 0.0f, "fade begin value");
        check(!a.update(10.0f, 1.0f, fade_settings()), "first update is skipped");
        check(a.elapsed == 0.0f, "first update leaves elapsed");
        control::Fade b = a;
        check(a.update(0.01f, 1.0f, fade_settings()) == std::optional<float>(0.25f), "fade a 0.25");
        check(b.update(0.5f, 1.0f, fade_settings()) == std::optional<float>(0.25f), "fade b 0.25");
        check(a.elapsed != b.elapsed, "dt affects elapsed only");
        check(a.update(0.01f, 1.0f, fade_settings()) == std::optional<float>(0.75f), "fade 0.75");
        check(a.update(0.01f, -1.0f, fade_settings()) == std::optional<float>(1.0f), "fade 1.0");
        check(a.step == 0.25f, "reversal must decelerate the retained step");
        check(a.update(0.01f, -1.0f, fade_settings()) == std::optional<float>(1.0f), "fade 1.0 again");
        check(a.update(0.01f, -1.0f, fade_settings()) == std::optional<float>(0.75f), "fade back to 0.75");
    }
    {   // fade_target_accumulates_and_begin_discards_previous_run
        control::Fade a{};
        a.begin(-2.0f, 2.0f, 9.0f);
        check(a.value == 2.0f && a.target == 2.0f, "begin bounds twist");
        a.update(1.0f, 0.0f, fade_settings());
        a.update(1.0f, -0.25f, fade_settings());
        check(a.target == 1.75f, "target 1.75");
        a.update(1.0f, -0.25f, fade_settings());
        check(a.target == 1.5f, "target 1.5");
        a.begin(-1.0f, 1.0f, -9.0f);
        check(a.value == -1.0f && a.target == -1.0f && a.step == 0.0f && a.elapsed == 0.0f, "begin discards previous run");
        check(a.just_began, "begin latches");
    }
    // crouch_obeys_physical_minimum_and_two_sided_rate_limit
    check(control::crouch(1.0f, 0.0f, 0.75f, 0.25f, 1.0f, 2.0f, 0.125f) == 0.75f, "crouch 1");
    check(control::crouch(0.75f, 0.0f, 0.75f, 0.25f, 1.0f, 2.0f, 0.125f) == 0.5f, "crouch 2");
    check(control::crouch(0.25f, 0.0f, 0.0f, 0.25f, 1.0f, 2.0f, 0.125f) == 0.5f, "crouch 3");
    check(control::crouch(1.0f, 0.5f, 0.0f, 0.25f, 1.0f, 10.0f, 1.0f) == 0.5f, "crouch 4");
    // physical_twist_is_mirrored_exactly_once
    check(control::mirrored_twist(0.25f, false) == 0.25f, "unmirrored twist");
    check(control::mirrored_twist(0.25f, true) == std::numbers::pi_v<float> - 0.25f, "mirrored positive twist");
    check(control::mirrored_twist(-0.25f, true) == -std::numbers::pi_v<float> + 0.25f, "mirrored negative twist");
    // facing_uses_cross_y_and_both_flags_including_zero_boundary
    for (const bool ground : {false, true}) {
        for (const bool mirror : {false, true}) {
            check(control::facing::backwards({1.0f, 8.0f, 0.0f}, {0.0f, 3.0f, -1.0f}, ground, mirror) == (true ^ ground ^ mirror),
                  "facing positive side");
            check(control::facing::backwards({1.0f, 8.0f, 0.0f}, {0.0f, 3.0f, 1.0f}, ground, mirror) == (ground ^ mirror),
                  "facing negative side");
            check(control::facing::backwards({0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, ground, mirror) == (ground ^ mirror),
                  "facing zero boundary");
        }
    }
    // The other cross-product term is not interchangeable with a board Z test.
    check(control::facing::backwards({0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f}, false, false), "facing other cross term");
}

// ---------------------------------------------------------------- motion_grind tests/fixture.rs
struct Owner final : grind::Animation {
    explicit Owner(PlaybackTree t) : tree(std::move(t)) {}
    PlaybackTree tree;
    SettableAttributes pending;
    std::vector<MotionGraphAttribute> packets;
    IntentMap intents;
    std::size_t applications{};
    void set_attribute(const SettableAttribute& a) override { pending.set(a); }
    void apply_parameters() override {
        tree.set_attributes(pending.entries());
        pending.clear();
        ++applications;
    }
    bool query_current_attribute(const AttributeName& name, std::uint32_t mask, AnimationAttribute& out) const override {
        return tree.query_attribute(name, mask, out);
    }
    void emit_packet(const AttributeName& name, float value) override { packets.push_back({name, value}); }
    std::optional<float> intent(std::string_view name) const override { return intents.get(name); }
};

PlaybackTree clip(std::optional<float> twist, float height) {
    std::vector<PlaybackClipAttribute> list{{encode_name("height"), 0, -1.0f, -1.0f, {word(height)}}};
    if (twist) list.push_back({encode_name("twist"), 0, -1.0f, -1.0f, {word(*twist)}});
    return PlaybackTree{ClipNode{"independent-test", PlaybackClip(61.0f, 60.0f, 1.0f, 0, std::move(list))}};
}
PlaybackTree blend() {
    std::vector<PlaybackTree> children;
    children.push_back(clip(-2.0f, 0.0f));
    children.push_back(clip(4.0f, 0.0f));
    return PlaybackTree{PhaseBlend(encode_name("twist"), std::move(children))};
}
PlaybackTree height_dependent_blend() {
    const auto branch = [](float a, float b) {
        std::vector<PlaybackTree> children;
        children.push_back(clip(a, 0.0f));
        children.push_back(clip(b, 1.0f));
        return PlaybackTree{PhaseBlend(encode_name("height"), std::move(children))};
    };
    std::vector<PlaybackTree> children;
    children.push_back(branch(-1.0f, -2.0f));
    children.push_back(branch(2.0f, 4.0f));
    return PlaybackTree{PhaseBlend(encode_name("twist"), std::move(children))};
}

grind::Settings grind_settings() {
    grind::Settings s;
    s.height = {0.25f, 1.0f, 2.0f};
    s.fade = control::FadeSettings{1.0f, 1.0f, 0.25f, 0.5f};
    return s;
}
grind::Physical grind_physical() {
    grind::Physical p;
    p.grinding = true;
    p.grind_name = encode_name("FS_50_50");
    p.ground_axis = {1.0f, 0.0f, 0.0f};
    p.board_axis = {0.0f, 0.0f, -1.0f};
    p.ground_flag_273 = false;
    p.animation_mirrored = false;
    p.height = 1.0f;
    p.crouch = 0.75f;
    p.twist = 0.0f;
    return p;
}

void grind_tests() {
    const std::optional<grind::Settings> settings = grind_settings();
    {   // parser_preserves_authored_crouch_name_and_rejects_missing_fade_attributes
        auto a = attributes({{"name", "ControlGrindCrouch"}, {"driveDistToCom", "CustomHeight"}});
        const auto op = grind::parse(graph::Attributes(a));
        check(op && std::holds_alternative<grind::Crouch>(*op) && std::get<grind::Crouch>(*op).height == encode_name("CustomHeight"),
              "parser keeps authored crouch name");
        auto b = attributes({{"name", "GrindControlFade"}});
        check(throws([&] { grind::parse(graph::Attributes(b)); }), "GrindControlFade without attributes is an error");
    }
    {   // creates_ordered_packets_not_intents_or_settable_parameters
        Owner a(blend());
        grind::State state;
        a.intents.insert("retained", 0.5f);
        const auto before = a.intents;
        grind::execute(state, grind::CreateAttributes{}, 0, 0.1f, settings, grind_physical(), a);
        check(a.packets.empty(), "Begin emits no packet");
        grind::execute(state, grind::CreateAttributes{}, 1, 0.1f, settings, grind_physical(), a);
        check(a.packets.size() == 2 && a.packets[0].name == encode_name("FS_50_50") && a.packets[0].value == 1.0f &&
                  a.packets[1].name == encode_name("GrindFacingBackwards") && a.packets[1].value == 1.0f,
              "ordered grind packets");
        check(a.intents == before, "packets are not intents");
        check(a.pending.entries().empty(), "packets are not settable parameters");
        auto p = grind_physical();
        p.grinding = false;
        grind::execute(state, grind::CreateAttributes{}, 1, 0.1f, settings, p, a);
        check(a.packets.size() == 2, "no packets while not grinding");
    }
    {   // crouch_begins_from_physical_height_updates_authored_parameter_and_ends_silently
        Owner a(blend());
        grind::State state;
        const grind::Operation op = grind::Crouch{encode_name("custom")};
        check(throws([&] { grind::execute(state, op, 1, 0.125f, settings, grind_physical(), a); }), "crouch Update before Begin");
        grind::execute(state, op, 0, 0.125f, settings, grind_physical(), a);
        check(a.pending.entries().empty(), "crouch Begin writes nothing");
        grind::execute(state, op, 1, 0.125f, settings, grind_physical(), a);
        check(!a.pending.entries().empty(), "crouch Update writes");
        if (!a.pending.entries().empty()) {
            const auto entry = a.pending.entries()[0];
            check(entry.name == encode_name("custom") && entry.value == 0.75f && !entry.normalized && entry.sequence_id == -1,
                  "crouch parameter (custom, 0.75, false, -1)");
        }
        a.pending.clear();
        grind::execute(state, op, 2, 0.125f, settings, grind_physical(), a);
        check(a.pending.entries().empty(), "crouch End writes nothing");
    }
    {   // fade_begin_applies_height_before_endpoints_and_keeps_live_tree_effects
        Owner a(height_dependent_blend());
        grind::State state;
        const grind::Operation op = grind::Fade{encode_name("height"), encode_name("twist"), "balance"};
        auto p = grind_physical();
        p.twist = 3.0f;
        grind::execute(state, op, 0, 0.1f, settings, p, a);
        check(a.applications == 2, "two endpoint applications");
        check(state.fade && state.fade->minimum == -2.0f && state.fade->maximum == 4.0f && state.fade->value == 3.0f,
              "fade endpoints (-2, 4, 3)");
        check(a.pending.entries().size() == 1, "one pending twist");
        check(!a.pending.entries().empty() && !a.pending.entries()[0].normalized, "twist is not normalized");
        a.apply_parameters();
        AnimationAttribute out = MotionGraphAttribute{encode_name("twist"), 0.0f}.to_animation();
        check(a.query_current_attribute(encode_name("twist"), 15, out), "twist query found");
        check(out.payload[0] && std::bit_cast<float>(*out.payload[0]) == 3.0f, "twist applied 3.0");
        grind::execute(state, op, 1, 0.1f, settings, p, a);
        check(a.pending.entries().empty(), "first Update emitted a new value");
    }
    {   // endpoint_miss_keeps_original_zero_or_partial_output
        Owner missing(clip(std::nullopt, 0.0f));
        check(grind::endpoints(missing, encode_name("twist")) == std::array<float, 2>{0.0f, 0.0f}, "missing endpoints stay zero");
        std::vector<PlaybackTree> children;
        children.push_back(clip(-2.0f, 0.0f));
        children.push_back(clip(std::nullopt, 1.0f));
        Owner partial(PlaybackTree{PhaseBlend(encode_name("height"), std::move(children))});
        check(grind::endpoints(partial, encode_name("twist")) == std::array<float, 2>{-2.0f, -2.0f}, "partial endpoints kept");
    }
    // endpoint_root_query_respects_sequence_vs_blend_without_forcing_destination
    for (const auto& [kind, expected] : {std::pair{2u, std::array<float, 2>{-2.0f, 4.0f}}, std::pair{4u, std::array<float, 2>{-9.0f, -9.0f}}}) {
        PlaybackTransition transition(clip(-9.0f, 0.0f), blend(), TransitionSettings{kind, 0.5f, 0, 0, false});
        Owner a(PlaybackTree{std::move(transition)});
        check(grind::endpoints(a, encode_name("twist")) == expected, "transition root endpoints kind " + std::to_string(kind));
    }
}

// motion_grind/tests/conditions.rs
void grind_condition_tests() {
    using grind::conditions::Condition;
    grind::conditions::Physical p{false, 4, 1, 2, true, 0.125f, true};
    const auto c = [](Condition::Kind kind, bool forwards = false, std::uint32_t value = 0) {
        Condition condition;
        condition.kind = kind;
        condition.forwards = forwards;
        condition.value = value;
        return condition;
    };
    using K = Condition::Kind;
    check(grind::conditions::evaluate(c(K::BluntingBackslash), p), "blunting backslash");
    check(grind::conditions::evaluate(c(K::TrickOutType, false, 2), p), "trick out type");
    check(grind::conditions::evaluate(c(K::LandingIntoGrind), p), "landing into grind");
    check(grind::conditions::evaluate(c(K::DroppingIn), p), "dropping in");
    check(!grind::conditions::evaluate(c(K::Approach, true), p), "approach needs filtered grinding");
    p.filtered_grinding_80 = true;
    // TU3 82BBDC80: Facing "F" matches word 268 == 0, otherwise == 1 (approach_268 starts at 1 here).
    check(!grind::conditions::evaluate(c(K::Approach, true), p), "approach 1 is not forwards");
    check(grind::conditions::evaluate(c(K::Approach, false), p), "approach 1 is backwards");
    p.approach_268 = 0;
    check(grind::conditions::evaluate(c(K::Approach, true), p), "approach 0 is forwards");
    check(!grind::conditions::evaluate(c(K::Approach, false), p), "approach 0 is not backwards");
    p.air_time_184 = 0.2f;
    check(!grind::conditions::evaluate(c(K::LandingIntoGrind), p), "landing window is strict");
    p.air_time_184 = 0.0f;
    p.air_grind_443 = false;
    check(!grind::conditions::evaluate(c(K::LandingIntoGrind), p), "landing needs air grind");

    // approach_case_folds_facing_but_trick_out_type_uses_exact_strings
    auto a = attributes({{"name", "IsGrindApproach"}, {"Facing", "f"}});
    check(grind::conditions::parse(graph::Attributes(a)) == std::optional<Condition>(c(K::Approach, true)), "approach folds facing");
    for (const auto& [name, value] : {std::pair{"normal", 0u}, std::pair{"left", 1u}, std::pair{"right", 2u}}) {
        auto t = attributes({{"name", "GrindTrickOutTypeAllowed"}, {"type", name}});
        check(grind::conditions::parse(graph::Attributes(t)) == std::optional<Condition>(c(K::TrickOutType, false, value)),
              std::string("trick out type ") + name);
    }
    auto bad = attributes({{"name", "GrindTrickOutTypeAllowed"}, {"type", "Left"}});
    check(throws([&] { grind::conditions::parse(graph::Attributes(bad)); }), "trick out type is exact");
}

// motion_grind/tests/routing.rs
void grind_routing_tests() {
    motion::MotionFactory factory;
    const graph::Node node{graph::NodeKind::State, 0};
    for (const char* name : {"CreateGrindAttributes", "ControlGrindCrouch", "GrindControlFade"}) {
        auto a = attributes({{"name", name},
                             {"distBoardToCogAnimAttribute", "height"},
                             {"twistAnimAttribute", "twist"},
                             {"twistMGIntent", "GrindBalanceX"}});
        const auto op = factory.create(graph::OperationKind::Behavior, node, graph::Attributes(a));
        check(op && std::holds_alternative<motion::op::Grind>(*op), std::string("factory routes ") + name + " to grind");
        check(!motion::stock::recognizes(name), std::string("stock gameplay does not claim ") + name);
    }
    for (const char* name : {"IsGrindBluntingBackslash", "IsGrindApproach", "GrindTrickOutTypeAllowed", "IsLandingIntoGrind", "IsDroppingIn"}) {
        auto a = attributes({{"name", name}, {"type", "right"}, {"Facing", "B"}});
        const auto op = factory.create(graph::OperationKind::Condition, node, graph::Attributes(a));
        const auto* leaf = op ? std::get_if<motion::op::Condition>(&*op) : nullptr;
        check(leaf && std::holds_alternative<grind::conditions::Condition>(leaf->condition),
              std::string("factory routes ") + name + " to grind conditions");
        check(!motion::stock::recognizes_condition(name), std::string("stock conditions do not claim ") + name);
    }
    // production_factory_preserves_required_grind_attribute_errors
    for (const auto& [name, kind] : {std::pair{"GrindControlFade", graph::OperationKind::Behavior},
                                     std::pair{"GrindTrickOutTypeAllowed", graph::OperationKind::Condition}}) {
        auto a = attributes({{"name", name}});
        check(throws([&] { factory.create(kind, node, graph::Attributes(a)); }), std::string("factory keeps the error for ") + name);
    }
}

// motion_grind/animation_owner_tests.rs. The reference test assigns the owner's
// private current tree directly; here the same PhaseBlend becomes the current
// root through MotionAnimation::play (unmirrored flags 0 add only the BindPose
// wrapper, whose query forwards to the motion unchanged).
MotionAnimation grind_owner() {
    MotionAnimation owner([](const std::string&, std::span<const std::pair<AttributeName, AttributeName>>) {
        const auto clip_of = [](float value) {
            return PlaybackTree{ClipNode{"independent-grind-test",
                                         PlaybackClip(61.0f, 60.0f, 1.0f, 0, {{encode_name("twist"), 0, -1.0f, -1.0f, {word(value)}}})}};
        };
        std::vector<PlaybackTree> children;
        children.push_back(clip_of(-2.0f));
        children.push_back(clip_of(4.0f));
        return PlaybackTree{PhaseBlend(encode_name("twist"), std::move(children))};
    });
    owner.skater_animation_flags = 0u;
    PlaybackRequest request;
    request.animation = "independent-grind-test";
    request.transition = TransitionSettings{1, 0.0f, 0, 0, false};
    check(owner.play(request), "owner fixture plays its tree");
    return owner;
}

void grind_owner_tests() {
    {   // actual_motion_animation_adapter_uses_live_queue_root_and_packet_owner
        auto owner = grind_owner();
        owner.motion_intents.insert("unchanged", 0.25f);
        // The probe must replace this queued attribute, not append a duplicate
        // that an actual PhaseBlend would read first and use for both endpoints.
        owner.set_attribute(SettableAttribute{encode_name("twist"), 0.5f, true, -1});
        grind::OwnerAnimation adapter(owner);
        check(grind::endpoints(adapter, encode_name("twist")) == std::array<float, 2>{-2.0f, 4.0f}, "owner endpoints");
        check(!owner.pending_parameter(encode_name("twist")), "owner queue consumed");
        AnimationAttribute out = MotionGraphAttribute{encode_name("twist"), 0.0f}.to_animation();
        check(adapter.query_current_attribute(encode_name("twist"), 15, out), "owner query found");
        check(out.payload[0] && std::bit_cast<float>(*out.payload[0]) == 4.0f, "owner query 4.0");
        adapter.emit_packet(encode_name("GrindFacingForwards"), 1.0f);
        check(owner.motion_attributes.size() == 1, "one MG packet");
        check(owner.motion_intents.size() == 1 && owner.motion_intents.get("unchanged") == std::optional<float>(0.25f),
              "intents untouched");
    }
    {   // actual_owner_missing_tree_is_an_error_not_fabricated_endpoints
        MotionAnimation owner([](const std::string& name, std::span<const std::pair<AttributeName, AttributeName>>) -> PlaybackTree {
            throw MissingAnimation(name);
        });
        grind::OwnerAnimation adapter(owner);
        check(throws([&] { grind::endpoints(adapter, encode_name("twist")); }), "missing tree is an error");
    }
}

// ---------------------------------------------------------------- motion_hand_services/tests.rs
MotionAnimation empty_animation() {
    MotionAnimation animation([](const std::string& name, std::span<const std::pair<AttributeName, AttributeName>>) -> PlaybackTree {
        return PlaybackTree{ClipNode{name, PlaybackClip(31.0f, 30.0f, 1.0f, 0, {})}};
    });
    animation.skater_animation_flags = 0u;
    return animation;
}

void hand_tests() {
    const hand::Operation bs{hand::Operation::Kind::HandBusy, hand::Hand::Backside};
    const hand::Operation fs{hand::Operation::Kind::HandBusy, hand::Hand::Frontside};
    const hand::Operation maintain{hand::Operation::Kind::MaintainShove, hand::Hand::Backside};
    {   // nested_hand_lifetimes_preserve_other_owners
        hand::HandServices state;
        for (const auto& op : {bs, fs, bs}) state.apply(op, 0);
        state.apply(bs, 1);
        check(state.busy_hands == std::array<std::uint32_t, 2>{2, 1}, "busy [2, 1]");
        state.apply(bs, 2);
        check(state.busy_hands == std::array<std::uint32_t, 2>{1, 1}, "busy [1, 1]");
        state.apply(fs, 2);
        check(state.busy_hands == std::array<std::uint32_t, 2>{1, 0}, "busy [1, 0]");
        state.apply(bs, 2);
        check(state.busy_hands == std::array<std::uint32_t, 2>{0, 0}, "busy [0, 0]");
    }
    {   // retail_counter_stores_wrap_without_saturating
        hand::HandServices state;
        state.apply(bs, 2);
        check(state.busy_hands == std::array<std::uint32_t, 2>{std::numeric_limits<std::uint32_t>::max(), 0}, "counter wraps down");
        state.apply(bs, 0);
        check(state.busy_hands == std::array<std::uint32_t, 2>{0, 0}, "counter wraps up");
    }
    {   // maintain_shove_is_an_update_latch_not_a_reference_count
        hand::HandServices state;
        check(!state.keep_shove_channels, "latch starts clear");
        check(!state.apply(maintain, 0), "Begin requests nothing");
        check(!state.keep_shove_channels, "Begin does not latch");
        for (int i = 0; i < 2; ++i) check(!state.apply(maintain, 1), "Update requests nothing");
        check(state.keep_shove_channels, "Update latches");
        check(state.apply(maintain, 2), "End requests the antic end");
        check(!state.keep_shove_channels, "End clears");
        check(!state.apply(maintain, 1), "Update again");
        check(state.keep_shove_channels, "Update latches again");
    }
    {   // hand_selection_uses_exact_stock_comparison
        auto a = attributes({{"name", "HandBusy"}, {"hand", "bs"}});
        check(hand::parse(graph::Attributes(a))->hand == hand::Hand::Backside, "bs is backside");
        for (const char* name : {"fs", "BS", "", "both"}) {
            auto b = attributes({{"name", "HandBusy"}, {"hand", name}});
            check(hand::parse(graph::Attributes(b))->hand == hand::Hand::Frontside, std::string("'") + name + "' is frontside");
        }
    }
    {   // maintain_end_fades_only_antic_through_existing_animation_runtime
        auto animation = empty_animation();
        ChannelSettings settings;
        settings.priority = 0;
        settings.keep_alive = true;
        settings.mirrored = false;
        settings.speed = 1.0f;
        settings.blend_in = 0.0f;
        settings.hold_during_blend_in = false;
        settings.blend_out = 0.5f;
        settings.hold_during_blend_out = false;
        settings.use_attributes = false;
        for (const char* name : {"SkitchAntic", "Shove"})
            animation.channels.insert(name, PlaybackTree{ClipNode{name, PlaybackClip(301.0f, 30.0f, 1.0f, 0, {})}}, settings);
        hand::HandServices state;
        state.execute(maintain, 1, animation);
        state.execute(maintain, 2, animation);
        check(!state.keep_shove_channels, "End clears the latch");
        check(animation.channels.has("SkitchAntic"), "antic fades, not removed");
        animation.channels.advance(0.25f, 0.0f);
        animation.channels.retire();
        check(animation.channels.has("SkitchAntic"), "antic still fading at 0.25 s");
        animation.channels.advance(0.25f, 0.0f);
        animation.channels.retire();
        check(!animation.channels.has("SkitchAntic"), "antic retired at 0.5 s");
        check(animation.channels.has("Shove"), "shove untouched");
        // Repeating End with no antic must leave unrelated live channels intact.
        state.execute(maintain, 2, animation);
        check(animation.channels.has("Shove"), "repeated End keeps shove");
    }
}

// C++-only: Shove lifecycle structure (channels and parameters) without
// invented numeric expectations beyond the trivially exact ones.
void shove_tests() {
    auto animation = empty_animation();
    const hand::ShoveOperation op{"SEL", "SELB", "ANT", "ANTB"};
    hand::ShoveState state;
    state.angle = 7.0f;
    state.board_anticipation = true;
    state.begin();
    check(state.angle == 0.0f && !state.board_anticipation, "Shove Begin clears both fields");
    hand::ShovePhysical physical{false, {0.0f, 0.0f, 1.0f, 0.0f}, true, true, 0.5f};
    animation.motion_intents.insert("GrabWorld", 1.0f);
    state.update(op, animation, physical, {0, 0}, false);
    check(animation.channels.has("SkitchAntic") && !animation.channels.has("Shove"), "GrabWorld starts the antic channel");
    check(state.board_anticipation, "antic records the board variant");
    check(!animation.pending_parameter(encode_name("ShoveDirection")), "no direction without a shove channel");
    physical.interaction_trigger = true;
    state.update(op, animation, physical, {0, 0}, false);
    check(animation.channels.has("Shove"), "interaction starts the shove channel");
    check(animation.pending_parameter(encode_name("GstrDistToCog")) == std::optional<float>(0.5f), "GstrDistToCog is the animation height");
    check(animation.pending_parameter(encode_name("ShoveDirection")) == std::optional<float>(state.angle), "ShoveDirection is the angle");
    check(state.angle == hand::shove_direction_angle(physical.direction, false), "angle from the interaction direction");
    // The mirrored stance negates only Z.
    check(hand::shove_direction_angle({0.25f, 0.0f, -0.5f, 0.0f}, true) == hand::shove_direction_angle({0.25f, 0.0f, 0.5f, 0.0f}, false),
          "mirror negates Z");
    check(hand::shove_direction_angle({0.0f, 0.0f, 1.0f, 0.0f}, false) == 0.0f, "forward direction is zero degrees");
    const float right = hand::shove_direction_angle({1.0f, 0.0f, 0.0f, 0.0f}, false);
    check(right == std::bit_cast<float>(0x3fc90fdbu) * std::bit_cast<float>(0x42652ee1u), "zero Z selects the signed half pi");
    hand::ShoveState kept;
    kept.end(animation, true);
    check(animation.channels.has("Shove") && animation.channels.has("SkitchAntic"), "MaintainShove keeps the channels");
    state.end(animation, false);
    for (int i = 0; i < 20; ++i) {
        animation.channels.advance(0.1f, 0.0f);
        animation.channels.retire();
    }
    check(!animation.channels.has("Shove") && !animation.channels.has("SkitchAntic"), "End fades both channels out");
}

// ---------------------------------------------------------------- tests/motion_slide.rs
void slide_unit_tests() {
    // slide_direction_preserves_native_unordered_threshold_branch
    check(sliding::direction({std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, false) == 1.0f,
          "unordered slide direction returns 1");
}

// ---------------------------------------------------------------- settings (data-gated)
struct Listing {
    std::map<std::pair<std::string, std::string>, std::string> parents;
    std::map<std::tuple<std::string, std::string, std::string>, std::string> payloads;
    std::optional<std::vector<std::uint32_t>> words(const std::string& cls, std::string key, const std::string& field) const {
        for (int depth = 0; depth < 16; ++depth) {
            const auto found = payloads.find({cls, key, field});
            if (found != payloads.end()) {
                std::vector<std::uint32_t> out;
                const auto& hex = found->second;
                for (std::size_t i = 0; i + 8 <= hex.size(); i += 8) out.push_back(static_cast<std::uint32_t>(std::stoul(hex.substr(i, 8), nullptr, 16)));
                return out;
            }
            const auto parent = parents.find({cls, key});
            if (parent == parents.end() || parent->second.empty()) return std::nullopt;
            key = parent->second;
        }
        return std::nullopt;
    }
};

std::optional<Listing> load_listing(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) return std::nullopt;
    Listing listing;
    std::string line;
    while (std::getline(in, line)) {
        std::vector<std::string> f;
        std::string part;
        std::istringstream fields(line);
        while (std::getline(fields, part, '\t')) f.push_back(part);
        if (f.size() >= 4 && f[0] == "#C") {
            listing.parents[{f[1], f[2]}] = f[3];
        } else if (f.size() >= 7 && (f[0] == "anim_motion" || f[0] == "anim_wipeout")) {
            listing.payloads[{f[0], f[1], f[3]}] = f[6];
        }
    }
    return listing;
}

void settings_tests(const std::filesystem::path& game_data, const std::filesystem::path& listing_path) {
    const auto db = game_data / "big" / "db.big";
    if (!std::filesystem::exists(db)) {
        std::printf("skip: settings checks need %s\n", db.string().c_str());
        return;
    }
    const auto data = StockCollections::load(db);
    const auto grind_settings_loaded = grind::load_grind_settings(data);
    const auto slide = sliding::load_sliding_settings(data);
    const auto wipe = wipeout::load_wipeout_settings(data);
    const auto listing = load_listing(listing_path);
    if (!listing) {
        std::printf("skip: settings listing comparison needs %s (loaders ran)\n", listing_path.string().c_str());
        return;
    }
    const auto scalar = [&](const char* cls, const char* key, const char* field, float value) {
        const auto w = listing->words(cls, key, field);
        check(w && w->size() == 1 && (*w)[0] == word(value), std::string("settings ") + cls + "/" + key + "/" + field);
    };
    const auto graph4 = [&](const char* field, const motion::PointGraph<4>& g) {
        const auto w = listing->words("anim_motion", "power_slide", field);
        bool ok = w && w->size() == 12;
        for (std::size_t i = 0; ok && i < 4; ++i) ok = (*w)[4 + i] == word(g.x[i]) && (*w)[8 + i] == word(g.y[i]);
        check(ok, std::string("settings power_slide/") + field);
    };
    const auto graph8 = [&](const char* field, const motion::PointGraph<8>& g) {
        const auto w = listing->words("anim_motion", "power_slide", field);
        bool ok = w && w->size() == 20;
        for (std::size_t i = 0; ok && i < 8; ++i) ok = (*w)[4 + i] == word(g.x[i]) && (*w)[12 + i] == word(g.y[i]);
        check(ok, std::string("settings power_slide/") + field);
    };
    scalar("anim_motion", "grind_twist", "twist_smoothing", grind_settings_loaded.fade.response);
    scalar("anim_motion", "grind_twist", "twist_sensitivity", grind_settings_loaded.fade.input_scale);
    scalar("anim_motion", "grind_twist", "twist_max_delta_delta", grind_settings_loaded.fade.acceleration);
    scalar("anim_motion", "grind_twist", "twist_max_delta", grind_settings_loaded.fade.maximum_step);
    scalar("anim_motion", "grind_height", "min_grind_disttocog", grind_settings_loaded.height[0]);
    scalar("anim_motion", "grind_height", "max_grind_disttocog", grind_settings_loaded.height[1]);
    scalar("anim_motion", "grind_height", "grind_disttocog_speed", grind_settings_loaded.height[2]);
    scalar("anim_motion", "power_slide", "slide_speed_threshold", slide.speed_threshold);
    scalar("anim_motion", "power_slide", "well_into_slide_time", slide.well_into_slide);
    graph4("slide_speed_factor", slide.speed_factor);
    graph4("not_sliding_time_thresh", slide.time_threshold);
    graph4("not_sliding_threshold", slide.threshold);
    graph8("slide_speed_to_lean", slide.speed_to_lean);
    graph8("slide_phys_to_anim_spin", slide.phys_to_anim_spin);
    scalar("anim_motion", "power_slide", "slide_smooth", slide.smooth);
    scalar("anim_motion", "power_slide", "slide_min_entry", slide.minimum_entry);
    scalar("anim_motion", "power_slide", "slide_turn_value", slide.turn);
    scalar("anim_wipeout", "default", "controlled_drives_thresh", wipe.threshold);
    scalar("anim_wipeout", "default", "clamp_twist_vel", wipe.twist_velocity);
    scalar("anim_wipeout", "default", "clamp_twist_acc", wipe.twist_acceleration);
    scalar("anim_wipeout", "default", "clamp_lean_vel", wipe.lean_velocity);
    scalar("anim_wipeout", "default", "blend_twist", wipe.twist_blend);
    scalar("anim_wipeout", "default", "blend_lean", wipe.lean_blend);
    scalar("anim_wipeout", "default", "blend_gesture_y", wipe.gesture_y_blend);
    scalar("anim_wipeout", "default", "blend_gesture_x", wipe.gesture_x_blend);
    std::printf("settings: grind/power_slide/wipeout loaders compared with %s\n", listing_path.filename().string().c_str());
}

// ---------------------------------------------------------------- stock graph (data-gated)
motion::MotionHost stock_host(const std::filesystem::path& root, const StockCollections& data) {
    const auto motion_graph = graph::load_graph(root / "private" / "stock" / "data" / "state" / "MotionGraph_OnBoard.stategraph");
    auto metadata = std::make_shared<const AnimationMetadata>(AnimationBanks::load(root).metadata());
    // The reference host loads every collection; these are the ones the slide,
    // SetTurning, grind and wipeout paths exercised here read.
    motion::MotionSettings settings;
    settings.sliding = sliding::load_sliding_settings(data);
    settings.turning = motion::riding::load_turning_settings(data);
    settings.grind = grind::load_grind_settings(data);
    settings.wipeout = wipeout::load_wipeout_settings(data);
    PlaybackContext context;
    context.is_switch = false;
    context.is_mirrored = false;
    context.board_available = false;
    context.pro_skater = encode_name("");
    return motion::MotionHost::from_graph(motion_graph, std::move(settings), metadata, context);
}

std::optional<std::size_t> behavior(const motion::MotionHost& host, const std::function<bool(const motion::MotionOperation&)>& predicate) {
    for (std::size_t b = 0; b < host.remap.behaviors.size(); ++b)
        if (predicate(host.operations[host.remap.behaviors[b]])) return b;
    return std::nullopt;
}
std::size_t slide_behavior(const motion::MotionHost& host, sliding::Operation op) {
    const auto found = behavior(host, [&](const motion::MotionOperation& v) {
        const auto* s = std::get_if<sliding::Operation>(&v);
        return s && *s == op;
    });
    if (!found) throw std::runtime_error("Required authored stock behavior is missing");
    return *found;
}

void slide_physical(motion::MotionHost& host) {
    host.animation.skater_animation_flags = 0u;
    host.condition_inputs.physical_state = motion::PhysicalStateInputs{1, false, ""};
    motion::MotionPhysical physical;
    physical.turning = motion::riding::turning::Physical{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f};
    physical.stance = {false, false};
    physical.forward_speed = 2.0f;
    physical.time_since_teleport = 1.0f;
    physical.is_switch = false;
    motion::push::PushFootFrame foot;
    foot.deck_y = {0.0f, 1.0f, 0.0f, 0.0f};
    foot.deck_z = {0.0f, 0.0f, 1.0f, 0.0f};
    foot.skateboard_flipped = false;
    physical.foot_frame = foot;
    host.physical = physical;
    motion::riding::riding_fakie::Physical fakie;
    fakie.category = 1;
    fakie.grind_state = 0;
    fakie.doing_trick = false;
    fakie.board_axis = {0.0f, 0.0f, 1.0f, 0.0f};
    fakie.deck_velocity = {2.0f, 0.0f, 0.0f, 0.0f};
    fakie.external_velocity = {0.0f, 0.0f, 0.0f, 0.0f};
    fakie.ground_projected_speed = 2.0f;
    host.fakie_physical = fakie;
    motion::native::Physical native;
    native.system_up = {0.0f, 1.0f, 0.0f, 0.0f};
    native.board_reckoning_z = {0.0f, 0.0f, 1.0f, 0.0f};
    native.board_reckoning = {{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}}};
    host.native_physical = native;
}

float packet(const motion::MotionHost& host, std::string_view name) {
    const auto encoded = encode_name(name);
    for (auto it = host.animation.motion_attributes.rbegin(); it != host.animation.motion_attributes.rend(); ++it)
        if (it->name == encoded) return it->value;
    throw std::runtime_error("Missing physical packet attribute " + std::string(name));
}

std::string errors_of(const motion::MotionHost& host) { return host.errors.join(" | "); }

void stock_slide_lifecycle(const std::filesystem::path& root, const StockCollections& data) {
    // stock_slide_lifecycle_shares_turning_latch_and_captured_stance
    auto host = stock_host(root, data);
    slide_physical(host);
    const graph::Frame frame{0.1f, std::nullopt, std::nullopt, {}};
    const graph::Context ctx{};
    using Kind = sliding::Operation::Kind;
    const auto power = slide_behavior(host, {Kind::Update, false});
    const auto create = slide_behavior(host, {Kind::Create, true});
    const auto candidate = slide_behavior(host, {Kind::Candidate, false});
    const auto active = slide_behavior(host, {Kind::IsPowerSliding, false});
    const auto manual = slide_behavior(host, {Kind::ManualAttribute, false});
    const auto turning_found = behavior(host, [](const motion::MotionOperation& v) { return std::holds_alternative<motion::op::SetTurning>(v); });
    std::optional<std::size_t> grab;
    for (std::size_t h = 0; h < host.remap.hooks.size(); ++h) {
        const auto* hook = std::get_if<motion::op::Hook>(&host.operations[host.remap.hooks[h]]);
        const auto* g = hook ? std::get_if<motion::hooks::GrabSlide>(&hook->hook) : nullptr;
        if (g && g->right) {
            grab = h;
            break;
        }
    }
    check(turning_found.has_value(), "stock SetTurning behaviour present");
    check(grab.has_value(), "Authored GrabSlide hook present");
    if (!turning_found || !grab) return;
    const auto turning = *turning_found;
    const auto mode_of = [&](std::size_t b) -> std::optional<std::uint32_t> {
        const auto* s = std::get_if<motion::riding::turning::State>(&host.instances[b]);
        return s ? std::optional<std::uint32_t>(s->mode) : std::nullopt;
    };
    for (const bool fakie : {false, true}) {
        const std::string tag = fakie ? " (fakie)" : " (regular)";
        host.slide_latch.reset();
        host.animation.motion_intents.clear();
        // A pre-graph snapshot must not override the current animation flag.
        host.physical->stance.first = !fakie;
        host.animation.skater_animation_flags = static_cast<std::uint32_t>(fakie) << 29;
        for (const auto id : {power, candidate, active, create, turning, manual}) host.allocate(id, frame);
        host.begin(candidate, ctx, frame);
        host.begin(turning, ctx, frame);
        host.update(power, ctx, frame); // native ground-entry history capture
        const char* intent = fakie ? "LeftSlide" : "RightSlide";
        const char* start = fakie ? "LeftSlideStart" : "RightSlideStart";
        const bool right = !fakie;
        const float value = fakie ? -0.7f : 0.7f;
        host.animation.motion_intents.insert(intent, value);
        host.animation.motion_intents.insert(start, 1.0f);
        host.update(power, ctx, frame);
        check(host.slide_latch.start(right), "slide start latched" + tag);
        host.update(turning, ctx, frame);
        check(mode_of(turning) == std::optional<std::uint32_t>(right ? 1u : 0u), "SetTurning enters the slide mode" + tag);
        check(host.slide_latch.captured_fakie() == fakie, "captured stance" + tag);
        host.hook(*grab, frame);
        host.begin(create, ctx, frame);
        host.begin(active, ctx, frame);
        check(host.is_power_sliding, "IsPowerSliding Begin sets the flag" + tag);
        host.update(create, ctx, frame);
        const float expected_slide = fakie ? 1.0f - 0.7f : 0.7f;
        try {
            check(std::fabs(packet(host, "slide") - expected_slide) < 1.0e-6f, "slide packet" + tag);
            check(packet(host, "turn") == host.settings.turning->override_turn, "turn packet is override_turn" + tag);
        } catch (const std::exception& error) {
            check(false, std::string(error.what()) + tag);
        }
        // Current stance changes after entry; the captured side remains authoritative.
        host.animation.skater_animation_flags = static_cast<std::uint32_t>(!fakie) << 29;
        host.update(turning, ctx, frame);
        check(host.slide_latch.captured_fakie() == fakie, "captured stance survives a stance change" + tag);
        host.animation.motion_intents.insert("Manual", -0.25f);
        host.update(manual, ctx, frame);
        try {
            check(packet(host, "balance") == -0.25f, "balance packet" + tag);
        } catch (const std::exception& error) {
            check(false, std::string(error.what()) + tag);
        }
        host.animation.motion_intents.remove(intent);
        host.animation.motion_intents.remove(start);
        for (int i = 0; i < 4; ++i) host.update(power, ctx, frame);
        check(motion::evaluate(motion::MotionCondition{motion::cond::ShouldLeaveSlide{true}}, host, frame), "ShouldLeaveSlide" + tag);
        host.update(turning, ctx, frame);
        check(mode_of(turning) == std::optional<std::uint32_t>(2u), "SetTurning leaves the slide mode" + tag);
        host.end(active, ctx, frame);
        host.end(candidate, ctx, frame);
        check(!host.is_power_sliding && !host.slide_latch.candidate_enabled(), "End clears flag and candidate" + tag);
        check(host.errors.is_empty(), "no slide lifecycle errors" + tag + ": " + errors_of(host));
    }
}

void stock_slide_deceleration(const std::filesystem::path& root, const StockCollections& data) {
    // stock_slide_deceleration_uses_ground_frame_and_resets_on_entry
    auto host = stock_host(root, data);
    slide_physical(host);
    const graph::Frame frame{0.1f, std::nullopt, std::nullopt, {}};
    const graph::Context ctx{};
    using Kind = sliding::Operation::Kind;
    const auto decel = slide_behavior(host, {Kind::Deceleration, false});
    const auto spin = slide_behavior(host, {Kind::Spin, false});
    host.allocate(decel, frame);
    host.begin(decel, ctx, frame);
    host.fakie_physical->deck_velocity = {0.0f, 2.0f, 0.0f, 0.0f};
    host.update(decel, ctx, frame);
    const auto value = [&]() {
        const auto* v = std::get_if<motion::instance::SlideDeceleration>(&host.instances[decel]);
        if (!v) throw std::runtime_error("Wrong deceleration instance");
        return v->value;
    };
    check(value() == 0.0f, "motion parallel to ground up is discarded");
    host.native_physical->board_reckoning = {
        {{0.0f, 1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {100.0f, 200.0f, 300.0f, 1.0f}}};
    host.update(decel, ctx, frame);
    const float first = value();
    check(first > 0.0f && std::isfinite(first), "same motion is now across the ground");
    host.update(decel, ctx, frame);
    check(value() > first, "deceleration accumulates");
    host.end(decel, ctx, frame);
    host.begin(decel, ctx, frame);
    check(value() == 0.0f, "Begin resets");
    host.update(decel, ctx, frame);
    check(value() == first, "re-entry repeats the first value");
    host.begin(spin, ctx, frame);
    host.update(spin, ctx, frame);
    host.end(spin, ctx, frame);
    // Both are animation parameters, so neither creates a physical packet scalar.
    check(host.animation.motion_attributes.empty(), "decel/spin emit no packets");
    check(host.errors.is_empty(), "no deceleration errors: " + errors_of(host));
}

// C++-only: production routing of the grind and wipeout leaves on the stock graph.
void stock_grind_wipeout(const std::filesystem::path& root, const StockCollections& data) {
    auto host = stock_host(root, data);
    const graph::Frame frame{0.1f, std::nullopt, std::nullopt, {}};
    const graph::Context ctx{};
    const auto attributes_behavior = behavior(host, [](const motion::MotionOperation& v) {
        const auto* g = std::get_if<motion::op::Grind>(&v);
        return g && std::holds_alternative<grind::CreateAttributes>(g->operation);
    });
    check(attributes_behavior.has_value(), "stock CreateGrindAttributes present");
    if (attributes_behavior) {
        host.allocate(*attributes_behavior, frame);
        host.update(*attributes_behavior, ctx, frame);
        check(host.errors.messages().size() == 1 &&
                  host.errors.messages()[0].find("Grind graph requires completed physical grind observations") != std::string::npos,
              "grind without a producer is an explicit error");
        host.errors.clear();
        host.grind_physical = grind_physical();
        host.animation.skater_animation_flags = 0x40000000u; // live mirror
        host.update(*attributes_behavior, ctx, frame);
        check(host.errors.is_empty(), "grind attributes run: " + errors_of(host));
        // mirrored flips the facing of the fixture's backwards observation.
        try {
            check(packet(host, "FS_50_50") == 1.0f && packet(host, "GrindFacingForwards") == 1.0f, "mirrored grind facing packets");
        } catch (const std::exception& error) {
            check(false, error.what());
        }
    }

    const auto wipe = behavior(host, [](const motion::MotionOperation& v) {
        const auto* w = std::get_if<motion::op::Wipeout>(&v);
        return w && w->operation == wipeout::Operation::Wipeout;
    });
    check(wipe.has_value(), "stock Wipeout present");
    if (!wipe) return;
    host.errors.clear();
    host.allocate(*wipe, frame);
    host.animation.skater_animation_flags = 0u;
    host.wipeout_physical = wipeout::Physical{false, 0.0f, 0.0f, 0u, false, std::nullopt, 0.5f, -0.25f};
    host.wipeout_controls.seed_from_air_tweak = true;
    host.action_controls.wipeout.air_body_tweak = {0.125f, -0.5f};
    host.begin(*wipe, ctx, frame);
    const auto* state = std::get_if<wipeout::State>(&host.instances[*wipe]);
    check(state != nullptr, "wipeout instance");
    if (!state) return;
    check(state->ticks == 0 && state->lean == 0.5f && state->twist == -0.25f + std::bit_cast<float>(0x40C90FDBu) &&
              state->twist_velocity == 0.0f,
          "wipeout Begin seeds lean and the positive twist");
    check(state->released && !host.wipeout_controls.seed_from_air_tweak && state->gesture == std::array<float, 2>{0.125f, -0.5f},
          "wipeout Begin consumes the air tweak seed");
    host.wipeout_controls.gestures_enabled = false;
    host.update(*wipe, ctx, frame);
    check(state->ticks == 1, "wipeout Update counts ticks");
    check(host.animation.pending_parameter(encode_name("WipeoutGestureX")) == std::optional<float>(0.125f) &&
              host.animation.pending_parameter(encode_name("WipeoutGestureY")) == std::optional<float>(-0.5f) &&
              !host.animation.pending_parameter(encode_name("Lean")),
          "gestures disabled: only the retained gesture parameters");
    host.wipeout_controls.gestures_enabled = true;
    host.update(*wipe, ctx, frame);
    check(state->ticks == 2 && host.animation.pending_parameter(encode_name("Lean")) &&
              host.animation.pending_parameter(encode_name("Twist")) && host.wipeout_controls.gesture == state->gesture,
          "gestures enabled: lean/twist parameters and the published gesture");
    const auto before = state->ticks;
    host.end(*wipe, ctx, frame);
    check(state->ticks == before, "wipeout End is empty");
    check(host.errors.is_empty(), "no wipeout errors: " + errors_of(host));
}

void stock_graph_tests(const std::filesystem::path& root, const std::filesystem::path& game_data) {
    const auto graph_path = root / "private" / "stock" / "data" / "state" / "MotionGraph_OnBoard.stategraph";
    const auto db = game_data / "big" / "db.big";
    if (!std::filesystem::exists(graph_path) || !std::filesystem::exists(root / "private" / "stock" / "data" / "anim" / "OnBoard.abin") ||
        !std::filesystem::exists(db)) {
        std::printf("skip: stock slide/grind/wipeout checks need the stock graph, banks and db.big\n");
        return;
    }
    const auto data = StockCollections::load(db);
    stock_slide_lifecycle(root, data);
    stock_slide_deceleration(root, data);
    stock_grind_wipeout(root, data);
    std::printf("stock: slide lifecycle, slide deceleration, grind and wipeout routing ran\n");
}
} // namespace

int main(int argc, char** argv) {
    try {
        grind_control_tests();
        grind_tests();
        grind_condition_tests();
        grind_routing_tests();
        grind_owner_tests();
        hand_tests();
        shove_tests();
        slide_unit_tests();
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
    std::printf("anim motion family grind: all passed\n");
    return 0;
}
