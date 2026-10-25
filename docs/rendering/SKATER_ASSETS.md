# Skater assets and first physics build

This workstream prepares a local CAS skater and board for the first physics
playtest. Game data and converted derivatives remain local; this repository
contains only readers, tools, and documentation.

## Current asset evidence

The selected first target is the default male CAS recipe. The local recipe
inventory reports 11 categories and 22 model LOD references, including
`SkateBoard`, `SkateTruck`, and `SkateWheel`. The extracted CAS folder currently
has the board, truck, wheel, and most clothing model arenas, but is missing both
hair model references and three hair textures. The report tool accepts any
recipe and extracted CAS root so these gaps can be checked again after assets
are prepared:

```powershell
python tools/cas_asset_report.py <recipe.json> `
  --model-root <createacharacter/model/cas_db> `
  --glb <assembled-skater.glb>
```

The local GLB preview contains 14 mesh primitives, one 65-joint skin, and no
animation clips. Seven primitives carry `JOINTS_0` and `WEIGHTS_0`; seven
unskinned primitives form the static preview. `tools/glb_to_skater.py` exports
those static meshes, UVs, base-colour textures, and alpha modes into an ignored
`private/default-cas.s3skater` bundle. The viewer loads it and follows body ID
2 in the XInput playtest. It does not include the board. The RX2 reader in
`assets/` parses source CAS arena metadata, but the renderer still needs a
skinning path to use those animated retail parts.

Inspect one extracted part with
`build-viewer\assets\Release\skate3_cas_inspect.exe <model.rx2>`; pass multiple
paths to compare LODs. The tool reports metadata only and writes no game data.

The new `skate3_cas_inspect` tool successfully parses the selected local RX2
parts. The sampled arm, torso, board, truck, and wheel each contain one mesh.
Their declarations all include packed blend indices and weights; the board is
also skinned. A single body-root transform is therefore not enough to pose the
complete asset. Runtime skinning and bone-palette inputs are required even for
the board assembly. `tools/cas_asset_report.py` inventories the recipe and the
optional GLB preview without emitting asset bytes.

## First-playable milestone

1. **Done for preview:** export the static GLB CAS meshes and textures to a
   private runtime bundle; the renderer binds them to stable body ID 2. The
   XInput playtest launches with this character when the local GLB is present.
2. Complete the CAS manifest, resolve missing hair references, select one LOD
   per part, and export the board assembly. Keep recipe and source assets out
   of Git.
3. Add runtime skinning with the recovered skeleton/bind palette, then recover
   or obtain a suitable idle pose/animation. The current static preview follows
   body translation and rotation but does not articulate.
4. Build the physics host around the physics owner's published body/snapshot
   contract. The current rendering checkout has a diagnostic viewer and body
   snapshots, while the project evidence ledger still says that the native
   controller and complete body/contact simulation are unfinished; it is not
   yet a playable build.

## Recovery boundaries

- **RECOVERED:** the selected local recipe's model/texture references and the
  existing RX2 reader's arena structures.
- **OBSERVED:** the external GLB's mesh, skin, and animation inventory. It is
  not stored in this repository.
- **IMPLEMENTED:** local static GLB preview conversion and renderer loading;
  generated bundle is ignored under `private/` and contains no source-control
  asset bytes.
- **NOT RECOVERED:** complete CAS assembly, the correct board-to-skater pose,
  idle animation, runtime skinning, character/physics coupling, and a complete
  playable simulation.
- IDA may be used against the user's owned XEX and TU update to investigate
  these missing runtime contracts. Findings must cite addresses and remain
  labelled as observed, inferred, or unknown.
