# The rw::collision cylinder (GP type 5) in TU3, and its port (2026-11-09)

Recovered for the world DMOs whose hulls have cylinder volumes (the University bin `ah_DMO_UN_GarbageCanContemporary` and 26
other parkassets models: bins, oil drum, keg, mailboxes, benches, barriers...), which had no rigid body before. IDA copy
`research/private/tu3/symbols/sk83_tu3-cyl.i64`, dumps `research/private/tu3/symbols/cyl..cyl7/` (a Sonnet subagent read the asm;
the interval 82ADB4B0 was re-read by hand). Nothing here is replayed against the game.

Port status:
- `src/world_query.cpp`: `cylinder_gp_instance` (82ADB780), the interval (82ADB4B0, instruction order), GetMaximumFeature (82ADA958;
  constants and cases exact, the scalar order inside the cases INFERRED), FindBestSeparatingDirCylVol / VolCyl (82ACFE70 / 82ACFEC8)
  with GetCandidates (82AD15D0), RimToEdge (82AD02A8), NearestRimToEdge (82AD1520), AddRimToEdgeCandidate (82AD1148),
  AddLineToEdgeCandidate (82ACFF30) and ChooseBestCandidate (82AD2710). NOT ported: AddRimToRimCandidates / RimToRim (82AD1208 /
  82AD0708; its second branch is not transcribed), so a cylinder pair chooses among the other candidates (PROVISIONAL).
- `assets/src/object_dropper.cpp`: the hull loader keeps type 5 volumes (half-height, radius, fatness) and bounds them with the
  GetBBox formula in its wrap path.
- `viewer/examples/dmo_physics.hpp`: the cylinder and capsule mass branches of ComputeSimpleInertia 82AE7228 (the capsule's radius
  guards INFERRED), and every enabled sphere / capsule / box / cylinder volume is a hull entry of the DMO-ground and DMO-DMO pipelines.
- Tests: `tests/world_query_tests.cpp` `cylinder_gp` (layout, intervals, the cap / point / side-edge features, an upright cylinder 1 cm
  over a face: 1 cm separation and 8 cap contacts, the reversed pair, a tipped cylinder's single rim contact).

The recovered material follows (the session notes' cylinder-gp.md and cylinder-gp-helpers.md as written).

# TU3 rw::collision cylinder (GP type 5): recovered behaviour

Source: IDA copy `research\private\tu3\symbols\sk83_tu3-cyl.i64`; dumps in `research\private\tu3\symbols\cyl\` (+ cyl2..cyl6, cyl5 = helpers).
Labels: R = RECOVERED (read in code), I = INFERRED, NF = NOT FOUND / not transcribed.
VMX note: in the asm listing, source operands >= v64 print +32 (v94 = v62, v92 = v60, v87 = v55...). `vmaddfp vD,vA,vB,vC` prints as D = A*C + B.

## 0. Top-level answer
* ComputeContactPoints 82AD43A8, Overlap 82AD4768, FindBestSeparatingDirInline 82AD3AF0 contain NO type-5 code. Type 5 enters only through (a) the 6x6 table 82FD56F0 (separating direction), (b) the per-GP method table 82FD5870 entry 5 (maximum feature / interval(s)). R
* Cylinder is a DEDICATED path for the separating direction (candidate-axis SAT: GetCandidates + ChooseBestCandidate) and for features (GPCylinder::GetMaximumFeature, an 8-gon cap / 1 silhouette edge / 1 point). After that the generic FindFeatureIntersectionPrism / FixUpTriangleResult path runs unchanged. R
* Table 82FD56F0 (index = type_a*6 + type_b, R, read at 82FD56F0..82FD577C): every entry with type_b == 5 and type_a in {0,1,2,3,4} = FindBestSeparatingDirVolCyl 82ACFEC8; every entry with type_a == 5 (incl. 5,5) = FindBestSeparatingDirCylVol 82ACFE70. All other entries unchanged (sphere/sphere 82ACE9C0, tri/box 82ACF950, box/tri 82ACE968, box/box 82ACF448, rest 82ACF070).

## 1. CylinderVolume layout (R)
`CylinderVolume::Initialize` 82ADA4E0 (args f1,f2,f3; f3 unused), `CreateGPInstance` 82ADB780.

| off | meaning | evidence |
|---|---|---|
| +0x00..0x3F | transform rows: x (+0), y (+0x10), z (+0x20 = CYLINDER AXIS), w/pos (+0x30) | Initialize stores gI,gJ,gK,0 (82ADA55C..68); CreateGPInstance uses +0x20 as axis |
| +0x40 | vtable/type ptr (value of global dword_8307212C) | 82ADA538 |
| +0x44 | half-height `hh` (along local Z) | Init f2; CreateGPInstance lfs 0x44 -> dims.x; mass code hh=0x44 |
| +0x48 | radius `R` | Init f1; dims.y |
| +0x4C | not written, unused | |
| +0x50 | fatness (Initialize sets 0.0; asm constant 82165A10 = 0) | CreateGPInstance -> gp+0x80; bbox/mass add it to BOTH hh and R |
| +0x54,+0x58 | 0 (groupID/surfaceID) | |
| +0x5C | flags (Initialize = 1) -> gp+0x94 | |

Axis is local Z. Garbage can bin (0.6396, 0.2794, 0) = hh 0.64, R 0.28, fat 0; frame z row (0,1,0) -> world-Y can. MetalKeg (0.35, 0.22, 0.11): effective hh 0.46, R 0.33 where fatness is used.

## 2. GPInstance construction, type 5 (82ADB780) (R)
Inputs: volume V; optional tm (Matrix44Affine rows tm0,tm1,tm2, tm3=translation). Same transform math as BoxVolume::CreateGPInstance 82AD8758:
```
if tm: X = V.x.x*tm0 + V.x.y*tm1 + V.x.z*tm2   (same for Y from V.y, Z from V.z)
       P = V.w.x*tm0 + V.w.y*tm1 + V.w.z*tm2 + tm3
else:  X,Y,Z,P = V rows 0..3
gp (byte offsets, word = off/4):
 +0x00 = P            (pos)
 +0x10 = Z            (edge/axis dir 0)
 +0x20 = Y
 +0x30 = X
 +0x40 = Z            (face normal 0 = axis)
 +0x50,+0x60 = NOT WRITTEN (box writes them; cylinder does not)
 +0x70 = dims: read-modify-write of the 16B, lane0 = V[+0x44] (hh), lane1 = V[+0x48] (R); lanes 2,3 keep previous gp contents
 +0x80 = V[+0x50] (fatness)
 +0x84 = V (volume tag pointer)
 +0x88 = 0 (user tag)
 +0x8C (byte) = 1, +0x8D (byte) = 1       (port's normal_count / edge_count)
 +0x90 = 5 (type)
 +0x94 = V[+0x5C] (flags)
 +0xA4..0xB0 = sVolumeMethods[5] copy (16 B at 82FD5870 + 5*16 = 82FD58C0):
        82ADA958 GetMaximumFeature, 82ADB4B0 GetInterval, 82ADB608 GetIntervals, 0 (+0xB0)
```
(Port already knows +0xA4.. is not stored; dispatch by type.) Return 1.

## 3. Bounding box (R for the math; name I)
Function at 82ADA578 (`sub_82ADA578`, referenced from the volume method table at 8235AA60 right after Initialize; it is the CylinderVolume GetBBox slot by position and signature: r3 = volume, r4 = tm or null, r5 = flag, r6 = out {min,max}; returns 1). Loads R = +0x48, hh = +0x44, fat = +0x50.
```
(P, a) = (V.pos, V.z)  ; if tm: P = tm*P (rotate+translate), a = tm_rot*a   (82ADA598..5E8)
if flag == 0:                              // rotation-invariant cube
    e = sqrt((R+fat)^2 + (hh+fat)^2)       // rsqrt+2 NR, 0-guarded, 82ADA5F4..68
    half = (e,e,e)
else:                                      // tight
    for i in x,y,z:  s_i = sqrt(|1 - a_i^2|)  (rsqrt+2 NR, 0 -> 0)
        half_i = (R+fat)*s_i + (hh+fat)*|a_i|        // 82ADA690..8F8 (fat is added to both terms)
out.min = P - half ; out.max = P + half ; return 1
```
When tm is null the volume's own transform is used raw (P = V+0x30, a = V+0x20); ComputeVolumeIntegral calls GetBBox with a3 = 0 (cube) for fallback boxes.

## 4. Pair query: every place type 5 appears
### 4a. ComputeContactPoints 82AD43A8 (generic, R)
```
sep = FindBestSeparatingDirInline(&n, gp1, gp2)  // table 82FD56F0[t1*6+t2]
if sep > gp2.fat + padding + gp1.fat: return 0
gp1.GetMaximumFeature(1, n, F1); gp2.GetMaximumFeature(0, -n, F2)   // method table, +0xA4
FindFeatureIntersectionPrism ...; FixUpTriangleResult if type==3 ...  // unchanged
```
Type 5 only changes the three callbacks below. Fatness is the cylinder's +0x50 via gp+0x80, applied by the existing generic offsets (points moved by n*fat).

### 4b. GPCylinder::GetInterval 82ADB4B0 / GetIntervals 82ADB608 (R)
Interval = {min splat @+0, max splat @+0x10}, stride 0x30 in batch.
```
c = dot(P, d); k = dot(Z, d)            // P=gp+0x00, Z=gp+0x40
s = sqrt(|1 - k*k|)  (rsqrt + 2 NR, 0 -> 0; 1.0 = 8231A844)
half = hh*|k| + R*s                      // dims.x*|k| + dims.y*s  (NO fatness here)
min = c - |half| ; max = c + |half|
```
### 4c. GPCylinder::GetMaximumFeature 82ADA958 (ccw = r4, dir, Feature) (R)
Feature words as port's MaximumFeature: +0x10+0x40*i {origin, dir, plane, length(splat)}, +0x210 ownNormal, +0x220 point, +0x230 count. Thresholds: 0.9998 (3F7FF2E5 @822F8B98), 0.02 (3CA3D70A @821E9580), 1/sqrt2 = 0.70710677 (3F3504F3 @820ED414).
```
l = (dot(d,X), dot(d,Y), dot(d,Z))       // X=+0x30, Y=+0x20, Z=+0x10 ; local dir (NOT normalised)
az = |l.z|
if az > 0.9998:                           // CAP face
    ownNormal = (0,0,1,0) local ; z = +hh
    if l.z < 0: ownNormal = (-0,-0,-1,-0) (xor sign all lanes); z = -hh; ccw = !ccw
    c = 0.70710677*R
    V(deg): 0:(R,0,z) 45:(c,c,z) 90:(0,R,z) 135:(-c,c,z) 180:(-R,0,z) 225:(-c,-c,z) 270:(0,-R,z) 315:(c,-c,z)
    ccw != 0 edge order (e0..e7 at +0x10,+0x50,...,+0x1D0): 135->180,180->225,225->270,270->315,315->0,0->45,45->90,90->135
    ccw == 0 edge order: 90->45,45->0,0->315,315->270,270->225,225->180,180->135,135->90
    each edge: origin = start, d = end-start, len = |d| (rsqrt+NR sqrt, 0-guarded), dir = d*recip(len) (vrefp + 2 NR),
               plane = (d x n)/len if ccw, (n x d)/len if cw   (n = ownNormal; unit outward in-face vector), length = splat(len)
    count = 8 ; (+0x220 point not written)
elif az > 0.02:                           // oblique: single support point
    ownNormal = l ; count = 0
    u = (l.x, l.y, 0) / |(l.x,l.y)|  (rsqrt + 2 NR)
    point = (R*u.x, R*u.y, hh)  ;  if l.z < 0: point.z = -hh
else:                                     // near-perpendicular: one side edge
    ownNormal = l ; count = 1
    lh = l/|l|  (3D, rsqrt + 2 NR) ; top = (R*lh.x, R*lh.y, +hh) ; bottom = (R*lh.x, R*lh.y, -hh)
    edge0.origin = top ; dir = (0,0,-1) (= unit(bottom-top)) ; length = |top-bottom| = 2*hh
    edge0.plane (+0x20) NOT written (stale caller register v61)   [I: same "unwritten plane" behaviour as the port's capsule/box 1-edge features]
then local -> world:  ownNormal, plane, dir: rotation only (v = x*X + y*Y + z*Z);
                      point, edge origins: rotation + P (P = gp+0x00);  lengths unchanged.
```
Feature tag (+0) and unused words are not written. Edge origin/dir/plane transform order (asm 82ADB438..B4A8): origin = X*x+P then Y*y.., dir and plane rotation only.
CylinderVolume::GetMaximumFeature 82AD9C78 (Volume vtable slot; 2-point edge along local Z +-hh*Z via FeatureEdge) exists but is not used by the GP path.

### 4d. Separating direction for cylinder pairs (R structure; I/NF where flagged)
`FindBestSeparatingDirCylVol(res, out, cyl, other)` 82ACFE70: `n = GetCandidates(buf, cyl, other)` (returns end pointer) then `ChooseBestCandidate(res, out, buf, count, cyl, other)`. `...VolCyl` 82ACFEC8 = same with (cyl = gp2) and then `out = -out`. Candidate buffer = 19 vectors (0x130).

ChooseBestCandidate 82AD2710 (R):
```
best = MIN_WET_DRY_MIX = 0.0 (splat) ; cylI = cyl.GetIntervals(dirs,n) ; oth = other.GetIntervals(dirs,n) (gp+0xAC)
for i in 0..n-1:
    s1 = oth[i].min - cylI[i].max ; s2 = cylI[i].min - oth[i].max
    s = s1 ; flip = 0 ; if s2 > s1: s = s2 ; flip = 1
    if first or s > bestSep: bestSep = s ; bestDir = &dirs[i] ; bestFlip = flip
out = bestFlip ? -dirs[best] : dirs[best]      // direction from cylinder toward other; res = splat(bestSep)
```
(n == 0 would dereference null: native behaviour, never happens since c[0] always exists.)

GetCandidates 82AD15D0 (cyl = gp A, other = gp B). Notation: P,Z=A.pos,A.axis(+0x10); hh,R=A.dims; Ct = P+Z*hh, Cb = P-Z*hh; threshold FLT_MIN = 1.1754944e-38.
```
c[0] = Z
for i < B.byte(+0x8C): c.push(B[+0x10 + 16*i])                  (R)
if B.type == 1 (sphere):                                       (R)
    d = B.pos - P ; w = Z x d
    if |w|^2 < FLT_MIN: e = (Z.x > 0.5 ? J : I) ; w = Z x e
    c.push( Z x normalize(w) )                                  // unit, perpendicular to axis
if B.type == 5 (cylinder, hh2,R2,P2,Z2, C2t = P2+Z2*hh2, C2b = P2-Z2*hh2):       (R structure)
    AddRimToEdgeCandidate(C2t, Z2, R2, base=P, dir=Z, mid=0, half=hh)          // rim of B vs axis segment of A
    AddRimToEdgeCandidate(C2b, Z2, R2, base=P, dir=Z, mid=0, half=hh)          // note normal stays Z2
    AddRimToRimCandidates(A, B, c, n)
    (then falls through into the common part below, which runs for B = cylinder because B.byte(+0x8D) == 1)
common part:
  if B.byte(+0x8D) == 1:                       // capsule or cylinder B: axis segment base=B.pos, dir=B[+0x40], half=B.dims.x
      AddRimToEdgeCandidate(Ct,  Z, R, B.pos, B[+0x40], 0, B.dims.x)
      AddRimToEdgeCandidate(Cb, -Z, R, B.pos, B[+0x40], 0, B.dims.x)
      AddLineToEdgeCandidate(P, Z, B.pos, B[+0x40], 0.0, B.dims.x)       // infinite axis line of A vs B's axis segment
      return n
  elif B.type == 4 (box):    3x{pick sign of each box axis vs (P - B.pos) -> corner}, then AddRimToEdgeCandidate for the 3 box edges
        at that corner against Ct, 3 against Cb (normal -Z), then 6x AddLineToEdgeCandidate (A's axis line vs those box edge segments, half-length = box dim) -- structure R (calls at 82AD1C60..82AD23xx), exact corner/sign wiring I
  elif B.type == 3 (triangle): 3x NearestRimToEdge(Ct,Z,hh,R, edge_i p0,p1) (result pushed directly, edges (+0x00..)->..), then 3x AddLineToEdgeCandidate(axis line vs triangle edge i with mid=0.5, half=0.5 on the p0->p1 vector) -- R structure, I wiring
  else: return n
```
Helpers (all in `research\private\tu3\symbols\cyl5\`):
* AddRimToEdgeCandidate 82AD1148 (R): `P+ = dir*(mid+half)+base ; P- = dir*(mid-half)+base ; list[n++] = RimToEdge(center, normal, radius, P+, P-)`.
* NearestRimToEdge 82AD1520 (R): `axis = (dot(edgeDirHint?...))` -> `n' = (0 > Z_dot...) ? -Z : Z` picked by sign of (v86.Z) vs 0, `center' = center + n'*hh`, return RimToEdge(center', n', R, p0, p1).
* AddLineToEdgeCandidate 82ACFF30 (I): `list[n++] = normalize(lineDir x edgeDir)`; if that cross has |.|^2 < eps (parallel) it instead builds a direction from the segment endpoint offset (mid+-half) perpendicular to lineDir (three-way selection by sign of mid-half vs 0 / mid+half) and normalises it. Exact epsilon and endpoint choice NF (see "not found").
* AddRimToRimCandidates 82AD1208 (R): `u = A.Z x B.Z ; if |u|^2 > FLT_MIN: u /= |u|` then 4 RimToRim calls, each pushes if it returns true:
  (C1t, +Z1, R1, C2t, +Z2, R2, +u), (C1b, -Z1, R1, C2t, +Z2, R2, -u), (C1t, +Z1, R1, C2b, -Z2, R2, -u), (C1b, -Z1, R1, C2b, -Z2, R2, +u).
* RimToEdge 82AD02A8 / RimToRim 82AD0708: iterative closest-feature solvers (RimToEdge: orders the edge so edge.n >= 0, projects into the rim plane, takes the closed-form point when the discriminant allows, otherwise a <=10 iteration refine using vrefp reciprocals; result = unit vector perpendicular to the edge and to the rim tangent at the closest rim point, or the rim-to-edge vector, selected against threshold constant at 830BDDB0). Numerics NOT transcribed.

## 5. Mass properties (R)
`ComputeVolumeIntegral` 82AE7058: typeID 0 -> 0; `ComputeSimpleInertia` 82AE7228 succeeds for typeID 1..5 except triangle(3) -> (diag, volint); `ConstructIntegral(result, diag, volint)`; `TransformIntegral(result, &vol.transform)`. Aggregates of simple/KD mapped arrays go through 82AE6F88 (sum rows 0..3 of each child integral; nothing type-specific). Fallback for other types: GetBBox(a3=0) + ComputeFatBoxInertia with extents*0.5 (k5_OSideJumpScalar 8209975C = 0.5).

ComputeSimpleInertia cylinder (default branch at 82AE742C), constants verified from the IDB: 3.0 (cv_MaxDTRatio 82063B08), 4.0 (82257308), 0.5 (8209975C), 1/12 = 3DAAAAAB (822F8BE8), 2*pi = 40C90FDB (820B411C):
```
Rf = R + fat ; H = hh + fat
diag.x = diag.y = (4*H*H + 3*Rf*Rf) * (1/12)        // = H^2/3 + Rf^2/4 ; per unit volume, axis = local Z
diag.z = Rf*Rf * 0.5
diag.w = 0
volint = H * Rf * Rf * 2*pi                          // = pi*Rf^2*(2H)
```
ConstructIntegral 82AE6CB8 (generic for all types):
```
result.w = (0,0,0,volint)      // row 3: volume in w
result.x = ((y+z-x)*volint*0.5, 0,0,0)  -> xAxis.x
result.y: yAxis.y = (z+x-y)*volint*0.5
result.z: zAxis.z = (x+y-z)*volint*0.5   (x,y,z = diag.x,y,z; all off-diagonals 0)
```
(volint is the volume; diag is the inertia per unit mass about the three local axes; the integral stores the 2nd moments times volume.) Then TransformIntegral to the volume's transform (cylinder frame Z = axis).
Capsule/sphere/box branches share the same function; the port's `rs::box_moments` equivalent for cylinder = the formulas above.

## 6. Not found / needed
1. RimToEdge 82AD02A8 and RimToRim 82AD0708 numerics (candidate-axis helpers) not transcribed; needs a careful VMX128 read or a `vmx_run.py` replay (asm in cyl5\). Affects only the CHOICE of the separating direction among candidates.
2. AddLineToEdgeCandidate parallel-case epsilon/selection, and the exact box-corner/triangle wiring in GetCandidates (82AD1B00..82AD26E4) only structurally mapped; thresholds in unk_830BDDB0 / v13 compare constants not read.
3. Edge plane word for the near-perpendicular (1-edge) feature is unwritten (stale register): the port must keep caller scratch like it does for capsule/box.
4. CylinderVolume GetBBox name unconfirmed (slot identified by signature); Volume vtable at runtime (dword_8307212C) is zero in the static DB.
5. PrimitivePairIntersect 82AD3CD8 and Sk8/SkaterDmo ComputeContactPoints (8277B720, 8277CF90) reuse 82AD3AF0 and the same callbacks; no extra type-5 handling was looked for beyond calling those.
6. Line-segment intersection (CylinderVolume Fat/ThinLineSegIntersect 82ADC3E8/82ADCFC8, rwcCylinderLineSegIntersect 82ADA3E0) not analysed (not needed for rigid body contacts).

## 7. Exact helpers
See cylinder-gp-helpers.md (RimToEdge, NearestRimToEdge, AddRimToEdge, AddLineToEdge, GetCandidates ordered list: exact; RimToRim: partial).

# 7. Exact helpers (cylinder SAT candidates) - TU3 82AD0xxx / 82AD1xxx / 82ACFF30

Sources: asm in `research\private\tu3\symbols\cyl5\` (RimToEdge/AddLine/NearestRim/AddRimToEdge/RimToRim) and `...\cyl\82AD15D0-asm.txt` (GetCandidates).
All labels R (read from asm) unless marked I. This is the operand order the asm uses; the notation below is mine.

## 7.0 Conventions (verified against the asm)
* VMX listing: `vmaddfp vD,vA,vB,vC` = A*C + B (non-128 form); `vmaddfp128/vmaddcfp128 vD,vA,vB,vD` = A*B + D(old); `vnmsubfp vD,vA,vB,vC` = B - A*C; `vnmsubfp128 vD,vA,vB,vD` = D(old) - A*B. `vsel vD,vA,vB,vC` = (A & ~C) | (B & C) (non-128); `vsel128 vD,vA,vB,vD` uses old D as the mask. Printed v>=64 source operands are real reg - 32.
* `yzx(v)` = vpermwi 0x63 = (v.y, v.z, v.x, v.w). **cross(a,b) = yzx( a*yzx(b) - yzx(a)*b )** (the asm always does `vnmsubfp t,yzx(a),(a*yzx(b)),b`, i.e. t = a*yzx(b) - yzx(a)*b then yzx). dot3 = vmsum3fp (lanes xyz).
* `vcmpgtfp.` + `mfocrf r,2` + `extrwi r,r,1,24` = "ALL four lanes of A > B" (CR6 LT). With splat operands that is the scalar compare; NaN/unordered = false. `vcmpgtfp` (no dot) = per-lane mask.
* **rsqrt step (N1)**: `r0 = vrsqrtefp(x)`; `r1 = r0 + (0.5*r0)*(1 - x*r0*r0)` computed as `t = 1 - x*(r0*r0)` (vnmsubfp), `r1 = vmaddfp(0.5*r0, t, r0)`. **N2** repeats it once more with r1 -> r2. Unit vector = `v * r` (no zero guard unless a vsel follows). 0.5 = vcsxwfp(1,1), 1.0 = vcsxwfp(1,0).
* **recip step**: `r0 = vrefp(x)`; `r1 = r0 + r0*(1 - r0*x)`; (two steps = `r2 = r1 + r1*(1 - r1*x)`).
* Constants: FLT_MIN = 0x00800000 (flt_821BA88C @821BA88C and unk_8212BF44; 830BDDB0 is a splat of it written by CRT init 82F83868: `lvlx(8212BF44) -> vspltw -> 830BDDB0`). 0.5 = 0x3F000000 (k5_OSideJumpScalar @8209975C). 0.0 (MIN_WET_DRY_MIX @82165A10). 1.0 = 0x3F800000.
* ABI: Xbox 360 param slots: AddRimToEdge/AddLine pass float args in f1,f2 and consume r-slots (so `candidateList` is r10 for AddRimToEdge, r9 for AddLine; `next` for AddRimToEdge is the 9th arg on the stack).

## 7.1 RimToEdge 82AD02A8
`V3 RimToEdge(V3* result r3, c r4, n r5, R r6 (VecFloat splat), p0 r7, p1 r8)` -> stores `*result` (16 B) and returns r3 = result pointer (no bool). Result = (approximately) unit vector pointing FROM the rim point TO the edge point; lane w copies the w of the selected source (p/c arithmetic). Not exactly unit: one rsqrt NR step.
T = splat(FLT_MIN) from 830BDDB0 (=0x00800000, see 7.0). `s0 = 1.0`.
```
E  = p1 - p0
EdotN = dot(E, n)
swap = (0 > EdotN)                       // mask
Pu = swap ? p0 : p1 ;  Pl = swap ? p1 : p0           // Pu: higher along n
Ep = cross(cross(n,E), n)  =  E - n*(n.E) (computed as the cross chain)   // 82AD0310..0324
hl = dot(Pl - c, n) ; dl = (Pl - c) - n*hl           // perp part of lower end, `dl`
den = dot(E, Ep)                                     // |Ep|^2
r   = vrefp(den); r = r + r*(1 - r*den)              // ONE recip step (not two)
inv = (den > 0) ? r : den
tp  = dot(c - p0, Ep) * inv
rl  = vrsqrtefp(dot(dl,dl))                          // raw estimate, used below
mid_in = (tp > 0) & (1.0 > tp)
Qp  = E*tp + p0                                      // vmaddfp v13,v11,v13,v8 : A*C+B = E*tp + p0
Pc  = mid_in ? Qp : Pu                               // 'candidate on the upper side'
hc  = dot(Pc - c, n) ; dc = (Pc - c) - n*hc          // perp part
x   = dot(dc,dc)
r1  = N1(rsqrt(x)) ; dcu = dc * r1
dcs = (T > x) ? dc : dcu
Ru  = dcs*R + c                                      // rim point near Pc   (vmaddfp: A*C+B)
dls = (T > dot(dl,dl)) ? dl : dl * N1(rl)            // N1 uses rl and its own dot
Rl  = dls*R + c                                      // rim point near Pl
du  = dot(Ru - Pc, E)
dlE = dot(Rl - Pl, E)
if (du*dlE > 0):                                     // all-true compare, NaN/0 -> goes to iterate branch
    // closed form (82AD03FC)
    K   = (|dlE| > |du|)
    Rs  = K ? Ru : Rl ; Es = K ? Pc : Pl
    u0  = Es - Rs ; rho = Rs - c ; Tr = cross(rho, n) ; cr = cross(Tr, E)
    ret = (dot(u0,u0) > T)        ? u0 * N1(rsqrt(|u0|^2))
        : (dot(cr,cr) > T)        ? cr * N1(rsqrt(|cr|^2))
        :                           n
    *result = ret
else:
    // bracket: (hi,lo) = (max,min) of (du,dlE) with attached (rim,edge) points
    if (dlE > du): swap the three pairs so that  hiV=dlE (hiRim=Rl, hiEdge=Pl) loV=du (loRim=Ru, loEdge=Pc)
    else           hiV=du (hiRim=Ru, hiEdge=Pc) loV=dlE (loRim=Rl, loEdge=Pl)
    s = 1.0 ; i = 0
    while (hiV > loV):                                   // all-true compare at loop top; checked before every iteration
        d   = hiV - loV
        d1  = 1/d  (vrefp + TWO recip steps) ; k1 = 1/(s+1.0) (vrefp + TWO recip steps)   // s+1.0 = old s
        s   = s * 0.5                                    // (new s) applied before use below
        lam = k1 * ( d1*hiV + s )                        // A*C+B = d1*hiV + s_new ; then * k1
        P   = loEdge*lam + hiEdge*(1-lam)                // vmaddfp v13,v10,v9,v13 with v9 = hiEdge*(1-lam)
        pp  = (P - c) - n*dot(P - c, n)
        x   = dot(pp,pp) ; ppu = pp*N1(rsqrt(x)) ; pps = (T > x) ? pp : ppu
        Rn  = pps*R + c
        g   = dot(Rn - P, E)
        if (0 > g):  loEdge = P ; loRim = Rn ; loV = g        // mask true
        else:        hiEdge = P ; hiRim = Rn ; hiV = g
        if (++i >= 10) break                                  // at most 10 body executions
    if (hiV > -loV):  (rim,edge) = (loRim, loEdge)  else (rim,edge) = (hiRim, hiEdge)   // "-loV" = loV ^ 0x80000000
    u0 = edge - rim ; rho = rim - c ; Tr = cross(rho, n) ; cr = cross(Tr, E)
    ret = (dot(u0,u0) > T) ? u0*N1(rsqrt) : (dot(cr,cr) > T) ? cr*N1(rsqrt) : n         // same select as closed form
```
Notes: (a) every `cross` above is the yzx recipe of 7.0. (b) `N1` in the final normalisations is ONE rsqrt step (not two); (c) the `s*0.5` happens before the `lam` numerator and the denominator uses the old s+1 (asm 82AD0500..0548). (d) `T > x` selects the raw vector when the vector is (nearly) zero. (e) the first compare uses a product `du*dlE > 0` as an all-lane compare against 0.

Evidence/addresses: pre-computation 82AD02A8..82AD03E8; closed form 82AD03FC..82AD049C; swap 82AD04A4..04D8; loop 82AD04E4..05D4; exit select 82AD05D8..; hi-end epilogue 82AD0680..06FC; lo-end epilogue 82AD05FC..0678.

## 7.2 NearestRimToEdge 82AD1520 and AddRimToEdgeCandidate 82AD1148
```
NearestRimToEdge(result r3, c r4, n r5, halfLen r6 (splat), R r7, p0 r8, p1 r9):
    w = p0 - c ; E = p1 - p0
    X = cross(E, cross(E, w))                 // E x (E x w)
    n' = (0 > dot(X, n)) ? n : -n             // -n = n ^ 0x80000000
    c' = n'*halfLen + c                       // vmaddfp A*C+B
    return RimToEdge(result, c', n', R, p0, p1)       // result pointer returned

AddRimToEdgeCandidate(center r3, normal r4, R r5, base r6, dir r7, mid f1, half f2, list r10, next stack):
    i = (*next)++                              // increment happens BEFORE the call
    Pplus  = dir*(mid+half) + base             // fadds f1,f2 ; vmaddfp: A*C+B
    Pminus = dir*(mid-half) + base             // fsubs f1,f2
    list[i] = *RimToEdge(tmp, center, normal, R, Pplus, Pminus)       // p0 = Pplus, p1 = Pminus
```

## 7.3 AddLineToEdgeCandidate 82ACFF30
`(lineP r3, lineD r4, edgeB r5, edgeD r6, mid f1, half f2, list r9, next r10)`; epsilon = FLT_MIN (0x00800000 @821BA88C). `N2(v,x)` = v * rsqrt(x) with TWO steps, no zero guard.
```
i = (*next)++ ; slot = &list[i]
C0 = cross(lineD, edgeD) ; slot = C0 ; d2 = dot(C0,C0)
if (FLT_MIN > d2):                           // parallel (all-lane compare)
    w = lineP - edgeB
    perp = cross(cross(lineD, w), lineD)     // component of w perpendicular to lineD (unnormalised)
    slot = perp ; q2 = dot(perp,perp)
    if (FLT_MIN > q2) slot = lineD
    else              slot = N2(perp, q2)
    return
q   = cross(lineD, C0)
den = dot(q, edgeD) ; num = dot(q, lineP - edgeB)
r = vrefp(den); r = r + r*(1 - r*den); r = r + r*(1 - r*den)        // two recip steps
t0 = r * num
dt = t0 - mid
if (dt > half):                              // fadds: Q = edgeD*(mid+half) + edgeB
    Q = edgeD*(mid+half) + edgeB
    cand = cross(lineD, cross(Q, lineD))     // Q is NOT offset by lineP (native; the line is assumed to pass through the origin here)
    slot = N2(cand, dot(cand,cand))
elif (-half > dt):                           // fneg f2
    Q = edgeD*(mid-half) + edgeB             // same formula
    slot = N2(cand, ...)
else:
    slot = N2(C0, d2)
```
(Note the native asymmetry: the parallel case and `t0` use `lineP - edgeB`, the clamp cases use the absolute endpoint Q. Port must keep it.)

## 7.4 GetCandidates 82AD15D0, one ordered list
Inputs: A = cylinder GP (r4), B = other GP (r5), buffer r3 (19 vectors, 0x130 B, allocated by the caller). No bounds check exists anywhere in the function (no compare of the count against a limit); max possible count is 16 (box: 1 + 3 + 3 + 3 + 6). Return = count (r3) read from the stack counter, except the "unsupported type" exit which returns the register count r11. k = 0.5 (f30), zero = 0.0 (f31).
Notation: P = A+0x00, Z = A+0x40 (axis), hh = A+0x70 .x, R = A+0x74 (dims.y; splat), Ct = Z*hh + P, Cb = P - Z*hh; B.pos = B+0x00; B.axis0 = B+0x40; B.dims = B+0x70.
```
list[0] = Z                               (82AD1604)
n = 1 ; for i in 0 .. byte(B+0x8C)-1: list[n++] = *(B + 0x10 + 16*i)         (82AD1620..1650)
if B.type == 1 (sphere):                  (82AD1664..17C4)
    d = B.pos - P ; w = cross(Z, d)
    if (FLT_MIN > dot(w,w)):              // all-lane compare
        e = (Z.x > 0.5) ? J : I           // I = gIVector, J = gJVector (K is stored but not selectable); compare is "all lanes Z.x(splat) > 0.5"
        w = cross(Z, e)
    list[n++] = cross(Z, N2(w, dot(w,w)))        // 2 rsqrt steps, no guard (82AD1764..17C4)
if B.type == 5:                           (82AD17C8..18F4)
    Z2 = B+0x40 ; hh2 = B.dims.x ; R2 = B.dims.y ; C2t = Z2*hh2 + B.pos ; C2b = B.pos - Z2*hh2
    AddRimToEdgeCandidate(C2t, Z2, R2, base=P, dir=Z, mid=0, half=hh)
    AddRimToEdgeCandidate(C2b, Z2, R2, base=P, dir=Z, mid=0, half=hh)        // normal stays +Z2
    AddRimToRimCandidates(A, B, list, &n)                                    // see 7.5
    n = counter
// common part (82AD18F8): center slot = Ct, normal slot = Z (+Z), radius slot = R (splat of A dims.y)
if byte(B+0x8D) == 1:                     // capsule or cylinder as segment: base = B.pos, dir = B+0x40, hB = B.dims.x
    AddRimToEdgeCandidate(Ct,  Z, R, B.pos, B+0x40, 0, hB)
    AddRimToEdgeCandidate(Cb, -Z, R, B.pos, B+0x40, 0, hB)           // Cb = P - Z*hh ; normal = -Z
    AddLineToEdgeCandidate(P, Z, B.pos, B+0x40, 0, hB)
    return n
else if B.type == 4 (box):                (82AD1A78..2378)
    u0,u1,u2 = B+0x40, B+0x50, B+0x60 ; h0,h1,h2 = B.dims.x/.y/.z ; Bp = B.pos
    // top cap: corner chosen from g = Ct - Bp
    e_i = (0 > dot(g, u_i)) ? -h_i : +h_i            (i = 0,1,2)
    Cn  = Bp + u0*e0 + u1*e1 + u2*e2                 // order: (u0*e0 + u1*e1), + u2*e2, + Bp
    AddRimToEdgeCandidate(Ct, Z, R, Cn, u0, -e0, h0)
    AddRimToEdgeCandidate(Ct, Z, R, Cn, u1, -e1, h1)
    AddRimToEdgeCandidate(Ct, Z, R, Cn, u2, -e2, h2)
    // bottom cap: g' = Cb - Bp  (center = Cb, normal stays +Z)
    e'_i = (0 > dot(g', u_i)) ? -h_i : +h_i ; Cn' = Bp + u0*e'0 + u1*e'1 + u2*e'2
    AddRimToEdgeCandidate(Cb, Z, R, Cn', u0, -e'0, h0)
    AddRimToEdgeCandidate(Cb, Z, R, Cn', u1, -e'1, h1)
    AddRimToEdgeCandidate(Cb, Z, R, Cn', u2, -e'2, h2)
    // axis line of A against the 6 box edges that touch the three corners next to the +Z corner
    m_i = (0 > dot(Z, u_i)) ? -h_i : +h_i
    Ea = Bp - m0*u0 + m1*u1 + m2*u2 ; Eb = Bp + m0*u0 - m1*u1 + m2*u2 ; Ec = Bp + m0*u0 + m1*u1 - m2*u2
         (asm: Ea = u2*m2 + (u0*(-m0) + u1*m1) + Bp ; Eb = u2*m2 + (u0*m0 - u1*m1) + Bp ; Ec = (u0*m0 + u1*m1) - u2*m2 + Bp)
    AddLineToEdgeCandidate(P, Z, Ea, u1, -m1, h1)
    AddLineToEdgeCandidate(P, Z, Ea, u2, -m2, h2)
    AddLineToEdgeCandidate(P, Z, Eb, u2, -m2, h2)
    AddLineToEdgeCandidate(P, Z, Eb, u0, -m0, h0)
    AddLineToEdgeCandidate(P, Z, Ec, u0, -m0, h0)
    AddLineToEdgeCandidate(P, Z, Ec, u1, -m1, h1)
    return n (= 1 + byte(B+0x8C) + 12)
else if B.type == 3 (triangle):           (82AD2380..26E8)  V0 = B+0x00, V1 = B+0x30, V2 = B+0x20
    list[n++] = NearestRimToEdge(P, Z, hh(splat), R, V0, V1)
    list[n++] = NearestRimToEdge(P, Z, hh(splat), R, V1, V2)
    list[n++] = NearestRimToEdge(P, Z, hh(splat), R, V2, V0)
    d = B+0x70 (dims.x,y,z = edge lengths) :
    AddLineToEdgeCandidate(P, Z, base = B+0x00, dir = B+0x40, mid = 0.5*d.x, half = 0.5*d.x)
    AddLineToEdgeCandidate(P, Z, base = B+0x30, dir = B+0x50, mid = 0.5*d.y, half = 0.5*d.y)
    AddLineToEdgeCandidate(P, Z, base = B+0x20, dir = B+0x60, mid = 0.5*d.z, half = 0.5*d.z)
    return n
else return n (register r11 = count so far)
```
Details: the "mid/half" 0.5*d use `vmulfp(splat(d_i), splat(0.5))` then lfs of the lane (0.5 from f30 = k5_OSideJumpScalar, 8209975C). Argument slots for AddRimToEdge: center r3, normal r4, radius r5, base r6, dir r7. Triangle NearestRimToEdge receives center = P (not Ct) and the half-length vector splat(hh).
Candidate counts: sphere 1+k+1; capsule 1+k+2+1; cylinder 1+1+2+(<=4)+2+1 = 11 max; box 16; triangle 8 (k = byte(B+0x8C): box 3, triangle 1, cylinder/capsule 1 (I for capsule)).

Note for the box branch the register `v13` consumed at 82AD1A88 (`vsubfp v61,v13,v62`) is Ct (left by the common prelude vmaddcfp128 at 82AD1928), so g = Ct - Bp.

## 7.5 AddRimToRimCandidates 82AD1208 (R) and RimToRim 82AD0708 (PARTIAL)
AddRimToRimCandidates(A r3, B r4, list r5, next r6):
```
Z1 = A+0x40 ; Z2 = B+0x40 ; P1 = A.pos ; P2 = B.pos ; R1 = A dims.y ; R2 = B dims.y ; hh1 = A dims.x ; hh2 = B dims.x
x = cross(Z1, Z2)                               // yzx recipe with a=Z1,b=Z2
if (dot(x,x) > FLT_MIN):                        // all-lane compare
    u = x * N2(rsqrt(dot(x,x)))                 // two rsqrt steps, no guard
    C1t = P1 + Z1*hh1 ; C1b = P1 - Z1*hh1 ; C2t = P2 + Z2*hh2 ; C2b = P2 - Z2*hh2
    if RimToRim(C1t,  Z1, R1, C2t,  Z2, R2,  u, &list[n]) n++
    if RimToRim(C1b, -Z1, R1, C2t,  Z2, R2, -u, &list[n]) n++
    if RimToRim(C1t,  Z1, R1, C2b, -Z2, R2, -u, &list[n]) n++
    if RimToRim(C1b, -Z1, R1, C2b, -Z2, R2,  u, &list[n]) n++
```
(Each call returns a bool in r3 (low byte); it writes `list[n]` even when it returns 0 but n is only incremented on 1.) Argument slots: RimToRim(c1 r3, n1 r4, R1 r5 (splat), c2 r6, n2 r7, R2 r8 (splat), u r9, out r10).

RimToRim 82AD0708, what is exact (all in the file `cyl5\82AD0708-asm.txt`):
```
// 1.0=0xe 3F800000, 0.5, 2.0 (cv_Gravity 82060C50) , eps2 = 1e-7 = 0x33D6BF95 (flt_822F8AA8), T = FLT_MIN
if (FLT_MIN > min(R1,R2) * 1e-7) return 0                                   // 82AD0724..0798  (vminfp128 lane min)
a1 = cross(u, n1) ; a2 = cross(u, n2)
q1 = c1 - R1*a1 ; q2 = c2 + R2*a2                                           // 82AD07E8..07F0 (q2 = a2*R2 + c2 via vmaddfp)
perp2 = (q1-c2) - n2*dot(q1-c2, n2) ;  if (R2*R2 > dot(perp2,perp2)) return 0   // q1 strictly inside cyl 2
perp1 = (q2-c1) - n1*dot(q2-c1, n1) ;  if (R1*R1 > dot(perp1,perp1)) return 0   // q2 strictly inside cyl 1
dc = c1 - c2
if (min(R1,R2)*1e-7 > |dot(dc,u)|):                 // 82AD08A4: centres coplanar w.r.t. u
    d1 = (T > |perp1|^2) ? perp1 : perp1*N1(rsqrt|perp1|^2)            // perp1 as above (q2 - c1 perp to n1)
    r1p = d1*R1 + c1
    t  = (r1p - c2) - n2*dot(r1p - c2, n2) ; d2 = (T > |t|^2) ? t : t*N1(...)
    r2p = d2*R2 + c2 ; w = r2p - r1p ; *out = w
    if (|w|^2 > FLT_MIN): *out = w * N2(rsqrt|w|^2) ; return 1
    else                  *out = cross(n1+n2, u) * N2(rsqrt(|cross|^2)) (no guard) ; return 1   // 82AD09BC..0A10
else:                                               // 82AD0A20
    s0 = c1
    if ((R1+R2)^2 > |dc|^2 and |dc|^2 > FLT_MIN):  // Heron seed
        L = (|dc|^2 == 0) ? 0 : |dc|^2 * N2(rsqrt|dc|^2)  (= |dc|)
        s = 0.5*(L+R1+R2) ; A = sqrt(s(s-L)(s-R1)(s-R2)) (one N2 rsqrt, 0 -> 0)
        invL, invR1 = vrefp + TWO recip steps each
        sinT = (2.0*A * invL) * invR1 ; s0 = c1 + (q1-c1)*sinT
    // then seeds S1,S2 and an alternating projection / bracket loop (counter r8, 10 iterations)
    // ending in the same 3-way select as RimToEdge:  out = (|u0|^2>T) ? u0*N1 : (|cr|^2>T) ? cr*N1 : n1 ; return 1
    // some paths `return 0` (82AD0D98 bne -> 82AD078C) when a rim point falls inside the other cylinder.
```
**NOT transcribed**: the second-branch seed pairs and the unrolled 10-step loop (82AD0BB8..82AD1138, about 240 instructions: seed S1 = R1*unit(perp1(q2-c1)) + c1, S2 = R2*unit(perp2(s0-c2)) + c2, then a bracketed refinement exactly like RimToEdge's 10-iteration loop but alternating the two rims, with the final three-way select at 82AD1128..1138). Needed: a register-by-register transcription like 7.1 (about 1 more hour of asm work) or a `vmx_run.py` replay of 82AD0708 against recorded inputs to validate a port.
