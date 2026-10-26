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

## Joint row builder `82AE3BC8` (JointJacobian::Build)

The batch builder `82AE39D0` calls this once per joint whose two bodies are not
both inactive. It passes r3 = the output row (`row index × 384` into the batch
array), r4 = the Joint and r5 = the batch object, whose +160 holds the time
step. It reads:

- **Joint:** +0 frames, +4 parameters, +16 body A and +20 body B. +28 is also
  read; see the dead store below.
- **Frames (80 bytes):** orientation A, anchor A, orientation B, anchor B, and
  the linear frame orientation B.
- **Parameters (64 bytes):**

  | Offset | Field |
  | --- | --- |
  | +0 / +16 | linear position / velocity allowances |
  | +32 / +36 | twist / swing velocity allowances |
  | +48 / +52 | swing / twist thresholds |
  | +56 | swing mode |
  | +60 | twist mode |

- **Bodies +0..+175:** the active flag is state bit 4 (+140), and inactive bodies
  get zero mass and zero inertia through `vsel`.
- **Globals:** `830BDE50` (splat `3F7FFF58`, the cone near-parallel guard) and
  `830BDE60` (splat `FLT_MAX`, the unbounded value). Both are filled by CRT
  initializers `82F83AF8` / `82F83B20` from the table at `82FA5A00`.

`src/joint_builder.cpp` includes a mechanical one-statement-per-instruction
transcription (tools/listing_transcriber, kept out of git as generated game
code). It inlines the RQD helper `82AE0DB0`. Every address, constant and
register read was resolved by the generator without guesses.

Native facts the transcription exposed:

- 82AE49D8 stores Joint+28 at row +76, but 82AE49E0 then stores the whole +64
  vector over it (r5 = 64 since 82AE3D54), so the word never survives. Row +204
  keeps the Joint pointer.
- Skipped angular modes (swing > 3, twist > 1) keep the ±`FLT_MAX` position
  bounds, but the velocity allowance still clamps the rate. With zero allowance
  the axis is rate-locked, not free.
- The cone (swing 1) and twist paths use the basis of the RQD relative
  quaternion (√2-scaled, `.rdata 82139A00`), not a matrix product of the two
  frames.

### Validation

`skate3_joint_build_tests` runs 66 checks under both policies. They are
independent of Rust: the built row is fed through the joint pass and the
physical effect is checked.

- one iteration closes a separation of d (B−A correction −d) and the predicted
  v·dt;
- an inactive body receives no correction;
- zero rate allowance opposes relative spin on every axis, and an unbounded
  allowance leaves it free;
- opaque words land where expected (arm W reaction words, +204 Joint pointer);
- the dead +76 store is confirmed;
- an incomplete backend is rejected.

The unchanged-Rust differential (tools/compare_joint_build_reference) ran 4,096
cases, input `9d806577…`. Reports: `research/joint-build-{rust-policy,native}-msvc.json`.

| Population | Words the joint pass reads | Rust carry lanes (W the pass never reads) |
| --- | --- | --- |
| Physical (2,048) | agree to rounding: max relative 3.8e-5, 4.9e-4 on twist limits where `R21−R12` is near zero; 1,212 cases equal on every read word | differ: Rust writes guessed copies, native leaves computed values |
| Raw (2,048) | up to 2.0 relative on angular axes and limits | — |

The raw-half gaps come from Rust's matrix-product shortcut, which is
algebraically equal only for unit quaternions. Rust labels it unverified. The
transcription is not changed to match Rust, and Rust is not changed either.

## Drive row builder `82AE1AE8` (DriveJacobian::Build)

Called per drive by `82AE1778` with the same r3/r4/r5 shape. The Drive record
is laid out as +0 frames (A: quaternion, translation; B at +32), +4 parameters
(linear then angular: spring or max velocity, damping, max strength, type),
+16/+20 bodies, and +28 (opaque, survives at row +76). It reads the inverse
mass with `lvlx` at body+124. Global `830BDB40` is CRT splat `00040808`
(`82F83450`, table `82FA004C`), the singular-axis byte-select mask.
Transcribed with the same tool (kept private).

`skate3_drive_build_tests`: 68 checks under both policies, each feeding the
row through the drive pass:

- a hard drive closes an offset in one pass and is capped at max velocity·dt;
- a soft drive closes s/(1+s);
- max strength clamps the impulse;
- type 0 does nothing;
- an angular drive removes 2·tan(θ/2);
- an inactive partner gets nothing.

Unchanged-Rust differential (builder plus `solver/packing.rs`, 4,096 cases,
input `1d0b0903…`, types 0..2). Under the Rust policy, **every case is equal
on every word the drive pass reads**, in both halves; only zero signs and
unread W lanes differ. The default reference policy (ReXGlue rsqrte/FTZ)
differs on some projection rows. That is an arithmetic-policy difference, not
yet characterised. Reports: `research/drive-build-{rust-policy,native}-msvc.json`.

## Seven-body board continuation (2026-10-25)

Implemented the six native joint records, two truck drive records and frame
preparation, four wheel spheres and two truck capsules with constructor-derived
inertia, and the seven-body DeckLab contact -> joint -> drive -> body-update step.
Live A/B reversal was verified at 82ADFE6C..82ADFF20. Stock constructor inputs
are read from the retail Attribulator database, not Rust constants.

See [BOARD_ASSEMBLY.md](BOARD_ASSEMBLY.md) for addresses, exact records, profile
format, verification and limitations. The hook is intentionally absent from this
free-board milestone. Iteration count remains explicit: retail/default is 25;
the later writer behind the Rust live observation of 50 remains unresolved.

New checks: 122 analytic record checks, a 1,209-check four-wheel/1200-tick smoke
run, and 128 unchanged-Rust construction cases (62,720 words), exact under both
policies. The optional older drive-builder projection mismatch remains open;
constructor agreement does not explain or fix that separate arithmetic issue.
