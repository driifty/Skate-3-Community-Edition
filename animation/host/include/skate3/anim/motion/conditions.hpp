#pragma once
// Concrete MotionGraph condition leaves (motion_conditions.rs) and the shared
// ActionGraph/MotionGraph condition attributes (condition_nodes.rs over
// skate-core graph/conditions.rs ActionCondition). RECOVERED per reference.
#include "skate3/anim/graph_compile.hpp"
#include "skate3/anim/graph_intents.hpp"
#include "skate3/anim/motion/common.hpp"
#include "skate3/anim/motion/condition_inputs.hpp"
#include "skate3/anim/motion/gesture.hpp"
#include "skate3/anim/motion/grind.hpp"
#include "skate3/anim/motion/landing.hpp"
#include "skate3/anim/motion/offboard.hpp"
#include "skate3/anim/motion/riding.hpp"
#include "skate3/anim/motion/stock_gameplay.hpp"
#include "skate3/anim/motion/wipeout.hpp"
#include <variant>

namespace skate3::anim::motion {
class MotionHost;

// ---------------------------------------------------------------- shared leaves
namespace shared {
struct HasIntent { std::string name; graph::NumericCondition numeric{}; };   // HasAGIntent 82BA0EA8
struct TimeSinceLastInput { graph::NumericCondition numeric{}; };           // 82BA15F8
struct Speed { bool along_skate_z{}; graph::NumericCondition numeric{}; };  // PhysicsSpeedCompare
struct SpeedAndSlope { graph::NumericCondition numeric{}; };                // PhysicsSpeedAndSlopeCompare
struct FilteredState { std::uint32_t state{}; };                            // PhysFilteredState
struct Grinding { std::optional<std::string> name; };                       // IsGrinding (824714D0 name compare)
struct Mirrored {};                                                         // IsMirrored
struct RidingFakie {};                                                      // IsRidingFakie
struct DisablePushBrake {};                                                 // 82BA5150
// Name resolves relative to the containing state (82C16C10); bound once.
struct CurrentState { std::string name; std::optional<std::size_t> target; };
using ActionCondition = std::variant<HasIntent, TimeSinceLastInput, Speed, SpeedAndSlope, FilteredState, Grinding,
                                     Mirrored, RidingFakie, DisablePushBrake, CurrentState>;

// condition_nodes.rs parse: HasAGIntent, TimeSinceLastInput, PhysicsSpeedCompare,
// PhysicsSpeedAndSlopeCompare, PhysFilteredState (throws for an undefined state),
// IsGrinding, IsMirrored, IsRidingFakie, DisablePushBrake, CurrentState.
std::optional<ActionCondition> parse(const graph::Attributes& a);
// skate-core ActionCondition::evaluate. DisablePushBrake throws (asin not ported).
bool evaluate(const ActionCondition& condition, const ConditionInputs& input, const IntentMap& action_intents,
              std::optional<std::size_t> current, std::span<const std::optional<std::size_t>> parents);

// Original 82BA3A78: first cached record, sequence filter, then the numeric
// scalar comparison only for kinds 0/2.
bool animation_attribute(std::span<const AnimationAttribute> attributes, const AttributeName& name,
                         std::int32_t sequence_id, const graph::NumericCondition& numeric);
// Original 82BA45D0/82BA4658 rejects an inactive containing state's time.
bool state_time(const Frame& frame, std::optional<std::size_t> target, const graph::NumericCondition& numeric);
} // namespace shared

// ---------------------------------------------------------------- MotionCondition
namespace cond {
struct HasTweak { graph::NumericCondition numeric{}; };                       // 82BA6B90
struct CurrentGrabType { GrabType grab{}; };                                  // 82BA7760/82BA7848
struct ManualOutTimerIsActive {};                                             // 82BA78B0
struct HasGestureIntent { gesture::Group group{}; };                          // 82BA10C0
struct DisableDismount {};                                                    // 82BA5368
struct PushOff {};                                                            // 8281DD70
struct Shared { shared::ActionCondition condition; };
struct Intent { std::string name; bool filtered{}; graph::NumericCondition numeric{}; }; // 82BA59D8/82BA6AC0
struct AnimationAttribute { AttributeName name{}; std::int32_t sequence_id{}; graph::NumericCondition numeric{}; };
struct ExpireInTime { graph::NumericCondition numeric{}; };                   // 82BA65A0
struct WillExpire { float in_time{}; std::optional<std::string> tag; bool wait_for_transitions{}; }; // 82BA6620/82BA6708
struct InTimeWindow { float start{}; float length{}; };                       // 82BC4558/82BA6808
struct InStateForTime { std::string name; std::optional<std::size_t> target; graph::NumericCondition numeric{}; }; // 82BC3788/82BA4658
struct InParentStateForTime { std::optional<std::size_t> target; graph::NumericCondition numeric{}; }; // 82BA45D0
struct ProSkater { AttributeName skater{}; };                                 // 82BC56C0/82BA6A48
struct BreakOutOfPush {};                                                     // 82BA6258
struct ShouldLeaveSlide { bool right{}; };                                    // factory 82BC54B8, 82BA7130
struct RidingGoofy {};                                                        // 82BA5AA8
struct RidingSwitch {};
struct MongoPushFootTooFar {};                                                // 82BA6378
struct LastState { std::string name; std::optional<std::size_t> target; };   // 82BA4798
struct TimeToLand { graph::NumericCondition numeric{}; };                     // 82BA7250
struct ObTimeToLand { graph::NumericCondition numeric{}; };                   // 82BA5770
struct ObTrajTime { graph::NumericCondition numeric{}; };                     // 82BA4528
struct IsBipedGroundThin {};
struct IsHoldingSkateboard {};
struct IsStandingOnMovingObject {};
struct DebugAnimationsMode {}; // retail debug gate: resolved false
// AngleAdjustByAnimationEndLessThan (TU3 factory 82BC6398, Activation 82BA7598, RECOVERED): the wrapped angle the
// MovingObject behaviour still has to blend (SkaterAnim's blend_target_angle - last_full_angle) per remaining frame of
// the current animation, below MaxDeltaAngle degrees (default 2). moving_object.hpp has the math.
struct AngleAdjustByAnimationEndLessThan { float max_delta_degrees{}; };
// IsArmChannelPlaying (TU3 factory 82F87750 -> ClassHelper 82BC47A0, Activation vtable 8231F7DC slot 12 = 82BA84F0,
// RECOVERED): the context actor's channel owner (+28, vt+24 has-channel) holds "GestureBoth" (830BE040), "GestureLeft"
// (830BE084), "GestureRight" (830BFCC0) or "Shove" (830BE010) - the gesture and shove channels. The drop-in waits on it.
struct IsArmChannelPlaying {};
} // namespace cond

using MotionCondition =
    std::variant<grind::conditions::Condition, cond::HasTweak, cond::CurrentGrabType, cond::ManualOutTimerIsActive,
                 cond::HasGestureIntent, cond::DisableDismount, landing::Condition, wipeout::Condition, cond::PushOff,
                 cond::Shared, cond::Intent, cond::AnimationAttribute, cond::ExpireInTime, cond::WillExpire,
                 cond::InTimeWindow, cond::InStateForTime, cond::InParentStateForTime, cond::ProSkater,
                 cond::BreakOutOfPush, cond::ShouldLeaveSlide, cond::RidingGoofy, cond::RidingSwitch,
                 cond::MongoPushFootTooFar, cond::LastState, stock::GameplayCondition, riding::MotionRidingCondition,
                 cond::TimeToLand, cond::ObTimeToLand, cond::ObTrajTime, offboard::LocoState, offboard::GroundSlopeType,
                 cond::IsBipedGroundThin, cond::IsHoldingSkateboard, cond::IsStandingOnMovingObject,
                 cond::DebugAnimationsMode, stock::Condition, cond::AngleAdjustByAnimationEndLessThan,
                 cond::IsArmChannelPlaying>;

// MotionCondition::parse. Empty = unregistered (the factory makes it Unsupported).
std::optional<MotionCondition> parse_condition(const graph::Attributes& a);
// MotionCondition::evaluate. Not-yet-ported leaves throw (collected into the
// tick diagnostics by MotionHost::condition_activation, like any Err).
bool evaluate(const MotionCondition& condition, MotionHost& host, const Frame& frame);
const char* condition_name(const MotionCondition& condition);

} // namespace skate3::anim::motion
