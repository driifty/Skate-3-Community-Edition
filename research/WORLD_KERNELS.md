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
| Box maximum feature | `82AD7A98` (668) | **Partial.** Near-axis classification, face axis/sign, other-axis table `83044248` = {1,2},{0,2},{0,1}, face corners and edge-plane crosses checked. **Fixed:** three `fcmpu` sites now use FPU compares with native unordered polarity (82AD7AEC.., 82AD7B94, 82AD7D14). The edge/vertex branches are not yet reviewed line by line |
| Box/box SAT | `82ACF448` (321) | Not used; still throws |
| Face clamp | `82ACC298` (89) | **Reviewed.** **Fixed:** the edge-plane gate is `fcmpu` (82ACC328) |
| Segment clip | `82ACC400` (123) | **Reviewed.** **Fixed:** every compare is now `fcmpu` with native polarity. An unordered `|den|` counts as parallel (`bge`); a NaN position is stored into t1 when `den <= 0` (`bge` skip); t0/t1 are not NaN-quieted, since `lfs`/`stfs` don't quiet |
| Segment/face | `82ACC5F0` (270) | **Reviewed.** **Fixed:** the exterior span is FPU `fsubs` plus `fcmpu` (82ACC774..C784). Max-region tag mask, prism +512 override (threshold `821BA88C` = 0x00800000) and the single-point path match |
| Segment/segment | `82ACBAD0` (420) | **Reviewed.** Perpendicular gate (82ACBB30) is `fcmpu`. Clamp `along` to 0 unless `along >= 0` (`bge`), so **NaN becomes 0**. The parallel path (axis choice, `vsel` min/max, anchors, twice-refined `vrefp` distance, line projection) matches. **Fixed:** endpoint choices at 82ACC044..C110 now use `fcmpu` with native polarity (left: A `a0>a1`, B `!(b0>=b1)`; right: A `!(a0>=a1)`, B `b0>b1`) |
| Face/face, specialized quad paths | `82ACCA28` (305), `82ACCEF0` (570), `82ACD7D8` (621) | Rust agreement only |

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

Both tests were mutation-checked: each fails when the old C++ is restored. The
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

Unresolved: whether the period-3 cycle and the 0.03 rest height match retail,
which needs captures, and which board primitives retail actually uses.
