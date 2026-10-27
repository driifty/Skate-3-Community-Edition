#pragma once
// Wipeout family (motion_wipeout.rs, motion_wipeout_execute.rs; 82BBFF88 /
// 82BC01C0, instance 82BC0690, EnableWipeoutGestures 82BC07A8/07F8).
// RECOVERED per reference.
#include "skate3/anim/graph_intents.hpp"
#include "skate3/anim/motion/common.hpp"

namespace skate3::anim {
class StockCollections;
}
namespace skate3::anim::motion {
class MotionHost;
}

namespace skate3::anim::motion::wipeout {

enum class Operation : std::uint8_t { Wipeout, EnableGestures };

// Live MG CA4 bits 20/19 and gesture outputs CEC/CF0.
struct Controls {
    bool seed_from_air_tweak{};
    bool gestures_enabled{};
    std::array<float, 2> gesture{};
};

// Instance 82BC0690: counter 8, angles 12/16, velocity 24, axes 28/32, latch 36.
struct State {
    std::uint32_t ticks{};
    float lean{}, twist{}, twist_velocity{};
    std::array<float, 2> gesture{};
    bool released{};
};

// anim_wipeout/default offsets 0..28 (82BC0358/051C).
struct Settings {
    float threshold{}, twist_velocity{}, twist_acceleration{}, lean_velocity{}, twist_blend{}, lean_blend{},
        gesture_y_blend{}, gesture_x_blend{};
};

struct Physical {
    bool over_599{};
    float collision_time_144{};
    float no_support_time_548{};
    std::uint32_t profile_148{};
    bool below_surface_82{};
    std::optional<float> orientation_y; // Skeleton output+80 Y, only while submerged
    float hips_right_angle_496{};
    float hips_up_angle_500{};
};

struct Condition {
    enum class Kind : std::uint8_t { Done, TimeToLand, TimeSinceContact, GestureType, InWater };
    Kind kind{};
    graph::NumericCondition numeric{}; // TimeToLand / TimeSinceContact
    std::uint32_t value{};             // GestureType 0..4 / InWater onback 0, onfront 1, either 2
};
// Throws for an invalid gesture / water orientation (native storage undefined).
std::optional<Condition> parse_condition(const graph::Attributes& a);
// 82BC0AB8 / 82BC0B28 / 82BC0BB0 / 82BA8468 / 82BBBE90 (implemented).
bool evaluate(const Condition& condition, const std::optional<Physical>& physical);

// motion_wipeout.rs Settings::load (anim_wipeout/default).
Settings load_wipeout_settings(const StockCollections& data);

// MotionHost::execute_wipeout (motion_wipeout_execute.rs). Settings are
// required only where the reference reads them (Update with gestures enabled).
void execute(MotionHost& host, BehaviorId behavior, Operation operation, Phase phase);

} // namespace skate3::anim::motion::wipeout
