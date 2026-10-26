# Contact-row construction and effective mass

`ContactBatchBuild` is `82AE10C8..82AE1604` in the supplied TU3 candidate image
(335 instructions, `.pdata` bounds). Its per-contact geometry/response work is
`82AE11BC..82AE1588`, VREFP is at `82AE158C`, and compiled publication is
`82AE1590..82AE15F4`. IDA and the existing ReXGlue decoder were run on the same
bounded bytes; private evidence is under `research/private/tu3`.

The existing base-XEX/TU3 signature warning is unchanged. No hardware captures
were introduced, and this is not an Xbox parity claim.

## Layout boundary

`UncompiledContact` and compiled `ContactWords` deliberately have different C++
types, despite each containing 64 raw guest words. The compiled solver accepts
the latter; do not feed it producer-layout rows.

Uncompiled rows (each row is four 32-bit words):

| Rows | XYZ | W |
| --- | --- | --- |
| 0, 1 | Contact positions A/B | Body IDs |
| 2 | Normal axis | Restitution |
| 3, 4 | Tangent axes | Static/dynamic friction |
| 5 | Relative velocity | Contact tag |
| 6, 7 | Body centres A/B | Reaction pointer/ID words |
| 8, 9 | Packed inverse-inertia full A/B | Inverse masses |
| 10, 11 | Packed inverse-inertia split A/B | Body states |
| 12, 13 | Force accelerations A/B | Unused by typed XYZ decode |
| 14, 15 | Torque accelerations A/B | Unused by typed XYZ decode |

Inputs retain native units and supplied axes. The builder does not normalize or
transpose them for rendering. It does not follow guest pointers or reinterpret
metadata as floating-point coefficients.

## Recovered operations

- Contact arms, angular Jacobians and packed inverse-inertia multiplication.
- State bit 4 gates each body's inverse mass, inertia and acceleration response;
  state bit 8 is combined separately as packed carry metadata.
- Effective mass includes both bodies with the native reduction grouping,
  not an algebraically reordered dot-plus-masses expression.
- Point acceleration includes fused torque cross arm plus force. Prediction
  uses caller timestep and its separately rounded square, not a 60Hz constant.
- Separation/restitution/predicted projections and native comparison/select
  ordering determine target impulses.
- Compiled reaction/body/tag IDs, friction, response-W carries and cleared
  accumulated impulses are published in the solver's expected layout.

The host builder prepares privately and publishes the output/optional trace
only after reciprocal response succeeds. This is host API failure safety, not
a claim that the original in-place loop publishes atomically to other threads.

## Reciprocal response

`ContactMassResponse` is injectable and receives all three effective-mass words
exactly once. It may return captured reciprocal words, decline availability or
throw without partial output publication. Null/unavailable providers do not
invent fallback values. The trace exposes both effective mass and inverse
response, so a final-row match cannot conceal a differing reciprocal input.

The default reference candidate follows existing ReXGlue VREFP lowering in
`src/codegen/builders/vector.cpp`: vector `1/x`, with this project's explicit
software FTZ policy. This is NOT proof of Xenon estimate accuracy. Singular
inputs retain infinity/NaN propagation; no invented epsilon clamp or static-body
skip is inserted. A higher-level native producer/filter still needs recovery.

## Validation and differential results

46 analytical/contract checks cover an independently specified exact compiled
row, off-centre and off-diagonal inertia, inactive response, torque/force signs,
timestep prediction, restitution selectors, metadata, provider failure safety,
snapshot parsing, and builder -> contact iteration -> body-update integration.

The unchanged Rust builder sources and arithmetic helper are staged byte-for-byte
under ignored `build/reference-contact-build`. Their hashes are checked before
compilation. Only an XYZ data-container shim and the I/O harness are supplied;
no builder behavior is replaced. C++ runtime/builds remain independent of Rust.

Two synthetic 128-case corpora were compared. The first uses identity axes and
diagonal tensors; the expanded corpus uses four rotated orthonormal contact
frames, coupled SPD tensors, active/inactive bodies, varying cadence,
dyadic/cancellation values and arbitrary mantissas/bounded exponents.

Expanded input SHA-256:
`572c650b64e9ccf93eac72ecfc68d0e088a2abaa23d6a4091bc8979340a33f41`.

For the expanded corpus, all 128 cases / **8,960 output words** match Rust
exactly under BOTH default candidate and explicit Rust arithmetic policy.
Each case includes 64 compiled words, three effective-mass words and three
inverse-response words. This does not remove the solver iteration's separately
documented signed-zero differences, or establish independent Xbox correctness.

Reports `contact-build-mixed-native.json` and
`contact-build-mixed-rust-policy.json` retain input/output/reference-source
hashes. Initial identity-axis reports are retained separately. Reproduction:
`tools/compare_contact_reference/README.md`.

## Builder snapshot v1

`.s3build` is exactly 596 bytes:

- 8-byte ASCII `SK3CB001`.
- Four little-endian u32 words: version 1, scope 1 (single builder row), origin
  (0 synthetic, 1 external/unverified), reserved 0.
- 32 raw SHA-256 bytes identifying the mapped image; required for external input.
- Big-endian words: uncompiled input[64], timestep[1], expected compiled[64],
  expected effective mass[3], expected reciprocal response[3].

For future captures, take raw input before `82AE11BC` writes the current row;
the row base is the pre-loop current-record address, not necessarily r11 (which
already points 160 bytes into it). Effective mass is native v60 at `82AE158C`,
reciprocal XYZ is v12 at `82AE1590`, compiled output is after the store at
`82AE15F4` and before `82AE15F8` advances the record. All observations must be
from the same row/invocation and include timestep from that call. Preserve a
sidecar with image/TU, environment and FP state. Hashes alone are not provenance.

Comparison indices 0..63 are compiled output, 64..66 effective mass, 67..69
inverse response. Every word is compared exactly. External origins remain
unverified after a match. Existing body/contact snapshot formats are unchanged.

```powershell
build/Release/skate3_contact_build_tests.exe --export-synthetic private/synthetic-build.s3build
build/Release/skate3_lab.exe --replay-contact-build private/synthetic-build.s3build
```

Export refuses existing output. The included fixture is synthetic, not a console
capture. WORLD_CONTACTS.md now records native sphere/world dispatch and full
uncompiled contact generation on original collision geometry, connected in
tests to this builder, solver and body step. Board bindings, other primitive
kernels, joint/drive constraints and full skater/state/timing integration remain.
