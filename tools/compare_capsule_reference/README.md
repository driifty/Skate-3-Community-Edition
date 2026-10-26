# Capsule callback differential

Use the existing unchanged-Rust staging workflow with this capsule-only harness:

```powershell
python tools/compare_capsule_reference/stage_reference.py '../skate 3 recomp' research/private/new-capsule-stage
rustc --edition=2024 -O research/private/new-capsule-stage/main.rs -o research/private/new-capsule-stage/reference.exe
build/Release/skate3_world_query_tests.exe --export-capsule-corpus private/new-capsule-input.bin
research/private/new-capsule-stage/reference.exe private/new-capsule-input.bin private/new-capsule-rust.bin
build/Release/skate3_world_query_tests.exe --evaluate-capsule-corpus-rust-policy private/new-capsule-input.bin private/new-capsule-cpp.bin
python tools/compare_capsule_reference/compare.py private/new-capsule-cpp.bin private/new-capsule-rust.bin private/new-capsule-input.bin
```

`--evaluate-capsule-corpus` selects the default candidate. A nonexact comparison
exits 4, including signed zeros. Optional `--report NEW.json` saves results;
use `--withhold` for any geometry-derived mismatch report.

`--export-asset-capsule-corpus private/University.s3collision private/NEW.bin`
exports 8,192 callback probes with original triangle centres, normals and edges.
The shapes are synthetic, not recovered board collision volumes.

Input SK3CAP01: BE u32 count, then 213 BE words/case: GP[48], direction[4],
initial feature[144], segment scratch[16], normal threshold[1]. The unchanged
Rust initializer uses CRT threshold 34000000, which this harness requires.
Output is raw 176 BE words/case: feature[144], scratch[16], single min/max[8],
batch min/max[8]. Unwritten words are compared too. Staging, Rust output and
C++ corpus/evaluation output refuse existing destinations.
