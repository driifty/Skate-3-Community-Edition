# skate.Park editor: OBJECT OPERATIONS (TU3), research notes 2026-11-06

Source: IDA copy `research/private/tu3/symbols/sk83_tu3-pe-ops.i64`; dumps `research/private/tu3/symbols/pe-ops/run1..run17`
(`ops_dump.py` = parked_dump.py + `SKATE_VT`). Image reads with `tu3-mapped.bin` (base 0x82000000). Labels: R = RECOVERED (read in
code/data), I = INFERRED, NF = NOT FOUND. IDA's member names for the Simulation workspace are WRONG in this build
(`mTeleportManager`, `mFaceAnimDatabaseManager`, `mDmoSimManager` ...): trust offsets and code only.

## 0. Object map (R unless noted)

| Object | How reached | Role |
|---|---|---|
| Simulation `S` | `sInstance` | `S+0x110` = **ParkCatalog/registry manager** (IDA: "mTeleportManager"; created by `sub_82586FC0`; CRITICAL_SECTION at +0). See 3. |
| `S+0x124`?? / `SIM[1].vt` | `sInstance[1].vt` in pseudocode | **dropper manager** ("object dropper" sim object, the 0x8288xxxx cluster). Fields: +5200 (0x1450) held-item/selection manipulator, +5328 byte "fine tune", +5760..+5824 cursor matrix rows, +5872..+5964 (0x16F0..0x174C) Feng Shui block, +5992 (0x1768) sub-mode. |
| Terrain manager (class "TerrainDBManager", ctor `sub_82865898`, vtable 0x82315440, >= 15268 bytes) | `S->terrain` (passed as a1 to `sub_828662B8`) | pieces |
| `dword_830670A8` | global | **park backend**; +0x295 = **park dirty byte**; +0x250 = ?; +2780 current brand |
| `dword_83067074` | global | unlock/progression object (category 7 = skate.Park items) |

## 1. Function table

| Address | Role | Label |
|---|---|---|
| 0x828662B8 | **AddPiece(terrain, id u64, rows*, tint*, ghost byte)**; returns piece* | R |
| 0x82865108 | piece constructor (288 B object "Terrain Piece") | R |
| 0x82865230 | per-piece snap-point build (type-8 objects of the model, see 2.3) | R |
| 0x82865828 / 0x82865778 / 0x82865698 | piece collision-triangle cost (sums ClusteredMesh tris, recurses aggregate 0x80002) | R |
| 0x82866F30 | find the model's ClusteredMesh (0x80006) volume (inside aggregate 0x80002 if needed) | R |
| 0x828667C8 | `locator index of id` (hash at terrain+0x3B2C, -1 if none) | R |
| 0x82866178 | piece* by serial (hash at terrain+0x18, key = piece+0x94) | R |
| 0x828661E8 | remove the "current/last placed" piece (terrain+0x3B58) | R |
| 0x82866838 | remove piece by serial; unloads model when last user | R |
| 0x828671C0 | **rebuild collision**: Clear + re-Add every non-ghost piece | R |
| 0x82866008 / 0x82865FA0 | begin edit (flag terrain+0x3A88=0, rebuild) / end edit (flag=1, rebuild, clear lists) | R |
| 0x82865E68 | per-frame terrain update (called from SimUpdate1 0x82859E70, 0x828A2068, 0x828A2140) | R |
| 0x82866980 / 0x82866AD8 | rebuild render list (112-byte records) / selection ribbons + labels | R |
| 0x82866070 | rebuild piece octree ("TerrainPieceVolumeTree", rw::collision::Octree) | R |
| 0x82867638 | collision cost of the piece with model id X | R |
| 0x82867790 / 0x828679E8 / 0x82868318 / 0x828676F0 | park load: build pieces from block A / match / reader / writer | R (PARK_TEMPLATES.md) |
| 0x82884600 | DMO block B reader | R |
| 0x82885068 | spawn the read DMOs (calls 0x82883B78 or 0x82883828) | R |
| 0x82884890 / 0x82884F18 | collect live DMOs / block B writer | R |
| 0x82883828 | spawn one DMO as LW dynamic object (CensusMan::SpawnDynamicObject via `dword_83085498`) | R |
| 0x82883B78 | queue one DMO into the pending list (max 50) | R |
| 0x82883C98 | flush pending list (`AddLocatorsForStreamedLocatorChunk`) | R |
| 0x825876D0 | `Sk8::Dmo::SimManager::SpawnStatic` (DmoBody pair, limits 30/50) | R |
| 0x828844A0 / 0x82884570 | DMO cost (FPSCost, 10001 when model not loaded) / sort compare | R |
| 0x8287E588 | recipe lookup: (db, row) for an id; static db first, then dynamic db | R |
| 0x82BF3540 | recipe row binary search (52-byte rows) | R |
| 0x82BF3D48 / 0x82BF3EE0 / 0x82BF4090 | recipe row builders for file versions 1 / 2 / 3 | R |
| 0x8287E980 / 0x8287EBA8 | style hash / size class parsed from the model NAME | R |
| 0x82881B78 / 0x828822E8 | catalog: item count / item row by (super, sub, item) | R |
| 0x825D1480 | select catalog item (writes id into editor-state +96) | R |
| 0x825D1108/11C0/1280/13A8/1948 | prev super / next super / prev sub?? / prev type?? / cycle size filter | R (names I) |
| 0x82881D90/E68/F40/82060/82140/82228 | unlock queries on row slot 12 (Unlock tag) | R |
| 0x8288E430 / 0x8288EA18 / 0x8288EBE8 | Feng Shui: memory / DMO / terrain usage structs | R |
| 0x8288E860 / E8C8 / E930 / E998 / EB40 / ED40 / EF58 | Feng Shui ratios and the **CanPlace** test (EF58) | R |
| 0x8288F1B8 / 0x8288F048 | Feng Shui meter refresh (the 4 bar floats + warning byte) / id list of the selection | R |
| 0x825C6458 / 0x825C8E20 / 0x825C8F10 | OBJECTLIMIT popup (TOO_MANY_OBJECTS / GROUPSELECTFULL) | R |
| 0x8288D1F0 / D280 / D330 / D398 / D418 | move-to-cursor+commit / drop / cancel / pick-up / new-held | R (roles I) |
| 0x828891B8 / 0x82889B40 / 0x82889A98 / 0x82889D08 | create held item from list / from catalog item / destroy held / try commit | R |
| 0x8288B4E0 | dropper manager SetMode (1..3; 2 = move/held, 3 = group) | R |
| 0x82510850 | `DynamicObjectsBackEnd::ResetAllDynamicObjects` (open-world "reset all props") | R |
| 0x82C4B5F0 | `LWDynamicObjectMan::ResetDynamicObject(id)` | R (name) |
| 0x827765C0 | **SkateParkView fuse completion** (see 8) | R |

## 2. Terrain piece manager

### 2.1 AddPiece `sub_828662B8(T, id, rows, tint*, ghost)` (R; ASM read)
Registers: r28=T, r25=id (u64), r22=rows (4x16 B matrix: x,y,z axes + position), r23=tint vec4 ptr, r24=ghost byte, r19=`S+0x110`.
1. `sub_8287E588(id)` -> (db,row). If none: return 0 (unknown recipe id: nothing created).
2. If ghost == 0: under `S+0x110`'s critical section insert `id` into its registered-id set (`S+0x110`+0x4C) and set byte +0x28 (dirty).
3. Resolve the model: `sub_82BF3BD8(db, id)` gives the arena id (kInvalidAssetID -> use id itself). Look it up in T's hash at **T+0x3B0C** (key sum of the two words of the arena id) -> loaded asset id -> `assetRegistry = *(T+0xC)+0xEE10 ; GetRegAsset(assetId)`. `modelData = asset+0xC`. If the asset or data is missing: return 0 (caller must have streamed the model first).
4. Flags `fl` (becomes piece+0xE8):
   * row slot3 byte (AllowCollision) nonzero and != 0xFF -> `fl = 1`; else if `sub_828667C8(id) == -1` (no dynamic-object locator for it) -> `fl = 8`;
   * row slot4 byte (IgnoreFuser) nonzero and != 0xFF -> `fl |= 2`; also `fl |= 2` whenever a locator exists (`sub_828667C8 != -1`).
   (0xFF = "unset" default; the default cell pointers are 0x8206087E -> byte FF and 0x820CFB74 -> int -1.)
5. Tint: if `tint` (all 4 lanes, or'ed with the 4th lane preset) equals the zero vector at 0x830BD5C0 **or** `sub_828689F0(id)` says the model is not tintable, the tint becomes
   `skatepark_presentation[class 0xB9EF6CB598754D68, collection 0x7628C35B216 + ...(0x216767BB:0x7628C35B)]` attribute **0x40A28477** element
   `[index]` (a vec4: r,g,b and a 4th float), index = row slot1 int (**cap.FPSCost** of the static recipe, -1 -> 0). So the default colour of an untinted piece is
   palette[FPSCost or 0]; in the shipped static recipe only `ad_mallStoreSign` sets FPSCost (=39), everything else gets palette[0]. R (code); meaning I.
6. Allocate 288 bytes ("Terrain Piece") and call the ctor `sub_82865108(piece, id, modelData, rows, serial, fl, tint*, locatorIdx, tintable, ghost)`; `serial = qword_82FFED18++` (global u64 counter).
7. Insert piece* into the hash at **T+0x18** keyed by `piece+0x94` (serial): an eastl::fixed_hash_map with 709 buckets that never rehashes, the node goes to the head of bucket serial % 709 (0x8286B5B0); its walk order is the collision bake's and the save's piece order (collision_bake.md 2.4).
8. If ghost == 0 (committed piece):
   * collision: `view = (S+0xBC)->vt[8]()` then `view->vt[1](view, modelData, rows, piece, fl)` (= **SkateParkView add**, see 8);
   * `sub_828782E8(T+0x3B68)` (bumps a counter set), `cost = sub_82865828(piece)`, `T+0x3B50 += cost` (total collision triangles), `T+0x3B54 += 1` (committed piece count);
   * if `id == *(u64*)(S+0x110 + 0xD0)` (the park's start/"spawner"-like fixed id) then `T+0x3B58 = piece` (remember it).
   Ghost (preview) pieces get NO collision, are not counted, not in the registered-id set.
9. Returns piece*.

### 2.2 Piece record (288 B, ctor `sub_82865108`) (R offsets)
| off | content |
|---|---|
| +0x00..0x3F | matrix A (4 rows of 16 B: x,y,z axes, position) |
| +0x40..0x7F | matrix B (copy; the "moved" matrix) |
| +0x80 | byte: 0 -> use matrix A, nonzero -> matrix B (render list `sub_82866980`) |
| +0x88 | u64 recipe id (the id in the park block A) |
| +0x90 | model data ptr (RX2 model/collision data) |
| +0x94 | u32 serial (hash key) |
| +0xA0 | vec4 derived from model data +0x40 / +0x50 (bounds) (I: local AABB extent) |
| +0xB0 | vec4 derived from model bounds * 1.0 (I) |
| +0xC0 | byte **ghost/preview** (non-zero = not committed) |
| +0xC4 | float 1.0 (alpha) |
| +0xD0 | tint vec4 (r,g,b,w) |
| +0xE0 | byte tintable (R: `sub_828689F0`) |
| +0xE4 | 0 (**+0xE4 = 0, later 228? no**; see +0xE4 below) |
| +0xE4 | u32 selection state used by ribbons: 1..4 pick ribbon colours in `sub_82866AD8` (0 = none). Records with state 1 = "selected" (825D0BA8/825D0D18 test `== 1`). NOTE: the render list copies it into record +0x64. (the ctor zeroes +0xE4; IDA shows it as piece+228) |
| +0xE8 | flags `fl` (1 collision, 2 no-fuse, 8 no locator) |
| +0xF0 | u64 locator index (-1 none) |
| +0xF8..+0x110 | zero (render handles, set later) |
Render record built in `sub_82866980` (112 B, at renderlist+0x46E0 + 112 n; count at +0x19900; capacity 772 records): +0 matrix, +0x40 u64 `modelData+0x60`, +0x48 serial, +0x4C alpha, +0x50 tint, +0x60 byte, +0x64 selection state.
Ribbon labels (<= 32, 80 B each at +0x18F00) only while `T+0x3AC4 == 1`: text = localized `ID_SKATEPARK_OBJECT_*` of the id.

### 2.3 Model-side data used per piece (R)
`modelData+0x84` -> list; each element has +0x40 type and +0x44 volume/mesh ptr. **Type 6 = collision volume**; volume+0x20 -> {0x80006 = ClusteredMesh, 0x80002 = aggregate of volumes}.
`sub_82866F30` picks the ClusteredMesh volume (inside an aggregate if present); that volume's `+68` is the mesh used by SkateParkView. So the model RX2's 0x00080006 ClusteredMesh IS used as is, with the piece matrix (rows) as transform (see 8).
`sub_82865230`: objects of type **8** in the model (`+0x60 == 8`) are **snap points** (cap.AdvanceSnap): ones with `+0x64 == 0` become 96-byte objects (vtable 0x823153E4: byte+4 = AdvanceSnap flag, matrix +0x10..+0x4F) in vector `piece+0xF8`; ones with `+0x64 = id != 0` are grouped by that id (hash) into 272-byte edge/line objects (vtable 0x82315410, up to 4 points each, AABB expanded by 0.005, `sub_82871330`) in vector `piece+0x108`. Used by the editor's snapping (cursor topic).

### 2.4 Limits and totals (R)
* Pieces: no hard cap at load. Feng Shui caps (section 6): **748 pieces**, **200000 collision triangles**. Render-list capacity 772.
* `T+0x3B50` total committed collision triangles, `T+0x3B54` committed piece count (maintained by AddPiece/remove: `T += cost` / `-= cost`).

### 2.5 Remove, move, re-tint, edit mode
* Remove by serial `sub_82866838(T, serial)`: find piece; if committed (+0xC0==0) subtract cost and count; `sub_8286AD20` frees piece; erase from hash; if no other piece uses the same model id (+0x8C compare) call `sub_8287F2C0` (release the model); if committed run `sub_828671C0` (collision rebuild). `sub_828661E8` = same for `T+0x3B58`/last placed piece, then clears `T+0x3B58`.
* **Move**: no in-place API found. A held piece is a ghost (+0xC0=1) whose matrix is rewritten by the dropper manager; "commit" creates a fresh committed piece via AddPiece and the old one is removed (I; consistent with 828891B8 -> handler vt[5] Create and 82889A98 -> vt[8] Destroy).
* **Re-tint / style / size change**: also remove + AddPiece with another id (style/size/visual variant) or tint (colour). I.
* **Edit mode**: `sub_82866008` sets T+0x3A88 (=15112) to 0 and calls `sub_828671C0`; `sub_82865FA0` sets it to 1, rebuilds and clears. While 15112==0, `sub_82865E68` rebuilds render list + ribbons every update.

## 3. Catalog manager (`S+0x110`) and recipe DB (R)

Recipe DB rows are 52 bytes = 13 pointers ("CAPPartDB", `sub_82BF31D8`, attribute names at 0x820CF928..0x820CF9BC: AdvanceSnap, AllowCollision, ComponentName, DescriptionID, DlcID, FPSCost, IgnoreFuser, IsColorizable, IsHidden, IsLogoable, ModelID, ModelName, Unlock). File version 3 (`sub_82BF4090`, 32-byte record) maps:
| row slot (+off) | cell | meaning |
|---|---|---|
| 0 (+0) | u64 at rec+0 | ModelID (sort key; `sub_82BF3540` binary search) |
| 1 (+4) | i32 rec+8, default -1 | **FPSCost** |
| 2 (+8) | byte rec+12, default FF | AdvanceSnap |
| 3 (+0xC) | byte rec+13 | AllowCollision |
| 4 (+0x10) | byte rec+14 | IgnoreFuser |
| 5 (+0x14) | byte rec+15 | IsColorizable (I: alphabetical order) |
| 6 (+0x18) | byte rec+16 | IsHidden (I) |
| 7 (+0x1C) | byte rec+17 | IsLogoable (I) |
| 8..12 (+0x20..0x30) | u16 string indexes rec+18, 20, 22, 24, 26 | ComponentName (+0x20), DescriptionID (+0x24), DlcID (+0x28), **ModelName (+0x2C)**, **Unlock (+0x30)**; strings via `sub_82BF4498(db+0x20, idx)`, 0xFFFF = none |
Slot 0..7 order is alphabetical among the non-string cells; confirmed for slots 1, 3, 4, 11, 12 by use. Slots 2, 5, 6, 7 are INFERRED.
Static XML (`static_db_xbfdba595_000.xml`, 542 mods) values (R, counted): Unlock set on 502 pieces (`skatepark_unlock_startpark` 202, `_plaza` 166, `_industrial` 94, `_stadium` 21, OTS and drpepper_3 rest), AllowCollision "True" 181, AdvanceSnap "True" 180 (+1 "False"), IgnoreFuser "True" on he_Bush, hc_Hedge, hd_Shrub, FPSCost 39 on ad_mallStoreSign. Dynamic XML (119 mods): FPSCost 11000 on 6, Unlock on tmobile_1 and drpepper_3.
`sub_8287E588`: iterate static db groups (`**(db+36)` groups) with `sub_82BF3540`; if not found the dynamic db (`DmoSim` +0x1918 -> +8). The resulting `db` pointer identifies the kind: **db == static db (`S->0x...+8`) -> terrain piece; else DMO** (used everywhere: `sub_82882378`).

Catalog (editor-state sub-object at FE state +80): a1[5] = number of super categories, a1[6] current super, a1[7] sub count, a1[8] current sub, a1[9] item count after size filter, a1[10] current item, a1[13] per-sub saved item index, +96 u64 selected id, +104 isTerrain, +108 ready. Categories = attrib class 0x...(195506748 = 0xBA7E... `sub_82865CF0` key 0xBCFAA75D) collections; size filter `catalog+0x?`: `[12].SimBroadcaster` field cycles 1 -> 2 -> 3 -> 1 (0 and 4 stay) in `sub_825D1948` (=RefreshSize); `sub_82881B78` counts items matching the filter using `sub_8287EBA8(name)`.

## 4. Item variants (R)

* **Visual types** `GetNumVisualTypes` (0x825B5D78) = `sub_82877828`: count of collections of class 200586512 (=0x0BF4B510... ) whose attribute **0xE110094B** (824299062 = 0x3 ...; value 824299062 `Attrib::GetData`) is non-zero. `GetCurrentVisualTypeIndex` (0x825B5DA8) = int at `(FE substate +0xD8)+0x88` (136). `GetVisualTypeName(i)` (0x825B5DD8): `sub_82877998(i)` = i-th collection with a non-zero attribute 0xE110094B, then string attribute 0x...(-2078334295 = 0x8429...) -> `"ID_SKATEPARK_VISUALTYPE_" + name` uppercased, "ID_STRING_MISSING" if none.
* **NextType / PreviousType** are dropper modes 10/11 (`FEObjectDropperScreenMode_NextType/PreviousType`, table 0x8302C440). The sim side is part of the 0x825C61F8 mode handler (UI agent); the data effect: the NEXT visual type changes the model id of the held item to the sibling model with the same base name and a different STYLE suffix (see next bullets), or the same item with another size.
* **Size** `GetSize` (0x825B60C8): model name (row slot 11) split at `_`: if the first `_` is at index 2 (two-letter sort prefix) the 3rd token is compared (case-insensitive) with `sm`/`sml` -> 1, `md`/`med` -> 2, `lg`/`lrg` -> 3, else 0 (`sub_8287EBA8`). `GetCurrentItemSizeInfo` (0x825B64E0) = localized `ID_SKATEPARK_ITEM_SIZE` formatted with the held item's 3 float dimensions: `(*(obj+20))(&dims)` -> (x, y, z, 0); **RefreshSize** = dropper mode 24.
* **Style** `GetStyle` (0x825B6170): `sub_8287E980(name)` FNV hash of the part after the first `_`: **1092199862 (0x41275...)->"industrial"**, **1556965238 -> "uni"**, **-1728725025 -> "downtown"**, else "invalid". `sub_8287E980` itself: the NAME suffix (text after the first `_`) is compared with the same attribute set (class 200586512, attr 0xE110094B) to find a sibling collection. Real style change (`IsStyleChangeAllowed` 0x825B6688 -> `sub_825D0BA8`): among the SELECTED pieces (state == 1) any whose model name yields a style hash != -1. The model id of the new style = the recipe sibling whose name equals base + style suffix (e.g. `ba_bigstairs_lrg_Downtown` / `_Industrial` / `_University`, exactly the triple in the static recipe). I (matching), R (hash test).
* **Colour** `GetColour` (0x825B62B8): array of 3 ints = `(int)(255 * rgb)` of `skatepark_presentation` attr **0x40A28477 [colourIndex]`, colourIndex = `(FE substate +0xD8)+116`. `ColourPicker_GetColourIndex` (0x825A6330) returns that +116 value. `ColourPicker_GetNumColours` (0x825A6178 -> `sub_825CF010`) = element count clamped to **64**; `ColourPicker_GetColours` (0x825A61A0) = the whole palette as `3*n` ints (0..255). `SwatchRenderer_SetColour(i, r,g,b)` (0x825A6038) only writes the swatch UI table. Applying a colour: `IsColorChangeApplyAllowed` (0x825B65C0 -> `sub_825D0D18`): at least one selected terrain piece (state 1) with no dynamic locator and **piece+0xE0 (tintable) != 0** and the model colourable. `IsColorChangeApplyAllAllowed` = `!(editorstate+540 & 2)`, `IsColorChangeBackAllowed` = `!(editorstate+540 & 1)`, `IsPropertiesMenuAcceptButtonAllowed` = `!(editorstate+540 & 0x200000)`. Popups `ID_SKATEPARK_APPLY_ALL_COLOUR` / `_STYLE` (0x825D07C0 / 0x825D0890) ask before applying to all selected.
* **IsColorizable / IsLogoable** are row cells (slots 5/7); **no consumer of IsColorizable found** (the tintable flag used in code is `sub_828689F0`, which tests model class `terrain_no_tint_models`). NF for IsColorizable.
* **Branding** `GetNumBrands` (0x825B5D40) = constant **7**; `GetBrandName(i)` (0x825B5BE8) = `ID_SKATEPARK_BRAND_{OFF,LOCAL,ONLINE,USERCREATED1..4}` for 0..6, "#N/A" above; `GetCurrentBrand` (0x825B5D28) = `*(dword_830670A8 + 2780)` (the park backend graphic source, = block graphic setting in PARK_TEMPLATES 3).

## 5. Selection, duplicate, copy / paste / undo, delete, reset

* Editor-state flags (FE state object, read by natives): +716 byte = **duplicate mode on**, +717 = **fine tune mode on** (`IsDuplicateModeEnabled` 0x825B67A8: state 55 in stack -> `*(group+88)`; else +716; `IsFineTuneModeEnabled` 0x825B6740: state 55 in stack -> false, else +717). FE state 55 = the group/selection sub-state. `IsDuplicateModeAllowed` (0x825B6818) = true in state 55; else `sub_825CDAD8`: some selected item (state field <= 1 in the 112-byte selection record at +100) whose DMO locator exists (hash at sim `+0x...1893`, value != -1) or whichever is duplicatable (I).
* **Selection list** = `sub_8288D840(mgr, vec, ...)`: `obj = mgr+5204 ?: mgr+5200; obj->vt[0x30]` gives kind (0 = DMO, 1 = terrain, 2 = group) and the handler `mgr+8+4*(kind+2)`'s `vt[0x4C](obj, vec)` fills a vector of **112-byte records**: +0..0x3F matrix, +0x40 u64 recipe id, +0x48 piece serial, +0x64 u32 state (1 = selected), +0x68 byte flag. `IsAnyItemHighlightedSelected` (0x825B5F50) = `mgr[0x1450 ptr] != 0 || mgr[0x1454] != 0`; `IsItemSelected` (0x825B5F80) = `mgr+0x1450 != 0`; `IsSpawnerPresent` (0x825B5D48 -> `sub_8288DCC8`) = selection non-empty (calls `sub_8288D840`).
* Held item API (kind handlers, `mgr+0x84 array[kind]`): vt+0x14 Create(list,count,matrix,flag), vt+0x20 Destroy, vt+0x24 TryCommit(obj,0) (`sub_82889D08`), vt+0x30 Clone. `sub_828891B8(mgr, list, useListMatrix)`: if list non-empty: destroy old held; matrix = identity or list matrix (+0x10..+0x4F) when `useListMatrix`; kind = list[0].state if count<=1 else **2 (group)**; `held = handler[kind]->Create(...)`; apply cursor pose; if `mgr+0x110 != 0` run `sub_828877A0`. `sub_8288D1F0` = move cursor-attached item then `828891B8`.
* **Group select limit**: popup `ID_SKATEPARK_GROUPSELECTFULL` via `sub_825C8F10` (from `sub_825C84A8`) when the group list cannot take more.
* Delete: dropper mode 18 (`FEObjectDropperScreenMode_Delete`) -> handler (FE 0x825C... / `sub_825CB440` exit path) -> held `Destroy` + `RemovePiece(serial)` (section 2.5) or DMO remove (`LWDynamicObjectLocatorMan::RemoveAllLocators` / locator remove). R for the terrain removal, I for the UI entry.
* **Undo/Redo, Copy/Paste**: only the quick-menu enable modes exist (`EnableCopy/Paste/Undo/Redo`, table 0x8302C4B8). **No undo stack, copy buffer or its depth found** in the 0x8287-0x8289 and 0x825C-0x825D clusters; the natives list has no Undo/Redo/Copy/Paste entry (they are APT-side buttons that send FE commands). NF. Copy of a selection is most likely the same selection-list vector (112-byte records) being re-created with `828891B8` at the cursor (I).
* **Reset object / reset all**: `ID_PHONELIST_RESET_ALL_OBJECTS` has no code reference in the dumped strings (string is APT-side). Backend op: `DynamicObjectsBackEnd::ResetAllDynamicObjects` (0x82510850): clears `LWDynamicObjectLocatorMan` persistence queue and hash, `RemoveAllLocators`, `RecreateStreamedLocators` (restores every DMO to its authored locator). `LWDynamicObjectMan::ResetDynamicObject(id)` (0x82C4B5F0) resets one object and its recursive reset list (volume overlap test against the local skateboard). Other backend entries: `LoadData` 0x82510520, `SaveData` 0x82510698, `DefaultData` 0x825107B8. Strings "Save Skatepark state" / "Restore skatepark state" / "Load/Unload Skatepark DMO Bank" are DataSystem restore points (no code xref found).

## 6. Feng Shui budget (R; floats decoded)

Block at dropper manager `+0x16F0` (all offsets below relative to the block; the byte at block+0x5C is what `IsFengShuiShowingWarning` (0x825B57B8) returns, read as `[[S+0x124]... + 0x174C]`).
Three structs filled by `sub_8288F1B8` (meter refresh, caller 0x8288BAF0) or by the CanPlace test `sub_8288EF58(list, ghostFlag, count)`:

**S1 memory (`sub_8288E430`, 8 words at +0x00)**: [0] limit A = world attribute 0xC1... (-1049445737) `<< 20` bytes, default **31457280 (30 MiB)**; [1] limit B = attribute 862347293 `<< 20`, default **104857600 (100 MiB)**; [2],[3] = sum over the *candidate list's models* of per-model (memory, vram) cost (`sub_8287ED10` -> `sub_82BF3B68`, table at cost-db `+0x34` with 16-byte entries {id u64, +8 mem, +12 vram}); [4],[5] = same sum over the terrain models of the park; [6],[7] = over the DMO models (`sub_8287F438`).
Ratios: `E8C8 = max(S1[2]/S1[0], S1[3]/S1[1])`, `E860 = max(S1[4]/S1[0], S1[5]/S1[1])`, `E930 = max(S1[6]/S1[0], S1[7]/S1[1])`.
CanPlace part 1 (`E998`): `E8C8 + E860 <= 1.0` **and** `E8C8 + E930 <= 1.0` (1.0 = float at 0x8231A844).

**S2 DMO counts (`sub_8288EA18`, 6 words at +0x20)**: [0] = **47**, [1] = existing DMO count (`DmoSim+0x1908`), [2] = DMOs in the candidate list (items whose recipe db != static db), [3] = **48**, [4] = number of existing movable DMOs (`vt+176 == 0` over the model map) + [1], [5] unused.
CanPlace part 2 (`EB40`): `max(S2[2]/S2[0], S2[2]/S2[3]) + max(S2[1]/S2[0], S2[4]/S2[3]) <= 1.0`.

**S3 terrain (`sub_8288EBE8`, 6 words at +0x34)**: [0] = **200000** collision triangles, [1] = existing `T+0x3B50`-style total (from `S+0x...1898` struct), [2] = candidate terrain triangle cost (sum of `sub_82867638(id)` of terrain ids, or the explicit `a4` when `ghostFlag`), [3] = **748** pieces, [4] = existing piece count, [5] = number of terrain items in the list.
CanPlace part 3 (`ED40`): `max(S3[1]/S3[0], S3[4]/S3[3]) + max(S3[2]/S3[0], S3[5]/S3[3]) <= 1.0`.
`sub_8288EF58` returns true only if all three hold. False -> beep (key 0x9A81F2E6) + `ID_SKATEPARK_OBJECTLIMIT_WARNING` popup (`sub_825C6458`, description `ID_SKATEPARK_TOO_MANY_OBJECTS`, one ID_COMMON_OK button). The same popup fires when committing a held item fails.

**Bars (`sub_8288F1B8`)**: floats stored at block +0x4C, +0x50, +0x54, +0x58 and byte +0x5C:
* +0x4C = `max(E8C8(S1), max(S3[1]/S3[3]?...))` i.e. terrain EXISTING bar: `max(memTotal, max(tris_existing/200000, pieces_existing/748))`;
* +0x50 = terrain NEW bar: `max(E860, max(S3[2]/S3[0], S3[5]/S3[3]))`;
* +0x54 = DMO EXISTING: `max(E8C8, max(S2[1]/S2[0], S2[4]/S2[3]))`;
* +0x58 = DMO NEW: `max(E930, max(S2[2]/S2[0], S2[2]/S2[3]))`;
* **warning byte +0x5C = (bar4C + bar50 > 0.75) || (bar54 + bar58 > 0.75)** (0.75 = float at 0x821814A0).
(The exact maxima were derived from ASM fsel chains; the grouping into terrain/props bars matches the APT's "smackable vs terrain" bars. Mapping of the 4 floats to the UI bars: I.)
Per-model costs: `FPSCost` is **not** the Feng Shui weight of static pieces (static weight = collision triangle count via `sub_82865828`); for DMOs `sub_828844A0` returns the recipe FPSCost (11000 for 6 objects -> over the 10000 load cutoff) or 10001 if the model is not loaded.
Load-time DMO filter (`sub_82884600`): sorts records (`sub_82884570`: by float +0x14 then cost), keeps at most the first **30** (index > 29 dropped) and drops any with cost > **0x2710 = 10000**; applies only when `sub_82743FC0()` (online/plasma check) is true.
DMO runtime lists: pending spawn list 50 (0x32) records of 128 B (`DmoSim+0x1D50`); `Dmo::SimManager::SpawnStatic` caps the DmoBody list at 50, or **30 when its first arg is 0**; meshes with > 26 (0x1A) parts rejected; each DMO gets two `DmoBody` (0x70 B) objects.

## 7. Unlock checks, collision, spawner, teleporters

* Unlock tag = row slot 12 string; hash = FNV-1/32 (basis 0x811C9DC5, `h = (h * 0x01000193) ^ c`). Calls on `dword_83067074`: `sub_82503AE0(obj, 7, hash, 1)` (is unlocked/usable; `sub_82882060`), `sub_82503B60(obj, 7, hash)` (newly unlocked; `sub_82882140`), `sub_825041F8(7, hash)` / `sub_82503E10(7, hash, 0)` (`sub_82881D90` / `E68` / `82228`, check against the unlock collection class -2014872153). Empty tag -> unlocked. `GetItemsUnlocked` 0x825B5180, `GetItemsNewlyUnlocked` 0x825B5320, `GetTotalItemsUnlockedForSubCategory` 0x825B4E20 use these. `GetUnlockString` (0x825B5FA8) = `"ID_" + upper(Unlock tag string)` (e.g. `ID_SKATEPARK_UNLOCK_PLAZA`). Popups for locked parks/assets: `ID_SKATEPARK_ASSET_PROGRESSION_LOCKED`, `_ASSET_DLC_LOCKED`, `ID_SKATEPARK_DRPEPPERLOCKEDASSET` (strings 0x822140E4..0x822141B4, no direct xref).
* `IsCollisionUnlocked` (0x825B6290) = **always true** (R: body is `CreateBoolean(true)`); `GetCurrentCollisionState` 0x825B5688, `GetCurrentSnapState` 0x825B5650 read the cursor/held-item flags (UI agent).
* **Spawner**: `IsWorldSpawner` (0x825B54F0) = FE state 55 ("group/world spawner") is in the stack (name misleading; this is the open-world dropper vs park editor flag). `IsSpawnerPresent` = see section 5. A "skate spawner piece" is the static `Spawner` component (`<comp n="Spawner">`); `T+0x3B58` remembers the piece whose id equals `*(u64)(S+0x110+0xD0)` (probably the fixed spawner id; the value is set at runtime, NF).
* `IsCurrentItemTerrain` (0x825B54C0 -> `sub_825CCB38`): selected catalog item is terrain: `sub_828667C8(id) == -1` (no dynamic locator) and the recipe's db is the static db (`sub_82882378`).
* **Teleporters (block E)** are NOT pieces of the terrain manager: reader `sub_8286D410/8286D338`, `anonymous::Read` 0x828E1AF0 (PARK_TEMPLATES 3.6). Their editor placement is the static `Teleports` component pieces (`qa_SkateParkTeleportStart1` / `qb_..End1`, RX2 type 1 markers, recipes in `static` XML). Link between the placed marker pieces and block E: NF.

## 8. Collision when pieces change (as asked: when does SkateParkView rebuild?)

R facts: `view = (S+0xBC)->vt[8]()` (IDA labels `S+0xBC` "FaceAnimDatabaseManager"; the call shape is `obj=*(S+0xBC); view=((vtable of obj)+0x20)(obj)`), then `view->vt[1]` = Add, `vt[2]` = Clear. The SkateParkView function table is at **0x82348FA0..**, entries are (function, tag word) pairs: 0x82775F58, 0x82775FC8, 0x827760E0, **0x82776238 (Add: ClusteredMeshData::Reset(entry[count++], vol, vol+68 mesh, matrix, piece))**, **0x82776288 (Clear: notify listeners, count = 0)**, **0x827762D0 (setup of the "fuserJob": sets name, callback 0x82659880 which calls `vt[3]`)**, 0x827763B0 (plane clip helper), **0x827765C0 (fuse completion/build, table slot at 0x82348FD8)**, 0x82776AD8 (free previous fused volume: `GroundPool::RemoveVolume` + free), ...
Callers: **Add** runs once per committed piece inside `sub_828662B8` (every placement and every park-load piece); **Clear + Add-all** runs in `sub_828671C0`, i.e. after every remove (0x828661E8, 0x82866838), at edit begin/end (0x82866008, 0x82865FA0) and from 0x8255CF78/0x8255D3B8/0x8255D430/0x825C79E0/0x82709A90/0x828672C8 (park load/reset/exit paths). The fuse itself (`827765C0`) is queued by the "fuserJob" machinery (0x827762D0) and the view's dirty flag (`view_obj+0x28 == 1`, set by `sub_828933F8` inserts under the object's critical section); who ticks the job each frame (World::Update at 0x8275D4B0 constructs the view): NF. So: INFERRED rebuild trigger = every Add/Clear sequence marks the view dirty; the fuse (all pieces with `+184 & 2 == 0` merged at weld tolerance 0.02, builder constant -0.2 at builder+456) re-runs asynchronously on the job manager and replaces the previous fused volume. DMO collision is separate (per-object DmoBody, not fused).

## 9. Park dirty flag (R)

Byte **`*(dword_830670A8 + 0x295)`**. Set to **1** by the editor FE-state edit actions (stb at 0x825C8570 in 0x825C84A8 (group select/ duplicate-paste path), 0x825C9AD4 in 0x825C9818 (new-item place), 0x825CA8B0 and 0x825CA9C8 in 0x825CA178 (move/place/pick), 0x825CAFAC in 0x825CAC18 (properties: colour/style/delete), 0x825CC478 in 0x825CBB18 (place/delete)). Cleared to **0** by 0x825D269C (callback `sub_825D2670` of the discard popup) and by backend reset/load (0x82510F38 in `sub_82510C10`, 0x82511400 in `sub_825113D8`). Readers: `sub_825D2588`, `sub_8261F9D8`, `sub_826203F8`: `if (flag == 0) -> leave without prompt (sub_825D26C8 / return 0) else popup ID_SKATEPARK_DIRTY_TITLE / ID_SKATEPARK_DIRTY_DESC, 2 buttons`.

## 10. Open / not found
* The class behind `S+0xBC` and the exact job tick of the fuse (section 8).
* Undo/redo stack, copy buffer, their depths (NF; likely not stack-based beyond one level; the APT only has Undo/Redo enable flags).
* Row slots 2, 5, 6, 7 attribution (alphabetical order assumed), whether `IsColorizable`/`IsLogoable` have any C++ consumer (none found).
* Exact object count cap for pieces beyond Feng Shui (748 pieces / 200000 tris) and for DMOs (47/48, load cut 30, spawn list 50).
* Which float is which UI bar (I), and the cost-db table (`sub_82BF3B68` source) provenance.
* Teleporter marker piece <-> block E link; the fixed id at `S+0x110+0xD0`.
* ObjectDropperItemInfo (0x82445170) / TelemetryInfo (0x82446318): Plasma XML telemetry schema, only field-hash switch (cases 78, 89809, 97516); no placement logic.
