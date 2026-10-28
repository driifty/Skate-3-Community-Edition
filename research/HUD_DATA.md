# HUD and trick-display data

System explanation: [knowledge guide](../docs/systems/HUD_SYSTEM.md).

Checkpoint: 2026-10-27. Offline export completed from owned Skate 3 archives,
database and supplied mapped executable. Runtime rendering/scoring was not changed.
Original files, scripts/disassembly, native table words and decoded art remain
under ignored `private/hud-data/`. Start at its README or `hud-data.sqlite`.

## Recovered coverage

- 36 HUD/trick root movies, 48 movies including static imports and root-loader
  GetURL dependencies; 34 static import relationships, three dynamic loads.
- 89 HUD-state records and 633 HUD/scoring database records, with full schema,
  raw values, provenance and reference links retained.
- 332 native trick enum slots; 314 scoring-trick records comprise 300 native
  enum-linked definitions and 14 templates. 299 localized labels are resolved.
  Unused enum slots/templates remain explicit. Names assembled dynamically from
  stance/rotation/context are not invented as extra catalog entries.
- 151 text fields, 9,846 placements, 486 frame labels, 719 action streams,
  794 script function definitions and 1,588 literal call sites.
- Five bitmap fonts and 478 mip0 texture PNGs; geometry, UV matrices, render
  types, glyph metrics, original RX2 fetch words and raw payloads retained.
- 133 native screen-template registry entries retained for cross-reference.
- 208 unique source files, zero differing archive variants on this dataset.

These are parsed records, not a count of supported live HUD features. Structured
movie JSON and readable action listings cover trick display, trick analyser,
score/line/combo overlays and the remaining HUD components found in the supplied
archives. The SQLite tables are movies, tricks, hud_states, callbacks, textures.

## Evidence and implementation

RECOVERED: native trick table at mapped VA `0x820862A8`, 332 records of six
big-endian words; identifier pointer in word5. Original IDs are sequential and
all 300 available identifier-matched VLT records have exactly matching enum IDs.
The screen registry starts at `0x8302F1A8`, four words per record: name pointer,
movie pointer, flags, sentinel. Root-loader GetURL operands are two aligned
string pointers, verified with original URLs, level targets and next-instruction
positions. GEO lines use two vertices per primitive, other primitives three.

Database SHA256:
`b5c5967a2b31b28b4a03b1232061228d3d2c5a84dfc3e27e19e28f8da53ba87a`.
Mapped-image SHA256:
`740f1780533a9513fc0645a9d31dd960df7633a294b4ce759cd6d725b133ec40`.
The earlier mission catalog is reused only after comparing fresh db.big identity.
The base-XEX/TU3 build/media identity/signature warning remains unresolved.
No fresh native function disassembly or IDA result is claimed by this work.

INFERRED: semantic aliases for hashed scoring fields follow existing reference
research. Original hashes, type information, values and bytes are retained; role
hints explicitly say the native CPU role has not been freshly disassembled.
Literal script call names do not establish native object/argument contracts.
Scoring point-graph X/Y arrays are decoded alongside their raw header/words.

## Validation

Standalone native helper built Release/x64 with VS18 from
`private/hud-data/native-build/hud_native_dump.vcxproj`, MSBuild `/m:1`, linking
existing `build-vulkan-debug/viewer/assets/Release/skate3_assets.lib`.
It uses existing C++ APT/GEO/RX2/font readers; 101 Python/native asset checks have
zero differences. These include timeline/control/import/export counts, geometry
shape/unit/vertex counts, original text field style values and font metadata.

All 478 texture outputs passed pixel checks. 468 native DXT5 PNGs match the
independent reference decoder byte-for-byte. In online_chyron.rx2 the existing
C++ atlas decoder rejects mixed formats as a group: nine A8R8G8B8 textures were
independently decoded from native fetch metadata (tile/endian/channel ordering)
and matched the reference; its one DXT5 used the reference path independently
matched on the other atlases. This resolved fallback is recorded explicitly.
Only mip0 is exported; original RX2 files preserve remaining data.

`python -B tools/hud_data/verify.py private/hud-data` passed all 208 source
SHA256/size checks, 478 texture records, 101 native checks, 300 XEX/VLT joins,
SQLite integrity and all indexed table counts. Exporter returned zero errors.
Reproduction and reference MIT attribution: `tools/hud_data/README.md` and
`tools/hud_data/REFERENCE_LICENSE.txt`. Reference trees were read-only.

## Remaining gaps and next work

Two static imports are absent from every supplied archive:
`data/fe/source/controls/results_lb.apt` and
`data/fe/source/controls/game_icons.apt`. Keep unresolved references visible;
do not substitute drawn assets. No unverified archive load priority was needed
because duplicate source payloads matched exactly.

HUD timeline/script execution, host callback bindings, live score sequencing,
trick announcement composition and renderer integration still need implementation
and verification. A parsed movie or native table does not establish native parity.
No commit, upload or push was made. Menu/physics edits remain untouched.

## Supplied-symbol corrections (27 October 2026)

See [PARTIAL_DEBUG_SYMBOLS.md](PARTIAL_DEBUG_SYMBOLS.md). Exact supplied-type
field-name hashes now establish MinTrickTime, FakieVariant, SubstituteTrickGroup,
BaseScore, ScorableID and the two localization-field spellings. The v2 export
uses min_trick_time/fakie_variant/substitute_trick_group; raw values are unchanged.
The earlier vague repetition/announcement curve hints have been replaced with
DuplicateTrickPenalty/PointRateScalarVsBaseScore. Other role hints remain as
qualified reference evidence. Native callback addresses and enums are available
as inspection leads, with269/332 retail enum coverage and conflicting data labels
explicitly retained rather than trusted blindly.
