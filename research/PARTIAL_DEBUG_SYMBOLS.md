# Partial debug-symbol database findings

Inspected: 27 October 2026. User-supplied files:
`G:\Skate 3 recomp\s3 partial debug symbols`. Originals were read only; their
SHA256 values were rechecked after inspection. No physics implementation was
restored, no runtime source changed, and nothing was committed/uploaded.

## What the files contain

| Item | Base database | Fuller database |
| --- | ---: | ---: |
| Named addresses | 34,891 | 59,309 |
| Microsoft-mangled names | 0 | 22,789 |
| Parsed function records, including tails | 38,804 | 38,883 |
| TIL symbol records | 0 | 35,976 |
| TIL type records | 29 | 48,795 |
| Type-library bytes | 1,936 | 9,873,355 |

The fuller copy adds 24,418 named addresses and renames 324 existing entries:
24,742 changed/new name assignments. These include class-qualified method names,
virtual tables, typed globals, structures, enums and generated attribute layouts.
This is considerably more useful than a list of function labels alone.

Both databases use the uncompressed v910 container, with valid payload CRCs.
Stored IDA metadata reports string9.3 and numeric version920; those are recorded
as observed, without inferring the annotation producer. The installed IDA9.5
library still exits2 during initialization. Offline pyidbutil/python-idb readers
were sufficient; no GUI edits or database save were required.

Container support reference:
[pyidbutil](https://github.com/nlitsme/pyidbutil/blob/master/idblib.py).
The raw type/function reader comes from
[python-idb](https://github.com/williballenthin/python-idb). Dependencies and their
notices stay private; generic inspection scripts are in tools/symbol_data/.

## Image identity and address reuse

RECOVERED: both databases store the exact MD5 and SHA256 of the supplied
sk83_tu3.xex. Its SHA256 is
`c6a17c7f5251a84cf306af23385841b7ed13ff9901f87f61b49c91c8b7a1c61e`.
The supplied XEX was mapped with the existing read-only-reference unpacker.
Both this image and private/menu/tu3-mapped.bin are 18,546,688 bytes at82000000.
They differ in34 bytes, all between offsets5E4 and7EF; every byte from offset1000
onward is identical, including code and previously parsed tables. The earlier
handoff's18,022,400-byte statement was stale; the current measured size is above.

The supplied-image SHA256 is
`f4aa113eb541bfba03dbc108cf5ab43f58c965b20fa3b82f9c40938a0ad841c4`;
the earlier mapped image remains
`740f1780533a9513fc0645a9d31dd960df7633a294b4ce759cd6d725b133ec40`.
This establishes code/data address compatibility for the compared images; it
does not establish signature validity or the provenance of every assigned name.

Each database also contains17,695,367 defined byte values in the mapped range.
Comparison finds1,589 differing bytes, confined to82F9C7D4–82F9D9A9, with matching
location counts/ranges in both databases. Names there identify imported system
function stubs; loader reconstruction is a plausible explanation, not proven
patch provenance. Other checked defined bytes match the supplied mapped image.
Keep saved IDB bytes separate from original-XEX bytes when disassembling.

## HUD and trick-display leads

RECOVERED ANNOTATIONS: the class-qualified names identify a native frontend
bridge rather than requiring us to infer every callback from APT constants.
Useful entry points in the supplied annotation set:

| Address | Annotated role | Use for investigation |
| --- | --- | --- |
| 825C23B0 | TrickDisplayCmdTranslator::Initialize | Trace registration/receiver binding for trick display |
| 825C2700 | GetCurrentTrickStance callback | Trace stance value marshaling |
| 825C27C0 | GetCurrentTrickMetrics callback | Trace metric structure and publication |
| 825C2888 | GetCurrentSequenceScore callback | Trace sequence score source |
| 825C28F8 | GetLineScore callback | Trace line score source |
| 825C2910 | GetLineTimeRemaining callback | Trace timer publication |
| 825C2B80 | TrickDisplay_GetAllTrickData callback | Trace the authored movie's trick-data contract |
| 8265B870 | HUDComponentsCmdTranslator::Initialize | Trace timer/objective/message component registration |

These are symbol-backed leads, not newly ported functions. Native wrappers have
AptValue-related signatures in the supplied names/type records, but argument
conversion, receiver registration and side effects still need code tracing.

Exact literal-name matching links567 parsed HUD script call sites to candidate
native symbols across21 distinct callback names. Candidate lists retain the
owning class/address and explicit ambiguity. No match alone proves the object's
binding. The selected function index includes432 HUD/scoring functions; topic
counts overlap where a function serves more than one system.

## Menus and mission leads

The selected index includes886 frontend/menu functions and808 mission-related
functions. Annotated areas include frontend states, the ChallengeMap command
translator, challenge/activity classes and Lua challenge/progression modules.

Useful leads: ChallengeMapCmdTranslator::Initialize at8264A8A8,
FreeSkateOptionCmdTranslator::GetTrafficSetting at825AD680, and the challenge
Lua completion-notification wrapper at82840130. The type records also retain
Challenge Map state/member names and mission runtime structures. These can guide
recovery of data providers needed by existing authored movies and parsed Lua.
They do not make currently unrouted submenus or missions functional.

CORRECTION: the old suggested crossbar action lead826004A8 is not a function
start in this image's native exception-function table. It lies inside the saved
function range825FFE08–8260052C, annotated as
FrontEndState_CaC::GetStringValue(int). Native .pdata independently has a start
at825FFE08 and the next at82600530. Do not continue treating826004A8 as a verified
TU3 crossbar dispatcher. Recover the actual dispatcher from the crossbar's live
vtable/call graph or validated native references.

## Database field spellings recovered by hash

Type-member spellings yield1,583 exact schema field matches across1,351 distinct
field hashes, with zero ambiguous spelling matches. This is a crosswalk rather
than a rewritten mission database. Each match keeps the original schema field,
its hash/offset/size and the supplied type record that contributed the spelling.
Exact hash agreement establishes a field-name association; it does not compute
C++ object layout or establish the field's native update semantics.

The most useful corrections to earlier HUD-export aliases are:

| Earlier alias | Exact matched field spelling | Corrected export key |
| --- | --- | --- |
| flags | SubstituteTrickGroup | substitute_trick_group |
| variant | FakieVariant | fakie_variant |
| completion_delay | MinTrickTime | min_trick_time |
| repetition_curve hint | DuplicateTrickPenalty | original spelling in tuning hint |
| announcement_curve hint | PointRateScalarVsBaseScore | original spelling in tuning hint |

The name/description/BaseScore/ScorableID spellings also match their owned field
hashes. The HUD exporter was corrected and regenerated; raw values are unchanged.
Its catalog format is now v2 because three JSON/CSV keys changed. Existing
reference-only role hints that lack a new spelling match remain provisional.
Mission exports retain their original schema names; consult the crosswalk to
augment them without hiding their provenance.

## Enum and annotation limitations

331 selected enum records contain3,056 members.3,051 ordinary-enum member values
match their separate TIL symbol values, with zero differences after respecting
integer-width wrap. One five-member objective-status bitfield is not supported
correctly by the reference delta decoder; its exported values explicitly come
from unique original TIL symbol records instead. The unsupported decoded values
are retained as unverified diagnostics, never used as mission status constants.

All269 ordinary EScorableID members match the first269 identifiers/values in the
retail332-entry table. The imported enum's NUM sentinel is269;63 later retail
entries are absent from that type definition. Do not size a retail table using
this stale/partial sentinel or assume all transferred types cover TU3 additions.
Likewise, frontend screen enums must be joined by validated identity rather than
blindly treating their ordinal as the index in the extracted retail registry.

There is at least one conflicting data annotation:820862A8 is labeled as a
TrickDatabase singleton pointer, while the owned bytes there demonstrably form
the sequential332-entry trick table. Keep the byte/schema-proven table identity;
do not accept that label as proof of a writable singleton object. The source of
the transferred annotations/compiler symbols has not been established.

The type reader retains members and type blobs but does not implement complete
UDT sizeof/member offsets. These are not ready-made ABI-compatible C++ headers.

## Saved output and next useful work

Start at private/symbol-research/README.md. It links resolved/demangled names,
function ranges/prototypes, selected types/enums, field-name crosswalk, callback
candidates, image/byte comparisons, original source hashes and reader provenance.
The original databases remain untouched and no proprietary payload is published.

Next useful work is focused registration/marshaling tracing in the HUD bridge,
then using the same evidence to recover actual menu routing and mission Lua
contracts. Archived physics names remain reference material only; this task did
not reverse the user's physics-cleanup request.
