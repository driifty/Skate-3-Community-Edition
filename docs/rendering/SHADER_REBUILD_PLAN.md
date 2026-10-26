# Rebuilding the Skate 3 shaders: plan

Goal: run the **original** TU3 shaders, translated from the user's own
`shaders_final.big` to SPIR-V, with material inputs bound by name from the
Attribulator database and the map's RX2/`.skate` materials. Hand-written
approximations (the current `map.frag`) are stand-ins until each family is
translated, and are always labelled as such.

Background research: [ATTRIBULATOR_MATERIALS.md](ATTRIBULATOR_MATERIALS.md)
(database, material → effect, decals, render state) and
[SHADER_RECOVERY.md](SHADER_RECOVERY.md) (shader objects, translator, draw-time
contract). Both cite file:line evidence.

## How a material becomes a draw (target design)

1. **Mesh material** (RX2 / `.skate` retail block, `assets/skate_map.*`):
   `AttribulatorMaterialName` (e.g. `environment.decal`), texture per role
   (`diffuse`, `decal`, `lightmap`, ...), and raw float params
   (`macroOverlayUVScale`, ...).
2. **Attribulator** (`db.big` → `skatercollections` VLT, `assets/attrib_vlt.*`):
   `material_<a>` / `<b>` gives the `effect` (e.g. `decalenvironment`), the
   `pass` bucket (default 3, alphatest 1, alpha 12, ...), `m_params` rows and
   sampler states. Globals such as `material_envattributes` give `g_envattributes`.
3. **Programs** (`shaders_final.big`, `assets/xenos_shader.*`):
   `<effect>_<technique>VS/PS`. Each program's constant table names every
   input, so binding is by name:

   | Constant | Source |
   |---|---|
   | `i_<role>` sampler | the mesh's texture for that role |
   | `i_<param>` float4 | the mesh's raw param (RX2 float record) |
   | `m_params` | Attribulator material row(s) |
   | `g_*` | per-frame globals: camera, fog, sun, CSM, envattributes |
   | literals (definition table) | from the program itself |

4. **Translation** (vendored ReXGlue/Xenia translator, BSD-3): patch the
   placeholder vertex fetches from the mesh's vertex declaration, translate
   locally to SPIR-V, and cache in a git-ignored user directory.
5. **Draw**: the translator's descriptor contract (guest-memory SSBO for
   vertices, float/bool/fetch constant UBOs, texture fetch constants built
   from RX2 texture info). Pipeline state (blend, depth, cull, write mask) comes
   from the pass bucket and the TU3 render-state tables.

## Status

| Stage | State |
|---|---|
| `.skate` retail material blocks decoded (roles, params, shader name) | **done** |
| BIG v3 / RefPack / chunkref reader (`assets/big_archive.*`) | **done**; 392 shader programs, 1,530 db entries |
| Xbox shader object parser: header, CTAB, literals, descriptor, CF walk, fetch list | **done**; all 392 real programs parse; counts match research (3,042 constants, 835 samplers, 131/131 VS with placeholder fetches, 0 sampler mismatches) |
| Attribulator VLT reader + material resolution (`assets/attrib_vlt.*`) | **done**; byte-identical to vlt.py over all 6,849 collections; 21/22 University names resolve (`model_default` has no entry; `water.flowing` has a null pass ref) |
| `skate3_shader_inspect`: material → effect → program → per-constant source | **done**; every University material finds `<effect>_defaultVS/PS`; all texture roles and `m_params` bind by name; open: frame globals (`g_*`), CSM shadow inputs, and `i_embeddedDecal` (lost by the RX2 float bug) |
| Fix RX2 float params read as "" (`embeddedDecal`, `exposure`): the vendor parser ignores the record type word | todo: native RX2 reader |
| Vendor the translator into `third_party/rexglue_shader/` (BSD-3 + NOTICE, shims for runtime deps) | **done**; see TRANSLATOR.md |
| Read actual compiled math with CTAB names, native listings and GLSL | **done**; tools/shader_math.py, all392programs; see SHADER_MATH.md |
| Vertex-fetch patcher from RX2 vertex declarations | next; validate against patched microcode dumped by the recomp |
| First original shader on screen: `baseenvironment_default` on one University district | next |
| All world families, then sky, water/ocean, trees, decals, shadows, post-FX | later |
| Render state per pass (blend / alpha ref / cull / z / bias), sampler-state bits, frame globals | needs TU3 RE (string anchors in ATTRIBULATOR_MATERIALS.md section 4) |
| Validation against the recomp in emulated mode (`skate3_native_render=false`): per-draw, then 1280x720 frame diffs | later; required before any parity claim |

## Rules

- Never commit or redistribute game bytes: `.fpo`/`.vpo`, microcode, translated
  SPIR-V, disassembly, captures. Everything derives locally from the user's own
  disc.
- No code from Skate3Recomp (no licence) or the Skate 1 source (EA,
  unlicensed). The Rust engine (GPL-3.0) and the MIT tools may be ported with
  attribution. ReXGlue/Xenia (BSD-3) keeps its notices verbatim.
- Shading values hard-coded by other ports (e.g. the Rust pseudo-light) are
  replaced by their database source (`g_envattributes`) or flagged INFERRED.
- Native high resolution means every pass renders at that size (translator
  resolution scale or matching `ndc_*`), never an upscaled 720p image.
