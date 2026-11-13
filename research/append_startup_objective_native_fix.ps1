$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$snapshotDir = Join-Path $repo 'private\mission-audit-backups\20261110-210003-101'
$paths = @{
    'research\MISSION_SYSTEM_AUDIT.md' = 'MISSION_SYSTEM_AUDIT.md'
    'HANDOFF.md' = 'HANDOFF.md'
    'PROJECT_MEMORY.md' = 'PROJECT_MEMORY.md'
}
foreach ($relative in $paths.Keys) {
    $current = [IO.File]::ReadAllBytes((Join-Path $repo $relative))
    $snapshot = [IO.File]::ReadAllBytes((Join-Path $snapshotDir $paths[$relative]))
    if (-not [Linq.Enumerable]::SequenceEqual([byte[]]$current, [byte[]]$snapshot)) {
        throw "Refusing to edit ${relative}: it changed after the verified snapshot."
    }
}

$auditPath = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$auditAddendum = @'

## 2026-11-10 startup-chain implementation: Get Your Trick On sequence event

**RECOVERED source and producer:** the retail-authored sole objective predicate for `photo_univ_08` (Get Your Trick On) calls `ObjectivePoints.IsSequenceNewlyCompletePoints()`. Before this change, `ObjectiveRuntime` did not register that method, so a reached call returned a Lua missing-function error and `MissionHost::check_completion` could not latch the objective. The source is preserved in `private/mission-data/missions/photo_univ_08-8A349BCC75F97529.json` (objective source at the record containing `Hash_41CBF3F0889DE6B3`). The host scoring feed produces `sequence_points` only on its non-tap `sequence_finished` event (`tools/deck_viewer/score_feed.hpp`); viewer passes that optional event through `GameplayTelemetry`.

**INFERRED implementation:** `ObjectivePoints.IsSequenceNewlyCompletePoints()` is now exposed as a boolean and returns true on the tick when `GameplayTelemetry::sequence_points` is present. This connects a retail-named event predicate to the closest available scoring event producer. This mapping has not been compared against the TU3 native implementation or observed in-game; it does not establish photo capture, result-screen, reward, or progression parity. No changes were made to the existing audit entries.

**Verification:** pending fresh Release build. No game/viewer launch, runtime test, screenshot, save test, commit, or push was performed. Pre-edit preservation snapshot: `private/mission-audit-backups/20261110-210003-101`.
'@
[IO.File]::AppendAllText($auditPath, $auditAddendum, [Text.UTF8Encoding]::new($false))

$memoryPath = Join-Path $repo 'PROJECT_MEMORY.md'
$memoryAddendum = @'

## Startup mission HUD follow-up (2026-11-10)

Get Your Trick On (`photo_univ_08`) has a retail-authored objective call to `ObjectivePoints.IsSequenceNewlyCompletePoints()`. The runtime now maps it to the one-tick `sequence_points` event from the score feed; this is INFERRED and requires retail runtime comparison. Audit detail is in `research/MISSION_SYSTEM_AUDIT.md`, section “2026-11-10 startup-chain implementation: Get Your Trick On sequence event.”
'@
[IO.File]::AppendAllText($memoryPath, $memoryAddendum, [Text.UTF8Encoding]::new($false))

$handoffPath = Join-Path $repo 'HANDOFF.md'
$oldHandoff = [IO.File]::ReadAllBytes($handoffPath)
$checkpoint = @'
Latest checkpoint (2026-11-10, startup sequence API gap): Get Your Trick On (`photo_univ_08`) uses retail-authored `ObjectivePoints.IsSequenceNewlyCompletePoints()`, which the evaluator previously omitted. It now returns true on the score-feed tick that reports a newly finished non-tap sequence; this is INFERRED and not yet retail-runtime verified. The audit append is in `research/MISSION_SYSTEM_AUDIT.md`; all pre-edit bytes were snapshotted at `private/mission-audit-backups/20261110-210003-101`. Continue early-chain objective/HUD work; active-row ordering, mission results/rewards, pause objective page, and Start Park map remain unresolved. No game launch or tests. Do not delete existing audit text.

'@
$prefix = [Text.UTF8Encoding]::new($false).GetBytes($checkpoint)
$temp = Join-Path $repo 'HANDOFF.md.startup-additive.tmp'
$stream = [IO.File]::Open($temp, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
try {
    $stream.Write($prefix, 0, $prefix.Length)
    $stream.Write($oldHandoff, 0, $oldHandoff.Length)
    $stream.Flush($true)
} finally { $stream.Dispose() }
$combined = [IO.File]::ReadAllBytes($temp)
if ($combined.Length -ne ($prefix.Length + $oldHandoff.Length) -or
    -not [Linq.Enumerable]::SequenceEqual([byte[]]$combined[$prefix.Length..($combined.Length - 1)], [byte[]]$oldHandoff)) {
    throw 'Temporary HANDOFF does not preserve all prior bytes.'
}
Move-Item -LiteralPath $temp -Destination $handoffPath -Force
Write-Output "Appended audit/memory entries and prepended checkpoint; all pre-edit bytes verified from $snapshotDir."
