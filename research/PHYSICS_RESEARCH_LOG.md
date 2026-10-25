# Physics reverse-engineering log

Last updated: 2026-10-25.

## Scope and confidence

Target is retail Xbox 360 Skate 3 TU3, Easy. The base XEX identity is still
unresolved; see `PARITY_STATUS.md`. Findings below from the local Rust engine
are **leads only**, not independently verified for this checkout's XEX. Do not
use them as a source of numeric retail constants until the base and TU match
is resolved and the relevant machine code/data are checked.

## Push path leads from the Rust research checkout

Reference: `G:\skate3rust-windows-x64\skate-3-rust-engine-experimental\skate-3-rust-engine-experimental\crates\skate-core\src\riding\push_behaviors.rs`, plus `input\riding_intentions.rs` and `input\gameplay_map_tests.rs`.

The reference describes a push as a stateful animation/physics behavior, not a
fixed acceleration added each render frame:

- `Begin82BAD6E8` captures first-push and teleport eligibility; the
  first-push strength uses held time and forward speed through authored push
  animation curves.
- `InitPush::Begin82BAD5B8` resets current/target blend values while preserving
  the prior out factor.
- `Begin82BADCD0` starts a push cycle. `Update82BADE38` separates holding the
  current foot, waiting for the next push, and the next-foot press/release.
- `ComputeTargetCoefsFromSpeedAndStrength82BAD260` derives clip blend
  coefficients from four clip lengths and begin/end velocities. The reference
  warns against simple linear velocity interpolation because clip lengths
  differ.
- `ComputeRepushDeadline::End82BADA90` updates an output blend factor; the Rust
  source says it is not a literal time deadline.
- Its input listener maps action 78/X to `LeftPush`, 80/A to `RightPush`,
  action 81/B to `Brake`; action 79/Y toggles board state. “NewPush” and
  continuous “Pushing” are distinct intents.

This describes the *shape* of work to recover. It does not establish a push
force or velocity increment, because those depend on the original graph,
clip attributes, curve data, simulation cadence and downstream physics
consumer. Confirm the function boundaries, graph fields, curve inputs and
consumer in IDA using a matching retail XEX/TU before porting.

## Immediate prototype containment

`viewer/examples/physics_debug_demo.cpp` previously added `11 * dt` forward
velocity on every grounded frame while A or X stayed held. With weak damping,
that produced runaway speed. The temporary replacement is one press-edge
impulse (`1.4` units), a `0.38` second interval, and a `12` units/s grounded
speed cap. These are explicitly **PROVISIONAL stability guards**, not recovered
Skate 3 tuning. The Release demo builds and starts against the University map
and stock CAS fallback; a controller playtest is still needed to judge the
temporary feel.

## Next IDA targets

After resolving image identity, trace the above push-state functions and data
first, then follow their output into the physics input/body update. Record
bounded function extents from `.pdata`, the relevant object offsets, exact
instruction bytes, VMX128 decode cross-check, and upstream curve/clip data
provenance. Continue from `PARITY_STATUS.md` and `SNAPSHOTS.md`; the existing
DynamicUpdate prefix/sleep-tail kernels are isolated pieces only.

