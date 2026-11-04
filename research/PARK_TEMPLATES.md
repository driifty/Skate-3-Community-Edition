# skate.Park templates: the worlds' authored `.park` layouts (TU3 Xbox 360)

Every skate.Park world variant names a park file in world field `79B248E8469DC5DA` (Text; e.g. `skatepark\MegaPark_Fullpark.park`).
The world streams (`DIST_MegaPark`, ...) are the empty shells; the `.park` file places the ramps, rails and props on top. This note is
the format and the port's route. Labels: **R** RECOVERED (read in TU3 code or data), **I** INFERRED, **P** PROVISIONAL.
Code addresses are TU3 (`default.xex` + TU `default.xexp`); IDA copy `research/private/tu3/symbols/sk83_tu3-parktpl.i64`, dumps in
`symbols/parktpl*/` (script `symbols/parktpl_dump.py`), listings via `research/private/tu3/feature_dis.py`. The unresolved base-XEX/TU3
identity warning of `PROJECT_MEMORY.md` applies.

Related: `research/SAVE_PHOTOS_REPLAYS_PARKS.md` 3.4 (the same park data block inside a saved SPARK park; two corrections below).

## 1. Files and the worlds that load them (R, data)

Base: `big/miscload.big` `data/skatepark/*.park` (12). DLC: `data/skatepark/` of San Van Party Pack `play_00000000.big` (Zen) and
Skate.Create Upgrade Pack `creator_00000000.big` (Back Lot, Downtown Night). World rows: `private/missions/worlds.tsv` (column 10).

| park file | archive | ver | template id (= world key) | terrain (A) | objects (B) | models (C+D) | tilted > 1 deg | worlds |
|---|---|---|---|---|---|---|---|---|
| MegaPark_Empty | miscload | 7 | 0E2442C8A8142C17 dist_megapark_empty | 0 | 0 | 0 | 0 | dist_megapark, _empty |
| MegaPark_Fullpark | miscload | 12 | 0E2442C8A8142C17 dist_megapark_empty | 450 | 1 | 57 | 33 | dist_megapark_full, _heatmap |
| Startpark_Empty | miscload | 3 | 830E6DE0597149E5 dist_startpark_empty | 0 | 0 | 0 | 0 | dist_startpark, _empty |
| Starter_Fullpark | miscload | 10 | 678C3B6687D76AF5 dist_startpark_full | 256 | 3 | 40 | 0 | dist_startpark_full, _heatmap |
| startpark_progression | miscload | 12 | 830E6DE0597149E5 | 251 | 0 | 15 | 0 | dist_startpark_progression, _startconfig |
| startpark_tutorial1 / 2 | miscload | 2 | 830E6DE0597149E5 | 9 / 9 | 0 | 4 / 4 | 0 | dist_startpark_tutorial_01 / _02 |
| startpark_tutorialsignup | miscload | 12 | 59DB696B88567943 dist_startpark_tutorialsignup | 256 | 3 | 40 | 0 | dist_startpark_tutorialsignup |
| Downtown_Empty | miscload | 3 | 8ADF3C3CCEF80924 dist_downtownpark_empty | 0 | 0 | 0 | 0 | dist_downtownpark, _empty |
| Downtown_Fullpark | miscload | 11 | 82C3CE61708BD17D dist_downtownpark_full | 238 | 0 | 19 | 0 | dist_downtownpark_full, _heatmap |
| Industrial_Empty | miscload | 3 | 3FA7EDC04239374A dist_industrialpark_empty | 0 | 0 | 0 | 0 | dist_industrialpark, _empty |
| Industrial_Fullpark | miscload | 12 | 3FA7EDC04239374A | 328 | 0 | 36 | 4 | dist_industrialpark_full, _heatmap |
| ZenPlaza_Empty | play | 12 | 7242966C4C6BF32D dist_zenplazapark_empty | 0 | 0 | 0 | 0 | dist_zenplazapark, _empty |
| ZenPlaza_Full | play | 12 | 7242966C4C6BF32D | 272 | 17 | 88 | 93 | dist_zenplazapark_full |
| backlot_empty | creator | 12 | 0E06937E5BCD7F74 dist_backlotpark_empty | 0 | 0 | 0 | 0 | dist_backlotpark, _empty |
| backlot_full | creator | 12 | 0E06937E5BCD7F74 | 453 | 47 | 104 | 37 | dist_backlotpark_full |
| Downtown_Nightpark_Empty | creator | 12 | AF83850E862FCC13 dist_downtownparknight_empty | 0 | 0 | 0 | 0 | dist_downtownparknight, _empty |
| Downtown_Nightpark_Fullpark | creator | 12 | AF83850E862FCC13 | 446 | 0 | 38 | 14 | dist_downtownparknight_full |

The template id is the world collection key the park was built on (all ids above are world keys in the db, R by match); the meaning
(the empty world a park was authored in) is I. The `_Empty` files carry no pieces: an empty variant shows the bare stream.

## 2. How TU3 loads a world's park (R)

- World load state machine `sub_828A21A0` step 3: `sub_825C58B8` reads world field `79B248E8469DC5DA` (the 64-bit key is built from
  `lis/ori` 0x79B248E8 / 0x469DC5DA at 825C58D0), `sprintf("data\\%s")`, `/` -> `\`, `xcore::FileLoader::ASyncLoad`. The completion
  callback `sub_828A2EC8` resets the park object (`sub_825112B8`, `sub_824FB7C8`) and parses with `sub_82514318(park, data, size, 0)`.
- `sub_82514318` -> `sub_82512C00` (block reader, section 3), FNV-1/64 of the block (`sub_82514D58`), then the graphic setup
  (`sub_82515708` / `sub_82514258`). With the last argument 0 (world load) it skips `sub_82514DC8` (the needed-unlock / DLC list).
- Step 5 reads block E (teleporters, section 3.6) into the teleport manager; step 7 `sub_8286DC78(workspace, park + 80)` installs the
  start matrix (section 3.5). The terrain pieces are built from block A by `sub_82867790` (callers 825111F8, 828A2580) through the
  terrain reader `sub_82868318`; the dynamic objects by `sub_82885068` -> `sub_82884600`.
- Saved parks use the same block (writer `sub_825129D0` via `sub_825121E8` / `sub_825132D8`), always written as version 12.

## 3. The park data block (R: `sub_82512C00`; all integers / floats big-endian)

| field | versions | notes |
|---|---|---|
| u32 version | all | 2, 3, 7, 10, 11, 12 in the shipped files |
| u32 sizeA, sizeB, sizeC, sizeD | all | byte sizes of blocks A..D; read raw ("temp buffer"); the writers allocate 64 n + 8, 48 n + 8, 8 n + 4, 8 n + 4, so the tail past the records is unused heap (v2 files: 48 n + 8 for A) |
| u64 template id | all | section 1 |
| block A, B, C, D | all | sizeA..sizeD bytes, parsed by their own readers (3.1 - 3.4) |
| 64 B start matrix | >= 2 | read raw (0x40 bytes) to park + 80 (3.5) |
| u32 n, n x u32 unlock hashes | >= 5 | FNV-1/32 (basis 0x811C9DC5, prime 0x01000193, multiply then xor) of recipe `cap.Unlock` tags: 798063952 `skatepark_unlock_stadium`, 2995706057 `_startpark`, 3283653351 `_plaza`, 4263188694 `_industrial` (R by hashing) |
| u32 world unlock | >= 7 (else 0) | park + 140. For version < 10 the reader replaces it with the world collection's `Unlock` (class 0x6E102D88, collection = template id, attribute 0x3A3029D4DCA2E714, its second word). Stored values equal the world rows' Unlock words: Stadium 0x65995D27, PCU 0xC7EF4BF3, Downtown 0x0DC6FF71, Industrial 0x63A0AC80, Back Lot 0x2FE438A7, DT Night 0x8464D7C3; the Zen files (v12) store 0, MegaPark_Empty (v7) stores 0 and is replaced |
| u32 n, n x {u32 len, chars} DLC codes | >= 5 | empty in every template (saved parks: "CCF0007") |
| u32 graphic source, 256 B graphic name | >= 6 | park + 160 / + 164, copied to + 2780 / + 2784; `sub_82515708` switches on the source (1: from the simulation, 2: `sub_825155D8`, >= 3: `CACBackEnd::GetUserGenTextureURL(source - 3)`) and fills the name; `sub_82514258` posts both. A custom-graphic (logo / billboard) setting, I. All templates: name empty |
| u32 (v 9..11, dropped) or u64 graphic id (v 12) | >= 9 | park + 424 (-1 when dropped) |
| u32 graphic state | >= 11 | park + 432 -> + 3048; 3 selects `sub_82515708` |
| u32 sizeE, block E | >= 8 | teleporters (3.6) |

The v2 / v3 files end with 448 / 512 bytes of further matrices that the reader never reads (they are not consumed by any version gate).

### 3.1 Block A, terrain pieces (R: `sub_82868318`)
`u32 tag` (must be <= 2, `dword_82FFED20` = 2; tag > 2 loads nothing), `u32 count`, then per piece: `f32 x, y, z` position, `f32 x, y, z, w`
unit quaternion, `u64 model id`, and for tag >= 2 `f32 r, g, b` paint tint (tag 1: white, `xcore::tRGBA::kWhite`). 48 bytes (tag 2) or
36 bytes (tag 1, v2 / v3). A record whose id's low word equals `assman::kInvalidAssetID`'s is skipped (830BBDD8; 0 in the mapped image,
so set at run time, NF; every template record has a recipe model, so none is skipped); a record matching an existing piece
(`sub_828679E8`) keeps it; otherwise the piece is created by `sub_828662B8(terrain, id, rows, tint, 0)`.

Quaternion -> rotation (R, the VMX128 code at 828684D0..82868580 read with the ReXGlue decoder): with `s = sqrt2 * q` (`gSqrt2s`) the
three stored rows (Matrix44Affine x, y, z axes; position is the 4th row) are

    row0 = (1 - 2(y2 + z2), 2(xy + wz), 2(xz - wy))
    row1 = (2(xy - wz), 1 - 2(x2 + z2), 2(yz + wx))
    row2 = (2(xz + wy), 2(yz - wx), 1 - 2(x2 + y2))

i.e. the transpose of the column-vector matrix: a local point v goes to `v.x row0 + v.y row1 + v.z row2 + position` (the RenderWare
row-vector convention, as `sub_8286DC78` composes matrices; I that the renderer uses it for pieces, consistent with the visual check).
For a pure yaw q = (0, sin a/2, 0, cos a/2): row0 = (cos a, 0, -sin a), row2 = (sin a, 0, cos a) = exactly the rotation the port's
`assets::merge_skate_object(..., yaw = a)` applies. TU3's evaluation order (sqrt2 products) differs from the plain formula in the last bit.

Templates carry full rotations: 181 of the 3,039 template records (A + B) are tilted more than 1 degree (167 terrain pieces, 14 DMOs:
90-degree rolls of ledges, rails and filler pads, upside-down quarter pipes / pads, 39-degree benches; MegaPark 32 + 1, Zen 92 + 1,
Back Lot 25 + 12, DT Night 14, Industrial 4). Many others have sub-degree x / z components (authoring noise). Tints: MegaPark has 16 distinct and no white piece; Downtown / DT Night are all white.

### 3.2 Block B, dynamic objects (DMOs) (R: `sub_82884600`, writer `sub_82884F18`)
`u32 tag` (must equal 1, `dword_82FDFE84`), `u32 count`, per object `f32 x, y, z`, `f32 x, y, z, w` quaternion, `u64 model id`, `u32 flag`
(1 in every record; I enabled). Stored as 48-byte entries (+0 quaternion, +16 position, +32 id, +40 flag). Invalid ids are skipped. When
`sub_82743FC0()` is true the list is sorted and objects past the 30th, or whose model `sub_828844A0` rates over 10000, are dropped (a
budget rule; the condition's meaning is NF). Templates: MegaPark 1, Starter / tutorialsignup 3, Zen 17, Back Lot 47.

### 3.3 Blocks C and D, model lists (R: writers `sub_82867DD8`, `sub_82885410`)
`u32 n`, `n x u64` model ids used by A (C) and by B (D). In every template C covers exactly the ids of A.

### 3.4 Model id -> object (R, data)
A piece's id is a park recipe `<mod id>`; the drawn model is the recipe's LOD 0 `arenaid`, the file
`data/content/{static,dynamic}/model/<static|dynamic>/<category>/<arenaid>.rx2` of `content/parkassets.big` or a DLC package. Recipes:
`data/content/recipe/static/static_db_xbfdba595_0NN.xml` and `.../dynamic/dynamic_db_x946ad45d_0NN.xml` (base 000; DLC packs 005 Maloof,
010 Danny Way, 012 After Dark, 015 Skate.Create, 017 San Van Party, each cumulative); the binary `.recipe` holds the same pairs
(`<mod id> u32 1, u8 lod 0, u64 lod id, u64 arenaid`, checked for 0x2C701703004208BB -> 0x2C701707004208CF).
Correction to SAVE_PHOTOS_REPLAYS_PARKS.md 3.4 / `content_save.hpp arena_from_saved`: "arena = saved id with bit 0x4_0000_0000 set" holds
for the base 0x2C701703 pieces only; 0x0001DC34_03E38703 `ac_ramp_md_University` -> 0x00021C6A_03E38707 and the Zen pieces
(0x2C701703004208BB `ia_zenRail` -> 0x2C701707004208CF) differ. Use the recipe.
All 301 distinct template ids map; every model converts except `qa_SkateParkTeleportStart1` (0x2C701707000305EC) and
`qb_SkateParkTeleportEnd1` (0x2C701707000305E8), one each in ZenPlaza_Full: their RX2 is type 1, not a model (the teleporter markers; their
function is block E).

### 3.5 Start matrix (R use, I meaning)
`sub_8286DC78` copies it to the workspace (+384..+432), transforms six local matrices by it and registers them with
`cLocationManager::AddNonStreamedLocation` (name at +448, NF). Rows are the x, y, z axes and position; the w lanes hold junk in old files
(e.g. 1.339e11) and are not used. E.g. MegaPark_Fullpark (241.24, 37.12, -90.98), Starter (-115.67, 3.16, 10.55). It is not the world's
start locator (MegaPark `Z_MegaPark_SkatePark` is (230.63, 0.48, -73.08)); I: the editor / park camera start.

### 3.6 Block E, teleporters (R: `sub_8286D410`, `sub_8286D338`, `anonymous::Read` 828E1AF0, writer 825121E8)
`u32 n` (4), then per teleporter `start matrix, u8 start flag, end matrix, u8 end flag`, a matrix being 4 rows of 12 bytes (x, y, z axes,
position; `Read` reads 12 bytes into each 16-byte row). 98 bytes per teleporter; the writer allocates a fixed 524 bytes, so 128 trailing
bytes are unused. (Correction: SAVE_PHOTOS_REPLAYS_PARKS.md 3.4 has "4 x 130-byte records".) ZenPlaza_Full's teleporter 0 is set (flags 1):
start (37.61, 2.01, -21.82), end (15.39, 16.76, -13.03), next to its two teleporter pieces; the other templates' records are zero / junk with
flags 0.

## 4. In the port

- `tools/park/convert_park_objects.py --archive <package>.big` (repeatable) converts the DLC packages' park models like parkassets.big and
  merges `private/parks/objects/index.txt` / `failed.txt` (2026-11-03: 143 DLC models, 0 failures, index 795 objects).
- `tools/park/export_park_templates.py` writes `private/parks/templates/<stem>.layout` (block A: `<arena> x y z yaw qx qy qz qw r g b`),
  `<stem>.objects.layout` (block B: `<arena> x y z yaw qx qy qz qw`), `<stem>.json` (every field) and `templates.tsv`. The first five
  columns are the deck viewer's user-park format (yaw in radians, `atan2(-row0.z, row0.x)`, exact when qx = qz = 0); old readers ignore the
  rest.
- `assets::merge_skate_object(map, object, position, rows, instance)` (rows overload) and `assets::park_piece_rotation(q)` place a piece
  with its full rotation; the yaw overload is unchanged (same arithmetic). Both drop stand-in collision triangles with no area once placed:
  the deck viewer's `WorldTriangle::from_vertices` rejects them and the map load failed ("Invalid RWCM collision triangle") for Zen with the
  old code; a float32 emulation finds such triangles in Downtown, DT Night, Industrial, Zen and Back Lot templates. Test:
  `tests/rendering/skate_map_tests.cpp merge_objects`.
- Not ported: DMO physics (block B objects are static props), the teleporters, the start matrix, the custom graphic. The paint tint
  is ported since 2026-11-03 (section 5).

## 5. How a placed piece is shaded (R unless marked; details and addresses: side-session notes `park-tint.md`)

- The tint is the piece's `i_tint_colour` (environmentpark{decal,diffuse,alphatest}_defaultVS c15 / c13 / c12 -> an interpolator the
  PS multiplies into lerp(diffuse^2, decal^2, decal.a)). Path: `sub_82868318` stores (r, g, b, 1) (tag 1: kWhite) -> `sub_828662B8`
  (82866514: a tint equal to (0, 0, 0, 1) at 830BD5C0, or a model in class `terrain_no_tint_models` (only `drpepperballoncan`
  2C701703000305E7), is replaced by `skatepark_presentation/tint` field FD2B311040A28477[index], 64 colours; index source NF) ->
  piece +208 -> `sub_82866980` render record +80 -> `sub_82869560` "TerrianPresEntity" +560 -> `sub_82868EB8` SetParameter(FE6AF735
  i_tint_colour, +560, 1) per mesh. No conversion on the way. Every template tint is a palette entry; none is black.
- The pieces have no lightmap. Their light is the park world's projected lightmap: `TheProjectedLightMapManager` (828110D0),
  `sub_8280FDC0` on world load: world field AA9212BDE5A603B4 (megaparklightmap, startparklightmap, downtownlightmap,
  industriallightmap; DLC zenplazalightmap, backlotlightmap, downtownlightmapnight) = data\content/textures/<name>.rx2 (miscboot.big /
  the DLC pack), 512 x 512 DXT1; fields A384.., 3B81.., 81A0.., 1101.. -> `sub_828101C0` rows of g_skateparkProjectedTransform from
  g_vLightDir (a projection along the sun onto the park's x / z box). PS: light = min(lerp(g_DynamicShadowColour, 1, CSM),
  lerp(g_ExponentialShadowColour, 1, exp term x sat(10 N.L)), projected lightmap) x 2.3956 x a normal-map hemisphere term.
- Gameplay inputs: both shadow colours (0.2, 0.2, 0.2, 1) (8232FA70, `827FFFB0` when S+0 != 1); g_CSMExpBias (0, 0, 0) because
  rendering/cascade_shadowmap authors none of its three fields (only csm_park_edit: 0.008, 0.008, 88), so the exponential term is 1.
- Port: `merge_skate_object(..., tint)` -> `SkateMaterial::park_tint`, viewer/src/retail_world.cpp (bank words 41, 42, 64..87),
  renderer/shaders/map.frag (park VS interpolators), tools/generate_world_shader.py (the three programs). docs/rendering/WORLD_MATERIALS.md.
