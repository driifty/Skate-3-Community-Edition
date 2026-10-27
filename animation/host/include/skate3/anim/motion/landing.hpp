#pragma once
// Landing family: configuration and instance state (motion_landing.rs) and
// the Begin/Update/End effects (motion_landing_execute.rs). RECOVERED per reference.
#include "skate3/anim/motion/common.hpp"
#include "skate3/anim/motion/riding.hpp"

namespace skate3::anim::motion::landing {

struct Operation {
    enum class Kind : std::uint8_t {
        IsAnticipating, IsLanding, IsManualing, IsDoingTrick, SetLandingData, DisableTricks, ChooseRandomLanding,
    };
    Kind kind{};
    float length{};      // DisableTricks: "length", default 0.5
    std::int32_t count{}; // ChooseRandomLanding: "numlandings" (default 1.0) truncated toward zero (82BC7788)
    bool operator==(const Operation&) const = default;
};
std::optional<Operation> parse(const graph::Attributes& a);

struct Condition {
    enum class Kind : std::uint8_t { HasLandingType, HasTiltToLargeForPreland, AllowedToTrick };
    Kind kind{};
    std::uint32_t landing_type{}; // landingType: spin 2, sketchy 1, otherwise (default straight) 0
    bool operator==(const Condition&) const = default;
};
std::optional<Condition> parse_condition(const graph::Attributes& a);

// Original MotionGraph CA4 flags; 825953B0 clears bits 30..27 and sets bit 25.
struct Flags {
    bool anticipating{};
    bool landing{};
    bool manualing{};
    bool doing_trick{};
    bool tricks_allowed{true};
};

// Completed physical conditioner publication.
struct Physical {
    float height{};
    float spin{};
    std::uint32_t kind{};
    float last_good_landing_velocity{};
};

// Instance scalar 8 (height or countdown) and byte 12 (timer complete).
struct State {
    float value{};
    bool complete{};
};

// Implemented: plain reads of the landing publication and CA4 flags.
bool evaluate(const Condition& condition, const std::optional<Physical>& physical, const Flags& flags,
              std::optional<bool> override_preland);

// motion_landing_execute.rs execute: CA4 flag lifecycles, SetLandingData
// 82BB0180/0338, DisableTricks 82BB8DC8/8E58/8F20, ChooseRandomLanding
// 82BB0398/0498 (MotionGraph RNG v256).
void execute(const Operation& operation, State& state, Flags& flags, MotionAnimation& animation,
             riding::MotionRandom& random, std::optional<Physical> physical, std::optional<bool> mirrored, float dt,
             Phase phase);

} // namespace skate3::anim::motion::landing
