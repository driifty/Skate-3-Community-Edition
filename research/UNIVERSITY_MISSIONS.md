# University mission implementation checkpoint

27 October 2026. First implementation slice uses the owned mission export and
preserves the user's physics cleanup. No archived physics source was restored.
Current build adds opt-in mission integration to the existing deck viewer; no
forces, contacts, animation or movement algorithms were changed.

## Available district data

Selection uses exact authored world_stream DIST_University, not the identifier's
substring.125 definitions match. Four additional records with university-looking
names actually reference other districts and are excluded. These125 include
online/debug/freeskate-location records; they are not125 confirmed playable
career missions.

All125 have one district-matched start locator. The private S3MIS001 bundle has
348 original-source objective predicates and684 authored trigger volumes. Each
predicate's bytes match its separate original source payload in the previous
export.681 composed, unrounded box shapes pass the prior authored-AABB consistency
check and support the host point query. Three are retained but disabled with
per-volume warnings in private/missions/University.json; no bounds are adjusted.

The main families include films, photos, follow-the-leader, races, own-the-spot,
own-the-lot activities, competitions, S.K.A.T.E., Hall of Meat and online variants.
The bundle hash is
`e17be5f728c2d36cbd71fc34dcfa9da5a4963dfde9a5e315c3d72bd4df9be641`.
Original strings/source/coordinates remain private; generic packer/runtime code
is under tools/mission_data/ and missions/.

## What now runs

The C++ Catalog loader reads the district bundle with identity/count/length,
finite-value and bounds checks. ObjectiveRuntime uses unmodified public Lua5.1.5
to compile and evaluate the original source rather than reimplementing each
mission's conditions by hand. All348 source predicates compile successfully.
Each predicate has isolated persistent scalar vars; errors/missing telemetry
roll back that frame's vars. Runtime errors remain explicit, with no empty
success stubs. A true result is reported without native status/progression effects.

Implemented host API inputs are current sequence status/completion, off-board,
wipeout, session-marker use, current and this-frame trick-group membership,
and original-volume occupancy/entry. API spellings come from the original source;
native marshaling/producer contracts are still being recovered. Missing values
are optional, not silently false. Some corresponding symbol leads exist in the
supplied database, including the trick-group wrappers and session-marker wrapper.

The point query solves the composed box basis instead of assuming its axes are
perfectly orthogonal. It retains the original center, axes and extents, preserves
64-bit instance IDs and requires a matching district/name. This is HOST geometry,
not verified native skater overlap/admission. The initial-occupancy entry convention
is also HOST. No rounding tolerance or substitute bounding boxes are invented.

## First mission: This Is How We Do It

film_univ_05 has two original objective scripts and six matched boxes. The scripts
encode a first-ledge trick/volume/sequence-completion requirement and a second-ledge
grind/volume-entry requirement. They run unchanged from the private data bundle.
The original script variables, resets and operation order are preserved by Lua.

Seven synthetic scenarios/12 checks exercise the positive path, absent sequence,
wipeout reset, off-board reset, session-marker reset, a grind event without a new
entry, re-entry and unavailable telemetry. This tests the authored predicates with
explicit synthetic semantic events, not gameplay traces. No new mission success
condition was authored. The check does not establish native stategraph scheduling,
objective latching, mission completion or reward/save behavior.

## Renderer integration

The optional SKATE3_BUILD_MISSIONS target links into the deck viewer.
`--mission-inspect film_univ_05` loads the selected mission, sets its original
locator translation as the diagnostic spawn point, displays the original signup
HUD/poster and reports predicate/API status in the window title/log. See
[MISSION_ENTRIES.md](MISSION_ENTRIES.md) for the newer entry milestone.
The viewer's existing one-meter drop is retained; original locator rotation and
mission intro/spawn choreography are not implemented. This is an inspection mode,
not full mission admission. Reset clears the objective probe.

Only position is published by the current viewer. Real sequence, trick-group,
wipeout and session-marker events are absent, so predicates report missing
telemetry. Nothing maps controller buttons directly into successful tricks and
nothing writes completion/progression. Pausing suppresses fixed-tick evaluation.
Ordinary viewer startup remains unchanged when mission inspection is not requested.

## Verification performed

- Standalone MSVC Release/x64 build: private/missions/build (VS18), successful.
- Root build-vulkan-debug Release/x64 ALL_BUILD via MSBuild `/m:1`, successful;
  new mission library also compiles with /W4 /WX /permissive-.
- Full root CTest47/47 passed, including mission_objective_runtime and the existing
  optional tests registered in this configuration. After final missing/invalid-
  telemetry guard changes, the mission test and original-source regressions passed
  again. No physics test was silently dropped to accommodate this implementation.
- Synthetic runtime tests cover persistent/reset vars, error rollback, unknown
  APIs, instruction budget, oriented geometry, exact64-bit GUIDs, entry edges,
  missing volumes, boolean result contract and nonfinite position rejection.
- District audit:125 definitions,348 source compiles,zero compile errors.
 196 predicates encounter unported APIs/unresolved references on the deliberately
  empty test frame. This count is a diagnostic snapshot, not a support percentage.
 Full errors are in private/missions/source-audit-errors.log.
- Seven first-mission original-source scenarios/12 assertions pass; truncated
  binary bundle is rejected. Inputs/results and source-detail hash are preserved
  in private/missions/regression/.
- Viewer smoke used board-v4.s3deck + University.skate, --mission-inspect,
  four frames and Vulkan validation; clean shutdown, validation_messages0.
 Screenshot is private/missions/mission-inspect.png. This verifies loading/spawn/
 rendering integration only; no live mission was completed during the smoke.

Commands and the producer API are documented in [missions/README.md](../missions/README.md).

## Evidence limits and immediate continuation

RECOVERED: district/locator relationships, objective source bytes and operation
order, original trigger geometry and GUIDs. Source predicate field E13D9C326E4D98D5
is retained by ID; its full native admission/evaluation path is not freshly traced.
Text slot12 is a display hint, not a newly verified native field-role claim.

PROVISIONAL HOST: InitVars initializes a missing scalar only; original native/helper
semantics are unverified. Stock Lua5.1.5 uses double numbers, while parsed original
bytecode uses a different numeric representation. No original bytecode is loaded,
and numeric execution is not claimed Xbox-equivalent. Bounds on script resources
are diagnostic limits, not game constants. Imported symbol/type provenance caveats
in PARTIAL_DEBUG_SYMBOLS.md remain in force.

Next is a real gameplay producer for Frame's sequence/trick-group events, verified
against the supplied native bindings and original scoring data. Then recover
objective enable/order/latching and Owned/Killed-It/failure state transitions,
restart flow and mission result/progression. Add more APIs guided by the196-gap
log, with particular care for grind, points, race/AI and photo/film state.
Challenge Map listings/admission are not connected by this slice. Rendering a
mission box or compiling its source is not evidence that the mission is playable.
No source commits, pushes, game-data uploads or reference/RPCS3 edits were made.
