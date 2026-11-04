# Coordinate, camera and render conventions (diagnostic viewer)

Scope: `renderer/` and `viewer/` only. Nothing here changes how physics or the
collision decoder store data. Status labels: **CONFIRMED** (checked in this
repo), **REFERENCE** (matches the Rust reference but not verified against TU3),
**UNVERIFIED** (an assumption we document so it can be tested).

## World space = authored collision space (CONFIRMED: no conversion)

- The viewer uploads `Triangle::points` verbatim. There's no axis swap,
  mirroring, recentring, welding, re-winding or unit scale.
  `build_collision_mesh` copies the floats bit for bit, and `tests/rendering`
  checks this with `std::bit_cast`.
- Vertex `3*t + k` is corner `k` of `asset.triangles[t]`, so picking,
  highlighting and corner order all refer to the authored data.
- University bounds as decoded: `(-727.372, -0.988, -1413.08) .. (807.639,
  291.609, 713.318)`. Spawn: `(294.641, 74.117, -432.601)`, heading `1.99911`.
- **Units:** authored units are shown as-is. The research notes
  ([VISUAL_ASSETS.md](VISUAL_ASSETS.md) §3) say RX2 render positions are also
  passed through untransformed by the reference pipeline. The physical unit
  (metres?) is not confirmed from TU3 code; it's physics-owned.

## Up axis and handedness (REFERENCE / UNVERIFIED)

- +Y is up. Evidence: the lab tool's debug ground ray at spawn uses `(0,-1,0)`
  and hits ground just below spawn. In the viewer, walkable ground is
  horizontal in Y.
- The viewer treats world space as **right-handed**, like the Rust reference,
  which renders the same coordinates in Bevy (right-handed, Y-up) with no flip.
- Evidence from one-sided triangles, when their corner order is read
  counter-clockwise in a right-handed frame: 362,712 near-horizontal normals
  point up and 127,444 point down. In the sidedness view from above, walkable
  ground draws as front-facing (green).
  This is *consistent with* right-handed CCW-front authoring. It does not
  establish TU3's own convention: the retail solver's one-sided test hasn't
  been recovered.
- If TU3 turns out to be left-handed or CW-front, the authored data stays
  exactly as it is; only the projection/`frontFace` would change.

## Heading (REFERENCE)

`heading_forward(h) = (sin h, 0, cos h)`, so heading 0 faces +Z. This matches
the Rust reference (`Quat::from_rotation_y(heading)` applied to +Z, and
`heading = atan2(f.x, f.z)`). It is not confirmed against TU3 spawn handling.
The yellow arrow in the spawn gizmo uses this convention.

## Camera / view / clip (renderer-owned, CONFIRMED by tests)

| Space | Convention |
|---|---|
| View | Right-handed; camera looks down −Z, +Y up, +X right. `look_to_rh`. |
| Free-fly camera | `forward = (sin yaw·cos pitch, sin pitch, cos yaw·cos pitch)`, `right = forward × +Y`. Pitch clamped to ±89°. |
| Projection | `perspective_reverse_z`: infinite far plane, depth = near / −z_view, so 1 at the near plane and → 0 at infinity. Depth test `GREATER_OR_EQUAL`, clear 0. |
| Clip | Vulkan: +Y down, depth 0..1. The Y flip exists **only** in the projection matrix (`P[1][1] = −f`). |
| Matrices | Column-major `float[16]`, element (row r, col c) at `[c*4 + r]`, column vectors, `clip = P · V · p`. Same as GLSL's default. |
| Winding | With the Y flip, `VK_FRONT_FACE_COUNTER_CLOCKWISE` classifies corners that are CCW in right-handed view space as front. Culling follows TU3's per-effect state (research/CULLING.md, 2026-11-04): Xenos cullmode 5 = `VK_CULL_MODE_BACK_BIT`, 6 = `VK_CULL_MODE_FRONT_BIT`. |
| Picking | `pixel_ray` uses the same yaw/pitch/FOV as the view. `CollisionWorld::debug_raycast(..., respect_one_sided = false)` is an inspection query, not a contact algorithm. |

Camera state is floats in authored units. It's presentation only: never player
movement, never fed to physics.

## Colour

The swapchain is `B8G8R8A8_UNORM`/`R8G8B8A8_UNORM` (non-sRGB) on purpose: the
diagnostic ID colours are written as display values. Nothing here is a Skate 3
colour pipeline (no exposure, tone curve, gamma model or lighting). See
VISUAL_ASSETS.md §3.4 for what the original pipeline is believed to involve.

## Things the render/physics boundary must still state explicitly

The tick rate, quaternion component order, matrix layout of any physics
transform, units and handedness of dynamic-body transforms are **not assumed**
by the renderer. [RENDER_SNAPSHOT_INTERFACE.md](RENDER_SNAPSHOT_INTERFACE.md)
proposes declaring them in the snapshot itself.
