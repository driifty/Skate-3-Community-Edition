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

## Every world and the DLC packs (2026-11-03)

The deck viewer's mission bundle covers every world (research/WORLDS.md). After the base export above:

```powershell
# each DLC pack's own databases, English strings and locators -> private/mission-data/dlc/<package>/
python -B tools/mission_data/export_dlc.py --data "OWNED/game/data" --dlc "XENIA/content/0000000000000000/454108E6/00000002" --reference-root "RUST_REFERENCE" --out private/mission-data/dlc
# the DLC challenges in the base export's format (missions.json, details, logic, triggers) into the same folders
python -B tools/dlc/export_dlc_missions.py
# every world's challenges, the 11 Locations groups, the teleport exits and private/missions/worlds.tsv
python -B tools/mission_data/prepare_district.py --all-worlds
```

Run the first two with the package-venv python. `--all-worlds` packs S3MIS009: the challenges of every world stream (base
and DLC, minus the 22 Danny Way's Greatest Hits rows whose world ships in no archive), the Locations groups in retail order with the
DLC listings, the skate.Park group by the retail filter (IsSkatePark && AllowInSkateParksTab) at each park's start locator, and each
`teleports` challenge's exit (TeleportExitLocation). Without it the old single-district selection is kept.
