# Retail board rendering in DeckLab

Historical V2 milestone. The wrong wheel/rear-truck axes reported afterward
are corrected by the V3 pose adapter in **BOARD_POSE_CONTROLS.md**, which also
documents current controls, shadow, export command and validation. Keep the V2
hashes below as historical evidence; they are not the current runtime bundle.
2026-10-29: the inside-out deck/wheel lighting and the S3SKTR07 authored
tangent/binormal bundle are covered in docs/rendering/CHARACTER_FRAMES.md
("Board frames").

2026-10-25. **RECOVERED assets; INFERRED diagnostic body binding.**
This adds owned Xbox board geometry to the existing seven-body diagnostic.
It does not change physics or claim native skeletal/shading parity.

## Source and extraction

`tools/retail_board_export.py` reuses the unchanged sibling Skate 3 reference's
`owned_game.big`, `rx2_skeleton` and `extract_default_skater` decoders, plus its
retail fallback selection/hash manifest. Python requires Pillow and NumPy.
It reads only explicitly supplied owned Xbox data. No RPCS3 paths are used.

```powershell
python tools/retail_board_export.py --reference-root "../skate 3 recomp" `
  --game-data "../skate 3 data/game/data" --output private/retail-board
```

The owned `miscload.big` fallback recipe is SHA-256 checked and parsed;
`assert_recipe` checks selection against the reference manifest. Three LOD0
models and their three diffuse textures are extracted from owned
`content/createacharacter.big` and checked individually against that manifest.
The full archive/update identity is not established by these per-entry checks.

| Component | Model ID | SHA-256 |
| --- | --- | --- |
| Deck | 0000157803e38811 | 83EF4A2DAAFF090DDA2DFC6E23876D5DB05AEA8389C1C8BE9950E60141E6F623 |
| Trucks | 0000157a03e38811 | 25BEE11C762E727ACE291424423EE9D3F5059D546822D8E1868FD38542874AAA |
| Wheels | 0000157c03e38811 | 6B1410C35219D7C70389F1596AB5849E3D4B51A8981B358EB11F9229BD1B65E5 |

All selected vertices have exactly one nonzero skin weight, exactly 1.0.
Non-rigid weights are rejected, not converted to guessed rigid ownership.
The 2620 original triangles are preserved, including 60 triangles spanning
root/baseplate and truck-hanger bones. Flattening indexed corners produces
7860 draw vertices, with authored positions, decoded normals and UVs.
Three diffuse textures use the existing checked Xbox decoder. No graphic
templates, normal/specular approximations or invented lighting are baked in.

## Space and body contract

The retail `Skateboard_Root` inverse-bind data resolves root translation to
Y=0.08899999409914017 metres with identity orientation. Subtract that authored
translation once to express geometry in board-root space, preserving units,
axes, scale and shape. No visual fitting offsets are used.

| RX2 bone name, case insensitive | Board body index / viewer stable ID |
| --- | --- |
| Right_WheelFront | 0 / 1 |
| Left_WheelFront | 1 / 2 |
| Right_WheelBack | 2 / 3 |
| Left_WheelBack | 3 / 4 |
| Truck_Front | 4 / 5 |
| Truck_Back | 5 / 6 |
| Skateboard_Root | 6 / 7 |

The wheel side/axle mapping agrees with reference `board.rs::BodyId` and
authored mesh positions. It is **not** inferred from the different animation
publication order in `skeleton_output/board.rs`.

The host builds inverse rest frames from its actual `BoardSettings` profile
and constructor records. Per vertex:

`world_position = body_snapshot * inverse_body_rest * board_root_bind_position`

The same rotation transforms normals (translation excluded). Baseplate
vertices assigned to root remain on the deck while hanger vertices follow
the appropriate truck. Cross-body triangles remain intact. The source mesh,
UVs, physics profiles and simulation state remain unchanged.

This direct rigid binding is a **diagnostic presentation**, not a port of
physical-pose worker 82DB993C..82DBA55C. That worker projects wheel spin and
applies truck tilt/compression/wobble through the animated skeleton. Raw
sphere body orientation need not equal the final retail wheel bone pose.
Do not claim exact retail wheel posing from this feature or repair apparent
pose differences by guessing new physics constraints/visual rotation clamps.

## Format, upload and controls

`S3SKTR02` retains the entire `S3SKTR01` layout, then appends exactly one
unsigned byte per vertex: body index 0..6. Reader rejects out-of-range,
truncated or trailing data. V1 remains supported with empty ownership.
The exporter also writes a private provenance report and selected raw/decoded
inputs. Runtime needs only `board.s3skater`.

The viewer owns CPU skinning over value-copy snapshots. A fenced host-coherent
vertex buffer per frame in flight receives only the 7860 board vertices;
the million-triangle map is not rewritten. GPU index offsets preserve the
existing visual-map material/texture namespace and topology. Existing shader
and legacy single-transform CAS paths are retained. Board diffuse shading is
the existing basic albedo presentation, without recovered character lighting,
reflections or board shadows.

`VIEW_DECK.cmd` automatically loads `private/retail-board/board.s3skater` for
the full-board profile. `H` toggles GP/contact overlay; `G` toggles reference
gizmos. Both overlays start hidden with the retail model. `--no-board-model`
deliberately restores GP-only display; `--wire-volumes` starts with overlay.
`--board-model PATH` selects another compatible export and errors on a missing
file or legacy free-deck profile. No physics fallback was introduced.

## Verification

MSVC 19.44, VS2022 x64, build directory `build-vulkan-debug`:

```powershell
cmake --build build-vulkan-debug --config Release --parallel 8
ctest --test-dir build-vulkan-debug -C Release --output-on-failure
cmake --build build-vulkan-debug --config Debug --target skate3_rendering_tests --parallel 8
ctest --test-dir build-vulkan-debug -C Debug -R '^rendering_scene$' --output-on-failure
```

- Release: **18/18 suites pass**, including the existing full-board smoke.
- Headless rendering: **909 checks**, Release and Debug. New checks exercise
  mixed-body triangles, independent transforms/normal rotation, retained UVs,
  source immutability, model vertex/index offsets, v1 compatibility and v2
  malformed ownership rejection.
- Board smoke: 1209 checks, 1200 ticks, four-wheel mask 15, body FNV64 still
  **907bd60540e0ba1c**. No physics source/profile changed.
- Two fresh exports byte-identical: SHA-256
  **aa5173b0ba5809b99883ff75d9d92dd080a9fa779b14f19bf6d9646263012acc**.
- University settled inspection: 1200 pre-steps, 30 presented frames,
  RTX 4070 Ti SUPER, **zero Vulkan validation messages**. Inspected private
  `retail-board-final.png`. Default launcher also passed six frames, zero
  validation messages, retail assets enabled automatically.
- Initial test fixture used C++ array assignment/comparison incorrectly;
  corrected before successful tests. Initial extraction rejected the 60
  cross-body triangles; resolved by preserving per-vertex ownership instead
  of splitting/dropping triangles. A direct smoke invocation used a wrong exe
  name; rerun correctly with `skate3_board_tests.exe --smoke private/board.s3deck`.

The prior base-XEX/TU3 media/signature warning remains: 1488D4E4 versus 5C087C2C.
Nothing here is hardware-verified Xbox parity.
