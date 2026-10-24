# Rendering workstream: status

Owner: rendering / visual asset loading. Physics is owned separately and is
not touched by anything here.

| Doc | Contents |
|---|---|
| [VIEWER.md](VIEWER.md) | Build, run, controls, inspection modes, local asset prep |
| [COORDINATES.md](COORDINATES.md) | Authored → view → clip conventions and evidence |
| [VISUAL_ASSETS.md](VISUAL_ASSETS.md) | Research: original visual map chain, `.skate`, licences, plan |
| [RENDER_SNAPSHOT_INTERFACE.md](RENDER_SNAPSHOT_INTERFACE.md) | **Proposal** for dynamic-object transforms (not implemented) |
| [ROOT_INTEGRATION.patch](ROOT_INTEGRATION.patch) | **Proposed**, unapplied, opt-in root CMake hook |

## Implemented (milestone 1: diagnostic collision viewer)

- `viewer/`: a standalone CMake project and Win32 window with a Vulkan 1.3
  swapchain (dynamic rendering, synchronization2, reverse-Z depth).
- Loads `*.s3collision` through the existing read-only `load_collision_asset`
  / `CollisionWorld`. It doesn't fork, copy or modify skate3_core sources.
- Free-fly debug camera, original collision triangles, world axes, authored
  spawn and heading arrow, and map bounds.
- Inspection modes:
  - colour by shaded / surface ID / group ID / mesh / sidedness / raw edge bytes
  - wireframe off / overlay / only
  - click to pick through `debug_raycast`
  - isolate one surface/group/mesh
- Screenshots (`--screenshot`), scripted resize/minimise test, clean-shutdown
  report, and optional validation layers (a run fails with exit 5 if the layer
  reports anything).
- `tests/rendering`: headless camera/packing/gizmo/PNG/resolution-policy
  tests, plus an optional University fingerprint check.
- Internal render resolution is separate from the window: **parity 1280x720**
  by default, or **native**, where every pass renders at the output size
  (never an upscaled 720p image). Presentation is a separate blit, and
  captures always read the unscaled internal image. See VIEWER.md
  "Render resolution".

## Recovered vs approximated in this viewer

| Item | Status |
|---|---|
| Collision positions, surface/group IDs, edge bytes, sidedness, mesh names | Original data via the existing decoder (unchanged) |
| Coordinates | Authored space, no conversion. Right-handed, Y-up interpretation is REFERENCE (Rust), not TU3-verified |
| Heading arrow direction | Rust-reference convention, unverified |
| Edge-byte meaning, edge index ↔ corner pairing | Raw bytes only. Semantics not decoded; the edge k = corner k→k+1 pairing is an assumption |
| Shading, colours, background | Diagnostic only, not Skate 3 lighting/material/colour |
| Mesh filtering | Rust bridge policy (`--include-surfaceless` shows all) |

## Not implemented / next

1. **Visual map geometry is NOT loaded yet.** Collision is a diagnostic view,
   not a substitute. Per VISUAL_ASSETS.md §4, the next steps are:
   - (a) a clean-room reader for the `.skate` v14 render sections, labelled as a
     converted intermediate, for diagnostic comparison;
   - (b) a native loader for the original BIG v3 → SFIL/RefPack → RX2 arenas
     (meshes, materials by GUID, mip-0 textures with Xenon untiling).
2. **Licence decision needed before importing third-party code.** The Rust
   engine and its asset tools are GPL-3.0. The RX2/BIG parsers it vendors are
   MIT. Skate3Recomp 2.0.2 has no licence file. The Skate 1 material has no
   licence and contains original EA shaders. No code from any of these was
   copied into `renderer/` or `viewer/`.
3. Lighting/material reproduction needs independent analysis of the user's
   own TU3 shaders. No visual parity is claimed.
4. Dynamic objects wait on agreement of the snapshot interface proposal.

## Dependencies

| Dependency | Use | Licence | Scope |
|---|---|---|---|
| LunarG Vulkan SDK 1.3+ (headers, `vulkan-1` loader lib, `glslc`, validation layer) | GPU API, shader compile, debugging | Apache-2.0 / MIT components (see SDK) | `skate3_renderer` / `skate3_viewer` only |
| Win32 API (Windows SDK) | Window, input | Windows SDK | `skate3_viewer` only |

Nothing is downloaded at build time. No dependency or flag is added to
`skate3_core`. The renderer *inherits* core's `/W4 /WX /fp:strict /permissive-`
through the `skate3_core` link and does not relax them.
