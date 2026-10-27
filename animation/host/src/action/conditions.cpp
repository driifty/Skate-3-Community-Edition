// ActionGraph condition leaves (skate-core graph/conditions.rs, skate-game
// graph_host/{condition_nodes,action_conditions,motion_gameplay_conditions}.rs,
// motion_offboard/dismount.rs). Provenance in the header.
#include "skate3/anim/action/conditions.hpp"
#include "skate3/anim/input/native_math.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>

namespace skate3::anim::action {

namespace {
constexpr float bits(std::uint32_t word) { return std::bit_cast<float>(word); }

// Rust attributes.text(name).unwrap_or(fallback)
std::string_view text_or(const graph::Attributes& attributes, std::string_view name, std::string_view fallback) {
    return attributes.text(name).value_or(fallback);
}

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

template <class... F> struct overloaded : F... { using F::operator()...; };
template <class... F> overloaded(F...) -> overloaded<F...>;
} // namespace

std::int32_t saturating_i32(float value) {
    if (std::isnan(value)) return 0;
    if (value >= 2147483648.0f) return std::numeric_limits<std::int32_t>::max();
    if (value <= -2147483648.0f) return std::numeric_limits<std::int32_t>::min();
    return static_cast<std::int32_t>(value); // truncation toward zero, as `as`
}

std::string debug_string(std::string_view text) {
    // Rust str Debug: escape_debug of each char (\t \r \n \\ \" \' is not
    // escaped inside strings, \0, other controls as \u{..}).
    std::string out = "\"";
    for (const char c : text) {
        const auto u = static_cast<unsigned char>(c);
        switch (c) {
        case '\t': out += "\\t"; break;
        case '\r': out += "\\r"; break;
        case '\n': out += "\\n"; break;
        case '\\': out += "\\\\"; break;
        case '"': out += "\\\""; break;
        case '\0': out += "\\0"; break;
        default:
            if (u < 0x20 || u == 0x7F) {
                char buffer[16];
                std::snprintf(buffer, sizeof buffer, "\\u{%x}", static_cast<unsigned>(u));
                out += buffer;
            } else {
                out += c;
            }
        }
    }
    return out + "\"";
}

// ---------------------------------------------------------------- core leaves
std::optional<CoreCondition> parse_core_condition(const graph::Attributes& a) {
    const std::string_view name = text_or(a, "name", "");
    if (name == "HasAGIntent")
        return leaf::HasIntent{std::string(text_or(a, "intent", "")), graph::parse_numeric_condition(a)};
    if (name == "TimeSinceLastInput") return leaf::TimeSinceLastInput{graph::parse_numeric_condition(a)};
    if (name == "PhysicsSpeedCompare")
        return leaf::Speed{a.boolean_byte("alongSkateZ", 0) != 0, graph::parse_numeric_condition(a)};
    if (name == "PhysicsSpeedAndSlopeCompare") return leaf::SpeedAndSlope{graph::parse_numeric_condition(a)};
    if (name == "PhysFilteredState") {
        const std::string_view state = text_or(a, "state", "");
        static constexpr std::string_view states[] = {"invalid", "ground",  "air",     "grind",
                                                      "wipeout", "teleport", "offboard", "offboardair"};
        for (std::uint32_t i = 0; i < std::size(states); ++i)
            if (state == states[i]) return leaf::FilteredState{i};
        fail("PhysFilteredState has undefined state `" + std::string(state) + "`");
    }
    if (name == "IsGrinding") {
        leaf::Grinding grinding;
        if (const auto grind = a.text("grindName")) grinding.name = std::string(*grind);
        return grinding;
    }
    if (name == "IsMirrored") return leaf::Mirrored{};
    if (name == "IsRidingFakie") return leaf::RidingFakie{};
    if (name == "DisablePushBrake") return leaf::DisablePushBrake{};
    if (name == "CurrentState") return leaf::CurrentState{std::string(text_or(a, "state", "")), std::nullopt};
    return std::nullopt;
}

float native_asin(float value) {
    // trigonometry.rs asin, term for term (std::fma where the reference uses
    // mul_add, i.e. the listing's fused vmaddfp / vnmsubfp).
    const float a = std::fabs(value);
    const float cube = (value * value) * a;
    float p0 = std::fma(bits(0x400B1889), a, bits(0xC0D1360E));
    float p1 = std::fma(bits(0x3E663246), a, bits(0xBF983F2F));
    float p2 = std::fma(bits(0xBED65553), a, bits(0x408980BD));
    float p3 = std::fma(bits(0xBD6DD42D), a, bits(0x3F1DD7B6));
    p0 = std::fma(p0, a, bits(0x40AF6AD8));
    p1 = std::fma(p1, a, bits(0x3FB58485));
    p2 = std::fma(p2, a, bits(0xC08F6AD9));
    p3 = std::fma(p3, a, bits(0xBFAF4418));
    const float left = std::fma(p1, cube, p0);
    const float right = std::fma(p3, cube, p2);
    const float radicand = bits(0x3F800001) - a;
    float r = input::reciprocal_square_root_estimate(radicand);
    const float correction = std::fma(-(radicand * 0.5f), r * r, 0.5f);
    r = std::fma(r, correction, r);
    const float residual = std::fma(-a, value, value) * right;
    return std::fma(residual, r, value * left);
}

bool push_brake_disabled(const motion::PushBrakeInputs& inputs) {
    const float degrees = native_asin(inputs.ground_axis_y) * bits(0x42652EE1);
    return 90.0f - degrees > inputs.maximum_ground_angle_degrees || inputs.skeleton_disables_push_brake;
}

bool dismount_disabled(const std::optional<motion::PushBrakeInputs>& inputs) {
    if (!inputs) fail("DisableDismount requires actual Ground80 and Skeleton598");
    return bits(0x3F23D70A) > inputs->ground_axis_y || inputs->skeleton_disables_push_brake;
}

bool evaluate(const CoreCondition& condition, const motion::ConditionInputs& input,
              const input::IntentMap& action_intents, std::optional<std::size_t> current,
              std::span<const std::optional<std::size_t>> parents) {
    return std::visit(
        overloaded{
            [&](const leaf::HasIntent& c) {
                const auto value = action_intents.get(c.name);
                return value.has_value() && (c.numeric.comparison == graph::Comparison::None || c.numeric.matches(*value));
            },
            [&](const leaf::TimeSinceLastInput& c) {
                if (!input.time_since_last_input) fail("TimeSinceLastInput needs PhysOut miscellaneous+128");
                return c.numeric.matches(*input.time_since_last_input);
            },
            [&](const leaf::Speed& c) {
                if (!input.speeds) fail("PhysicsSpeedCompare needs skateboard output");
                return c.numeric.matches(c.along_skate_z ? input.speeds->forward_speed : input.speeds->speed);
            },
            [&](const leaf::SpeedAndSlope& c) {
                if (!input.speeds) fail("PhysicsSpeedAndSlopeCompare needs skateboard output+192");
                return c.numeric.matches(input.speeds->speed_and_slope);
            },
            [&](const leaf::FilteredState& c) {
                if (!input.physical_state) fail("PhysFilteredState needs filtered physical state");
                return input.physical_state->category == c.state;
            },
            [&](const leaf::Grinding& c) {
                if (!input.physical_state) fail("IsGrinding needs filtered physical state");
                const auto& state = *input.physical_state;
                return state.grinding &&
                       (!c.name || graph::encode_name(*c.name) == graph::encode_name(state.grind_name));
            },
            [&](const leaf::Mirrored&) {
                if (!input.mirrored) fail("IsMirrored needs the motion-graph stance owner");
                return *input.mirrored;
            },
            [&](const leaf::RidingFakie&) {
                if (!input.riding_fakie) fail("IsRidingFakie needs the motion-graph stance owner");
                return *input.riding_fakie;
            },
            [&](const leaf::DisablePushBrake&) {
                if (!input.push_brake) fail("DisablePushBrake needs ground/skeleton outputs and stock angle");
                return push_brake_disabled(*input.push_brake);
            },
            [&](const leaf::CurrentState& c) {
                // 82C13820 includes the current state itself, then its ancestors.
                if (!c.target) return false;
                for (auto cursor = current; cursor; cursor = parents[*cursor]) {
                    if (*cursor == *c.target) return true;
                    // The reference indexes its parent table (a panic when short).
                    if (*cursor >= parents.size()) fail("CurrentState: state " + std::to_string(*cursor) + " has no parent entry");
                }
                return false;
            },
        },
        condition);
}

bool animation_attribute(std::span<const AnimationAttribute> attributes, const AttributeName& name,
                         std::int32_t sequence_id, const graph::NumericCondition& numeric) {
    for (const auto& attribute : attributes) {
        if (attribute.name != name) continue;
        // First record with the name only.
        if (!(sequence_id == -1 || sequence_id == attribute.sequence_id)) return false;
        if (numeric.comparison == graph::Comparison::None) return true;
        if (!(attribute.kind == 0 || attribute.kind == 2)) return true;
        const auto word = attribute.payload[0];
        return word.has_value() && numeric.matches(std::bit_cast<float>(*word));
    }
    return false;
}

bool state_time(const graph::Frame& frame, std::optional<std::size_t> target, const graph::NumericCondition& numeric) {
    if (!target || *target >= frame.state_times.size()) return false;
    const auto time = frame.state_times[*target];
    return time.has_value() && !(*time < 0.0f) && numeric.matches(*time);
}

// ---------------------------------------------------------------- action leaves
std::optional<ExtraCondition> parse_extra_condition(const graph::Attributes& a) {
    const std::string_view name = text_or(a, "name", "");
    if (name == "HasGestureIntent") {
        try {
            return leaf::HasGestureIntent{input::parse_gesture_group(text_or(a, "group", ""))};
        } catch (const std::invalid_argument& error) {
            fail(error.what());
        }
    }
    if (name == "HasAnimAttribute") {
        leaf::HasAnimAttribute attribute;
        attribute.name = encode_name(text_or(a, "attribute", ""));
        attribute.sequence_id =
            saturating_i32(std::bit_cast<float>(a.float_bits("sequenceid", std::bit_cast<std::uint32_t>(-1.0f))));
        attribute.numeric = graph::parse_numeric_condition(a);
        return attribute;
    }
    if (name == "InParentStateForTime") return leaf::InParentStateForTime{std::nullopt, graph::parse_numeric_condition(a)};
    if (name == "IsGrabbingObject") return leaf::Physical{leaf::Physical::Kind::GrabbingObject, 0, 0};
    if (name == "IsFootPlanting") return leaf::Physical{leaf::Physical::Kind::FootPlanting, 0, 0};
    if (name == "IsHandPlanting") {
        // 82BA54A0 compares these authored strings in this order.
        const std::string_view state = text_or(a, "state", "");
        leaf::Physical physical{leaf::Physical::Kind::HandPlanting, 0, 0};
        if (state == "air") physical.state = 0;
        else if (state == "ground") physical.state = 1;
        else fail("IsHandPlanting has unauthored state " + debug_string(state));
        const std::string_view direction = text_or(a, "dir", "");
        physical.direction = direction == "FS" ? 1 : direction == "BS" ? 0 : 2;
        return physical;
    }
    if (name == "IsDroppingIn") return leaf::IsDroppingIn{};
    if (name == "IsTricking") return leaf::IsTricking{};
    if (name == "IsInLocomotion") return leaf::IsInLocomotion{};
    if (name == "DisableDismount") return leaf::DisableDismount{};
    if (name == "TimeToLand") return leaf::TimeToLand{graph::parse_numeric_condition(a)};
    return std::nullopt;
}

bool evaluate_physical(const leaf::Physical& condition, const motion::stock::GameplayConditions& p) {
    switch (condition.kind) {
    case leaf::Physical::Kind::GrabbingObject: return p.grabbing_object;
    case leaf::Physical::Kind::HandPlanting: {
        const bool active = condition.state == 0 ? p.state == 600 : (p.handplant_flags & 0x80000000u) != 0;
        if (!active) return false;
        switch (condition.direction) {
        case 2: return true;
        case 1: return (p.handplant_flags & 0x20000000u) != 0;
        case 0: return (p.handplant_flags & 0x20000000u) == 0;
        default: return false;
        }
    }
    case leaf::Physical::Kind::FootPlanting: return p.footplant_active && p.footplant_duration >= 0.0f;
    }
    return false;
}

bool evaluate(const ExtraCondition& condition, const ExtraConditionInputs& in, const graph::Frame& frame) {
    return std::visit(
        overloaded{
            [&](const leaf::HasGestureIntent& c) { return input::gesture_group_has_intent(c.group, in.action_intents); },
            [&](const leaf::HasAnimAttribute& c) {
                return animation_attribute(in.animation_attributes, c.name, c.sequence_id, c.numeric);
            },
            [&](const leaf::InParentStateForTime& c) { return state_time(frame, c.target, c.numeric); },
            [&](const leaf::Physical& c) {
                if (!in.gameplay_conditions) fail("ActionGraph requires actual physical condition outputs");
                return evaluate_physical(c, *in.gameplay_conditions);
            },
            [&](const leaf::IsDroppingIn&) {
                if (!in.dropping_in) fail("IsDroppingIn requires completed grind output");
                return *in.dropping_in;
            },
            [&](const leaf::IsTricking&) {
                if (!in.is_tricking) fail("IsTricking requires actual MotionGraph flag27");
                return *in.is_tricking;
            },
            [&](const leaf::IsInLocomotion&) { return false; },
            [&](const leaf::DisableDismount&) { return dismount_disabled(in.push_brake); },
            [&](const leaf::TimeToLand& c) {
                if (!in.gameplay_conditions) fail("ActionGraph TimeToLand requires actual physical condition outputs");
                return in.gameplay_conditions->time_to_land_valid && c.numeric.matches(in.gameplay_conditions->time_to_land);
            },
        },
        condition);
}

} // namespace skate3::anim::action
