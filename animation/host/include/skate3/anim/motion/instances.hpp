#pragma once
// Per-node allocation retained by the MotionHost (motion_instances.rs). One
// Instance per runtime behaviour id, replaced on every controller allocation.
// RECOVERED per reference.
#include "skate3/anim/motion/operations.hpp"
#include <variant>

namespace skate3::anim::motion {

namespace instance {
struct Stateless {};
struct Trick { std::int32_t updates{}; };
struct Crouching { std::optional<riding::crouching::State> state; };
struct SlideDeceleration { float value{}; };
// 82BB5930 initializes byte 8 once per allocated behaviour instance.
struct JumpInto { bool first_update{true}; };
} // namespace instance

using Instance =
    std::variant<instance::Stateless, grind::State, instance::Trick, offboard::MatchCadence, offboard::ToggleBoardState,
                 offboard::RunoutState, filter::State, landing::State, wipeout::State, offboard::BodyTweakState,
                 offboard::MatchAirTimeState, offboard::TwistLeanState, PlayAnimationInstance, push::PushInstance,
                 riding::turning::State, instance::Crouching, riding::body_tilt::State, riding::riding_fakie::State,
                 riding::pumping::State, riding::FakieHead, native::LandingData, sliding::State,
                 instance::SlideDeceleration, riding::kickturn::State, air::SpinState, air::AirLegState,
                 gesture::CharacterGesture, hand::ShoveState, riding::manual::State, air::HippyJumpState,
                 air::FingerFlipState, air::AirDismountState, instance::JumpInto, moving_object::Coefficients>;

// Instance::new: the reference's per-operation allocation.
Instance make_instance(const MotionOperation& operation);

} // namespace skate3::anim::motion
