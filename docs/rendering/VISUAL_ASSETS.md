# Skate 3 (X360, TU3) visual map assets: loading research

Status: research notes only, written 2026-10-24. Nothing here is implemented in this repository.
This file claims **no visual parity**. It records what other projects parse and what they
approximate, so that a C++20/Vulkan renderer can be planned. It is not legal advice.

## 0. Sources and path prefixes

| Prefix | Path | License as found |
|---|---|---|
| `[RS]` | `G:\Skate 3 recomp\skate 3 recomp\` (Rust/Bevy engine) | `LICENSE` = GPL-3.0 (whole repo, except vendored dirs below) |
| `[UTT]` | `[RS]tools/vendor/utt/` (`rx2_parser.py`, `mdl_parser/`) | MIT, "Copyright (c) 2026 duckyinnit" (`[UTT]LICENSE`). `rx2_parser.py:3-5` says it is a reimplementation of the Noesis plugin `mdl_EA_SKATE_4_7_0.py` (Beedy / GHFear / tuukkas); that plugin's license was not checked |
| `[VME]` | `[RS]tools/vendor/university/tools/vanilla_map_extraction/tools/` | MIT, "Skate 3 Custom Engine Layer contributors" (`[RS]tools/vendor/university/LICENSE-PROJECT.md`). It covers project-owned additions only |
| `[BIG]` | `[RS]tools/owned_game/` (`big.py`, `refpack.py`) | Adapted from the MIT tooling above (`NOTICE.md`) |
| `[S3R]` | `G:\skate3recomp-2.0.2\skate3recomp-2.0.2\` (Skate3Recomp 2.0.2 source; the same shader files are under `[RS].local/reference-skate3recomp/`) | **No license file found**. Only `README.md` exists at top level, and it states no license |
| `[REX]` | `[RS].local/reference-rexglue/` | BSD-3-Clause (Tom Clay), with portions from Xenia |
| `[SK1]` | `G:\Skate 3 recomp\skate 1 codebase\` | No license. It contains original EA HLSL (`Skate 1 Shaders/Source/xbox2/*.psh,*.vsh`) and partial EA C++ source |
| disc | `G:\Skate_3\data\` | EA game data, owned by the user |
| install | `G:\skate3rust-...\data\installations\e0da52f972fb4090b1d3b81b43e274c7\` | Converted output of the GPL tools above. It contains EA data |

`G:\Skate3Recomp-Windows` is binaries only (`skate3.exe`, `rexruntime.dll`).

Status labels used below:
- **RECOVERED**: a reference parser reads the item from original disc bytes with structural
  validation, and a cross-check exists (for example `verify_university_*.py` in `[VME]`, Rust tests, or
  a disassembly note).
- **PARTIAL**: original bytes are parsed, but part of the data is dropped or guessed.
- **INFERRED**: a heuristic, a default, or a port of someone else's reimplementation. It is not read from data.

## 1. Original on-disc chain for one district

### 1.1 Archives (RECOVERED)
- `data/content/worldDIST_<Name>.big`: 10 districts. The first bytes were checked here: `45 42 00 03` = "EB"
  BIG v3. Parser: `[BIG]big.py:96-130` (magic 0x4542, version 3, 48-byte header, 16- or 20-byte
  entries, alignment shift, name/directory tables). Entries can be compressed (`big.py:21`, chunkref).
- A read-only listing of `worldDIST_University.big` gives 647 entries: 635 `.xsf`, 3 each of `.xst/.xmm/.xsm/.xss`,
  under `data/content/world/stream/DIST_University/`.
- `data/content/proxy<Dist>_100_Proxy.big`: low-LOD "proxy" streams (`cPres_*_high_proxy.xsf`).
  **The Rust pipeline does not use them.** `install.py` never opens them.
- `data/big/miscload.big`: sky dome and sky texture RX2s (`[RS]tools/asset_pipeline/sky.py:50-70`).
- `data/big/db.big`: the attribute database `skaterschema.{bin,vlt}` / `skatercollections.{bin,vlt}`
  (`sky.py:106-111`). It holds the world, render-location, fog, sky, exposure and water/ocean/incandescent
  parameter rows.
- `data/big/shaders_final.big`: the original compiled Xenos shaders (`.fpo`/`.vpo`). The Rust project only
  *disassembled* them for reference (`[RS]docs/hails-additions/32-transparent-fences.md:33-49`).
  No loader consumes them. `[VME]extract_skate2_shader_ucode.py` is for Skate 2 (FPO magic
  0x102A1100, VPO magic 0x102A1101, RefPack-wrapped).
- `data/content/worlddmo.big`: movable props (DMO). This is out of scope here, see `[RS]tools/asset_pipeline/dynamic_props.py`.

### 1.2 Stream tables (RECOVERED), `[VME]skate3_streams.py`
- `<DIST>_{Pres,Sim,Tex}.xst` = **ATOC v3** (`:53-84`): a 24-byte header, count at +16, and 64-byte
  big-endian records. Each record holds asset id u64 @0, processor id @8, total size @12, header size @16,
  alignment @20, GPU size @32 and asset type @36. Types: 0x1 simulation, 0x4 model, 0x1000 texture (`:19-21`).
- `c{Pres,Sim,Tex}_<x>_<z>_high.xsf` = **SFIL** cell files (`:209-334`): first-asset offset @16, then per asset
  id u64, stored size, header size and stride. The payload is either raw or a CPU section plus a GPU section
  (a table of 11 u32 at +128, data at +208). The compression is **RefPack 0x10FB** (`:87-165`). Cells repeat
  shared assets. `load_district_stream` (`:347-394`) **merges all cells into one flat set** and checks
  that duplicate copies are identical.
- Smaller parks have no `cTex_*.xsf`. Their textures sit in the Pres stream (`[RS]tools/asset_pipeline/install.py:279`).
- `.xmm/.xsm/.xss`: **not parsed by anything found**. They probably hold streaming or cell metadata (UNKNOWN).
  Cell names encode a grid position (`cPres_-350_-1050_high`). That is INFERRED from file names only.

### 1.3 RX2 (RenderWare 4 arena, Xbox 360) container (RECOVERED)
- Magic `\x89RW4xb2` (`[UTT]rx2_parser.py:31`). File count @0x20, TOC offset @0x30, data base
  ("header size") @0x44, arena type @0x58 (`rx2_parser.py:197-228`; `[UTT]mdl_parser/parser.py:126-200`).
  Data is **big-endian**.
- 24-byte TOC records: five i32 values plus a type u32 @+20. Buffer resources are paired: the preceding
  record or block holds offset and size (`rx2_parser.py:100-125`, `parser.py:178-210`).
- Type IDs used: 0x000200E8 texture, 0x000200E9 mesh info (vertex declaration), 0x000200EA vertex buffer,
  0x000200EB index buffer, 0x00EB0005 material, 0x00EB000B external references, 0x00EB0023 mesh
  descriptor, 0x00EB0066 material import, 0x00EB0024 irradiance data, 0x00EB0019 named volumes
  (`rx2_parser.py:45-52`, `[VME]prepare_hawaiian_dream.py:68-72`, `[RS]tools/asset_pipeline/irradiance.py:15`).
  The PS3 `.psg` variant (`\x89RW4ps3`) is also handled by `mdl_parser`. It is not needed for X360.

### 1.4 Meshes, vertex formats, indices
- RECOVERED: the mesh layout is 16-byte Xenos vertex-declaration records (offset u32, an 8-byte type/usage field,
  u32), followed by a stride byte (`parser.py:415-490`). Semantics are classified by exact descriptor bytes
  (`parser.py:526-559`): position float32/float16/uint16/int16 x3 at offset 0, and uv1 in several encodings.
- RECOVERED: indices are a **u16 big-endian triangle list**. The count is read at info+32 (X360). There is no strip
  decoding (`parser.py:632-679`). Out-of-range triangles are dropped with a warning.
- RECOVERED (`[VME]retail_lightmap_uv.py`): the second TEXCOORD (by usage index, `:43-66`) is the lightmap UV.
  Formats: SHORT2/4 /32767, FLOAT16, FLOAT32 (`:130-200`). For `environment.*` layouts the signed
  SHORT4 holds the lightmap UV in xy and the normal's xy in zw. The sign of y gives normal z, and the sign of x gives
  tangent handedness. The usage-6 PACKED 11:11:10 attribute is the authored tangent (`:203-343`).
  Decal UV = zw of the primary TEXCOORD (`:69-128`).
- PARTIAL: descriptors that are not recognised are kept only as hex in the manifest, so **no vertex colour is decoded**.
  Whether world meshes carry one is UNKNOWN. int16/uint16 positions are read raw with no
  dequantisation scale (`parser.py:526-545`), which is unverified for world data. For meshes without the
  retail frame, normals are **computed from faces** (`parser.py:811-830`). That is INFERRED.

### 1.5 Materials (RECOVERED binding, INFERRED classification)
- The 0x00EB0005 material table has an 8-u32 header and 32-byte parameter records. A kind string sits at
  `section+v[0]`, and values are parsed by `parser.py:355`. A material group starts at each `Name` parameter
  (`prepare_hawaiian_dream.py:144-164`).
- Binding chain (`prepare_hawaiian_dream.py:175-333`): the `Name` GUID (record words 4..5), then the
  0x00EB000B external-reference entry (24 bytes: guid hi/lo, type 0x00EB0066, handle), then the
  0x00EB0023 mesh descriptor with its handle at +0x24. It is checked against the mesh count.
- Recorded per mesh: `AttribulatorMaterialName` (the shader, e.g. `environment.default`), texture
  channels `diffuse, transparent, normal, normal2, specular, lightmap, chromaticity, detail, macrooverlay,
  decal, environment, noise` (`:49-62`), and **every raw parameter as strings** (`:383-386`), for example
  `macroOverlayUVScale`, `detailNormalUVScale`.
- INFERRED: `alpha_mode` comes from the shader name or the presence of `transparent` (`:344-355`). `alpha_cutoff` = 0.5,
  which the renderer replaces with ALPHAREF 30/255 (`[RS]crates/skate-game/src/retail_render.rs:47-48`).
  Shader to "family" numbers and render flags are a hand-made classification table
  (`[RS]tools/asset_pipeline/retail_material.py:2-68`). Unknown families render as family 1
  (`retail_render.rs:810`). Some normal textures are excluded by a hand list
  (`[VME]prepare_university.py:14`).
- RECOVERED (from the database, not the RX2): `m_params` rows for `water.* / ocean.* / incandescent.*`
  (`[RS]tools/asset_pipeline/render_parameters.py:16-33`, output `render-parameters.json`).

### 1.6 Textures (RECOVERED base level, PARTIAL overall), `[UTT]rx2_parser.py`
- The texture info block holds a Xenos fetch constant. Format = byte 35, and the size dword @36 gives width =
  `(s&0x1FFF)+1` and height = `((s>>13)&0x1FFF)+1`. A cube map is fetch word 5 bits 9..10 == 3 (@+48), with six tiled
  face slices (`:240-289`).
- Formats: 0x52 DXT1, 0x53 DXT3, 0x54 DXT5, 0x71 ATI2/DXN, 0x7C "DXT1 normal", 0x86 A8R8G8B8,
  0x44 B5G6R5, 0x02 A8 (`:65-80`). **CTX1 is not handled.** It raises "unhandled texture format" (`:956-973`).
- Untiling uses XGAddress2DTiled X/Y (`:385-441`) in 4x4-block units for BC formats. 16-bit
  word byte swap: `_swap16` (`:377`). It is applied inside the DXT5 alpha and index bits (`:524-528`) and to raw 565.
  B5G6R5 has its own decoder that is aware of the packed mip tail (`[VME]retail_texture_decode.py:20-66`, via
  `prepare_hawaiian_dream.py:495-505`).
- PARTIAL: **only mip 0 is decoded**. Original mip chains are discarded, and the Rust engine rebuilds them with a
  box filter (`retail_render.rs:678`). Texture identity is a regex over `0x<16 hex>.Texture` strings
  inside the RX2 (`prepare_hawaiian_dream.py:37,100-114`). Duplicates keep the largest
  (`:535-560`).

### 1.7 Baked lighting, lights, sky, environment
- Lightmaps: RECOVERED as ordinary textures bound through the material `lightmap` channel, with secondary
  UVs (above). The encoding observed in the shading ports is **lightmap squared** (gamma-2 style; see section 3.4).
- Irradiance (spatial SH for dynamic objects and characters): RECOVERED. In RX2 type 0x00EB0024 each record is
  160 bytes = 39 BE float + u32, copied without resampling (`irradiance.py:8-28`). This produces a `.irradiance` sidecar
  ("SHP1"). Runtime selection is a nearest sample (TU3 0x827E6AC8, per `[RS]crates/skate-game/src/retail_irradiance.rs:1`).
- Authored dynamic/point lights for the world: **none found or exported**. The writer emits 0 lights
  (`[RS]tools/asset_pipeline/map_writer.py:246`). The world is lightmap-baked.
- Sun direction, fog, sky: RECOVERED from the database. `environment.py:48-69` (`sun_position`,
  `material_fog`, sky model and texture names), `:71-83` (sky `sun_scale` and multiplier), and `:85-99` (fog ramp,
  cited as TU3 0x828012D0). The sky dome mesh, its panorama and its 16-pixel-high sun gradient come from
  `miscload.big` (`sky.py:45-93`), written to `native-skies/`.
- Exposure: RECOVERED parameters (`auto_exposure_{target_luminance,min,max,damping}`, global and
  per district; `render_parameters.py:7-13,34-48`). The **adaptive algorithm is not reproduced**
  (`[RS]crates/skate-game/src/retail_exposure.rs:10-12`: experimental and too dark).
- Streaming zones / LOD: **not recovered**. All cells are merged, the proxy LOD is unused, and stream metadata is unparsed.

## 2. The Rust `.skate` container (converted GPL intermediate)

Producer: the setup pipeline `install.py:255-335`. It extracts the BIG, runs `[VME]prepare_hawaiian_dream.prepare`
(manifest.json plus a `.npz` per model and `.rgba` per texture), builds the RWCM collision archive, then runs
`map_writer.write`. Installed maps are **SKATE14**. The University header was checked here:
`SKATE14\0`, `78 56 34 12`, name. Reader: `[RS]crates/skate-data/src/skate_map.rs:389-741` (versions 1..15;
SKATE15 adds a stored material block and storage methods 2..11 such as zstd and `storage_v15.rs` transforms).

All values are **little-endian**. `string` = u32 length + bytes. `stored` = u32 method (0 raw, 1 zlib) + u32 packed size + bytes.
In version order, as written by `map_writer.py:245-261`:
1. `"SKATE14\0"`, u32 0x12345678, name, spawn f32x3, heading f32, **environment f32x45**.
2. Counts u32x9: materials, textures, vertices, indices, collision (0), rails, doors (0), lights (0), routes (0).
3. Material records (`map_writer.py:192-209`, reader `skate_map.rs:443-530`): name `"<asset_id>_<mesh>"`,
   flags=1, friction .82, restitution 0, colour (.8,.8,.8) (black for one id), roughness .68, emissive 0,
   tex[albedo, lightmap], indirect_strength (.25 if lightmap), tex[normal,0,0], alpha_mode, alpha_cutoff,
   audio 3, physics 1, pattern 0, depth_layer, retail flag. If the flag is set, the record also holds: material GUID u64, handle u32, group
   i32, shader name, family u32, render flags u32, then role bindings (role, texture id, uv set 0/1/2, clamp u, clamp v),
   then raw parameters (name, then a list of strings), then a provenance JSON `{asset_id, mesh_index, source_offsets}`.
   Texture ids are 1-based over the sorted texture names, and 0 means none.
4. Textures (`map_writer.py:23-53`): name, width, height, colour_space (=1 for all), then a stored **RGBA8 mip 0**,
   **rows flipped vertically** (cube strips are not flipped).
5. Geometry: three stored blocks. Vertices are 56 bytes each: `pos f32x3, normal f32x3, uv f32x2, lm_uv f32x2, material u32
   (1-based), decal_uv f32x2, frame i8x4`. Indices are u32. The collision block is empty. All meshes are merged into one buffer
   (`map_writer.py:172-226`).
6. Rails: native 120-byte spline segments, converted BE to LE (`:250-257`).
7. Extensions: `RWCM` (the original collision archive, rebuilt by `build_retail_collision_archive`) and `WMET` (the
   **whole prepare manifest** as JSON: per mesh asset id, source offsets, vertex declarations, raw material params).

| `.skate` field | Origin |
|---|---|
| positions, indices (after re-basing), uv, lightmap uv (abs), decal uv | original data, with value transforms (section 3) |
| normals | retail frame (exact decode) where present, otherwise **face-averaged** (`map_writer.py:211-215`) |
| tangent frame | original tangent and sign, re-encoded as an i8 binormal plus sign (`:220-224`) |
| RGBA textures | original mip 0, decoded and row-flipped. Mips and BC compression are discarded |
| shader name, roles, raw params, GUID binding | original |
| family, render flags, alpha_mode | INFERRED classification |
| colour/roughness/friction/indirect_strength/emissive | **placeholder PBR values**, not used by the retail shader path |
| environment[45] | **hard-coded defaults** (`map_writer.py:228-232`). The authored sun and fog come from `native-skies/*.json` instead |
| spawn | authored locator if found, otherwise a geometry heuristic (`:56-165`) |

Sidecars beside the map: `.irradiance` (SHP1, original SH records in LE), `.triggers`; under
`assets/private/`: `native-skies/<Map>.{json,rgba,sun.rgba}`, `render-parameters.json`, `exposure.json`,
`exposure-profiles.json`. These are GPL-tool outputs that contain EA data, and they are not redistributable.

## 3. Coordinates, winding, tangents, UV flips (observed)

1. **Axes/units:** positions are copied unchanged from the RX2 (`prepare_hawaiian_dream.py:593-596` to
   `map_writer.py:210`). The docstring says "All geometry remains in Y-up metres" (`map_writer.py:1`). The authored
   University start (330, ~132, -710) is consistent with Y-up metres. The manifest's `axis_conversion
   runtime_to_blender: [x,-z,y]` (`prepare_hawaiian_dream.py:449-452`) applies **only to Blender
   export**. Bevy (right-handed, Y-up) uses the RW values as-is. **No axis flip exists between RW and `.skate`.**
2. **Winding:** the Rust world pipeline uses Bevy's default CCW front face with back-face culling, and two-sided only for
   foliage classes (`retail_render.rs:418-423`, "opaque world triangles retain winding"). It works
   visually, but that is an observation and not a proof of the original cull mode. Collision winding is
   inconsistent (`map_writer.py:66-70`).
3. **Texture V:** the writer flips V (`uv.y = 1 - v`, `map_writer.py:219`) **and** flips texture rows
   (`:27,31`). The two cancel in sampling. The shader undoes the flip for derivative/tangent math
   (`[RS]crates/skate-game/src/retail_world.wgsl:103`). A native Vulkan loader of the original data needs
   **neither flip**, because D3D9 and Vulkan both use a top-left texel origin.
4. **Lightmap UV sign:** the sign bits carry frame data. Lightmaps sample `abs(uv)` (except `ocean.default`)
   (`map_writer.py:218`; rationale in `retail_lightmap_uv.py:138-144`).
5. **Tangent handedness:** original = PACKED 11:11:10 tangent plus a sign from lightmap-u (section 1.4). The `.skate` stores
   `binormal = cross(n, t̂) * sign` as i8 and `w = sign` (`map_writer.py:220-224`). Rust rebuilds
   `tangent = binormal x normal * w` (`[RS]crates/skate-game/src/skate_world.rs:260-268`). Decal UVs ride in
   the COLOR attribute (`skate_world.rs:224-227,244`).
6. Reflection cube lookups negate x and y of the reflected vector (`retail_world.wgsl`, `dir = (-rv.x,-rv.y,rv.z)`).
   That is INFERRED from the port.

### 3.4 How the Rust game lights a retail map (for context; mostly INFERRED or ported)
- `retail_world.wgsl` calls itself a "direct port". `retail_render.rs:47` cites `scene.hlsl`, and the same constants
  (0.93429 = 0.39*2.39562, pseudo-light (-0.14,0.5,0.9), spec tint (2.1,1.8,1.5)) appear in
  `[S3R]src/native/shaders/scene.hlsl:389,445,508`. **So the Rust world shading is a WGSL port of Skate3Recomp's
  reimplemented HLSL**, which has no license. Some families were checked against the TU3 microcode
  disassembly of `shaders_final.big` (family 16: `docs/hails-additions/32-transparent-fences.md:33-49`).
- Model: `diffuse²` x `lightmap²` x a tangent-space `kd` term (normal map vs. the authored sun-sign basis), plus a fixed
  pseudo-light specular masked by `lightmap.g`, an env cube for reflective families, an authored fog ramp, and exposure
  scaling (`retail_world.wgsl:124-200,270-330`). Then a fixed tone curve with baseline exposure 2.5 and an sRGB inverse
  (`retail_tone.wgsl`). Dynamic shadows: one directional light, with player and board casters only, used as `min(lm², shadow+floor)`.
  Bevy PBR is **not** used for the world.
- Skate3Recomp itself draws from a **hooked runtime MeshContext stream** (`[S3R]src/skate3_native_scene.cpp:1-5`),
  not from an offline file loader. It is no source for a file-format loader.
- `[SK1]` contains original Skate 1 HLSL, e.g. `common_defines.h:201` (`GetLightMap`, a four-tap `tfetch2D`).
  It differs from Skate 3 TU3 and is unlicensed EA source. **Do not use it as an implementation source.**

## 4. Recommended staged plan for the C++ renderer

### 4a. Short term: `.skate` render sections as a diagnostic intermediate
- Scope: read SKATE14 only (methods 0 and 1, zlib). Reject SKATE15 methods 2..11 unless needed. Read
  header, counts, material records (including the retail block), textures, geometry blocks, and the `WMET` JSON for
  provenance. Skip rails, RWCM (already handled) and doors/lights/routes (always 0).
- Upload: RGBA8 (UNORM; the shader port squares values, so do **not** use an sRGB view if you mimic it). Build your own mips. Undo
  or keep the V flip consistently. Use one merged VB/IB with a per-vertex material index (flat).
- Shading for diagnostics: `albedo x lightmap` (with whatever squaring you choose), clearly labelled
  "approximate". Do not copy the WGSL or HLSL math (licensing, below).
- Label everything in UI and logs as **"converted intermediate (Rust GPL pipeline), not original
  format"**. Use it only for A/B against the native loader (4b) via WMET `asset_id/mesh_index/source_offsets`.
- Parsers: one (`.skate`), plus zlib (already available or vendored) and a JSON reader for WMET.
- Effort / risk: about 1-2 days, low risk. The layout is fully specified in section 2.
- License: implement from the field-layout facts in section 2 (clean room). **Do not translate
  `skate_map.rs` or `map_writer.py`**; a translation would be a GPL-3.0 derivative. The `.skate` files
  hold EA content, so keep them private and never commit them.

### 4b. Long term: native C++ loader of original disc data
Parsers required, in order:
1. EB BIG v3 index plus entry decompression. 2. RefPack (0x10FB). 3. ATOC v3 + SFIL (CPU/GPU sections).
4. RX2 header and TOC pairing. 5. Model: mesh info / Xenos vertex declaration, VB, u16 BE triangle IB, and endian
   swaps per element format (FLOAT32, FLOAT16, SHORT2/4 normalised, PACKED 11:11:10).
6. Material table + external refs + mesh descriptor binding by GUID and handle (1.5).
7. Textures: decode the fetch constant, untile (XGAddress2DTiled), swap 16-bit words, then **upload BC1/BC2/BC3/BC5 directly**
   to Vulkan instead of decoding to RGBA. Add mip-tail handling to keep the original mips, a CTX1 decoder (convert to
   BC5 or RG8), and cube faces. Xenia/ReXGlue (BSD-3) texture-tiling code is an option with attribution.
8. Attribute database (`db.big` VLT: skaterschema/skatercollections) for world, render_locations, fog, sky,
   auto_exposure and m_params. The Rust `vlt.py`/`environment.py` are GPL. Implement independently.
9. Sky RX2s from `miscload.big`. 10. Irradiance 0x00EB0024. 11. Later: stream cells, proxy LOD,
   `.xmm/.xsm/.xss` (unknown), DMO props.
- Effort: several weeks for geometry plus textures plus materials. The database and environment add more. Matching shading is open-ended.
- Risk: medium for formats (well-trodden). **High for shading fidelity**, because recovering lighting needs
  analysis of TU3 shader microcode (`shaders_final.big`) and constant setup in the executable.
- License paths:
  - MIT code (`[UTT]`, `[VME]`, `[BIG]`) may be ported **with the MIT notice kept**. Caveat: `rx2_parser.py`
    names a Noesis plugin as its origin, so verify that plugin's terms before porting it verbatim, or reimplement from
    the format facts.
  - GPL-3.0 code (`[RS]` crates, `tools/asset_pipeline/*.py` incl. `map_writer.py`, `retail_material.py`,
    `environment.py`, `irradiance.py`, `sky.py`, `render_parameters.py`, all `.wgsl`): porting it makes the C++
    code GPL-3.0. Facts such as offsets, type IDs and constants can be documented and reimplemented independently.
  - `[S3R]` HLSL/C++: no license, so **do not copy**. The Rust WGSL is a port of it, so do not copy that either.
  - `[SK1]`: unlicensed EA source, so do not copy and do not use it as a design source.
  - `[REX]`: BSD-3 with Xenia portions, which may be reused with attribution. This C++ repo has no LICENSE file yet.
    Choose one before importing any third-party code.
- Clean-room guidance: this document and future docs may record **format facts** (magic numbers, offsets,
  type IDs, bit layouts, observed constants with their TU3 addresses). Implementation should be written from
  those notes, not side by side with GPL or unlicensed sources. Never commit decoded assets, disassembly
  listings or game bytes.

## 5. Gaps, and what cannot be claimed

Continuation: the C++ viewer now reads existing retail family-3/4 decal
bindings, UVs and independent U/V addressing; see [DECALS.md](DECALS.md).
This is a basic diagnostic shader feature, not original shader/state parity.

- **No visual parity** can be claimed for either path. Nobody has reproduced the original lighting pipeline. The Rust
  world shader is a port of a third-party reimplementation, verified only in parts.
- Not recovered anywhere: streaming/LOD behaviour (cells, proxy, `.xmm/.xsm/.xss`), original mip chains,
  CTX1, vertex colours or other unknown vertex attributes, original sampler/address state per channel (only partly fixed in
  `docs/hails-additions/33-retail-texture-sampling.md`), console HDR resolve and adaptive exposure, original
  shadow (CSM) setup, post effects, decal draw ordering and depth bias, and time-of-day (none known).
- INFERRED in the intermediate: alpha modes, shader families and flags, normals where the frame is missing, the excluded normal
  textures, the placeholder PBR fields, `environment[45]`, and the spawn.
- Coordinates and winding are **observed** from a working pipeline, not proven against the original renderer state.
- Verify before relying on: int16/uint16 world positions (scale), 0x7C format semantics, and whether
  `cTex` vs Pres texture duplicates differ only by resolution.
