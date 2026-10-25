# PROPOSAL: renderer-owned transform snapshot interface

Status: **implemented renderer-side** in `renderer/include/skate3/render/snapshot.hpp` and used by `DebugViewer` (see PHYSICS_TESTING.md). The conventions still need the physics owner's confirmation; until then, snapshots must declare them and anything unsupported is rejected.
No shared header, physics file or `include/skate3/*` header has been changed.
If accepted, the header would live at `renderer/include/skate3/render/snapshot.hpp`,
which is renderer-owned, and physics would only *produce* values of these
plain types.

## Ownership rules

- Physics owns simulation time, units, state and authoritative transforms.
- The renderer receives **value copies** after a physics step completes. It never
  holds pointers to physics bodies, guest memory or mutable solver state.
- The renderer may interpolate between two received snapshots for presentation.
  The interpolated result is a renderer-local copy and is **never** written back,
  published, or used for picking that affects simulation.
- Nothing about the tick rate, quaternion order, matrix layout, handedness or
  units is assumed. Each snapshot declares them, and the renderer rejects a
  convention it doesn't implement instead of guessing.

## Proposed types (sketch)

```cpp
namespace skate3::render {

enum class QuaternionOrder : std::uint8_t { xyzw, wxyz };
enum class Handedness : std::uint8_t { right, left };

struct SnapshotConventions {           // declared by the producer, checked by the renderer
    QuaternionOrder quaternion_order;
    Handedness handedness;             // of the world frame the transforms are in
    float units_per_metre;             // 0 = unknown; the renderer then shows raw units
    std::uint32_t tick_rate_numerator;    // ticks per second as a rational, 0 = variable/unknown
    std::uint32_t tick_rate_denominator;
};

struct BodyTransform {
    std::uint32_t stable_id;           // producer-assigned, stable across snapshots
    std::uint32_t flags;               // e.g. teleported (renderer must not interpolate across it)
    float position[3];                 // world space of `handedness`, producer units
    float rotation[4];                 // in `quaternion_order`, unit length expected
};

struct TransformSnapshot {
    std::uint64_t sim_tick;            // physics-owned, strictly increasing
    SnapshotConventions conventions;
    std::vector<BodyTransform> bodies; // owned copy
};

// Implemented by the renderer; physics calls publish() after a completed step.
// publish() copies into a small bounded queue and returns; it must not block on
// rendering or touch GPU state.
class SnapshotSink {
public:
    virtual ~SnapshotSink() = default;
    virtual void publish(const TransformSnapshot&) = 0;
};

} // namespace skate3::render
```

Presentation-side interpolation (renderer only): pick the two snapshots that
bracket `render_time`, convert them once to renderer conventions, and blend
position linearly and rotation with nlerp/slerp. A body flagged `teleported`
snaps. Render time comes from the renderer clock mapped to `sim_tick` through
the declared rate. If the rate is unknown, there is no interpolation and the
latest snapshot is shown.

## Questions for the physics owner

1. What is the authoritative tick (fixed or variable) and its rate, if known?
2. Quaternion component order and handedness of the native body orientation,
   and whether orientation is stored as a quaternion or as a basis matrix (if a
   matrix: row- or column-major, and whether rows are the basis vectors).
3. Is the world unit the metre? Is it the same space as `CollisionAsset`?
4. Which bodies get stable IDs (skater root, board, doors, props)?
5. Which thread calls `publish()`, and is one bounded queue acceptable?
