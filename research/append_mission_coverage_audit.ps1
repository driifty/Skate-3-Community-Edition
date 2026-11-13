$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$report = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'

$entry = @'

## 2026-11-08 - Joined per-definition implementation coverage worksheet

**Evidence status: RECOVERED static crosswalk of existing retail-derived audit indexes; playability and runtime coverage remain UNKNOWN / NOT_RUN.** Added a one-row-per-definition worksheet so implementation and bug-test planning can begin from one mission ID without replacing the detailed source indexes.

**Coverage and joins:** research/MISSION_IMPLEMENTATION_COVERAGE_INDEX.csv contains 493 unique definition IDs and preserves the existing scope class, family/type, district/world, progression and activation leads, owned/failure objectives, objective API gaps, spawn locator evidence, shared-template HUD/timer/result call traces, authored reward blocks, teleporter records where present, and retail/native/capture/save status fields. Its inputs currently contain 493 mission roster rows, 493 HUD rows, 493 result rows, 493 reward rows, 3,492 spawn rows, 2,907 actor-spawn trace rows, and 16 teleporter rows. All 493 IDs join the roster, HUD, result, reward, spawn and actor indexes; the 16 teleporter IDs are sparse and only join matching records.

Crosswalk roll-up counts: 440 definition rows join a HUD/timer template row with a nonzero handler count; 355 join a result-handler template row with a nonzero handler count; 337 have one or more actor-spawn call-trace leads; 177 have an authored reward payload; 16 have a teleporter index row. These are static template/call-trace/data indicators, not counts of missions proven to render a HUD, reach a result state, spawn an actor, pay a reward, or use a teleporter at runtime. All 493 rows remain playability UNKNOWN and retail run NOT_RUN. The roster deliberately retains 63 multiplayer-out-of-implementation-scope records, 32 related free-skate locations, 50 root/support templates and one unknown-type entry alongside 347 single-player-family candidates; it is not a playable-career count.

**Semantic safeguards:** the output names HUD/result counts template_joined_* to make shared-stategraph evidence explicit. It retains signup_locator_names and authored_start_locator_names as separate fields because those transforms may differ. spawn_index_row_count counts source-index rows, not actors or spawn attempts. Actor-to-slot statuses remain the source index's UNKNOWN values. Detailed matrices, raw call traces, result APIs and reward slots remain in their linked source indexes; blank or zero here means no matching row/call in that scan, not proof that retail has no behavior. The existing per-definition run/capture/save fields are copied without upgrading status.

**Reproduction and provenance:** from repository root run python research/build_mission_implementation_coverage_index.py with the current research CSV indexes present. Builder SHA-256 7B020A5829CF8130126A45A285404FD661AD21775823C64C9101C88C1A8567DD; output CSV SHA-256 D42D4B2A0CF3F1F333D2B4E6DC876B66747CB821D7BD3FA714B272F13E5255A4. The builder was run successfully against the stated input row counts and the output has 493 unique IDs. Underlying mission export and indexes retain the previously documented sibling-reader / candidate TU3 provenance gap; this worksheet is research-only and is not a runtime input or installer producer. No code, build, gameplay, retail capture or save test was performed.
'@

$checkpoint = @'
Latest checkpoint (2026-11-08, joined mission implementation coverage): added research/MISSION_IMPLEMENTATION_COVERAGE_INDEX.csv and its reproducible builder. It joins 493 unique definitions to the static roster, HUD/timer and result handler indexes, authored rewards, spawn/actor-spawn leads, and sparse teleporter data. The worksheet separates signup and authored start locators and marks HUD/result values as template joins. All 493 remain playability UNKNOWN and retail run NOT_RUN; the roster includes multiplayer/support records and is not a playable-career list. Exact coverage counts, hashes and limitations are in research/MISSION_SYSTEM_AUDIT.md. Pre-edit verified snapshot: private/mission-audit-backups\20261108-202227-020. Static crosswalk only; no code/build/gameplay/capture/save test. Git status was denied; worktree state remains unverified. Full audit remains active.
'@

[IO.File]::AppendAllText($report, $entry, [Text.UTF8Encoding]::new($false))
$oldHandoff = [IO.File]::ReadAllText($handoff)
[IO.File]::WriteAllText($handoff, $checkpoint + [Environment]::NewLine + $oldHandoff, [Text.UTF8Encoding]::new($false))
if (-not [IO.File]::ReadAllText($handoff).Contains($oldHandoff)) { throw 'Append-only handoff preservation check failed.' }
Write-Output 'Appended joined coverage finding and prepended the shared checkpoint.'
