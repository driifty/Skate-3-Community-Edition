// Landing family (motion_landing.rs, motion_landing_execute.rs).
#include "skate3/anim/motion/landing.hpp"
#include <limits>
#include <string>
#include <vector>

namespace skate3::anim::motion::landing {

std::optional<Operation> parse(const graph::Attributes& a) {
    const auto name = operation_name(a);
    if (!name) return std::nullopt;
    using Kind = Operation::Kind;
    Operation op;
    if (*name == "IsAnticipating") op.kind = Kind::IsAnticipating;
    else if (*name == "IsLanding") op.kind = Kind::IsLanding;
    else if (*name == "IsManualing") op.kind = Kind::IsManualing;
    else if (*name == "IsDoingTrick") op.kind = Kind::IsDoingTrick;
    else if (*name == "SetLandingData") op.kind = Kind::SetLandingData; // 82BC7618 fixes the attribute to disttocog
    else if (*name == "DisableTricks") {
        op.kind = Kind::DisableTricks;
        op.length = optional_float(a, "length").value_or(0.5f);
    } else if (*name == "ChooseRandomLanding") {
        op.kind = Kind::ChooseRandomLanding;
        // 82BC7788 truncates the configured float toward zero.
        op.count = saturating_i32(optional_float(a, "numlandings").value_or(1.f));
    } else {
        return std::nullopt;
    }
    return op;
}

std::optional<Condition> parse_condition(const graph::Attributes& a) {
    const auto name = operation_name(a);
    if (!name) return std::nullopt;
    Condition c;
    if (*name == "HasLandingType") {
        c.kind = Condition::Kind::HasLandingType;
        const auto type = a.text("landingType").value_or("straight");
        c.landing_type = type == "spin" ? 2u : type == "sketchy" ? 1u : 0u;
    } else if (*name == "HasTiltToLargeForPreland") {
        c.kind = Condition::Kind::HasTiltToLargeForPreland;
    } else if (*name == "AllowedToTrick") {
        c.kind = Condition::Kind::AllowedToTrick;
    } else {
        return std::nullopt;
    }
    return c;
}

bool evaluate(const Condition& condition, const std::optional<Physical>& physical, const Flags& flags,
              std::optional<bool> override_preland) {
    switch (condition.kind) {
    case Condition::Kind::HasLandingType:
        return require(physical, "HasLandingType requires Animation96").kind == condition.landing_type;
    case Condition::Kind::HasTiltToLargeForPreland:
        return require(override_preland, "HasTiltToLargeForPreland requires original prelanding output");
    case Condition::Kind::AllowedToTrick: return flags.tricks_allowed; // 82BC5860 -> 8231F460+48 -> 82BA74D8
    }
    throw std::logic_error("invalid landing condition");
}

void execute(const Operation& operation, State& state, Flags& flags, MotionAnimation& animation,
             riding::MotionRandom& random, std::optional<Physical> physical, std::optional<bool> mirrored, float dt,
             Phase phase) {
    using Kind = Operation::Kind;
    switch (operation.kind) {
    case Kind::IsAnticipating:
        // 82BACB40/82BACB90: v80 -> 8258F870, CA4 bit 30.
        if (phase != update_phase) flags.anticipating = phase == begin_phase;
        return;
    case Kind::IsLanding:
        // 82BACBE0/82BACC30: v88 -> 8258F898, CA4 bit 29.
        if (phase != update_phase) flags.landing = phase == begin_phase;
        return;
    case Kind::IsManualing:
        // 82BACC80/82BACCD0: v96 -> 8258F8C0, CA4 bit 28.
        if (phase != update_phase) flags.manualing = phase == begin_phase;
        return;
    case Kind::IsDoingTrick:
        // 82BBDFF8/82BBE048: v104 -> 8258F8E8, CA4 bit 27.
        if (phase != update_phase) flags.doing_trick = phase == begin_phase;
        return;
    case Kind::SetLandingData:
        if (phase == begin_phase) {
            // 82BB0180: sign follows ISkaterAnim v28, then MG v36.
            const Physical p = require(physical, "SetLandingData requires actual landing publication");
            const bool mirror = require(mirrored, "SetLandingData requires animation stance");
            set_parameter(animation, encode_name("Spin"), mirror ? p.spin : -p.spin);
            set_parameter(animation, encode_name("AvgVelY"), p.last_good_landing_velocity);
            state.value = p.height;
        } else if (phase == update_phase) {
            set_parameter(animation, encode_name("disttocog"), state.value); // 82BB0338
        }
        // Original End 82B61BB8 is empty.
        return;
    case Kind::DisableTricks:
        if (phase == begin_phase) {
            // 82BB8DC8.
            flags.tricks_allowed = false;
            state.value = operation.length;
            state.complete = false;
        } else if (phase == update_phase) {
            // 82BB8E58; strict comparison, no reference counting.
            if (!state.complete) {
                state.value -= dt;
                if (state.value < 0.0f) {
                    flags.tricks_allowed = true;
                    state.complete = true;
                }
            }
        } else {
            flags.tricks_allowed = true; // 82BB8F20 unconditionally.
        }
        return;
    case Kind::ChooseRandomLanding:
        if (phase == begin_phase) {
            // 82BB0398 draws from the SAME specific MotionGraph RNG v256.
            // The original traps for a nonpositive divisor; reject that asset.
            if (operation.count <= 0) throw std::runtime_error("ChooseRandomLanding requires numlandings > 0");
            const auto drawn = static_cast<std::int32_t>(random.next_u32());
            // i32::wrapping_abs, then the truncating remainder.
            const std::int32_t magnitude = drawn == std::numeric_limits<std::int32_t>::min() ? drawn : (drawn < 0 ? -drawn : drawn);
            const std::int32_t value = magnitude % operation.count;
            animation.set_construction_value(encode_name("Random"), encode_name(std::to_string(value)));
        } else if (phase == end_phase) {
            // Update 82B61BB8 is empty; End 82BB0498 erases the key.
            const AttributeName name = encode_name("Random");
            std::erase_if(animation.construction_values, [&](const auto& entry) { return entry.first == name; });
        }
        return;
    }
    throw std::logic_error("invalid landing operation");
}

} // namespace skate3::anim::motion::landing
