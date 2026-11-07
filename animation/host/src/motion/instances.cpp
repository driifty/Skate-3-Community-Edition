// Per-operation allocation (motion_instances.rs Instance::new).
#include "skate3/anim/motion/instances.hpp"

namespace skate3::anim::motion {

Instance make_instance(const MotionOperation& operation) {
    return std::visit(
        [](const auto& op) -> Instance {
            using T = std::decay_t<decltype(op)>;
            if constexpr (std::is_same_v<T, op::Grind>) return grind::State{};
            else if constexpr (std::is_same_v<T, tricks::Operation>) return instance::Trick{0};
            else if constexpr (std::is_same_v<T, op::ToggleBoard>) return offboard::ToggleBoardState{};
            else if constexpr (std::is_same_v<T, offboard::RunoutOperation>) return offboard::RunoutState{};
            else if constexpr (std::is_same_v<T, filter::Operation>) return filter::State{};
            else if constexpr (std::is_same_v<T, landing::Operation>) return landing::State{};
            else if constexpr (std::is_same_v<T, op::Wipeout>) return wipeout::State{};
            else if constexpr (std::is_same_v<T, offboard::TwistLeanOperation>) return offboard::TwistLeanState{};
            else if constexpr (std::is_same_v<T, PlayAnimation>) return PlayAnimationInstance{};
            else if constexpr (std::is_same_v<T, push::PushOperation>) return push::PushInstance(op);
            else if constexpr (std::is_same_v<T, op::SetTurning>) return riding::turning::State{0.f, 0.f, 2};
            else if constexpr (std::is_same_v<T, op::Crouching>) return instance::Crouching{};
            else if constexpr (std::is_same_v<T, op::SettingBodyTilt>) return riding::body_tilt::State{};
            else if constexpr (std::is_same_v<T, op::UpdateRidingFakie>) return riding::riding_fakie::State{};
            else if constexpr (std::is_same_v<T, op::Pumping>) return riding::pumping::State{};
            else if constexpr (std::is_same_v<T, op::BipedCadence>) return instance::Stateless{};
            else if constexpr (std::is_same_v<T, op::MatchCadence>) return offboard::MatchCadence{};
            else if constexpr (std::is_same_v<T, offboard::BodyTweakSettings>) return offboard::BodyTweakState{};
            else if constexpr (std::is_same_v<T, op::FakieHeadChannel>) return riding::FakieHead{};
            else if constexpr (std::is_same_v<T, native::Operation>) {
                if (op.kind == native::Operation::Kind::StoreLandingData) return native::LandingData{};
                return instance::Stateless{};
            } else if constexpr (std::is_same_v<T, sliding::Operation>) {
                if (op.kind == sliding::Operation::Kind::Update) return sliding::State{};
                if (op.kind == sliding::Operation::Kind::Deceleration) return instance::SlideDeceleration{0.f};
                return instance::Stateless{};
            } else if constexpr (std::is_same_v<T, riding::kickturn::Operation>) {
                if (op.kind == riding::kickturn::Operation::Kind::Steering) return riding::kickturn::State{};
                return instance::Stateless{};
            } else if constexpr (std::is_same_v<T, op::BodySpin>) return air::SpinState{};
            else if constexpr (std::is_same_v<T, air::AirLegOperation>) return air::AirLegState{};
            else if constexpr (std::is_same_v<T, op::CharacterGesture>) return gesture::CharacterGesture{};
            else if constexpr (std::is_same_v<T, hand::ShoveOperation>) return hand::ShoveState{};
            else if constexpr (std::is_same_v<T, stock::Operation>) {
                switch (op.kind) {
                case stock::Operation::Kind::MatchAirTime: return offboard::MatchAirTimeState{};
                case stock::Operation::Kind::SetManualAngle: return riding::manual::State{};
                case stock::Operation::Kind::HippyJumpAntic: return air::HippyJumpState{};
                case stock::Operation::Kind::FingerFlipOut: return air::FingerFlipState{};
                case stock::Operation::Kind::JumpInto: return instance::JumpInto{true};
                case stock::Operation::Kind::AirDismounting: return air::AirDismountState{};
                // MovingObject ctor 82BB64B8: the instance's own copy of the coefficients block (zeroed at +48..+84).
                case stock::Operation::Kind::MovingObject: return moving_object::Coefficients{};
                default: return instance::Stateless{};
                }
            } else return instance::Stateless{}; // ResetAnimation and every other node
        },
        operation);
}

} // namespace skate3::anim::motion
