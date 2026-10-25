# Board construction differential

This compares typed C++ TU3 candidate records with the **unchanged** Skate 3
Rust reference, not Xbox hardware. The input is 27 little-endian words per case,
`pack_board_settings` order. Output is 490 words: six 38-word joint records;
seven 30-word pose/quaternion/inertia records (deck inertia is a separate profile
input and zero here); two 26-word drive records. No headers or host struct casts.

```powershell
build/Release/skate3_board_tests.exe --export-corpus private/board.s3deck private/input.bin
python tools/compare_board_records_reference/stage_reference.py "../skate 3 recomp" private/board-reference
cargo build --release --offline --manifest-path private/board-reference/Cargo.toml --target-dir private/board-reference/target
private/board-reference/target/release/skate3-board-record-reference.exe private/input.bin private/expected.bin
build/Release/skate3_board_tests.exe --evaluate-corpus private/input.bin private/actual.bin rust
python tools/compare_board_records_reference/compare.py private/input.bin private/expected.bin private/actual.bin private/report.json
```

Use `native` instead of `rust` for the default arithmetic. The external Cargo
workspace has its own lockfile/target; the reference is only read. The stage
records source hashes. The harness calls the reference's existing constructors;
it does not patch them. Rust joint_records internally uses stock transform data,
so the current corpus keeps stock geometry and varies limits/mass/drive settings.
All corpus/profile/binary outputs belong in ignored private storage. See
`research/BOARD_ASSEMBLY.md` for results and limitations.
