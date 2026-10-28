// Synthetic ActionGraph host tests (no game data). Ports of the Skate 3 Rust
// reference tests, named after the original test functions:
//   skate-game src/tests/action_host.rs (all tests without the private graph;
//     the MotionAnimation half of native_intent_aliases_... is replaced by the
//     ActionGraphOutput -> MotionEffects handover it exercises)
//   skate-core graph/tests/conditions.rs (the ActionCondition leaves)
// plus checks of the factory/attribute parsing, the listing-verified
// BoardAdjust/DisableDismount/DisablePushBrake details and diagnostics.
#include "skate3/anim/action/host.hpp"
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace skate3::anim;
using namespace skate3::anim::action;
unsigned checks = 0;
void require(bool ok, const std::string& why) {
    ++checks;
    if (!ok) throw std::runtime_error(why);
}
template <class E = std::exception, class F>
std::string expect_throw(F&& f, const std::string& why) {
    try {
        f();
    } catch (const E& e) {
        ++checks;
        return e.what();
    }
    throw std::runtime_error("expected exception: " + why);
}

const graph::Context zero_context{};
graph::Frame frame_with(float dt) { return graph::Frame{dt, std::nullopt, std::nullopt, {}}; }

Parameter parameter(const std::string& mg_intent, float value) {
    Parameter p;
    p.mg_intent = mg_intent;
    p.float_bits = std::bit_cast<std::uint32_t>(value);
    p.on_update = false;
    p.negate_on_mirror = false;
    return p;
}

graph::NumericCondition numeric(graph::Comparison comparison, float threshold) { return {comparison, threshold, false}; }

struct AttributeList {
    std::vector<graph::GraphAttribute> records;
    AttributeList& text(std::string name, std::string value) {
        records.push_back({std::move(name), std::move(value), 0, 0});
        return *this;
    }
    AttributeList& word(std::string name, float value, std::uint8_t boolean = 0) {
        records.push_back({std::move(name), "", std::bit_cast<std::uint32_t>(value), boolean});
        return *this;
    }
    AttributeList& flag(std::string name, std::uint8_t boolean) {
        records.push_back({std::move(name), "", 0, boolean});
        return *this;
    }
    graph::Attributes attributes() const { return graph::Attributes(records); }
};

// ---------------------------------------------------------------- action_host.rs
void gesture_behavior_publishes_and_releases_the_stock_tre_flip_intent() {
    auto config = parameter("", 0.0f);
    config.mg_intent.reset();
    ActionHost host({ActionInstance{op::CreateTrickIntentFromGesture{input::GestureGroup::Square, std::nullopt}, config, {}}},
                    graph::OperationRemap{{0}, {}, {}});
    const auto frame = frame_with(1.0f / 60.0f);
    for (const auto& [mirrored, expected] : {std::pair{false, "360Flip"}, std::pair{true, "Laserflip"}}) {
        host.stance = std::pair{false, mirrored};
        host.action_intents.insert("360Flip", 1.0f);
        host.allocate(0, frame);
        host.begin(0, zero_context, frame);
        host.update(0, zero_context, frame);
        require(host.motion_intents.get(expected) == 0.0f, std::string("selected ") + expected);
        host.end(0, zero_context, frame);
        require(host.motion_intents.empty(), "trick intent released");
    }
    require(host.errors.is_empty(), host.errors.join("; "));
}

void board_adjust_native_wrap_lifecycle_and_release() {
    auto config = parameter("", 0.0f);
    config.mg_intent.reset();
    config.mg_intent_mag = "RightBoardAdjustMag";
    config.mg_intent_angle = "RightBoardAdjustAngle";
    config.negate_on_mirror = true;
    ActionHost host({ActionInstance{op::BoardAdjust{}, config, {}}}, graph::OperationRemap{{0, 0}, {}, {}});
    const auto frame = frame_with(1.0f / 60.0f);
    const float pi = std::bit_cast<float>(0x40490fdbu);
    for (const bool mirrored : {false, true}) {
        const float sign = mirrored ? -1.0f : 1.0f;
        host.stance = std::pair{false, mirrored};
        host.begin(0, zero_context, frame);
        require(!host.motion_intents.contains("RightBoardAdjustAngle"), "begin publishes nothing");
        host.action_intents.insert("BoardAdjustMag", 0.9f);
        // Expected outputs from 82BA2D70..2E80: latch at seam, hold, unlatch
        // crossing back; then exercise the opposite seam direction.
        const std::pair<float, float> steps[] = {{3.0f, 3.0f},  {-3.0f, pi},  {-2.0f, pi},  {2.0f, 2.0f},  {0.0f, 0.0f},
                                                 {-3.0f, -3.0f}, {3.0f, -pi}, {2.0f, -pi}, {-2.0f, -2.0f}};
        for (const auto& [raw, expected] : steps) {
            host.action_intents.insert("BoardAdjustAngle", raw);
            host.update(0, zero_context, frame);
            require(host.motion_intents.get("RightBoardAdjustAngle") == sign * expected,
                    "seam step raw " + std::to_string(raw));
        }
        // Another instance has its own seam state, even for the same config.
        host.begin(1, zero_context, frame);
        host.action_intents.insert("BoardAdjustAngle", 3.0f);
        host.update(1, zero_context, frame);
        require(host.motion_intents.get("RightBoardAdjustAngle") == sign * 3.0f, "independent instance");
        // One missing member removes the PAIR and resets the latch.
        host.action_intents.remove("BoardAdjustMag");
        host.update(0, zero_context, frame);
        require(!host.motion_intents.contains("RightBoardAdjustMag"), "pair removed (mag)");
        require(!host.motion_intents.contains("RightBoardAdjustAngle"), "pair removed (angle)");
        host.action_intents.insert("BoardAdjustMag", 0.0f); // present zero is valid
        host.update(0, zero_context, frame);
        require(host.motion_intents.get("RightBoardAdjustAngle") == sign * 3.0f, "latch reset");
        host.motion_intents.insert("Unrelated", 0.75f);
        host.end(0, zero_context, frame);
        require(!host.motion_intents.contains("RightBoardAdjustMag"), "end removes mag");
        require(!host.motion_intents.contains("RightBoardAdjustAngle"), "end removes angle");
        require(host.motion_intents.get("Unrelated") == 0.75f, "end keeps unrelated");
    }
}

void const_callbacks_publish_then_remove_motion_intent() {
    const ActionInstance instance{op::CreateConstMgIntent{}, parameter("Crouch", 1.0f), {}};
    // Conditions are interleaved with behaviours in the source binding. A
    // compact behaviour id must select its mapped operation and configuration.
    auto earlier = instance;
    earlier.config = parameter("WrongSourceOperation", 9.0f);
    ActionHost host({earlier, instance}, graph::OperationRemap{{1}, {0}, {}});
    const auto frame = frame_with(0.0f);
    host.begin(0, zero_context, frame);
    require(host.motion_intents.get("Crouch") == 1.0f, "const begin publishes");
    require(!host.motion_intents.contains("WrongSourceOperation"), "remapped operation");
    host.end(0, zero_context, frame);
    require(!host.motion_intents.contains("Crouch"), "const end removes");
}

void released_grab_source_cannot_retain_its_motion_intent() {
    auto config = parameter("WantsLeftAirGrab", 0.0f);
    config.ag_intent = "LeftAirGrab";
    config.on_update = true;
    ActionHost host({ActionInstance{op::CreateMgIntent{}, config, {}}}, graph::OperationRemap{{0}, {}, {}});
    host.motion_intents.insert("WantsLeftAirGrab", 1.0f);
    host.update(0, zero_context, frame_with(1.0f / 60.0f));
    require(!host.motion_intents.contains("WantsLeftAirGrab"), "released source removes");
}

void pushing_clock_starts_fresh_when_graph_reenters_behavior() {
    auto config = parameter("Pushing", 0.0f);
    config.ag_intent = "Pushing";
    ActionHost host({ActionInstance{op::CreateMgTimeIntent{}, config, {}}}, graph::OperationRemap{{0}, {}, {}});
    const auto frame = frame_with(0.125f);
    host.action_intents.insert("Pushing", 1.0f);
    host.allocate(0, frame);
    for (int i = 0; i < 3; ++i) host.update(0, zero_context, frame);
    require(host.motion_intents.get("Pushing") == 0.375f, "clock accumulates");
    host.end(0, zero_context, frame);
    require(!host.motion_intents.contains("Pushing"), "end removes");
    host.allocate(0, frame); // TU3 82BBCB50 initialises each instance to zero.
    host.update(0, zero_context, frame);
    require(host.motion_intents.get("Pushing") == 0.125f, "fresh clock after re-entry");
}

void native_intent_aliases_share_action_motion_and_end_lifecycle() {
    // These case variants both occur in the authored ActionGraph.
    const std::pair<const char*, const char*> pairs[] = {{"Fingerflip", "FingerFlip"}, {"OB_OBJECTMVX", "OB_ObjectMvX"}};
    for (const auto& pair : pairs) {
        for (const auto& [first, second] : {pair, std::pair{pair.second, pair.first}}) {
            const auto create = [](const char* name) {
                auto config = parameter(name, 0.0f);
                config.ag_intent = name;
                return ActionInstance{op::CreateMgIntent{}, config, {}};
            };
            const ActionInstance condition{
                op::Condition{leaf::HasIntent{first, numeric(graph::Comparison::Equal, 0.75f)}}, parameter(first, 0.0f), {}};
            ActionHost host({create(first), create(second), condition}, graph::OperationRemap{{0, 1}, {2}, {}});
            const auto frame = frame_with(1.0f / 60.0f);
            host.action_intents.insert(first, 0.25f);
            require(host.action_intents.insert(second, 0.75f) == 0.25f, "alias returns previous value");
            require(host.action_intents.size() == 1, "one aliased AG entry");
            require(host.condition_activation(0, frame) == 1, "condition reads the alias");
            host.begin(0, zero_context, frame);
            require(host.motion_intents.get(second) == 0.75f, "MG alias");
            host.action_intents.insert(first, 1.25f);
            host.begin(1, zero_context, frame);
            require(host.motion_intents.size() == 1, "one aliased MG entry");

            // Explicit graph handoff: the MotionGraph replaces its map with the effects.
            IntentMap motion;
            host.output().motion_effects.apply_to(motion);
            require(motion.get(first) == 1.25f && motion.get(second) == 1.25f, "handoff alias value");
            host.end(0, zero_context, frame);
            host.output().motion_effects.apply_to(motion);
            require(!motion.get(first) && !motion.get(second) && motion.empty(), "end removes the shared entry");
            require(host.action_intents.remove(first) == 1.25f, "AG alias removal");
            require(!host.action_intents.contains(second), "AG alias removed");
            require(host.errors.is_empty(), host.errors.join("; "));
        }
    }
}

// ---------------------------------------------------------------- graph/tests/conditions.rs
void comparison_preserves_presence_and_unordered_branch_semantics() {
    const auto none = numeric(graph::Comparison::None, 0.0f);
    const CoreCondition condition = leaf::HasIntent{"Pushing", none};
    input::IntentMap intents;
    const motion::ConditionInputs inputs;
    require(!evaluate(condition, inputs, intents, std::nullopt, {}), "absent intent");
    intents.insert("Pushing", 0.0f);
    require(evaluate(condition, inputs, intents, std::nullopt, {}), "presence only");
    require(!none.matches(0.0f), "None never matches");
    require(numeric(graph::Comparison::GreaterAbsolute, 0.5f).matches(-0.75f), "greaterThanAbs");
    const float nan = std::numeric_limits<float>::quiet_NaN();
    require(numeric(graph::Comparison::GreaterEqual, 1.0f).matches(nan), "bge on NaN");
    require(numeric(graph::Comparison::LessEqual, 1.0f).matches(nan), "ble on NaN");
    require(!numeric(graph::Comparison::Greater, 1.0f).matches(nan), "gt on NaN");
    require(!numeric(graph::Comparison::Less, 1.0f).matches(nan), "lt on NaN");
}

void speed_and_state_conditions_require_their_real_distinct_outputs() {
    motion::ConditionInputs inputs;
    const input::IntentMap intents;
    const CoreCondition speed = leaf::Speed{true, numeric(graph::Comparison::Less, 0.0f)};
    expect_throw<std::runtime_error>([&] { evaluate(speed, inputs, intents, std::nullopt, {}); }, "absent speeds");
    inputs.speeds = motion::SpeedInputs{4.0f, -3.0f, 2.0f};
    require(evaluate(speed, inputs, intents, std::nullopt, {}), "forward speed selected");
    const CoreCondition state = leaf::CurrentState{"Riding", 1};
    const std::vector<std::optional<std::size_t>> parents{std::nullopt, 0, 1, 0};
    require(evaluate(state, inputs, intents, 1, parents), "current state itself");
    require(evaluate(state, inputs, intents, 2, parents), "descendant");
    require(!evaluate(state, inputs, intents, 3, parents), "sibling");
    require(!evaluate(state, inputs, intents, std::nullopt, parents), "no current state");
}

void push_brake_uses_ground_angle_and_skeleton_override() {
    const motion::PushBrakeInputs ground{1.0f, false, 45.0f};
    require(!push_brake_disabled(ground), "flat ground");
    auto wall = ground;
    wall.ground_axis_y = 0.0f;
    require(push_brake_disabled(wall), "vertical ground");
    auto skeleton = ground;
    skeleton.skeleton_disables_push_brake = true;
    require(push_brake_disabled(skeleton), "skeleton override");
}

// ---------------------------------------------------------------- additional checks
void every_core_input_is_required_with_the_reference_message() {
    const motion::ConditionInputs inputs;
    const input::IntentMap intents;
    const std::pair<CoreCondition, const char*> cases[] = {
        {leaf::TimeSinceLastInput{numeric(graph::Comparison::Greater, 10.0f)}, "TimeSinceLastInput needs PhysOut miscellaneous+128"},
        {leaf::SpeedAndSlope{numeric(graph::Comparison::Less, 0.1f)}, "PhysicsSpeedAndSlopeCompare needs skateboard output+192"},
        {leaf::FilteredState{2}, "PhysFilteredState needs filtered physical state"},
        {leaf::Grinding{}, "IsGrinding needs filtered physical state"},
        {leaf::Mirrored{}, "IsMirrored needs the motion-graph stance owner"},
        {leaf::RidingFakie{}, "IsRidingFakie needs the motion-graph stance owner"},
        {leaf::DisablePushBrake{}, "DisablePushBrake needs ground/skeleton outputs and stock angle"},
    };
    for (const auto& [condition, message] : cases) {
        const auto what = expect_throw<std::runtime_error>([&] { evaluate(condition, inputs, intents, std::nullopt, {}); }, message);
        require(what == message, what);
    }
    motion::ConditionInputs grinding;
    grinding.physical_state = motion::PhysicalStateInputs{3, true, "fs_5_o"};
    require(evaluate(leaf::Grinding{"FS_5_O"}, grinding, intents, std::nullopt, {}), "encoded name folds case");
    require(!evaluate(leaf::Grinding{"BS_5_O"}, grinding, intents, std::nullopt, {}), "different grind");
    require(evaluate(leaf::Grinding{}, grinding, intents, std::nullopt, {}), "any grind");
    grinding.physical_state->grinding = false;
    require(!evaluate(leaf::Grinding{}, grinding, intents, std::nullopt, {}), "not grinding");
}

void dismount_and_push_brake_listing_constants() {
    expect_throw<std::runtime_error>([] { dismount_disabled(std::nullopt); }, "absent dismount input");
    const float threshold = std::bit_cast<float>(0x3F23D70Au);
    require(!dismount_disabled(motion::PushBrakeInputs{threshold, false, 0.0f}), "strict > at the threshold");
    require(dismount_disabled(motion::PushBrakeInputs{std::nextafter(threshold, 0.0f), false, 0.0f}), "below threshold");
    require(!dismount_disabled(motion::PushBrakeInputs{std::numeric_limits<float>::quiet_NaN(), false, 0.0f}),
            "unordered normal is not a disable");
    require(dismount_disabled(motion::PushBrakeInputs{1.0f, true, 0.0f}), "skeleton +598");
    // asin(1) ~ pi/2 -> 90 degrees; asin(0) = 0 exactly.
    require(native_asin(0.0f) == 0.0f, "asin(0)");
    require(std::fabs(native_asin(1.0f) - 1.5707964f) < 1e-5f, "asin(1)");
    require(std::fabs(native_asin(-0.5f) + 0.5235988f) < 1e-5f, "asin(-0.5)");
    require(!push_brake_disabled(motion::PushBrakeInputs{std::numeric_limits<float>::quiet_NaN(), false, 45.0f}),
            "NaN degrees compare false");
}

void factory_parses_authored_attributes_and_defaults() {
    ActionFactory factory;
    // CreateMGIntentFromAGIntent: filter falls back to `filter`; onUpdate and
    // negateOnMirror default to true; defaultValue/scale are float words.
    const auto mg = AttributeList{}
                        .text("name", "CreateMGIntentFromAGIntent")
                        .text("MGIntent", "TweakX")
                        .text("AGIntent", "TweakX")
                        .word("defaultValue", 0.0f)
                        .text("filter", "abs")
                        .text("mirrorFilter", "negate")
                        .text("fakieFilter", "angleRotN90");
    const auto instance = factory.create(graph::OperationKind::Behavior, {}, mg.attributes());
    require(instance && instance->is<op::CreateMgIntent>(), "CreateMGIntentFromAGIntent");
    require(instance->config.filters == std::array<std::uint32_t, 4>{2, 0, 7, 1}, "filter ordinals");
    require(instance->config.on_update && instance->config.negate_on_mirror, "constructor defaults");
    require(instance->config.default_value == 0.0f && !instance->config.scale, "float words");
    const auto constant = AttributeList{}.text("name", "CreateConstMGIntent").text("MGIntent", "NewKickTurn").flag("onUpdate", 0);
    const auto c = factory.create(graph::OperationKind::Behavior, {}, constant.attributes());
    require(c && c->is<op::CreateConstMgIntent>() && !c->config.on_update && !c->config.float_bits, "onUpdate false, no value");
    const auto trick = factory.create(graph::OperationKind::Behavior, {}, AttributeList{}.text("name", "CreateTrickIntentFromGesture").attributes());
    require(trick && std::get<op::CreateTrickIntentFromGesture>(trick->operation).group == input::GestureGroup::Square,
            "trick group defaults to Square");
    const auto print = factory.create(graph::OperationKind::Behavior, {},
                                      AttributeList{}.text("name", "PrintText2D").text("text", "WARNING").attributes());
    require(print && std::get<op::PrintText>(print->operation).text == "WARNING", "PrintText2D");
    const auto hook = factory.create(graph::OperationKind::Hook, {}, AttributeList{}.text("name", "JuiceHook").attributes());
    require(hook && hook->unsupported() == UnsupportedOperation{graph::OperationKind::Hook, "JuiceHook"}, "hooks unsupported");
    const auto wrong_kind = factory.create(graph::OperationKind::Condition, {}, AttributeList{}.text("name", "BoardAdjust").attributes());
    require(wrong_kind && wrong_kind->unsupported(), "behaviour name as condition");
    expect_throw<std::runtime_error>([&] { factory.create(graph::OperationKind::Behavior, {}, AttributeList{}.text("MGIntent", "X").attributes()); },
                                     "missing name");
    // Conditions: action leaves first, then core leaves, then the two State leaves.
    const auto gesture = factory.create(graph::OperationKind::Condition, {},
                                        AttributeList{}.text("name", "HasGestureIntent").text("group", "N90Tail").attributes());
    require(gesture && std::holds_alternative<leaf::HasGestureIntent>(std::get<op::ExtraCondition>(gesture->operation).condition),
            "HasGestureIntent");
    expect_throw<std::runtime_error>(
        [&] { factory.create(graph::OperationKind::Condition, {}, AttributeList{}.text("name", "HasGestureIntent").attributes()); },
        "undefined group");
    const auto anim = factory.create(graph::OperationKind::Condition, {},
                                     AttributeList{}.text("name", "HasAnimAttribute").text("attribute", "OB_Mounting").attributes());
    const auto& attribute = std::get<leaf::HasAnimAttribute>(std::get<op::ExtraCondition>(anim->operation).condition);
    require(attribute.sequence_id == -1 && attribute.name == encode_name("OB_Mounting") &&
                attribute.numeric.comparison == graph::Comparison::None,
            "HasAnimAttribute defaults");
    const auto hand = factory.create(graph::OperationKind::Condition, {},
                                     AttributeList{}.text("name", "IsHandPlanting").text("state", "air").attributes());
    const auto& physical = std::get<leaf::Physical>(std::get<op::ExtraCondition>(hand->operation).condition);
    require(physical.kind == leaf::Physical::Kind::HandPlanting && physical.state == 0 && physical.direction == 2, "IsHandPlanting");
    const auto bad = expect_throw<std::runtime_error>(
        [&] { factory.create(graph::OperationKind::Condition, {}, AttributeList{}.text("name", "IsHandPlanting").text("state", "x\"").attributes()); },
        "unauthored state");
    require(bad == "IsHandPlanting has unauthored state \"x\\\"\"", bad);
    const auto filtered = expect_throw<std::runtime_error>(
        [&] { factory.create(graph::OperationKind::Condition, {}, AttributeList{}.text("name", "PhysFilteredState").text("state", "space").attributes()); },
        "undefined state");
    require(filtered == "PhysFilteredState has undefined state `space`", filtered);
    const auto speed = factory.create(graph::OperationKind::Condition, {},
                                      AttributeList{}.text("name", "PhysicsSpeedCompare").word("less", 4.0f).flag("abs", 1).attributes());
    const auto& s = std::get<leaf::Speed>(std::get<op::Condition>(speed->operation).condition);
    require(!s.along_skate_z && s.numeric.comparison == graph::Comparison::Less && s.numeric.threshold == 4.0f && s.numeric.absolute,
            "PhysicsSpeedCompare");
    require(factory.create(graph::OperationKind::Condition, {}, AttributeList{}.text("name", "IsLandingOnBoard").attributes())->is<op::IsLandingOnBoard>(),
            "IsLandingOnBoard");
    require(factory.create(graph::OperationKind::Condition, {}, AttributeList{}.text("name", "PhysicsRequestsDismount").attributes())
                ->is<op::PhysicsRequestsDismount>(),
            "PhysicsRequestsDismount");
}

void absent_publications_are_tick_diagnostics() {
    std::vector<ActionInstance> instances;
    instances.push_back({op::PhysicsRequestsDismount{}, Parameter{}, {}});
    instances.push_back({op::Condition{leaf::Mirrored{}}, Parameter{}, {}});
    instances.push_back({op::ExtraCondition{leaf::IsTricking{}}, Parameter{}, {}});
    Parameter named;
    named.name = "Mystery";
    instances.push_back({op::Unsupported{graph::OperationKind::Condition, "Mystery"}, named, {}});
    instances.push_back({op::BodyFlippingSignal{}, Parameter{}, {}});
    instances.push_back({op::CreateTrickIntentFromGesture{input::GestureGroup::Nose, std::nullopt}, Parameter{}, {}});
    instances.push_back({op::Unsupported{graph::OperationKind::Behavior, "Mystery"}, Parameter{}, {}});
    ActionHost host(std::move(instances), graph::OperationRemap{{4, 5, 6}, {0, 1, 2, 3}, {3}});
    const auto frame = frame_with(1.0f / 60.0f);
    for (std::size_t i = 0; i < 5; ++i) require(host.condition_activation(i, frame) == 0, "absent -> 0");
    host.begin(0, zero_context, frame);
    host.update(0, zero_context, frame);
    host.begin(1, zero_context, frame);
    host.begin(2, zero_context, frame);
    host.hook(0, frame);
    host.hook(7, frame);
    const std::vector<std::string> expected{
        "PhysicsRequestsDismount requires published State77",
        "ActionGraph condition 1: IsMirrored needs the motion-graph stance owner",
        "IsTricking requires actual MotionGraph flag27",
        "Unsupported ActionGraph condition 3: Some(\"Mystery\")",
        "ActionGraph condition 4 is unbound",
        "BodyFlippingSignal requires stock anim_motion settings",
        "BodyFlippingSignal requires stock anim_motion settings",
        "CreateTrickIntentFromGesture requires published skater stance",
        "ActionGraph behavior 2: Behavior `Mystery`",
        "ActionGraph behavior 0: Condition `Mystery`",
        "ActionGraph hook index 7 is unbound",
    };
    require(host.errors.messages() == expected, host.errors.join(" | "));
    host.prepare_input({});
    require(host.errors.is_empty(), "prepare_input clears diagnostics");
}

void body_flip_and_juice_hook_lifecycle() {
    ActionHost flip({ActionInstance{op::BodyFlippingSignal{}, Parameter{}, {}}, ActionInstance{op::JuiceHook{}, Parameter{}, {}}},
                    graph::OperationRemap{{0, 1}, {}, {}});
    const auto frame = frame_with(0.125f);
    flip.update(0, zero_context, frame);
    flip.body_flip_settings = input::BodyFlipSettings{0.25f, 0.5f};
    flip.update(0, zero_context, frame);
    require(flip.errors.messages() == std::vector<std::string>{"BodyFlippingSignal requires stock anim_motion settings",
                                                               "BodyFlippingSignal requires published filtered state"},
            flip.errors.join("|"));
    flip.errors.clear();
    // Begin fills both windows, so the takeoff window opens only after the
    // filtered category leaves air (reset to 0) and re-enters it.
    flip.allocate(0, frame);
    flip.begin(0, zero_context, frame);
    flip.condition_inputs.physical_state = motion::PhysicalStateInputs{1, false, ""};
    flip.action_intents.insert("FrontFlip", 0.0f);
    flip.update(0, zero_context, frame);
    require(!flip.motion_intents.contains("FrontFlip"), "no takeoff on ground");
    flip.condition_inputs.physical_state->category = 2;
    flip.update(0, zero_context, frame);
    require(flip.motion_intents.get("FrontFlip") == 1.0f && !flip.motion_intents.contains("BackFlip"), "presence selects FrontFlip");
    flip.action_intents.clear();
    flip.update(0, zero_context, frame);
    require(flip.motion_intents.get("FrontFlip") == 1.0f, "selection held inside the gesture window");
    flip.motion_intents.insert("BackFlip", 1.0f);
    flip.update(0, zero_context, frame);
    require(!flip.motion_intents.contains("FrontFlip") && !flip.motion_intents.contains("BackFlip"), "window closed removes both");
    require(flip.errors.is_empty(), flip.errors.join("|"));
    // JuiceHook removes its (null-named) pending key every update.
    flip.motion_intents.insert("", 1.0f);
    flip.motion_intents.insert("Keep", 1.0f);
    flip.allocate(1, frame);
    flip.update(1, zero_context, frame);
    require(!flip.motion_intents.contains("") && flip.motion_intents.contains("Keep"), "JuiceHook pending removal");
}

void allocate_issues_nonzero_wrapping_handles() {
    ActionHost host({ActionInstance{op::JuiceHook{}, Parameter{}, {}}}, graph::OperationRemap{{0}, {}, {}});
    const auto frame = frame_with(0.0f);
    require(host.allocate(0, frame) == 1 && host.allocate(0, frame) == 2, "handles 1, 2, ...");
}

} // namespace

int main() {
    const std::pair<const char*, void (*)()> tests[] = {
        {"gesture_behavior_publishes_and_releases_the_stock_tre_flip_intent", gesture_behavior_publishes_and_releases_the_stock_tre_flip_intent},
        {"board_adjust_native_wrap_lifecycle_and_release", board_adjust_native_wrap_lifecycle_and_release},
        {"const_callbacks_publish_then_remove_motion_intent", const_callbacks_publish_then_remove_motion_intent},
        {"released_grab_source_cannot_retain_its_motion_intent", released_grab_source_cannot_retain_its_motion_intent},
        {"pushing_clock_starts_fresh_when_graph_reenters_behavior", pushing_clock_starts_fresh_when_graph_reenters_behavior},
        {"native_intent_aliases_share_action_motion_and_end_lifecycle", native_intent_aliases_share_action_motion_and_end_lifecycle},
        {"comparison_preserves_presence_and_unordered_branch_semantics", comparison_preserves_presence_and_unordered_branch_semantics},
        {"speed_and_state_conditions_require_their_real_distinct_outputs", speed_and_state_conditions_require_their_real_distinct_outputs},
        {"push_brake_uses_ground_angle_and_skeleton_override", push_brake_uses_ground_angle_and_skeleton_override},
        {"every_core_input_is_required_with_the_reference_message", every_core_input_is_required_with_the_reference_message},
        {"dismount_and_push_brake_listing_constants", dismount_and_push_brake_listing_constants},
        {"factory_parses_authored_attributes_and_defaults", factory_parses_authored_attributes_and_defaults},
        {"absent_publications_are_tick_diagnostics", absent_publications_are_tick_diagnostics},
        {"body_flip_and_juice_hook_lifecycle", body_flip_and_juice_hook_lifecycle},
        {"allocate_issues_nonzero_wrapping_handles", allocate_issues_nonzero_wrapping_handles},
    };
    int failed = 0;
    for (const auto& [name, test] : tests) {
        try {
            test();
            std::cout << "ok   " << name << '\n';
        } catch (const std::exception& error) {
            ++failed;
            std::cout << "FAIL " << name << ": " << error.what() << '\n';
        }
    }
    std::cout << (std::size(tests) - failed) << '/' << std::size(tests) << " tests, " << checks << " checks\n";
    return failed ? 1 : 0;
}
