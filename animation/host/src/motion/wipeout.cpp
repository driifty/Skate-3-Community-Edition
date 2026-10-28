// Wipeout family (motion_wipeout.rs, motion_wipeout_execute.rs).
#include "skate3/anim/motion/wipeout.hpp"
#include "skate3/anim/motion_host.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <bit>
#include <cmath>

namespace skate3::anim::motion::wipeout {

namespace {
std::string debug_option(std::optional<std::string_view> value) {
    return value ? "Some(\"" + std::string(*value) + "\")" : std::string("None");
}
} // namespace

std::optional<Condition> parse_condition(const graph::Attributes& a) {
    const auto name = a.text("name").value_or("");
    Condition c;
    if (name == "IsDoneWipingOut") {
        c.kind = Condition::Kind::Done;
    } else if (name == "WipeoutTimeToLand") {
        c.kind = Condition::Kind::TimeToLand;
        c.numeric = graph::parse_numeric_condition(a);
    } else if (name == "WipeoutTimeSinceContact") {
        c.kind = Condition::Kind::TimeSinceContact;
        c.numeric = graph::parse_numeric_condition(a);
    } else if (name == "GestureType") {
        // 82BA82C0: exact authored names; invalid strings leave native storage undefined.
        c.kind = Condition::Kind::GestureType;
        const auto gesture = a.text("gesture");
        if (gesture == "Freefall") c.value = 0;
        else if (gesture == "CannonBall") c.value = 1;
        else if (gesture == "JudoKick") c.value = 2;
        else if (gesture == "SwanDive") c.value = 3;
        else if (gesture == "Torpedo") c.value = 4;
        else throw std::runtime_error("Invalid Wipeout gesture type " + debug_option(gesture));
    } else if (name == "IsInWater") {
        // 82BCAAF8: an unrecognized orientation has no native initialized value.
        c.kind = Condition::Kind::InWater;
        const auto orientation = a.text("orientation");
        if (orientation == "onback") c.value = 0;
        else if (orientation == "onfront") c.value = 1;
        else if (orientation == "either") c.value = 2;
        else throw std::runtime_error("Invalid water orientation " + debug_option(orientation));
    } else {
        return std::nullopt;
    }
    return c;
}

bool evaluate(const Condition& condition, const std::optional<Physical>& physical) {
    const auto& p = require(physical, "Wipeout condition requires completed physical output");
    switch (condition.kind) {
    case Condition::Kind::Done: return p.over_599;                                          // 82BC0AB8
    case Condition::Kind::TimeToLand: return condition.numeric.matches(p.collision_time_144); // 82BC0B28
    case Condition::Kind::TimeSinceContact: return condition.numeric.matches(p.no_support_time_548); // 82BC0BB0
    case Condition::Kind::GestureType: return p.profile_148 == condition.value;               // 82BA8468
    case Condition::Kind::InWater: {
        // 82BBBE90 returns before the vector read when not submerged.
        if (!p.below_surface_82) return false;
        const float y = require(p.orientation_y, "IsInWater requires skeleton output80.Y");
        return (!(y > 0.f) ? 1u : 0u) == condition.value || condition.value == 2;
    }
    }
    throw std::logic_error("invalid wipeout condition");
}

namespace {
// Original fsel comparisons, preserving unordered and signed-zero behavior.
float bounded(float value, float limit) {
    value = -limit - value >= 0.0f ? -limit : value;
    return limit - value >= 0.0f ? value : limit;
}
float positive_turn(float value) { return value >= 0.0f ? value : value + std::bit_cast<float>(0x40C90FDBu); }
void set(MotionAnimation& animation, std::string_view name, float value) {
    animation.set_attribute(SettableAttribute{encode_name(name), value, false, -1});
}
} // namespace

Settings load_wipeout_settings(const StockCollections& data) {
    // 82BC0358/051C and stock anim_wipeout schema offsets 0..28.
    const auto f = [&](std::string_view name) { return data.real("anim_wipeout", "default", name); };
    Settings settings;
    settings.threshold = f("controlled_drives_thresh");
    settings.twist_velocity = f("clamp_twist_vel");
    settings.twist_acceleration = f("clamp_twist_acc");
    settings.lean_velocity = f("clamp_lean_vel");
    settings.twist_blend = f("blend_twist");
    settings.lean_blend = f("blend_lean");
    settings.gesture_y_blend = f("blend_gesture_y");
    settings.gesture_x_blend = f("blend_gesture_x");
    return settings;
}

// Original 82BBFF88 / 82BC01C0; graph ownership is ours, filter order is stock.
void execute(MotionHost& host, BehaviorId behavior, Operation operation, Phase phase) {
    if (operation == Operation::EnableGestures) {
        // 82BC07A8 / 07F8; Update 82B61BB8 is empty.
        if (phase != update_phase) host.wipeout_controls.gestures_enabled = phase == begin_phase;
        return;
    }
    if (phase > update_phase) return; // Original End 82B61BB8.
    if (behavior >= host.instances.size()) throw std::runtime_error("Unallocated Wipeout behavior");
    auto* state = std::get_if<State>(&host.instances[behavior]);
    if (!state) throw std::runtime_error("Wipeout operation/instance mismatch");
    const Physical physical = require(host.wipeout_physical, "Wipeout requires completed physical outputs");
    if (phase == begin_phase) {
        const bool mirrored =
            (require(host.animation.skater_animation_flags, "Wipeout requires animation stance") & 0x40000000u) != 0;
        state->ticks = 0;
        state->lean = physical.hips_right_angle_496;
        const float twist = mirrored ? -physical.hips_up_angle_500 : physical.hips_up_angle_500;
        state->twist = positive_turn(twist);
        state->twist_velocity = 0.0f;
        state->released = host.wipeout_controls.seed_from_air_tweak;
        if (state->released) {
            host.wipeout_controls.seed_from_air_tweak = false;
            state->gesture = {host.action_controls.wipeout.air_body_tweak[0], host.action_controls.wipeout.air_body_tweak[1]};
        } else {
            state->gesture = {0.0f, 0.0f};
        }
        return;
    }
    if (host.action_controls.wipeout.request || static_cast<std::int32_t>(state->ticks) > 80) state->released = true;
    if (host.wipeout_controls.gestures_enabled) {
        const bool mirrored =
            (require(host.animation.skater_animation_flags, "Wipeout requires animation stance") & 0x40000000u) != 0;
        const Settings& s = require(host.settings.wipeout, "Wipeout requires anim_wipeout default settings");
        const float lean_delta =
            ((1.0f - s.lean_blend) * state->lean + physical.hips_right_angle_496 * s.lean_blend) - state->lean;
        state->lean += bounded(lean_delta, s.lean_velocity);
        set(host.animation, "Lean", state->lean);
        const float observed = positive_turn(mirrored ? -physical.hips_up_angle_500 : physical.hips_up_angle_500);
        float delta = observed - state->twist;
        const float pi = std::bit_cast<float>(0x40490FDBu);
        const float turn = std::bit_cast<float>(0x40C90FDBu);
        if (delta > pi) delta -= turn;
        else if (delta < -pi) delta += turn;
        const float blended =
            ((state->twist + delta) * s.twist_blend + (1.0f - s.twist_blend) * state->twist) - state->twist;
        float velocity = bounded(blended, s.twist_velocity);
        if (state->ticks >= 2)
            velocity = bounded(velocity - state->twist_velocity, s.twist_acceleration) + state->twist_velocity;
        float twist = state->twist + velocity;
        if (twist > turn) twist -= turn;
        state->twist_velocity = velocity;
        state->twist = positive_turn(twist);
        set(host.animation, "Twist", state->twist);
        const auto& gesture = host.action_controls.wipeout.gesture;
        const std::optional<float> x = gesture ? std::optional<float>((*gesture)[0]) : std::nullopt;
        const std::optional<float> y = gesture ? std::optional<float>((*gesture)[1]) : std::nullopt;
        const float xv = x.value_or(0.0f);
        const float yv = y.value_or(0.0f);
        if (!state->released && x && y && std::fabs(xv) < 0.1f && std::fabs(yv) < 0.1f) state->released = true;
        if (state->released) {
            state->gesture[0] = (1.0f - s.gesture_x_blend) * state->gesture[0] + xv * s.gesture_x_blend;
            state->gesture[1] = (1.0f - s.gesture_y_blend) * state->gesture[1] + yv * s.gesture_y_blend;
        }
        if (state->gesture[1] * state->gesture[1] + state->gesture[0] * state->gesture[0] > s.threshold * s.threshold)
            host.animation.emit_packet(encode_name("ControlledWipeout"), 1.0f);
        host.wipeout_controls.gesture = state->gesture; // MG v252 8258FB50.
    }
    set(host.animation, "WipeoutGestureX", state->gesture[0]);
    set(host.animation, "WipeoutGestureY", state->gesture[1]);
    state->ticks = state->ticks + 1u; // wrapping_add(1)
}

} // namespace skate3::anim::motion::wipeout
