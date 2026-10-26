# Assembly primitive pair differential

Offline harness calling unchanged skate-core primitive_pair_contacts; no Rust
runtime dependency or reference edits. Luna authored the bounded harness;
Codex reviewed native translation, inputs and comparisons. Input100LEu32words:
two48word GP records, limit,three reserved zeros. Output132LEu32words:
count,normalXYZ,then16eight-word point pairs with W0. Sphere/sphere and
box/box alternate; no libm, explicit LCG and sequential random draws.

From the C++ repository, after building skate3_assembly_pair_tests:

```powershell
python tools/compare_assembly_pairs_reference/stage_reference.py "../skate 3 recomp" research/private/assembly-pair-stage
cargo build --release --offline --manifest-path research/private/assembly-pair-stage/Cargo.toml --target-dir research/private/assembly-pair-stage/target
build/Release/skate3_assembly_pair_tests.exe --generate private/assembly-input-v2.bin
build/Release/skate3_assembly_pair_tests.exe --corpus private/assembly-input-v2.bin private/assembly-cpp-v2.bin rust
build/Release/skate3_assembly_pair_tests.exe --corpus private/assembly-input-v2.bin private/assembly-native-v2.bin native
research/private/assembly-pair-stage/target/release/skate3-assembly-pair-reference.exe private/assembly-input-v2.bin private/assembly-rust-v2.bin
python tools/compare_assembly_pairs_reference/compare.py private/assembly-cpp-v2.bin private/assembly-rust-v2.bin research/private/assembly-policy-v2.json --input private/assembly-input-v2.bin
python tools/compare_assembly_pairs_reference/compare.py private/assembly-native-v2.bin private/assembly-rust-v2.bin research/private/assembly-native-v2.json --input private/assembly-input-v2.bin
```

Stage and Rust output must be new paths. Fingerprints738reference source files;
verify after running. Compare reports infer count and separate exact,signedzero,
numeric,count and acceptance changes. Public research summaries contain only
counts/hashes; keep binary corpora/dumps and detailed native data private.

The first MSVC corpus used the same LCG but random draws occurred as function
arguments with unspecified evaluation order. It was NOT std::rand(). Preserve
its reports; corrected sequential v2 input SHA256 is
8a536b7c1872248512ed7fedce4c2b4bc0a4c9faae8cc23916be0ea8a6947397.
Rust policy270336words exact; default268790exact,521signedzero,1025numeric,
0count/acceptance changes. See research/SKATER_SOLVE.md. No hardware parity claim.
