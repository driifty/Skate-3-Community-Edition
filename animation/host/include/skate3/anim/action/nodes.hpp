#pragma once
// Authored ActionGraph operation configuration and the factory that
// instantiates every operation of a loaded graph. Port of skate-game
// graph_host/action_nodes.rs (Parameter, ActionOperation, ActionInstance,
// ActionFactory). Provenance: RECOVERED per reference.
//
// The factory follows the parser boundary of 82C15F50: `create` receives the
// operation's complete attribute map (8241BFF0), `add_parameter` each nested
// `param` map in authored order (virtual+40). It satisfies
// graph::OperationFactory and is used through Binding::instantiate_operations.
#include "skate3/anim/action/conditions.hpp"
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace skate3::anim::action {

// Every authored value an ActionGraph behaviour may consume, read with the
// binary attribute encodings directly (text, float word, boolean byte).
struct Parameter {
    std::optional<std::string> name;
    std::optional<std::string> mg_intent;       // MGIntent
    std::optional<std::string> mg_intent_mag;   // MGIntentMag
    std::optional<std::string> mg_intent_angle; // MGIntentAngle
    std::optional<std::string> ag_intent;       // AGIntent
    std::optional<std::string> text;            // value (text)
    std::optional<std::uint32_t> float_bits;    // value (float word)
    std::optional<std::uint8_t> boolean_byte;   // value (boolean byte)
    std::optional<float> default_value;         // defaultValue (float word)
    std::optional<float> scale;                 // scale (float word)
    // onUpdate; both TU3 constructors 82BA23C0/82BA1768 default it to true.
    bool on_update{true};
    // filter1 (else filter), filter2, fakieFilter, mirrorFilter ordinals.
    std::array<std::uint32_t, 4> filters{};
    std::uint32_t angle_filter{}; // angleFilter
    // negateOnMirror; BoardAdjust 82BA2A90 passes true as the default.
    bool negate_on_mirror{true};
    bool operator==(const Parameter&) const = default;
};
Parameter parse_parameter(const graph::Attributes& attributes);

// Filter names initialised by TU3 82F847C0..82F84850 and consumed by
// 82BA0A48: negate 1, abs 2, oneMinus 3, clamp 4, angleFlip 5, angleRot90 6,
// angleRotN90 7; anything else (including absence) 0.
std::uint32_t parse_filter(std::optional<std::string_view> name);

namespace op {
struct Condition { CoreCondition condition; };
struct ExtraCondition { action::ExtraCondition condition; };
struct PhysicsRequestsDismount {}; // 82BA1680 (VERIFIED): State +77
struct IsLandingOnBoard {};        // 82BA16F0 (VERIFIED): State16 == 503
struct CreateMgIntent {};          // CreateMGIntentFromAGIntent
struct CreateMgTimeIntent {};      // CreateMGTimeIntentFromAGIntent
struct CreateConstMgIntent {};     // CreateConstMGIntent
struct BoardAdjust {};             // 82BA2BA8 / 82BA2BC8 / 82BA2EB8
struct CreateTrickIntentFromGesture {
    input::GestureGroup group{};
    std::optional<std::string> override_name;
};
struct JuiceHook {};          // 82BA39A8
struct BodyFlippingSignal {}; // 82BA3380/33B8/35E0/3790
// PrintText2D: diagnostic presentation owned by this host; no intent effect.
struct PrintText { std::string text; };
struct Unsupported { graph::OperationKind kind{}; std::string name; };
} // namespace op

using ActionOperation =
    std::variant<op::Condition, op::ExtraCondition, op::PhysicsRequestsDismount, op::IsLandingOnBoard,
                 op::CreateMgIntent, op::CreateMgTimeIntent, op::CreateConstMgIntent, op::BoardAdjust,
                 op::CreateTrickIntentFromGesture, op::JuiceHook, op::BodyFlippingSignal, op::PrintText,
                 op::Unsupported>;

struct UnsupportedOperation {
    graph::OperationKind kind{};
    std::string name;
    bool operator==(const UnsupportedOperation&) const = default;
};

struct ActionInstance {
    ActionOperation operation;
    Parameter config;
    std::vector<Parameter> parameters;
    std::optional<UnsupportedOperation> unsupported() const;
    template <class T> bool is() const { return std::holds_alternative<T>(operation); }
};

// action_nodes.rs ActionFactory. Errors are thrown (std::runtime_error) and
// re-thrown by Binding::instantiate_operations with source context.
//   * an operation without a `name` attribute: "operation has no name attribute";
//   * conditions: action_conditions parse, then condition_nodes parse, then
//     PhysicsRequestsDismount / IsLandingOnBoard, else Unsupported;
//   * behaviours: CreateTrickIntentFromGesture (group, default "Square";
//     override), PrintText2D (text, default ""), CreateMGIntentFromAGIntent,
//     CreateMGTimeIntentFromAGIntent, CreateConstMGIntent, BoardAdjust,
//     JuiceHook, BodyFlippingSignal, else Unsupported;
//   * hooks: always Unsupported (no ActionGraph hook is registered).
struct ActionFactory {
    using Instance = ActionInstance;
    std::optional<Instance> create(graph::OperationKind kind, graph::Node parent, const graph::Attributes& attributes);
    void add_parameter(Instance& instance, const graph::Attributes& attributes);
};

} // namespace skate3::anim::action
