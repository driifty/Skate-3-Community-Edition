// Grind family (motion_grind.rs, motion_grind/{animation,animation_owner,settings,conditions}.rs).
#include "skate3/anim/motion/grind.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <bit>

namespace skate3::anim::motion::grind {

std::optional<Operation> parse(const graph::Attributes& a) {
    const auto name = operation_name(a);
    if (!name) return std::nullopt;
    const auto required = [&](std::string_view field) -> std::string_view {
        const auto text = a.text(field);
        if (!text) throw std::runtime_error("GrindControlFade requires " + std::string(field));
        return *text;
    };
    if (*name == "CreateGrindAttributes") return CreateAttributes{};
    if (*name == "ControlGrindCrouch") return Crouch{name_attribute(a, "driveDistToCom", "disttocog")};
    if (*name == "GrindControlFade") {
        Fade fade;
        fade.height = encode_name(required("distBoardToCogAnimAttribute"));
        fade.twist = encode_name(required("twistAnimAttribute"));
        fade.intent = std::string(required("twistMGIntent"));
        return fade;
    }
    return std::nullopt;
}

namespace {
// motion_grind/animation.rs set.
void set(Animation& animation, const AttributeName& name, float value, bool normalized) {
    animation.set_attribute(SettableAttribute{name, value, normalized, -1});
}
const Settings& require_settings(const std::optional<Settings>& settings) {
    return require(settings, "Grind graph requires anim_motion grind_twist/grind_height settings");
}
} // namespace

std::array<float, 2> endpoints(Animation& animation, const AttributeName& name) {
    std::array<float, 2> bounds{0.0f, 0.0f};
    for (std::size_t i = 0; i < bounds.size(); ++i) {
        set(animation, name, static_cast<float>(i), true);
        animation.apply_parameters();
        AnimationAttribute attribute = MotionGraphAttribute{name, 0.0f}.to_animation();
        // Native ignores the success boolean. Preserve a child's partial write;
        // do not reset to zero on false, nor conflate data errors with a miss.
        static_cast<void>(animation.query_current_attribute(name, 15, attribute));
        if (!attribute.payload[0]) throw std::runtime_error("Grind twist query returned an uninitialized scalar");
        bounds[i] = std::bit_cast<float>(*attribute.payload[0]);
    }
    return bounds;
}

void execute(State& state, const Operation& operation, Phase phase, float dt, const std::optional<Settings>& settings,
             const Physical& physical, Animation& animation) {
    namespace control = core::grind_control;
    if (std::holds_alternative<CreateAttributes>(operation)) {
        if (phase == update_phase && physical.grinding) {
            // Actor1800 slot16 -> 8258F6E0 AddMgAttribute, NOT InsertIntent.
            animation.emit_packet(physical.grind_name, 1.0f);
            const bool backwards = control::facing::backwards(physical.ground_axis, physical.board_axis,
                                                              physical.ground_flag_273, physical.animation_mirrored);
            animation.emit_packet(encode_name(backwards ? "GrindFacingBackwards" : "GrindFacingForwards"), 1.0f);
        }
        return;
    }
    if (const auto* crouch = std::get_if<Crouch>(&operation)) {
        if (phase == begin_phase) {
            state.height = physical.height;
        } else if (phase == update_phase) {
            const float previous = require(state.height, "ControlGrindCrouch Update before Begin");
            const auto& [minimum, maximum, rate] = require_settings(settings).height;
            const float next = control::crouch(previous, animation.intent("Crouch").value_or(0.0f), physical.crouch, minimum,
                                               maximum, rate, dt);
            state.height = next;
            set(animation, crouch->height, next, false);
        }
        return;
    }
    const auto& fade = std::get<Fade>(operation);
    if (phase == begin_phase) {
        set(animation, fade.height, physical.height, false);
        const auto bounds = endpoints(animation, fade.twist);
        FadeState started{};
        const float value = started.begin(bounds[0], bounds[1], control::mirrored_twist(physical.twist, physical.animation_mirrored));
        set(animation, fade.twist, value, false);
        state.fade = started;
    } else if (phase == update_phase) {
        auto& running = require(state.fade, "GrindControlFade Update before Begin");
        const auto& fade_settings = require_settings(settings).fade;
        if (const auto value = running.update(dt, animation.intent(fade.intent).value_or(0.0f), fade_settings))
            set(animation, fade.twist, *value, false);
    }
}

void execute(State& state, const Operation& operation, Phase phase, float dt, const std::optional<Settings>& settings,
             const Physical& physical, MotionAnimation& animation) {
    OwnerAnimation owner(animation);
    execute(state, operation, phase, dt, settings, physical, owner);
}

Settings load_grind_settings(const StockCollections& d) {
    const auto f = [&](std::string_view name) { return d.real("anim_motion", "grind_twist", name); };
    Settings settings;
    settings.fade.response = f("twist_smoothing");
    settings.fade.input_scale = f("twist_sensitivity");
    settings.fade.acceleration = f("twist_max_delta_delta");
    settings.fade.maximum_step = f("twist_max_delta");
    settings.height = {d.real("anim_motion", "grind_height", "min_grind_disttocog"),
                       d.real("anim_motion", "grind_height", "max_grind_disttocog"),
                       d.real("anim_motion", "grind_height", "grind_disttocog_speed")};
    return settings;
}

namespace conditions {
std::optional<Condition> parse(const graph::Attributes& a) {
    const auto name = operation_name(a);
    if (!name) return std::nullopt;
    Condition c;
    if (*name == "IsGrindBluntingBackslash") {
        c.kind = Condition::Kind::BluntingBackslash;
    } else if (*name == "IsGrindApproach") {
        c.kind = Condition::Kind::Approach;
        c.forwards = encode_name(a.text("Facing").value_or("F")) == encode_name("F");
    } else if (*name == "GrindTrickOutTypeAllowed") {
        c.kind = Condition::Kind::TrickOutType;
        const auto type = a.text("type");
        if (type == "normal") c.value = 0;
        else if (type == "left") c.value = 1;
        else if (type == "right") c.value = 2;
        else
            throw std::runtime_error("Invalid GrindTrickOutTypeAllowed type: " +
                                     (type ? "Some(\"" + std::string(*type) + "\")" : std::string("None")));
    } else if (*name == "IsLandingIntoGrind") {
        c.kind = Condition::Kind::LandingIntoGrind;
    } else if (*name == "IsDroppingIn") {
        c.kind = Condition::Kind::DroppingIn;
    } else if (*name == "IsDropInWithoutTransition") { // factory 82F86C78 -> 82BC2DF8 (plain Condition), Activation 82BA4268
        c.kind = Condition::Kind::DropInWithoutTransition;
    } else {
        return std::nullopt;
    }
    return c;
}

bool evaluate(const Condition& condition, const Physical& p) {
    switch (condition.kind) {
    case Condition::Kind::BluntingBackslash: return p.blunting_136 == 4; // 82BBDC08
    case Condition::Kind::Approach: // 82BBDC80
        // 82BBDD30..DD54: Facing "F" (ctor byte 28, 82BCB700..710) matches chromosome word 268 == 0, any other Facing
        // == 1. Word 268 is CalcApproach 82DEE7E0's dot(right, across) > 0 (82DEE900..90C), copied unchanged by 82DEF518.
        return p.filtered_grinding_80 && p.approach_268 == (condition.forwards ? 0u : 1u);
    case Condition::Kind::TrickOutType: return p.trick_out_240 == condition.value; // 82BBDA10
    case Condition::Kind::LandingIntoGrind: return p.air_grind_443 && p.air_time_184 < 0.2f; // 82BBDD70
    case Condition::Kind::DroppingIn: return p.dropping_in_324; // 82BA41F0
    case Condition::Kind::DropInWithoutTransition: return p.tipslide_325; // 82BA4268: Grinds byte 325
    }
    throw std::logic_error("invalid grind condition");
}
} // namespace conditions

} // namespace skate3::anim::motion::grind
