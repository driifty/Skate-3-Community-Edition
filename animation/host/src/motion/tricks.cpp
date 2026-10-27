// Trick family (motion_tricks.rs). Registration strings, not community symbol
// guesses, identify SetTrickAttr 82BC7848 and ScoringTrick 82BCC030.
#include "skate3/anim/motion/tricks.hpp"
#include "skate3/anim/motion_host.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <vector>

namespace skate3::anim::motion::tricks {

std::optional<Operation> parse(const graph::Attributes& a) {
    const auto name = operation_name(a);
    if (!name) return std::nullopt;
    using Kind = Operation::Kind;
    Operation op;
    if (*name == "FootPlantAbsorb") {
        op.kind = Kind::FootPlantAbsorb;
    } else if (*name == "SetHandPlantAnticLength") {
        op.kind = Kind::HandplantAntic;
    } else if (*name == "ScoringHandPlants") {
        op.kind = Kind::HandplantScore;
        op.base = text_attribute(a, "handplantname", "");
        op.directions = {optional_text(a, "up"), optional_text(a, "left"), optional_text(a, "down"), optional_text(a, "right")};
        op.intents = {text_attribute(a, "intentX", ""), text_attribute(a, "intentY", "")};
    } else if (*name == "SetTrickHeight") {
        op.kind = Kind::Height;
        op.from = name_attribute(a, "from", "");
        op.rename = name_attribute(a, "rename", "");
        op.value = optional_float(a, "setToValue");
        op.manual = a.get("trickFromManual") != nullptr;
        op.grind = a.get("trickFromGrind") != nullptr;
    } else if (*name == "SetTrickAttr") {
        op.kind = Kind::Attribute;
        op.trick = name_attribute(a, "trick", "");
    } else if (*name == "ScoringTrick") {
        op.kind = Kind::Scoring;
        op.trick = name_attribute(a, "trick", "");
    } else if (*name == "MonitorUnderflip") {
        op.kind = Kind::MonitorUnderflip;
    } else if (*name == "SetDark") {
        op.kind = Kind::Dark;
    } else if (*name == "UpdateIsWeightOnNose") {
        op.kind = Kind::WeightOnNose;
    } else {
        return std::nullopt;
    }
    return op;
}

void execute(MotionHost& host, const Operation& operation, std::int32_t& updates, Phase phase) {
    using Kind = Operation::Kind;
    switch (operation.kind) {
    case Kind::HandplantAntic: {
        if (phase != begin_phase) return;
        // VT 82321360 Begin = 82BBE5D0; shared clip lengths from 82B959E8.
        const auto duration = [&](std::string_view name) {
            const ClipMetadata& clip = host.metadata->clip(name);
            return (std::bit_cast<float>(clip.frames_bits) - 1.0f) /
                   (std::bit_cast<float>(clip.base_speed_bits) * std::bit_cast<float>(clip.fps_bits));
        };
        const float normal = duration("INVERT_HANDPLANT_FS_0_ANTIC");
        const float late = duration("INVERT_HANDPLANT_FS_0_ANTIC_LATE");
        const auto& p = require(host.gameplay_conditions, "Handplant antic requires physical output");
        // f32::clamp(0.0, 1.0): NaN passes through.
        float value = (normal - (p.handplant_thresholds[2] - p.handplant_time) - late) / (normal - late);
        if (value < 0.0f) value = 0.0f;
        if (value > 1.0f) value = 1.0f;
        set_parameter(host.animation, encode_name("antic_length"), value);
        return;
    }
    case Kind::HandplantScore: {
        if (phase != update_phase) return;
        // 82BBF758 uses the same angular windows as ScoringGrabs 82BBEF60.
        const std::array<float, 2> xy{host.animation.filtered_intent(operation.intents[0]).value_or(0.0f),
                                      host.animation.filtered_intent(operation.intents[1]).value_or(0.0f)};
        std::array<std::optional<std::string_view>, 4> directions;
        for (std::size_t i = 0; i < directions.size(); ++i)
            if (operation.directions[i]) directions[i] = *operation.directions[i];
        const auto name = stock::select_grab_score(operation.base, directions, xy[0], xy[1]);
        host.score_packet.handplant = std::pair{encode_name(name), xy};
        return;
    }
    case Kind::FootPlantAbsorb: {
        if (phase != update_phase) return;
        // 82BBE4E0 reads the manager's curve duration, Air 212.
        const float value = require(host.gameplay_conditions, "FootPlantAbsorb requires physical output").footplant_duration;
        set_parameter(host.animation, encode_name("absorblength"), value);
        return;
    }
    case Kind::Height: {
        if (phase != begin_phase) return;
        // 82BAEE90: graph intents override animation only on the authored paths.
        const float gesture = host.animation.motion_intents.get("GestureSpeed").value_or(0.0f);
        float height;
        if (operation.value) {
            height = *operation.value;
        } else if (const auto trick_height = host.animation.motion_intents.get("TrickHeight")) {
            height = *trick_height;
        } else {
            height = 0.0f;
            if (const auto attribute = host.animation.last_attribute(operation.from))
                if (attribute->payload[0]) height = std::bit_cast<float>(*attribute->payload[0]);
            if (host.trick_height_settings.first)
                height = host.trick_height_settings.second ? std::fmin(height, std::fmax(gesture, 0.0f)) : gesture;
        }
        // Independent packet output carries gesture speed, not selected height.
        host.animation.emit_packet(encode_name("JumpHeightOverride"),
                                   gesture * (operation.manual ? 0.27f : operation.grind ? 1.0f : 0.2f));
        host.animation.set_attribute({operation.rename, height, true, -1});
        return;
    }
    case Kind::Attribute: {
        const AttributeName name = encode_name("Trick");
        if (phase == begin_phase) {
            host.animation.set_construction_value(name, operation.trick);
        } else if (phase == end_phase && host.animation.last_attribute(encode_name("defaultcyc"))) {
            std::erase_if(host.animation.construction_values, [&](const auto& entry) { return entry.first == name; });
        }
        return;
    }
    case Kind::Scoring:
        if (phase != update_phase) return;
        // ISkaterMotionGraph 236 -> 8258FA20 stores both equal names and bit 24.
        host.score_packet.trick_names.first = operation.trick;
        host.score_packet.trick_names.second = operation.trick;
        host.score_packet.flags |= 0x01000000u;
        return;
    case Kind::MonitorUnderflip:
        if (phase == begin_phase) {
            updates = 0;
        } else if (phase == end_phase) {
            host.trick_requests = Requests{};
        } else {
            updates = static_cast<std::int32_t>(static_cast<std::uint32_t>(updates) + 1u); // wrapping_add(1)
            if (updates > 1) {
                static constexpr std::array<std::string_view, 10> underflips{
                    "U_L_F_Kickflip", "U_L_F_Heelflip", "U_L_B_Kickflip", "U_L_B_Heelflip", "U_Nollie",
                    "U_Fingerflip",   "U_Kickflip",     "U_Heelflip",     "U_N_Kickflip",   "U_N_Heelflip"};
                const auto& intents = host.animation.motion_intents;
                if (std::any_of(underflips.begin(), underflips.end(), [&](std::string_view n) { return intents.contains(n); }))
                    host.trick_requests.underflip = true;
                else if (intents.contains("DarkCatch"))
                    host.trick_requests.dark_catch = true;
            }
        }
        return;
    case Kind::Dark:
        host.riding.dark = phase != end_phase;
        if (phase == update_phase) host.animation.emit_packet(encode_name("IsDark"), 1.0f);
        return;
    case Kind::WeightOnNose: {
        if (phase == update_phase) return;
        // 82BB2670/26D0 -> ISkaterAnim 20 -> 82B97110, bit 28.
        auto& flags = require(host.animation.skater_animation_flags, "UpdateIsWeightOnNose requires live ISkaterAnim");
        flags = (flags & ~0x10000000u) | (phase == begin_phase ? 0x10000000u : 0u);
        return;
    }
    }
    throw std::logic_error("invalid trick operation");
}

} // namespace skate3::anim::motion::tricks
