// MotionFactory and the hook parser (motion_nodes.rs, motion_hooks.rs).
#include "skate3/anim/motion/operations.hpp"
#include "skate3/anim/motion_play.hpp"
#include <bit>

namespace skate3::anim::motion {

namespace hooks {
std::optional<MotionHook> parse(const graph::Attributes& a) {
    const auto name = operation_name(a);
    if (!name) return std::nullopt;
    if (*name == "GrabSlide") return MotionHook{GrabSlide{a.boolean_byte("right", 1) != 0}};
    if (*name == "OverideNextAnimTransitionHook") return MotionHook{Override{transition_from(a)}};
    if (*name == "MongoPushToAntic") return MotionHook{MongoPushToAntic{text_attribute(a, "anim", "")}};
    return std::nullopt;
}
} // namespace hooks

const char* operation_name(const MotionOperation& operation) {
    static constexpr const char* names[] = {
        "Grind",          "Trick",          "SetDeckPitchAndYaw", "Play",          "PrintText2D",
        "ToggleBoard",    "Runout",         "AttachIntent",       "Push",          "SetTurning",
        "ApplyingBodyTilt", "SettingBodyTilt", "Crouching",       "Pumping",       "BipedCadence",
        "MatchCadence",   "OffboardBodyTweakBlend", "DisallowPumping", "FakieHeadChannel", "Native",
        "Slide",          "KickTurn",       "BodySpin",           "AirLeg",        "ClearTrickAttr",
        "ScoringTrick",   "SetBumpCoefficients", "Landing",       "Wipeout",       "TwistLean",
        "HandService",    "IntentFilter",   "CharacterGesture",   "EndGesture",    "Shove",
        "ResetAnimation", "UpdateRidingFakie", "StockGameplay",   "SetSpeed",      "Hook",
        "Riding",         "Condition",      "Unsupported"};
    static_assert(std::size(names) == std::variant_size_v<MotionOperation>);
    return names[operation.index()];
}

std::string describe(const MotionOperation& operation) {
    if (const auto* unsupported = std::get_if<op::Unsupported>(&operation))
        return std::string(graph::operation_kind_debug_name(unsupported->kind)) + " `" + unsupported->name + "`";
    std::string text = operation_name(operation);
    if (const auto* play = std::get_if<PlayAnimation>(&operation)) text += "(" + play->animation + ")";
    if (const auto* stock = std::get_if<stock::Operation>(&operation)) text += std::string("(") + stock::kind_name(stock->kind) + ")";
    if (const auto* condition = std::get_if<op::Condition>(&operation))
        text += std::string("(") + condition_name(condition->condition) + ")";
    return text;
}

std::optional<MotionOperation> MotionFactory::create(graph::OperationKind kind, graph::Node, const graph::Attributes& a) {
    const auto raw_name = a.text("name");
    if (!raw_name) throw std::runtime_error("MotionGraph operation has no name");
    const std::string_view name = trim_name(*raw_name);
    std::optional<MotionOperation> operation;
    if (kind == graph::OperationKind::Condition) {
        if (auto condition = parse_condition(a)) operation = op::Condition{std::move(*condition)};
    } else if (kind == graph::OperationKind::Behavior) {
        // Family parsers match the untrimmed authored name, in this order.
        if (auto grind = grind::parse(a)) operation = op::Grind{std::move(*grind)};
        else if (auto landing = landing::parse(a)) operation = *landing;
        else if (auto hand = hand::parse(a)) operation = *hand;
        else if (auto push = push::parse(a)) operation = std::move(*push);
        else if (auto riding = riding::parse(a)) operation = *riding;
        else if (auto native = native::parse(a)) operation = *native;
        else if (auto slide = sliding::parse(a)) operation = *slide;
        else if (auto kickturn = riding::kickturn::parse(a)) operation = *kickturn;
        else if (auto shove = hand::parse_shove(a)) operation = std::move(*shove);
        else if (name == "SetDeckPitchAndYaw")
            operation = op::SetDeckPitchAndYaw{name_attribute(a, "skateyaw", "skateyaw"), name_attribute(a, "skatepitch", "skatepitch")};
        else if (name == "ResetSkaterAnimation" || name == "ResetToGivenStance") {
            const auto reset = offboard::parse_reset(a);
            if (!reset) throw std::runtime_error("Invalid reset operation");
            operation = op::ResetAnimation{*reset};
        } else if (name == "MatchTwistAndLean") operation = offboard::parse_twist_lean(a);
        else if (name == "Wipeout") operation = op::Wipeout{wipeout::Operation::Wipeout};
        else if (name == "EnableWipeoutGestures") operation = op::Wipeout{wipeout::Operation::EnableGestures};
        else if (name == "FilterMotionGraphIntent") operation = filter::parse(a);
        else if (name == "ToggleBoard") operation = op::ToggleBoard{};
        else if (name == "AddRunoutAttribs") {
            if (auto runout = offboard::parse_runout(a)) operation = *runout;
        } else if (name == "PlayAnimation") operation = play_animation_from(a);
        else if (name == "PrintText2D") operation = op::PrintText2D{};
        else if (name == "ApplyingBodyTilt") operation = op::ApplyingBodyTilt{};
        else if (name == "SettingBodyTilt") operation = op::SettingBodyTilt{name_attribute(a, "tilt_x", "tilt_x")};
        else if (name == "Crouching") operation = op::Crouching{name_attribute(a, "crouchName", "")};
        else if (name == "Pumping") operation = op::Pumping{};
        else if (name == "BipedCadence") operation = op::BipedCadence{};
        else if (name == "MatchCadence") operation = op::MatchCadence{};
        else if (name == "OffboardBodyTweakBlend") operation = offboard::parse_body_tweak(a);
        else if (name == "BodySpin") operation = op::BodySpin{};
        else if (name == "ControlAirLegExtension") operation = air::parse_air_leg(a);
        else if (name == "ClearTrickAttr") operation = op::ClearTrickAttr{};
        else if (name == "SetTrickHeight" || name == "FootPlantAbsorb" || name == "SetHandPlantAnticLength" ||
                 name == "ScoringHandPlants" || name == "SetTrickAttr" || name == "MonitorUnderflip" || name == "SetDark" ||
                 name == "UpdateIsWeightOnNose") {
            if (auto trick = tricks::parse(a)) operation = std::move(*trick);
        } else if (name == "ScoringTrick") operation = native::parse_scoring_trick(a);
        else if (name == "SetBumpCoefficients") operation = op::SetBumpCoefficients{name_attribute(a, "X", "BumpX"), name_attribute(a, "Y", "BumpY")};
        else if (name == "CharacterGesture") operation = op::CharacterGesture{};
        else if (name == "EndGesture") operation = op::EndGesture{};
        else if (name == "DisallowPumping") operation = op::DisallowPumping{};
        else if (name == "FakieHeadChannel") operation = op::FakieHeadChannel{};
        else if (name == "SetSpeed") operation = op::SetSpeed{name_attribute(a, "attribute", ""), optional_float(a, "setToValue")};
        else if (name == "UpdateRidingFakie")
            operation = op::UpdateRidingFakie{riding::riding_fakie::Settings{
                float_attribute(a, "highSpeedThreshold", 1.f), float_attribute(a, "lowSpeedThreshold", 0.5f),
                float_attribute_bits(a, "timeSlowlyRollingBackwardsThreshold", 0x3e4ccccdu),
                float_attribute(a, "timeFromTeleportThreshold", 3.f)}};
        else if (stock::recognizes(name)) operation = stock::parse(a);
        // Factory 82BC6D40 defaults both identifiers to the string "0".
        else if (name == "AttachIntent")
            operation = op::AttachIntent{text_attribute(a, "intent", "0"), name_attribute(a, "attr", "0"), a.boolean_byte("set", 0) != 0};
        // Ctor 82BB36D8; layout 88 is holding and 108 is speed, but Update emits
        // speed before holding.
        else if (name == "SetTurning")
            operation = op::SetTurning{{name_attribute(a, "angleName", "angle"), name_attribute(a, "dirName", "dir"),
                                        name_attribute(a, "quicknessName", "quickness"), name_attribute(a, "speedName", "speedtuck"),
                                        name_attribute(a, "holdingName", "holding")}};
    } else if (kind == graph::OperationKind::Hook) {
        if (auto hook = hooks::parse(a)) operation = op::Hook{std::move(*hook)};
    }
    if (!operation) operation = op::Unsupported{kind, std::string(name)};
    return operation;
}

void MotionFactory::add_parameter(MotionOperation& instance, const graph::Attributes& a) {
    // 82BB56B8: every unrecognized `from` string takes filteredIntent.
    if (auto* play = std::get_if<PlayAnimation>(&instance)) play->parameters.push_back(play_parameter_from(a));
    // Other implemented nodes inherit the verified no-op AddParam.
}

} // namespace skate3::anim::motion
