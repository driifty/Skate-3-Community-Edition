# Native RX2 world reader (original Skate 3 X360 TU3 data)

Code: `assets/include/skate3/assets/rx2_world.hpp`, `assets/src/rx2_world.cpp`,
tool `assets/tools/rx2_inspect.cpp` (`skate3_rx2_inspect`), tests `tests/rendering/rx2_tests.cpp`.
Chain: `content/worldDIST_<Name>.big` → ATOC `.xst` + SFIL `.xsf` cells (RefPack) → RX2
(RenderWare 4 arena, big-endian) → meshes, Xenos vertex declarations, vertex and index buffers,
the 0x00EB0005 material table, and texture metadata. Everything is read in memory, and no game bytes are written.

Labels: **RECOVERED** means the layout is checked on all data with a failing check or test. **INFERRED** means it is
consistent with all data but the meaning is a reading. **UNKNOWN** means the value is kept raw.
Provenance: `[STR]` = `tools/vendor/university/tools/vanilla_map_extraction/tools/skate3_streams.py`,
`[HD]` = `prepare_hawaiian_dream.py` (same folder), `[RLU]` = `retail_lightmap_uv.py` (same folder),
`[UTT]` = `tools/vendor/utt/rx2_parser.py`, `[MDL]` = `tools/vendor/utt/mdl_parser/parser.py`. All are MIT and
attributed in the source headers. Skate3Recomp was not used.

## 1. API (namespace `skate3::assets`)

```cpp
AtocTable parse_atoc(span);                         // ATOC v3: records {asset_id, sizes, gpu_size, asset_type, raw[64]}
SfilCell  parse_sfil(span);                         // slot list {asset_id, offset, stored, header, stride, sections[11]}
std::vector<uint8_t> decode_sfil_asset(cell, slot, total_size, &cpu_size);
Rx2Arena  parse_rx2(span, source_name);             // whole arena
void parse_rx2_material_table(arena, offset, size, dict_index, out);   // exposed for tests
Rx2VertexDeclaration parse_rx2_vertex_declaration(arena, offset, size);

class WorldArchive {                                // WorldArchive(data_dir, "University" | "DIST_University")
  std::vector<std::string> cells(stream);           // "Pres" | "Sim" | "Tex" -> sorted cell stems
  const AtocTable& table(stream);
  std::vector<StreamAsset> load_cell(cell);         // every slot of one cell, decoded
  DistrictLoadStats for_each_asset(stream, type_filter, visit);  // unique assets district-wide
};
```

`Rx2Arena` holds the header, `dictionary` (24-byte records), `subrefs`, `references` (0x00EB000B),
`declarations`, `materials`, `meshes` and `textures`, plus `warnings` (non-fatal cross-check failures).
`Rx2Mesh` holds the raw descriptor words, bounds, material handle, the dictionary indices it references,
`ranges` (draw ranges), `material_index` (into `materials`), the `attributor_material` copy,
`declaration_index`, and `vertices` / `indices` (`Rx2VertexBuffer` / `Rx2IndexBuffer` with arena data
offsets, the stored fetch-constant words, stride and count). `Rx2Material` holds `name`, `guid`,
`attributor_material`, `params` and `texture_refs`. `Rx2MaterialParam` holds `name`, `type_word`, the raw `words[8]`,
`record_offset`, `value_f`, `reference`, `string_value` and `value_v4`. `value_v4` is reserved: no vector type word exists in the data.
`XenosVertexElement` holds `stream`, `offset`, `format` (D3DDECLTYPE as stored), `method`, `usage`, `usage_index`,
`rw_element_type`, `rw_word3` and `stride`, plus the INFERRED field split `gpu_format()`, `endian()`, `is_signed()` and `is_integer()`.

Tool: `skate3_rx2_inspect <data dir> <District> [--cell NAME] [--decls] [--params] [--shader VS --material ATTRIB]`.

## 2. Formats

### 2.1 ATOC / SFIL (RECOVERED, ported from [STR])
- ATOC: `"ATOC"`, version 3 @4, **table id @12** (the same word sits at SFIL +12, and the reader checks it), count @16,
  then 64-byte records: id u64 @0, processor @8, total size @12, header size @16, alignment @20, GPU size @32, type @36.
- SFIL: `"SFIL"`, first asset offset @16. Each slot holds id u64, stored size @8, header size @12 and stride @16. A slot is raw when
  stored == total and header ≥ 128. Otherwise it is a CPU section followed by a GPU section (u32[11] at +128: cpu size/stored/comp ...
  [8..10] gpu size/stored/comp; data at +208; comp 0 raw, 1 RefPack). stored = 0x50 + cpu stored + gpu stored.
- Duplicate copies across cells: `for_each_asset` hashes each slot's payload (FNV-1a over bytes +20..header+stored) and
  skips identical copies. Differing copies are decoded and compared. University has **0 conflicting copies**.
- The decoded RX2 = CPU ‖ GPU. **`RX2 +0x44` (buffer base) equals the SFIL CPU size** (observed, not enforced).

### 2.2 RX2 arena header and dictionary (RECOVERED)
- Magic `\x89RW4xb2`. Dictionary count @0x20 (repeated @0x24), dictionary offset @0x30, buffer base @0x44, and
  arena type @0x58 (= ATOC type: 4 model, 0x1000 texture). [UTT]/[MDL]
- Dictionary record (24 B): `{ptr, reloc, size, alignment, type_index, type_id}`. For `0x00010031` (BaseResource =
  raw GPU bytes) `ptr` is relative to the buffer base. For every other type it is an absolute arena offset.
- **Subreference section (new, RECOVERED):** a header section tagged `0x00010007` (found by scanning the header
  between 0x5C and the first object) with count @+4, record offset @+0x14 and count again @+0x18. Each record is 8 bytes:
  `{dictionary index, byte offset within that object}`. A **handle `0x00800000 | k` means subreference k**.
- The vendor parsers pair buffers with "the preceding TOC record". **That is not needed.** The objects reference the
  dictionary directly (below), and the reader checks every reference's type.

### 2.3 Mesh descriptor 0x00EB0023 (RECOVERED structure, some fields UNKNOWN)
| Offset | Field |
|---|---|
| +0x00..+0x1F | 8 floats: min xyz, w, max xyz, w (INFERRED AABB) |
| +0x24 | material handle (`0x00800000\|k` → subreference → material table entry) [HD]-compatible |
| +0x28 | dictionary index of the 0x000200E9 vertex declaration |
| +0x2C | dictionary index of a 0x00020081 object (16 B: `1, 1, ib dict, vb dict`; name UNKNOWN) |
| +0x30 / +0x34 | dictionary index of the 0x000200EB index buffer / 0x000200EA vertex buffer |
| +0x38 | **number of draw ranges** |
| +0x3C, +0x40 | two more handles (subrefs into the 0xEB0001 object; UNKNOWN) |
| +0x44 / +0x4C | offset of the range list (0x60) / offset of its terminating 0 word |
| +0x60.. | ranges, 16 B each: `{primitive type, word1 (0), start index, index count}`, then a 0 word |

The descriptor size is 0x64 + 16·ranges. The ranges are contiguous and cover the whole index buffer (checked; 0
violations). The vendor's "count at info+32" reads only the IB object. Reading +0x6C as "the" count would be wrong for
1,557 University meshes that have 2..31 ranges.

### 2.4 Vertex declaration 0x000200E9 (RECOVERED layout; byte meanings partly INFERRED)
`{u32 0, u32 element_mask, u16 count, u16 1, u32 0}`, then `count` × 16-byte elements, then `count` stride bytes.
The record size is 16 + 17·count (University sizes 0x43/0x54 match). The element layout is D3DVERTEXELEMENT9 plus RW extras:

| Bytes | Field |
|---|---|
| 0-1 / 2-3 | stream (always 0) / offset |
| 4-7 | D3DDECLTYPE (Xbox 360 encoding, stored verbatim) |
| 8 / 9 / 10 | method (0) / usage (D3DDECLUSAGE) / usage index ([RLU] reads bytes 9/10 the same way) |
| 11 | RW element type. `element_mask == OR(1 << byte11)` for **every** declaration (RECOVERED relation; e.g. 1 POSITION, 6 TEX0, 7 TEX1, 0x15 TANGENT) |
| 12-15 | always 1 (UNKNOWN) |
| trailing bytes | per-element stride (all equal = vertex size; RECOVERED: VB size / stride has no remainder) |

INFERRED D3DDECLTYPE split, consistent with every type seen in all 10 districts: bits 0-5 = GPU vertex format
(the vfetch `format` field), bits 6-7 = endian (1 = 8in16 for 16-bit formats, 2 = 8in32 for 32-bit ones), bit 8 = signed,
bit 9 = integer (0 = normalised). The upper bits (0x2A/0x2C/0x1A/0x18 at 16-23 and 0x20 at 8-15) are UNKNOWN. They probably
encode the default component expansion. The XDK names in `d3d_decltype_name` are cosmetic.

### 2.5 Buffers (RECOVERED)
- 0x000200EA (40 B): D3DResource header (Common = 1), **GPUVERTEX_FETCH_CONSTANT at +0x18**: w0 = `(dict << 2) | 3`.
  The base address field holds the **dictionary index of the BaseResource** in file form (always a 0x00010031 entry;
  the runtime fixup is INFERRED to replace it with the address). w1 = `(size_dwords << 2) | endian` (endian = 2 for all 8,546
  University VBs). The byte size is at +0x20.
- 0x000200EB (36 B): Common `0x20000002` (all meshes), address field @+0x18 = BaseResource dictionary index, byte size @+0x1C
  and index count @+0x20. Indices are u16 BE triangle lists. Bit 31 as INDEX32 and bits 29-30 as endian are INFERRED. No 32-bit IB exists.
- Data offsets in `Rx2VertexBuffer/IndexBuffer::data_offset` are arena offsets (buffer base + BaseResource ptr).

### 2.6 Material table 0x00EB0005 (RECOVERED)
Header: `material_count, param_count, entries_offset (0x14), params_offset, strings_offset` (all offsets relative to the
table). Then `material_count` × 12-byte entries `{param count, 0, first param offset}`, then the 32-byte records
`{w0 name offset, w1 TYPE WORD, w2 0xDEADBEEF, w3 0xDEADC0DE, w4:w5 value, w6 string offset, w7 0}`.
- **The per-material entry table gives exact grouping.** The "a material starts at each `Name`" heuristic [HD] is not needed.
  A mesh handle subreference points at an entry (e.g. `(dict 1, +0x2C)` = material 2), so binding uses no GUID search.
  The [HD] GUID chain (0x00EB000B import `{name off, name hash, guid, 0x00EB0066, handle}`) is kept only as a cross-check:
  **8,546 / 8,546 import GUIDs equal the bound material's `Name` GUID**. GUID search alone is ambiguous because two materials can
  share a `Name` GUID and differ only by lightmap.
- Type words (all 10 districts): **only `0xFFFF` and `0x20000` occur**.
  - `0xFFFF` reference: id u64 at w4:w5 (texture GUID, `Name` GUID, or 0 for plain strings), string at w6.
  - `0x20000` float: f32 at +0x10, w6 = 0.
  - Any other word is kept raw (`known_type() == false`) and never guessed (tested).
- **Bug fixed:** [MDL] `parser.py:399-405` hard-codes five float names. Our reader switches on w1, so `embeddedDecal`,
  `exposure` and `gamePlayDesignate` decode as numbers (below).

### 2.7 Textures 0x000200E8 (metadata only)
A 7-dword D3DBaseTexture header, then GPUTEXTURE_FETCH_CONSTANT at +28 ([UTT]). The reader extracts format = w1 & 0x3F
(0x12 DXT1, 0x14 DXT4/5, 0x04 565, 0x06 8888; the vendor's "byte 35" = endian<<6 | format), endian = w1>>6 & 3, width/height
from w2, dimension = w5>>9 & 3 (3 = cube), tiled = w0 bit 31 (INFERRED), and base address w1>>12 = BaseResource dictionary
index (INFERRED, checked). The name and GUID come from the arena's 0x00EB000B entry whose handle is the texture's dictionary index
(e.g. `0x842baac558703b91.Texture`). Texel data is not decoded here.

## 3. Results (University, `skate3_rx2_inspect G:/Skate_3/data University --decls --params`, ~2.5 s)

- Cells: Pres 232, Sim 231, Tex 172. ATOC: Pres 2,665 (140 sim, 479 model, 2,046 texture), Sim 1,013, Tex 689.
- Pres slots 7,736 → 2,665 unique (5,071 duplicate slots, 0 conflicts). Tex 689 unique (5,738 duplicate slots, 0 conflicts).
- **479 model arenas, 8,546 meshes, 1,645,617 triangles, 2,075,425 vertices, 4,936,851 indices**, 0 unbound meshes, 0 arena warnings.
- Cross-check vs the Rust package `private/University.skate` (`skate3_skate_inspect`: materials=8546 textures=2046
  triangles=1645617 shaders=22): triangles **1,645,617 = 1,645,617**, materials **8,546 = meshes**, and **22 / 22**
  AttribulatorMaterialNames, with the same per-name counts as ATTRIBULATOR_MATERIALS.md §2.2
  (environmentsimple.default 3011, environment.default 1208, tree.default 1032, ...). Per-mesh texture-channel counts also match §2.2
  exactly (diffuse 8520, lightmap 8522, normal 6164, specular 6154, detail 2688, macrooverlay 2689, transparent 2157,
  environment 1945, decal 1650, noise 148, normal2 26).
- RX2 material *records* number 8,748 > 8,546. 8,536 are referenced by meshes and 10 meshes reuse a material (decal_tileable ×4,
  decal_tileable_simple ×6). **212 materials have no mesh.** Every material carrying `gamePlayDesignate` (192) is among them,
  so they are probably gameplay/collision-only (INFERRED).
- Draw ranges: 13,230 ranges, all primitive type 4. 6,989 meshes have one range, and the rest have 2..31.
- Textures: 2,735 metadata records (Pres 2,046 + Tex 689), 11 cubes. The `.skate` lists 2,046 textures. That equals the Pres
  count, but the match is not explained here: whether the Tex stream assets are duplicates or unused was not checked. Formats: DXT1 1,861, 565 587, 8888 148, DXT4/5 139.
- The other 9 districts all parse with 0 warnings and 0 GUID mismatches (DownTown 13,734 meshes / 1,888,894 tris / 9 decls;
  Industrial 7,575 / 833,328 / 6; small parks 55..1,105 meshes).

### 3.1 Distinct vertex declarations (University: 7)
| # | Meshes | Stride | Elements (offset:type:usage) | Used by |
|---|---|---|---|---|
| D0 | 4,488 | 28 | 0:FLOAT3:POSITION0, 12:FLOAT16_2:TEXCOORD0, 16:SHORT4N:TEXCOORD1, 24:HEND3N:TANGENT0 | environment.default 1208, environmentsimple.default 3011, environment.reflective(_simple/_trans) 263, water.flowing 6 |
| D1 | 2,229 | 20 | 0:FLOAT3:POSITION0, 12:FLOAT16_2:TEXCOORD0, 16:SHORT2N:TEXCOORD1 | environmentsimple.alphatest 937, tree.default 1032, environmentsimple.diffuse 210, ocean 25, incandescent 24, water.default 1 |
| D2 | 1,650 | 32 | 0:FLOAT3:POSITION0, 12:FLOAT16_4:TEXCOORD0, 20:SHORT4N:TEXCOORD1, 28:HEND3N:TANGENT0 | environment.decal* (677+81+585+307) |
| D3 | 173 | 24 | 0:FLOAT3:POSITION0, 12:FLOAT16_2:TEXCOORD0, 16:SHORT4N:TEXCOORD1 | animated.tree 148, environment.transparent 15, advertisement 10 |
| D4 | 4 | 16 | 0:FLOAT3:POSITION0, 12:SHORT2N:TEXCOORD0 | proxyworld.default |
| D5 | 1 | 44 | half4 POSITION0, half4 NORMAL0, 3× half2 TEXCOORD0-2, UBYTE4 BLENDINDICES0, half4 BLENDWEIGHT0, SHORT2 SAMPLE0 | model_default |
| D6 | 1 | 16 | 0:FLOAT3:POSITION0, 12:FLOAT16_2:TEXCOORD0 | environmentsimple.alphatest |

There are no vertex colours, no streams other than 0, and no element past its stride. This agrees with [RLU]: TEXCOORD1 SHORT4N =
lightmap UV + normal xy, HEND3N TANGENT0 = authored tangent, and FLOAT16_4 TEXCOORD0 zw = decal UV.

### 3.2 environment.default → `baseenvironment_defaultVS` fetch slots
`skate3_shader_inspect --shader baseenvironment_defaultVS` gives 4 vertex fetches (slots 4..7, const 95, dst r6/r2/r4/r3).
The shader descriptor carries input words `0x00100004 0x00005005 0x00015006 0x00206007`, read as **slot in bits 0-11,
D3DDECLUSAGE in bits 12-15 and usage index in bits 16-19** (INFERRED; bits 20-23 = 1 for POSITION and 2 for TANGENT, UNKNOWN). Joined
by `skate3_rx2_inspect --shader baseenvironment_defaultVS --material environment.default`:

| Slot | dst | Placeholder dwords | Input | Element | Patch: offset / stride (dwords) | format, signed, integer |
|---|---|---|---|---|---|---|
| 4 | r6 | 05F86000 00000A88 00000000 | POSITION0 | 0 FLOAT3 | 0 / 7 | 57 (32_32_32_FLOAT), 1, 1 |
| 5 | r2 | 05F82000 00000FC8 00000000 | TEXCOORD0 | 12 FLOAT16_2 | 3 / 7 | 31 (16_16_FLOAT), 1, 1 |
| 6 | r4 | 05F84000 00000688 00000000 | TEXCOORD1 | 16 SHORT4N | 4 / 7 | 26 (16_16_16_16), 1, 0 |
| 7 | r3 | 05F83000 00000E88 00000000 | TANGENT0 | 24 HEND3N | 6 / 7 | 16 (10_11_11), 1, 0 |

The placeholder dst swizzles already match each element's component count. 0xA88 = xyz1, 0xFC8 = xy__, 0x688 = xyzw,
0xE88 = xyz_ (the same holds for decalenvironment_defaultVS + D2, where TEXCOORD0 is half4 with 0x688). **The patcher must
write, per fetch:**
1. dword2: `stride = decl stride / 4` (bits 0-7) and `offset = element offset / 4` (bits 8-30). All offsets and strides are dword multiples.
2. dword1: `format = D3DDECLTYPE & 0x3F` (bits 16-21), `format_comp_all = signed` (bit 12), `num_format_all = integer` (bit 13).
   Keep dst_swiz.
3. dword0 const index/select: the vertex fetch constant that holds the stream-0 buffer. The placeholder already says 95
   (= 31·3 + 2). That may simply be D3D's stream-0 slot rather than a placeholder (UNKNOWN; see below).
4. The fetch constant itself (2 dwords): base address = host/guest address of the VB data (`vertices.data_offset` in the arena),
   type 3, size in dwords and endian. Use the VB object's stored w1 with its address replaced; endian is 2 for all University VBs.

## 4. Open questions
- **D3D's vfetch patch details:** how `signed_rf_mode_all`, `exp_adjust` and `is_mini_fetch` are set, whether const 95 is the real
  stream-0 constant (XDK convention "stream N → fetch constant 95−N" is a guess), and the upper D3DDECLTYPE bits. The TU3 patch
  function is still unlocated (SHADER_RECOVERY.md §3.3). A recomp/Xenia capture of one patched `baseenvironment_defaultVS` would settle it.
- **Endian:** elements say 8in16 for 16-bit formats, but the buffer fetch constant says 8in32. Which one the GPU honours for the 16-bit
  elements (and whether the data was pre-swizzled for 8in32) needs a decode check against [RLU]'s numpy readers.
- The remaining shader descriptor words: `0x290` and the trailing `0x10xx` words. There are 6 for baseenvironment (6 interpolators) and 7 for
  decalenvironment (7 interpolators), so they probably relate to interpolators, not to vertex inputs.
- Descriptor +0x3C/+0x40 handles (subrefs into the 0xEB0001 object), the 0x00020081 object, range word1, element word 3, and
  declaration +10 (`1`; INFERRED stream count) are UNKNOWN.
- One `AttribulatorMaterialName` record has a non-zero id (kept raw).
- `.xmm/.xsm/.xss` and the Sim stream contents remain unparsed.
