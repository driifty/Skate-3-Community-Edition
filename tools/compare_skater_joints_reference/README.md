# Skater joint reference differential

Uses unchanged Rust SkeletonJoints::new as a read-only external dependency.
The staging script records source hashes; offline build changes no reference
source or workspace lockfile. Inputs and dumps remain private.

```powershell
python tools/compare_skater_joints_reference/stage_reference.py "../skate 3 recomp" research/private/skater-joints-stage
cargo build --release --offline --manifest-path research/private/skater-joints-stage/Cargo.toml --target-dir research/private/skater-joints-stage/target
research/private/skater-joints-stage/target/release/skate3-skater-joints-reference.exe private/skater-joints.s3skel private/skater-rig.s3rig private/skater-parents.s3parents > private/joints-rust.txt
build/Release/skate3_skater_joint_tests.exe --stock-rust private/skater-joints.s3skel private/skater-rig.s3rig private/skater-parents.s3parents > private/joints-cpp.txt
python tools/compare_skater_joints_reference/compare.py private/joints-cpp.txt private/joints-rust.txt private/joints-report.json
```

`--stock` selects default VMX arithmetic. `--stock-estimate` substitutes only
the Rust rsqrt estimate as a diagnostic. Neither changes runtime policy.
The comparator reports word-exact, zero-sign and numeric differences.

Generate S3SKEL03 with the current skate3_skater_profile (DB.big, bone table,
NEW_OUT). Export parents with tools/skater_rig_export's optional fourth argument:
ASSET_ROOT NEW_RIG NEW_PARENTS. Verify the new rig against the prior fixture.
See research/SKATER_JOINTS.md for addresses and initial-pose limitations.
