# Skater assets and first physics build

This workstream prepares a local CAS skater and board for the first physics
playtest. Game data and converted derivatives remain local; this repository
contains only readers, tools, and documentation.

## Current asset evidence

The selected target is the game's stock male CAS skater. The renderer preview
loads `private\default-cas-retail.s3skater`, assembled from the stock
`SavedRecipeFallbackMale` recipe and board/truck/wheel models extracted from the
original Xbox retail `miscload.big` and `createacharacter.big`. The recipe, all
10 model parts, and all 33 referenced textures passed SHA-256 checks against the
retail extraction manifest. That manifest was used as a selection and checking
aid; all game asset bytes came directly from the Xbox retail archives. This
bundle includes the skater and board in a static bind pose. It does not yet run
retail animations or recover the exact riding pose.

The report tool can inventory other stock CAS recipes against extracted assets:

```powershell
python tools/cas_asset_report.py <stock-cas-recipe.json> `
  --model-root <createacharacter/model/cas_db>
```

For the Xbox retail archive, `skate3_big_extract` can copy a named entry to a
local working directory for inspection:

```powershell
.\build-viewer\assets\Release\skate3_big_extract.exe `
  <createacharacter.big> `
  data/content/recipe/createacharacter/cas_db_xfd1ca62f_000.xml `
  work\stock_cas_catalogue.xml
```

The catalogue contains male CAS components marked `IsDefaultWearStyle` and
their LOD arena IDs (including base torso, arms, legs, pants, head, and hair).
It inventories default choices by component but does not provide one complete
assembled player recipe. Keep extracted catalogue and game data under ignored
local work directories.

The current male component candidates found in the catalogue are torso
`0x00000eb203e38811`, arms `0x00000dcc03e38811`, legs
`0x000010df03e38811`, head `0x00000ee803e38811`, inner shirt
`0x000010ba03e38811`, pants `0x00000e2003e38811`, and hair
`0x00000e0203e38811`. They are stock Xbox RX2 arenas extracted from the retail
BIG for inspection; they are not yet a validated assembled CAS appearance.

The retail `cac_edit_male.abin` database includes `CAC_MALE` and `CAS_STAND`
records; the observed `CAS_STAND` is 30 frames and its reported hierarchy has
131 bones. A first local decode attempt returned identity transforms, so this
path is not validated. The standalone inspector trace identifies a likely
adapter bug: clip data starts with an animation header before its parts-offset
table, while the inspector applies the pose table layout at the beginning of
clip data and reports zero parts. Do not use that output as decoded animation.

The Rust reference implementation provides a second data path from the
retail `OnBoard.abin` and `OffBoard.abin` banks. It checks their shared
eight-part hierarchy, validates per-clip channel counts, and decodes VBR clips
to a 131-bone pose. Its `private/skater.glb` is a rigged stock model with one
skin, 37 nodes, and no embedded animation clips; it is not a ready-to-play
animated export. This is useful decoder and hierarchy evidence, but the C++
renderer still needs its own validated clip decoder, stock CAS selection,
skinning path, and animation sampling before using those poses in game.

The RX2 reader parses source CAS arena metadata; the renderer still needs to
resolve the stock CAS recipe, preserve per-vertex blend data, and apply the
game's skeleton palette.

Inspect one extracted part with
`build-viewer\assets\Release\skate3_cas_inspect.exe <model.rx2>`; pass multiple
paths to compare LODs. The tool reports metadata only and writes no game data.

The `skate3_cas_inspect` tool parses local RX2 parts. The sampled arm, torso,
board, truck, and wheel each contain one mesh.
Their declarations all include packed blend indices and weights; the board is
also skinned. A single body-root transform is therefore not enough to pose the
complete asset. Runtime skinning and bone-palette inputs are required even for
the board assembly. `tools/cas_asset_report.py` inventories recipe references
without emitting asset bytes.

## First-playable milestone

1. Keep retail source data and generated bundles local in ignored `private/` and
   `work/` directories; never commit or push them.
2. Add a native runtime rig/skinning path so the static bundled pose can follow
   decoded retail animation clips.
3. Validate the default riding pose and board-to-foot transform against retail
   animation data, then replace the current preview placement with the recovered
   transform if the source data supports it.
4. Replace the prototype XInput movement with the game's input-to-physics path
   and connect the animated skater and board to the physics body snapshots.

## Recovery boundaries

- **RECOVERED:** retail CAS model arenas and the existing RX2 reader's arena
  structures.
- **OBSERVED:** the stock male CAS database contains `CAS_STAND` (30 frames);
  the Rust OnBoard/OffBoard banks share an eight-part, 131-bone hierarchy.
  The C++ frame decoder and mesh-to-rig matching are not validated yet.
- **IMPLEMENTED:** RX2 arena metadata inspection, retail fallback recipe/model/
  texture hash verification, and a local static CAS-plus-board preview bundle.
  The play launcher loads that bundle for `.skate` maps by default. It does not
  load personal skater files.
- **NOT RECOVERED:** exact retail riding pose, validated C++ animation decode,
  runtime skinning, character/physics coupling, and a complete playable simulation.
- IDA may be used against the user's owned XEX and TU update to investigate
  these missing runtime contracts. Findings must cite addresses and remain
  labelled as observed, inferred, or unknown.
