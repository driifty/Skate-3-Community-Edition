# Native capsule callback slice

This continuation adds the capsule callbacks needed before full capsule/world
queries can be enabled. It does not establish that any board component uses a
capsule. Board primitive identity, native GP construction and the segment/face
prism paths remain unrecovered/incomplete. Full pair queries still reject
capsules; no sphere replacement or guessed contact path was added.

## Native evidence / implementation

Mapped TU3 GP callback table `82FD5870 + 16*2` identifies:

| Address | Callback |
| --- | --- |
| 82AD98A0 | Capsule maximum feature: endpoint or segment at the native strict 0.05 tangent gate |
| 82AD99C8 | Single projection: centre dot direction +/- abs(axis dot direction) * half-length |
| 82AD9A88 | Batch projection, same instruction order and scalar fmuls as single |
| 82AC6E50 | Segment initialization: one rsqrt refinement, one reciprocal refinement, runtime threshold and explicit unwritten plane scratch |

Centre is GP+0, axis GP+64, half-length GP+112. Radius/fatness is deliberately
excluded from projections; the existing SAT caller handles it separately.
The feature callback does not use r4 mode. Native segment endpoints are plus
then minus. Point branches preserve all segment scratch. Segment branches copy
the existing scratch plane rather than fabricating zeros. The public API takes
that scratch and the live normal threshold explicitly.

Changes are in world_query.hpp / world_query.cpp, routed through existing
FeatureOps/QueryOps numerical policies. Generic SAT and pair-query dispatch
are not expanded beyond their recovered sphere/triangle contract.

Fresh headless IDA 9.5 database and independent ReXGlue listings are private in
research/private/tu3. All 215 target words decode. Comparison: 186 exact textual
matches, 23 known IDA VA+32 source-register misdecodes, five FMA operand-printing
permutations and one vmr/vor alias; no other or branch disagreement. ReXGlue
encoding/dataflow remains the instruction reference. Nothing is Xbox hardware
verified; the base-XEX/TU signature-source warning in PARITY_STATUS.md persists.

## Tests / differentials

The world-query suite now has 143 analytic/regression checks (both policies),
including projection bounds, excluded radius, endpoint sign, tangent equality,
segment normalization, zero-length selection and exact scratch preservation.
All 14 integrated ctest suites pass Release and Debug with strict MSVC 19.44 FP.

The differential stages 32 byte-identical reference sources with the existing
world-query staging workflow. Relevant unchanged sources are world_contact/
feature.rs, projection.rs, arithmetic.rs and the arithmetic/estimate dependencies.
Only the harness changes; the Rust reference project is never modified.
Every word of the feature, scratch and both projection outputs is compared.

| Corpus | Cases / words | Rust policy | Default candidate vs Rust |
| --- | --- | --- | --- |
| Synthetic, libm-free | 2,048 / 360,448 | All exact, zero signs/numeric/count differences | 1,670 exact; 192 zero signs + 3,836 numeric words; 0 feature-count flips |
| University-derived callback probes | 8,192 / 1,441,792 | All exact, zero signs/numeric/count differences | 7,008 exact; 0 zero signs + 14,484 numeric words; 0 feature-count flips |

University supplies centres, normals and edge directions for synthetic capsule
probes. These are not capsule/map contacts, native board trajectories or Xbox
captures. Default differences remain estimate/rounding-policy differences; no
policy was changed to force reference agreement.

Input SHA-256: synthetic `856eecd86f207aade7461a497915f5785c1995020c5f7dad376d12e4edd20f30`;
University `b583918d45d35be892106ad4f14c45c55650840846c48c4a80233f73829f7a6d`.
Exact Rust-policy output: synthetic `cc007450280f7348f522bd7a195e939c9e25c877a67c87f1fcbe46f393dc38f1`;
University `d36be7da58b27760ca7d0d8f30b36608ee36280f96ab7763eb4610359402dc56`.
Reports: research/capsule-*.json. Corpus and word dumps remain private.
Linux checks remain pending (no WSL installed).
