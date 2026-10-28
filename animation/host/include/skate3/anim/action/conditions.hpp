#pragma once
// ActionGraph condition leaves of the stock ActionGraph_OnBoard.stategraph.
//
// Port of the Skate 3 Rust reference (read-only):
//   skate-core   graph/conditions.rs          ActionCondition (CoreCondition here) and its inputs
//   skate-game   graph_host/condition_nodes.rs  attribute parsing, animation_attribute, state_time
//   skate-game   graph_host/action_conditions.rs  leaves on the prior animation/state output
//                                                 (ExtraCondition here)
//   skate-game   graph_host/motion_gameplay_conditions.rs  the three physical leaves the
//                                                 ActionGraph registers (parse + evaluate_physical)
//   skate-game   graph_host/motion_offboard/dismount.rs     DisableDismount
//   skate-core   trigonometry.rs asin            inverse sine inlined by DisablePushBrake
//
// Errors: where the reference returns Err the C++ throws std::runtime_error
// with the reference's message; ActionHost::condition_activation collects it
// into the tick diagnostics and answers 0, exactly as the reference does.
// An absent producer (empty std::optional input) is always such an error,
// never an implicit ground state, neutral speed or stance.
//
// Provenance: RECOVERED per reference unless marked VERIFIED (checked in the
// TU3 listing with research/private/tu3/feature_dis.py).
#include "skate3/anim/graph_binding.hpp"
#include "skate3/anim/graph_intents.hpp"
#include "skate3/anim/graph_runtime.hpp"
#include "skate3/anim/input/gesture.hpp"
#include "skate3/anim/input/intent_map.hpp"
#include "skate3/anim/motion/condition_inputs.hpp"
#include "skate3/anim/motion/stock_gameplay.hpp"
#include "skate3/anim/playback_tree.hpp"
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <variant>

namespace skate3::anim::action {

// ---------------------------------------------------------------- core leaves
// skate-core graph/conditions.rs ActionCondition. Shared by both stock graphs.
namespace leaf {
// HasAGIntent 82BA0EA8 (VERIFIED): absent key -> false; comparison None
// (condition+28 == 0) -> presence only; otherwise Compare 82C12AB8 on the value.
struct HasIntent { std::string name; graph::NumericCondition numeric{}; };
// TimeSinceLastInput 82BA15F8 (VERIFIED): Compare on PhysOut misc(+56)+128.
struct TimeSinceLastInput { graph::NumericCondition numeric{}; };
// PhysicsSpeedCompare: skateboard +168 (alongSkateZ) else +164.
struct Speed { bool along_skate_z{}; graph::NumericCondition numeric{}; };
// PhysicsSpeedAndSlopeCompare: skateboard +192.
struct SpeedAndSlope { graph::NumericCondition numeric{}; };
// PhysFilteredState: filtered state category (+0) equality.
struct FilteredState { std::uint32_t state{}; };
// IsGrinding: grinding byte (+80) and, when authored, the five-word encoded
// grind name compared by 824714D0.
struct Grinding { std::optional<std::string> name; };
struct Mirrored {};    // actor stance 82BA4C30
struct RidingFakie {}; // actor stance 82BA4C78
// DisablePushBrake 82BA5150 (routine shape and constants VERIFIED; see
// push_brake_disabled).
struct DisablePushBrake {};
// CurrentState: `name` resolves relative to the containing state through
// 82C16C10 (Binding::find_state, ascent enabled), bound once at load
// (bind_current_states); 82C13820 then tests the current state and its
// ancestors.
struct CurrentState { std::string name; std::optional<std::size_t> target; };
} // namespace leaf

using CoreCondition = std::variant<leaf::HasIntent, leaf::TimeSinceLastInput, leaf::Speed, leaf::SpeedAndSlope,
                                   leaf::FilteredState, leaf::Grinding, leaf::Mirrored, leaf::RidingFakie,
                                   leaf::DisablePushBrake, leaf::CurrentState>;

// condition_nodes.rs `parse`: HasAGIntent, TimeSinceLastInput,
// PhysicsSpeedCompare, PhysicsSpeedAndSlopeCompare, PhysFilteredState,
// IsGrinding, IsMirrored, IsRidingFakie, DisablePushBrake, CurrentState;
// nullopt for any other name. Throws "PhysFilteredState has undefined state
// `<s>`" for a state outside invalid/ground/air/grind/wipeout/teleport/
// offboard/offboardair (0..7).
// Numeric fields use graph::parse_numeric_condition (82C126F0, VERIFIED). The
// reference reads the field-less threshold from an attribute with an empty
// name; the listing (and graph::) keeps the constant zero. No stock
// ActionGraph condition has an empty-named attribute, and a field-less
// comparison (None) never reads its threshold, so the results are identical.
std::optional<CoreCondition> parse_core_condition(const graph::Attributes& attributes);

// skate-core ActionCondition::evaluate. `parents` is the binding's state
// parent table (Binding::states[i].parent). Throws the reference's messages
// for absent inputs ("PhysicsSpeedCompare needs skateboard output", ...).
bool evaluate(const CoreCondition& condition, const motion::ConditionInputs& input,
              const input::IntentMap& action_intents, std::optional<std::size_t> current,
              std::span<const std::optional<std::size_t>> parents);

// skate-core trigonometry.rs `asin`: the inverse-sine polynomial inlined by
// DisablePushBrake 82BA5150. Coefficient vectors VERIFIED at 822F9820 /
// 822F9830 / 822F9840 and the radicand constant 0x3F800001 at 822FB840, with
// the listing's lane assignment and fused vmaddfp/vnmsubfp structure. The
// vrsqrtefp estimate is the reference HOST policy (exact 1/sqrt, then the
// recovered refinement step), as input::reciprocal_square_root_estimate;
// numerical agreement with Xenon's estimate is not verified.
float native_asin(float value);

// PushBrakeInputs::disabled (82BA5150): degrees = asin(Ground80.Y) *
// 0x42652EE1 (vmulfp, VERIFIED at 82084620); 90.0 (82256FD8) - degrees >
// maximum ground angle (global collection 316, layout +1844), or the
// skeleton byte +598. A free function because motion::PushBrakeInputs is
// another module's read-only declaration; that member can forward here.
bool push_brake_disabled(const motion::PushBrakeInputs& inputs);

// DisableDismount 82BA5368 (VERIFIED): 0x3F23D70A (822F8C9C) > Ground80.Y
// with the strict vcmpgtfp (false for an unordered normal), or skeleton +598.
// Throws "DisableDismount requires actual Ground80 and Skeleton598" when absent.
bool dismount_disabled(const std::optional<motion::PushBrakeInputs>& inputs);

// condition_nodes.rs animation_attribute (82BA3A78): the first cached record
// with that name, the sequence filter (-1 = any), then the numeric scalar
// comparison only for kinds 0/2 and only when a comparison is authored.
bool animation_attribute(std::span<const AnimationAttribute> attributes, const AttributeName& name,
                         std::int32_t sequence_id, const graph::NumericCondition& numeric);

// condition_nodes.rs state_time (82BA45D0/82BA4658): the containing state's
// time must exist (state active) and not be negative.
bool state_time(const graph::Frame& frame, std::optional<std::size_t> target, const graph::NumericCondition& numeric);

// ---------------------------------------------------------------- action leaves
// graph_host/action_conditions.rs ActionCondition: leaves reading the prior
// animation/state output.
namespace leaf {
struct HasGestureIntent { input::GestureGroup group{}; };   // 82BA10C0 -> 82BA07F0 key presence
struct HasAnimAttribute {                                   // 82BA3A78
    AttributeName name{};
    std::int32_t sequence_id{-1};
    graph::NumericCondition numeric{};
};
struct InParentStateForTime {                               // 82BA45D0
    std::optional<std::size_t> target; // containing state, bound at load
    graph::NumericCondition numeric{};
};
// motion_gameplay_conditions.rs GameplayCondition, restricted to the three
// names the ActionGraph factory routes there.
struct Physical {
    enum class Kind : std::uint8_t {
        GrabbingObject, // 82BA5700: Offboard +304
        HandPlanting,   // 82BA55A8: Air +324, State16; parse order 82BA54A0
        FootPlanting,   // factory 82BCB308 -> VT 82321070 slot 48 = 82BBD888: Air448, Air212
    };
    Kind kind{};
    std::uint8_t state{};     // HandPlanting: "air" 0, "ground" 1
    std::uint8_t direction{}; // HandPlanting: "FS" 1, "BS" 0, else 2
};
struct IsTricking {};     // specific MotionGraph flag 27 (8258F8D8 lineage)
struct IsDroppingIn {};   // 82BA56B8: completed grind output +324
struct IsInLocomotion {}; // factory 82BC3F68 installs 8231ED5C; virtual48 8274CA90 = li r3,0 (VERIFIED)
struct DisableDismount {};
struct TimeToLand { graph::NumericCondition numeric{}; }; // 82BA7250: PhysOutAir +184 gated by byte 437
} // namespace leaf

using ExtraCondition = std::variant<leaf::HasGestureIntent, leaf::HasAnimAttribute, leaf::InParentStateForTime,
                                    leaf::Physical, leaf::IsTricking, leaf::IsDroppingIn, leaf::IsInLocomotion,
                                    leaf::DisableDismount, leaf::TimeToLand>;

// action_conditions.rs ActionCondition::parse: HasGestureIntent (group parse
// 82BA0F78, throws for an undefined group), HasAnimAttribute (attribute,
// sequenceid default -1.0 as a saturating i32), InParentStateForTime,
// IsGrabbingObject / IsHandPlanting / IsFootPlanting, IsDroppingIn,
// IsTricking, IsInLocomotion, DisableDismount, TimeToLand; nullopt otherwise.
// IsHandPlanting throws "IsHandPlanting has unauthored state <debug>".
std::optional<ExtraCondition> parse_extra_condition(const graph::Attributes& attributes);

// The published values an ExtraCondition reads (all owned by ActionHost).
struct ExtraConditionInputs {
    const input::IntentMap& action_intents;
    std::span<const AnimationAttribute> animation_attributes;
    const std::optional<motion::stock::GameplayConditions>& gameplay_conditions;
    std::optional<bool> dropping_in;
    std::optional<bool> is_tricking;
    const std::optional<motion::PushBrakeInputs>& push_brake;
};
// action_conditions.rs ActionCondition::evaluate; throws the reference's
// messages for absent producers.
bool evaluate(const ExtraCondition& condition, const ExtraConditionInputs& inputs, const graph::Frame& frame);

// motion_gameplay_conditions.rs evaluate_physical for the three leaves.
bool evaluate_physical(const leaf::Physical& condition, const motion::stock::GameplayConditions& physical);

// Rust `value as i32` (saturating, NaN -> 0).
std::int32_t saturating_i32(float value);
// Rust `{:?}` of a &str: quoted, with the reference's escapes.
std::string debug_string(std::string_view text);

} // namespace skate3::anim::action
