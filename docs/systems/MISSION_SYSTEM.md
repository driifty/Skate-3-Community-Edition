# Mission, challenge and progression system

Knowledge checkpoint: 27 October 2026. This guide explains the structure learned
from the owned database, scripts and spatial records. The extraction is complete
for its stated coverage; mission execution and save/progression updates are not
implemented. [Extraction evidence](../../research/MISSIONS.md).

## A mission is a graph of records

A challenge is not one self-contained script or one map marker. A definition
references separate global/local data, objectives, a challenge stategraph and
logic. Related map-listing and progression records govern presentation and career
relationships. Authored spatial records supply locations and trigger volumes.

The export contains 493 challenge definitions, including templates, debug and
online records. Their presence does not prove admission into playable career
content. `is_playable` deliberately remains unknown. There are 2,533
objective/group/failure records and 1,369 progression records; those are database
records, not counts of independent missions or sequential career stages.

## Database structure and resolution

| Layer | What it supplies | Why it matters |
| --- | --- | --- |
| Schema | Class/field IDs, types, layouts | Interpret field bytes using their actual type rather than a guessed offset |
| Collection bank | Named/keyed records, own values, parent references | Locate a definition and distinguish overrides from inherited data |
| Vaulted reference | Target class/key and original vault filename | Follow cross-record links without assuming names are globally unique |
| Resolved view | Parent chain plus effective fields | Inspect the data a derived definition contributes and inherits |
| Raw provenance | Vault/BIN offsets, bytes and source hashes | Recheck every interpretation against the original payload |

The owned db.big has 509 BIN/VLT pairs: one schema pair and 508 collection banks.
All banks parsed, yielding 329 schema classes and 14,319 collections. The parser
preserves own fields separately from resolved values so an inherited field is
not mistaken for an explicit override.

Reference resolution uses class/key and vault context. The tool prefers the
same bank, then documented main challenge/progression/base priorities where
necessary. No ambiguous parent choice arose in this dataset, and all parents
resolved. That observation does not prove the native bank load order.
There are 192 unresolved references with source/target keys retained. They may
have multiple explanations; none is assigned without evidence.

A parser lesson: a valid empty VLT array can consist only of an eight-byte header
at the end of a BIN. It does not require one element-sized region to follow.
The offline exporter handles the header before reading actual elements and
checks count/capacity/stride/alignment. Seven initial bank failures were resolved
this way; shared runtime/reference readers were not changed.

## Definitions, objectives and stategraphs

A definition's global/local references separate authored information rather than
embedding everything in the top-level row. The exported per-definition detail
joins the available targets, objective records, logic links and trigger records
while keeping the original references. Localization adds a readable string next
to the original text ID; unresolved text is retained without a replacement name.
445 definitions have resolved titles.

Objectives include individual objectives, groups and failure-objective records.
Their structures can include logic and text slots. Raw slot offsets are preserved
where the exact role is unknown; a slot must not be named as a success/failure
message merely because its text looks plausible.

Challenge stategraph, state and message-handler records expose the authored
state-machine data. They are exported together in stategraphs.json. Parsing a
state or handler does not establish when the native scheduler enters it, how
messages are ordered, how completion is admitted or which side effects occur.
These runtime contracts are still required for a functional mission system.

## Lua logic

The export retains 3,133 logic references covering 2,723 unique source/bytecode
payloads. There are 965 unique Lua5.1 bytecode chunks accounting for 1,231 bytecode
references. Repeated references therefore do not mean different scripts.

Some records contain original source strings. Others contain Attrib::Blob
size/pointer payloads with Lua5.1 bytecode, little-endian with 32-bit Lua numbers
in the inspected chunks. The reader decodes prototypes, constants, instructions
and debug tables, checking exact byte consumption. Bytecode listings are
disassemblies; they are not reconstructed original source.

Reading instructions establishes structure, not behavior of native functions
called by Lua. A runtime must supply compatible bindings, input/event timing,
state lifetime and error handling. The current export executes none of it.

## Locations, trigger volumes and world data

Challenge location-ID fields point to strings that can join to authored EB0009
locator matrices. 420 definitions have matched start locations. The original
string and transform remain available so a failed join does not become an
invented coordinate.

The spatial inventory contains 1,039 locators, 2,549 mission trigger volumes,
11 world volumes and 5,001 simulation arenas. Trigger exports retain instance
IDs, transforms, bounds and original bytes. Arena inventory coverage does not
imply those arenas have been loaded into the C++ collision world.

Sixteen composed trigger-box/AABB checks fail the reference reader's tolerance.
Their original volumes are retained and individually reported. Do not shrink,
move or discard them to make a consistency check pass; first establish the
original transform/bounds convention and intended runtime query behavior.

## Progression and Challenge Map

Progression records are exported separately from objective and mission state.
Their relationships are useful for reconstructing career requirements, but a
runtime still needs current save values and native evaluation/admission rules.
The parser does not award unlocks, board sales or completion.

Map-listing, category, filter and command records are also separate. The current
Challenge Map movie opens and navigates through its verified frontend path,
while dynamic listings and icons are empty because the renderer does not yet
execute the map-listing logic with database and career state. The new catalog
provides inputs for that work, not a replacement for the missing evaluator.

## Finding and checking a definition

Start with `private/mission-data/missions.csv` or missions.json. Each definition
links to a detail JSON under missions/. Follow its original local-data and
stategraph references, inspect the associated objective records, then follow
logic links to source or decoded bytecode. Cross-check location_matches and
triggers before using a spatial result.

For broader queries use mission-data.sqlite: collections, missions, refs, logic
and locators. collections.jsonl/schema.json retain raw fields and type layouts;
references.jsonl/inheritance.json explain joins; progression.json,
stategraphs.json and map-listings.json provide system-wide views. Raw vaults,
script payloads, hashes and warning files remain alongside the catalog.

## Confidence and implementation order

The independent C++ reader matched 11,682 collections and 107,235 own scalar/array
fields across the three main banks with zero differences. That is a strong check
on those bytes and fields; it is not an independent audit of every runtime role
or all 508 banks. All extracted database and unique logic payload hashes were
checked, all definition detail files exist, and SQLite integrity passed.

A future implementation should first resolve the remaining references needed by
a selected mission, establish native stategraph/Lua callback contracts, then
reproduce one mission's admission, event flow, objective outcome and progression
side effects with original data. Only broaden coverage once that path can be
compared against game evidence. This is an implementation recommendation, not
a recovered native scheduling sequence.

Fifty EB-v3 archive indexes were inspected. The non-EB music overlay was only
inventoried, and absent DLC/external content is not fabricated. The supplied
mapped-XEX/TU3 media identity caveat applies to executable-derived clues too.

## Supplied-symbol update

[Partial debug-symbol findings](../../research/PARTIAL_DEBUG_SYMBOLS.md) adds
mission/activity type records, Lua binding names and a schema field-name
crosswalk. Original mission catalogs remain unchanged. The reference reader's
objective-status bitfield decoder is incomplete; use the explicitly sourced
original TIL symbol values in the inspection output, not its diagnostic deltas.
Native scheduling, bindings and progression side effects still need tracing.

## First University runtime slice (27 October 2026)

The catalog is now consumed by a C++ original-source Lua predicate runner and
opt-in renderer inspection mode.125 authored district definitions,348 source
predicates and684 triggers are bundled privately. All sources compile, and the
first film mission's predicates pass synthetic event scenarios. Live event
publication, native scheduling/results and progression remain incomplete; this
does not make missions playable. See [University checkpoint](../../research/UNIVERSITY_MISSIONS.md)
and [build/API guide](../../missions/README.md).
