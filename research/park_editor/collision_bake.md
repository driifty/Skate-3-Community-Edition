# skate.Park run-time collision bake (TU3) - combined ClusteredMesh for all placed terrain pieces

Research only, TU3 addresses. Labels: RECOVERED = read in code/data, INFERRED = deduced from code with a stated gap, NOT FOUND.
IDA copy: `research/private/tu3/symbols/sk83_tu3-pe-bake.i64`; dumps `research/private/tu3/symbols/pe-bake/run1..run8` (+ helper scripts `names.py`, `scan.py`, `dis.py`).
Hex-Rays prints VMX128 operands off by +32 (v93 is really v61 etc.) and mislabels some constants (ROPA::cv_Gravity = 2.0f, DEFAULT_DECAY_TIME = 1.0f, etc.). All constants below were read from the image.

## 0. Result in one paragraph (what the port must reproduce)

SkateParkView (0x827765C0) concatenates every piece mesh into ONE triangle soup in world space, welds vertices closer than 0.02, drops degenerate triangles and
coincident back-to-back faces from different pieces, re-derives the triangle adjacency from scratch (so piece boundaries become ordinary interior edges),
re-encodes every edge byte (angle code, convex 0x20, vertex-disabled 0x40) from the new adjacency, then partitions into 255-vertex clusters (KD tree, bottom-up merge)
and writes an uncompressed (compression 0, float4 vertices) ClusteredMesh with 16-bit per-triangle surface IDs and no group IDs.
The edge bytes of the source pieces (0x62 on boundary edges etc.) are NOT carried over: 0x82872D70 only copies vertex indices and the surface ID of each triangle.

## 1. Function table

| Address | Role | Label |
|---|---|---|
| 0x827765C0 | SkateParkView rebuild: gathers meshes+transforms, builds params, calls 0x828728B8, CreateAggregateVolume, ClusteredMeshData::Reset | RECOVERED |
| 0x82872810 | default ctor of the params block (0x44+ bytes) | RECOVERED |
| 0x82776348 | `AddPlane(this, vec4 n, float d, vec4 a, vec4 b)` = vtable[8] (vtable base 0x82310560, slot at 0x82310580); max 6 entries at view+0x370/+0x3D0/+0x3F0/+0x450, count at +0x4B0 | RECOVERED |
| 0x828728B8 | bake driver: counts, scratch alloc 0x1600000, builder ctor, feed meshes, build, free | RECOVERED |
| 0x82872D70 | adds one input mesh (decodes clusters, transforms vertices, emits 20-byte triangle records) | RECOVERED |
| 0x8277E650 | "next unit" iterator over a cluster's unit stream | RECOVERED |
| 0x82AC0380 | ClusteredMeshBuilder ctor (492 bytes); allocs vertex (12B), tri (20B), 4B arrays | RECOVERED |
| 0x82876188 | the build pipeline (stage order in section 3) | RECOVERED |
| 0x82AC0850 | tolerance auto-scale (skipped, params+4 == 0) | RECOVERED |
| 0x82AC10E8 (+0x82AC0CE0, 0x82AC0EB8, 0x82AC09F0, 0x82AC0DC8, 0x82ABFF68, 0x82AC5098) | vertex weld (grid hash + min-index remap) | RECOVERED (grid details INFERRED) |
| 0x82AC2010 (+0x82AC1EB8, 0x82AC21D8) | degenerate removal; tri records 24B; edge records; vertex->tri sorted pair table | RECOVERED |
| 0x828755B8 (+0x82875438) | removal of coincident opposite-facing faces of different meshes | RECOVERED |
| 0x82875B20 / 0x82875CA8 | edge matching (best neighbour per edge) | RECOVERED |
| 0x82874248 / 0x82890E20 (+0x82873EA0, 0x82874070, ...) | plane / underside edge re-evaluation (depends on unknown ctx floats) | RECOVERED structure, constants NOT FOUND |
| 0x82AC00A0 | edge value m = f(nA, nB, edge) | RECOVERED |
| 0x82AC2438 / 0x82AC2390 / 0x82AC0140 | edge byte encode (angle code, 0x20, 0x1A, 0x9A) | RECOVERED (log2/acos approximations) |
| 0x82875200 (+0x828746A8, 0x82874DC8, 0x82874CD0, 0x82874B08, 0x828749C0) | vertex-disable pass (sets 0x40 in edge bytes) | RECOVERED |
| 0x82AC2BE8 | unit list: one unit per live triangle + AABB (quad merge 0x82AC2540 not used) | RECOVERED |
| 0x82AD5EE0 / 0x82AD5BC0 / 0x82AD5490 | KD tree over unit AABBs | RECOVERED structure, split heuristic INFERRED |
| 0x82AC3918 / 0x82AC30C8 / 0x82AC2E18 / 0x82AC2F20 / 0x82ABFA18 / 0x82ABF8F0 | cluster partition (bottom-up merge, <=255 verts) | RECOVERED |
| 0x82AC3B10 / 0x82AC3E08 / 0x82AC3EA8 / 0x82AC3590 / 0x82ABF9A0 | per-cluster compression, size, serialization, unit encoding | RECOVERED |
| 0x82891198 / 0x82AC88D8 | allocate + initialise ClusteredMesh header | RECOVERED |
| 0x82869D10 / 0x8286A418 / 0x8286B5B0 / 0x8286A5E8 | terrain hash (TM+0x18): fixed_hash_map ctor (709 buckets, never rehashed), base ctor, insert at the bucket head, clear | RECOVERED (2.4) |
| 0x828671C0 / 0x82866838 / 0x828672C8 | view rebuild (Clear + Add in hash order) / remove by serial (rebuild if committed) / clear all + serial counter = 1 | RECOVERED (2.4) |
| 0x82867F48 / 0x82867B80 | block A writer (hash walk, ghosts as kInvalidAssetID) / model list (hash walk, distinct ids) | RECOVERED (2.4) |

## 2. Inputs (question 1)

### 2.1 Call from 0x827765C0 (RECOVERED)
```
// per piece record P = view->pieces + 192*i      (view[1]->+48 -> list header; +20 count; +16 base)
if (P+184 & 2) continue;                          // skipped pieces
meshes[n]     = *(P+4)                            // rw::collision::ClusteredMesh*
transforms[n] = *(vec4[4])(P+16)                  // 64 bytes copied as 4 vec4 rows
n++
ctx = *(Simulation + 0x128)                       // "mTick": an object holding allocators and 3 floats, see 2.3
if (view[300] == 0 /* +0x4B0 */) view->vtbl[8](view, up=(0,1,0,0), d=0.0, a=(0,0,0,0), b=(0,0,0,0))  // default ground plane entry
bake(ctx, &view->aggregate(+12) /*out*/, n, meshes, transforms, &params,
     view+0x370, view+0x3D0, view+0x3F0, view+0x450, count = view[0x4B0])
view[2] = CreateAggregateVolume(allocator(category 0x830362A0), view[3])
ClusteredMeshData::Reset(slot 192*count + base, vol, mesh, identity transform, 0)
```
Register arguments of 0x828728B8: r3 ctx, r4 out ptr (view+12), r5 n, r6 meshes, r7 transforms, r8 params, r9 view+0x370, r10 view+0x3D0, stack: view+0x3F0 (arg_54), view+0x450 (arg_5C), count view[0x4B0] (arg_64).
(Hex-Rays' a7..a30 names are misleading; the above is from the ASM at 0x82776814 and 0x82872A88.)

### 2.2 The params block (RECOVERED)
Built by 0x82872810 (default ctor, writes at r3+0..0x43 and the splat at +0x40) and copied by 0x827766xx..0x82776810 into a stack block; ONLY the first float is replaced (0x821E9580 = 0.02f, written as `0.02f` constant).
Final block as the bake sees it (all offsets from params base):

| Off | Value | Use |
|---|---|---|
| +0x00 | float 0.02 (default ctor 0.01) | weld tolerance (builder+444) |
| +0x04 | 0 | if nonzero -> 0x82AC0850 auto-scales tolerance by shortest-edge stats; SKIPPED |
| +0x08 | 0.0f | not read |
| +0x0C | 0 | groupIDSize (builder+464; written to ClusteredMesh+62) |
| +0x10 | 2 | surfaceIDSize (builder+472; written to ClusteredMesh+63) |
| +0x14 | 0x12121212 | default group ID (builder+468) |
| +0x18 | 0x10101010 | default surface ID (builder+476): a unit whose surface ID equals this omits it |
| +0x1C | 0 | compression enable (builder+448): 0 -> ALL clusters uncompressed (compression 0) |
| +0x20 | float 0.1 | vertex granularity (builder+452); stored in mesh+56 as 0.0 because +0x1C == 0 |
| +0x24 | 160 (0xA0) | unit flag template (builder+460) after `if (v==255) 255 else v & ~0x10` |
| +0x28 | 0 | quad merging OFF -> 0x82AC2BE8 (1 triangle per unit) |
| +0x34 | 8 | KD tree leaf parameter (passed to 0x82AD5EE0 as a4) |
| +0x40 | float 1.0 (splat in +0x40..+0x4F) | KD quality (a5 of 0x82AD5EE0) |

Builder fields set in 0x82876188 before the pipeline: +456 = -0.2f (the 1.8 threshold below), +460/+464/+468/+472/+476/+448/+452 as in the table.

### 2.3 Other pointer args
- ctx (r3 of 0x828728B8, `*(Simulation+0x128)`): +0x14 and +0x1C are IResourceAllocators (builder arrays), +0x18/+0x20 are set by the bake to a stack allocator struct, +0x24 = the 0x1600000-byte VirtualAlloc scratch (zeroed with MemFill32).
  ctx+4, ctx+8, ctx+12 are FLOATS read by the plane stage (0x82874248) and the underside stage (0x82890E20/0x828739F0): called ctx1, ctx2, ctx3 below. Their values: NOT FOUND (object created elsewhere; not located).
- view+0x370 (vec4[6]) normals n_i, view+0x3D0 (float[6]) offsets d_i, view+0x3F0 (vec4[6]) and view+0x450 (vec4[6]) two more vectors per entry (box bounds; zero = unbounded), view+0x4B0 count (<=6).
  Always >= 1 entry: when the count is 0 the default entry n=(0,1,0,0), d=0.0, zero, zero is added just before the bake (ground plane y=0). Other entries come from whoever else calls vtable[8] (NOT FOUND).

### 2.4 Piece order: the terrain hash and the view list (RECOVERED; 2026-11-06, IDA copy `sk83_tu3-pe-order.i64`, dumps `pe-order/run1..run3`)
The bake reads the pieces in SkateParkView's list order (2.1: record i = 0..count-1), and the order matters: the weld keeps the LOWEST vertex
index (5.1: the welded vertex takes the coordinates of the earliest piece) and the edge matcher (5.4) is greedy in ascending triangle order, so
on an edge shared by 3+ triangles the pairing depends on it. The KD / cluster partition (5.9) runs after the matcher and only orders the output.

**Container** (terrain manager TM, class vtable 0x82315440, ctor 0x82865898): `eastl::fixed_hash_map<u32, Piece*>` at TM+0x18, built by
0x82869D10: node pool 9000 bytes = 750 nodes of 12 bytes {key, Piece*, next} at TM+0x18+0xBFC, bucket buffer inline at TM+0x18+0x3C;
bucket count = `GetPrevBucketCountOnly(0x2EF = 751)` (0x82B0E8F0, upper bound in the prime table 0x82125650 = EASTL's 256 primes ..., 661, 709,
761, ...) = **709**, then 0x8286A418 `GetNextBucketCount(709)` = 709; the rehash policy is then set to max load factor **10000.0**, growth 2.0
(TM+0x28 / +0x2C) and `GetBucketCount(0)` gives mnNextResize = ceil(2 * 10000) = 20000, so the table NEVER rehashes (748 pieces is the Feng Shui
cap; 0x8286B6E0 is the unused rehash). Hashtable fields: +4 bucket array, +8 bucket count, +0xC element count (ghosts included), +0x10 policy.
- Key = piece+0x94 = the low word of the u64 counter `qword_82FFED18`, post-incremented by EVERY AddPiece 0x828662B8 that allocates its piece
  (ghost or committed; an id without a recipe row or a loaded model returns before and takes none). The counter is 1 in the image and
  reset to 1 only by 0x828672C8 (clear all pieces; caller 0x82511688, the park backend reset, from the world unload 0x828A2A08 when the world's
  attribute 358494752 is set, i.e. a skate.Park world). Not referenced anywhere else (drefs: 828662B8 x2, 828672C8).
- Insert (0x8286B5B0, from AddPiece after `find` misses): bucket = key % 709 (`hash<uint>` = identity, mod_range_hashing), the new node is
  linked at the HEAD of its bucket (`node.next = bucket[n]; bucket[n] = node`). Erase 0x8286A520 unlinks; clear 0x8286A5E8 keeps the 709 buckets.
- Walk (`begin` 0x826C20B0 + `node = node.next ?: next non-empty bucket`): buckets 0..708, each from its head. Keys only grow between resets,
  so the order is **key % 709 ascending, then key descending inside a bucket**. Walkers: 828671C0 (view rebuild), 82867F48 (block A writer),
  82867B80 (model list for block C), 82867790 (existing pieces at a load), 82867C60, 82866838 (same-model scan), 828672C8 (free all).

**View list** (SkateParkView, `view->vt[1]` Add appends `entry[count++]`, `vt[2]` Clear sets count 0):
- AddPiece of a committed piece (ghost 0) Adds it at the END of the list; ghosts are never Added.
- 0x828671C0 = Clear, then walk the hash and Add every non-ghost piece (`piece+0xC0 == 0`): the list becomes the hash order. Called by
  0x82866838 when the removed piece was committed (a ghost's removal does not rebuild), 0x82866008 (begin edit), 0x82865FA0 (end edit),
  0x825C79E0 (editor entry: 82866008, AddPiece(spawner marker), then 828671C0 again), 0x828672C8, 0x8255CF78 / 0x8255D3B8 / 0x8255D430 / 0x82709A90.
- Load: 828A2580 state 6 (world load 828A2068) -> 0x82867790 (82866008; collect the existing pieces in hash order; 0x82868318 reads block A
  in file order, keeps an existing piece that 0x828679E8 matches and lists the others, skipping ids whose low word is kInvalidAssetID's;
  remove the unmatched old pieces; AddPiece the listed records in file order) -> DMOs -> 0x82865FA0 (end edit: rebuild). The in-world path
  0x825111F8 calls 0x82867790 without the end edit.
- Editor providers (terrain vtable around 0x8234E3A0): create 0x8287BD28 = AddPiece(ghost = !a5) (catalogue / preview); pick-up 0x8287BF78 =
  AddPiece(ghost 1) of a held copy, THEN 0x82866838 of the committed piece (rebuild; godhand.md's "removed only at commit" is wrong);
  commit 0x8287BE50 = AddPiece(held matrix, held tint, ghost 0) (Added at the end) then 0x82866838 of the ghost (no rebuild); clone
  0x8287D030 = AddPiece with the original's ghost byte; 0x8287D838 = AddPiece(ghost 0) per 112-byte record; release 0x8287C078 / delete
  0x8287C0F8 = 0x82866838; style change 82877CC0 = 0x82866838 of the selection + 82889548 (held re-creation).

**Resulting order** (what the bake sees):
- A loaded template or saved park: keys 1..N in block A order (counter reset by the previous skate.Park world's unload, or 1 at boot), view =
  hash order. For N <= 708 every key has its own bucket, so the order IS the block A order (every shipped template: 0..453 pieces). For
  N >= 709, keys 709.. go to buckets 0.. ahead of keys 1..: order 709, 710, 1, 711, 2, ..., N, N-709, then N-708 .. 708. Two of the user's
  16 Xbox parks have 746 / 744 pieces (memcard_save_tests prints it).
- After edits: every AddPiece takes a serial (preview / held copies included), so a re-placed piece gets a new, larger key (pick-up + commit:
  two serials) and moves to the end of the order until the keys pass 708 + k*709, after which new keys sort into the low buckets, ahead of
  the loaded pieces. While editing, pieces committed since the last rebuild sit at the end of the view list in commit order; any removal,
  pick-up or leaving the editor (the marker's 828661E8) rebuilds the list in hash order, so riding always sees the hash order.
- Save (825121E8 -> 828676F0 -> 82867F48): u32 tag 2, u32 count = element count (ghosts included), then the hash walk: position, quaternion,
  id (kInvalidAssetID when piece+0xC0 != 0), tint. Block C (82867DD8 <- 82867B80): the walk's distinct model ids (low-word compare, ghosts'
  real ids). DMOs (82884F18 <- 82884890): the pending list in order, else an eastl::rbtree walk of the DMO manager (key order; key NOT traced).

Port: `assets/park.hpp` `park_terrain_hash_order` (the walk), `ParkPiece::key` / `ParkPiece::view`, `ParkState::view_order` (the view list),
`rebuild_view`, `take_terrain_key` (ghost AddPieces), `recommit` (a held piece placed); `from_saved` gives keys 1..N, `to_saved` writes the
walk; `park_session::rebuild_collision` and `--seam-audit` fuse in `view_order()`; the editor host takes the ghost serials (preview, clone,
paste, pick-up, group pick-up, style) and re-keys placed pieces. Test: `memcard_save_tests` (synthetic 708 / 720 pieces and edits; every
user park: load -> save = the walk). HOST: the port keeps a picked-up record hidden instead of removing it, a cancelled pick-up comes back
with its old key (TU3's 0x8287C078 removes the ghost; how the original returns was not traced), undo snapshots keep their keys, and the
DMO order is the port's list order.

## 3. Pipeline order inside 0x82876188 (RECOVERED)
```
if (params[1] != 0) 0x82AC0850(builder);                 // not taken
0x82AC10E8(builder)           // weld
set builder+448.. from params, builder+456 = -0.2f
0x82AC2010(builder)           // degenerate removal, edge records, vertex->tri table
0x82875B20(builder)           // 0x828755B8 coincident-face removal, then edge matching 0x82875CA8
0x82874248(ctx, builder, view arrays..., count)   // plane stage
0x82873EA0(ctx, builder)      // underside stage (grid of triangles + 0x82890E20)
0x82AC2438(builder)           // edge byte encode
0x82875200(builder)           // vertex disable (OR 0x40 into edge bytes)
0x82AC2BE8(builder)           // units + AABBs   (0x82AC2540 if params+0x28 != 0: not taken)
0x82AD5EE0 KD tree; 0x82AC3918 clusters; 0x82AC3B10/3CC8 per cluster; 0x82891198 allocate mesh; 0x82AC3EA8 serialize each cluster
mesh+62 = params[+0x0C]; mesh+63 = params[+0x10]
```
Any stage failing (allocation) clears builder+480 and the bake returns an empty result.

## 4. 0x82872D70 - adding one mesh (question 2) (RECOVERED)
`add_mesh(mesh, builder, M /*4x4 or null*/, &triCount, &vertCount, meshIndex)`; meshIndex = index in the list of non-skipped pieces (0..n-1).
```
for c in 0..mesh+64-1:                       // clusters; table at mesh+52, cluster = mesh + table[c]
    cl = mesh + table[c]
    nv   = *(u8*)(cl+10);   base = vertCount          // global index of this cluster's vertex 0
    comp = *(u8*)(cl+12)
    for j in 0..nv-1:
        switch comp:
          0: p = float4 at cl + 16*(j+1)
          1: p = (float)(i32 vec at cl+16 + (u16 triple at cl+28+6*j zero-extended)) * *(float*)(mesh+56)
          2: p = (float)(i32 triple at cl+16+12*j) * *(float*)(mesh+56)
        if (M) p = x*M.row0 + y*M.row1 + z*M.row2 + M.row3        // row-vector convention, vmaddfp chain, no w divide
        builder.verts[vertCount++] = (p.x, p.y, p.z)              // 12-byte floats
    // units: from cl + 16*(u16@cl+4) + 16 .. up to cl + u16@cl+2 + that
    for each unit u (stride from 0x8277E650: n = 1 / 2 / byte[1] for type&15 == 1/2/3; len = n + hdr + 2 (+1 if 0x10) (+n+2 if 0x20 edge bytes) (+mesh[62] if 0x40) (+mesh[63] if 0x80)):
        tri = { u.v0 + base, u.v1 + base, u.v2 + base, meshIndex, surf }
        surf = 0, or (flag 0x80): byte at (u + 1/2 + len...) | (mesh[63]==2 ? next byte << 8 : 0)
        builder.tris[triCount++] = tri                 // 20-byte record: v0,v1,v2,meshIndex,surfaceID
```
- ONLY the first three vertex bytes of a unit are read: a quad (type 2) or fan (type 3) contributes just one triangle. The bake therefore assumes triangle-only units (type 1). The retail pieces are triangle units (INFERRED from the +0x28 quad switch being off in the same builder and from the vertex-count capacity `sum(u16 @cl+0)` used as triangle capacity in 0x828728B8).
- Edge bytes (flag 0x20), edge cosines (0x10) and group IDs (0x40) of the source units are skipped, not copied.
- No de-duplication here; vertices of all clusters are simply appended.
- Capacity: vertCount_total = sum(u8 @cl+10), triCount_total = sum(u16 @cl+0) (both counted in 0x828728B8 before allocation).
- Surface IDs per triangle are kept (tri +16), the mesh index is kept in tri +20 (used only by the coincident-face pass).

## 5. The build (question 3)

### 5.1 Vertex weld 0x82AC10E8 (RECOVERED; hashing INFERRED in details)
tol = builder+444 = 0.02f; tol2 = tol*tol (float).
```
bb = AABB of all vertices (fsel min/max); dx,dy,dz = extents; V = dx*dy*dz
S  = max( pow(V, 1/3), tol*5.0f )         // pow via vlogefp/vexptefp polynomial (XMVectorPow); 1/3 = 0x3EAAAAAB (0x822F87B8); 5.0f = 0x821F1790. V == 0 -> S = 0.1
inv = 1.0f / S;  origin = bb.min - 0.2345f * S         // 0x3E7020C5 at 0x822F930C
bx = bitlength((int)(dx*inv)), by = bitlength((int)(dy*inv))
key(v) = (cz << (bx+by)) + (cy << bx) + cx,   c? = (int)((p? - origin?) * inv)       // z,y,x cell index
list = sorted pairs (key, vertexIndex)   (64-bit compare: key first, then index; introsort + insertion for n > 28)
map[i] = i
```
Then, per cell (runs of equal key in `list`):
1. within the cell: for position j, scan earlier positions p of the same cell in order; the first with dist2(v_j, v_p) < tol2 gives `map[v_j] = min(v_p, map[v_p])` (0x82AC0CE0).
2. neighbours: for each vertex v, the cells overlapped by the cube p +- tol (computed with the same inv/origin; up to 8 cells via the case tree in 0x82AC10E8) are visited (0x82AC0EB8 -> 0x82AC09F0 / 0x82AC0DC8): for every w there with dist2 < tol2, `map[w] = min(map[w], min(v, map[v]))` and `map[v] = min(map[v], min(w, map[w]))` (lowest index wins, no iteration to a fixed point).
Net effect: representative = lowest vertex index within 0.02 (strict `<`, squared distance in float, order x, then y, then z summed `(dz*dz + (dx*dx + dy*dy))`), one propagation pass. Every triangle index is replaced by `map[idx]` (loop at the end of 0x82AC10E8). Positions are NOT averaged or snapped: the representative keeps its original coordinates, so geometry of a welded vertex = coordinates of the lowest-index vertex (= vertex of the earliest piece/cluster).
A brute-force "lowest index within tol, one pass" reproduces this except for chains of vertices that are only transitively within tolerance (cell size only affects speed).

### 5.2 Degenerate removal 0x82AC2010 (RECOVERED)
For each welded triangle (order kept, stable compaction), with a=pos[v0], b=pos[v1], c=pos[v2]:
```
e1 = b - a;  e2 = c - a
cx = e1.y*e2.z - e1.z*e2.y ;  cy = e1.z*e2.x - e1.x*e2.z ;  cz = e1.x*e2.y - e1.y*e2.x      // fmsubs form in the ASM
keep iff cz*cz + (cy*cy + cx*cx) > 0.0f            // strictly greater than zero
```
Kept triangle record (24 bytes, builder+108): v0,v1,v2 (welded indices), byte[12..15] = 0 (flags/edge bytes), +16 surfaceID, +20 meshIndex.
Then 0x82AC1EB8 allocates the per-triangle delete byte array (builder+180, all 0; bit 0x80 = deleted) and the edge records (builder+144, 24 B each: float val[3] = -1.0f, int nbr[3] = -1), 0x82AC21D8 builds the vertex->triangle table: pairs (vertex, triIndex) for each corner, sorted ascending by (vertex, tri), and `first[v]` (builder+252) = index of the first pair of vertex v (-1 for vertices that are no longer used).

### 5.3 Coincident opposite faces 0x828755B8 (RECOVERED, called from 0x82875B20)
```
for t in 0..N-1 if live(t):
  for k in 0..2:  k1=(k+1)%3;  nt = unit_normal(t)                 // (p1-p0) x (p2-p0), scaled by (1.0f/len)
     for u in incident(t.v[k]) ascending, u > t, live(u), meshIndex(u) != meshIndex(t):
        nu = unit_normal(u)
        for j in 0..2 with u.v[j] == t.v[k] && u.v[(j+2)%3] == t.v[k1]:     // u has the reverse edge
            e = pos[t.v[k1]] - pos[t.v[k]]
            m = edgeValue(nt, nu, e)                                       // section 5.5
            if (m > 2.99f || m < -0.99f):                                  // facing exactly opposite
                if t.v[(k1+1)%3] == u.v[(j+1)%3]: mark t,u deleted         // identical triangle, opposite winding
                else:
                    (w1, third1) = 0x82875438(t, X=t.v[k1], Y=t.v[(k1+1)%3])   // tri of t's mesh containing X with directed edge Y->X
                    (w2, third2) = 0x82875438(u, X=u.v[j],  Y=u.v[(j+1)%3])
                    if third1 == u.v[(j+1)%3 ... see ASM 0x82875A4C] && third2 == t.v[(k1+1)%3]: mark t,w1,u,w2 deleted   // the same quad twice
```
(0x82875438 skips deleted tris and the query triangle, requires the same meshIndex as the query tri, returns the third vertex of the found tri.) Deleted = byte |= 0x80; deleted tris are ignored by every later stage and produce no unit.
This is what removes overlapping coincident faces between adjacent pieces; only faces of DIFFERENT pieces are compared.

### 5.4 Edge matching 0x82875B20 / 0x82875CA8 (RECOVERED) - this is where piece seams become interior edges
```
for A in 0..N-1, live:                 // ascending triangle order
  for e in 0..2:
    for B in incident(A.v[e]) ascending, B < A, live(B):
        edge_match(A, e, B)

edge_match(A, e, B):
   nA = unit_normal(A); nB = unit_normal(B)
   p = pos[A.v[e]]; q = pos[A.v[(e+1)%3]];  ed = q - p
   m = edgeValue(nA, nB, ed)
   find jB in 0..2 with B.v[(jB+1)%3] == A.v[e] && B.v[jB] == A.v[(e+1)%3]    // B contains the reversed edge: B.v[jB]=A.v[e+1], B.v[jB+1]=A.v[e]
        (code loops k=0..2: B.v[k]==A.v[e] && B.v[(k+2)%3]==A.v[e+1], jB = (k+2)%3)
   if none: return                                         // no shared edge (e.g. winding mismatch is NEVER matched)
   a = recA.nbr[e];  b = recB.nbr[jB]                      // current partners (-1 = free)
   if a == -1 && b == -1:   link(A,e,B,jB,m)
   elif a == -1:            if m >  recB.val[jB]: link; unlink(C=b, slot where C.nbr==B)      // C.val=1.0f, C.nbr=-1
   elif b == -1:            if m >  recA.val[e] : link; unlink(D=a, slot where D.nbr==A)
   else:                    if A != b && B != a && m > recA.val[e] && m > recB.val[jB]:
                                unlink(D=a ...); unlink(C=b ...); link
link: recA.nbr[e]=B; recB.nbr[jB]=A; recA.val[e]=recB.val[jB]=m
unlink(X, slot): X.nbr[slot] = -1; X.val[slot] = 1.0f
```
Rules that follow: matching is by (welded vertex index, opposite direction) only, one partner per edge, the partner with the LARGEST m wins (concave/flat beats convex), greedy in the scan order above, 3+ triangles on an edge: best m wins, losers keep nbr=-1 and val=1.0f if they were displaced (val stays -1.0f if they never matched). Edge value arrays of unmatched edges: -1.0f / nbr -1 (a displaced edge: 1.0f / -1).
Winding-reversed neighbours never match.

### 5.5 Edge value m, 0x82AC00A0 (RECOVERED), inputs (n1, n2, e)
```
det = e.x*(n1.y*n2.z - n2.y*n1.z) + e.z*(n1.x*n2.y - n2.x*n1.y) + e.y*(n2.x*n1.z - n1.x*n2.z)   // = e . (n1 x n2)
dot = n2.z*n1.z + (n2.x*n1.x + n2.y*n1.y)
if (det <= -0.000001f /*0xB58637BD*/): m = min(3.0f, 2.0f - dot)       // concave side: range [1,3]
else:                                    m = max(dot, -1.0f)            // convex or flat: range [-1,1]
```
(constants 2.0f, 3.0f from 0x82060C50/0x82063B08, -1.0f from 0x8216DEE0.) Unit normal = (e1 x e2) * (1.0f/sqrt(|e1 x e2|^2)) with e1=p1-p0, e2=p2-p0.

### 5.6 Plane stage 0x82874248 and underside stage 0x82873EA0/0x82890E20 (first pass; SEE 5.6b FOR THE EXACT VERSION - ctx constants are now found and some tests below were misread)
- 0x82874248 (once per plane entry i < view[0x4B0]; n_i=view+0x370[i], d_i=view+0x3D0[i]; default entry = ground plane y=0): for every live triangle, if the entry's box vectors are zero (|v|<=2^-23 = 0x34000000) -> applies to all, else only triangles with a vertex inside the box; and if all components of |view+0x3F0[i]| <= ctx2 and the triangle's tested vertex satisfies |n_i . p - d_i| <= ctx1: for each edge k with nbr != -1 and val[k] < ctx3, call 0x82874070(tri, edge k, plane normal n_i) which recomputes `val[k] = edgeValue(n_i, nTri, edge)` (neighbour normal replaced by the plane normal; for a flat ground triangle on the up plane this gives 1.0f).
- 0x82873EA0: builds a 3D grid of the "underside" triangles (0x828739F0 test: |1 + n.y| <= ctx2 style test on the normal; grid size 16^3 halved on failure; fallback 0x82873D10) and 0x82890E20 re-evaluates, for those triangles whose normal passes the test, every matched edge with val[k] < -ctx3 against up=(0,1,0) when other geometry is within ctx1 (0x828736A8).
- ctx1..ctx3 are floats at `*(Simulation+0x128) + 4/8/12`: values NOT FOUND. These two stages only change `val[]` of matched edges near the ground plane / on downward faces; for upward-facing terrain away from y=0 they do nothing. They MUST be resolved before claiming bit-exactness at ground level.

### 5.6b Plane stage and underside stage, exact (RECOVERED; supersedes the guesses in 5.6)

#### 5.6b.1 ctx constants (RECOVERED)
`ctx = *(Simulation + 0x128)` is a small object built inline by `Simulation::InitWorkspace` 0x8285B780 at 0x8285BE20..0x8285BE84 and stored to workspace+0x90 (workspace base = Simulation+0x98: mCameraMan is workspace+0xC = Simulation+164, mSkaterMan workspace+0x2C = Simulation+196; so workspace+0x90 = Simulation+0x128). Size 0x28:
```
ctx+0x00 float -0.15   (0x82099A04 = 0xBE19999A)   not used by the bake
ctx+0x04 float  0.05   (kHighFreqOffset 0x82165A00 = 0x3D4CCCCD)   = ctx1  plane distance / y window
ctx+0x08 float  0.01   (kSkaterLowBlendCullThresh 0x820D71E8 = 0x3C23D70A) = ctx2  normal tolerance
ctx+0x0C float  0.1    (kPedBlendCullThresh 0x820641A8 = 0x3DCCCCCD)       = ctx3  edge value threshold
ctx+0x10 float  0.005  (0x82099920 = 0x3BA3D70A)                            = ctx4  floor height tolerance
ctx+0x14 vtable 0x8231560C, ctx+0x1C vtable 0x82315630   (the two embedded IResourceAllocator interfaces handed to the builder)
```
No other writer of ctx+4..+0x10 was found (not exhaustively searched at run time).

#### 5.6b.2 Plane entries (RECOVERED)
Only writer: `0x82776348 AddPlane` = vtable[8] of the SkateParkView class (vtable base 0x82310560; slot 9 at 0x82310584 = 0x827763B0 copies a matrix). It writes at index n = view[0x4B0] (stops when n >= 6): `view+0x370+16n = *(vec4*)r4`, `view+0x3D0+4n = f1`, `view+0x3F0+16n = *(vec4*)r6`, `view+0x450+16n = *(vec4*)r7`, then n++. View object is created inside `Physics::World::World` 0x8275D4B0 (count initialised 0 at 0x8275D860).
Callers of the virtual slot: (a) 0x827765C0 itself (default entry n=(0,1,0,0), d=0.0, A=B=0, only when the count is 0, once); (b) 0x828A2580 (state 2 of the challenge dynamic-hull loader; caller 0x828A2068): after `cHullLoader::IsHullLoaded`, it gets the view, sets its transform from the trigger volume (slot 9) and for every record of the Attrib array with key 0x8D42E011 (record = 12 floats r[0..11]) calls AddPlane(n = r[0..2] (w 0), d = dot(r[3..5], r[0..2]), A = r[6..8], B = r[9..11]). The other `bctrl` sites with the same slot offset (0x82775794, 0x8285A44C, 0x825324DC, 0x82B2124C, 0x82D1CD2C...) belong to different classes.
=> For a skate.Park world no challenge hull is loaded, so the list is exactly one entry: n=(0,1,0,0), d=0.0, A=B=(0,0,0,0) (INFERRED; challenge worlds can add up to 5 more from the hull attribute).

#### 5.6b.3 Common data and helpers
```
T[t]  = tri record (v0,v1,v2 welded ids; +16 surfaceID; +20 meshIndex);  R[t] = edge record {float val[3]; int nbr[3]};  D[t] bit 0x80 = deleted
live(t)   = !(D[t] & 0x80)
P(v)      = pos[v] (float3)
unit_normal(t): e1=P(v1)-P(v0), e2=P(v2)-P(v0);  c=(e1y*e2z-e1z*e2y, e1z*e2x-e1x*e2z, e1x*e2y-e1y*e2x);
                n = c * (1.0f/sqrtf(len2))   (fsqrts, fdivs; len2 sum order differs per call site by <=1 ulp: irrelevant at these thresholds)
edgeValue(n1,n2,e)  = 0x82AC00A0 (section 5.5)
```
#### 5.6b.4 0x82874070 `refit_edge(builder, t, tri*, R_t*, k, nb, planeN)` (RECOVERED)
```
nN  = unit_normal(nb)                                  // the NEIGHBOUR's normal (tri index nb = R[t].nbr[k])
k1  = (k+1) % 3
e   = P(T[t].v[k1]) - P(T[t].v[k])                      // edge of THIS triangle
m   = edgeValue(planeN, nN, e)                          // 0x82AC00A0(n1 = planeN, n2 = nN, e)
s   = first j in 0..2 with R[nb].nbr[j] == t            // if none, s = 3 (writes val[3] = nbr[0] slot; normally always found)
R[nb].val[s] = m                                        // neighbour edge := m
R[t].val[k]  = R[t].val[k] + m                          // own edge := old + m   (fadds)
```
#### 5.6b.5 0x82874248 plane stage `(ctx, builder, planesN[], planesD[], planesA[], planesB[], count)` (RECOVERED; count = view[0x4B0] >= 1)
Arrays: N = view+0x370 (vec4), D = view+0x3D0 (float), A = view+0x3F0 (vec4), B = view+0x450 (vec4).
```
eps = 1.1920929e-7f (0x82181128 = 2^-23)
for i in 0 .. count-1:                                       // outer loop = planes
  for t in 0 .. numTris-1:  (numTris re-read each iteration, tris never removed here)
     if !live(t) continue
     n = unit_normal(t)                                       // sum order len2 = ny*ny + (nx*nx + nz*nz)
     apply = true
     if (max(|A.x|,|A.y|,|A.z|) > eps  ||  max(|B.x|,|B.y|,|B.z|) > eps):     // box present
         apply = any v in {v0,v1,v2}: for x,y,z: !(A.k > P(v).k  ||  P(v).k > B.k)   // vertex inside the box, tested v0, v1, v2 in order
     if !apply continue
     // normal must be (anti)parallel to the plane normal, facing the opposite way
     if (max over k in {x,y,z} of |(-n.k) - N.k| > ctx2 (0.01)) continue          // i.e. |n + N| <= 0.01 per component
     // distance of vertex v1 (ONLY v1) to the plane
     if (|dot3(N, P(T[t].v1)) - D[i]| > ctx1 (0.05)) continue
     for k in 0..2:
         if R[t].nbr[k] != -1  &&  R[t].val[k] < ctx3 (0.1):
             refit_edge(builder, t, &T[t], &R[t], k, R[t].nbr[k], N)               // 0x82874070, planeN = N[i]
```
Notes: the w lane of the |n+N| test is replaced by lane x, so N.w is ignored. The box test is skipped (apply=true) when both A and B are (near) zero, which is the default entry. For the default ground plane the stage therefore selects triangles that face straight DOWN (n ~ (0,-1,0) within 0.01 per component) and whose v1 is within 0.05 of y=0 (the undersides of ground-level pieces); their matched edges with value < 0.1 get `val_own += m`, `val_nb = m` with m = edgeValue((0,1,0), nbNormal, edge). Up-facing ground triangles are NOT touched by this stage.

#### 5.6b.6 0x82873EA0 underside stage driver (RECOVERED)
```
bbmin = (FLT_MAX,..) (0x7F7FFFFF), bbmax = (-FLT_MAX,..) (0xFF7FFFFF)
for v with first[v] != -1 (vertices still used, ascending): bbmin = min(bbmin,P(v)); bbmax = max(bbmax,P(v))     // 0x828738F0
avail = bytes left in the scratch allocator stack (ctx+0x18 struct):  end - align4(cur+4)... - 4
N = 16
loop:
   cap_bytes = 4*N^3 + 4;  maxPairs = (avail >= cap_bytes) ? (avail - cap_bytes) >> 3 : 0
   if (!grid_init(grid, bbmin, bbmax, N, maxPairs)) { free; return 0 }              // 0x82872348
   if (grid_fill(ctx, builder, grid, &pairCount)) break                             // 0x82873B50
   N >>= 1; free grid
   if (N <= 1) return fallback_underside(ctx, builder)                              // 0x82873D10
underside_edges(ctx, builder, grid)                                                 // 0x82890E20
free grid; return 1
```
`grid_init` (0x82872348): origin = bbmin; dims (X,Y,Z)=(N,N,N) (+0x30,+0x34,+0x38); cell = (bbmax-bbmin) * (1.0f/N) per axis (+0x20, vrefp + 2 Newton steps); table of N^3+1 uint32 cell starts (+0x40); pair array capacity maxPairs (+0x3C), 8 bytes per pair {tri, cell}.
`cell_range(grid, lo, hi)` (0x82872740): `ilo = max(floor((lo-origin)/cell), 0)`, `ihi = min(floor((hi-origin)/cell), N-1)` per axis (float floor, vrefp-based divide; a zero extent gives NaN, edge case for a perfectly flat bbox in an axis, NOT analysed). Cell id = (dimY*ix + iy)*dimZ + iz.
`grid_fill` (0x82873B50): for t in 0..numTris-1, live(t) and `up_facing(t)`: bbox of the 3 vertices -> `add_to_cells` (0x82872500: for ix, iy, iz in range append {t, cell}; fails when capacity exceeded -> whole fill returns 0). Then 0x82872640 sorts pairs by cell (0x82892D58) and builds `start[cell]` with a sentinel (`start[N^3+1-1] = pairCount`). The order of pairs inside a cell is irrelevant (only existence is queried), so the grid is a pure accelerator; the fallback and a brute-force list give identical results.
`up_facing(t)` = 0x828739F0: `n = unit_normal(t); return !( |1.0f - n.y| > ctx2 )`, i.e. `|1 - n.y| <= 0.01`.
Fallback 0x82873D10: builds list L of live triangles with up_facing(t) (capacity min(scratch/4 words, numTris); returns 0 = abort stage if exceeded), then 0x82890A50 = same loop as 5.6b.7 but candidates are all members of L in list order (828734A8 against each, first hit wins).

#### 5.6b.7 0x82890E20 underside edge re-evaluation `(ctx, builder, grid)` (RECOVERED)
```
up = (0,1,0)
for t in 0..numTris-1, live(t):                       // ascending
   n = unit_normal(t)                                  // len2 = nx*nx + (nz*nz + ny*ny)
   if (|(-1.0f) - n.y| > ctx2) continue                // i.e. |n.y + 1| > 0.01: only DOWNWARD facing triangles
   if (!(|P(T[t].v0).y| > ctx1)) continue              // skip triangles at ground level (|y| <= 0.05); those are the plane stage's job
   for k in 0..2:
       nb = R[t].nbr[k]
       if (nb == -1) continue
       if (R[t].val[k] < -ctx3 (-0.1f)) {                                 // fcmpu val, -ctx3 ; bge skips
           A = P(T[t].v[k]);  B = P(T[t].v[(k+1)%3])
           if (floor_under(ctx, builder, t, A, B, grid))                      // 0x828736A8
               refit_edge(builder, t, &T[t], &R[t], k, nb, up)                // 0x82874070 with planeN = (0,1,0)
       }
```
#### 5.6b.8 0x828736A8 `floor_under(ctx, builder, t, A, B, grid)` (RECOVERED)
```
r  = ctx1 (0.05)
lo = (min(A.x,B.x), min(A.y,B.y) - r, min(A.z,B.z))        // only y is inflated (rlimi lane 1)
hi = (max(A.x,B.x), max(A.y,B.y) + r, max(A.z,B.z))
(ilo, ihi) = cell_range(grid, lo, hi)
for ix in ilo.x..ihi.x: for iy in ilo.y..ihi.y: for iz in ilo.z..ihi.z:
    c = (grid.dimY*ix + iy)*grid.dimZ + iz
    for p in start[c] .. start[c+1]-1:
        if (floor_hit(ctx, builder, t, A, B, pairs[p].tri, A.y)) return true
return false
```
#### 5.6b.9 0x828734A8 `floor_hit(ctx, builder, t, A, B, c, Ay)` (RECOVERED) - candidate = an up-facing triangle `c`
```
if (T[t].meshIndex == T[c].meshIndex) return false           // same source piece never counts
y0 = P(T[c].v0).y
if (|y0 - Ay| > ctx4 (0.005)) return false                    // only the height of c.v0 is compared with A.y
// 2D separating-axis test in the XZ plane between triangle c and the segment A-B (0x82873270 / 0x828731A8)
tri  = { (P(c.v0).x, P(c.v0).z), (P(c.v1).x, P(c.v1).z), (P(c.v2).x, P(c.v2).z) }
seg  = { (A.x, A.z), (B.x, B.z) }
axes = unit(c.v1-c.v0), unit(c.v2-c.v1), unit(c.v0-c.v2), unit(B-A)   (in XZ, in this order; each rotated 90 degrees: perp = (dz, -dx))
sepMax = -FLT_MAX
for ax in axes:
    projTri = projections of the 3 tri points on perp;  projSeg = projections of A and B
    sep = max( min(projTri) - max(projSeg),  min(projSeg) - max(projTri) )
    sepMax = max(sepMax, sep)
return !(sepMax > 0.0f)                                       // touching counts as overlap
```
Edge handling: a zero-length edge gives a zero axis (rsqrt guarded with vsel to 0), whose separation is 0 and never separates. Unit-normalisation uses vrsqrtefp + one Newton step and cannot change the sign of `sep`, so the exact estimate is irrelevant except for |sep| < 1e-7.

#### 5.6b.10 Brute-force port form (equivalent)
```
// stage A, once per plane entry (default: one entry n=(0,1,0), d=0, A=B=0):
for each plane i, for t ascending: [conditions of 5.6b.5] -> refit_edge(...)
// stage B:
floors = { c : live(c) && |1 - unit_normal(c).y| <= 0.01 }          // built once before stage B starts, on the post-stage-A / post-match state (normals do not change)
for t ascending: [conditions of 5.6b.7], candidate test = any c in floors with floor_hit(...)
```
Order matters because refit_edge mutates `val[]` of both triangles of an edge as it goes (t ascending; stage A fully before stage B; stage B reads val[k] < -0.1 of the current state).

### 5.7 Edge byte encode 0x82AC2438 / 0x82AC2390 / 0x82AC0140 (RECOVERED)
Per live triangle t, per edge k (rec.val[k] = m, rec.nbr[k]); tri byte[13+k] = result of:
```
edge_byte(m, nbr):
    x   = (m <= 1.0f) ? m : 2.0f - m                  // = dot of the normals
    th  = acos(x)                                     // XMVectorACos polynomial; th = 0 when x >= 1, pi when x = -1
    if (th - 0.000066f < 0) th = 0.000066f            // fsel; 0x388A697B
    q   = th * 0.31830987f                            // /pi  (0x3EA2F983)
    code = (int)(-2.0f * log2(q))                     // vlogefp/vexptefp polynomials, trunc toward zero
    code = code < 0 ? 0 : (code > 26 ? 26 : code)
    b = code
    if (m < 1.0f)               b |= 0x20             // convex
    if (m > (-0.2f + 2.0f))     b |= 0x1A             // m > 1.8f (OR, not set)
    if (nbr == -1)              b |= 0x9A             // unmatched edge
    return b                                          // bit 0x80 only on unmatched edges
```
Examples: matched exactly-coplanar edge with m == 1.0f -> 0x1A (code clamps to 26); 90 degree convex (q=0.5) -> code 2, 0x22; unmatched with m = -1.0f -> 0x20|0x9A = 0xBA; unmatched displaced (val 1.0f) -> 0x9A.
This differs from the retail piece boundary byte 0x62 (code 2, convex, vertex-disabled): the bake does not reuse it. The decoder in src/triangle_feature.cpp (cos = 1 - pi^2/(8<<code)) only reads bits 0x1F, 0x20, 0x40.
Caveat (INFERRED): the exact log2/acos are VMX estimate/polynomial sequences (0x82AC0140); around integer boundaries of `-2*log2(q)` (e.g. exactly 90 degrees) the truncation can differ from an ideal log2. Emulate the instruction sequence (vlogefp, vrfim, polynomial, vrefp x2, vexptefp) if bit-exactness at those boundaries matters.
Triangle byte[12] (0x20/0x40/0x80 set when val[k] < 0.99f for edge k = 0/1/2): computed but only emitted in the unit header when the flag template is 255 (not our case); ignore.

### 5.8 Vertex disable 0x82875200 (RECOVERED) -> OR 0x40 into edge bytes
```
for v over all vertices with first[v] != -1:                 // ascending
   L = live triangles in incident(v) in ascending order  (skip deleted); if empty continue
   if flat(v, L) or enclosed(v, L): for t in L: byte[13 + (index of v in t)] |= 0x40   // 0x828749C0: edge starting at v
```
`flat` (0x828746A8): n0 = unit_normal(L[0]); if |L| == 1 -> true; else true iff for every other t in L: `|dot(n0, unit_normal(t)) - 1.0f| <= 0.01f` (0x3C23D70A).
`enclosed` (0x82874DC8), only evaluated when flat is false:
```
V = pos[v]; n0 = unit_normal(L[0]); (A,B) = (pos[next], pos[prev]) of v in L[0] (0x82874B08)
P = normalize(V - A); Q = normalize(V - B)       // vrsqrtefp + 1 Newton step: r' = r + 0.5*r*(1 - x*r*r), result d*r'
for t in L[1..]:
   (A,B) = neighbours of v in t
   for R in (normalize(V - A), normalize(V - B)):            // in this order
       d = dot(R, n0)
       if |d| <= 0.05f   (0x3D4CCCCD): if wedge(P,Q,R) return true
       else if 0.15f (0x3E19999A) > d:  return true
return false

wedge(P,Q,R):                // 0x82874CD0, mutates P/Q
   c = dot(P,Q);  K = 0.05f
   if dot(P+Q, R) <= 0 && -dot(R,P) >= c - K && -dot(R,Q) >= c - K: return true
   pr = dot(P,R); qr = dot(Q,R)
   if (qr > pr && c > pr) Q = R; else if (c > qr) P = R
   return false
```
Meaning: a vertex is disabled when it is surrounded by an (almost) planar fan, or when a neighbour vertex lies on the front side of the first triangle's plane (d < 0.15), i.e. only strictly convex corner vertices keep their vertex feature.
Edge byte k belongs to the vertex that STARTS edge k (edge k = v[k] -> v[k+1]); decoder: flags |= (byte & 0x40) << (i+3).

### 5.9 Units and KD tree and clusters
- 0x82AC2BE8 (params+0x28 == 0): for every live triangle one unit {triIndex, 4, 0x...}, AABB (6 floats: min xyz, max xyz) in a 24-byte array (builder+432).
- 0x82AD5EE0 -> 0x82AD5BC0 -> 0x82AD5490: KD tree over the AABBs: index array 0..n-1 split recursively; leaf when units <= params+0x34 (8) or depth > 32 or no acceptable split; split search tries the 3 axes, accepts a split whose cost < 0.6f (0x82AD58E4, flt_821EE79C); fallback splits via 0x82AD4E10/0x82AD5150/0x82AD52C0 (rejects when one side is empty or max-dot > 0.95f) and, only if quality < 1.0f (it is 1.0f), 0x82AD4FA0/0x82AD4D28. Exact SAH formulas NOT decoded (INFERRED stock RW KDTree builder).
- 0x82AC30C8: depth-first over the KD nodes; each leaf makes a cluster (0x82ABFA18) by appending the unit vertices (0x82AC2E18) and, when the appended list exceeds 251 (0xFB) entries, sorting+uniquing it (0x82ABF8F0; >251 unique -> build failure). After two children are done: if both clusters have unique vertex count in 1..255 and the union fits in 255 (0x82AC2F20 sorted-merge), they are merged into one cluster (unit lists concatenated, vertex list = sorted unique union). So clusters are the largest bottom-up merges with <= 255 vertices. Cluster vertex list = ascending welded vertex indices; local vertex id = binary-search position (0x82ABF9A0).
- Unit order inside a cluster = KD leaf order (left subtree first). Output cluster order = KD in-order.

### 5.10 Output layout (RECOVERED)
Per cluster (0x82AC3EA8), compression 0 here (params+0x1C == 0 so 0x82AC3B10 sets cluster+1064 = 0):
```
+0  u16 unitCount            +2  u16 unitDataSize (bytes)      +4 u16 = +6 u16 = vertexCount (16-byte blocks)
+8  u16 clusterSize = (16*(vertexCount+1) + unitDataSize) rounded up to 16     (0x82AC3E08)
+10 u8 vertexCount           +11 u8 0     +12 u8 compression (0)
+16 + 16*j : float4 vertex j (x,y,z,0)                 // vertex j = pos of welded vertex list[j]
+16*(vertexCount+1) : unit data
```
(compression 1/2 layouts exist in 0x82AC3EA8 for granularity != 0: i32 offset at +16, u16 triples at +28; not used.)
Unit encoding 0x82AC3590, one per triangle: byte0 = 0xA1 (0xA0 template + 1 = type 1; 0x80 surface ID present, 0x20 edge bytes present; 0x80 cleared only if surfaceID == 0x10101010; 0x40 is never set because groupIDSize 0); bytes 1..3 = local vertex ids of v0,v1,v2; then edge bytes byte[13],[14],[15] (section 5.7 + 5.8); then the 16-bit surface ID as low byte then high byte (`*(u8*)(tri+19)`, `*(u8*)(tri+18)`).
Top-level mesh header (0x82AC88D8 via 0x82891198): +0..+31 AABB (root KD box), +32 vtable, +36 bit count, +48 KD data, +52 cluster table (offsets), +56 granularity 0.0f, +60 u16 16 (20 when > 0x10000 clusters), +62 u8 groupIDSize = 0, +63 u8 surfaceIDSize = 2, +68 cluster count, +88 0x80. Field meanings: confirm against src/collision_asset.cpp.

## 6. Question 4: IDs
Surface IDs: kept per triangle (16 bit, written for every unit). Group IDs: not kept (groupIDSize 0; the source mesh index is used only by the coincident-face pass). Edge/vertex flags of the sources: discarded and rebuilt.

## 7. Port checklist (what must be exact to avoid the seam stops)
1. Same world transform: row-vector `x*row0+y*row1+z*row2+row3`.
2. Weld at 0.02 (lowest index wins, representative keeps its coordinates).
3. Delete degenerate (cross^2 == 0) and coincident opposite-facing faces between different pieces.
4. Match edges by welded vertex ids, reversed direction, best m wins; piece-border edges thus get m from the real neighbour normal.
5. Encode: m<1 -> 0x20; code from -2*log2(acos(x)/pi); m > 1.8 -> |0x1A; unmatched -> |0x9A; then OR 0x40 per the vertex pass.
6. Write units as 0xA1 + 3 local ids + 3 edge bytes + surface u16 (lo, hi).

## 8. Open / NOT FOUND
- ctx floats (ctx1, ctx2, ctx3 at `*(Simulation+0x128)+4/8/12`) and whoever fills view+0x370.. besides the default ground plane: values unknown; stages 5.6 depend on them (ground-level edges only).
- Exact grid cell/neighbour order of the weld (result equals "lowest index within tol, one pass" except for transitive chains); exact KD split heuristic (affects only cluster partition/unit order, not collision results).
- Instruction-exact acos/log2 (vlogefp, vexptefp, XMVectorACos) for code boundaries; normalisation `1.0f/sqrt` is fsqrts+fdivs (scalar), rsqrt in the vertex pass is vrsqrtefp+Newton.
- Retail boundary byte 0x62 vs bake's unmatched 0x9A/0xBA: the bake never uses 0x62; the combined mesh's genuine outer boundary edges get 0x9A/0xBA.
