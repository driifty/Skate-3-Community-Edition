# Using the renderer for physics testing

The viewer is also a library, `skate3_debug_viewer`. A physics test program
links it, keeps its own loop and simulation time, and on every tick:

1. steps its own code (the viewer never steps, mutates or feeds anything back);
2. publishes a `TransformSnapshot` of value copies;
3. adds debug geometry (contacts, normals, rays, wheel probes);
4. calls `frame()`.

The window, the debug/follow camera, the textured map and the original
collision are handled by the viewer.

```cpp
#include "skate3/viewer/debug_viewer.hpp"
using namespace skate3::render;

skate3::viewer::DebugViewerOptions options;
options.map = "private/University.skate";   // visual map + embedded original collision
skate3::viewer::DebugViewer viewer(options);
viewer.set_body_shape(1, {BodyShape::Kind::box, {0.1f, 0.03f, 0.4f}, 0.f, 0.f, debug_colour::orange, "board"});
viewer.follow(1);

bool paused = false;
while (viewer.frame()) {
    if (viewer.key_pressed(VK_SPACE)) paused = !paused;
    if (!paused || viewer.key_pressed('N')) step_physics();     // your code, your tick

    TransformSnapshot s;                                        // value copies only
    s.sim_tick = tick;
    s.bodies.push_back(make_body(1, board_position, board_quaternion_xyzw));
    viewer.publish(s);

    viewer.draw().arrow(contact, contact + normal, debug_colour::yellow);  // cleared each frame
    viewer.set_status("tick " + std::to_string(tick));
}
```

Build it from the root project with `-DSKATE3_BUILD_VIEWER=ON` (or the
standalone `viewer/` project) and link `skate3_debug_viewer`. A complete
template is `viewer/examples/physics_debug_demo.cpp`, built as
`skate3_physics_debug_demo [map.skate]`. **That demo is not physics:** it moves
a scripted kinematic probe and only uses `CollisionWorld::debug_raycast`, which
is an inspection query, not the retail contact solver.

## What the viewer gives you

| Feature | API |
|---|---|
| Lines, arrows, points, spheres, boxes, capsules, circles, axes (depth-tested or on top) | `viewer.draw().line/arrow/point/sphere/box/capsule/circle/axes(...)` |
| Bodies from your snapshot, drawn as a box/sphere/capsule/axes with orientation | `publish(TransformSnapshot)`, `set_body_shape(id, BodyShape)` |
| Follow camera: right-drag orbits, wheel sets distance, F toggles | `follow(id)`, `followed()` |
| Original collision for your own debug queries | `collision()` → `CollisionWorld` |
| Last clicked collision triangle (also printed: surface, group, mesh, edges, sidedness) | `last_pick()` |
| Your own keys, plus a status line in the title bar | `key_pressed/key_down`, `set_status` |
| Screenshots of the internal 1280x720 image, automation (`frames`, `screenshot`) | `request_screenshot`, `DebugViewerOptions` |
| Map views (lit/albedo/lightmap/material/decal), collision colour modes, wireframe | viewer keys (F1 lists them) |

Viewer-reserved keys: WASD QE Shift Ctrl, 1–6, Z C G X R B O M V I P F,
`[` `]`, F1 F2 F3, Esc, and the mouse. Free for your test: Space, N, T Y U H J K L,
7–0, F4–F12, the arrows, Enter and Tab.

## The snapshot contract

The full proposal is in `RENDER_SNAPSHOT_INTERFACE.md`; this is the
implemented version.

- `BodyTransform { stable_id, flags, position[3], rotation[4] }`. Flags are
  `teleported` and `sleeping` (sleeping bodies are drawn dimmed).
- `SnapshotConventions` must state the quaternion order (`xyzw` or `wxyz`).
  The world must be **right-handed and in the collision asset's own space and
  units**. Anything else is **rejected with a reason**
  (`last_snapshot_error()`), never silently converted. Do any conversion on the
  physics side, where the conventions are known.
- The viewer draws the latest valid snapshot every frame until a new one is
  published. It does not interpolate yet: if you render faster than you
  simulate, you'll see your tick rate. Interpolating its own copies is allowed
  later and will never write back.
- The body shapes are presentation only and say nothing about collision
  shapes.

## Not here yet

- Skater/board meshes and skinning (shapes only for now).
- Text labels in 3D. Use `set_status` and the console for now.
- Interpolation between snapshots, and a timeline or scrubber for recorded
  snapshots. Both are possible renderer-side additions; ask.
