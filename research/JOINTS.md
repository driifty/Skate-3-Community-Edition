# Horus joint and drive passes

These are TU3 candidate translations of the two constraint loops that follow
the contact loop in `HorusPipeline` `82AE27D0` (`src/joint_solver.cpp`). Each
solver iteration runs **contacts → joints → drives**, and all three share the
body reaction buffers. Nothing here is hardware-verified Xbox arithmetic, and
the base-XEX/TU3 signature warning in PARITY_STATUS.md applies.

The listing is ReXGlue-decoded: `research/private/tu3/evidence/82AE27D0-rex.asm`.
The permute masks come from `.rdata` `8212BCA0`:

| Offset | Mask |
| --- | --- |
| +0 | XYZ select (`ffffffff ×3, 0`) |
| +16 | `v0` = zxy |
| +32 | `v7` = yzx |
| +256 | `v1` = (a.z, a.w, b.w, b.w) |

## Record layout (384 bytes, shared by joints and drives)

| Byte | Contents |
| --- | --- |
| +0 / +16 | arm A / arm B (W: reaction pointer, opaque) |
| +32 / +48 | linear / angular accumulator (drive: W = softness factor) |
| +64 / +96 / +128 | linear projection columns |
| +80 / +112 / +144 | angular projection columns |
| W of +96 / +112 / +128 / +144 | packed limits (gathered by `vmrglw` and the `v1` permute) |
| +160 / +176 | joint: linear low / high limits; drive: linear / angular target |
| +192 / +208 / +224 | linear impulse columns |
| +240 / +256 / +272 | angular impulse columns |
| +288..+320 / +336..+368 | inverse inertia A / B (W of +288 / +336 = inverse mass) |

## Joint pass `82AE2BC8..82AE2E44`

1. Point velocities: `lin + ω×arm` through the zxy/yzx form
   `nmsub(zxy(ω), yzx(r), madd(yzx(ω), zxy(r), lin))`. Relative point and
   angular corrections are B − A.
2. Candidates are the old accumulator plus the X, then Y, then Z column
   products (fused).
3. Two-sided limit: `max(low + c, 0) + min(high + c, 0)`. Angular limits are
   (+96.w, +112.w, +160.w, +160.w) low and (+128.w, +144.w, +176.w, +176.w)
   high.
4. Stores the angular accumulator, then the linear one. Applies the world
   impulse from the change columns (zero addend first): `linA += J·mA`,
   `linB −= J·mB`. Torque is the angular impulse plus arm × J, applied through
   each body's inertia columns.

## Drive pass `82AE2E78..82AE30D8`

1. The same point velocities and responses.
2. Candidate = `response × old.w + target` (target: +160 linear, +176 angular).
3. Symmetric clamp `max(min(c, lim), 0 − lim)`. Linear limits are
   (+96.w, +112.w, +160.w, +160.w); angular limits are
   (+128.w, +144.w, +176.w, +176.w).
4. The accumulators are stored through `vsel` with the XYZ mask, so W keeps its
   old softness value. Impulse application is identical to the joint pass.

## Validation

`skate3_joint_tests` runs 24 analytic checks under both policies:

- equality joint;
- window dead zone;
- ω×arm;
- torque through inertia;
- soft drive target;
- symmetric clamp;
- W retention;
- binding and backend rejection.

The unchanged-Rust differential (`tools/compare_joint_reference`) stages
`solver/joint.rs`, `joint_data.rs` and `drive.rs` byte-identically. It runs
1,024 synthetic cases, input `17305457...`, private:

| Kernel | Rust-policy C++ | Default reference C++ |
| --- | --- | --- |
| Joint | **1,024/1,024 exact** (131,072 words, W lanes included) | 896 exact; **148 zero-sign words only** |
| Drive | **1,024/1,024 exact** (131,072 words) | 906 exact; **144 zero-sign words only** |

The zero-sign differences are the known `vnmsubfp` policy (negate after the
fused subtract, versus Rust's `fma(−a, b, c)`), as in CONTACTS.md. Reports:
`research/{joint,drive}-{rust-policy,native}-msvc.json`.

## Not done yet (board assembly)

- The joint row builder `82AE1AE8` and drive row builder `82AE3BC8`, which
  fill this layout from body states, joint parameters and frames.
- The board's joint table (which body pairs, which degrees of freedom) and the
  truck drive frames (`82C0B9C0` SetTruckDriveFrames, `82763B08` preparation).
- A seven-body board step (deck, 2 trucks, 4 wheels) running
  contact → joint → drive for the native iteration count. The live count is
  read from Simulation+176; Rust measured 50, while the setup copies 25 and
  the stock `physics/default.RWMaxIterations` is 25.
