# Mission/challenge data export

System explanation: [knowledge guide](../docs/systems/MISSION_SYSTEM.md).

Current task (2026-10-27): parse all available mission data from the owned
`G:\Skate 3 recomp\data`. Menus are set aside. No physics changes or upload.

## Output and reproduction

Complete local export: `private/mission-data/README.md`.
Start with `missions.csv` or `missions.json`; `mission-data.sqlite` provides
indexed collections, mission definitions, references, Lua logic and locators.
Per-definition JSON details are in `private/mission-data/missions/`.
All game-derived data, original extracted vaults, Lua source/bytecode and
spatial records remain ignored. Only generic tool source/research is outside
private/. Nothing was committed or pushed for this task.

```powershell
python -B tools/mission_data/export.py --data "G:\Skate 3 recomp\data" --reference-root "G:\Skate 3 recomp\skate 3 recomp" --mapped-image private/menu/tu3-mapped.bin --out private/mission-data
```

The tool imports existing BIG/VLT and simulation-arena readers from the
read-only Rust reference; their source is not modified, and Python bytecode
writes are disabled. Runtime remains C++; this is offline extraction.

## Coverage recovered from owned files

- db.big: 1,530 original archive entries; 509 BIN/VLT pairs, comprising one
  schema and 508 collection banks. All 508 collection banks parsed with zero
  parser errors: 329 schema classes, 14,319 collection records.
- 493 `challenges` definitions. This includes templates, debug, online and
  other authored records; do not call this 493 playable career missions.
- 2,533 objective/group/failure records; 1,369 progression records. Challenge
  stategraph/state/message-handler and map-listing views are exported too.
- 445 localized definition titles; 420 definition start locators matched to
  authored spatial records. Values and IDs are preserved when localization or
  location matching is unavailable; no substitute names or coordinates.
- 3,133 logic references, 2,723 unique source/bytecode payloads. Of these,
  965 unique Lua 5.1 bytecode chunks account for 1,231 bytecode references;
  full prototypes/constants/instructions/debug tables parse with exact byte
  consumption. Embedded original Lua source strings are exported separately.
  Listings are bytecode disassemblies, not a claim of recovered source.
- 2,549 mission trigger volumes plus 11 world volumes, 1,039 authored locators,
  5,001 simulation arenas inventoried. Every trigger's original item bytes,
  transform, bounds and instance IDs are retained.
- 50 EB-v3 archive indexes inspected plus one explicitly unparsed non-EB music
  overlay archive; 598 relevant script/configuration files retained.
- db.big SHA256:
  `b5c5967a2b31b28b4a03b1232061228d3d2c5a84dfc3e27e19e28f8da53ba87a`.

## Findings and limitations

RECOVERED: empty VLT arrays can occupy only their eight-byte header at the end
of a BIN, regardless of element size. The existing reader initially attempted
to copy an element-sized raw prefix before reading that header and rejected
seven valid local banks. The new offline exporter reads eight bytes for the
header, validates capacity/count/stride/alignment, then reads the actual items.
Shared runtime/reference readers were not modified during this task.

RECOVERED: mission definitions use separate global/local data and stategraph
references. `AttribSysUtils::tVaultedRefSpec` retains the class/key reference
and the original vault filename string. `Sk8::Challenge::tLocationID` values
are string pointers; those strings join to original EB0009 locator matrices.
Objective definition structures include original Lua source and text slots;
text slot names/roles are not claimed beyond their raw offsets. Matching
English strings are added alongside original IDs.

RECOVERED: Attrib::Blob {size,pointer} values contain standard Lua 5.1 chunks
(little endian, 32-bit Lua numbers in these records). Complete parsing does not
execute or establish native runtime behavior. Original hashes/function names
are retained even where names are unresolved.

Open: 192 unresolved references, retained with full source/target keys; their
cause is not assumed. All parents resolve and no cross-bank inheritance choice
was ambiguous in this dataset. Tool resolution policy is still documented and
is not a proof of native bank load order.

Open: 16 composed trigger-box/AABB consistency checks fail the reference
reader's tolerance. They are reported per item in
`private/mission-data/spatial-validation-warnings.json`; their original raw
items and authored bounds remain exported. No volume is dropped or adjusted to
force agreement. Some custom structures/field names remain raw/hashed.

`audio/music/overlays.big` is not EB v3. It is inventoried explicitly without
claiming mission data from it. DLC/external files not present in this owned
folder are not fabricated. Base-XEX/TU3 media/signature identity remains
unresolved, so these are data findings, not hardware parity claims.

## Independent native-reader validation

`tools/mission_data/audit.cpp` was compiled in
`private/mission-data/audit-build` Release with MSVC, linked against the existing
`build-vulkan-debug/viewer/assets/Release/skate3_assets.lib`. It reads the original
db.big independently of the Python extraction and exports collection parents
and every own scalar/array raw value for comparison.

| Bank | Collections | Fields compared | Differences |
| --- | ---: | ---: | ---: |
| skatercollections | 6,849 | 87,668 | 0 |
| challengebanks/main | 3,508 | 16,290 | 0 |
| progressionbanks/main | 1,325 | 3,277 | 0 |
| Total | 11,682 | 107,235 | 0 |

Raw results: `private/mission-data/native-audit-*.tsv` and
`native-reader-validation.json`. SQLite `PRAGMA integrity_check` returns `ok`.
The parser additionally bounds-checks every vault/table/array and every decoded
Lua chunk. No mission playback or progression/save execution was implemented.
