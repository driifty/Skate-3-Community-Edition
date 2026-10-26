# Rotation and complete body-update candidate

Target remains the supplied **TU3 candidate image**, not an authenticated console
baseline. The base-XEX/patch signature warning in PARITY_STATUS.md is unresolved.
There are still no actual Xbox numerical captures in this test suite.

## Recovered blocks

`rotation_inertia` translates `82AE6664..82AE6804` using the ReXGlue decoder's
operands, cross-checked against IDA and the same bounded image bytes:

- Quaternion prediction from native rotation **displacement**, not velocity or
  Euler angles; no extra timestep multiplication.
- Dot3-driven real component; candidate norm from Dot4.
- An injected reciprocal-square-root estimate followed by exactly two native
  Newton refinements. Initial/intermediate words are exposed in RotationTrace.
- Basis construction using the original `3FB504F3` sqrt(2) constant at
  `82139A00`, retaining multiply/FMA/add order rather than algebraically
  substituting `2*q_i*q_j`.
- Native VPERM masks at `822FB8A0/B0/C0`, VRLIMI word selection, and packed inverse
  inertia. Metadata W words survive unchanged; no matrix transpose is added to
  accommodate a renderer.

`dynamic_update_candidate` then connects the previously recovered displacement
prefix, rotation/tensor block, native frequency-minus-drag selection, angular and
linear caps, sleep tail, reaction clearing and simulation force reset. Its scope
is `82AE6598..82AE69F4`; save/restore ABI helpers are not host simulation logic.
Guest pointer words remain opaque. Their buffers are explicit arguments.

The caller supplies simulation timestep/frequency, gravity, inertia and limits.
No Easy tuning or 60Hz assumption is inserted. Position/orientation are updated
before speed capping, exactly as the recovered instruction sequence does. The
sleep calculation uses cap-selected squared speeds, not a recomputed dot of the
rounded capped velocity. CapTrace exposes those branch decisions and words.

This implements a **complete body-update candidate**, not a complete physics
simulation. Activation, contact feature generation, constraint ordering,
animation-driven bodies, skater input/state, Easy configuration and game timing
are still absent. No controllable skater is presented as retail behavior.

## Existing implementation reused, not trusted blindly

Source: `https://github.com/mchughalex/rexglue-skate3`, commit
`7eb0faf7787f5e01333c228b8e3f03c32f7295ea`,
`include/rex/ppc/intrinsics.h`. Its scalar estimate lookup-table algorithm is
adapted in `src/reference_vmx_math.cpp`. License/copyright notices are retained
in that source and `third_party/REXGLUE-LICENSE.txt`. No SDK, SIMD dependency or
GPL disassembler is linked into the core runtime.

The estimate adaptation replaces upstream negative signed left shifts with
defined unsigned exponent construction. Source identity and modifications are
explicit; this is not a new guessed estimate formula.

An important upstream discrepancy is retained as evidence, not hidden:
`tests/ppc/asm/instr_vrsqrtefp128.s` expects exact reciprocal square roots for
1, 4, 0.25 and 16. Its current table implementation instead produces
`3F7FF400`, `3EFFF400`, `3FFFF400`, `3E7FF400`. Our regression tests lock the table
outputs, **not** the inconsistent fixture expectations. Two native refinements
can make later normalized results match despite a different initial estimate;
the trace therefore exposes that initial estimate separately.

The reference dot policy uses paired products/sums, excludes W for Dot3, flushes
subnormal inputs/results, and canonicalizes nonfinite dot results. Tests include
the existing ReXGlue Dot3/Dot4 instruction fixtures. These are reference-project
fixtures, not asserted hardware measurements.

VNMSUB's candidate computes negate-after-fused-subtract. The reference builder's
fnmadd shortcut acknowledges a zero-sign difference; our callback keeps that
distinction explicit. Actual Xenon zero/NaN behavior remains a capture gate.

## Numerical boundaries and validation

`RotationOps` explicitly requires Dot3, Dot4, VNMSUB and estimate operations.
`BodyUpdateOps` separately supplies scalar FP operations/division and vector
operations. Missing backends are rejected before body/reaction mutation.

`reference_rotation_candidate` uses software FTZ around host binary32 operations
and std::fma, plus the reused table. `reference_body_candidate` uses that vector
candidate and the existing host scalar candidate. Neither claims complete
VSCR/FPSCR emulation, NaN payload parity or console-verified arithmetic. Host
round-to-nearest is assumed; no global CPU FP control settings are changed.

Tests cover raw metadata preservation, exact simple fixtures, both refinement
checkpoints, nonzero angular displacement, quaternion sign, degenerate input,
dot reduction grouping and estimate interpolation buckets. Independent geometric
oracles check matrix/tensor signs and layout with stated tolerances; they are
not word-parity oracles. Full-body synthetic tests cover caps, zero cap ratios,
drag, reaction paths, cadence, sleep state and next-frame force consumption.

`TEST_PHYSICS.cmd` runs all three physics test executables. Snapshot version 2
supports complete-body comparison including the entire output reaction buffer;
see SNAPSHOTS.md. Existing version-1 probes and collision tests remain supported.

Next gate: authentic TU3 reference/captures and native contact/constraint paths.
Passing this suite does not prove 1:1 Skate 3 behavior.
Subsequent packed contact-iteration work and its limits are recorded separately
in CONTACTS.md; it does not supply contact generation or the complete pipeline.
