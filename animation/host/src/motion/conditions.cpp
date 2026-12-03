// MotionGraph condition leaves (motion_conditions.rs) and the shared condition
// attributes/evaluation (condition_nodes.rs, skate-core graph/conditions.rs).
#include "skate3/anim/motion/conditions.hpp"
#include "skate3/anim/action/conditions.hpp"
#include "skate3/anim/motion_host.hpp"
#include <bit>
#include <cmath>

namespace skate3::anim::motion {

bool PushBrakeInputs::disabled() const {
    // DisablePushBrake 82BA5150: 90 - asin(Ground80.Y) * 0x42652EE1 > collection
    // 316 +1844, or Skeleton598 (skate-core graph/conditions.rs; shared port).
    return action::push_brake_disabled(*this);
}

namespace shared {

std::optional<ActionCondition> parse(const graph::Attributes& a) {
    const auto name = a.text("name").value_or("");
    if (name == "HasAGIntent") return HasIntent{text_attribute(a, "intent", ""), graph::parse_numeric_condition(a)};
    if (name == "TimeSinceLastInput") return TimeSinceLastInput{graph::parse_numeric_condition(a)};
    if (name == "PhysicsSpeedCompare")
        return Speed{a.boolean_byte("alongSkateZ", 0) != 0, graph::parse_numeric_condition(a)};
    if (name == "PhysicsSpeedAndSlopeCompare") return SpeedAndSlope{graph::parse_numeric_condition(a)};
    if (name == "PhysFilteredState") {
        static constexpr std::array<std::string_view, 8> states{"invalid", "ground",   "air",     "grind",
                                                                "wipeout", "teleport", "offboard", "offboardair"};
        const auto state = a.text("state").value_or("");
        for (std::size_t i = 0; i < states.size(); ++i)
            if (state == states[i]) return FilteredState{static_cast<std::uint32_t>(i)};
        throw std::runtime_error("PhysFilteredState has undefined state `" + std::string(state) + "`");
    }
    if (name == "IsGrinding") return Grinding{optional_text(a, "grindName")};
    if (name == "IsMirrored") return Mirrored{};
    if (name == "IsRidingFakie") return RidingFakie{};
    if (name == "DisablePushBrake") return DisablePushBrake{};
    if (name == "CurrentState") return CurrentState{text_attribute(a, "state", ""), std::nullopt};
    return std::nullopt;
}

namespace {
// 82C13820: the state itself, then its ancestors.
bool in_state_chain(std::optional<std::size_t> cursor, std::optional<std::size_t> target,
                    std::span<const std::optional<std::size_t>> parents) {
    if (!target) return false;
    while (cursor) {
        if (*cursor == *target) return true;
        cursor = *cursor < parents.size() ? parents[*cursor] : std::nullopt;
    }
    return false;
}
} // namespace

bool evaluate(const ActionCondition& condition, const ConditionInputs& input, const IntentMap& action_intents,
              std::optional<std::size_t> current, std::span<const std::optional<std::size_t>> parents) {
    return std::visit(
        [&](const auto& c) -> bool {
            using T = std::decay_t<decltype(c)>;
            if constexpr (std::is_same_v<T, HasIntent>) {
                // HasAGIntent 82BA0EA8 distinguishes presence-only from numeric.
                const auto value = action_intents.get(c.name);
                return value && (c.numeric.comparison == graph::Comparison::None || c.numeric.matches(*value));
            } else if constexpr (std::is_same_v<T, TimeSinceLastInput>) {
                return c.numeric.matches(require(input.time_since_last_input, "TimeSinceLastInput needs PhysOut miscellaneous+128"));
            } else if constexpr (std::is_same_v<T, Speed>) {
                const auto& speeds = require(input.speeds, "PhysicsSpeedCompare needs skateboard output");
                return c.numeric.matches(c.along_skate_z ? speeds.forward_speed : speeds.speed);
            } else if constexpr (std::is_same_v<T, SpeedAndSlope>) {
                return c.numeric.matches(
                    require(input.speeds, "PhysicsSpeedAndSlopeCompare needs skateboard output+192").speed_and_slope);
            } else if constexpr (std::is_same_v<T, FilteredState>) {
                return require(input.physical_state, "PhysFilteredState needs filtered physical state").category == c.state;
            } else if constexpr (std::is_same_v<T, Grinding>) {
                const auto& state = require(input.physical_state, "IsGrinding needs filtered physical state");
                // 824714D0 compares the five encoded words.
                return state.grinding && (!c.name || encode_name(*c.name) == encode_name(state.grind_name));
            } else if constexpr (std::is_same_v<T, Mirrored>) {
                return require(input.mirrored, "IsMirrored needs the motion-graph stance owner");
            } else if constexpr (std::is_same_v<T, RidingFakie>) {
                return require(input.riding_fakie, "IsRidingFakie needs the motion-graph stance owner");
            } else if constexpr (std::is_same_v<T, DisablePushBrake>) {
                return require(input.push_brake, "DisablePushBrake needs ground/skeleton outputs and stock angle").disabled();
            } else {
                return in_state_chain(current, c.target, parents);
            }
        },
        condition);
}

bool animation_attribute(std::span<const AnimationAttribute> attributes, const AttributeName& name,
                         std::int32_t sequence_id, const graph::NumericCondition& numeric) {
    for (const auto& a : attributes) {
        if (a.name != name) continue;
        return (sequence_id == -1 || sequence_id == a.sequence_id) &&
               (numeric.comparison == graph::Comparison::None || !(a.kind == 0 || a.kind == 2) ||
                (a.payload[0] && numeric.matches(std::bit_cast<float>(*a.payload[0]))));
    }
    return false;
}

bool state_time(const Frame& frame, std::optional<std::size_t> target, const graph::NumericCondition& numeric) {
    if (!target || *target >= frame.state_times.size()) return false;
    const auto time = frame.state_times[*target];
    return time && !(*time < 0.f) && numeric.matches(*time);
}

} // namespace shared

std::optional<MotionCondition> parse_condition(const graph::Attributes& a) {
    if (auto c = grind::conditions::parse(a)) return MotionCondition{*c};
    if (auto c = landing::parse_condition(a)) return MotionCondition{*c};
    if (auto c = wipeout::parse_condition(a)) return MotionCondition{*c};
    if (offboard::is_push_off_enabled(a)) return MotionCondition{cond::PushOff{}};
    if (offboard::is_disable_dismount(a)) return MotionCondition{cond::DisableDismount{}};
    const auto numeric = [&] { return graph::parse_numeric_condition(a); };
    const auto name = trim_name(a.text("name").value_or(""));
    if (name == "HasTweak") return MotionCondition{cond::HasTweak{numeric()}};
    if (name == "CurrentGrabType") {
        const auto grab = a.text("grab");
        if (!grab) throw std::runtime_error("CurrentGrabType requires grab");
        return MotionCondition{cond::CurrentGrabType{stock::parse_grab_type(*grab)}};
    }
    if (name == "ManualOutTimerIsActive") return MotionCondition{cond::ManualOutTimerIsActive{}};
    if (name == "HasGestureIntent") return MotionCondition{cond::HasGestureIntent{gesture::parse_group(a.text("group").value_or(""))}};
    // 82BA59D8 / 82BA6AC0: a missing intent is false even for NotEqual.
    if (name == "HasIntent" || name == "HasFilteredMotionGraphIntent")
        return MotionCondition{cond::Intent{text_attribute(a, "intent", ""), a.text("name") == "HasFilteredMotionGraphIntent", numeric()}};
    if (name == "HasAnimAttribute")
        return MotionCondition{cond::AnimationAttribute{name_attribute(a, "attribute", ""),
                                                        saturating_i32(float_attribute(a, "sequenceid", -1.f)), numeric()}};
    if (name == "ExpireInTime") return MotionCondition{cond::ExpireInTime{numeric()}}; // 82BA65A0
    if (name == "WillExpire") {                                                        // 82BA6620 / 82BA6708
        auto tag = optional_text(a, "InTimeTag");
        if (tag && tag->empty()) tag.reset();
        return MotionCondition{cond::WillExpire{float_attribute_bits(a, "InTime", 0), std::move(tag),
                                                a.boolean_byte("waitForTransitions", 1) != 0}};
    }
    if (name == "InTimeWindow") // 82BC4558 / 82BA6808
        return MotionCondition{cond::InTimeWindow{float_attribute_bits(a, "StartTime", 0), float_attribute_bits(a, "WindowFrameLength", 0)}};
    if (name == "InStateForTime") return MotionCondition{cond::InStateForTime{text_attribute(a, "state", ""), std::nullopt, numeric()}};
    if (name == "InParentStateForTime") return MotionCondition{cond::InParentStateForTime{std::nullopt, numeric()}};
    if (name == "IsProSkater") return MotionCondition{cond::ProSkater{name_attribute(a, "skater", "")}};
    if (name == "BreakOutOfPush") return MotionCondition{cond::BreakOutOfPush{}};
    if (name == "ShouldLeaveSlide") return MotionCondition{cond::ShouldLeaveSlide{a.boolean_byte("right", 1) != 0}};
    if (name == "IsRidingGoofy") return MotionCondition{cond::RidingGoofy{}};
    if (name == "IsRidingSwitch") return MotionCondition{cond::RidingSwitch{}};
    if (name == "MongoPushFootToFar") return MotionCondition{cond::MongoPushFootTooFar{}};
    if (name == "LastState") return MotionCondition{cond::LastState{text_attribute(a, "state", ""), std::nullopt}};
    if (stock::recognizes_gameplay(name)) return MotionCondition{stock::parse_gameplay(a)};
    if (riding::recognizes_condition(name)) return MotionCondition{riding::parse_condition(a)};
    if (name == "TimeToLand") return MotionCondition{cond::TimeToLand{numeric()}};
    if (name == "OBTimeToLand") return MotionCondition{cond::ObTimeToLand{numeric()}};
    if (name == "OBTrajTime") return MotionCondition{cond::ObTrajTime{numeric()}};
    if (name == "LocoState") return MotionCondition{offboard::parse_loco_state(a)};
    if (name == "GroundSlopeType") return MotionCondition{offboard::parse_ground_slope(a)};
    if (name == "IsBipedGroundThin") return MotionCondition{cond::IsBipedGroundThin{}};
    if (name == "IsHoldingSkateboard") return MotionCondition{cond::IsHoldingSkateboard{}};
    if (name == "IsArmChannelPlaying") return MotionCondition{cond::IsArmChannelPlaying{}}; // 82BA84F0
    if (name == "IsStandingOnMovingObject") return MotionCondition{cond::IsStandingOnMovingObject{}};
    if (name == "IsInDebugAnimationsMode") return MotionCondition{cond::DebugAnimationsMode{}};
    if (name == "AngleAdjustByAnimationEndLessThan")
        // TU3 factory 82BC6398: MaxDeltaAngle (8231D4A4) defaults to 2.0 (82060C50 = 0x40000000); no authored node sets it.
        return MotionCondition{cond::AngleAdjustByAnimationEndLessThan{float_attribute_bits(a, "MaxDeltaAngle", 0x40000000u)}};
    if (stock::recognizes_condition(name)) return MotionCondition{stock::parse_condition(a)};
    if (auto shared = shared::parse(a)) return MotionCondition{cond::Shared{std::move(*shared)}};
    return std::nullopt;
}

bool evaluate(const MotionCondition& condition, MotionHost& host, const Frame& frame) {
    return std::visit(
        [&](const auto& c) -> bool {
            using T = std::decay_t<decltype(c)>;
            if constexpr (std::is_same_v<T, grind::conditions::Condition>) {
                return grind::conditions::evaluate(c, require(host.grind_conditions, "Grind condition requires completed physical output"));
            } else if constexpr (std::is_same_v<T, cond::CurrentGrabType>) {
                // 82BA7760/82BA7848 compare through ISkaterAnim; SetGrabType writes that owner.
                return host.animation.grab_type == c.grab;
            } else if constexpr (std::is_same_v<T, cond::HasTweak>) {
                // TU3 82BA6B90: filtered MG map, at least one axis, vector magnitude.
                const auto x = host.animation.filtered_intent("TweakX");
                const auto y = host.animation.filtered_intent("TweakY");
                if (!x && !y) return false;
                const float xv = x.value_or(0.f), yv = y.value_or(0.f);
                return c.numeric.comparison == graph::Comparison::None || c.numeric.matches(std::sqrt(xv * xv + yv * yv));
            } else if constexpr (std::is_same_v<T, cond::ManualOutTimerIsActive>) {
                return host.riding.manual_out_timer > 0.f; // 82BA78B0
            } else if constexpr (std::is_same_v<T, cond::ShouldLeaveSlide>) {
                return host.slide_latch.should_leave(c.right);
            } else if constexpr (std::is_same_v<T, cond::HasGestureIntent>) {
                return gesture::has_intent(c.group, [&](std::string_view name) { return host.action_controls.has(name); });
            } else if constexpr (std::is_same_v<T, cond::DisableDismount>) {
                return offboard::disable_dismount(host.condition_inputs.push_brake);
            } else if constexpr (std::is_same_v<T, cond::Shared>) {
                return shared::evaluate(c.condition, host.condition_inputs, host.action_intents, frame.current, host.state_parents);
            } else if constexpr (std::is_same_v<T, stock::GameplayCondition>) {
                return stock::evaluate(c, host);
            } else if constexpr (std::is_same_v<T, riding::MotionRidingCondition>) {
                return riding::evaluate(c, host);
            } else if constexpr (std::is_same_v<T, cond::TimeToLand>) {
                const auto& p = require(host.gameplay_conditions, "TimeToLand requires physical condition publication");
                if (host.host_manual_catch && // ==== Realistic Mod ==== Manual Catch: a held flip is not caught by the time to land
                    (host.animation.motion_intent("KickflipHold") || host.animation.motion_intent("HeelflipHold") ||
                     host.animation.motion_intent("N_KickflipHold") || host.animation.motion_intent("N_HeelflipHold")))
                    return false;
                return p.time_to_land_valid && c.numeric.matches(p.time_to_land);
            } else if constexpr (std::is_same_v<T, cond::ObTimeToLand>) {
                return c.numeric.matches(
                    require(host.gameplay_conditions, "OBTimeToLand requires physical condition publication").offboard_time_to_land);
            } else if constexpr (std::is_same_v<T, cond::ObTrajTime>) {
                const auto& p = require(host.gameplay_conditions, "OBTrajTime requires physical condition publication");
                return p.offboard_trajectory_valid && c.numeric.matches(p.offboard_trajectory_time);
            } else if constexpr (std::is_same_v<T, cond::DebugAnimationsMode>) {
                return false;
            } else if constexpr (std::is_same_v<T, offboard::LocoState>) {
                return offboard::evaluate(c, require(host.offboard_locomotion_state,
                                                     "LocoState requires retained Biped locomotion through OffBoard84"));
            } else if constexpr (std::is_same_v<T, offboard::GroundSlopeType>) {
                return offboard::matches(c, require(host.ground_slope_type,
                                                    "GroundSlopeType requires the completed ground slope publication"));
            } else if constexpr (std::is_same_v<T, cond::IsBipedGroundThin>) {
                return require(host.biped_ground_thin, "IsBipedGroundThin requires the native ground geometry publication");
            } else if constexpr (std::is_same_v<T, cond::IsArmChannelPlaying>) {
                // 82BA84F0: GestureBoth, GestureLeft, GestureRight, then Shove (short-circuit order of the original).
                for (const char* name : {"GestureBoth", "GestureLeft", "GestureRight", "Shove"})
                    if (host.animation.channels.has(name)) return true;
                return false;
            } else if constexpr (std::is_same_v<T, cond::IsHoldingSkateboard>) {
                return host.toggle_board_physical && host.toggle_board_physical->holding_board;
            } else if constexpr (std::is_same_v<T, cond::IsStandingOnMovingObject>) {
                return require(host.gameplay_conditions, "IsStandingOnMovingObject requires the physical state publication").moving_object;
            } else if constexpr (std::is_same_v<T, cond::AngleAdjustByAnimationEndLessThan>) {
                // 82BA7598: the published SkaterAnim block (vt+88) and the current tree's length (vt+20) - time (vt+24).
                const float remaining = host.animation.current_length() - host.animation.current_time();
                return moving_object::angle_adjust_by_animation_end_less_than(host.moving_object_coefficients, remaining,
                                                                              c.max_delta_degrees);
            } else if constexpr (std::is_same_v<T, stock::Condition>) {
                return stock::evaluate(c, host);
            } else if constexpr (std::is_same_v<T, cond::PushOff>) {
                return true; // 8281DD70: li r3,1; blr
            } else if constexpr (std::is_same_v<T, wipeout::Condition>) {
                return wipeout::evaluate(c, host.wipeout_physical);
            } else if constexpr (std::is_same_v<T, landing::Condition>) {
                // The reference maps prelanding through override_prelanding(&spin)
                // for every landing leaf; only HasTiltToLargeForPreland reads it,
                // so the (absent-in-C++) spin settings are required only there.
                std::optional<bool> override_preland;
                if (c.kind == landing::Condition::Kind::HasTiltToLargeForPreland && host.prelanding_physical)
                    override_preland = host.prelanding_physical->override_prelanding(require(
                        host.settings.spin, "HasTiltToLargeForPreland requires anim_motion body_spin settings (Collections loader not ported)"));
                return landing::evaluate(c, host.landing_physical, host.flags, override_preland);
            } else if constexpr (std::is_same_v<T, cond::LastState>) {
                // 82BA4798 obtains the last state, then the CurrentState 82C13820 ancestor test.
                std::optional<std::size_t> cursor = frame.last;
                if (!c.target) return false;
                while (cursor) {
                    if (*cursor == *c.target) return true;
                    cursor = *cursor < host.state_parents.size() ? host.state_parents[*cursor] : std::nullopt;
                }
                return false;
            } else if constexpr (std::is_same_v<T, cond::Intent>) {
                const auto value = c.filtered ? host.animation.filtered_intent(c.name) : host.animation.motion_intent(c.name);
                return value && (c.numeric.comparison == graph::Comparison::None || c.numeric.matches(*value));
            } else if constexpr (std::is_same_v<T, cond::AnimationAttribute>) {
                return shared::animation_attribute(host.animation.tree_attributes(), c.name, c.sequence_id, c.numeric);
            } else if constexpr (std::is_same_v<T, cond::ExpireInTime>) {
                return c.numeric.matches(host.animation.property().remaining_before_wrap);
            } else if constexpr (std::is_same_v<T, cond::WillExpire>) {
                // 8296E988 uses the authored InTime if the tag is empty or the component absent.
                float time = c.in_time;
                if (c.tag && host.time_tags) {
                    const auto it = host.time_tags->find(*c.tag);
                    if (it == host.time_tags->end()) throw std::runtime_error("Missing MotionGraph float tag " + *c.tag);
                    time = it->second;
                }
                if (c.wait_for_transitions && host.animation.in_transition()) return false;
                const auto p = host.animation.property();
                return p.crossed_end || !(p.remaining_before_wrap > time);
            } else if constexpr (std::is_same_v<T, cond::InTimeWindow>) {
                if (host.animation.in_transition()) return false;
                const float time = host.animation.current_time();
                return !(time < c.start) && !(time > c.start + c.length);
            } else if constexpr (std::is_same_v<T, cond::InStateForTime> || std::is_same_v<T, cond::InParentStateForTime>) {
                return shared::state_time(frame, c.target, c.numeric);
            } else if constexpr (std::is_same_v<T, cond::ProSkater>) {
                return host.playback_context.pro_skater == c.skater;
            } else if constexpr (std::is_same_v<T, cond::BreakOutOfPush>) {
                // 82BA6258: current tree time >= out factor * length, and the push
                // lifecycle has not latched continue_push.
                const auto& push = require(host.push_state, "BreakOutOfPush requires initialized native push state");
                const float time = host.animation.current_time();
                return !(time < push.out_factor * host.animation.current_length()) && !push.continue_push;
            } else if constexpr (std::is_same_v<T, cond::RidingGoofy>) {
                const auto& stance = require(host.physical_stance, "IsRidingGoofy requires PhysOutAnimation stance bytes");
                return stance.first == stance.second;
            } else if constexpr (std::is_same_v<T, cond::RidingSwitch>) {
                return require(host.playback_context.is_switch, "IsRidingSwitch requires actual relative stance");
            } else if constexpr (std::is_same_v<T, cond::MongoPushFootTooFar>) {
                // 82BA6378 queries the FIRST cached tree record via 82D19010; the
                // event payload is a toe-bone FastString, not its weight.
                const auto contact = encode_name("push_contact");
                for (const auto& event : host.animation.tree_attributes()) {
                    if (event.name != contact) continue;
                    const auto matches = [&](std::string_view bone) {
                        const auto key = encode_name(bone);
                        for (std::size_t i = 0; i < 5; ++i)
                            if (event.payload[i] != key.words[i]) return false;
                        return true;
                    };
                    const bool right = matches("RightToeBase");
                    const bool left = matches("LeftToeBase");
                    const bool mirrored =
                        require(host.playback_context.is_mirrored, "MongoPushFootToFar requires actual mirrored stance");
                    if ((!mirrored && right) || (mirrored && left)) {
                        if (!host.physical || !host.physical->foot_frame)
                            throw std::runtime_error("MongoPushFootToFar requires actual foot frame");
                        return host.physical->foot_frame->out_distance(right)[0] < -0.5f;
                    }
                    return false;
                }
                return false;
            } else {
                static_assert(sizeof(T) == 0, "unhandled MotionCondition alternative");
            }
        },
        condition);
}

const char* condition_name(const MotionCondition& condition) {
    static constexpr const char* names[] = {
        "Grind",          "HasTweak",       "CurrentGrabType",    "ManualOutTimerIsActive", "Gesture",
        "DisableDismount", "Landing",       "Wipeout",            "PushOff",                "Shared",
        "Intent",         "AnimationAttribute", "ExpireInTime",   "WillExpire",             "InTimeWindow",
        "InStateForTime", "InParentStateForTime", "ProSkater",    "BreakOutOfPush",         "ShouldLeaveSlide",
        "RidingGoofy",    "RidingSwitch",   "MongoPushFootTooFar", "LastState",             "Gameplay",
        "Riding",         "TimeToLand",     "ObTimeToLand",       "ObTrajTime",             "LocoState",
        "GroundSlopeType", "IsBipedGroundThin", "IsHoldingSkateboard", "IsStandingOnMovingObject",
        "DebugAnimationsMode", "StockGameplay", "AngleAdjustByAnimationEndLessThan", "IsArmChannelPlaying"};
    static_assert(std::size(names) == std::variant_size_v<MotionCondition>);
    return names[condition.index()];
}

} // namespace skate3::anim::motion
