# Packed contact iteration

The TU3 candidate's Horus function is `82AE27D0..82AE30F0` (584 instructions
according to `.pdata`). IDA and the existing ReXGlue VMX128 decoder were run
on the same bounded bytes. Private evidence remains in `research/private/tu3`.

`contact_iteration_candidate` translates the contact-loop body
`82AE2914..82AE2B88`; `82AE2B8C` advances to the next row. Inputs must be
ALREADY COMPILED 256-byte contact rows, not the producer's differently laid-out
uncompiled 256-byte record. Guest pointers remain opaque host metadata.

## Compiled layout

Each row is four big-endian guest words decoded to host u32 values:

| Rows | Contents |
| --- | --- |
| 0, 1 | Arms A/B, guest reaction pointers in W |
| 2..4 | Correction columns; state/static/dynamic friction packed in W |
| 5 | Accumulated normal, two tangent, positional-normal impulses |
| 6 | Four target impulses |
| 7, 10, 13 | Normal/tangent axes, metadata in W |
| 8, 11, 14 | A angular responses; row 8 W is inverse mass |
| 9, 12, 15 | B angular responses; row 9 W is inverse mass |

Permutation controls were checked at `8212BCA0`. Native point corrections fuse
the first angular-cross-arm product into the linear correction before the second
product is subtracted. Impulse lane 3 uses position error only and duplicates
the normal coefficient; packed column-W fields are not coefficients.

Normal bounds are `[0, FLT_MAX]`. Friction uses the PRECEDING accumulated normal,
not the newly computed one; crossing a static limit selects the dynamic bound.
Explicit comparison callbacks preserve the selected unordered policy.

Only row 5 of the contact is written. All 32 reaction words, including W lanes,
are updated. Do not sanitize those W lanes as if they were body pointer metadata.

`solve_contact_pass` executes ONE ordered pass, sharing preceding writes. It
preflights host indices and disallows alias bindings before mutation; those are
host API safety restrictions, not claimed native validation instructions. It
does not implement joints/drives or the complete Horus scheduler. Families must
eventually be interleaved per iteration, not each solved to completion separately.

## Validation

112 analytical/contract checks cover an independent exact 96-word fixture,
friction transitions, FMA cancellation, metadata isolation, ordering, binding
failures, capture parsing, and contact reactions consumed/cleared by body update.

The existing Rust `solver/contact.rs` and `contact_data.rs` were compiled
UNCHANGED as an offline comparison tool. No Rust runtime is linked into C++.
The deterministic corpus has 128 SYNTHETIC cases: 64 dyadic/cancellation cases
and 64 arbitrary-mantissa/bounded-exponent rounding cases. These are not captured
gameplay states. Each compares 64 contact and 32 reaction words.

Input SHA-256:
`e88f6a57095bfef8fcb41c3dd9164af495d7ff757cc56f498187d9f2efa23528`.

| C++ evaluator vs unchanged Rust | Exact cases | Zero-sign differences | Other differences |
| --- | ---: | ---: | ---: |
| Default reference candidate | 55/128 | 106 | 0 |
| Explicit Rust-policy diagnostic | 128/128 | 0 | 0 |

The default retains negate-after-fused-subtract; Rust uses `(-a).mul_add(b,c)`.
These can differ on exact-cancellation zero signs. A separate diagnostic changes
only that callback; the runtime default is not changed to force a match.
Signed-zero differences remain mismatches (comparison exit code 4). Neither
policy is established as hardware truth. Matches corroborate the translation,
not independent Xbox numerical correctness.

`contact-comparison-native.json` and `contact-comparison-rust-policy.json`
contain input/output hashes, reference source hashes and mismatch summaries.
Earlier exploratory reports are retained separately. Reproduction commands:
`tools/compare_contact_reference/README.md`.

## Contact snapshot v1

`.s3contact` is exactly 824 bytes:

- ASCII magic `SK3CTC01` (8 bytes).
- Four little-endian u32 values: version 1, scope 1 (one compiled iteration),
  origin (0 synthetic, 1 external/unverified), reserved 0.
- 32 raw bytes: mapped-image SHA-256, required for external inputs.
- Big-endian words: input contact[64], reaction A[16], B[16], followed by
  expected output contact[64], A[16], B[16].

Capture inputs at `82AE2914`, outputs at `82AE2B8C`, from the SAME row invocation
and two non-aliased buffers. Preserve all words and a sidecar with build/TU,
execution environment and FP control state. Body capture points are different.
An image hash does not establish provenance; external captures remain unverified.

Comparison indices 0..63 are contact, 64..79 A, 80..95 B. No epsilon, zero-sign
normalization, NaN cleanup or pointer relocation hides differences. Exact match
exits 0, mismatch 4, parse/runtime error 1.

```powershell
build/Release/skate3_contact_tests.exe --export-synthetic private/synthetic-contact.s3contact
build/Release/skate3_lab.exe --replay-contact private/synthetic-contact.s3contact
```

Export refuses existing output. The fixture is SYNTHETIC, not an Xbox capture.

## Remaining work

Contact generation/feature selection, joint/drive solving, full scheduling,
skater collision/state, Easy tuning and
independent numerical captures. The BVH/raycast is still diagnostic, not a wheel
contact substitute. The base-XEX/TU3 signature uncertainty is unchanged.
Subsequent contact row/effective-mass implementation and differential evidence
are recorded in CONTACT_BUILD.md.
