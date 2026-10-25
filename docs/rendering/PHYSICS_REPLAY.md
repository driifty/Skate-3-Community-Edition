# Visual map with physics-query replay

This uses the existing visual-parity renderer/viewer workstream, as explicitly
authorised, rather than creating a separate renderer. The visual map remains the
existing converted `.skate` intermediate and basic shading—not final visual
parity. No core physics arithmetic, native thresholds or acceptance rules were
changed for this viewer.

## Quick launch

- `VIEW_MAP.cmd`: visual University map and free-fly camera.
- `VIEW_PHYSICS.cmd`: the same renderer, with University query case 4169.
- `VIEW_FEATURES.cmd`: existing triangle-feature viewer using the shared renderer.
- `BUILD_VIEWER.cmd`: build both viewers and run their tests with VS 2022/CMake.

Executables live under `build-vulkan-debug/.../Release/` (the build-directory
name does not mean Debug configuration). The launcher first looks for
`private/University.skate`, then the existing sibling Rust installation's map.
If no visual package is found it explicitly reports collision-only mode. Files
are loaded in place, not copied into or distributed with this repository.

Physics replay requires the existing `private/wq-msvc-2026-10-25-uni-input.bin`.
Missing corpora cause an error, not an invented replacement. Override paths:

```powershell
./scripts/Run-Viewer.ps1 -Mode Physics -Map YOUR_MAP.skate -Corpus YOUR_SK3WQR01_INPUT.bin -Case 4169 -Validation
```

The SDK was found at `C:/VulkanSDK/1.4.363.0`. Build uses the existing root options
`SKATE3_BUILD_VIEWER=ON` and `SKATE3_BUILD_FEATURE_VIEWER=ON`; neither was made
mandatory for physics-only builds.

## Replay controls

RMB look, WASD/QE free-fly, Shift/Ctrl speed modifiers, wheel speed. Existing
map/collision/debug controls remain unchanged.

| Key | Action |
| --- | --- |
| PgUp / PgDn | Previous/next zero-based case, wrap and reframe |
| H | Frame the current query |
| F3 | Toggle query overlay |
| F4 | Cycle both policies / candidate only / Rust only |
| M / C | Toggle visual map / diagnostic collision |
| X | Toggle diagnostic lines on top / depth-tested |
| P | Screenshot |

White wire sphere/triangle = the exact input geometry. Green/red = default
candidate accepted/rejected; magenta = Rust-policy result. Crosses mark published
contact points; lines join them and show the output normal. Rejected fixup calls
can still publish contact records, so those records are drawn too, not hidden.
Normal glyph lengths and camera framing are presentation-only. No glyph offsets
are fed back to the query. Nonfinite line endpoints are omitted only from drawing;
raw query inputs/results remain intact and diagnostics still report them.

The window title shows case and both accept states. Console output prints stage,
region/path, projections and raw words. This is a read-only **synthetic test
replay**, even when its triangle came from University. A sphere is NOT assumed
to be a wheel. It supplies no world dispatch/filtering/retention, board model or
playable simulation. Query tuning values are the explicit corpus inputs, not
recovered TU3 Easy values. Initial face-tolerance and CRT threshold words are the
same explicit choices made by the corpus evaluator.

CLI equivalent:

```powershell
build-vulkan-debug/viewer/Release/skate3_viewer.exe MAP.skate --query-corpus INPUT.bin --query-case 4169 --validation
```

## GPU validation

Windows/MSVC 19.44, Vulkan SDK 1.4.363.0, RTX 4070 Ti SUPER. Both existing Vulkan
viewers build; the textured map and case replay render and capture successfully.
Validated runs report zero layer warnings/errors after the compatibility change.
The combined build passes all 12 headless suites in Release and Debug, including
the original eight physics suites, rendering/assets, feature lines and new
read-only replay checks. These are tests of the current candidates, not proof
of Xbox gameplay parity.

The first run produced legacy framebuffer/render-pass validation errors despite
the renderer using dynamic rendering and having no legacy framebuffer calls.
This machine has ReShade/RTSS/Steam/OBS implicit overlays installed. That strongly
indicates an injected overlay, though the responsible layer was not isolated.
The swapchain now advertises COLOR_ATTACHMENT usage **when supported** in
addition to transfer destination, allowing overlays to attach it legally. Internal
rendering, resolution policy and physics are unchanged. No overlay settings or
registry values were modified. The relevant Vulkan contracts are
VkFramebufferCreateInfo VUID-pAttachments-00877 and VkSwapchainCreateInfoKHR's
supported usage flags.

## Merge scope

New read-only preparation code: `renderer/include/skate3/render/query_debug.hpp`
and `renderer/src/query_debug.cpp`; viewer CLI/keys, renderer-owned CMake/test
addition, and the one swapchain compatibility line are the renderer-side changes.
Renderer/physics conventions are unchanged, no snapshot proposal was implicitly
accepted, and no simulation thread or mutable body interface was added.

`TEST_PHYSICS.cmd` also runs the handed-off world-query tests now. No commits
or pushes were performed in this continuation. Linux checks, deterministic
feature-corpus regeneration, native triangle dispatch/retention, primitive
recovery and unsupported capsule/box paths remain separate work.
