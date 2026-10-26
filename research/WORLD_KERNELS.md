# Expanded world-query kernels and the free-deck lab

This note covers the box/capsule/face kernels in `src/world_kernels.cpp`
(written at the end of the previous session without an evidence note) and the
`skate3_deck_lab` smoke harness. These are candidates from the TU3 candidate
image, **not** hardware-verified Xbox parity. The base-XEX/TU3 signature
warning in PARITY_STATUS.md applies.

## Evidence

ReXGlue listings (`research/private/tu3/evidence/*-kernels-rex.asm`) came
from the MSVC-built `vmx_audit` (`ppc-dis.c` `352a4f17...`). That build
reproduces the earlier evidence byte-for-byte. A fresh IDA 9.5 database
(`tu3-kernels-crosscheck.i64`) decoded every word of the 12 functions below.
Every disagreement falls into a known class:

- 816 VA128 +32 misdecodes, none of them written anywhere in these functions;
- 246 vmaddfp/vnmsubfp operands printed in field order;
- 32 `lvsl` cases with RA=0;
- 106 rlwinm/vor aliases.

| Kernel | Address (.pdata insns) | Native review |
| --- | --- | --- |
| Reversed box/triangle SAT | `82ACE968` (22) | **Reviewed.** Calls `82ACF950` with A/B swapped, then XORs the normal |
| Triangle/box SAT | `82ACF950` (328) | **Reviewed.** Branch-free, four axes per `vsel` group. Axis order: triangle normal, box +48/+32/+16, then 9 edge crosses (one Newton step, no gate). `min(d0,min(d1,d2))`, `(e0+e1)+e2`, first or strictly greater wins. **Fixed:** the normal is `axis * ±1.0` through `vmulfp` (82ACFE60), not a sign flip |
| Box projection, single / batch | `82AD8508` (105) / leaf `82AD86B0` | **Reviewed.** Single scales the dot product; batch pre-scales the axes |
| Box maximum feature | `82AD7A98` (668) | **Reviewed.** Classification, face axis and sign, other-axis table `83044248` = {1,2},{0,2},{0,1}. Face corners use index table `83044280` = (0,0),(0,1),(1,1),(1,0) into ±u/±v. Forward segments run 0,1,2,3 with directions −v,−u,v,u, planes −p,−r,p,r and lengths 2h_v/2h_u; reverse runs 0,3,2,1 with the swapped set; normal is axis·(−winding). Edge and vertex corners use sign table `83044260` = (1,1),(1,−1),(−1,−1),(−1,1); vertex axis-0 sign is i>3. The edge segment is initialized inline (`82AD82E0..83B4`) and the plane slot keeps the caller's vector. **Fixed:** three FPU compares (82AD7AEC.., 82AD7B94, 82AD7D14); signed half extents are `h·±1.0` via `vmulfp`, not a sign flip; best-corner selection is `fcmpu; ble`; the edge-segment gate reads the live **`830BDD40`**, now taken from `maximum_feature`'s `normal_threshold` instead of a hard-coded 0x34000000 |
| Box/box SAT | `82ACF448` (321) | Not used; still throws |
| Face clamp | `82ACC298` (89) | **Reviewed.** **Fixed:** the edge-plane gate is `fcmpu` (82ACC328) |
| Segment clip | `82ACC400` (123) | **Reviewed.** **Fixed:** every compare is now `fcmpu` with native polarity. An unordered `|den|` counts as parallel (`bge`); a NaN position is stored into t1 when `den <= 0` (`bge` skip); t0/t1 are not NaN-quieted, since `lfs`/`stfs` don't quiet |
| Segment/face | `82ACC5F0` (270) | **Reviewed.** **Fixed:** the exterior span is FPU `fsubs` plus `fcmpu` (82ACC774..C784). Max-region tag mask, prism +512 override (threshold `821BA88C` = 0x00800000) and the single-point path match |
| Segment/segment | `82ACBAD0` (420) | **Reviewed.** Perpendicular gate (82ACBB30) is `fcmpu`. Clamp `along` to 0 unless `along >= 0` (`bge`), so **NaN becomes 0**. The parallel path (axis choice, `vsel` min/max, anchors, twice-refined `vrefp` distance, line projection) matches. **Fixed:** endpoint choices at 82ACC044..C110 now use `fcmpu` with native polarity (left: A `a0>a1`, B `!(b0>=b1)`; right: A `!(a0>=a1)`, B `b0>b1`) |
| Corner/edge fallback | `82ACCA28` (305) | **Reviewed.** Parallel tests, tag updates and the `al+bl`/`al−d`/`bl−d` selections match. **Fixed:** the projection clamp (82ACCB54) and the parallel distance test (82ACCC48) are `fcmpu; bge`, so NaN takes the "before start" branch |
| Quad/triangle, quad/quad | `82ACCEF0` (570), `82ACD7D8` (621) | **Reviewed.** Transposed, mask-based versions of the C++ loops: edge crossings (refined `vrefp`, mask `|den|>thr ∧ ¬(|off|>|bl·den|) ∧ ¬(0>off·den)`, `along` bounds), containment with `(y·y fused x·x) fused z·z`, W = 1.0, and the same append order. **Fixed:** the `|den|` threshold is the live **`830BDD40`** vector, now the explicit `normal_threshold` parameter of `find_feature_intersection_prism` (was hard-coded 0x34000000). Host difference: native has room for 19 points in a 16-slot prism; the C++ throws at 16 |
| General face/face | inline `82ACE3D8..82ACE960` | **Reviewed.** Masks (0x20000000/0x40000000/1<<e), append order, corner_edge argument roles and the fallback override (`−FLT_MAX` start at `8216E1C8`) match. **Fixed:** every scalar step is FPU. Running minima keep `!(d>=min)` (NaN replaces), `d>0` and `min>largest` use `fcmpu`, the sign-change product is `fmuls`, the crossing difference is `fsubs` with an `fcmpu` magnitude test, and the fallback size test is `fcmpu` |

The capsule callbacks are documented separately in CAPSULE_CALLBACKS.md.

## Differential against unchanged Rust

`tools/compare_world_query_reference/pair_reference.rs` maps the same GP words
to the reference's own `ContactPrimitive` fields, as its `pack()` stores them,
and calls `primitive_triangle_world_contacts`. The corpus comes from
`skate3_pair_tests gen`: 4,096 capsule/triangle/box-against-triangle cases,
generated without libm.

| Result | Value |
| --- | --- |
| Input | `41a41348...` (private) |
| Rust-policy C++ vs Rust | **byte-identical, 4,096/4,096** (`209a7416...`). Unchanged by the fixes above |
| Default reference C++ | 541 cases differ numerically (box 258, triangle 161, capsule 122), **0 accept flips** |
| Coverage | Manifolds of 0–7 points. Counts 2–7 occur for triangle and box, so the segment/face and face/face paths run |

The review fixes change only NaN/denormal behaviour, which this corpus never
produces, so both output hashes are unchanged. Targeted tests
(`native_compare_fixes` in `tests/world_query_tests.cpp`) lock two of them:

- the segment/segment endpoint polarity, where NaN segments move A's tag to −1
  and B's to +1;
- the triangle/box `vmulfp` normal, where a denormal lane is flushed under FTZ
  and kept under the Rust policy.

A third test locks the explicit `830BDD40` quad/quad threshold: an extreme
value suppresses every edge crossing. A fourth locks the box edge-segment gate: an extreme threshold leaves a zero length and direction. The box `h·±1.0` multiply and the corner selection compare can't be observed: under FTZ the following `vmaddfp` already flushes denormal inputs, and dot results are never denormal.

All four tests were mutation-checked: each fails when the old C++ is restored.

The general face/face FPU fixes have no targeted test. Under the FTZ reference
backend, vector results are never denormal, so `d>0` and the min/max compares
differ only on NaN. The `fmuls` product can differ when two tiny distances
underflow, but neither a 200,000-case random search nor a hand-built 1e-20
sliver changed any prism output, because the extra sign-change bit is only used
when the loop-2 crossing conditions also hold. The
clip, clamp, span and box-feature compare fixes have no targeted test yet,
because a NaN reaching them also turns every output word NaN, which hides the
branch.

Agreement with Rust does not verify against TU3. Rust and the C++ may share a
port error in the kernels marked "Rust agreement only", and the review above
found one that the differential cannot see: denormal/NaN behaviour. Native
line review of those kernels remains to do.

## Free-deck lab (`skate3_deck_lab`, diagnostic)

The lab steps one free deck body, with its 15 child volumes, through dispatch
→ TempContactBuffer → builder → solver iterations → body update on an analytic
floor or the University collision. Its host scheduling and conservative
broadphase are diagnostic only.

`private/deck.s3deck` is built from the **unchanged Rust constructor with stock
Collections**; see `private/deck-profile-provenance.json`. It is not a native
capture. Iterations (25) are the native setup value; the later live writer is
unresolved. Face tolerance is the initial value, without the `physics/default`
+0x20 override. Exclusions are disabled.

On the flat floor, the deck comes to rest by tick ~125. Height holds at
y = 0.0297–0.0333 in a period-3 cycle, deterministic across replays. The
stored vy is about −0.163, which is g·dt, because body update applies gravity
after the contact reaction. The earlier `|vy| < 0.1` "settled" check was wrong
for that order. The smoke test (`deck_lab_flat_smoke`, registered only when the
private profile exists) now checks bounded height with no drift over the
second half. Its thresholds are host test values, not recovered ones. On
University (spawn + 1 m, 600 ticks) the run completes with contacts on 574
ticks.

**Why a lone deck tips over.** A flat-floor contact dump (profile `private/deck.s3deck`)
shows 4 contacts per tick, but only one at ground level: one of the two
0.035 m centreline spheres (deck x = 0, z = ±0.235, centre 2 cm below the deck,
from `82C0A3E0`). The rounded box and the side capsules stay 4.8–8.2 cm
above the floor as speculative contacts within the padding limit, because the
spheres reach about 4.7 cm below the deck bottom. With support only on its
centreline, the deck is unconstrained in roll and tips onto a rail on any
slope or nudge. That follows from simulating the **deck alone**. On a real
board, lateral support comes from the trucks and four wheels, which are
separate bodies joined to the deck. Neither the bodies nor those joints are
implemented yet.

Two smaller effects are not explained yet:

- The deck seesaws between the two spheres: pitch alternates ±0.002 and the
  touching sphere swaps every tick.
- It creeps about 6 mm along z per 20 ticks despite friction.

Unresolved: whether the period-3 cycle and the 0.03 rest height match retail,
which needs captures, and which board primitives retail actually uses.
