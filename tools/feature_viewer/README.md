# Physics feature viewer and preview (diagnostic)

These are physics-owned visual tools for the native triangle-feature candidates
(`research/TRIANGLE_FEATURES.md`). They draw on the **original** collision:

- decoded edge convexity and angle;
- disabled vertices;
- GP normals;
- an optional FixUpTriangleResult probe.

They use the renderer only through its public API (`VulkanRenderer`,
`FreeFlyCamera`, gizmo `LineVertex`, the PNG writer) and compile the viewer's
`win32_window.cpp` unmodified. No renderer or viewer file is changed.

**The probe is not contact generation.** It applies ONE caller-supplied normal
to every nearby triangle, to show how feature selection gates normals (for
example, internal edges of flat ground reject tilted normals). Its
bend/epsilon/is_object settings are caller-supplied, not recovered TU3 Easy
query values. Numerics use `reference_feature_candidate` (not
hardware-verified).

## Build

```powershell
# from the root project (Vulkan SDK required, like the renderer viewer)
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DSKATE3_BUILD_FEATURE_VIEWER=ON
cmake --build build --config Release
# or standalone
cmake -S tools/feature_viewer -B build-feature-viewer -G "Visual Studio 17 2022" -A x64
cmake --build build-feature-viewer --config Release
```

Both viewer options can be ON together; renderer targets are added only once.
`ctest` also runs `feature_viewer_lines`, a headless line-generation check that
uses `private/University.s3collision` when present.

## Interactive viewer

```powershell
build\tools\feature_viewer\Release\skate3_feature_viewer.exe private\University.s3collision
build\tools\feature_viewer\Release\skate3_feature_viewer.exe private\University.skate --focus 261,74,-435 --radius 6 --probe 25,90 --bend 1
```

- **Camera:** RMB look, WASD/QE move.
- **Picking:** LMB picks a triangle, re-focuses on it, and prints its decoded
  features plus the probe result for it.
- **Probe:** T toggles it. Up/Down tilts by 5°, Left/Right changes azimuth by
  15°, Home resets to +Y, J toggles `is_object`.
- **Display:** `[`/`]` change the radius. F, K and N toggle edges, disabled
  vertices and normals. X toggles x-ray. C and M toggle collision and the map.
  1-6 and Z set the colour and wire modes. P takes a screenshot.

Legend:

- Edges: green convex, orange concave, dim when the edge angle is under 1°.
- Magenta cross: disabled vertex. Blue: GP normal.
- Probe: yellow accepted, cyan accepted after bend (drawn along the bent
  normal), dark red rejected. The white line points at the classified feature.

## Headless preview (no GPU)

```powershell
build\tools\feature_viewer\Release\skate3_feature_preview.exe private\University.s3collision --focus-xz 261,-435 --radius 6 --view 9,5,30 --probe 25,90 --bend 1 --out private\feature-preview.png
```

It renders a CPU z-buffered view of nearby collision (headlight grey) with the
same lines.

- `--view DIST,HEIGHT,HEADING_DEG` places an orbit camera around the focus.
- `--camera X,Y,Z,YAW,PITCH` sets the camera explicitly.
- `--focus-xz` drops the focus onto the surface using the *diagnostic*
  raycast only.

Keep the generated images in `private/` (they depict game data).
