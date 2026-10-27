#pragma once
// Completed physical publications read by the shared ActionGraph/MotionGraph
// condition leaves (skate-core graph/conditions.rs). An absent producer is an
// integration error, never an implicit ground state or neutral speed.
// RECOVERED per reference.
#include <cstdint>
#include <optional>
#include <string>

namespace skate3::anim::motion {

struct SpeedInputs {
    // PhysOut skateboard +164 / +168 / +192.
    float speed{};
    float forward_speed{};
    float speed_and_slope{};
};

struct PhysicalStateInputs {
    // PhysOut filtered-state +0 / +80 / +8.
    std::uint32_t category{};
    bool grinding{};
    std::string grind_name;
};

struct PushBrakeInputs {
    float ground_axis_y{};                  // Y of ground-output +80 (82BA5150)
    bool skeleton_disables_push_brake{};    // PhysOut skeleton +598
    float maximum_ground_angle_degrees{};   // global collection 316, layout +1844
    // DisablePushBrake 82BA5150 uses the native inverse-sine polynomial
    // (skate-core trigonometry::asin); forwards to action::push_brake_disabled.
    bool disabled() const;
};

struct ConditionInputs {
    std::optional<SpeedInputs> speeds;
    std::optional<PhysicalStateInputs> physical_state;
    std::optional<float> time_since_last_input; // PhysOut miscellaneous +128 (82BA15F8)
    std::optional<bool> mirrored;               // actor stance 82BA4C30
    std::optional<bool> riding_fakie;           // actor stance 82BA4C78
    std::optional<PushBrakeInputs> push_brake;
};

} // namespace skate3::anim::motion
