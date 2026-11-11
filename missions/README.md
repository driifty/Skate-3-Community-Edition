# Original-source mission objective runtime

First University milestone: 27 October 2026. This is a C++ runtime for evaluating
original authored objective predicates, plus a diagnostic viewer integration.
It does not yet start/finish full native missions, write career saves or run
challenge stategraphs. Research: [UNIVERSITY_MISSIONS.md](../research/UNIVERSITY_MISSIONS.md).

## Prepare and build

From the repository root, after the owned-data mission export:

```powershell
python -B tools/mission_data/setup_lua51.py
python -B tools/mission_data/prepare_district.py
cmake -S . -B build-vulkan-debug -DSKATE3_BUILD_MISSIONS=ON
cmake --build build-vulkan-debug --config Release --target skate3_mission_lab skate3_mission_tests skate3_deck_viewer -- /m:1
ctest --test-dir build-vulkan-debug -C Release -R mission_objective_runtime --output-on-failure
python -B tools/mission_data/university_regression.py --lab build-vulkan-debug/missions/Release/skate3_mission_lab.exe
```

Use the installed CMake executable/VS generator if not on PATH. The source-only
lab can instead be configured with `cmake -S tools/mission_lab -B private/missions/build`.
The existing root viewer configuration still needs its owned renderer inputs.

The Lua dependency is the unmodified public
[Lua5.1.5 distribution](https://www.lua.org/ftp/), SHA256 checked before writing.
Its original COPYRIGHT/license stays alongside the source. Override
`SKATE3_LUA51_SOURCE` to use an existing local source directory. No dependency
source, extracted game data or original script is embedded in tracked files.

## Inspect a mission in the renderer

```powershell
powershell -File scripts/Run-Viewer.ps1 -Mode Deck -MissionInspect film_univ_05
```

The mission-enabled deck viewer loads the local mission bundle automatically when present. Open Start/Tab > Challenge Map, select a mission to see its original details, then choose Teleport to travel to its start. Original map marker projection and career prerequisite filtering remain pending.

`--mission-inspect ID --mission-bundle PATH` additionally spawns at that original locator translation plus the existing diagnostic drop height.
Nearby source-backed entries use original signup extents and the original
`actionoverlay2` HUD. D-pad Up opens the original `challenge_signup` poster;
A/Enter accepts and B/Backspace declines. The poster uses original animations,
fonts, button glyphs and objective rows with exported title/description text.
Optional reward/stat/team services remain disabled; sample reward art is hidden.

Acceptance starts the objective probe. Full native mission admission, intro,
progression and gameplay-event producers remain incomplete. The viewer supplies
position only, so missing gameplay APIs report errors. No controller button
invents successful tricks. Native world signup ribbons are not rendered yet.
Reset clears active predicate variables; mission abandon/retry flow is pending.
See [MISSION_ENTRIES.md](../research/MISSION_ENTRIES.md) for evidence and limits.

## Headless original-source checks

```powershell
build-vulkan-debug/missions/Release/skate3_mission_lab.exe private/missions/University.s3mission
build-vulkan-debug/missions/Release/skate3_mission_lab.exe private/missions/University.s3mission --audit
build-vulkan-debug/missions/Release/skate3_mission_lab.exe private/missions/University.s3mission --mission film_univ_05 --trace private/missions/regression/authored_positive.tsv
```

Trace columns are tick, x/y/z, in_sequence, sequence_completed, went_off_board,
wiping_out, used_session_marker, current trick groups, groups this frame.
Booleans are0/1 or `?` for unavailable; groups are comma-separated, `-` for a
known empty set or `?` for unavailable. These are semantic producer inputs.
Synthetic traces validate the evaluator and must never be called native captures.

## Runtime boundary

`Catalog` loads a bounded S3MIS018 bundle (also reads legacy S3MIS001–017; 018 is the 2026-11-10 merge of two
independent S3MIS017 layouts: teleports are read from version 17, the objective checkbox/fraction row type from 18) generated from the existing private
catalog. Each mission retains authored strings, start matrix, volumes, objective
source and initial Owned group references. S3MIS017 carries the separate retail
player and FTL leader spawn matrices from locator slots 0 and 1, the `FTLEndVolume`
GUID, endpoint spline/transform, sign-up cameras, and each objective's checkbox/fraction
HUD row type from the authored Int16 field plus the recovered TU3 constructor default.
Templates/debug/online/freeskate
locations remain explicit data; record count is not a playable mission count.

`ObjectiveRuntime` compiles and executes original source in isolated Lua5.1 states
per objective, preserving scalar vars between successful evaluations. Unknown
APIs, missing telemetry, unresolved GUID/name pairs, invalid coordinates and
unsupported shapes report errors. Failed evaluations do not commit scalar vars.
Nested/non-scalar vars currently report an unsupported contract. Script memory
and instruction limits are host diagnostic bounds, not recovered game timing.

The implemented API subset covers sequence status/completion, off-board, wipeout,
session marker use, current/this-frame trick groups and authored volume occupancy/
entry. Trigger GUIDs stay64-bit; strings never pass through float. A name and GUID
must both match. Volume queries use a host point test against original composed
boxes, not the native skater's collision/overlap policy. First observed occupancy
counts as entry in this host probe; native admission semantics remain unverified.

`InitVars` is an explicitly provisional nil-only compatibility helper. The host
Lua runtime uses its stock double numeric configuration and does not execute
original float-number bytecode. Numeric ABI, native helpers, evaluation scheduling,
status latching, failure/Owned/Killed-It phases, timers, rewards, cinematics,
mission restart/admission and saves still need recovery/integration.

A true predicate result is exposed as an observation. It does not itself mark
the objective/mission complete or grant progression. The packet's initial Owned
references are retained for future scheduling; the current probe evaluates each
predicate independently, without claiming native phase/order.

Current opening-career gating, supported completion actions and remaining runtime boundaries are documented in [CHALLENGE_TYPES_AND_PROGRESSION.md](../research/CHALLENGE_TYPES_AND_PROGRESSION.md). The normal viewer starts with original starting-state activations; loading a mission definition does not unlock it.

## Mission bundle format S3MIS008 (Locations tab)

`prepare_district.py` writes S3MIS008. After the v7 fields it stores the Locations tab districts in the original listing order (`progression_locations_*` map listings): per district a world name, localized title, localized helper text (the description box under the list) and its `fe_locations` destinations with locator transforms. `Catalog::map_districts` exposes them; `MissionHost::populate_map` builds the tab. Only the active district's destinations are travelable for now. skate.Park (world records, unlock-gated) and DLC districts are not packed. Re-run `python -B tools/mission_data/prepare_district.py` after any packer change and rebuild.
