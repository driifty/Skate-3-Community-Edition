# Skater assets and first physics build

This workstream prepares a local CAS skater and board for the first physics
playtest. Game data and converted derivatives remain local; this repository
contains only readers, tools, and documentation.

## Current asset evidence

The selected first target is the game's stock male CAS skater. The renderer
must build it from the retail CAS catalogue, not a personal skater export. The
local extracted CAS folder contains retail model arenas, board/truck/wheel
parts, and the game's male animation database. The report tool can inventory
the resolved stock CAS recipe against extracted model assets:

```powershell
python tools/cas_asset_report.py <stock-cas-recipe.json> `
  --model-root <createacharacter/model/cas_db>
```

The retail `cac_edit_male.abin` database includes the `CAC_MALE` pose and
`CAS_STAND` plus several single-pose and standing clips. `CAS_STAND` advertises
30 frames; its associated hierarchy has 131 bones. A first local decode attempt
returned identity transforms, so clip decoding is not validated yet. The RX2
reader parses source CAS arena metadata; the renderer still needs to resolve
the stock CAS recipe, preserve per-vertex blend data, and apply the game's
skeleton palette.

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

1. Inventory the stock male CAS appearance and map each selected model/material
   to extracted retail assets. Keep recipe and source assets out of Git.
2. Decode the selected RX2 mesh declarations, skin weights and joint indices;
   select LODs and assemble the retail board.
3. Validate the 131-bone animation hierarchy and clip decoder against the
   stock CAS mesh, then add runtime skinning and animation blending.
4. Replace the prototype XInput movement with the game's input-to-physics path
   and connect the animated skater and board to the physics body snapshots.

## Recovery boundaries

- **RECOVERED:** retail CAS model arenas and the existing RX2 reader's arena
  structures.
- **OBSERVED:** the stock male animation database contains a 131-bone hierarchy
  and named standing clips. Frame decode and mesh-to-rig matching are not
  validated yet.
- **IMPLEMENTED:** RX2 arena metadata inspection. A separate GLB inventory
  utility remains available for development, but the default play launcher
  does not load a GLB or personal skater files.
- **NOT RECOVERED:** stock default appearance selection, CAS assembly, the
  correct board-to-skater pose, validated animation decode, runtime skinning,
  character/physics coupling, and a complete playable simulation.
- IDA may be used against the user's owned XEX and TU update to investigate
  these missing runtime contracts. Findings must cite addresses and remain
  labelled as observed, inferred, or unknown.
