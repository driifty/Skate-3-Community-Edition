# Mission data exporter

Run from the repository root with the existing reference tools read-only:

```powershell
python -B tools/mission_data/export.py --data "OWNED/data" --reference-root "RUST_REFERENCE" --mapped-image private/menu/tu3-mapped.bin --out private/mission-data
```

The mapped image is optional; it supplies exact-hash field-name candidates.
The reference root must contain `tools/owned_game/big.py` and
`tools/asset_pipeline/vlt.py`, plus the existing arena/volume readers. The
exporter disables Python bytecode writes and does not edit the reference tree.
The game runtime remains C++; this is an offline data tool.

All game-derived outputs must be inside the repository's ignored `private/`.
The export reads all schema/collection vault pairs from the owned db.big,
resolves typed values and references, and keeps original payloads, raw field
words and array elements. Unknown structures remain raw. Exact game values
are not replaced with reference defaults or guessed mission requirements.

Mission indexes include templates/debug/online definitions. Definition count
must not be presented as a count of playable career missions. Native mission
execution, save-state admission, and cross-bank load order are not implemented
by this exporter. Shape mismatches and unresolved links are listed explicitly.

The Lua 5.1 reader preserves original chunks and decodes complete prototype,
constant, instruction and debug tables. It verifies exact byte consumption;
its listings are bytecode disassemblies, not reconstructed original source.
Separately embedded source strings are exported verbatim into ignored files.

`audit.cpp` checks the export through the independent existing C++ BIG/VLT
reader. It takes `DB.big`, a bank stem such as `data/db/challengebanks/main`,
and a private TSV output path; link it with the existing `skate3_assets`
Release library. The 2026-10-27 audit build and results are under
`private/mission-data/audit-project`, `audit-build`, and
`native-reader-validation.json`. See research/MISSIONS.md for coverage.
