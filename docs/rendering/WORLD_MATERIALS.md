# Original world pixel shaders and foliage coverage

2026-10-26. C++ renderer work; physics unchanged. RPCS3 screenshots supplied by
the user are a visual reference, not proof of Xbox render state.

## Implemented

The old world path loaded normal/specular textures but shaded most materials
with diffuse x lightmap and a generic tone curve. Nine original Xbox world PS
programs now execute through the existing ReXGlue/Xenia translation:

- defaultenvironment_defaultPS / baseenvironment_defaultPS
- decalenvironment_defaultPS / decalenvironment_tileable_defaultPS
- decalenvironment_simple_defaultPS / decalenvironment_simple_tileable_defaultPS
- alphatestdefaultenvironment_defaultPS
- baseenvironmentreflective_defaultPS / baseenvironmentreflective_simple_defaultPS

RECOVERED: equation bodies, literal float words, texture/constant names from the
owned shaders_final.big bundle. `tools/generate_world_shader.py` asserts exact
reverse substitution for every body, then writes ignored
`src/generated/world_native.glsl` and its private SHA256 proof JSON. No game ALU
is checked in. This is the same extraction boundary as the character adapter:
the translator's host alpha-test/render-target epilogue is replaced by the
renderer state, not presented as original game ALU.

RECOVERED data: `viewer/src/retail_world.cpp` resolves each original material
name through owned db.big. Its actual `effect` selects the supported program;
`m_params`, material_envattributes/default.g_envattributes[2], location sun and
per-mesh macro/detail parameters are read instead of adding highlight controls.
Original raw role bindings select diffuse, lightmap, normal, specular, decal,
detail, macrooverlay and full six-face reflection cubes. Partial/single-face
textures never become fabricated cubes. Unsupported effects or missing required
inputs retain the diagnostic renderer. University binds **6,108/8,546** materials;
2,438 remain on the diagnostic path, including foliage lighting/other families.

INFERRED input bridge: normalized authored sun -> g_vLightDir; authored default
exposure -> g_envattributes[2], multiplied by the explicit viewer exposure.
The default row's x is 1 here; native live auto-exposure has not been recovered.
`embeddedDecal` property presence selects its VS Boolean (upload writer pending).
Fog inputs are explicitly (0,0,0,1) until the original world frame producer is
wired. Character inputs and pixel equations are unchanged.

## Layout and coordinates

One 256-wide RGBA8 texture preserves float/u32 bits (packUnorm4x8), 48 words per
original map material. `SkateMaterial.native_world_params` is a HOST attachment,
not a file format change. `VisualMaterial` flag64 selects world PS; reserved[1]
holds the bank ID. Character bank rebasing remains separate.

Words0..3 m_params,4..7 envattributes2,8..11 sun;12..19 reserved fog inputs;
20 macroUVscale,21 detailUVscale,22 macroOpacity,23 embeddedDecal;
24 FNV1a32 program ID,31 schema marker;32..38 the seven 2D texture IDs above.
World and actor namespaces are tested together; a world bank is never read as
a character parameter strip by the vertex shader.

The converted package stores **binormal B** in its signed-byte frame. The HOST
vertex bridge recovers T=cross(B,N)*handedness and publishes N/T/B with the
original VS scalar outputs (macro/detail scales and opacity). It does not claim
native vertex fetch or full precision parity: conversion already normalized,
orthogonalized and quantized these streams. See RX2_WORLD.md.

Original baseenvironment_defaultVS publishes UV/LM,N,T,B,position,fog in o0..o5.
decalenvironment_defaultVS publishes decal UV in o5 and fog in o6; its position.w
is the embedded-decal selector. The initial integration mixed these slots,
creating colored terrain; the slots are corrected. The bad private capture is
retained only as diagnostic history, not a valid build.

The package flips UV V and texture rows. Native world ALU receives restored
original UVs; stored 2D asset fetches flip V and derivative Y at the resource
boundary. This matters for non-integer macrooverlay scales. Runtime CSM atlases
and cube fetches use separate wrappers and are not given a 2D asset-row flip.
CSM inputs come from the existing per-frame shadow block; J/K still control AO
and dynamic shadows.

## Foliage

REFERENCE / PROVISIONAL state, not recovered Skate 3 raster state:
Skate 2's apps/skate2-pc/src/gpu_renderer/simple_materials.wgsl foliage_colour
uses alpha >=30/255. Our package writer inferred >=0.5. The latter removes most
filtered pine foliage. Using the existing reference threshold restores canopies
in matched captures without changing geometry, textures or generated mips.
Both tree.default and animated.tree use that reference cutoff in presentation.
`--legacy-foliage` restores the package cutoff for comparison.

The original Skate 3 tree VS is passthrough, not billboard expansion. Its PS
returns diffuse alpha without a shader kill; exact raster alpha state is still
open. Skate 1's rewritten gameeffects.cpp contains other alpha references
(80/48), which were not treated as Skate 3 truth. TU3 preset debug-name searches
did not establish the tree state. Do not label30/255 as recovered TU3 evidence.
Original foliage mip chains, wind/LOD, native ViewDotLight lighting, MSAA and
blend/depth state remain to be recovered. No tree-normal lighting was invented.

## Build and validation

Regenerate with owned translated bundle before configuring/building:

```text
python -B tools/generate_world_shader.py OWNED_SHADER_MATH_BUNDLE src/generated/world_native.glsl
cmake --build build-vulkan-debug --config Release
ctest --test-dir build-vulkan-debug -C Release --output-on-failure
```

MSVC full Release build passed;43/43 CTest suites passed, rendering991 checks.
Nine real equation roundtrips pass. Independent world-only and character-only
fallback map.frag compile with glslc Vulkan1.3 -O -Werror and pass spirv-val.
Matched pine, ground and combined physical-skater captures exit cleanly with
zero Vulkan validation messages. Private captures:

- world-pines-final.png / world-pines-legacy.png (same camera, reference/package cutoff)
- world-ground-final.png / world-ground-legacy.png (same camera, native/diagnostic world)
- world-native-final-deck.png (final combined skater/world after UV bridge correction)

Map/deck/skater launchers use build-vulkan-debug Release. The viewer auto-detects
the sibling owned big folder; `--game-data DIR` overrides it. Default location is
university; choose the correct `--render-location KEY` for another world. Shader
and material default-technique selection is not a live Xbox frame capture.
`--legacy-world` disables native world PS for comparison.

## Remaining limits

Full raw RX2 vertex/mip path, sampler fetch/sign/swizzle/exponent state,
cube orientation/mip parity, live exposure/probes/fog, static world shadows,
foliage lighting/wind/state, water/sky and unsupported effects remain open.
The renderer is visibly darker with authored defaults than the old approximation;
do not raise an invented global constant to hide the missing frame exposure.
Current captures do not reproduce the exact RPCS3 camera or PS3 target pipeline.
Base media1488D4E4 versus update5C087C2C and post-loader signature warning remain.
Nothing here is hardware-verified Xbox parity.

## Follow-up (2026-10-26)

SKY_POSTFX.md supersedes the earlier9-program/6108-material checkpoint: now12
programs and7289/8547 materials including original sky and native foliage PS.
Frame output now has recovered1.41 final multiplier, reference exposure baseline
and data-driven bloom. Frozen wind and grading/exposure limitations remain.
