// Hand family (motion_hand_services.rs, motion_shove.rs).
#include "skate3/anim/motion/hand.hpp"
#include "skate3/anim/input/native_math.hpp"
#include "skate3/anim/motion_host.hpp"
#include <bit>
#include <cmath>

namespace skate3::anim::motion::hand {

std::optional<Operation> parse(const graph::Attributes& a) {
    const auto name = operation_name(a);
    if (!name) return std::nullopt;
    if (*name == "HandBusy") {
        // Factory compares against "bs" with strcmp 82AE89B0. Every unequal
        // spelling selects index 1; no validation or stance swap.
        return Operation{Operation::Kind::HandBusy, a.text("hand").value_or("bs") == "bs" ? Hand::Backside : Hand::Frontside};
    }
    if (*name == "MaintainShove") return Operation{Operation::Kind::MaintainShove, Hand::Backside};
    return std::nullopt;
}

void HandServices::execute(const Operation& operation, Phase phase, MotionAnimation& animation) {
    if (apply(operation, phase) && animation.channels.has("SkitchAntic")) {
        // End 82BBD6E8 first clears the retention flag, then requests the
        // premature channel end (virtual 44), preserving its fade timing.
        animation.channels.end("SkitchAntic");
    }
}

bool HandServices::apply(const Operation& operation, Phase phase) {
    if (operation.kind == Operation::Kind::HandBusy) {
        auto& count = busy_hands[operation.hand == Hand::Backside ? 0 : 1];
        if (phase == begin_phase) count += 1u;               // wrapping
        else if (phase != update_phase) count -= 1u;         // wrapping; Update vtable 8231F97C+52 is blr
        return false;
    }
    if (phase == update_phase) keep_shove_channels = true;   // Begin vtable 82321000+48 is blr
    else if (phase != begin_phase) {
        keep_shove_channels = false;
        return true;
    }
    return false;
}

std::optional<ShoveOperation> parse_shove(const graph::Attributes& a) {
    if (a.text("name") != "Shove") return std::nullopt;
    // The required lookups are virtual 8; virtual 4 supplies empty defaults only
    // for the two board-specific alternatives.
    ShoveOperation op;
    const auto selection = a.text("Selection");
    if (!selection) throw std::runtime_error("Shove requires Selection");
    op.selection = std::string(*selection);
    op.selection_board = text_attribute(a, "SelectionBrd", "");
    const auto antic = a.text("Antic");
    if (!antic) throw std::runtime_error("Shove requires Antic");
    op.anticipation = std::string(*antic);
    op.anticipation_board = text_attribute(a, "AnticBrd", "");
    return op;
}

namespace {
void set(MotionAnimation& animation, std::string_view name, float value) {
    animation.set_attribute(SettableAttribute{encode_name(name), value, false, -1});
}
void start_channel(MotionAnimation& animation, const std::string& channel, const std::string& tree, bool anticipation) {
    const float seconds = std::bit_cast<float>(anticipation ? 0x3e4ccccdu : 0x3dcccccdu);
    ChannelSettings settings;
    settings.priority = 0;
    settings.keep_alive = anticipation;
    settings.mirrored = false;
    settings.speed = 1.0f;
    settings.blend_in = seconds;
    settings.hold_during_blend_in = false;
    settings.blend_out = seconds;
    settings.hold_during_blend_out = false;
    // ==== skate3-phys ==== (Skate 2 port's Skate 3 motion_shove.rs, INFERRED there from 82BBCDF0's stack): the shove
    // clip's "Shoving" attribute (Processed2484 bit 19, the strike window ProcessOutput 82DB7E38 requires) reaches
    // physics only through the channel's attributes, so the shove uses them; the anticipation does not.
    settings.use_attributes = !anticipation;
    // Vtable16 is TransitionTo 82D1D090. Stack booleans at 87/95/103 are 1:
    // allow resurrection, create missing and use channel weights.
    TransitionSettings transition;
    transition.kind = 2;
    transition.seconds = std::bit_cast<float>(0x3dcccccdu);
    transition.under = 0;
    transition.matching = 0;
    transition.use_channels_from_weights = true;
    static_cast<void>(animation.transition_channel(channel, tree, settings, transition, true, true));
}
} // namespace

float shove_direction_angle(const std::array<float, 4>& direction, bool mirrored) {
    const float x = direction[0];
    const float z = mirrored ? -direction[2] : direction[2];
    float reciprocal = 1.0f / z;
    reciprocal = std::fma(reciprocal, std::fma(-reciprocal, z, 1.0f), reciprocal);
    const float basic = input::native_atan(std::fma(x, reciprocal, 0.0f));
    const std::uint32_t sign = std::bit_cast<std::uint32_t>(x) & 0x80000000u;
    float angle = z < 0.0f ? basic + std::bit_cast<float>(0x40490fdbu | sign) : basic;
    angle = z == 0.0f ? std::bit_cast<float>(0x3fc90fdbu | sign) : angle;
    const float degrees = angle * std::bit_cast<float>(0x42652ee1u);
    return degrees < 0.0f ? degrees + std::bit_cast<float>(0x43b40000u) : degrees;
}

void ShoveState::begin() {
    angle = 0.0f;
    board_anticipation = false;
}

void ShoveState::update(const ShoveOperation& operation, MotionAnimation& animation, const ShovePhysical& physical,
                        const std::array<std::uint32_t, 2>& busy_hands, bool mirrored) {
    const bool retrieving = animation.channels.has("RetrieveBoard");
    const bool board_variant = physical.in_biped_category && physical.board_on_ground;
    if (animation.motion_intent("GrabWorld").has_value() && !retrieving && busy_hands[0] == 0u && busy_hands[1] == 0u) {
        if (!animation.channels.has("SkitchAntic") && !animation.channels.has("Shove")) {
            board_anticipation = board_variant;
            start_channel(animation, "SkitchAntic", board_variant ? operation.anticipation_board : operation.anticipation, true);
        }
    } else if (animation.channels.has("SkitchAntic")) {
        animation.channels.end("SkitchAntic");
    }

    bool shove = animation.channels.has("Shove");
    if (!physical.interaction_trigger || retrieving) {
        if (shove) {
            if (retrieving) animation.channels.end("Shove");
            else set(animation, "ShoveDirection", angle);
        }
        return;
    }
    angle = shove_direction_angle(physical.direction, mirrored);
    if (animation.channels.has("SkitchAntic")) animation.channels.end("SkitchAntic");
    if (!shove) {
        start_channel(animation, "Shove", board_variant ? operation.selection_board : operation.selection, false);
        // Original marks this true after the call, rather than querying the
        // channel manager a second time during the same update.
        shove = true;
    }
    if (shove) {
        set(animation, "GstrDistToCog", physical.animation_height);
        set(animation, "ShoveDirection", angle);
    }
}

void ShoveState::end(MotionAnimation& animation, bool keep_channels) {
    // Native reset clears the retention bit.
    if (!keep_channels) {
        for (const char* name : {"SkitchAntic", "Shove"})
            if (animation.channels.has(name)) animation.channels.end(name);
    }
}

void execute_shove(MotionHost& host, const ShoveOperation& operation, ShoveState& state, Phase phase) {
    if (phase == begin_phase) {
        state.begin();
    } else if (phase == update_phase) {
        const ShovePhysical physical = require(host.shove_physical, "Shove requires actual interaction output");
        const bool mirrored = require(host.playback_context.is_mirrored, "Shove requires animation stance");
        state.update(operation, host.animation, physical, host.hand_services.busy_hands, mirrored);
    } else {
        state.end(host.animation, host.hand_services.keep_shove_channels);
    }
}

} // namespace skate3::anim::motion::hand
