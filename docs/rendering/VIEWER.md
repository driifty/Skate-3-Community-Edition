# skate3_viewer: diagnostic collision viewer

For the integrated world-query test replay, double-click launchers and Windows
Vulkan validation results, see [Physics replay](PHYSICS_REPLAY.md).
For existing retail decal channels and the J comparison toggle, see [Decals](DECALS.md).
For glass reflection/transparency and the K comparison toggle, see [Glass](GLASS.md).

`skate3_viewer` is a Windows Vulkan tool for inspecting the **original decoded
collision geometry** read-only. It is a diagnostic aid, not a renderer for the
game (see [Diagnostic only](#diagnostic-only)).

## Prerequisites

- Windows 10/11, x64.
- Visual Studio 2022 or 2026 with the "Desktop development with C++" tools.
- CMake >= 3.24 (the copy bundled with Visual Studio is fine).
- LunarG Vulkan SDK 1.3 or newer. It provides `glslc` (shader compilation at
  build time) and the Khronos validation layer (`--validation`).
- Point CMake at the SDK with the `VULKAN_SDK` environment variable (set by the
  SDK installer) or `-DVulkan_ROOT=<SDK path>`.
- A Vulkan 1.3-capable GPU/driver to run the viewer. The tests need no GPU.

## Build

The viewer is configured from its own CMake project, `viewer/`, which pulls in
the core library, `renderer/` and `tests/rendering/`.

```
# Visual Studio 2022
cmake -S viewer -B build-viewer -G "Visual Studio 17 2022" -A x64
# Visual Studio 2026
cmake -S viewer -B build-viewer -G "Visual Studio 18 2026" -A x64

cmake --build build-viewer --config Release
```

Add `-DVulkan_ROOT="C:/VulkanSDK/<version>"` to the configure step if
`VULKAN_SDK` is not set. Use a different build directory when switching
generators.

**From the root project (one build with physics and the viewer).** The root
`CMakeLists.txt` has an opt-in switch, off by default, so physics-only builds
need no Vulkan SDK:

```
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -DSKATE3_BUILD_VIEWER=ON
cmake --build build --config Release
ctest --test-dir build -C Release
```

The viewer lands in `build/viewer/Release/skate3_viewer.exe`. With the switch
on, `ctest` runs the collision, physics, rendering and asset tests.

## Tests (headless)

```
ctest --test-dir build-viewer -C Release --output-on-failure
```

Runs `collision_contracts`, `native_body_probes` and `rendering_scene`
(camera math, collision vertex packing, gizmos, PNG writer; no GPU or window).
The University checks inside `rendering_scene` are skipped with a `SKIP`
message when `private/University.s3collision` is absent.

## Preparing University.s3collision locally

The viewer reads a `.s3collision` file produced by the Rust bridge from **your
own prepared Rust installation** `.skate` map. No game data is in this repository.

```
cargo run --release --manifest-path tools/export_collision/Cargo.toml \
  --target-dir build-bridge -- <path to University.skate> private/University.s3collision
```

Expected result for University: fingerprint `b55b2ddd9b1c96d1`, 1,133,649
triangles, 301 meshes. The viewer prints the fingerprint as `decoded_fnv64=` on
startup. Never commit or redistribute the file; `private/` and `build-*/` are
gitignored.

## Running

```
build-viewer\Release\skate3_viewer.exe private\University.skate               # textured map + collision
build-viewer\Release\skate3_viewer.exe                                         # private/University.s3collision
build-viewer\Release\skate3_viewer.exe path\to\map.s3collision --mode surface --wire overlay
build-viewer\Release\skate3_viewer.exe --view overview --size 1280,720
```

The default map path is `private/University.s3collision`, relative to the
current directory.

### Visual map from a `.skate` package (basic render)

Pass any installed Rust-engine map, for example
`<install>\data\installations\<id>\maps\University.skate`. You can copy it to
`private\University.skate` (git-ignored; never commit or share it).

- **Visual geometry and textures** come from the package. It is a *converted
  intermediate* made by the Rust setup pipeline: positions, UVs, indices,
  lightmaps and mip-0 texels are original; normals may be averaged, mips are
  regenerated with a box filter, and alpha classes are inferred.
- **Collision** comes from the package's embedded original RWCM archive and
  decodes to the same fingerprint as the bridge export (`b55b2ddd9b1c96d1`
  for University). No Rust tools are needed for this path.
- **Shading is a BASIC APPROXIMATION:** albedo × lightmap × exposure, with an
  alpha test or blend and a flat blue background. Not handled yet: normal
  maps, specular, reflections, fog, sky, tone curve, original shader
  families, cull modes and sorting of blended triangles. It is enough to see
  and navigate the map, and makes no parity claim.
- University: about 1.5 s to parse and 4 s to be ready, 1.65 M triangles,
  2,046 textures, about 1 GB of GPU texture memory (uncompressed RGBA8 +
  mips).

### Command-line options

| Option | Meaning |
| --- | --- |
| `[map.s3collision \| map.skate]` | Collision file, or a `.skate` package (visual map plus embedded collision). |
| `--map-view NAME` | Visual map view: `lit` (basic albedo × lightmap), `albedo`, `lightmap`, `material`. |
| `--exposure X` | Lightmap scale for the basic `lit` view (default 1; approximation). |
| `--with-collision` | Also draw collision over the visual map (hidden by default when a map is loaded). |
| `--include-surfaceless` | Keep meshes the Rust bridge policy filters out (audit use). |
| `--mode NAME` | Initial colour mode: `shaded surface group mesh sidedness edges`. |
| `--wire NAME` | `off`, `overlay` or `only`. |
| `--view spawn\|overview` | Initial camera: behind the authored spawn, or whole-map overview. |
| `--camera X,Y,Z,YAW,PITCH` | Explicit authored-space position, angles in radians. Overrides `--view`. |
| `--size W,H` | Initial window client size (default 1600,900). |
| `--render-res MODE` | Internal render resolution: `parity` = 1280x720 (default), `native` = every pass rendered at the window size, `WxH` = fixed internal size (e.g. `2560x1440`). See below. |
| `--frames N` | Exit cleanly after N presented frames. |
| `--screenshot FILE.png` | Capture the last frame's internal render image (unscaled, at the internal resolution) to a PNG (implies `--frames 30` if unset). |
| `--resize-test` | Scripted resize/minimise/restore, prints `RESIZE_TEST ok ...`, then exits. |
| `--validation` | Enable `VK_LAYER_KHRONOS_validation`. |
| `--no-vsync` | Disable vsync. |
| `--help`, `-h` | Print usage. |

Screenshots for verification are generated with `--screenshot` and written to
`build-viewer/shots`; they are not committed.

### Controls

Debug camera only (not player movement):

- RMB drag: look. W/A/S/D: move. Q/E: down/up. Shift: x5 speed. Ctrl: x0.2. Wheel: base speed.
- LMB: pick the triangle under the cursor (prints `PICK`).
- 1-6: colour mode (shaded, surface, group, mesh, sidedness, edges). Z: cycle wire off/overlay/only.
- I: isolate the picked triangle's surface, group or mesh (chosen by the current colour mode; surface for other modes). O: clear isolation.
- C: collision on/off. G: gizmos on/off. X: gizmos x-ray (draw on top).
- R: spawn view. B: overview. P: screenshot of the internal image (`viewer-capture-N.png` in the current directory). F1: help. Esc: quit.
- F2: toggle render resolution between parity 1280x720 and native window size.
- M: visual map on/off. V: cycle the map view (lit/albedo/lightmap/material). `[` / `]`: basic exposure.
  C: collision on/off (picking always uses the original collision).

## Render resolution

- **Parity (default): 1280x720.** Every pass renders at Skate 3's native
  output size, so captures can be compared pixel for pixel with the
  reference. In a bigger window the image is enlarged *for display only*
  (nearest filter, aspect kept, black bars). Captures are always the
  unscaled 1280x720 image.
- **Native (`--render-res native`, F2).** Every pass renders at the window
  size. It's a real high-resolution render, not an upscaled 720p frame;
  `tests/rendering` checks the policy. By definition it can't be compared
  pixel for pixel with the original.
- **Fixed (`--render-res WxH`).** Renders at an explicit size. If that's
  larger than the window, the result is shown downscaled (supersampling).
- Rule for every pass, now and later: anything that depends on pixel size
  (texel offsets, blur radii, half-res buffer sizes, half-pixel conventions)
  is derived from the internal size, never hard-coded to 1280x720.

## Colour and wire modes

- **shaded**: uniform grey with a headlight term (brighter when facing the camera).
- **surface**: hashed colour per surface id; dark grey for triangles with no surface.
- **group**: hashed colour per group id.
- **mesh**: hashed colour per mesh index.
- **sidedness**: blue = two-sided. One-sided: green when the authored corner order is counter-clockwise on screen, red otherwise.
- **edges**: grey = has native edge bytes, purple = none. With wire on, each edge is coloured by its raw edge byte (dark = 0).
- **wire overlay**: dark triangle edges over the fill. **wire only**: edges only, in the mode colour.
- The picked triangle is tinted yellow. Hash colours are arbitrary and carry no meaning beyond "same id, same colour".

Axes (X red, Y green, Z blue, 50 units), the spawn marker (post, local axes,
yellow heading arrow) and the grey bounds box are drawn as line gizmos.

## PICK output

```
PICK tri=N point=x,y,z dist=D surface=S[(none)] group=G mesh=M(name) cluster=C unit=U one_sided=0|1 edges=[(none)]aa,bb,cc
```

- `tri`: index into the decoded triangle list. `point`/`dist`: hit point and distance in authored units.
- `surface`, `group`: raw ids; `(none)` marks a triangle without a surface id.
- `mesh`: mesh index and name. `cluster`, `unit`: native identity from the archive.
- `one_sided`: sidedness flag. The pick ray ignores it so every face can be picked.
- `edges`: three raw edge bytes in hex (semantics undecoded); `(none)` if absent.
- `PICK miss` when nothing is hit within 10000 units.

Startup also prints a `VIEWER` summary (counts, spawn, heading, bounds,
one-sided/edge/surface counts, winding statistics) and ends with
`SHUTDOWN clean ... validation_messages=N`.

## Exit codes

- `0`: clean exit, no validation messages.
- `1`: error (bad option, missing or invalid file, Vulkan failure); message on stderr as `ERROR: ...`.
- `5`: ran to completion but the validation layer reported messages.

## Diagnostic only

- A collision-only input shows diagnostic collision geometry. A converted
  .skate package additionally supplies visual meshes/textures and the supported
  decal channels; original rendering parity is not established.
- Shading and colours are diagnostic. They are not Skate 3 lighting, materials
  or colour reproduction.
- The camera is a free-fly debug camera, not player or board movement. Picking
  uses a debug raycast, not the retail contact solver.
- Coordinates are the authored collision space, unchanged (no axis swap,
  mirroring or scaling); handedness and heading convention follow the Rust
  reference and are unverified against TU3. See `COORDINATES.md`.
- No parity with the original game is claimed for anything the viewer shows.
