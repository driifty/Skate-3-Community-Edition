# skate.Park editor: SNAPPING (TU3), spec and port (2026-11-06)

Game/build: Skate 3 Xbox 360 TU3. IDA copy `research/private/tu3/symbols/sk83_tu3-pe-snap.i64` (from `-parktpl`); dumps
`research/private/tu3/symbols/pe-snap/run1..run3` (`snap_dump.py` = `pe-cursor/pe_dump.py`), earlier `pe-cursor/run1`, `run4`.
VMX128 code was read in the ReXGlue listing (`research/private/tu3/feature_dis.py ADDR`), the permute constant at 0x830BDCC0 by
running the rw swizzle initialiser 0x82F83480 with `vmx_run.py`; floats from `private/menu/tu3-mapped.bin` (base 0x82000000).
Labels: **R** RECOVERED (read in TU3 code / data), **I** INFERRED, **P** PROVISIONAL / HOST.
Port: `assets/include/skate3/assets/park_snap.hpp`, `assets/src/park_snap.cpp`, tests `assets/tests/park_snap_tests.cpp`
(ctest `park_snap_tests`). Outline of the GodHand side: `godhand.md` 8 (now superseded in detail by this file).

## 1. Functions

| Address | Role | Label |
|---|---|---|
| 0x82865230 | per-piece snap object build (from the model's locator list), called by the piece ctor 0x82865108 | R |
| 0x82871330 | edge object ctor (272 B, vtable 0x82315410): grid points, boxes, hull | R |
| 0x82871A30 / 0x82871908 | hull (gift wrapping) / signed 2D angle (atan of cross / dot) | R |
| 0x8286E720 | round (x, y) to the 0.75 grid | R |
| 0x82871D58 / 0x82871C08 | inside the edge's padded grid box / next grid point from a start | R |
| 0x8287D118 | terrain provider vt+72: Snap To candidates in a box | R |
| 0x82867508 | committed pieces whose world model box overlaps a box (terrain hash order, ghosts skipped) | R |
| 0x8287AF80 | group item: collect the members' snap objects (<= 256 points, <= 256 edges) | R |
| 0x8288A5E0 | GodHand snap pass: Snap To / Snap From / procedural lists, two SnappingBatch jobs | R |
| 0x82870F68 | SnappingBatch set-up (parameters into every sub-job, add from / to objects, kick) | R |
| 0x8286FCC0 / 0x8286FF10 | add a from object / a to object to the batch | R |
| 0x8286F880 / 0x8286FB20 | SnappingBatch ctor ("SnappingJob", results array) / reset | R |
| 0x8286FB98 / 0x8286F788 / 0x8286FC40 | prepare (sub-job count) / sub-job entry / reduce (lowest score) | R |
| 0x8286F2E0 | the matcher kernel of one sub-job | R |
| 0x8286E880 / 0x8286EA48 / 0x8286F018 | point-point / point-edge / edge-edge tests | R |
| 0x8286EE98 / 0x8286E9C0 | grid walk step / strictly inside a 2D box | R |
| 0x8286F258 / 0x8296EBB0 | facing test / Math::AngleBetweenVectors | R |
| 0x8286E7F8 | "not side facing": abs(local z.y) > 0.1 | R |
| 0x8286E680 / 0x8286F7E8 | result init / copy (204 bytes) | R |
| 0x82870388 | "Procedural Snap To List": ray per from point -> surface points | R |
| 0x828709E8 | procedural refinement: side rays around a found target -> wall points | R |
| 0x82889F58 | apply the finished jobs (procedural refinement, transform, TestPlacement, state) | R |
| 0x828710B8 / 0x82870208 | snapped transform / target frame | R |
| 0x825C5710 | Math::OrthoNormalizeRotation | R |
| 0x8288AC90 | "snap changed" (cursor+510) | R |

## 2. Model data (R; INFERRED only where marked)

`sub_82865230(piece)`: `L = *(modelData + 0x88)` (modelData = piece+0x90); `L+4` = count, `L+0x14` = array of 8-byte entries
{u32 0, object*}; each object: +0x00..+0x3F matrix (4 rows of vec4), **+0x60 type, +0x64 group id**. Type 8 = snap.
In the model RX2 this is the **0x00EB001B** object (+4 count, +0x14 offset of the entries (0x24), entries {u32 0, handle
0x00800000|k}) whose handles are subreferences into the **0x00EB001E** array of 0x70-byte locators (matrix, +0x40/+0x50 a box,
+0x60 type, +0x64 group, +0x68/+0x6C 0). The link modelData+0x88 = this object is INFERRED from the identical layout (the arena
loader was not traced); every one of the 661 park models has 0 or 1 such list, every handle is a subreference into 0x00EB001E.
Locator types seen: 0 (1), 1 (5, teleport markers), 2 (7), 6 (30), 8 (9398). DMO models have the list but no locators.
1. AdvanceSnap = recipe row slot 2 byte (set and != 0xFF) of the piece id (`sub_8287E588`), into every object's byte +4.
2. Type 8, group 0: a 96-byte point object (vtable 0x823153E4): +4 AdvanceSnap, +0x10..+0x4F the locator matrix, +0x50 piece*;
   pushed to the vector piece+0xF8 in model order.
3. Type 8, group g != 0: appended to `hash_map<u32 g, vector<locator*>>` (EASTL: insert 0x8286BB58, find, rehash 0x8286C660,
   policy 0x82B0EAB0 with max load 1.0, growth 2.0, bucket count 1 at start, primes from gPrimeNumberArray 0x82125650; a new node
   goes to the head of its bucket; a rehash moves the old buckets in order, head first, to the new heads). Then, in hash iteration
   order (bucket 0 up, chain from the head), every non-empty group becomes an edge object (piece+0x108). Example: the street pad's
   groups 0x01000000..0x06000000 come out 5, 3, 1, 6, 4, 2 (11 buckets).
4. Edge ctor `0x82871330(out, first locator, piece, n, positions, advance)`:
   - +0x10..+0x4F = the FIRST locator's matrix (edge frame), +0x50 piece*, +0xA0 = n.
   - For the first min(n, 4) locators (a 5th and later are ignored): +0xB0 / +0xC0 = min / max of the positions (model space; the
     max starts at **FLT_MIN 1.17549435e-38**, the min at FLT_MAX: an axis with no positive value keeps max = FLT_MIN).
   - local = position in the edge frame (`((colx px + coly py) + colz pz) + (-T)R^T`, permute <0,1,2,7> then <0,5,0,0> = (x, y));
     g = round to the grid: `floor(v * (1/0.75) + 0.5) * 0.75` (0x8286E720, 0.75 at 0x821814A0). 2D max (start FLT_MIN) / min
     (start FLT_MAX) of g; `start` = index of the first point that lowers min y (strict).
   - +0x100 = min.y; +0xF0 (grid start) = (min.x, min.y); +0xE0 = min - 0.005; +0xD0 = max + 0.005 (0.005 at 0x82099920).
   - Hull 0x82871A30 into +0x60.. (+0xA0 rewritten): point 0 = g[start]; reference = **g[start] + (1, 0)** (a point, not the
     direction (1, 0): differs from a plain hull in 1 of the 2440 retail edges, a degenerate one); repeat: over j != cur the angle
     `a = 0x82871908(ref, g[j] - g[cur])` (dot == 0: copysign(pi/2, cross); else atan(cross * 1/dot), + copysign(pi, cross) when
     dot < 0), keep the smallest a with a >= 0 (strict <, first wins); store g[best] (count+1), ref = its step (written after the
     scan), stop when best == start or count == n. No candidate stores g[cur] again.
   - If the grid start is not strictly inside the padded box: 0x82871C08 walks to the first grid point that is (never in practice).
5. Retail (parkassets.big, 542 static models): 460 snap points, 2440 edges (hull sizes: 1914 x 4 of 4 locators, 187 x 3, 320 x 2,
   duplicates in a few); every static model has at least one. Examples: kc_lampostMetal 1 point (foot, z down), ba_roundrail 4
   points (ends along +-z, feet down), aa_padStreet_lrg 6 edges (the 6 faces of the 6 x 3 x 6 box, z outward), ca_LedgePlanter
   6 edges of 4/2/4/2/4/4 locators.

## 3. Snap objects at run time (R)

| vt | point 0x823153E4 | edge 0x82315410 | procedural point 0x823155E0 (160 B) |
|---|---|---|---|
| +4 type | 0 | 1 | 0 |
| +8 / +12 | world z / world position (rows 2 / 3 of +16) | same | same |
| +16 world frame | local (+0x10) * piece+0x00 (the BASE matrix; the snapped pose is piece+0x40 with flag +0x80) | same | rows at +0x60 |
| +20 local frame | +0x10.. | +0x10.. | +0x60.. |
| +24 in box | position inside (inclusive) | world box overlaps (inclusive) | position inside |
| +28 box | (position, position) | AABB transform of +0xB0/+0xC0 by the piece (centre / half extent, abs rows) | position |
| +32 AdvanceSnap | byte +4 | byte +4 | byte +4 = 0 |
| +36 count / +40 point i | 1 / position | +0xA0 / frame * (x, y, 0, 1) | 1 / position |

Items (held / hovered): SelectableTerrain (0x82315870) vt+52/+56 = piece points, vt+60/+64 = piece edges, vt+68 = recipe
AdvanceSnap (0x8287E4C0). SelectableObject (DMO, 0x823154C0): all 0 (no snap-from points, never AdvanceSnap). Group item
(0x82315738): vt+52.. = arrays at +4176 / +5200 (counts +6224 / +6228) filled by 0x8287AF80 from the members in member order
(points then edges per member, each kind capped at 256); vt+68 = every member AdvanceSnap (8287B898).
Providers vt+72 (`box`, list): object provider 0x82315528 and group provider 0x823157A0 = 0x82B61BB8 (empty): **only terrain
pieces are snap targets**. Terrain 0x8287D118: pieces = 0x82867508(box, capacity) (committed pieces only: piece+0xC0 ghost byte
0; world box = model box modelData+0x40 transformed by piece+0x00; order = the terrain manager's serial hash); per piece its
points whose position is in the box, then its edges whose world box overlaps it, stopping when the list is full (256: the
0x414-byte "UCC::Cursor - Snap To List" holds 256 pointers). A picked-up piece stays committed until placed, so its own old
copy is a target (R by the flow in godhand.md 7, ops 2.5).

## 4. The pass 0x8288A5E0 (R)

Held item, cursor+16 (snap on); skipped (snap cleared) when item vt+68 (AdvanceSnap) and LT held (cursor+15 = 0).
Parameter block (stack, passed to the jobs): +0x00 held base matrix (item vt+8); +0x40 distance = editor_cursor
B0C05776CE3E2630 (1.5); +0x44 angle = 31255295B85ECC39 (45) * 0.0174532924 (0x8206D110); +0x48 0.025 (0x8208E9D8);
+0x4C 0.75 (0x821814A0); +0x50 0.3 (0x820D06C0); +0x54 0.0 (0x82165A10); +0x58 int 3, +0x5C..+0x5F bytes 1,1,1,0 (no reader
found); **+0x60 discrete = cursor+15 && !vt+68**.
1. Snap To = providers 0, 1, 2 vt+72 with box = item vt+24 (world bounds) +- 0.75.
2. Snap From = item vt+56(i) for i < vt+52, then vt+64(j) for j < vt+60.
3. Procedural Snap To = 0x82870388(Snap From, params) (section 7).
4. 0x82870F68(from, Snap To, params, cursor+496 job: 4 sub-jobs); 0x82870F68(from, procedural, params, cursor+500 job: 6 sub-jobs);
   cursor+508 = 1; the procedural objects are deleted (the jobs keep copies).

## 5. SnappingBatch (R)

Object 0x134B0 bytes ("UCC::SnappingBatch", ctor 0x8286F880, vtable 0x82315590; job "SnappingJob" entry 0x8286F788): from data
at +960: 256 point records of 80 B (matrix, +64 AdvanceSnap, +65 side = AdvanceSnap && abs(local z.y) <= 0.1 via 0x8286E7F8),
256 edge records of 224 B at +21440 (matrix, +64/+80 world box, +96 4 points, +160 grid min (obj+0xE0), +176 grid max (+0xD0),
+192 grid start (+0xF0), +208 grid y start (+0x100), +212 count, +216 AdvanceSnap); counts +78784 / +78788 (more are dropped).
Sub-jobs (0x4C70 B each, array +916, count +920 = 4 or 6): 64 to points, 64 to edges (+19456 / +19460 counts), +19472 the
params matrix, +19536 distance, +19540 angle, +19544 weight, +19548 discrete; a to object goes into the current sub-job of its
kind, the next one when that holds 64, dropped after the last (0x8286FF10). Prepare 0x8286FB98: sub-jobs to run = max(point
sub-job, edge sub-job) + 1, none when there is no from object; best result (+78800) = 0x8286E680 (identity frames, score / distance
FLT_MAX, not found). Each sub-job: 0x8286E680 then 0x8286F2E0 into its 208-B result. Reduce 0x8286FC40 (inside vt+12 wait):
`if found && score < best.score` -> best (strict: the earlier sub-job wins ties).
Result (204 B): +0 from frame, +64 target frame, +128 held frame, +192 distance, +196 score, +200 found.

## 6. Kernel 0x8286F2E0 (R)

```
R.held = subjob matrix; R.found = 0; R.distance = R.score = distance        // the score starts at d, NOT d*d
for each from point P:
    for each to point Q:   if facing(P.z, Q.z): point_point(P, Q)
    for each to edge E:    if P.side && !E.adv: skip
                           if any(E.min > P.pos + d) || any(P.pos - d > E.max): skip       (xyz)
                           if facing(P.z, E.z): point_edge(P, E, discrete && !E.adv)
for each from edge F:
    for each to point Q:   if Q.side && !F.adv: skip; if Q.pos outside [F.min - d, F.max + d]: skip
                           if facing(F.z, Q.z) && point_edge(Q, F, discrete && !Q.adv): swap(R.from, R.to)
    for each to edge E:    if boxes [F.min - d, F.max + d] and E do not overlap: skip
                           if facing(F.z, E.z): edge_edge(F, E, discrete && !E.adv)
facing(a, b) = angle(a, -b) (wrapped: > pi -> -2 pi) < angle param          (0x8286F258)
angle(u, v) = |u|^2 > 1e-4 && |v|^2 > 1e-4 ? acos(clamp(dot(u/|u|, v/|v|), -1, 1)) : 0   (0x8296EBB0, 1e-4 at 0x8209BE90)
k(A, B) = A.adv == B.adv ? 0.025 : 1.0 (0x8231A844)
point_point(P, Q) (0x8286E880): d2 = |P.pos - Q.pos|^2; s = k d2; reject s >= R.score or d2 >= d*d;
    R.score = s, R.distance = sqrt(d2), R.from = P frame, R.to = Q frame, found
point_edge(P, E, disc) (0x8286EA48): l = P.pos in E's frame; reject k l.z^2 >= R.score or !(d > |l.z|);
    disc: over E's stored points the smallest k((x - l.x)^2 + (y - l.y)^2) below a running bound that starts at R.score;
    else: g = grid round (l.x, l.y), taken if strictly inside E's padded grid box;
    none -> reject; W = E.row0 x + E.row1 y + E.pos; d2 = |P.pos - W|^2; reject k d2 >= R.score or d2 >= d*d;
    R.score = k d2, R.distance = sqrt(d2), R.from = P frame, R.to = E frame with position W, found
edge_edge(F, E, disc) (0x8286F018): disc: each stored point of F as a point (F's rows, position F*(x, y, 0, 1), F.adv);
    else the grid walk of F: q = F.grid start, then 0x8286EE98 (q.y += 0.75 while < max.y and strictly inside, else
    q = (q.x + 0.75, y start) while q.x < max.x); each point -> point_edge(point, E, disc)
```
So **discrete** (LT up and the held item not AdvanceSnap, and the target not AdvanceSnap) snaps to stored points / corners; an
AdvanceSnap target or LT held slides along the target edge plane in 0.75 m steps; an AdvanceSnap from edge slides likewise.
Side-facing AdvanceSnap points only meet AdvanceSnap edges.

## 7. Procedural targets (R)

0x82870388: rays in one batch query ((Simulation+0xBC) vt+60(count, 1, 1); per ray vt+28(start, end, ?, -1, 1, 0, 0, 0.0):
mask -1, radius 0 (I); vt+8 run, vt+12 wait, vt+32(i) hit or null, vt+16 release). Per from object O (Snap From order) and each
of its points p (vt+40): start = p - z 0.3, end = (start + z 0.75) + z 0.3 (z = O's world z). Per hit (ray order): n = hit
normal (+16), Y = n x O.x, X = Y x n (not normalised), position = hit (+0) - n 0.0; a 160-B "Procedural Snap To Point"
(AdvanceSnap 0, rows X, Y, n, position).
0x828709E8(target frame T, list, params, offset (0), second): 5-ray batch; off = T.z 0.3; X = T.x, Y = T.y; if 0.01 > T.z.y
(0x820D71E8: a wall): Y = (0, 1, 0), X = normalise(Y x T.z) (0 if zero length); start = T.pos + off; rays to start + X 0.75,
start - X 0.75 and, in the first pass only, start +- Y 0.75. Per hit with record +96 > 0 (I: hit fraction) whose normal differs
from T.z by more than 1.5258789e-05 in some lane: a point with rows (T.z x hn, T.z, hn, hit - off - hn 0.0).

## 8. Apply 0x82889F58 (R; one tick after the set-up)

1. Wait both jobs (vt+12); cursor+510 = 0; needs held, snap on, cursor+508, and not (vt+68 && LT held).
2. r = job 1 result, set 0. If not found: r = job 2 result, set 1; if found: for i = 0, 1: offset = 0; refinement points =
   0x828709E8(r.to, ..., second = i == 1); job 2 again with the same from objects and these as to objects (begin, reset to counts,
   add, kick, wait); not found -> stop; else r = it, set = i + 2.
3. Not found: snap cleared (+509 = 0, +504 = 4, item vt+40), +508 = 0.
4. Found: S = 0x828710B8(r): L = r.from * r.held^-1 (the snap-from frame in item space), X = 0x82870208(r.from, r.to):
   X = r.to with z negated, y = the target's y or x axis (whichever has the larger |dot| with r.from's y; sign of that dot,
   >= 0 -> +), x = y cross z, position = r.to's; S = OrthoNormalizeRotation(L^-1 X) (0x825C5710: z normalised first, then y and
   x Gram-Schmidt against the rows below, position kept).
   TestPlacement(S, cursor+492) ok: old = item vt+28; item vt+36(S); +510 = 0x8288AC90(old, S, +504, set); +509 = 1; state 2;
   +504 = set. Fails: snap cleared, then +504 = set (sic).
5. 0x8288AC90(old, new, old set, new set): different sets -> 0 for 0 -> 1 or -> 4, else 1; same set != 0 -> 0; same set 0 -> 1 when
   some row component (x, y, z of all four rows) moved by more than 0.2 (0x82181C4C).

## 9. Port (`park_snap.hpp`)

| TU3 | Port | Label |
|---|---|---|
| model locator list / sub_82865230 / 0x82871330 | `parse_park_snap_points`, `load_park_snap_points(archives, arena id)`, `park_snap_build_edge` | R (modelData+0x88 link I) |
| EASTL group order | `GroupTable` (prime copy of 0x82125650) | R |
| world objects, vt+24 / +28 | `park_snap_objects(points, piece rows, AdvanceSnap)`, `park_snap_object_in_box` | R |
| terrain provider vt+72 | `park_snap_append_targets` per piece; the piece prefilter / hash order / ghost skip are the host's | R / P (order) |
| SnappingBatch, kernel | `park_snap_job` (sub-job split, reduce) | R |
| procedural / refinement | `park_snap_procedural_targets`, `park_snap_procedural_refine` with a host `ParkSnapRaycast` | R (ray query semantics I) |
| 0x828710B8 / 0x82870208 / 0x825C5710 / 0x8288AC90 | `park_snap_transform`, `park_snap_target_frame`, `park_snap_orthonormalize`, `park_snap_changed` | R |
| 0x8288A5E0 + 0x82889F58 | `park_snap_match(GodHandSnapQuery, from, to, raycast)` -> `GodHandSnapResult` {frame, set} | R |

Host use (the GodHand `snap` callback): from = `park_snap_objects` of each held item's model at `query.held[i].rows` (all points
then edges; a group: members in order), to = `park_snap_append_targets` over the committed pieces overlapping
`query.search_min/max` (include the picked-up piece's committed copy), raycast = the collision world (mask all, the ghost has
none); the GodHand keeps TestPlacement and the accept rule. The procedural rays run at apply time in the port (TU3: the first
batch at set-up, one tick earlier). The existing `snap_apply` accept rule in park_godhand.cpp equals 0x8288AC90 (its "PROVISIONAL
for the other same-set cases" note can become RECOVERED: same set != 0 never counts).
Not reproduced bit for bit (I): vrsqrtefp / vrefp + Newton steps (sqrt, 1/0.75, normalise), XMVectorACos / XMVectorATan, the
fused multiply-adds; these move results only at exact ties of the grid rounding (x / 0.75 + 0.5 on an integer), the strict box
tests (0.005 margins) and the 45-degree / 1.5 m limits.
Tests (`park_snap_tests`): TU3 constants; point-point (facing 40 / 50 degrees, 1.4 / 1.6 m, the AdvanceSnap weight against the
1.5 start score, nearest wins, the target axis choice); the edge build (pad bottom face hull, FLT_MIN maxima); point-edge grid vs
discrete; procedural ground (set 1) and wall (set 2) with a synthetic ray; 0x8288AC90; OrthoNormalize; retail: counts of 6 pieces,
the pad's hash order, all 542 static models (460 / 2440), two street pads edge to edge (B held at (6.4, 0.2, -0.1) lands at
(6, 0, 0), set 0), and 1.7 m off = no snap.

## 10. Open

1. The arena loader that builds modelData (+0x84 volumes, +0x88 locators): the 0x00EB001B link is by layout.
2. The batch ray query class behind Simulation+0xBC vt+60 (mask -1, args 1 / 0 / 0) and the hit record (+96 meaning).
3. The terrain manager's serial hash order of pieces (0x82867508) - affects only exact score ties between pieces.
4. Parameter block words +0x58 (3) and bytes +0x5C..+0x5F: no reader in the snap code.
5. The other locator types (0, 1, 2, 6) of the piece models.
