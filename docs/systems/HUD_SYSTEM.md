# HUD and trick-display system

Knowledge checkpoint: 27 October 2026. Scope: what was learned from owned frontend
archives, the attribute database and the mapped executable. The offline parser
is complete for the available assets; live scoring integration is still pending.

Runtime checkpoint (28 October 2026): assets/trick_display.cpp now runs the
original trickdisplay2 movie, with typed native bindings and change/event
publication. Authored UI tests check visible trick/sequence/line text and original
geometry. PauseMenuHost loads it behind frontend overlays. It remains hidden
without an authoritative scoring provider: collector awards, repetition,
sequence/line lifecycle, timers and composed names are not yet connected to the
C++ gameplay tick. Fixture test scores are not live gameplay values.

Futura Shadow needs two original atlases: black shadow then sharp futuraheavy,
with a native +1 text-X offset. fe_fonts supplies runtime aliases and scale;
bitmap Family and Size alone are insufficient. The PCU signup prompt also uses
center autoSize, whose resized width controls D-pad placement. See
[frontend findings](../../research/FRONTEND_TEXT_AND_NPC_PARITY.md).
[Evidence and validation](../../research/HUD_DATA.md).

## The HUD is authored content plus live game state

The HUD is not one flattened image. Its APT movies define reusable characters,
placements, animation frames, text fields and ActionScript. Imported controls
provide shared components. Native game services and script objects supply the
changing state that selects timelines, fills text and moves or hides components.

The export follows 36 HUD/trick root movies through imports and loader references,
yielding 48 available movies. It preserves 151 text fields, 9,846 placements,
486 frame labels, 719 action streams and 794 function definitions. These records
explain what the movie can display and how its authored script is structured;
they do not prove which live gameplay branch is taken.

## Asset responsibilities

| Source | Knowledge retained | Runtime implication |
| --- | --- | --- |
| APT | Characters, timelines, placements, text styles, imports/exports, actions | Preserve per-instance playheads, hierarchy and script-visible instance state |
| CONST | Action constants used by the movie | Resolve constants in the correct movie/function context |
| GEO | Shapes, line/triangle primitives, colors, UV matrices and texture IDs | Render original geometry with original transforms and texture bindings |
| RX2 | Texture payloads, fetch words, dimensions, tiling/endian metadata | Decode the actual layout before sampling the art |
| bmpFont | Family/size/weight, glyph and character metrics | Lay out original bitmap glyphs using the matching font family |
| Language files | Label IDs and matching English strings | Preserve original IDs and format/context tokens alongside resolved text |

GEO line primitives have two vertices; filled/textured primitives have three.
An importer treating all primitives as triangles would consume the wrong bytes.
A texture ID needs its original movie/resource context; it is not permission to
pick an arbitrary similarly named image.

The root loader contains three recovered GetURL loads, targeting separate levels:
a 3D HUD movie, autosave control and FMV popup. The exporter follows these links.
This establishes the loader dependencies; it does not reproduce level composition
or game-controlled visibility by itself.

## Trick identity, scoring and displayed text are separate

The native table at mapped VA `0x820862A8` has 332 six-word records. It gives enum
IDs, conversion/class/type words and identifier pointers. We retain all original
words without assigning unverified meanings to every word. The 314 VLT
`scoring_trick` records contain 300 definitions matched by identifier and enum ID,
plus 14 templates. All 300 ID comparisons agree. Unmatched native slots remain
in the export; a slot is not evidence of a playable trick.

A trick definition can contribute a label ID, description ID, base point value,
type, minimum trick time, fakie-variant and substitution-group data. These
field spellings now match supplied IDA type members by exact owned VLT hash;
remaining semantic hints retain their original evidence labels. There are 299 resolved localized labels, not 332 independently verified
final display strings.

Displayed names can depend on stance, rotation and gameplay context. A label
lookup alone does not establish how the game composes a final announcement.
Likewise, base points alone do not establish final score. Scoring records also
contain tuning and point graphs; reference role hints cover line/combo capacity,
drain and multiplier thresholds; type-field hash checks name the two previously
loosely described curves DuplicateTrickPenalty and PointRateScalarVsBaseScore. Native update
order, event admission and the exact use of these fields still need tracing.

The exported point graphs preserve their header words and float X/Y arrays.
No interpolation rule or out-of-range policy has been invented from that layout.

## HUD state and callback boundary

There are 89 `fe_hudstate` records and 633 selected HUD/scoring records overall.
These provide authored state/configuration data; the native controller deciding
when to apply it has not been fully recovered. Keep state records separate from
the movie's current animation frame and from gameplay scoring state.

The action catalog records 1,588 literal call sites with movie/instruction
provenance. A script naming a method proves the movie expects that method. It
does not prove the receiver's native class, argument conversion, return value,
call timing or side effects. Implementing a callback that always returns an
empty value can let a movie load while leaving the actual HUD broken.

## Art decoding findings

All 478 exported mip0 textures are available as PNGs with raw RX2 retained.
468 native-decoded DXT5 outputs matched the reference decoder pixel-for-pixel.
One mixed-format online chyron atlas required a separate path: nine A8R8G8B8
textures matched an independent fetch-based tile/endian/channel decoder; its
one DXT5 texture used the reference path already checked against the other
atlases. The native mixed-format rejection is explicitly marked resolved.

This verifies exported pixels within those checks. It does not establish live
sampler state, blending, clipping, animation timing or screen placement parity.
Two referenced controls, `results_lb.apt` and `game_icons.apt`, are absent from
all supplied archives and remain unresolved.

## Working with the export

Start at `private/hud-data/README.md`. Use `movies.json` for each movie's metadata,
action JSON and readable listing links. `placements.json`, `text-fields.json`
and `frame-labels.json` allow cross-movie inspection. `texture-index.json` links
original RX2 records to decoded images and RGBA hashes. `fonts/` and `geometry/`
preserve the corresponding structures.

For gameplay definitions, use `tricks.csv` for browsing and `tricks.json` for
raw fields and native metadata. `hud-states.json`, `scoring-tuning.json` and
`trick-categories.json` retain the related configuration. `display-strings.json`
provides relevant localization; `native-trick-table.json` keeps every enum slot.
The SQLite tables index movies, tricks, hud_states, callbacks and textures.

## What implementation still requires

1. Load original movies with their complete dependency/font/texture contexts.
2. Execute the authored lifecycle and relevant actions, preserving instance
   transforms, visibility, text updates and timeline state.
3. Recover the native HUD callback contracts and the gameplay event-to-display
   path, including trick completion, score updates and announcement composition.
4. Supply real state and score values, then compare captures and event traces
   with game evidence. Keep any provisional host behavior identified.

No runtime HUD/scoring source was changed by this extraction. The 101 independent
native asset checks, source hash audit and SQLite checks passed; their precise
scope and reproduction are in the evidence report and `tools/hud_data/README.md`.

## Supplied-symbol update

[Partial debug-symbol findings](../../research/PARTIAL_DEBUG_SYMBOLS.md) adds
native HUD/trick callback addresses, type/member spellings and enum evidence.
The catalog is v2 after correcting three overly broad field aliases. The imported
ScorableID enum matches269 retail entries but lacks63 later table entries; its
NUM value must not replace the actual retail table length. Callback name matches
remain leads pending registration/marshaling tracing.
