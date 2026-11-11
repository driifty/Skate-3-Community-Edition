$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$report = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'
$reportAppend = @'

## 2026-11-07 restart: Death Race setup-phase timer dispatch

**RECOVERED setup/launch distinction, candidate TU3 Lua:** hash-verified `race_shared/setup_heat/timerexpired` (`f63e618ce3a0f1c937762f5a290d95b3db3e549f66a5e4e7168bf2f3d96b5744.luac`) is not the active heat timeout handler. Its first dispatch compares `TimerID` with `FadeoutTimerID`; that branch clears the fadeout ID, logs the start-teleport step, iterates competitors and calls the AI reposition/pin path using `CurrentHeatData.StartLocation`, then returns (PCs 0–32). A separate `TeleportDoneTimerID` branch resets replay/race setup state, handles active competitor and single-player/NIS choices, and either enters the applicable NIS path or falls through to `Challenge.ResetRaceStats` followed by `ChangeState("countdown")` (PCs 33–203). This recovers a setup choreography boundary before the active countdown, distinct from `run_heat/timerexpired`'s timeout/standings/failure routing.

**INFERRED implementation implication:** an accurate race launch needs distinct fadeout/teleport-complete/NIS/countdown stages; mapping all timer expiries to a generic mission failure or starting the active heat immediately would skip retained setup behavior. Exact timer durations, branch reachability for the selectable single-player Death Races, player/AI ownership, and observed NIS/HUD timing remain unresolved. The current evidence does not establish pause-clock semantics or runtime parity.

**Evidence:** regenerated `stategraphs.json` SHA-256 `2a768d136856c2f4410463e2ea724783f41193a99253bd2763398e9e66622787`, entry `challenges/race_shared/setup_heat/timerexpired`; the `.luac` SHA-256 matches its content-addressed filename. The `run_heat/timerexpired` chunk also hash-matches and is separately documented above. Candidate bytecode is static evidence only; base-XEX/TU3 identity, native call effects, APT movie/layout, exact timer values and runtime behavior remain open. No build, game launch, gameplay, screenshot or save test was performed.

**Next:** finish the single-player race timeout/wrong-way/retry matrix only to the level needed to implement the lifecycle, then return to the broader per-family HUD/objective/result audit. Keep the audit append-only and preserve the pre-edit snapshot.
'@
$handoffAppend = @'

Latest checkpoint (2026-11-07, Death Race setup timer choreography): hash-verified `race_shared/setup_heat/timerexpired` separates FadeoutTimerID AI reposition/pin at the authored StartLocation from TeleportDoneTimerID replay/race reset, NIS selection and countdown transition. This is a pre-heat setup path, distinct from active `run_heat/timerexpired` timeout/failure/standings. Exact timer values, single-player branch selection, NIS/HUD timing and runtime effects remain open. Evidence appended to `research/MISSION_SYSTEM_AUDIT.md`; static candidate Lua only; no build/gameplay/screenshot/save test or commit/push. Pre-edit verified snapshot: `private/mission-audit-backups/20261107-230520-552`. Continue race lifecycle at practical depth, then return to family HUD/objective/results coverage. Preserve all prior audit text.
'@
[IO.File]::AppendAllText($report, $reportAppend, [Text.UTF8Encoding]::new($false))
[IO.File]::AppendAllText($handoff, $handoffAppend, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended audit checkpoint to report and shared handoff.'
