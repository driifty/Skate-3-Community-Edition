// MotionHost behaviour dispatch (motion_execute.rs, motion_score_execute.rs,
// motion_air_execute.rs routing) and the leaf arms (motion_execute_leaf.rs).
// Family bodies live in their own files; this file only routes, plus the
// trivial leaves the reference executes inline.
#include "skate3/anim/motion_host.hpp"
#include <bit>
#include <cmath>

namespace skate3::anim::motion {

namespace {
template <class... F>
struct Overload : F... {
    using F::operator()...;
};
template <class... F>
Overload(F...) -> Overload<F...>;

template <class T>
T& expect(Instance& instance, const char* mismatch) {
    auto* state = std::get_if<T>(&instance);
    if (!state) throw std::runtime_error(mismatch);
    return *state;
}

[[noreturn]] void invalid_instance(const MotionOperation& operation) {
    throw std::runtime_error("Invalid MotionGraph behavior instance " + describe(operation));
}

constexpr std::array<const char*, 5> pump_channels{"PUMP0", "PUMP1", "PUMP2", "PUMP3", "PUMP4"}; // 82F883C8

// motion_execute_leaf.rs execute.
void execute_leaf(MotionHost& host, BehaviorId behavior, const MotionOperation& operation, const Frame& frame, Phase phase) {
    Instance& slot = host.instance(behavior);
    std::visit(
        Overload{
            [&](const op::BipedCadence&) {
                if (phase == update_phase) offboard::biped_cadence(host.offboard_cadence_phase, &host.animation_phase, phase);
            },
            [&](const op::MatchCadence&) {
                auto* state = std::get_if<offboard::MatchCadence>(&slot);
                if (!state) invalid_instance(operation);
                if (phase == begin_phase) state->begin(host.offboard_cadence_phase, true);
                else if (phase == update_phase) state->update(&host.animation);
                else state->end();
            },
            [&](const offboard::BodyTweakSettings& settings) {
                auto* state = std::get_if<offboard::BodyTweakState>(&slot);
                if (!state) invalid_instance(operation);
                offboard::execute_body_tweak(host, settings, *state, phase);
            },
            [&](const op::SetDeckPitchAndYaw& op) {
                // Begin 82BAF100 copies completed Skeleton 536 then 540.
                // Vtable 8231FF24 Update/End both point to the empty 82B61BB8.
                if (phase != begin_phase) return;
                const auto& values = require(host.deck_yaw_pitch, "SetDeckPitchAndYaw requires completed Skeleton output");
                set_parameter(host.animation, op.yaw, values[0]);
                set_parameter(host.animation, op.pitch, values[1]);
            },
            // Retail ctor 82BA58E8 retains only diagnostic text/layout; all three
            // lifecycle slots in 82309664 are 82B61BB8 (blr).
            [&](const op::PrintText2D&) {},
            [&](const hand::ShoveOperation& op) {
                auto* state = std::get_if<hand::ShoveState>(&slot);
                if (!state) invalid_instance(operation);
                hand::execute_shove(host, op, *state, phase);
            },
            [&](const op::CharacterGesture&) {
                auto* state = std::get_if<gesture::CharacterGesture>(&slot);
                if (!state) invalid_instance(operation);
                gesture::execute_character_gesture(host, *state, phase);
            },
            [&](const op::EndGesture&) {
                // EndGesture has no instance; it tears down the persistent owner.
                if (phase == begin_phase) host.end_gesture_channels();
            },
            [&](const native::Operation& op) {
                switch (op.kind) {
                case native::Operation::Kind::StoreLandingData: {
                    auto* state = std::get_if<native::LandingData>(&slot);
                    if (!state) invalid_instance(operation);
                    if (phase == update_phase) {
                        // Reference order: the category requirement precedes the COM/up one
                        // (C++ argument evaluation order is unspecified).
                        const std::uint32_t category =
                            require(host.condition_inputs.physical_state, "StoreLandingData requires physical category").category;
                        native::store_landing_data(
                            *state, category, require(host.native_physical, "StoreLandingData requires raw physical COM velocity/up"), host.riding);
                    }
                    break;
                }
                case native::Operation::Kind::EndShimmy:
                    if (phase == begin_phase) native::end_shimmy(host.animation, op.blend_time);
                    break;
                case native::Operation::Kind::Score:
                    if (phase == update_phase)
                        host.score_packet.set(require(host.playback_context.is_mirrored, "Score augmentation requires animation stance")
                                                  ? op.mirrored
                                                  : op.regular);
                    break;
                }
            },
            [&](const riding::kickturn::Operation& op) {
                if (op.kind == riding::kickturn::Operation::Kind::ResetTimer) {
                    // 82BAE8D0 is both Begin and End; v136 = 8258F930 clears 3224.
                    if (phase == begin_phase || phase == end_phase) host.riding.time_since_kickturn = 0.f;
                    return;
                }
                auto* state = std::get_if<riding::kickturn::State>(&slot);
                if (!state) invalid_instance(operation);
                riding::kickturn::execute(*state, op.parameters, host.settings.kickturn, host.animation, frame.dt, phase);
            },
            [&](const op::FakieHeadChannel&) {
                auto* state = std::get_if<riding::FakieHead>(&slot);
                if (!state) invalid_instance(operation);
                riding::execute_fakie_head(host, *state, phase);
            },
            [&](const op::Pumping&) {
                auto* state = std::get_if<riding::pumping::State>(&slot);
                if (!state) invalid_instance(operation);
                riding::execute_pumping(host, *state, phase);
            },
            [&](const op::DisallowPumping&) {
                if (phase == begin_phase) {
                    for (const char* name : pump_channels) host.animation.channels.end_with(name, std::bit_cast<float>(0x3dcccccdu), false);
                    host.allow_pumping = false;
                } else if (phase == end_phase) {
                    host.allow_pumping = true;
                }
            },
            [&](const op::SetSpeed& op) {
                if (phase != update_phase) return;
                // 82BB0948 sets a tree parameter; it does not call SetSpeed on the
                // animation clock. Source uses abs(PhysOutMotion 164).
                const float value = op.value ? *op.value
                                             : require(host.crouching_physical, "SetSpeed requires actual ground-projected speed").body_164;
                set_parameter(host.animation, op.name, std::fabs(value));
            },
            [&](const op::UpdateRidingFakie& op) {
                auto* state = std::get_if<riding::riding_fakie::State>(&slot);
                if (!state) invalid_instance(operation);
                riding::execute_update_riding_fakie(host, op.settings, *state, frame, phase);
            },
            [&](const stock::Operation& op) { stock::execute(host, behavior, op, frame, phase); },
            [&](const op::SettingBodyTilt& op) {
                auto* state = std::get_if<riding::body_tilt::State>(&slot);
                if (!state) invalid_instance(operation);
                riding::execute_setting_body_tilt(host, op.name, *state, phase);
            },
            [&](const PlayAnimation& op) {
                auto* state = std::get_if<PlayAnimationInstance>(&slot);
                if (!state) invalid_instance(operation);
                if (phase == begin_phase) state->begin(op, host.playback_context, host.animation);
                else if (phase == update_phase) state->update(op, host.animation);
                else state->end();
            },
            [&](const op::AttachIntent& op) {
                if (phase == update_phase) host.animation.attach(op.intent, op.attribute, op.set);
            },
            [&](const riding::RidingOperation& op) {
                std::optional<std::uint32_t> category;
                if (host.condition_inputs.physical_state) category = host.condition_inputs.physical_state->category;
                std::optional<float> height;
                if (host.crouching_physical) height = host.crouching_physical->animation_height_72;
                riding::execute(host.riding, op, phase, frame, host.animation, category, height, host.flags.manualing);
            },
            [&](const op::ApplyingBodyTilt&) {
                if (phase == begin_phase) host.applying_body_tilt = true;
                else if (phase == end_phase) host.applying_body_tilt = false;
            },
            [&](const op::Crouching& op) {
                auto* state = std::get_if<instance::Crouching>(&slot);
                if (!state) invalid_instance(operation);
                riding::execute_crouching(host, op.name, state->state, frame, phase);
            },
            [&](const op::SetTurning& op) {
                auto* state = std::get_if<riding::turning::State>(&slot);
                if (!state) invalid_instance(operation);
                riding::execute_set_turning(host, op.names, *state, frame, phase);
            },
            [&](const push::PushOperation&) {
                auto* state = std::get_if<push::PushInstance>(&slot);
                if (!state) invalid_instance(operation);
                push::execute(host, *state, frame, phase);
            },
            [&](const op::Unsupported& op) {
                throw std::runtime_error(std::string("Unsupported MotionGraph ") + graph::operation_kind_debug_name(op.kind) + " " +
                                         op.name);
            },
            [&](const auto&) { invalid_instance(operation); },
        },
        operation);
}
} // namespace

Instance& MotionHost::instance(BehaviorId behavior) {
    if (behavior >= instances.size()) throw std::runtime_error("Unallocated MotionGraph behavior");
    return instances[behavior];
}

void MotionHost::execute(BehaviorId behavior, const Frame& frame, Phase phase) {
    if (behavior >= remap.behaviors.size()) throw std::runtime_error("Unbound MotionGraph behavior");
    const MotionOperation& operation = operations.at(remap.behaviors[behavior]);

    if (const auto* grind_op = std::get_if<op::Grind>(&operation)) {
        const bool attributes = std::holds_alternative<grind::CreateAttributes>(grind_op->operation);
        if (phase == end_phase || (phase == begin_phase && attributes)) return;
        grind::Physical observation = require(grind_physical, "Grind graph requires completed physical grind observations");
        if ((phase == begin_phase && std::holds_alternative<grind::Fade>(grind_op->operation)) ||
            (phase == update_phase && observation.grinding && attributes))
            observation.animation_mirrored =
                (require(animation.skater_animation_flags, "Grind graph requires live animation stance") & 0x40000000u) != 0;
        if (behavior >= instances.size()) throw std::runtime_error("Unallocated grind behavior");
        auto& state = expect<grind::State>(instances[behavior], "Grind operation/instance mismatch");
        grind::execute(state, grind_op->operation, phase, frame.dt, settings.grind, observation, animation);
        return;
    }
    if (const auto* trick = std::get_if<tricks::Operation>(&operation)) {
        auto& updates = expect<instance::Trick>(instance(behavior), "Trick operation/instance mismatch").updates;
        tricks::execute(*this, *trick, updates, phase);
        return;
    }
    if (std::holds_alternative<op::ToggleBoard>(operation)) {
        offboard::execute_toggle_board(*this, behavior, phase);
        return;
    }
    if (std::holds_alternative<offboard::RunoutOperation>(operation)) {
        // The native producer samples a physical runout bundle at Begin.
        if (behavior >= instances.size()) throw std::runtime_error("Unallocated runout behavior");
        auto& state = expect<offboard::RunoutState>(instances[behavior], "Runout operation/instance mismatch");
        if (phase == begin_phase) {
            offboard::runout_begin(state, runout_physical);
            return;
        }
        offboard::runout_update(state, &animation);
        return;
    }
    // motion_score_execute.rs execute_score_or_bump.
    if (const auto* scoring = std::get_if<native::ScoringTrick>(&operation)) {
        native::execute(*scoring, score_packet.trick_names, score_packet.flags, phase);
        return;
    }
    if (const auto* bump = std::get_if<op::SetBumpCoefficients>(&operation)) {
        riding::execute_bump_coefficients(*this, bump->x, bump->y, phase);
        return;
    }
    if (const auto* slide = std::get_if<sliding::Operation>(&operation)) {
        sliding::execute(*this, behavior, *slide, frame, phase);
        return;
    }
    // motion_air_execute.rs execute_air: ClearTrickAttr | AirLeg | BodySpin.
    if (std::holds_alternative<op::ClearTrickAttr>(operation)) {
        air::clear_trick_attribute(animation, phase);
        return;
    }
    if (const auto* leg = std::get_if<air::AirLegOperation>(&operation)) {
        auto* state = std::get_if<air::AirLegState>(&instance(behavior));
        if (!state) invalid_instance(operation);
        air::execute_air_leg(*this, *leg, *state, frame, phase);
        return;
    }
    if (std::holds_alternative<op::BodySpin>(operation)) {
        auto* state = std::get_if<air::SpinState>(&instance(behavior));
        if (!state) invalid_instance(operation);
        air::execute_body_spin(*this, *state, frame, phase);
        return;
    }
    if (const auto* twist = std::get_if<offboard::TwistLeanOperation>(&operation)) {
        offboard::execute_twist_lean(*this, behavior, *twist, phase);
        return;
    }
    if (const auto* wipe = std::get_if<op::Wipeout>(&operation)) {
        wipeout::execute(*this, behavior, wipe->operation, phase);
        return;
    }
    if (const auto* intent_filter = std::get_if<filter::Operation>(&operation)) {
        filter::execute(*this, behavior, *intent_filter, frame, phase);
        return;
    }
    if (const auto* reset = std::get_if<op::ResetAnimation>(&operation)) {
        // 82BB8F70 guarantees AG intents -> MG output/intents -> SkaterAnim order.
        if (phase == begin_phase) {
            if (reset->operation == offboard::ResetOperation::SkaterAnimation) {
                action_intents.clear();
                action_controls = ActionControls{};
                animation.motion_intents.clear();
                animation.filtered_intents.clear();
                // 825953B0's represented selective MG output reset.
                flags = landing::Flags{};
                is_power_sliding = false;
                riding.last_good_landing_velocity = 0.f;
                riding.manual_out_timer = 0.f;
                hand_services.busy_hands = {0u, 0u};
                gesture_publication.reset();
                animation.reset_from_stock();
            } else {
                animation.reset_to_given_stance();
            }
            // Later PlayAnimation nodes in this same traversal see the reset.
            playback_context.is_mirrored.reset();
            if (animation.skater_animation_flags) playback_context.is_mirrored = (*animation.skater_animation_flags & 0x40000000u) != 0;
            playback_context.is_switch = animation.relative_stance == 1;
        }
        return;
    }
    if (const auto* hand_op = std::get_if<hand::Operation>(&operation)) {
        hand_services.execute(*hand_op, phase, animation);
        return;
    }
    if (const auto* land = std::get_if<landing::Operation>(&operation)) {
        if (behavior >= instances.size()) throw std::runtime_error("Unallocated landing behavior");
        auto& state = expect<landing::State>(instances[behavior], "Landing operation/instance mismatch");
        // StoreLandingData can update C54 earlier in this same graph traversal.
        std::optional<landing::Physical> observation = landing_physical;
        if (observation) observation->last_good_landing_velocity = riding.last_good_landing_velocity;
        landing::execute(*land, state, flags, animation, condition_random, observation, playback_context.is_mirrored, frame.dt, phase);
        return;
    }
    execute_leaf(*this, behavior, operation, frame, phase);
}

} // namespace skate3::anim::motion
