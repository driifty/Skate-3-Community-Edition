# Skater drive differential

External offline harness depending on unchanged skate-core. Luna authored the
bounded parsing/diagnostic harness; Codex reviewed its inputs and verified builds
and results. No Rust runtime dependency or reference-source edits.

```powershell
python tools/compare_skater_drives_reference/stage_reference.py "../skate 3 recomp" research/private/skater-drives-stage
cargo build --release --offline --manifest-path research/private/skater-drives-stage/Cargo.toml --target-dir research/private/skater-drives-stage/target
research/private/skater-drives-stage/target/release/skate3-skater-drives-reference.exe private/skater-drives.s3skel private/skater-rig.s3rig private/skater-parents.s3parents > private/drives-rust.txt
build/Release/skate3_skater_drive_tests.exe --stock-rust private/skater-drives.s3skel private/skater-rig.s3rig private/skater-parents.s3parents > private/drives-cpp.txt
python tools/compare_skater_drives_reference/compare.py private/drives-cpp.txt private/drives-rust.txt research/private/drives-report.json
```

Requires S3SKEL04 (current skate3_skater_profile output); older private V2/V3
fixtures remain untouched for earlier differentials. Three stages: constructor,
full update at collision weight1, partial update at weight0.25; each emits48
pre-preparation records. Four target-body records and36 mode/call records follow.
The harness checks input topology and source provenance. Stage script fingerprints
738 reference sources; verify those fingerprints after running it.

`--stock` is the default C++ VMX candidate. `--stock-estimate` substitutes only
Rust's pose rsqrt estimate (diagnostic). `--stock-rust` also selects reference
arithmetic, including split transition subtraction. Runtime defaults remain
native fused fmsubs. Preparation accepts a separate explicit backend, but Rust's
reciprocal_sqrt::estimate forwards to its exact 1/sqrt backend too. The earlier
claim that packing and preparation use different estimates was incorrect; the
stock diagnostic now consistently selects Rust's backend. The3888-word
differential above is pre-preparation; it did not compare compiled solver rows.

Keep complete dumps/reports under private/ or research/private/; detailed reports
contain derived game words. Public research summaries contain counts and hashes.
See research/SKATER_DRIVES.md for native evidence and remaining boundaries.
