$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'

$auditAppend = @'

## 2026-11-08 - Tutorial objective HUD to results-dialog sequence

**RECOVERED shared tutorial HUD contract:** the already-confirmed 21-record tutorial family uses the `tutorials` graph and its literal HUD recipe is `ObjectiveHUD`, `TutorialInstructionHUD`, and `OwnedItHUD` (see the existing HUD census and `challenges/tutorials/make_hud/stateenter`). The graph creates the authored `HUDComponents` group, disables pause/backpack during construction, makes objectives from the local player's authored records, binds them with `HUD2.SetupObjectiveHUDData`, sets the active group, and enables evaluation only after the challenge-running setup. The running state removes then re-adds the configured indicator, repositions the AI relative to `StartLocation`, shows `ObjectiveHUD`, resets objectives, activates only challenge-start objectives, enables evaluation and fades in. A `teleporttransitionfinished` handler repeats the objective reset/activation and HUD show after closing the loading screen.

**RECOVERED completion/result sequence:** `allobjectivecomplete` routes to `show_results`; its entry shows `OwnedItHUD` and calls `ChallengeTimer.AddCountdownTimer(3.5)`. On that timer's expiry, the handler hides `OwnedItHUD`, restores pause, and enters `play_pres_event`; presentation completion transitions into the separate `challenge_stategraph/tutorials/end_options`. That end-options entry locks progression for presentation, sets the localized mission-complete title and Continue/Retry/Unknown option slots, sets player count to zero, and opens the Continue/Retry dialog. Continue routes to challenge cleanup. Retry unlocks progression presentation, opens the restart path, plays the restart presentation, then returns through setup. Completion cleans the HUD/indicator/objective/presentation groups and calls `Challenge.CompleteChallenge` with the authored result and persistence field. `objectivefailed` only resets the indexed objective in the inspected shared graph; no `challenge_running/timerexpired` handler appears in this handler set, which does not rule out external timeout sources.

**Host parity gap:** current C++ source implements a generic objective-predicate runtime and generic success/failure/option handling, but a source scan found no `TutorialInstructionHUD`, `OwnedItHUD`, the tutorial's authored 3.5 result-display sequence, or `Progression.LockForPresentation` / `UnlockFromPresentation` counterpart in `missions/`, `viewer/` or `tools/deck_viewer/`. Therefore the catalog's tutorial objective data does not establish tutorial HUD/result parity. Exact per-tutorial HUD component parameters, presentation groups, visual layout, timer timebase, selected completion result, save timing and actual runtime visibility remain open.

**Evidence / limits:** `tools/mission_data/stategraph_flow.py` rendered the handler call inventory from private decoded candidate retail Lua listings. The stategraph index SHA-256 is `2A768D136856C2F4410463E2EA724783F41193A99253BD2763398E9E66622787`; the flow extractor SHA-256 is `C9669D7AB2FDE30BCA61C60AB28823E7C16A76042ACA48728FF1F1D0DB95EF99`; all named raw Lua chunks used for HUD creation, objective construction/activation, objective completion/failure, OwnedIt display/expiry, outro, end-options, cleanup and retry were checked against their content-addressed SHA-256 filenames (`ce459852`, `32af2fc2`, `13b8b85d`, `074a870b`, `5519f4e7`, `e4473d6f`, `826be2f0`, `b46538d1`, `34bb71eb`, `7cc42e8a`, `f79940a0`, `3adec4ac`, `4abd937c`, `fe8c2a48`, `a9249776`). Current host files inspected: `viewer/examples/mission_host.hpp` SHA-256 `2276EE8165DAB4BC5C68277DB3068387CC4F214CBC3BE62191929F76C303E241`; `missions/src/entry.cpp` SHA-256 `7A1CE7DAC288BC55469531C2CE19D5CF6E08383C3AD142FCCF9B67E75F30A136`. Static candidate retail-data/C++ comparison only; the 3.5 value's runtime units, exact retail screen rendering and visible family selection were not tested. Base-XEX/TU3 identity/signature caveat remains.
'@

$handoffAppend = @'

Latest checkpoint (2026-11-08, tutorial HUD/results sequence): shared tutorial handlers build ObjectiveHUD/TutorialInstructionHUD/OwnedItHUD, activate challenge-start objectives after setup/teleport transition, and on all-objective completion show OwnedItHUD with an authored 3.5 countdown before outro and a separate Continue/Retry/Unknown end-options dialog. Retry unlocks progression presentation and replays restart presentation; Continue cleans up; completion deletes the groups and calls Challenge.CompleteChallenge with its persistence field. C++ still has only generic objective/result handling; no tutorial HUD/lock-unlock counterpart was found. Per-tutorial params, timer units, layout, result tier and save timing remain open. Details/chunk hashes appended to `research/MISSION_SYSTEM_AUDIT.md`; pre-edit snapshot `20261108-161901-304`. Static only; no build/gameplay/commit/push.
'@

[IO.File]::AppendAllText($audit, $auditAppend, [Text.UTF8Encoding]::new($false))
[IO.File]::AppendAllText($handoff, $handoffAppend, [Text.UTF8Encoding]::new($false))
Write-Output "Appended tutorial HUD/result evidence to $audit"
Write-Output "Appended checkpoint to $handoff"
