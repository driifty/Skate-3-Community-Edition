# Glass response and transparent drawing

The viewer (`skate3_viewer`, and any host using `DebugViewer`) renders glass
with the response described here by default. CLI `--legacy-glass` (or
`DebugViewerOptions::glass_response = false`) selects the previous
diffuse-only response for comparison. Camera-dependent transparent sorting
stays enabled in both modes.

This was first written as commit `4544ff2` (Codex), on the viewer from before
the `feature/materials-shaders` merge (`677ad97`). The merge kept the renderer
owner's design (retail material blocks, `DebugViewer`, recovered decal
compositing). This file documents the port of the glass work onto that
design. The decal path is the owner's and is unchanged, except that it now
samples through the separate base sampler described below.

## What the data says

The inspected University awnings use `environment.reflective_trans`, family 13,
with alpha mode 2 and existing diffuse, lightmap, specular and environment
bindings. Their environment texture is a complete six-face 512x3072 payload,
not a missing reflection requiring invented art. University binds exactly one
such cube (`VISUAL_MAP ... environment_cubes=1`). The map contains 39 used
family-13/16 transparent materials in the inspection survey.

Provenance: `family` and `render_flags` in the retail block are INFERRED by
the Rust writer (`retail_material.py`), not read from the disc. The two-sided
bit is render flag 4 (ATTRIBULATOR_MATERIALS.md, cull mode row). The texture
bindings, the shader name and the cube texels are original.

## Changes

- **Lightmap sampler:** clamp, bilinear, explicit mip 0, anisotropy off. The
  existing recomp's `scene.hlsl` documents this exact canopy/awning failure:
  repeating anisotropic mip sampling pulls neighbouring atlas cells and the
  opposite page edge into a grazing-angle fetch, making one canopy bright and
  the other dark. This is a reference-backed sampler correction, not a guessed
  brightness multiplier. It applies to every lightmapped material.
- **Bindings:** map textures are now `SAMPLED_IMAGE` with three separate
  samplers: base (repeat, trilinear, 8x aniso, as before), lightmap (above) and
  environment cube. Binding 3 is a `textureCube` array; slot 0 is white.
- **Environment/specular channels:** read from the retail block's original
  `environment` and `specular` role bindings (`build_visual_map`). Only family
  13 consumes the environment. Only complete height = 6 × width strips are
  accepted; a legacy single face is never repeated into a fake cube. Shared
  cubes are bound once.
- **Full cube faces:** the six faces are uploaded unchanged (face order and
  rows as stored) into a cube-compatible image. Each layer gets its own
  generated mip chain, so filtering never crosses face boundaries the way it
  would in a vertical 2D strip.
- **Family 13/16 response** (`map.frag`), from the existing Rust retail
  reference (`retail_world.wgsl`):
  - alpha-scaled lightmapped diffuse in squared space:
    `albedo² × lightmap² × alpha`;
  - family 13 adds `cube × lum × specular.b × 1.5`, where
    `lum = lm.g² + rl × (1 − lm.g²)` and `rl = 0.3 × saturate(4 × specular.b − 2.6)`;
  - the cube lookup direction negates x and y of the reflection, and the mip
    bias is `log2(render_width / 640)`;
  - the result returns to stored-gamma space with `sqrt`, and blend output
    alpha is `alpha²`.

  The constants are the reference's, not tuned here. Exact legacy
  `environment.transparent` definitions with family 0 map to family 16.
- **Two-sided flag:** superseded 2026-11-04 by TU3's recovered cull state
  (research/CULLING.md): glass effects (`transparent*`) cull back faces, and
  the unculled sorted blend draw discards back faces of every culled material
  in the shader (`culls_back`), no longer by render flag 4.
- **Sorting:** the map's blended triangles are stably sorted far-to-near by
  the clip-space w of their centres every frame. Opaque depth is retained;
  transparent draws do not write depth. Each frame in flight has its own
  host-coherent index buffer, rewritten only after its fence. The skater's
  blended triangles are drawn as before (they use a different transform).
- **Swapchain usage:** colour-attachment usage is advertised when the surface
  supports it. Installed overlays render into acquired images, and without it
  they raise validation errors. This was also part of `4544ff2`.

## Not claimed

This is a partial response from the existing Rust retail reference, not a
complete native shader translation or a native draw-scheduler recovery. Still
unresolved: original normal-map and direct specular lighting, fog, HDR
tone/exposure, original mip and filter state, and exact transparency
ordering. Triangle-centre sorting cannot solve every case of intersecting
surfaces. Material classifications and two-sided flags come from the
converted intermediate. Do not claim Xbox visual parity.

## Checks

`rendering_scene` (headless) covers:

- acceptance of a complete cube;
- shared-cube identity;
- rejection of a single face;
- the legacy `environment.transparent` → family 16 mapping;
- per-material two-sided flags;
- view-dependent, stable transparent ordering.

`ctest --test-dir build-viewer -C Release` passes 13/13, and the Release
build has no warnings.

On an RTX 4070 Ti SUPER with Vulkan SDK 1.4.363.0, at camera
`254.05,78.26,-395.86,0.548,-0.046` (1280x720), all of these have zero
validation messages:

- the glass frame;
- the legacy frame;
- a 76-frame resize/minimise/restore run with 5 swapchain recreations.

Captures, all in ignored `private/`:

| Comparison | Pixels that differ |
| --- | --- |
| Port vs `4544ff2` (`glass-port.png` vs `glass-final-lightmaps.png`) | 877, each by at most 1/255, all inside the awning (rounding) |
| Glass vs legacy (`glass-port.png` vs `glass-port-legacy.png`) | 15,378, inside the awning region. `4544ff2` measured 15,396 for the same comparison |

The resize log is `glass-port-resize.log`. `skate3_physics_debug_demo` on
University still runs to a clean shutdown (`glass-port-playtest.png`).
