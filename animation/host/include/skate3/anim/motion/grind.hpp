#pragma once
// Grind family: CreateGrindAttributes / ControlGrindCrouch / GrindControlFade
// lifecycle (motion_grind.rs, motion_grind/{animation,settings}.rs,
// skate-core animation/grind_control.rs) and the grind predicates
// (motion_grind/conditions.rs). RECOVERED per reference.
#include "skate3/anim/core/grind_control.hpp"
#include "skate3/anim/motion/common.hpp"
#include <variant>

namespace skate3::anim {
class StockCollections;
}

namespace skate3::anim::motion::grind {

struct CreateAttributes {
    bool operator==(const CreateAttributes&) const = default;
};
struct Crouch {
    AttributeName height{}; // driveDistToCom, default "disttocog"
    bool operator==(const Crouch&) const = default;
};
struct Fade {
    AttributeName height{}; // distBoardToCogAnimAttribute (required)
    AttributeName twist{};  // twistAnimAttribute (required)
    std::string intent;     // twistMGIntent (required)
    bool operator==(const Fade&) const = default;
};
using Operation = std::variant<CreateAttributes, Crouch, Fade>;
// Throws "GrindControlFade requires <name>" for a missing required attribute.
std::optional<Operation> parse(const graph::Attributes& a);

// skate-core grind_control.rs FadeSettings / Fade (core/grind_control.hpp).
using FadeSettings = core::grind_control::FadeSettings;
using FadeState = core::grind_control::Fade;
// motion_grind/settings.rs (anim_motion/grind_twist + grind_height).
struct Settings {
    FadeSettings fade;
    std::array<float, 3> height{}; // min/max grind_disttocog, grind_disttocog_speed
};
// Per behavior instance, never shared between nodes.
struct State {
    std::optional<FadeState> fade;
    std::optional<float> height;
};
// Required genuine physical fields (no default observation).
struct Physical {
    bool grinding{};                    // Filtered bundle64 byte80
    AttributeName grind_name{};         // ... five-word name at +8
    std::array<float, 3> ground_axis{}; // Motion bundle4 vector80 (deck velocity)
    std::array<float, 3> board_axis{};  // Basic bundle0 vector128
    bool ground_flag_273{};             // Motion273: Processed2468 bit20
    bool animation_mirrored{};          // live animation mirror (set by the dispatcher)
    float height{};                     // Animation bundle56 float72
    float crouch{};                     // Filtered bundle64 float56
    float twist{};                      // RAW Skeleton bundle20 float504
};

// motion_grind/animation.rs Animation (Begin 82BB0A30: live set/apply/query,
// including partial output on a miss): the existing animation services plus a
// per-name query of the CURRENT root. No clone/probe tree, destination
// override, attribute enumeration or clock step. AttributeSink::set_attribute
// is folded in.
class Animation {
public:
    virtual ~Animation() = default;
    virtual void set_attribute(const SettableAttribute& attribute) = 0;
    virtual void apply_parameters() = 0;
    virtual bool query_current_attribute(const AttributeName& name, std::uint32_t mask, AnimationAttribute& output) const = 0;
    virtual void emit_packet(const AttributeName& name, float value) = 0;
    virtual std::optional<float> intent(std::string_view name) const = 0;
};

// motion_animation/animation_owner.rs: the Animation services of the real
// MotionAnimation owner (S3 virtual 48 -> 825310E0 current root at owner+13524;
// motion_intents for intent()).
class OwnerAnimation final : public Animation {
public:
    explicit OwnerAnimation(MotionAnimation& owner) : owner_(owner) {}
    void set_attribute(const SettableAttribute& attribute) override { owner_.set_attribute(attribute); }
    void apply_parameters() override { owner_.apply_parameters(); }
    // Throws "GrindControlFade requires a current animation tree" without a root.
    bool query_current_attribute(const AttributeName& name, std::uint32_t mask, AnimationAttribute& output) const override {
        return owner_.query_current_attribute(name, mask, output);
    }
    void emit_packet(const AttributeName& name, float value) override { owner_.emit_packet(name, value); }
    std::optional<float> intent(std::string_view name) const override { return owner_.motion_intents.get(name); }

private:
    MotionAnimation& owner_;
};

// motion_grind/animation.rs endpoints: normalized 0 then 1, apply, query the
// current root (mask 15) and keep whatever the tree wrote. Throws "Grind twist
// query returned an uninitialized scalar" when payload word 0 stays unset.
std::array<float, 2> endpoints(Animation& animation, const AttributeName& name);

// motion_grind.rs execute (phase 0 Begin, 1 Update, 2 End). Settings are
// required only where the reference reads them (ControlGrindCrouch and
// GrindControlFade Update); an empty entry throws there.
void execute(State& state, const Operation& operation, Phase phase, float dt, const std::optional<Settings>& settings,
             const Physical& physical, Animation& animation);
// The production call (MotionHost dispatch) through OwnerAnimation.
void execute(State& state, const Operation& operation, Phase phase, float dt, const std::optional<Settings>& settings,
             const Physical& physical, MotionAnimation& animation);

// motion_grind/settings.rs Settings::load (anim_motion/grind_twist + grind_height).
Settings load_grind_settings(const StockCollections& data);

namespace conditions {
struct Condition {
    enum class Kind : std::uint8_t { BluntingBackslash, Approach, TrickOutType, LandingIntoGrind, DroppingIn, DropInWithoutTransition };
    Kind kind{};
    bool forwards{};       // IsGrindApproach: encode(Facing, default "F") == encode("F")
    std::uint32_t value{}; // GrindTrickOutTypeAllowed: normal 0, left 1, right 2
    bool operator==(const Condition&) const = default;
};
// Throws "Invalid GrindTrickOutTypeAllowed type: ..." for an unknown type.
std::optional<Condition> parse(const graph::Attributes& a);

// Grinds bundle16 except filtered bundle64 byte80 / Air bundle8 fields.
struct Physical {
    bool filtered_grinding_80{};
    std::uint32_t blunting_136{};
    std::uint32_t approach_268{};
    std::uint32_t trick_out_240{};
    bool air_grind_443{};
    float air_time_184{};
    bool dropping_in_324{};
    bool tipslide_325{}; // IsDropInWithoutTransition 82BA4268: the same completed output's byte 325
};
// 82BBDC08 / 82BBDC80 / 82BBDA10 / 82BBDD70 / 82BA41F0 / 82BA4268 (implemented).
bool evaluate(const Condition& condition, const Physical& physical);
} // namespace conditions

} // namespace skate3::anim::motion::grind
