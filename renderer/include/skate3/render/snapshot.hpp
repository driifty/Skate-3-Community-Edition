#pragma once
#include "skate3/render/debug_draw.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// Renderer-owned transform snapshot interface (docs/rendering/RENDER_SNAPSHOT_INTERFACE.md).
//
// Ownership: physics owns simulation time, units, state and authoritative
// transforms. It hands the renderer VALUE COPIES after a completed step. The
// renderer never holds pointers into physics, never writes anything back, and
// may only interpolate its own copies for presentation.
//
// Conventions are declared by the producer, not assumed. This renderer
// implements: right-handed world in the SAME space as the collision asset
// (authored units, +Y up). Snapshots declaring anything else are rejected with
// a reason instead of being silently converted.
namespace skate3::render {

enum class QuaternionOrder : std::uint8_t { xyzw, wxyz };
enum class Handedness : std::uint8_t { right, left };

struct SnapshotConventions {
    QuaternionOrder quaternion_order = QuaternionOrder::xyzw;
    Handedness handedness = Handedness::right;
    bool same_space_as_collision = true; // positions are in CollisionAsset space/units
    std::uint32_t tick_rate_numerator = 0, tick_rate_denominator = 1; // 0 = unknown/variable
};

namespace body_flags {
inline constexpr std::uint32_t teleported = 1u << 0; // do not interpolate across this tick
inline constexpr std::uint32_t sleeping = 1u << 1;   // drawn dimmed
}

struct BodyTransform {
    std::uint32_t stable_id{};
    std::uint32_t flags{};
    float position[3]{};
    float rotation[4]{0.f, 0.f, 0.f, 1.f}; // in conventions.quaternion_order
};

struct TransformSnapshot {
    std::uint64_t sim_tick{};
    SnapshotConventions conventions{};
    std::vector<BodyTransform> bodies;
};

// How the viewer draws a body (presentation only; not the physics shape).
struct BodyShape {
    enum class Kind : std::uint8_t { none, axes, box, sphere, capsule } kind = Kind::axes;
    Vec3 half_extents{0.5f, 0.5f, 0.5f}; // box
    float radius = 0.5f;                  // sphere / capsule
    float half_height = 0.5f;             // capsule: segment half length along local +Y
    std::uint32_t rgba = debug_colour::cyan;
    std::string label;                    // shown in the viewer status / pick output
};

// Returns an empty string when the snapshot is usable, otherwise why not.
std::string validate_snapshot(const TransformSnapshot&);

// Unit quaternion (any declared order) -> orthonormal basis (world axes of the body frame).
// Non-unit input is normalised; a zero quaternion yields the identity.
Basis quaternion_to_basis(const float q[4], QuaternionOrder);

// Records `shape` at `body` into `draw` (axes are always added for orientation).
void draw_body(DebugDraw& draw, const BodyTransform& body, const BodyShape& shape, QuaternionOrder order);

} // namespace skate3::render
