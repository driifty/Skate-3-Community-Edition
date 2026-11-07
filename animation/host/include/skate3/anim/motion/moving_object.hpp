#pragma once
// TU3 MovingObject motion behaviour (object pushing, Motion.OffBoard.MovingObjectNew / MVOBJ_*), its graph leaves and
// SkaterAnim's MovingObjectsCoefficients block. Beyond the Skate 3 Rust reference (skate 3 recomp has a path registry
// for these nodes and no coefficients); read-only cross-reference: the Skate 2 port's Skate 3 mode
// (skate 2 rust rewrite crates/skate2-core/src/physics/modes/skate3/graph_host/motion_moving_object.rs).
//
// RECOVERED (TU3 listings, research/private/tu3/feature_dis.py, 2026-11-06):
//   MovingObject ctor 82BB64B8 (direction strings 8231DBDC.., BlendOutOverNextCycle byte +168), Begin 82BB6860,
//   Update 82BB6A20, ClampAngle 82BB79D8; InitMovingObjects::Begin 82BB63D8; AngleAdjustByAnimationEndLessThan factory
//   82BC6398 (MaxDeltaAngle, default 2.0 at 82060C50) and Activation 82BA7598; IsMovingObject factory 82BC4D60
//   (anglestart / angleend in degrees, default 0, x 0x3C8EFA35) and Activation 82BA6038. ISkaterAnim vtable 8231E170:
//   vt+32 FootForward 82B97388, vt+40 SetMirrorNextAnim 82B98788 (flags bits 22 / 21), vt+88 / vt+92 get / set the
//   0x28-byte block at SkaterAnim +15280 (82DFD7F0 / 82B971D8).
#include "skate3/anim/input/native_math.hpp"
#include "skate3/anim/motion/common.hpp"
#include "skate3/anim/stock_collections.hpp"

namespace skate3::anim::motion {
class MotionHost;
}

namespace skate3::anim::motion::moving_object {

// eMoveObjectDirection: STILL 0 ("still" and any other text), then the ctor's string order.
enum Direction : std::uint32_t {
    Still, PushLeft, PushRight, PushLeftToRight, PushRightToLeft, PushToPullLeft, PushToPullRight,
    PullLeft, PullRight, PullLeftToRight, PullRightToLeft, PullToPushLeft, PullToPushRight,
};

// SkaterAnim::MovingObjectsCoefficients (+15280, 0x28 bytes), shared with each MovingObject instance.
struct Coefficients {
    float last_full_angle{};        // +0x00
    float last_angle{};             // +0x04 the published "angle" coefficient
    float last_speed{};             // +0x08
    float last_strength{};          // +0x0C
    float last_rotation{};          // +0x10
    float last_crouch{};            // +0x14
    float blend_target_angle{};     // +0x18
    std::uint32_t current_direction{}; // +0x1C
    std::uint32_t last_direction{};    // +0x20
    std::uint8_t flags{};           // +0x24 bit 7: the push/pull flip of this direction change is handled
    // InitMovingObjects::Begin 82BB63D8: floats +0..+0x18 = 0 (82165A10), both directions 0, flags &= 0x7F.
    void reset();
    bool operator==(const Coefficients&) const = default;
};

// The authored node (ctor 82BB64B8): `direction` (text, default "") and `BlendOutOverNextCycle` (bool byte, default 0).
struct Behaviour {
    std::uint32_t direction{Still};
    bool blend_out_over_next_cycle{};
    bool operator==(const Behaviour&) const = default;
};
Behaviour parse_behaviour(const graph::Attributes& a);

// The PhysOut OffBoard record at +0x48 that PhysState_OffBoard_Pushing's FillPhysOut writes (TU3 82D46FD0; Skate 2
// 82D87EB8): the approximate skeleton speed and the smoothed push force, each dotted with the blended spline hands'
// Z axis and -X axis, and the animation crouch.
struct Physical {
    float movement_z{}; // +0x00
    float movement_x{}; // +0x04
    float force_z{};    // +0x08
    float force_x{};    // +0x0C
    float crouch{};     // +0x1C
    bool operator==(const Physical&) const = default;
};

struct Settings {
    input::PointGraph<8> strength; // the aligned force -> "strength" curve
};
Settings load_settings(const StockCollections& data);

// MovingObject::Begin 82BB6860: the instance takes SkaterAnim's block, the direction history moves on, and the next
// Play mirrors when the direction's side is not the leading foot. The block is published back only by Update.
void begin(MotionHost& host, Coefficients& instance, const Behaviour& behaviour);
// MovingObject::Update 82BB6A20, ending with SetMovingObjectsCoefficients (ISkaterAnim vt+92).
void update(MotionHost& host, Coefficients& instance, const Behaviour& behaviour);

// AngleAdjustByAnimationEndLessThan.Activation 82BA7598: |wrap(blend target - last full angle)| per remaining frame of
// the current animation (at least one) is below MaxDeltaAngle degrees.
bool angle_adjust_by_animation_end_less_than(const Coefficients& coefficients, float remaining_seconds,
                                             float max_delta_degrees);
// IsMovingObject.Activation 82BA6038: the record's movement is longer than 0.1 and its heading atan2(-x, z) lies in
// [start, end] (radians; wrapping when start >= end, both edges inclusive).
bool in_sector(float movement_x, float movement_z, float start, float end);

// Shared math (exposed for the family test).
float angle_wrap(float angle);                        // floor-based turn wrap to [-pi, pi], as 82BA7598 / 82BB79D8
float clamp_angle(float angle, float start, float end); // ClampAngle 82BB79D8
float heading(float movement_x, float movement_z);      // atan2(-x, z): 82473B98 with the 82BA6038 quadrant selection

} // namespace skate3::anim::motion::moving_object
