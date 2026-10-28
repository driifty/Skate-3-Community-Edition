#pragma once
// Riding family: native riding packet/timer leaves (motion_riding.rs), the
// riding conditions and their random generator (motion_riding_conditions.rs),
// and the ground animation controllers the riding leaves drive: SetTurning
// (skate-core input/set_turning.rs, turn_remap.rs), Crouching
// (animation/crouching.rs), body tilt (animation/body_tilt.rs), pumping channel
// (animation/pumping_channel.rs), riding fakie (animation/riding_fakie.rs),
// manual (animation/manual.rs), SetBumpCoefficients (motion_bump.rs), KickTurn
// (motion_kickturn.rs, animation/kickturn.rs) and FakieHeadChannel
// (motion_channels.rs). RECOVERED per reference.
//
// The skate-core types are owned by their ports and aliased here: SetTurning
// (and the shared slide record) by input/turning.hpp, the ground animation
// controllers by core/<module>.hpp. The Collections loaders of
// turning_settings.rs, crouching_settings.rs, pumping_settings.rs,
// motion_riding.rs body_tilt_settings, motion_bump.rs Settings::load,
// motion_kickturn.rs load_settings and motion_manual.rs settings are below.
#include "skate3/anim/core/body_tilt.hpp"
#include "skate3/anim/core/crouching.hpp"
#include "skate3/anim/core/kickturn.hpp"
#include "skate3/anim/core/manual.hpp"
#include "skate3/anim/core/pumping_channel.hpp"
#include "skate3/anim/core/riding_fakie.hpp"
#include "skate3/anim/graph_intents.hpp"
#include "skate3/anim/input/turning.hpp"
#include "skate3/anim/motion/common.hpp"
#include <variant>

namespace skate3::anim {
class StockCollections;
}
namespace skate3::anim::motion {
class MotionHost;
}

namespace skate3::anim::motion::riding {

// ---------------------------------------------------------------- operations
enum class ForceMode : std::uint8_t { AnimationData, PhysicsBoard, AnimationBoard };
std::uint32_t native_value(ForceMode mode); // 0 / 1 / 2

struct RidingOperation {
    enum class Kind : std::uint8_t {
        CreateAttribute,   // attName, begin/update/end/always, set (82BAE918)
        SetDistComToBoard, // attribute, setManually, adjustForVel (82BB04E8)
        ForcePhysics,      // force (82BB2868)
        TimeSinceTeleport, // UpdateTimeSinceTeleport (82BB9058)
        TimeSinceKickturn, // UpdateTimeSinceKickturn (82BAE848)
        ManualOutTimer,    // UpdateManualOutTimer (82BB9260/82BB91A8)
        SetManualOutTimer, // length, factory 82BCA0FC default 0x3e29fbe7
    };
    Kind kind{};
    AttributeName name{};                           // CreateAttribute / SetDistComToBoard
    std::array<std::optional<float>, 3> values{};   // CreateAttribute, by phase
    bool set{};                                     // CreateAttribute
    bool manually{}, adjust_for_velocity{};         // SetDistComToBoard
    ForceMode mode{};                               // ForcePhysics
    float length{};                                 // SetManualOutTimer
    bool operator==(const RidingOperation&) const = default;
};
std::optional<RidingOperation> parse(const graph::Attributes& a);

struct RidingState {
    float time_since_teleport{};
    float time_since_kickturn{};
    float manual_out_timer{};
    // Specific MotionGraph CA4 bit23 (getter 8258FB68 / setter 8258FB78).
    bool dark{};
    // Specific MotionGraph+3156, GetLastGoodLandingVelocity 8258F7C8.
    float last_good_landing_velocity{};
    // 82BB2868 writes ProcessedPhysIn+16420 only on Begin; none = never requested.
    std::optional<ForceMode> force_mode;
};

// Complete RidingState::execute (implemented in this wave).
void execute(RidingState& state, const RidingOperation& operation, Phase phase, const Frame& frame,
             MotionAnimation& animation, std::optional<std::uint32_t> physical_category,
             std::optional<float> animation_height, bool manualing);

// ---------------------------------------------------------------- conditions
// Per-MotionGraph generator 82970628 (seeded at 8258F488; reset 825953B0 keeps it).
class MotionRandom {
public:
    MotionRandom();
    // Complete 82970628 carry/update sequence; returns word 2.
    std::uint32_t next_u32();
    const std::array<std::uint32_t, 8>& words() const { return words_; }

private:
    std::array<std::uint32_t, 8> words_;
};

struct RidingConditionInputs {
    std::array<float, 4> com_velocity{}; // PhysOut bundle36+16
    std::array<float, 4> skeleton_x{};   // PhysOutSkeleton 432
    std::array<float, 4> skeleton_z{};   // PhysOutSkeleton 464
    float skate_up_y{};                  // PhysOut bundle0+16.Y
    float surface_up_y{};                // PhysOutGround 80.Y
};

enum class VelocityAxis : std::uint8_t { X, Y, Z, All };

struct MotionRidingCondition {
    enum class Kind : std::uint8_t { Random, ComVelocity, SkateSlope, SurfaceSlope };
    Kind kind{};
    VelocityAxis axis{};                 // ComVelocity (ctor 82BA3ED0, first byte of "axis", default "0")
    graph::NumericCondition numeric{};   // ComVelocity / SkateSlope / SurfaceSlope
};
bool recognizes_condition(std::string_view name); // RandomCond, ComVelCompare, SkateSlope, SurfaceSlope
MotionRidingCondition parse_condition(const graph::Attributes& a);
bool evaluate(const MotionRidingCondition& condition, MotionHost& host);

// ---------------------------------------------------------------- SetTurning
// skate-core input/set_turning.rs + turn_remap.rs, ported in the input module
// (input/turning.hpp, SetTurning enter 82BB3810 / update 82BB3830, TurnRemap
// 82BB4248). turning_settings.rs binds anim_carving/default (global 372) and
// anim_motion/power_slide slide_turn_value (global 332, layout 1680).
namespace turning {
using TurnRemap = input::TurnRemap;
using Settings = input::set_turning::Settings;
using Physical = input::set_turning::Physical;
using Intents = input::set_turning::Intents;
using Attribute = input::set_turning::Attribute;
// Slide packet words C84 (SpecificMotionGraph 3204..3220): words 0/2 elapsed
// (left/right), 1/3 start/end/grab bits, 4 captured fakie/candidate. Shared by
// SetTurning and the authored slide handlers.
using SlideLatch = input::set_turning::SlideLatch;
// Native enter and allocator 82BB4138 use the same three initial values
// {0, 0, mode 2}; MotionHost allocates exactly that.
struct State {
    float elapsed{};
    float smoothed{};
    std::uint32_t mode{2};
    void enter(); // 82BB3810
};
} // namespace turning

// SetTurning: Begin enter() 82BB3810, Update 82BB3830.
void execute_set_turning(MotionHost& host, const std::array<AttributeName, 5>& names, turning::State& state,
                         const Frame& frame, Phase phase);

// ---------------------------------------------------------------- Crouching
// skate-core animation/crouching.rs (82BB7DA0 / 82BB8818).
namespace crouching {
using AutoPumpSettings = core::crouching::AutoPumpSettings;
using Settings = core::crouching::Settings;
using Physical = core::crouching::Physical;
using Intents = core::crouching::Intents;
using State = core::crouching::State;
using Output = core::crouching::Output;
} // namespace crouching

void execute_crouching(MotionHost& host, const AttributeName& name, std::optional<crouching::State>& state,
                       const Frame& frame, Phase phase);

// ---------------------------------------------------------------- body tilt
// skate-core animation/body_tilt.rs (SettingBodyTilt Update 82BA88A0).
namespace body_tilt {
using Settings = core::body_tilt::Settings;
using Physical = core::body_tilt::Physical;
using State = core::body_tilt::State;
} // namespace body_tilt

void execute_setting_body_tilt(MotionHost& host, const AttributeName& name, body_tilt::State& state, Phase phase);

// ---------------------------------------------------------------- pumping
// skate-core animation/pumping_channel.rs (Pumping 82BAC1B0).
namespace pumping {
using Settings = core::pumping_channel::Settings;
using State = core::pumping_channel::State;
using Update = core::pumping_channel::Update;
} // namespace pumping

void execute_pumping(MotionHost& host, pumping::State& state, Phase phase);

// ---------------------------------------------------------------- riding fakie
// skate-core animation/riding_fakie.rs (UpdateRidingFakie 82BB2330).
namespace riding_fakie {
using Settings = core::riding_fakie::Settings;
using Physical = core::riding_fakie::Physical;
using State = core::riding_fakie::State;
} // namespace riding_fakie

void execute_update_riding_fakie(MotionHost& host, const riding_fakie::Settings& settings, riding_fakie::State& state,
                                 const Frame& frame, Phase phase);

// ---------------------------------------------------------------- manual
// skate-core animation/manual.rs (SetManualAngle 82BA8C48 / 82BA8C60).
namespace manual {
using Settings = core::manual::Settings;
using State = core::manual::State;
} // namespace manual

// ---------------------------------------------------------------- bump
// motion_bump.rs Settings (anim_motion/bumps), in its own field order.
namespace bump {
struct Settings {
    float scale_x_acc{}, min_bump_mag{}, max_bump_mag{}, min_bump_blend_value{};
};
// Settings::coefficients: Begin 82BB0660 uses the retained Xenon arithmetic
// implementation (skate-core animation/bump.rs coefficients).
std::array<float, 2> coefficients(const Settings& settings, const std::array<float, 4>& acceleration, bool mirrored);
} // namespace bump

// SetBumpCoefficients Begin 82BB0660.
void execute_bump_coefficients(MotionHost& host, const AttributeName& x, const AttributeName& y, Phase phase);

// ---------------------------------------------------------------- KickTurn
// motion_kickturn.rs over skate-core animation/kickturn.rs.
namespace kickturn {
using Parameters = core::kickturn::Parameters;
struct Operation {
    enum class Kind : std::uint8_t { ResetTimer, Steering };
    Kind kind{};
    Parameters parameters{}; // Steering; ctor 82BC7218 defaults 0.5 / 0.5
    bool operator==(const Operation&) const = default;
};
std::optional<Operation> parse(const graph::Attributes& a);
using Settings = core::kickturn::Settings;
using State = core::kickturn::State;
// KickTurnSteering lifecycle (motion_kickturn.rs execute). Begin seeds the
// state; Update applies pending parameters and captures the tree length on
// its first call, then publishes Balance and Spin packet attributes; End
// 82B61BB8 is the no-op lifecycle method.
void execute(State& state, const Parameters& parameters, const std::optional<Settings>& settings,
             MotionAnimation& animation, float dt, Phase phase);
} // namespace kickturn

// ---------------------------------------------------------------- FakieHeadChannel
// motion_channels.rs FakieHead: 82BAC778, instance 82BACA30; both fields seed 0.
struct FakieHead {
    float value{};
    bool was_fakie{};
    void update(MotionAnimation& animation, bool manualing, bool power_sliding, bool fakie);
};
void execute_fakie_head(MotionHost& host, FakieHead& state, Phase phase);

// ---------------------------------------------------------------- Collections loaders
// turning_settings.rs load: anim_carving/default + anim_motion/power_slide.
turning::Settings load_turning_settings(const StockCollections& data);
// crouching_settings.rs load: anim_motion/crouching + anim_motion/auto_pump.
crouching::Settings load_crouching_settings(const StockCollections& data);
// motion_riding.rs body_tilt_settings: anim_motion/body_tilt.
body_tilt::Settings load_body_tilt_settings(const StockCollections& data);
// pumping_settings.rs load: anim_motion/anim_pump.
pumping::Settings load_pumping_settings(const StockCollections& data);
// motion_bump.rs Settings::load: anim_motion/bumps.
bump::Settings load_bump_settings(const StockCollections& data);
// motion_kickturn.rs load_settings: anim_motion/kickturn.
kickturn::Settings load_kickturn_settings(const StockCollections& data);
// motion_manual.rs settings: anim_motion/manual.
manual::Settings load_manual_settings(const StockCollections& data);

} // namespace skate3::anim::motion::riding
