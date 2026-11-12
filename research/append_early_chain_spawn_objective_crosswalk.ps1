$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261108-194900-353'

foreach ($path in @($audit, $handoff)) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing shared audit file: $path" }
}
if (-not (Test-Path -LiteralPath (Join-Path $snapshot 'snapshot.json') -PathType Leaf)) {
    throw "Required verified pre-edit snapshot missing: $snapshot"
}

$section = @'

## 2026-11-08 - Early-career travel, actor start and first objective crosswalk

**Evidence status: RECOVERED retail-derived GlobalData/local StartLocation references and matrix counts; INFERRED host impact; actor-to-matrix assignment and live objective presentation remain UNKNOWN / NOT_RUN.** This is a practical transition map for the first University chain, keeping three separate decisions visible: accepted-travel destination, challenge-local actor start, and which objective becomes active after arrival.

| Career step | Mission | GlobalData travel world / locator | Local StartLocation locator / matched group | Matrices | First owned objective data | Host consequence / remaining evidence |
|---|---|---|---|---:|---|---|
| PCU Tour | `ftl_univ_02` | `dist_university` / `ftl_univ_02_challengelocator_01` | `ftl_univ_02_startlocator_01` / same group | 2 | Stay within distance; mode 0 | PCU Tour has the only already-tested player/leader slot convention in this chain. Its retail-derived slot 0/1 positions are separate; exact role use for other FTL missions is not implied. |
| Get Your Trick On | `photo_univ_08` | `dist_university` / `photo_univ_08_challengelocator_01` | `photo_univ_08_startlocator_01` / same group | 1 | Trick Off The Banked Ledge; mode 0 | Single authored start matrix; final camera/skater placement and objective activation timing are not runtime-verified here. |
| This Is How We Do It | `film_univ_05` | `dist_university` / `film_univ_05_challengelocator_A` | `film_univ_05_startlocator_01` / same group | 1 | Trick Off The First Ledge (mode 0), then Grind The Second Ledge (raw mode 5) | Retail reference shows the second row becoming current after the first completes. The host displays/evaluates all owned rows together; mode 5's meaning is unresolved. |
| Shingo's Turn | `ftl_univ_03` | `dist_university` / `ftl_univ_03_challengelocator_01` | `ftl_univ_03_startlocator_01` / same group | 2 | Stay within distance; mode 0 | User reports Shingo starts slightly ahead of the player. The two authored matrices support separate starts, but no captured actor-ID-to-slot mapping proves which matrix is Shingo's. |
| Movin' On Up | `film_univ_09` | `dist_startpark_progression` / `tut_univ_01_challengelocator_01` | `tut_univ_01_startlocator_01` / candidate in `tut_univ_01`, not mission group `film_univ_09` | 1 | Place a session marker (mode 1), then move dumpster, go to marker, air over dumpster (modes 0) | The signup/travel transform is approximately `(-47.614, 0.454, 4.892)`; the authored local-start candidate is approximately `(-23.304, 3.030, 7.132)`, about 24.6 m away. Current auto-signup does not load the cross-district target. The packer does not accept this cross-group StartLocation as an exact mission-local match, so the current host falls back to the signup transform. The correct native sequence may travel first and reposition actors at challenge start; do not collapse these two transforms. |

**Recovered native/host boundary:** candidate TU3 `TeleportLocalPlayerStartChallenge` uses GlobalData `WorldLocation` and `Location`; that is the travel handoff target, not proof of the final challenge actor matrix. Challenge handlers separately consume local `StartLocation`. The current viewer's auto-signup path drops the Shingo's Turn → Movin' On Up district change, while its generic challenge-start selector prefers a packed local start and otherwise falls back to the signup transform. For Movin' On Up the data therefore predicts a wrong or incomplete transition even when the poster opens: the target world is Start Park, and its challenge-local start reference is authored through the tutorial group's locator data.

**Objective parity consequence:** `ObjectivesOwned` is a catalog membership list, not the native active-objective schedule. Current `ObjectiveRuntime` evaluates all packed predicates and `MissionHost::objective_hud_model()` emits all owned rows. This is particularly visible in `film_univ_05`: retail shows the ledge trick first and exposes the grind row after completion, while the host can show both. For `film_univ_09`, the authored marker/scoring-boundary mode and three global objectives likewise do not establish the native display order. Preserve raw activation values and recover the stategraph activation/reset events before choosing the initial HUD row.

**Next implementation-grade audit actions:** (1) resolve each early-chain GlobalData `WorldLocation` + `Location` through the native location manager and record its destination transform separately from the local StartLocation; (2) trace the actual actor IDs/matrix selectors for player, leader, film AI and retry; (3) recover activation mode values including raw 5 and map each mission's start/teleport/reset events to the row shown in retail; (4) only then change the host's district transition, spawn selection or objective HUD schedule. The present crosswalk is static retail-derived export and source analysis; no code/build/runtime/capture/save test was performed. Existing exporter/buildability and candidate TU3 identity caveats remain in force.
'@

$beforeAudit = [IO.File]::ReadAllText($audit)
if ($beforeAudit.Contains('## 2026-11-08 - Early-career travel, actor start and first objective crosswalk')) {
    throw 'Crosswalk heading already exists; refusing duplicate append.'
}
[IO.File]::AppendAllText($audit, $section, [Text.UTF8Encoding]::new($false))

$checkpoint = @'
Latest checkpoint (2026-11-08, early-chain travel/spawn/objective crosswalk): recorded separate GlobalData travel targets versus local StartLocation matrices for PCU Tour, Get Your Trick On, This Is How We Do It, Shingo's Turn and Movin' On Up. Movin' On Up targets `dist_startpark_progression`; its signup locator and cross-group `tut_univ_01_startlocator_01` candidate differ by about 24.6 m, while the current auto-signup drops the district change and the host falls back to signup placement. Shingo has two authored matrices matching the user's separate leader-start observation, but actor-to-slot assignment is still unknown. The correct active objective schedule also remains missing: This Is How We Do It's raw mode-5 second row is retail-gated while the host exposes all owned rows. Details and next trace steps in `research/MISSION_SYSTEM_AUDIT.md`. Static data/source analysis only; no code/build/gameplay/capture/save test. Pre-edit verified snapshot: `private/mission-audit-backups/20261108-194900-353`.
'@
$beforeHandoff = [IO.File]::ReadAllText($handoff)
if ($beforeHandoff.StartsWith('Latest checkpoint (2026-11-08, early-chain travel/spawn/objective crosswalk)')) {
    throw 'Checkpoint already leads HANDOFF; refusing duplicate prepend.'
}
[IO.File]::WriteAllText($handoff, $checkpoint + "`r`n" + $beforeHandoff, [Text.UTF8Encoding]::new($false))

Write-Output 'Appended early-chain crosswalk and prepended one handoff checkpoint.'
