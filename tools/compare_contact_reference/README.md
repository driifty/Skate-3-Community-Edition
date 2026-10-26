# Offline Rust/C++ contact differential

This optional checker compiles the sibling Rust contact solver unchanged. It is
not a C++ runtime dependency. Keep the sibling name `skate 3 recomp` or adjust the
explicit source path in main.rs. Do not modify the reference to force a match.

Requirements: C++ Release build, Rust/MSVC toolchain and Python 3. No Cargo
packages or network access are needed. From the C++ root, use NEW output paths:

```powershell
rustc --edition=2024 -C opt-level=2 tools/compare_contact_reference/main.rs -o build/contact-rust-reference.exe
build/Release/skate3_contact_tests.exe --export-corpus private/contact-input.bin
build/Release/skate3_contact_tests.exe --evaluate-corpus private/contact-input.bin private/contact-cpp.bin
build/Release/skate3_contact_tests.exe --evaluate-corpus-rust-policy private/contact-input.bin private/contact-cpp-rust-policy.bin
build/contact-rust-reference.exe private/contact-input.bin private/contact-rust.bin
python tools/compare_contact_reference/compare.py private/contact-cpp.bin private/contact-rust.bin --input private/contact-input.bin
python tools/compare_contact_reference/compare.py private/contact-cpp-rust-policy.bin private/contact-rust.bin --input private/contact-input.bin
```

Exports refuse existing output. Keep binary data in ignored `private/`.
`--report NEW_JSON` saves hashes/results; repeat `--reference-source PATH` for
the reference `crates/skate-core/src/physics/solver/contact.rs` and
`contact_data.rs` to record their identities. Also retain compiler versions and
source commits when comparing results between machines.

Corpus format: `SK3CTR01`, count u32 little-endian, then 96 big-endian words per
case (contact[64], A[16], B[16]). Maximum 4096 cases. Input/output share the same
format. This synthetic corpus has no external-capture provenance claim and is
not the separately hashed `.s3contact` format.

The explicit Rust-policy diagnostic changes only the VNMSUB callback to
`(-a).mul_add(b,c)` for this finite corpus. The runtime default remains unchanged.
Neither policy is hardware-verified. Every difference, including signed zero,
is reported and causes exit 4. The diagnostic matched all 128 cases/12,288 words;
the default candidate differed only in 106 zero signs. See research/CONTACTS.md.

## Contact builder

The builder checker stages byte-identical reference files in ignored `build/`
to preserve normal Rust child-module lookup. It checks the copies' hashes and
does not alter the original source files. Run from the C++ root with new paths:

```powershell
./tools/compare_contact_reference/Build-BuilderReference.ps1
build/Release/skate3_contact_build_tests.exe --export-corpus private/build-input.bin
build/Release/skate3_contact_build_tests.exe --evaluate-corpus private/build-input.bin private/build-cpp.bin
build/Release/skate3_contact_build_tests.exe --evaluate-corpus-rust-policy private/build-input.bin private/build-cpp-rust-policy.bin
build/contact-build-rust-reference.exe private/build-input.bin private/build-rust.bin
python tools/compare_contact_reference/compare.py private/build-cpp.bin private/build-rust.bin --kind build --input private/build-input.bin
python tools/compare_contact_reference/compare.py private/build-cpp-rust-policy.bin private/build-rust.bin --kind build --input private/build-input.bin
```

Corpus magic is `SK3CBR01`, followed by case count u32 little-endian. Each input
contains 65 big-endian words (raw contact[64], timestep); each output contains
70 words (compiled[64], effective[3], reciprocal[3]). This synthetic differential
container is separate from the externally hashed `.s3build` capture format.
For source provenance, record `contact_build.rs`, its geometry/input/publication
modules and `native_arithmetic.rs`; the staging script also writes their hashes.
The expanded 128-case corpus matches all 8,960 words under both tested policies.
See research/CONTACT_BUILD.md for exact scope and remaining limitations.
