# skate.Park editor: placement validity (TU3), 2026-11-06

When may the held piece / prop / group be placed. Labels: **R** RECOVERED (read in TU3 code / data), **I** INFERRED, **P**
PROVISIONAL (port stand-in). IDA copy `research/private/tu3/symbols/sk83_tu3-pe-valid.i64`, dump script `pe-valid/valid_dump.py`
(parked_dump + `SKATE_VT`, `SKATE_VT_OF`, `SKATE_STOREOFF`, `SKATE_PAIR`, `SKATE_NAMESUB`), dumps `pe-valid/run1..run15`; earlier
dumps `pe-ops/run2` (0x8287C400 / 0x8287CAC8 / 0x828784A0). VMX read with `feature_dis.py` (ReXGlue operand order: `vmaddfp vD,vA,vC,vB
= vA*vC+vB`); 0x8286DE08 run concretely. Port: `assets/include/skate3/assets/park_validity.hpp`, `assets/src/park_validity.cpp`,
tests `assets/tests/park_validity_tests.cpp` (ctest `park_validity_tests`).

**Corrections to `godhand.md` 7** (R): the "6 socket slots" are six spawn-marker rays of the spawner piece; "asset kinds 6 / 9" are the
hit surface's physics category `(tag >> 7) & 31`; the "tile height compare" compares front- and back-face hit fractions of an upward
ray; TestPlacement's world query is a line from the leash anchor to the item position, not a box; the collision option ON is the
STRICT mode (pieces may not interpenetrate), OFF allows overlaps up to three deep.

## 1. Functions

| Address | Role | Label |
|---|---|---|
| 0x82889940 | TestPlacement(cursor, matrix, collisionFlag): provider[item vt+48].vt+56(item, matrix, flag); then if leash (C+128): line C+112 -> matrix row 3, ok = no hit | R |
| 0x8287CF00 | TerrainItemProvider vt+56 (vtable 0x82315808 slot 14) | R |
| 0x8287C400 / 0x8287CAC8 | terrain vt+60 pre-test (queues queries) / vt+64 test (reads results) | R |
| 0x8287DB88 | terrain vt+96: grow the overlap graph by the committed pieces' own overlaps (cache terrain+15208, set +15240) | R |
| 0x828784A0 -> 0x82878698 | clique test: Bron-Kerbosch with pivot, true when a maximal clique has > 3 vertices | R |
| 0x82878210 / 0x828783D0 | graph insert (a != b) / key set | R |
| 0x82883180 | ObjectItemProvider vt+56 (vtable 0x82315528 slot 14); vt+60 0x82882E68, vt+64 0x82883068 | R |
| 0x82879838 | GroupItemProvider vt+56 (vtable 0x823157A0 slot 14) | R |
| 0x82878BF8 / C80 / D58 / DB8 / E18 / E78 | query context: init / acquire 5 batches / Begin / End / Sync(run) / Release | R |
| 0x82C4C948 | `LWDynamicObjectMan` vt+48 (vtable 0x82323254 slot 12): DMO overlap by mask | R |
| 0x82885C90 | point inside any park volume, `|local| <= extent + margin` | R |
| 0x8275D4B0 | `Physics::World::World`: GroundPool (World+44, 128) and TerrainPool (World+48, 750) | R |
| 0x8275E3A8 | World vt+60: island(a4 & 1 ? +8 : +12 / +8)->AcquireLineBatch(n, World[16] ? 3 : flags) | R |
| 0x82764AB0 / 0x82764E08 / 0x82764F08 | Island AcquireLineBatch / mesh-vs-pool batch (vt+88) / AssemblyClusteredMeshBatch (vt+92) | R |
| 0x8276DA88 / 0x8276DBB0 / 0x8276D510 | ClusteredMeshLineBatch AddTest / GetResult / hit functor (facing filter) | R |
| 0x82770650 | line test over a pool: entry filter (id, flags & mask) | R |
| 0x8276E6B0 / 0x8276E798 / 0x8276E7B0 / 0x8276E7E0 | mesh batch AddTest / hit count / hit i (< 50) / overflow byte | R |
| 0x827712E0 / 0x827721D0 | mesh vs pool (owner, id, mask filters) / mesh vs one entry: `rw::collision::Overlap(tri, tri, 0)` | R |
| 0x82776238 -> 0x82775F58 | SkateParkView Add: the piece mesh into the TerrainPool `{owner piece, id -1, flags fl}` | R |
| 0x82880708 | catalogue build: the recipe row whose ComponentName is "Spawner" is stored at S+0x110+0xD0 | R |
| 0x825C79E0 (825C80FC) | editor entry: AddPiece(spawner id, spawn matrix) -> terrain+0x3B58 | R |
| 0x8286DE08 / 0x8286DC78 | spawn markers (six local matrices, workspace S+0x114) / install the spawn matrix | R |

## 2. Physics::World pools and batches (R)

`S+0xBC` is `Sk8::Physics::World` (IDA's "mFaceAnimDatabaseManager" is wrong). Pools: **GroundPool** World+44 (static world + the
fused park volume), **TerrainPool** World+48 (capacity 750; every committed piece's own ClusteredMesh with its matrix, entry +176 owner
= piece, +180 id = -1, +184 flags = fl). Batch flags (Island 0x82764AB0 / 0x82764E08): 1 GroundPool, 8 TerrainPool, 2 physics
assemblies (0x82764F08: AssemblyClusteredMeshBatch); World+16 set forces 3 (debug). Query context (0x82878C80, a3 = 1): ctx[0] =
vt+92(2, 2) assemblies; ctx[1] = vt+88(2, 9) GroundPool + TerrainPool; ctx[2] = vt+88(2, 8) TerrainPool; ctx[3] = World vt+60(4, 8,
1) line batch, TerrainPool; ctx[4] = World vt+60(6, 1, 1) line batch, GroundPool. TestPlacement's leash line: World vt+60(1, 1, 1).

**Line test** AddTest(from, to, id -1, facing, mask, extra 0, radius f1): record +0 from, +16 to, +32 radius, +40 id, +44 mask, +64
bit7 = facing & 1, bit6 = facing & 2. Pool filter (0x82770650): skip an entry when (test id != -1 && entry id != -1 && differ) or
**(entry flags & mask) != 0** (an exclusion mask). Functor 0x8276D510: if both bits, every hit; else `d = dot(to - from, hit
normal)`, accept when `fsel(d, bit6, bit7) != 0` (d >= 0 back face -> facing 2, d < 0 front face -> facing 1). Keep the smallest
fraction (+96); +100 the surface tag; GetResult = null when no hit. The radius is the "fatness" of the octree / cluster iterators
(0x82AD6EF0, 0x8276CE90) (I: the triangle test 0x82ADF5D8 is an exact segment test).

**Mesh test** AddTest(mesh, matrix, local AABB, all, owner, id -1, mask, 0): per pool entry overlapping the AABB: skip own owner,
id mismatch, (flags & mask) != 0; per entry `0x827721D0`: triangles of B in A's box, A's triangles in each, `rw::collision::Overlap(a, b,
padding 0)` (0x82AD4768: no overlap when the best separating direction shows a gap > fatness sum + padding, else the feature prism
test). First overlapping pair: owner appended (count < 50, else overflow byte +204 = 1), count++, next entry; with `all` = 0 the
search stops at the first hit. Hit count vt+32, hit i vt+36 (i < 50), overflow vt+40.

## 3. Piece flags fl (AddPiece 0x828662B8, R)
`fl = AllowCollision ? 1 : (no DMO locator ? 8 : 0)`; `fl |= 2` when IgnoreFuser or a locator exists. So normal pieces 8, AllowCollision
pieces (all Rails, Hubbas, Foliage, some Misc / DownTown / OTS / Branded) 1, bushes 3, locator pieces 2 (`(fl & 9) == 0`).

## 4. Terrain piece, 0x8287CF00 (R)

```
ctx = 0x82878BF8/C80/D58;  ok = vt+60(item, M, flag, ctx);  if ok { DB8; E18 (run); ok = vt+64(item, M, flag, ctx) }
if ok && flag == 0: ok = vt+96(ctx graph) && !clique>3(ctx graph)          // E78 release, graph freed
```
**vt+60 (0x8287C400)**, item = SelectableTerrain (+8 piece; vt+16 piece+0xB0 local bounds centre; vt+104 modelData+0x40 AABB; vt+84
serial):
1. If volumes exist: `c = M * centre` must be inside one with margin (0.03, 0.03, 0.03) (0x8208EA80); else return 0.
2. item+12 = `(fl & 9) == 0` (locator); batch B = locator ? ctx[1] : ctx[2].
3. If the piece has model data: item+13 = 1; ctx[0] AddTest(mesh, M, AABB, first, piece, -1, 0) (assemblies); `M'` = flag ? M with
   axis rows * 0.97 (0x8208F68C) and position + 0.03 * (R centre) (the bounds centre stays) : M; B AddTest(mesh, M', AABB, all, piece,
   -1, flag ? 8 : 0) -> item+20; B AddTest(..., flag ? 1 : 9) -> item+24.
4. item+28 = 1; `P = M * centre`, line P -> P + (0, 20, 0) (0x820996EC), radius 0.05 (0x82165A00) on ctx[3]: (front, mask 8) +32,
   (back, 8) +36, (front, 1) +40, (back, 1) +44.
5. If item id == S+0x110+0xD0 (the spawner, 0x8287E3F0): for the six markers `p_i` (workspace S+0x114, +0x30 + 0x40 i): line `M p_i` ->
   `M p_i - (0, 50, 0)` (0x8220E13C), radius 0.4 (0x82181B90), both faces, ctx[4] (GroundPool) -> +48..+68. Return 1.

**vt+64 (0x8287CAC8)** (`notInside(f, b) = !b || (f && f.t - 1e-6 <= b.t)`, 1e-6 at 0x82181A88):
```
r17 = notInside(+32, +36); r15 = notInside(+40, +44); r26 = r24 = 1
if item+13:
  r20 = ctx[0] hit; n1 = count(+20) != 0; n2 = count(+24) != 0
  if flag == 0: for the first hits of +20: piece serial p (0x82868B78) -> graph[serial] += p, graph[p] += serial
  r9 = locator ? n1 || n2 : (flag && fl & 1) ? n1 : n2
  r24 = flag ? (n1 || r17) && (n2 || r15) : 1
  r26 = !(r9 || r20);  if r26 && flag == 0: r26 = !overflow(+20)
if spawner: any marker hit with (tag >> 7) & 31 in {6, 9} -> return 0
return r26 && r24
```
Meaning (I): with the option ON a normal piece may not cut normal or locator pieces, an AllowCollision piece may not cut AllowCollision
or locator pieces (the 0.97 copy lets faces touch); a piece whose centre lies inside a piece it does not touch is refused (the upward
ray's first surface is a back face). With the option OFF only locator pieces may not be cut, at most 50 overlaps are tracked, and the
clique rule below applies. Locator pieces may never overlap anything (masks 8 + 1, or 0), GroundPool included. Any physics assembly
(DMO body, skater) in the piece refuses it.

**vt+96 (0x8287DB88)**: for each graph key that is a committed piece (`0x82866178`, piece+0xC0 == 0): its cached adjacency (+15208) or a
fresh query `vt+88(n, 8)` AddTest(mesh, piece matrix, AABB, all, piece, -1, 0), unscaled; overflow -> result 0; edges into the graph
and the cache (both committed). **0x828784A0**: Bron-Kerbosch(R {}, P keys, X {}) with pivot = smallest of P (else X); a maximal clique
reports `3 < |R|`. So four pieces overlapping each other are refused.

## 5. DMO, 0x82883180 (R)
vt+60 0x82882E68: volumes exist -> `M * centre` (item vt+16 = prop vt+60) inside with margin 0; item+40 = 1; lines P -> P + (0, 20, 0),
radius 0.05, ctx[3], mask 0: front -> +44, back -> +48. vt+64 0x82883068: `bad = back && (!front || front.t - 1e-6 > back.t)`; if not
bad: `bad = ILWDynamicObjectMan(0x830854A8).vt+48(prop id, M, item+24 ? 116 : 127)`; return !bad. No floor test: a floating DMO passes.
0x82C4C948 mask bits: 1 LivingWorldView VolumeTestAgainstDynamicObjects, 2 / 4 other DMOs (BuildOverlapIDList, tolerance 0.001) of
vt+108 true / false, 8 VolumeTestAgainstVehicles, 0x10 the local player (VolumeVolumeListOverlapTest), 0x20 / 0x40 the view's next two
tests; an unknown object id returns 0. item+24 = the provider Create's last argument (0x828827C0; meaning NOT FOUND).

## 6. Group, 0x82879838 (R)
Members (80-byte entries: item + matrix relative to the group): world = OrthoNormalizeRotation(relative x M); every member's provider
vt+60 into one context (AND, stop at the first 0); DB8; if ok: E18, every member's vt+64 (AND, stop); if ok && flag == 0: terrain vt+96
&& !clique. The context's graph starts as a copy of the group item's +6256 (NOT READ: P empty in the port).

## 7. Spawner and models (R / I)
- Spawner id: catalogue build 0x82880708 stores the row whose ComponentName equals "Spawner" (`StringNoCaseCompare`) at S+0x110+0xD0;
  retail `SkatePark_Spawner` 0x2C70170300030210 (component `Spawner`, arena 0x2C70170700030210). The editor entry creates it at the
  spawn matrix (terrain+0x3B58).
- Markers (0x8286DE08, run concretely): six identity matrices with positions (3, 0, -1.5), (1, 0, -1.5), (5, 0, -1.5), (3, 0, -4.5),
  (1, 0, -4.5), (5, 0, -4.5): a 3 x 2 grid in the spawner's 6 x 3 x 6 box. Surface categories 6 / 9 (6 = unrideable) are also the ones
  respawn refuses (`tools/deck_viewer/respawn.hpp surface_allowed`).
- modelData (piece+0x90 = cAsset+0xC): +0x40 / +0x50 the local AABB, +0x84 the collision volumes (0x82866F30 -> ClusteredMesh). In
  the RX2 it is the pegasus object 0x00EB000D (and its twin 0x00EB001D) from +0x20: identity matrix at +0x20, AABB at +0x60 / +0x70
  (I: layout match; equals the union of the model's mesh bounds on 20 sampled pieces, e.g. PlazaPad (-0.005, 0, -6)-(6.002, 3, 0)).

## 8. Port (`park_validity.hpp`)
Pure: `park_line_test` (TerrainPool), `park_mesh_overlap` (+ `park_triangles_overlap`, separating axes, touching overlaps: I),
`park_shrunk_rows`, `park_point_in_volumes`, `park_overlap_clique_exceeds`, `park_piece_flags`, `load_park_model_bounds`, and the
provider tests `park_test_piece` / `park_test_object` / `park_test_group` returning ok + the first failing check (reason order: HOST).
Callbacks (`ParkValidityWorld`): GroundPool line / mesh overlap, assemblies, LWDynamicObjectMan vt+48. Not wired into
`park_editor_host.hpp` yet (its `can_place` is still the Feng Shui `within_budget`).
PROVISIONAL: the terrain+15208 cache is recomputed (same edges); GroundPool entries are never masked; the group's initial graph is
empty; hosts pass the committed pieces without the held originals (the pick-up path 0x8287BF78 was not traced for TerrainPool
removal); `has_locator` (terrain+0x3B2C source NOT FOUND) is false; DMO bounds centre = model AABB centre (prop vt+60 not read).
Tests (Release, all pass): synthetic closed boxes plus real pieces: PlazaPad x2 (same spot -> inside, half overlap -> overlap,
adjacent / stacked -> ok, collision off -> ok), round rail on / through a pad (ok), rail on rail (overlap; off -> ok), rail inside a
pad (refused), 3 vs 4 stacked pads with collision off (ok / stack), the spawner on a pad (six hits, category 1 -> ok; 6 -> refused),
the safety-barrier DMO on the pad / floating (ok) / sunk (refused), the fl of pad / rail / bush.

## 9. Open
The prism step of `rw::collision::Overlap` (exact touching); what fills terrain+0x3B2C (DMO locators of pieces); the group item's
+6256 graph; item+24 of DMO items; GroundPool entry flags (WorldStreamerView 0x82776B58); whether a picked-up piece's original leaves
the TerrainPool before commit.
