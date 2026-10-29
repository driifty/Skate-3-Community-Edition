# Owned HUD/trick data exporter

Offline extraction only. Run from the C++ checkout. Original bytes, decoded art,
ActionScript and proprietary database content must stay under ignored `private/`.
No gameplay, renderer, menu or physics source is changed by this tool.

## Build and run

Requires Python 3.11+, the read-only Skate 3 Rust reference's Python tools,
a completed `tools/mission_data` export from the same owned db.big, a mapped
executable, and the existing C++ assets library. The mission export is reused
only after its original database SHA256 matches the fresh owned database.

```powershell
cmake -S tools/hud_data -B private/hud-data/native-build -G 'Visual Studio 18 2026' -A x64
cmake --build private/hud-data/native-build --config Release -- /m:1
python -B tools/hud_data/export.py --data 'G:\Skate 3 recomp\data' --reference-root 'G:\Skate 3 recomp\skate 3 recomp' --mapped-image private/menu/tu3-mapped.bin --apt-audit 'G:\Skate 3 recomp\Skate 2 rust rewrite\tools\inspect_apt.py'
python -B tools/hud_data/verify.py private/hud-data
```

Set `SKATE3_ASSETS_LIBRARY` in CMake if the existing assets library is elsewhere.
`--apt-audit` supplies optional readable opcode names. No reference tree is written.
See `private/hud-data/README.md` for output navigation and `research/HUD_DATA.md`
for evidence and limitations. The extractor scans all supplied top-level BIG
archives for HUD/trick movies, recursively follows imports and GetURL loads,
and retains every conflicting archive variant instead of claiming load priority.

## Parser details

The native helper independently parses APT/GEO/RX2/bitmap fonts with the project's
C++ reader. Python compares structural counts and text styles against it. Every
native-decoded DXT5 mip0 PNG is compared byte-for-byte with the reference decoder.
The mixed-format online chyron has nine A8R8G8B8 textures independently checked
using original native fetch metadata; its one DXT5 uses the same reference path
checked on the other atlases. All 478 mip0 outputs passed on this dataset.

`actions.py` adapts the reference action reader; its MIT attribution is preserved
in `REFERENCE_LICENSE.txt`. GetURL uses two aligned string pointers, verified
against the original root loader's URLs/level names and following instructions.
GEO lines have two vertices per primitive; filled/textured shapes have three.
Unknown action operand layouts fail explicitly. Game bytes/disassembly are never
embedded in distributable tool sources.

## Symbol-backed field corrections (27 October 2026)

Catalog v2 replaces `completion_delay`, `variant`, `flags` with
`min_trick_time`, `fakie_variant`, `substitute_trick_group`. Supplied type member
spellings hash exactly to the owned schema fields MinTrickTime, FakieVariant
and SubstituteTrickGroup. BaseScore/ScorableID/localization-field names are also
hash-checked. Raw data is unchanged. The earlier announcement/repetition role
hints now use the exact PointRateScalarVsBaseScore/DuplicateTrickPenalty names.
See research/PARTIAL_DEBUG_SYMBOLS.md and the private field-name crosswalk.
