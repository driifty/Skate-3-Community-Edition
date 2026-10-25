# Joint row builder differential (82AE3BC8)

This compares the C++ transcription of the joint row builder `82AE3BC8` with the
unchanged Rust `build_retail_joint_jacobian`, word for word. The Rust code is a
semantic port and a differential only, not the truth. Nothing here is Xbox
evidence.

```
python tools/compare_joint_build_reference/stage_reference.py "../skate 3 recomp" NEW_STAGE
rustc --edition 2021 -O -C debug-assertions=off NEW_STAGE/main.rs -o jb-rust.exe
skate3_joint_build_tests --export-corpus in.bin
skate3_joint_build_tests --evaluate-corpus-rust-policy in.bin cpp.bin
jb-rust.exe in.bin rust.bin
python tools/compare_joint_build_reference/compare.py in.bin cpp.bin rust.bin [--report NEW.json]
```

## What is staged

`stage_reference.py` copies the following byte for byte, with hashes written to
`source-hashes.json`:
- the builder and its `arithmetic` module;
- `constraint_frames`;
- `native_arithmetic`;
- `rigid_body` (with `dynamic_update`, `point_force`, `reciprocal_sqrt`);
- `math`.

The only harness code besides I/O is `record_shims.rs`. It re-declares the plain
`RetailJoint{Parameters,Frames}Raw` and `RetailJointJacobian` word-array types,
because `joint_records.rs` and `joint_solver.rs` pull in board, drive and solver
code that the builder never calls.

## Body words mapped to Rust snapshot fields

`main.rs` maps the guest body words (byte offsets) to the Rust snapshot fields:

| Offset | Rust field |
| --- | --- |
| +0 | orientation (x, y, z, w) |
| +16 | centre of mass |
| +28 | reaction word |
| +32 | linear velocity |
| +48 | angular velocity |
| +64 / +80 / +96 | basis columns |
| +112 | packed full inertia (W: inverse mass) |
| +128 | packed split inertia (W: state) |
| +144 | force acceleration |
| +160 | torque acceleration |

The time step is context +160.

## Corpus

The SK3JBD01 corpus has 4,096 cases, split into two halves:
- **Even cases ("physical"):** every quaternion is unit, each body basis matches
  its orientation, and inertia is positive.
- **Odd cases ("raw"):** arbitrary words.

`compare.py` reports the two halves separately and groups mismatches by row
offset. It marks the W lanes that the joint pass (`82AE2BC8`) never reads.
