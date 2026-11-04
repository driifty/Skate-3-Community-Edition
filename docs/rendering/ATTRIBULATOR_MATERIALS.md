# Skate 3 (X360, TU3) world materials: Attribulator, shaders, decals, render state

Status: research notes only, written 2026-10-24. Nothing here is implemented. No visual parity is claimed.
Read `VISUAL_ASSETS.md` first; it defines the path prefixes used below (`[RS]`, `[UTT]`, `[VME]`,
`[BIG]`, `[S3R]`, `[SK1]`) and the labels RECOVERED / PARTIAL / INFERRED.

How this was gathered: `db.big`, `shaders_final.big` and one University `cPres_*.xsf` were read
**in memory only**, using the existing readers (`[BIG]big.py`, `[RS]tools/asset_pipeline/vlt.py`,
`[VME]skate3_streams.py`), with throwaway scripts in `%TEMP%\claude\attrib-research\`. No asset
bytes were written to disk. The TU3 string addresses come from `[RS].local/tu3-reference/tu3-mapped.bin`
(base 0x82000000, sha256 `740f1780…`). They are **string locations only**. No code xrefs have been followed yet.

Extra label used here:
- **RECOVERED (data)**: read from the original database or shader archive and cross-checked against a second
  original source, such as VLT collection names against `shaders_final.big` entry names, or RX2 names against VLT keys.

## 1. The Attribulator (AttribSys / VLT) database

### 1.1 Container (RECOVERED)
- `data/big/db.big` is an EB BIG v3 archive with 1530 entries. Almost all are `data/db/challenge_*` / `progressionbanks` vaults.
  The renderer needs only `data/db/skaterschema.{bin,vlt,opt}` and `data/db/skatercollections.{bin,vlt,opt}`
  (vlt: 29,472 and 1,233,808 bytes; bin: 153,832 and 1,009,256 bytes).
- `skaterschema_summaryreport.txt` and `skatercollections_summaryreport.txt` in the same archive are identical
  plain-text lists, one line per collection: `/<class>.class/<collection>.xml` (6930 lines, 320 classes).
  **They are the best name source**: class and collection names hash to the 64-bit keys in the vault, so
  most class and key hashes can be resolved without guessing.
- Layout per `[RS]tools/asset_pipeline/vlt.py` (GPL-3.0; it cites NFSTools/VaultLib, MIT, "ModernBase"):
  - The `.vlt` is a chunk stream of `{u32 tag, u32 size}` (`vlt.py:82-90`). `PtrN` (0x5074724E) is a
    relocation table of 16-byte entries `{u32 offset, u16 kind, u16 index, u64 dest}`. Kind 2 switches
    the target (index 0 = vlt, otherwise bin), kind 1 zeroes and kind 3 writes `dest`, kind 0 ends (`:96-106`).
    `ExpN` (0x4578704E) is the export table `{u64 count}` + 24-byte `{u64 id, u64 type, u32 size, u32 offset}`
    (`:107-110`). `EndC` (0x456E6443) ends the stream.
  - Export type 0x2A7895AC4A876152 = class: `{u64 key, u32 reserve, u32 fieldCount, u32 defs, u32 staticSize,
    u32 static, u32 layout}`. Field definitions are 24 bytes in the schema `.bin`: `{u64 key, u64 typeHash, u16 offset,
    u16 size, u16 maxCount, u8 flags, u8 alignLog2}` (`:122-129`). Flags: bit0 array, bit1 stored in the layout
    blob, bit2 present in collections (INFERRED meaning of bit2).
  - Export type 0xAD303B8F42B3307E = collection: `{u64 key, u64 class, u64 parent, u32 reserve, u32 pad, u32 count,
    u16 nTypes, u16 typesLen, u32 layout, u32 pad}`, then `typesLen*8` bytes, then 16-byte entries
    `{u64 field, u32 ptrOrInline, u16 typeIndex, u8 nodeFlags, u8 entryFlags}` (`:132-169`). Values of 4 bytes or
    less are inline. Layout fields come from `layout + field.offset` in the collections `.bin`.
  - Arrays: `{u16 capacity, u16 count, u16 stride, u16 pad}`, then elements each aligned to `1<<alignLog2`
    (`:46-65`). `Text` is a pointer to a NUL-terminated string in the `.bin` after relocation.
  - Inheritance: a collection's `parent` key names another collection of the same class. Fields resolve
    child-first (`[RS]tools/asset_pipeline/environment.py:21-34`).
- **Endianness**: all vault data is big-endian (`vlt.py:43-44`).
- **Hash**: Bob Jenkins **lookup8 64-bit hash** (golden-ratio constant 0x9E3779B97F4A7C13) with EA's seed
  a = b = 0xABCDEF0011223344. Input is ASCII, read as **little-endian** 64-bit words, 24 bytes per round.
  The length is added to c, and the tail bytes 16..23 go into c shifted up by 8 bits (`vlt.py:14-36`;
  Rust twin `[RS]crates/skate-data/src/attrib_hash.rs:1-30`). Empty string = 0. Checks: `hash("material_environment")`
  = 0x88245DDD94D531C5, `hash("pass")` = 0xB5E0212194EE9D8D, `hash("m_params")` = 0xF483C92D9C0B4131.
- Existing consumers: `vlt.convert` → JSON (`asset_exports.py:24` → `assets/private/stock/skater-collections.json`),
  read by `[RS]crates/skate-data/src/collections.rs:79-170`. World-material use is limited to `m_params` of
  `material_{water,ocean,incandescent}` (`render_parameters.py:16-33`) and `material_sky/fog` (`environment.py:48-99`).
  Character tools resolve `AttribulatorMaterialName` "a.b" as class `material_a`, collection `b`
  (`customiser_lighting.py:17-23`, `character_lighting.py:24-30`). **No existing tool interprets the world material
  classes beyond `m_params`.** `vlt.py` keeps `tSamplerState` elements only as hex, and no code reads `effect`,
  the `pass` reference or `material_envattributes`.

### 1.2 Name to class mapping (RECOVERED (data))
`AttribulatorMaterialName` `"<family>.<variant>"` → class `material_<family>`, collection `<variant>`.
All 22 distinct names in University resolve this way, except `model_default` (1 mesh). For example,
`environmentsimple.alphatest` → `material_environmentsimple.alphatest`, and `animated.tree` → `material_animated.tree`.
`material_namemap.default` (field `mapping`, an array of 103 `tStringCouple` = two text pointers) maps legacy
names (`model_tree`, `model_environmentmap`, ...) to `class.collection` names. TU3 holds adjacent strings
`"material_"` @0x8219D610, `"effect"` @0x8219D61C, `"VertexParam"` @0x8219D628, `"PixelParam"` @0x8219D634,
`"_night"` @0x8219D64C, and fallback pairs `material_character/default`, `material_dynamicobject/default`,
`material_environment/default` (@0x8219D654..0x8219D6A8). INFERRED: this is the material-binding code's string pool,
with an "environment default" fallback for unknown names and a `_night` variant suffix. It needs xref RE.

### 1.3 Material classes and fields (RECOVERED (data) unless noted)
All world material classes share one schema shape (from the class definitions):

| Field (hash) | Name | Type | Meaning |
|---|---|---|---|
| 0x255FA851573D3BCF | unknown, "pass" ref | `Attrib::RefSpec` (24 B: class u64, key u64, u64 0) | always → class `pass`: the **render bucket** |
| 0x2DD8D97EFF11667E | `effect` (hash match) | `EA::Reflection::Text` | **shader program base name** in `shaders_final.big` |
| 0xF483C92D9C0B4131 | `m_params` | array of `Attrib::Types::Vector4` (max 1..4 by class) | pixel-shader constant `m_params` (c10 per the fence note) |
| 0xE9ED0542C91552D5 | unknown, "samplers" | array (max 16) of `Sk8::ShaderSystem::tSamplerState`, 20 B | per-sampler state, keyed by sampler name |
| 0xC11A5DA4074C3F70 | `exposure` (hash match) | `Float` | equals `m_params[0].y` in every row seen (1.0, 0.35, 0.45, 0.25) |
| 0x9EED641788F92C46 | unknown | `Float` | incandescent only. Equals `m_params[0].x` (0.5 / 0.75 / 0) |
| 0x8C36C5B7D3FDB377 | unknown | `Float` | tree / trafficlight schema only. Not set in data |

`tSamplerState` (20 B): `{u32 namePtr → "i_diffuse"|"i_normal"|..., f32, u32, u32, u32}`. Observed values:
`(0.0, 1, 4, 0)` for every environment sampler; `(-1.0, 2, 2, 0x01000000)` for ocean normals;
`(-1.0, 5, 7, 0)` for water normals; `(0.0, 1, 0, 0x01000000)` for the ocean env cube. TU3 debug strings list the
fields of the runtime sampler object: `samplerState->mipmaplodbias` @0x82065064, `->anisotropybias` @0x82065080,
then `packedstate.packed.{addressU,addressV,addressW,clamppolicy,mipfilter,…,minfilter,magfilter,…,maxanisotropy,
maxmiplevel,minmiplevel,srgbtexture}`. INFERRED: word1 = mip LOD bias (−1.0 fits), word2..3 = filter / max-anisotropy
codes, word4 = packed flags. **The bit mapping needs TU3 RE.** Address mode (clamp vs wrap) is not visibly encoded here.

Class rows that matter for the world (`effect` / pass / `m_params[0..]`, samplers):

| Collection | effect | pass | m_params | samplers |
|---|---|---|---|---|
| environment.default | baseenvironment | default | (0.4,1,0,0) | diffuse normal detail macrooverlay specular |
| environment.reflective | baseenvironmentreflective | default | same | + environment |
| environment.reflective_simple (parent reflective) | baseenvironmentreflective_simple | default | inherited | inherited |
| environment.reflective_trans | transparentenvironmentreflective | **alpha** | same | 6 incl. environment |
| environment.transparent | transparentenvironment | **alpha** | same | diffuse specular environment |
| environment.decal | decalenvironment | default | same | decal detail diffuse macrooverlay normal specular environment |
| environment.decal2 | decal2environment | default | same | + decal2 |
| environment.decal_tileable | decalenvironment_tileable | default | same | as decal |
| environment.decal_simple / decal_tileable_simple | decalenvironment_simple / decalenvironment_simple_tileable | default | inherited | inherited |
| environmentsimple.default / diffuse | defaultenvironment / environmentdiffuse | default | (0.4,1,0,0) | 1 |
| environmentsimple.alphatest | alphatestdefaultenvironment | **alpha** (not alphatest) | same | 1 |
| environmentsimple.background | environmentdiffuse | sky | same | 1 |
| tree.default | tree | alphatest | (0,1,0,0) | 1 |
| animated.tree / shrub | treeanimate | animated | 3 rows: (0,1,0,.025),(10,10,10,.025),(1,2,4,.025) | — |
| terrain.default / decal | baseterrain / decalterrain | default | (0.4,1,0,0),(8,.04,8,−.1) | 5 / 6 |
| advertisement.default | advertisement | default | (0.4,0.35,0,0) | 1 |
| incandescent.default / backlit / backlituvscroll / videoscreen / transparent | baseincandescent / baseincandescent / scrollincandescent / videoscreen / transparentincandescent | default ×4 / alpha | (0.5,1),(0.75,1),(0.75,.25),(0,.25),(0.5,1) | 1 |
| proxyworld.default | proxyworld | proxy | (0,0.45,0,0),0,0 | — |
| ocean.default / reflection | ocean / oceanreflection | default / alpha | 3 rows each | normal normal2 environment |
| water.default/skatepark/flowing (+ alpha variants) | water / environmentparkwater / flowingwater (+alpha) | default (flowing: **null ref**) / alpha | 4 rows | normal normal2 / diffuse normal |

`pass` class (`B5E0212194EE9D8D`): field `GUID` (0x8D15D435BDD3DD6C, hash match, Int32) = bucket id, plus `Test` (float, unused)
and a `tViewportData` on `pass.root`. Values: occlusion 1, alphatest 1, animated 2, default 3, lowlod 3, highlod 3,
decal 4, decal2 5, proxy 6, sky 7, livingworld 8, character 9, characterhair 10, characteralpha 11, alpha 12, onthetop 12,
ribbon 13. **`pass.decal`/`pass.decal2` are referenced by no material collection.** The meaning of the id (draw-list index
vs. state preset) is INFERRED. Blend, depth and cull state are **not** fields of `pass` or of any material class.

`render_technique` (default 0, onthetop 0, shadow 1, ghost 2) and `rendering_shaderlist.default` (63 effect base names)
list techniques and preloaded shaders.

`material_envattributes.default`, field 0x07F4E5C0E8844716 = **`g_envattributes`** (hash match; also the name of a
pixel-shader constant used by 111 programs; TU3 string pair `material_envattributes`/`g_envattributes` @0x821A0390/0x821A03A8),
7 × Vector4: `(0.05,0.09,0.13,0.1) (0,0,0,0) (1,0,0.05,0.1) (0.58,0.62,0.39,290) (0.7,0.6,0.5,10) (-0.14,0.5,0.9,1.5)
(0,0.3,4,0.65)`, plus 3 unnamed floats (0.1, 0.05, 0.1). Cross-check: row 0 xyz is the "shadow floor" and row 5 xyz is the
"pseudo-light" that the Rust/S3R ports hard-code (`[RS]crates/skate-game/src/retail_world.wgsl:297`,
`docs/hails-additions/32-transparent-fences.md` ALU 36..38, 30..42). INFERRED: the specular tint (2.1,1.8,1.5) in
`retail_world.wgsl:249,301` equals 3 × row 4 xyz (0.7,0.6,0.5). Row semantics beyond these are unknown until the PS
microcode is read with its constant table.

## 2. RX2 per-mesh parameters and the shader link

### 2.1 Record format (RECOVERED (data) for type tags; the vendor parser is PARTIAL)
Each 32-byte record of the 0x00EB0005 table (read in memory from University `cPres` cells, 14 tables, 189 materials):
`w0` name offset, **`w1` value type**, `w2..w3` = 0xDEADBEEF/0xDEADC0DE (uninitialised filler), `w4..w5` value,
`w6` string offset, `w7` 0.
- `w1 = 0xFFFF`: reference/string. `w4:w5` = 64-bit id (texture GUID, or the `Name` GUID). `w6` points to the name string.
- `w1 = 0x20000`: **float constant**. The f32 sits at +0x10 and `w6` = 0.
`[UTT]mdl_parser/parser.py:399-405` hard-codes the float names instead of using `w1`, so it **loses `embeddedDecal`
(f32 1.0 on decal materials), `gamePlayDesignate` and incandescent `exposure`** (stored as `""` in WMET and `.skate`).
A C++ reader must switch on `w1`.

### 2.2 Distinct names (University; counts = meshes)
- Identity: `Name` (8546; GUID + long mangled name), `AttribulatorMaterialName` (8546; 22 values).
- Textures (w1 = 0xFFFF): `diffuse` 8520, `lightmap` 8522 (`lightpage_[…]` pages), `normal` 6164, `specular` 6154,
  `detail` 2688 (a detail *normal*: `default_normal`, `detail_normal_pitted`…), `macrooverlay` 2689, `transparent` 2157
  (often the same texture as diffuse), `environment` 1945 (cubes: `default_cubemap`, `reflection_crisp/blurred`),
  `decal` 1650, `noise` 148 (animated.tree), `normal2` 26 (water).
- Floats (w1 = 0x20000): `detailNormalUVScale` (8/10/12/14…), `macroOverlayUVScale` (0.3/0.6/0.7),
  `macroOverlayOpacity` (1.0/0.6/0.4/0.3), `embeddedDecal` (1.0), `uAnimationSpeed` 0.25 / `vAnimationSpeed` 0.0,
  `exposure` (incandescent), `gamePlayDesignate` (rare).
- The University shader mix is environmentsimple.default 3011, environment.default 1208, tree.default 1032,
  environmentsimple.alphatest 938, environment.decal 677, decal_tileable 585, decal_tileable_simple 307,
  environmentsimple.diffuse 210, reflective 194, animated.tree 148, and others ≤ 81.

### 2.3 How names select programs (RECOVERED (data))
- `shaders_final.big`: 392 entries under `data/render/shaders/final/`, 261 `.fpo` (magic 0x102A1100) and 131 `.vpo`
  (0x102A1101). Name = **`<effect>_<technique><PS|VS>`**. Techniques seen: `default` (PS+VS for every effect),
  `heatmap`, `skatepark`, `shadow`, `ghost`, `foreground`, `highlight`, `simple`, `nis`, `dmo`.
- Chain: RX2 `AttribulatorMaterialName` → VLT `material_<f>.<v>` → `effect` → `<effect>_defaultPS/.VS`.
  **All 86 material collections that set `effect` have a matching `_defaultPS`.** For example, `environment.decal_tileable_simple`
  → `decalenvironment_simple_tileable_default{PS,VS}`. Some programs exist with no material referencing them
  (`transparentbaseenvironmentreflective_*`).
- Each program embeds its constant/sampler table names (D3DX-style, with a `.updb` path and `ps_3_0`/`vs_3_0`).
  For example `baseenvironment_defaultPS` lists `i_diffuse i_normal i_detail i_macrooverlay i_specular i_lightmap m_params
  g_envattributes g_vLightDir g_vViewPos CSM_Mat_Row0..2 g_CSMBlurBias shadowAtlasBlurred`, and `decalenvironment_defaultVS`
  lists `i_detailNormalUVScale i_embeddedDecal i_macroOverlayOpacity i_macroOverlayUVScale g_FogColour g_FogK1 g_matVP`.
- **Binding rule (RECOVERED by name match; register mapping still needs parsing):** RX2 texture channel `X` → sampler `i_X`;
  RX2 float `X` → constant `i_X` in the VS or PS; VLT `m_params` → `m_params`; `material_envattributes` → `g_envattributes`.
  Engine-global constants are `g_*`. The VLT sampler list names exactly the `i_*` samplers of the PS, except `i_lightmap`,
  which is not in the list (the lightmap is engine-bound, INFERRED). Register numbers can be read from each program's
  constant table. That is format work, not RE.

## 3. Decals

- **Embedded, single-pass (RECOVERED (data)):** environment decals are not separate geometry. The decal is the
  `decal` texture channel of the same mesh, sampled with the decal UV (zw of the primary TEXCOORD, `[VME]retail_lightmap_uv.py:69-128`),
  inside the `decalenvironment*` program. Evidence: the `i_embeddedDecal` VS constant (= RX2 float `embeddedDecal`, 1.0),
  the `i_decal` sampler in the PS, and the VLT bucket `pass.default` for every `material_environment.decal*` collection.
  `pass.decal`/`decal2` exist but nothing references them. A Z-prepass exists (`ZPrePass_defaultVS` with `g_xbox2ZBias`,
  the only program using that constant; TU3 strings `RenderZPrePass` @0x821A0324 and `Environment Render` @0x821A0334).
  Embedded decals therefore need **no depth bias and no draw ordering**.
- Variants: `decal` (clamped decal UV per the Rust choice), `decal_tileable` (repeat), `_simple` (no detail/macro, sampler list
  inherited), `decal2` (second `i_decal2` layer; not seen in University), `terrain.decal`, `environmentpark.decal`
  (create-a-park; m_params.x 0.1). Exact blend math (premultiplied, alpha source, squared) needs the PS microcode.
- Graffiti/user decals: no separate decal mesh type was found in the RX2 type list (`VISUAL_ASSETS.md` §1.3). Character/CAC
  stamps (`cacstamp_*`, `i_decal`, `i_customGraphic`) are a separate system. Runtime projected decals: UNKNOWN.
- What the Rust renderer does (GPL; INFERRED behaviour):
  - Families 3 (`environment.decal*`, incl. `decal2`/`decal_simple`) and 4 (`decal_tileable*`) by name prefix
    (`[RS]tools/asset_pipeline/retail_material.py:10-13`). Flags 16/32 (`:62-65`).
  - Decal UV in the COLOR attribute (`[RS]crates/skate-game/src/skate_world.rs:224-227`), uv set 2. Clamp unless the shader
    is `decal_tileable` (`[RS]tools/asset_pipeline/map_writer.py:202-203`). Family 3 forces clamp
    (`[RS]crates/skate-game/src/retail_render.rs:996`).
  - Blend in the same pass: `d = mix(d, art.rgb², art.a * p.decal.x)` (`retail_world.wgsl:268`), where `p.decal.x` is a
    **hand-tuned 0.35 for texture names containing grime/grunge/stain/…** (`retail_render.rs:574-592`, comment: "explicit visual
    tuning choice, not a recovered native material constant"). Not retail.
- `.skate` v13+ `depth_layer` (u32 0..3): **written only as a function of the inferred alpha mode**:
  `3 if alpha_mode==2 else 1 if alpha_mode==1 else 0` (`map_writer.py:196`). The value 2 is never written. The reader validates ≤3
  (`[RS]crates/skate-data/src/skate_map.rs:474-480`), and **nothing in the Rust renderer consumes it**. It is not a decal layer.
  Ignore it.

## 4. Render state per material

| State | Retail source | Status | What the Rust pipeline uses |
|---|---|---|---|
| Bucket / sort | VLT `pass` ref → `pass.GUID` | RECOVERED (data); meaning INFERRED | none (Bevy opaque/blend phases) |
| Blend on/off | engine-side state per pass (no data field). `pass.alpha` covers transparent, reflective_trans, environmentsimple.alphatest, water alpha | INFERRED | `alpha_mode` from name list + `transparent` channel (`[VME]prepare_hawaiian_dream.py:45-48,346-355`) |
| Alpha test + ref | TU3 render-state object has `alphatestenable`/`alphafunc`/`alpharef` (strings @0x82065A8C/0x82065AA8/0x82065AC0) | value UNKNOWN | ALPHAREF 30/255 (`retail_render.rs:47-48`), copied from `[S3R]scene.hlsl` (unlicensed reimplementation, not data). Cutoff 0.5 in manifest (`prepare_hawaiian_dream.py:378`) |
| Cull mode | per effect / technique / pass, not per material: generated `SetTechnique` sets pass+96 to one of five `RasterizerState`s (82CF5A10) | **RECOVERED (2026-11-04, research/CULLING.md)**: world effects cull back faces except tree / treeanimate / vertexanimate / trafficlight / park alpha test; `environmentsimple.alphatest` culls | back-face, two-sided for flag 4 (tree/alphatest) (`retail_render.rs:419-423`, `retail_material.py:55-59`): half wrong, TU3 culls alphatest environment |
| Z write / func | `depthStencilState->zwriteenable/zfunc` @0x82065F14/0x82065CB4 | UNKNOWN | Bevy defaults per phase |
| Depth bias | `rasterizerState->depthbias/slopescaledepthbias` @0x8206631C/0x82066338; `g_xbox2ZBias` only in ZPrePass VS | UNKNOWN; not needed for embedded decals | none |
| Sampler address / filter | VLT `tSamplerState` (partially decoded) + engine | PARTIAL | clamp rules by role name (`map_writer.py:202-203`; `retail_render.rs:964-976`) |
| Output alpha formula | PS microcode (e.g. `transparentenvironment` writes `diffuse.a²`) | RECOVERED for family 16 only (`32-transparent-fences.md`) | per-family WGSL |

Notes: the transparent/alpha classification in `[VME]` is a name list (`ALPHA_BLEND_SHADERS`). The VLT pass references are
the data-driven replacement. Note that VLT puts `environmentsimple.alphatest` in **pass.alpha**, not pass.alphatest, while
tree.default is in pass.alphatest. The actual blend/test state for these buckets must come from TU3.

## 5. Recommended C++ model and staged plan

### 5.1 `RetailMaterial` (fields to keep)
```cpp
struct SamplerBinding {                 // one per i_<role>
  std::string role;                     // "diffuse", "decal", ... (RX2 channel name; sampler = "i_"+role)
  uint64_t    textureGuid;              // RX2 w4:w5 (0 = none)
  uint32_t    textureIndex;             // resolved GPU texture
  uint8_t     uvSet;                    // 0 uv0, 1 lightmap uv, 2 decal uv (zw of TEXCOORD0)
  // From VLT tSamplerState once decoded; until then: provenance-tagged defaults
  float       mipLodBias = 0.f;  uint32_t rawFilter = 0, rawAniso = 0, rawFlags = 0;
  bool        clampU = false, clampV = false; Provenance addressSource;  // DATA | INFERRED
};
struct RetailMaterial {
  uint64_t meshGuid; uint32_t handle; int32_t group;        // RX2 binding chain
  std::string attribName;                                   // "environment.decal_tileable"
  uint64_t vltClass, vltKey;                                // lookup8(material_<f>), lookup8(<v>)
  std::string effect;                                       // VLT: "decalenvironment_tileable"
  uint64_t passKey; int32_t passId;                         // VLT pass ref + pass.GUID
  std::vector<std::array<float,4>> mParams;                 // VLT m_params (inherited)
  float exposure;                                           // VLT, == mParams[0].y
  std::vector<SamplerBinding> samplers;
  std::vector<std::pair<std::string,float>> floatParams;    // RX2 w1==0x20000 -> constant "i_"+name
  std::vector<std::pair<std::string,std::string>> stringParams; // remaining RX2 refs/strings, for diagnostics
  RenderStateKey state;  Provenance stateSource;            // blend/test/ref/cull/zwrite/bias; INFERRED until TU3 RE
};
```
Globals per frame: `g_envattributes[7]` from `material_envattributes.default`, fog/sun/exposure (see `VISUAL_ASSETS.md` §1.7).
Shader selection key: `(effect, technique)` → `<effect>_<technique>{PS,VS}`. Keep the family enum only as a debugging aid.

### 5.2 Stage A: from `.skate` retail blocks (today)
Available: GUID/handle/group, `shader` (= attribName), role bindings with uv set and clamp (clamp is **INFERRED**:
`map_writer.py:202-203`), raw params (but `embeddedDecal`/`exposure` are blank strings; restore `embeddedDecal`=1.0 for
`environment.decal*`, labelled INFERRED), and provenance (`asset_id`, `mesh_index`, `source_offsets`). Ignore `family`,
`render flags`, `alpha_mode`, `alpha_cutoff`, `depth_layer` and the PBR placeholders, or show them as INFERRED only.
The 10 University VLT rows above can ship as a small checked-in table of **facts** (names, effect strings, pass ids, m_params)
until Stage B lands. They are EA data values, so keep them private like other converted data.

### 5.3 Stage B: native `db.big` VLT reader
Implement BIG v3 (+chunkref), the VLT chunk/PtrN/ExpN/class/collection/array layout and lookup8 from §1.1 (clean-room from these
facts; do not translate `vlt.py`). Seed the name table from the summary reports. Resolve inheritance. Produce `effect`, pass,
`m_params`, samplers, `exposure`, `g_envattributes`, `material_namemap`. Cross-checks: every University attribName resolves; every
`effect` has `_defaultPS`; `m_params` equals `render-parameters.json` for water/ocean/incandescent; `hash("pass")` == 0xB5E0212194EE9D8D.
Also fix the RX2 record reader to switch on `w1`.

### 5.4 Stage C: shader archive and TU3 RE
1. Parse the `.fpo/.vpo` header and constant table (register index per `i_*`/`m_params`/`g_*` name). This is format work, and the Skate 2
   magic is the same (`[VME]extract_skate2_shader_ucode.py`).
2. TU3 RE targets (only string anchors are known, with no code addresses yet). Material binder: xrefs to `"material_"` 0x8219D610,
   `"effect"` 0x8219D61C, `"VertexParam"`/`"PixelParam"` 0x8219D628/0x8219D634, `"_night"` 0x8219D64C. Envattributes upload:
   0x821A0390/0x821A03A8. Pass → state presets: find the readers of `pass.GUID`, and the state-object validators that own the
   `blendState->alpharef` 0x82065AC0, `rasterizerState->cullmode` 0x82066300, `->depthbias` 0x8206631C,
   `depthStencilState->zwriteenable` 0x82065F14 and `samplerState->*` 0x82065064.. strings (each string appears 4×, at
   0x82065xxx/0x82067xxx/0x82068xxx; pick the copy with xrefs). Goals: decode `tSamplerState`, get per-pass
   blend/test/ref/cull/zwrite/bias, confirm the ALPHAREF value, and learn the `_night` behaviour.
3. Microcode for blend math, per program (as done for `transparentenvironment_defaultPS`), with `g_envattributes` row meanings.

### 5.5 Licensing
- `[RS]` (GPL-3.0): `vlt.py`, `environment.py`, `render_parameters.py`, `map_writer.py`, `retail_material.py`, the Rust crates and WGSL.
  Porting them is allowed with attribution because this project is GPL-3.0. Prefer reimplementing from the format facts above.
  Do **not** port the WGSL decal/stain tuning or the family table as "retail".
- `[UTT]`/`[VME]` MIT: port with the notice. `[S3R]` has no license: the ALPHAREF 30 claim comes from there, so read it, never copy it,
  and confirm it from TU3. `[SK1]`: do not use.
- Lookup8 is Bob Jenkins' public-domain hash. VaultLib (MIT) is the upstream layout reference.

## 6. Open questions
- Meaning of `pass.GUID` ids and of the shared values (alphatest = occlusion = 1, alpha = onthetop = 12).
- `tSamplerState` bit layout; where wrap/clamp per role comes from (sampler state vs. engine).
- Why `environmentsimple.alphatest` is in pass.alpha; whether it blends, alpha-tests, or both.
- Field names for 0x255F…, 0xE9ED…, 0x9EED…, 0x8C36…; `g_envattributes` rows 1–4 and 6; the 3 extra envattributes floats.
- `_night` material variants (no `*_night` collections exist in `skatercollections`; the suffix may target textures or lightmaps).
- `model_default` fallback handling (1 University mesh), and `material_water.flowing` with a null pass ref.
