#pragma once
// Stock MotionGraph configuration (motion_nodes.rs): the complete
// MotionOperation set with native constructor defaults, and the factory the
// binding instantiates every authored operation through (8241BFF0 boundary,
// parameters via the parser's virtual+40). RECOVERED per reference.
#include "skate3/anim/graph_binding.hpp"
#include "skate3/anim/motion/air.hpp"
#include "skate3/anim/motion/conditions.hpp"
#include "skate3/anim/motion/filter.hpp"
#include "skate3/anim/motion/hand.hpp"
#include "skate3/anim/motion/hooks.hpp"
#include "skate3/anim/motion/native.hpp"
#include "skate3/anim/motion/push.hpp"
#include "skate3/anim/motion/sliding.hpp"
#include "skate3/anim/motion/tricks.hpp"
#include "skate3/anim/playback.hpp"
#include <variant>

namespace skate3::anim::motion {

namespace op {
struct Grind { grind::Operation operation; };
// Native constructor 82BC7B20 retains authored FastStrings (skateyaw / skatepitch).
struct SetDeckPitchAndYaw { AttributeName yaw{}, pitch{}; };
// TU3 vtable 82309664: Begin/Update/End all point to the empty 82B61BB8.
struct PrintText2D {};
struct ToggleBoard {};
// Factory 82BC6D40 defaults both identifiers to the string "0".
struct AttachIntent { std::string intent; AttributeName attribute{}; bool set{}; };
// Ctor 82BB36D8: angle, direction, quickness, speed, holding in native emission order.
struct SetTurning { std::array<AttributeName, 5> names{}; };
struct ApplyingBodyTilt {};
struct SettingBodyTilt { AttributeName name{}; };   // tilt_x, default "tilt_x"
struct Crouching { AttributeName name{}; };         // crouchName, default ""
struct Pumping {};
struct BipedCadence {};
struct MatchCadence {};
struct DisallowPumping {};
struct FakieHeadChannel {};
struct BodySpin {};
struct ClearTrickAttr {};
struct SetBumpCoefficients { AttributeName x{}, y{}; }; // X default BumpX, Y default BumpY
struct Wipeout { wipeout::Operation operation{}; };
struct CharacterGesture {};
struct EndGesture {};
struct ResetAnimation { offboard::ResetOperation operation{}; };
struct UpdateRidingFakie { riding::riding_fakie::Settings settings; };
struct SetSpeed { AttributeName name{}; std::optional<float> value; }; // attribute, setToValue
struct Hook { hooks::MotionHook hook; };
struct Condition { MotionCondition condition; };
struct Unsupported { graph::OperationKind kind{}; std::string name; };
} // namespace op

using MotionOperation =
    std::variant<op::Grind, tricks::Operation, op::SetDeckPitchAndYaw, PlayAnimation, op::PrintText2D, op::ToggleBoard,
                 offboard::RunoutOperation, op::AttachIntent, push::PushOperation, op::SetTurning, op::ApplyingBodyTilt,
                 op::SettingBodyTilt, op::Crouching, op::Pumping, op::BipedCadence, op::MatchCadence,
                 offboard::BodyTweakSettings, op::DisallowPumping, op::FakieHeadChannel, native::Operation,
                 sliding::Operation, riding::kickturn::Operation, op::BodySpin, air::AirLegOperation, op::ClearTrickAttr,
                 native::ScoringTrick, op::SetBumpCoefficients, landing::Operation, op::Wipeout,
                 offboard::TwistLeanOperation, hand::Operation, filter::Operation, op::CharacterGesture,
                 op::EndGesture, hand::ShoveOperation, op::ResetAnimation, op::UpdateRidingFakie, stock::Operation,
                 op::SetSpeed, op::Hook, riding::RidingOperation, op::Condition, op::Unsupported>;

// Reference variant name (Debug form head), e.g. "Play", "Unsupported".
const char* operation_name(const MotionOperation& operation);
// "<Kind:?> `<name>`" for an Unsupported operation, else the variant name.
std::string describe(const MotionOperation& operation);
inline bool is_unsupported(const MotionOperation& operation) {
    return std::holds_alternative<op::Unsupported>(operation);
}

// MotionFactory (OperationFactory concept of graph_binding.hpp).
struct MotionFactory {
    using Instance = MotionOperation;
    // Throws "MotionGraph operation has no name" and the family parse errors.
    // Never returns empty: unregistered names become op::Unsupported{kind, name}.
    std::optional<MotionOperation> create(graph::OperationKind kind, graph::Node parent, const graph::Attributes& a);
    // 82BB56B8 for PlayAnimation; every other node inherits the verified no-op AddParam.
    void add_parameter(MotionOperation& instance, const graph::Attributes& a);
};

} // namespace skate3::anim::motion
