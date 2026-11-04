# World decal, alpha coverage and water fixes

2026-10-27. Renderer work only; physics belongs to Drifty and was not changed.

## Matched screenshot fixes

Non-tileable native decal fetches incorrectly used the repeat sampler. The
original decalenvironment vertex program publishes a separate o5 decal UV;
some University decal triangles intentionally span far outside [0,1]. Repeating
those coordinates produced the repeated triangular stair stains in the user's
screenshot. Non-tileable decal programs now use a separate clamp-to-edge,
trilinear/aniso sampler. Tileable decal programs retain repeat. This preserves
the translated shader equations. Address mode is INFERRED from the existing
original material/reference distinction; the complete native sampler writer
is still unresolved. No polygon offset or geometry removal was added.

Matched captures: private/stairs-central-native.png (before),
private/stairs-decal-clamped.png (fixed). Camera:
`--camera 260,90,-455,-0.45,-0.7 --render-res native --size 1000,750`.

The problematic spherical shrubs are environmentsimple.alphatest, not tree.
Their native program had been rejected by the bridge's four-texture requirement,
although it needs only diffuse and lightmap. It now runs, with the original
VS outputs o1=world position and o2=fog. environmentdiffuse uses the same layout
and is now supported too. The guessed package cutoff0.5 is replaced with the
existing30/255 reference policy for these materials, as already used for trees.
That cutoff is PROVISIONAL S3 raster state, supported by the Skate2 shader/state
reference, not a recovered Xbox360 S3 state. --legacy-foliage restores0.5 for
both families. Native alpha is tested after native gradient texture fetches;
terminating lanes before those fetches was also incorrect.

Matched far captures: private/shrub-far-native.png (before),
private/shrub-native-alpha-fixed.png (fixed). Camera:
`--camera 300,90,-292,-2.8,-1.15 --render-res native --size 1000,750`.
The large black centres are gone and distant shrubs retain leaf/flower coverage.
Original texture mips and exact S3 sampler/raster state remain unresolved;
they were not replaced with invented mip clamps, extra AO or LOD geometry.

## Omitted vertex frames

The read-only Rust exporter prepare_hawaiian_dream.py limits original frame
extraction to environment.default/decal/reflective. It omits environmentsimple.*.
The C++ tool skate3_world_frames reads original RX2 declarations and buffers,
recovers SHORT4 normal/handedness and HEND3 tangent, and matches converted
vertices by material/source identity, position, base UV and lightmap UV.
University result:561,308 vertex patches from3,017 meshes;0 unmatched keys;
78,128 ambiguous vertex keys are explicitly left unchanged. Unsupported SHORT2
layouts are reported. No ambiguous source frame is guessed.

This is a separate real input correction; it did NOT by itself fix the stair
stains. The clamp fix above resolved that visible issue.

Output private/University.s3frames uses S3FRAME2, source vertex count and a64-bit
FNV-1a geometry fingerprint, then indexed N/quantized-B/handedness records.
The loader validates every record, fingerprint and file size before mutation.
UVs, positions and indices are unchanged. Quantized B remains a HOST bridge;
this does not claim full-precision native vertex fetch parity.

Regenerate once into a new private filename:

```powershell
build-vulkan-debug/viewer/assets/Release/skate3_world_frames.exe "OWNED/game/data" "MAP/University.skate" private/University.s3frames
```

DLC worlds live in shared DLC archives next to mission streams with the same bare
cell names (and two worlds per archive in play_/creator_00000000.big), so name the
archive and the world stream directory; WorldArchive then reads only that directory
(WorldStreamLocation in rx2_world.hpp). The output name must be the .skate's internal
map name, which the viewer uses (viewer/src/retail_world.cpp):

```powershell
skate3_world_frames.exe --archive "<DLC>/20CA648716CBD7F24D85E9314A3532F9CC158D4F45/play_00000000.big" --stream DIST_AGPark private/maps/AGPark.skate private/AGPark.s3frames
```

## Original water programs

The adapter now runs water_defaultPS and flowingwater_defaultPS, not a new
water approximation. All four original Attribulator m_params rows, original
normal/normal2, diffuse/specular/lightmap and complete reflection cube are wired.
Missing required resources keep a material on the existing diagnostic path.
The shared bank is now64words/material (schemaS3W2): word25 selects simple VS
layout, roles32..40 add normal2; extra m_params rows occupy48..59. Regenerate
world_native.glsl whenever using this source; the old48word shader is incompatible.
The frame uniform adds seven PCA rows and time; dynamic stride increases to512.

The untouched Skate2 reference supplied the table-search lead. Every one of
its810 float words matches the owned Skate3 TU3 image byte-for-byte:

- PCAMean:TU3 VA830118D8,360bytes, SHA256
  61bf7349e54e80728f1ea090738445f14a45f62de7891a1b2e445c2f1f8cedac.
- PCA weights:TU3 VA83011A40,2880bytes, SHA256
  5dff5c61a6f9a4fcb002d9d808a653309660229d9efc94fe4c468355ba7efb58.

The public tools/prepare_retail_water.py verifies these hashes before writing
private/retail-water.s3water. Nothing game-derived is checked into source.
Runtime scales the original table floats by1/255. Scheduling follows the
Skate2 Update reference (strict >1/30, subtract once, uint16 frame counter,
modulo30); its transfer to TU3 and the HOST presentation clock are INFERRED.
This is not a recovered native TU3 scheduling/displacement implementation.

```powershell
python -B tools/prepare_retail_water.py OWNED-TU3-mapped.bin private/retail-water.s3water
```

University enables7 water materials. Pool/flowing animation captures:
private/water-pool-native-early.png and water-pool-native-later.png (3/90frames,
zero Vulkan validation messages). Camera442,73,-306,0.65,-0.5.
Original pixel equations include their reflection and wave response. Exact
native sampler/fetch swizzles, fog, render-state selection, water interaction
and native update scheduling remain open; no hardware-parity claim.

## Checks and sharing

MSVC Release build:build-vulkan-debug. All43 CTest suites pass; shader equation
roundtrips15/15 exact. 995 rendering checks,1492 asset checks(including20 new frame-sidecar checks),
and5 synthetic bundle tests pass. Added frame-sidecar transactional rejection
tests and shrub/cube-binding regressions. Final physical-skater/menu4xMSAA
smoke test:5frames,zero validation messages;8444/8547 materials native.
World-only glslc Vulkan1.3 -O -Werror + spirv-val pass. Both new sidecars are optional inputs in the
private bundle workflow. The old shared317MB ZIP corresponds to the previous
pushed source; do not pair it with this new64word shader without regeneration.
The user approved publishing these source changes after testing. Resolve Git
HEAD/HANDOFF.md for their publication checkpoint. The base-XEX/TU3 identity/signature warning remains unresolved;
none of this is Xbox hardware verified.
