# Offline Rust/C++ triangle-feature differential

This tool compiles the sibling Rust reference's triangle construction,
`decode_native_edges` and `FixUpTriangleResult` **unchanged**, then compares
the result with the C++ candidates word for word. It is offline tooling, not a
C++ runtime dependency, and it never modifies the reference tree.

Requirements: a C++ build with `skate3_feature_tests`, `rustc` (edition 2024)
and Python 3. No Cargo packages or network access are needed. Run from the
C++ root, and use NEW output paths (exports refuse to overwrite):

```powershell
python tools/compare_feature_reference/stage_reference.py "../skate 3 recomp" build/reference-feature
rustc --edition=2024 -C opt-level=2 build/reference-feature/main.rs -o build/feature-rust-reference.exe

build/Release/skate3_feature_tests.exe --export-corpus private/feature-input.bin
build/Release/skate3_feature_tests.exe --evaluate-corpus private/feature-input.bin private/feature-cpp.bin
build/Release/skate3_feature_tests.exe --evaluate-corpus-rust-policy private/feature-input.bin private/feature-cpp-rust-policy.bin
build/feature-rust-reference.exe private/feature-input.bin private/feature-rust.bin
python tools/compare_feature_reference/compare.py private/feature-cpp-rust-policy.bin private/feature-rust.bin --input private/feature-input.bin --hashes build/reference-feature/source-hashes.json
python tools/compare_feature_reference/compare.py private/feature-cpp.bin private/feature-rust.bin --input private/feature-input.bin --hashes build/reference-feature/source-hashes.json

# Original geometry: real triangles + edge bytes (keep the corpus in private/).
build/Release/skate3_feature_tests.exe --export-asset-corpus private/University.s3collision private/feature-uni-input.bin 8192
build/Release/skate3_feature_tests.exe --path-stats private/feature-uni-input.bin
# ...then evaluate/compare exactly as above with --label University-asset
```

`stage_reference.py` copies the files listed in its `FILES` table byte for
byte, verifies each copy's SHA-256, and extracts `decode_native_edges`
verbatim from `skate-game/src/skate_world.rs`. All identities are written to
`source-hashes.json`. The harness (`feature_reference.rs`) adds only:

- a plain `Vector3`/`Basis3` value type;
- module wiring;
- the copied `PrimitiveKind` variant list.

The edge-data selection mirrors `retail_collision_world`.

Corpus `SK3FTR01`: a case count (u32 little-endian), then 47 big-endian input
words per case:

- vertices[9];
- packed edge bytes / has_edges / one_sided;
- normal[3], reverse;
- bend, epsilon, is_object;
- pair count, 4 pairs[24];
- velocity[3], padding, maximum.

Outputs have 48 words: flags, cosines[3], normal[3], edges[9], lengths[3],
accepted, fixed-up normal[3], pairs[24], separation. Only XYZ lanes are
compared. Every difference, signed zero included, is reported (exit 4); an
exact match exits 0. `--report NEW.json` keeps hashes and a per-field
breakdown.

The Rust-policy evaluation is a diagnostic: it isolates translation
differences from arithmetic-policy differences. Neither policy is
hardware-verified. Current results are in `research/TRIANGLE_FEATURES.md`.
