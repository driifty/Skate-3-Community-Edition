# Glass response and transparent drawing

`VIEW_MAP.cmd` uses the new glass response by default. **K** compares against
the previous diffuse-only response; CLI `--legacy-glass` selects that comparison.
Camera-dependent transparent sorting remains enabled in both modes.

The inspected University awnings use `environment.reflective_trans`, family 13,
with alpha mode 2 and existing diffuse, lightmap, specular and environment
bindings. Their environment texture is a complete six-face 512x3072 payload,
not a missing reflection requiring invented art. The map contains 39 used
family-13/16 transparent materials in the inspection survey.

The previous viewer ignored the environment/specular bindings and family
response. It also drew all blended triangles in their stored order. Changes:

- Correct the lightmap sampler to clamp + bilinear + explicit mip 0, with
  anisotropy disabled. The existing recomp's scene.hlsl documents this exact
  canopy/awning failure: repeating anisotropic mip sampling pulls neighbouring
  atlas cells and the opposite page edge into a grazing-angle fetch, making
  one canopy bright and the other dark. This is a reference-backed sampler
  correction, not a guessed brightness multiplier.
- Expose family-13 environment/specular channels from the existing typed retail
  metadata. Only complete height=6*width environments are accepted; a legacy
  single face is never repeated into a fake cube. Shared cubes are deduplicated.
- Upload the six original faces as a Vulkan cube-compatible image, with face
  order/rows unchanged. Separate image layers generate independent mip chains;
  they no longer filter across the boundaries of a vertical face strip. The
  regular 2D texture path remains available for other bindings.
- Apply the existing reference's alpha-scaled lightmapped diffuse and
  alpha-squared output for families 13/16. Family 13 additionally consumes the
  original environment reflection, specular B mask and resolution-dependent
  mip bias. Glass back faces follow the stored two-sided bit. Legacy exact
  `environment.transparent` definitions with family 0 map to family 16.
- Stable far-to-near clip-W sorting of blended triangles each frame. Opaque
  depth is retained; transparent draws do not write depth. Each frame in flight
  has a separate coherent index buffer, rewritten only after its fence.

This is a partial response from the existing Rust retail reference, not a
complete native shader translation or a native draw-scheduler recovery. Original
normal-map/direct specular lighting, fog, HDR tone/exposure, original mip/filter
state and exact transparency ordering remain unresolved. Triangle-centre
sorting cannot solve every intersecting-surface case. Material classifications
and two-sided flags originate from the converted intermediate. Do not claim
Xbox visual parity or that every discrepancy in the supplied screenshot is fixed.

## Checks

Headless material tests cover complete-cube acceptance, shared-cube identity,
single-face rejection, independent two-sided metadata and view-dependent stable
transparent ordering, alongside the decal tests. Integrated Release and Debug
ctest suites pass. Strict MSVC warning settings remain in effect.

RTX 4070 Ti SUPER / Vulkan SDK 1.4.363.0: directly framed glass captures and a
76-frame resize/minimise/restore run (5 swapchain recreations) have zero Vulkan
validation messages. The final glass versus legacy response changes 15,396
pixels within the awning region of the same 1280x720 frame. Private evidence:
`private/glass-final.png`, `glass-surface-legacy.png`, `glass-final.log`,
`glass-resize.log`. The subsequent lightmap sampler correction also validates
cleanly (`glass-final-lightmaps.png` / `.log`); in that close view it changes
another 1,828 pixels. The rest of the viewer still uses basic diagnostic shading.
