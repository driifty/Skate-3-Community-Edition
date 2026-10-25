# Offline contact producer / retention differential

Uses seven unchanged Rust files and a small harness (no game runtime). The
stage script refuses an existing stage and records source SHA-256 hashes.
Neither source files nor game assets in the reference project are modified.

From the C++ project, with Python, rustc and the Release tests available:

```powershell
python tools/compare_world_contacts_reference/stage_reference.py '../skate 3 recomp' research/private/new-contacts-stage
rustc --edition=2024 -O research/private/new-contacts-stage/main.rs -o research/private/new-contacts-stage/reference.exe
build/Release/skate3_world_contacts_tests.exe --export-corpus private/new-contacts-input.bin
research/private/new-contacts-stage/reference.exe private/new-contacts-input.bin private/new-contacts-rust.bin
build/Release/skate3_world_contacts_tests.exe --evaluate-corpus-rust-policy private/new-contacts-input.bin private/new-contacts-cpp.bin
python tools/compare_world_contacts_reference/compare.py private/new-contacts-cpp.bin private/new-contacts-rust.bin private/new-contacts-input.bin --report research/new-contacts-report.json
```

Use `--evaluate-corpus` for the default candidate. A nonexact comparison exits
4, including zero-sign differences. Use `--withhold` on geometry-derived
reports. All cases are synthetic/external-unverified, not Xbox captures.

`--university private/University.s3collision private/new-university-input.bin`
runs 65,536 synthetic sphere placements through native dispatch, retention,
builder, solver and body update; exports the first 1,024 accepted producer /
buffer cases. Fixture settings are explicit and do not represent Easy tuning.
The two differentials test producer/retention against identical query results,
not the broadphase or entire world-query dispatch against Rust.

Input: magic SK3WCR01, BE u32 case count; each case has 3,314 BE words:
8 buffer scalars/flags, 50x64 records, A/B/normal vectors, two bodies (44 words
and separate ID each), material static/dynamic/restitution words and tag.
Output: raw BE words, 6,539 per case: 11 decisions/state/count fields, generated
record[64], complete buffer[50x64], flushed records padded to 51x64. All words
are compared, including the unchanged discarded tail and ordered publication.

See research/WORLD_CONTACTS.md for hashes, counts, addresses and limitations.
