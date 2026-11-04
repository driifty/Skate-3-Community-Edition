# Back-face culling (TU3 rasterizer state) — 2026-11-04

Game: Skate 3 Xbox 360 TU3 (`sk83_tu3.xex`; the base-XEX/TU3 identity/signature warning still applies). Evidence from a private
copy of the partial-symbol IDA database (`research/private/tu3/symbols/sk83_tu3-cull.i64`, scripts and dumps in
`research/private/tu3/symbols/cull/`). Function names marked "S2 match" in that database come from another build and may be wrong;
the addresses and the code are what count here.

## 1. Where TU3 sets the cull mode (RECOVERED)

- `renderengine::Device::SetState(const RasterizerState*)` **82A7BB98** writes `state+4 & 7` straight into the low three bits of
  the Xenos `PA_SU_SC_MODE_CNTL` (bit 0 cull front, bit 1 cull back, bit 2 front face = CW). `RasterizerState::Initialize`
  (82A78658) copies `Parameters+4` (`cullmode`) unchanged; the `Parameters` constructor (827E0370) defaults it to 2
  (`D3DCULL_CW`). The current state is cached in `dword_83085368`.
- Every world, character and shadow draw sets it through the generated effect-pass apply **82CA5C60** (vtable slot 3 of each
  effect pass class): pass+88 depth-stencil, pass+92 blend, **pass+96 rasterizer**, then pixel shader. It is reached from the
  pass bind 82CA5DF0, which the scene loop (`SceneRenderView` sort-key render 827FAF50) and the CSM caster loop (827FC8E8) call per
  mesh. Nothing between the technique selection and the draw (82795AD8) touches the rasterizer: the scene loop's per-key callback
  is followed by a cache reset that forces the pass state to be applied again. There is **no per-material or per-mesh cull flag**.
- The pass's state pointers are filled by each effect's generated `SetTechnique(technique, pass)` function (vtable slot 2; 87 of
  them, 82CAA0F8 .. 82CF4F58, one per effect; e.g. 82CAA0F8 = advertisement). The technique key is the **FNV-1 32-bit hash of the
  technique name** (`default` 0x2EA8FB98, `shadow` 0xBB34865D, `heatmap` 0x15285ABB, `skatepark` 0x935F85F9, `ghost` 0xEFCD14BE,
  `nis` 0x1E7BA14D, `foreground` 0xDE8E9032, `highlight` 0xBD398D6F, `simple` 0x723AA6E7, `occlusion` 0x0AF62540; matches by
  hashing the names, same hash as the shadow parameter names in SHADOWS.md).
- The only effect rasterizer states are the five built in `Sk8ProgramStateFactory` (82CF5A10, 82CF7B60..82CF7DE0):

  | Global | `cullmode` raw | Meaning on Xenos | This renderer (CCW front, Y-flipped projection) |
  |---|---|---|---|
  | 830782DC | 4 | no culling (front = CW) | `VK_CULL_MODE_NONE` |
  | 830782E0 | 5 | cull front, front = CW: removes CW triangles (= `D3DCULL_CW`) | `VK_CULL_MODE_BACK_BIT` |
  | 830782E4 | 4 | no culling (fonts, godray) | `VK_CULL_MODE_NONE` |
  | 830782E8 | 4 | no culling (park alpha-test passes) | `VK_CULL_MODE_NONE` |
  | 830782EC | 6 | cull back, front = CW: removes CCW triangles (= `D3DCULL_CCW`) | `VK_CULL_MODE_FRONT_BIT` |

  All five keep fill solid, zero depth bias and the same remaining fields; only `cullmode` differs between them.

## 2. Per effect (RECOVERED; `cull/cull_table.txt`, `cull/techs.json`)

`default` technique, pass 0 unless stated. CW = raw 5 (cull back faces), CCW = raw 6 (cull front faces), none = raw 4.

- **CW**: advertisement, alphatestdefaultenvironment, baseenvironment, baseenvironmentreflective(_simple), baseincandescent,
  baseterrain, building_* (3), decal2environment, decalenvironment(_simple, _tileable, _simple_tileable), decalterrain,
  defaultenvironment, environmentdiffuse, environmentparkdecal / diffuse / water / wateralpha, flowingwater(alpha), ocean,
  oceanreflection, proxyworld, scrollincandescent, sky, transparentbaseenvironmentreflective, transparentdefaultenvironment,
  transparentenvironment, transparentenvironmentreflective, transparentincandescent, videoscreen, water, wateralpha,
  WorldShadow, ZPrePass; every character effect (cac_alpha, cac_cloth(_ropa), cac_face, cacstamp_*, character_skin,
  defaultcharacter(_light, _ropa), defaulthom, defaultlivingworld), dynamicobject, vehicle, vehicle_glass, vehiclelight,
  godrayspotlight.
- **none**: tree, treeanimate, vertexanimate (animated.default / flag), trafficlight_one / _two, crowdimposter,
  environmentparkalphatest, alphatestdynamicobject, livingworld_stamp (pedestrians), glare, godray, irprobe, lionREC, minimap,
  occlusionPass, vp6, and the 2D / post effects.
- **Hair** (cac_hair, cac_hair_ropa, defaulthair, defaulthair_ropa): pass 0 **CCW**, pass 1 **CW**, pass 2 **CW** (pass 2 has its
  own depth/blend states, 8307DDAC/8307DEA4).
- **`shadow` technique** (the CSM caster loop 827FC8E8 switches every caster to it, then back): **CCW** for every character effect,
  hair, dynamicobject, vehicle(s), defaultlivingworld, livingworld_stamp, videoscreen; none for alphatestdynamicobject /
  environmentparkalphatest.

Attribulator material → effect (`private/mission-data/collections.jsonl`, `effect` field with parent inheritance) → cull is in
`cull/material_cull.tsv`. For the world: every `environment.*`, `environmentsimple.*` (**including `environmentsimple.alphatest`**,
the fence / grille material), `terrain.*`, `incandescent.*`, `water.*`, `ocean.*`, `proxyworld`, `advertisement`, `building.*`,
`sky.*`, `basic.default`, `environmentpark.decal/diffuse`, `godray.spotlight`, `vehicle.*`, `dynamicobject.default` cull; `tree.default`,
`animated.*`, `trafficlight.*`, `environmentpark.alphatest`, `dynamicobject.alphatest`, `glare`, `godray.default` do not.
`model_default` (1 University, 8 AGPark, 2 SanitariumDLC meshes) has no `material_model` collection: unresolved, left unculled.

So the Rust writer's "two-sided for flag 4 (tree/alphatest)" (`render_flags & 4`) is only half right: TU3 draws trees and animated
foliage two-sided, but culls `environmentsimple.alphatest`.

## 3. Winding mapping (INFERRED from RECOVERED pieces, confirmed on the data)

- Xenos raw 5 removes triangles that are clockwise in window space (y down), i.e. it keeps counter-clockwise ones, like
  `D3DCULL_CW`. In this renderer the projection flips Y and `VK_FRONT_FACE_COUNTER_CLOCKWISE` keeps triangles that are CCW as
  seen on screen (COORDINATES.md), so raw 5 = `VK_CULL_MODE_BACK_BIT` and raw 6 = `VK_CULL_MODE_FRONT_BIT`, provided the converted
  geometry is not mirrored relative to TU3 (it is not: "LANDSHARKS MEGAPARK" and the other signs read left to right).
- Data check (scratch tool over the converted maps): of the triangles that now cull, 99.6% (University) to 100% (MegaPark) wind
  counter-clockwise around their own vertex normals, i.e. front = facing the camera, as raw 5 = BACK requires. The rest (0.02-0.4%)
  are TU3's winding too: the converter (`map_writer.py`) writes the faces as extracted and flips them only for mirrored instances.
- Cross-check: the hair passes the renderer already draws (FRONT then BACK, reference-derived, HAIR_COVERAGE.md) are exactly
  TU3's pass 0 (raw 6) and pass 1 (raw 5) under this mapping.
- Shadow atlas: the caster matrices negate clip y so atlas row 0 holds clip y = +1 as on Xenos (`shadows.hpp`), so window winding
  in the atlas matches TU3 and the `shadow` technique's raw 6 is `VK_CULL_MODE_FRONT_BIT` with the default CCW front face.

## 4. What culls in the converted maps (2026-11-04, scratch tool `cullstats` in the session scratchpad)

| Map | Opaque triangles | Culled | Two-sided (what) |
|---|---|---|---|
| University | 1,638,333 | 71.5% | tree.default 441k, animated.tree 26k, model_default 1 |
| DownTown | 1,833,227 | 83.0% | tree.default 234k, animated.tree 76k, animated.flag, trafficlight.one/two |
| Industrial | 828,848 | 92.2% | tree.default 45k, animated.tree 19k |
| MegaPark (Stadium) | 13,846 | 100% | none |
| SanitariumDLC | 593,077 | 71.5% | animated.tree 100k, tree.default 69k, model_default 8 |
| DLC_DW_MegaCompund | 424,615 | 69.8% | tree.default 124k, animated.tree 4k |
| AGPark | 615,776 | 80.1% | tree.default 87k, animated.tree 36k, model_default 13 |

All blended map triangles belong to culled materials (glass, water.alpha, incandescent.transparent ...).

**Alpha-tested environment cards.** `environmentsimple.alphatest` (fences, grilles, and in SanitariumDLC some leaf cards of the
`0xD422B0ED19E28129` trees) culls in TU3. Its cards have no reversed twin triangles in any map (SanitariumDLC 0 of 55,809,
University 6 of 28,515, DownTown 0 of 16,382), while other materials keep theirs (SanitariumDLC environment.default 1,225,
tree.default 1,570), so the converter did not strip them: TU3's data is single-sided there and TU3 does not draw those cards from
behind. Seen from behind they now disappear here too; that is the one visible effect of the change (SanitariumDLC spawn view,
~1,250 px of leaves). The user chose to keep TU3's behaviour (2026-11-04: "Keep TU3 culling"): no host two-sided exception.

**Coincident opposite-facing twins.** Some closed slabs and cards (DLC_DW_MegaCompund plaza materials 604 / 625, MegaPark banners
82 / 33 / 22, AGPark 332 / 326) hold both faces as separate triangles, each with its own lightmap bake. TU3's depth states for the
environment pass (8307DDA0) and the tree pass (8307DDA8) are `D3DCMP_LESSEQUAL` (RECOVERED, 82CF5A10), so a coplanar tie goes to the
later draw, as with this renderer's reverse-Z `GREATER_OR_EQUAL`. Culling is what hides the underside for the culled effects: the
Hawaiian Dream plaza and the MegaPark banners are fixed by this change. AGPark's pairs are `tree.default` (two-sided), so their winner
is TU3's sort-key draw order, which is not reproduced (open).

## 5. Implementation (2026-11-04)

- `visual_material_flags::culls_back` (bit 10) from `retail_material_culls_back(attribulator name)` for map materials (the
  collections whose effect uses state 830782E0, section 2), and for skater / board materials named `Retail_<slot>` that are not hair
  (every character.* effect culls). Living-world bundles (`<slot>:<type>`, `vehicle_*`) stay unculled: their recipe type ->
  collection mapping is not recovered (pedestrians' `livingworld_stamp` is unculled in TU3, vehicles cull).
- The map's opaque triangles are grouped: culled ones first, then two-sided, each in source order (`build_visual_map`), so the map
  is two draws. `cull_runs` splits each opaque range where the flag changes; the opaque pipeline takes `VK_DYNAMIC_STATE_CULL_MODE`
  and each run sets BACK or NONE. The sorted blend draw stays unculled and `map.frag` discards back faces of `culls_back` materials
  (same image; it replaces the old glass-only rule keyed on render flag 4).
- Hair keeps its two passes (TU3 pass 0 raw 6 = FRONT, pass 1 raw 5 = BACK); TU3's third hair pass (raw 5, depth 8307DDAC /
  blend 8307DEA4) is not drawn.
- Shadow casters: `VK_CULL_MODE_FRONT_BIT` (the `shadow` technique's raw 6).

Results (screenshots, GPU time, regression) are in HANDOFF.md "Back-face culling".
