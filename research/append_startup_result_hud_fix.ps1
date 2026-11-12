$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$snapshotDir = Join-Path $repo 'private\mission-audit-backups\20261110-210716-797'
foreach ($relative in @('research\MISSION_SYSTEM_AUDIT.md', 'HANDOFF.md', 'PROJECT_MEMORY.md')) {
    $current = [IO.File]::ReadAllBytes((Join-Path $repo $relative))
    $snapshot = [IO.File]::ReadAllBytes((Join-Path $snapshotDir ([IO.Path]::GetFileName($relative))))
    if (-not [Linq.Enumerable]::SequenceEqual([byte[]]$current, [byte[]]$snapshot)) { throw "Snapshot mismatch: $relative" }
}
$audit = @'

## 2026-11-10 startup-chain implementation: preserve retail result HUD data

**RECOVERED host defect:** `MissionHost::check_completion` increments the completion event and then clears `runtime_`. The viewer reads `central_complete_message()` afterward, so the active mission's authored `central_complete` string is already gone and the HUD falls back to `ID_CHALLENGE_CENTRAL_MESSAGE_OBJECTIVE_CHALLENGECOMPLETE`. The same teardown boundary applies to its authored `audio_player_succeed` hook. This was source-order behavior, not a gameplay observation.

**Implementation:** completion now copies the retail mission's `central_complete` message and `audio_player_succeed` hook before resetting the active runtime. Follow-failure handling likewise preserves `audio_player_failed` with the authored failure message. The existing original `hudcentral` movie receives those saved values, with the prior generic text/audio hooks retained only when the authored field is empty. This does not change the end-screen menu's option order or its provisional 180-presented-frame delay.

**Build:** VS 2026 CMake, `work/audio-focus-build`, Release, target `skate3_deck_viewer`; command `& 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' --build work/audio-focus-build --config Release --target skate3_deck_viewer -- /m:1 /v:minimal`; exit 0. No tests were added or run. No viewer/game launch, screenshot, or save test was performed. User-visible message/audio behavior remains unverified until playtested. Pre-edit preservation snapshot: `private/mission-audit-backups/20261110-210716-797`.
'@
[IO.File]::AppendAllText((Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'), $audit, [Text.UTF8Encoding]::new($false))
$memory = @'

## Mission result HUD host fix (2026-11-10)

Before clearing its runtime on completion/failure, MissionHost now preserves the retail authored central message and success/failure audio hook so the existing hudcentral movie can display them after teardown. The end-screen delay/options remain provisional and this path still needs user-visible verification. See `research/MISSION_SYSTEM_AUDIT.md` for build evidence and limits.
'@
[IO.File]::AppendAllText((Join-Path $repo 'PROJECT_MEMORY.md'), $memory, [Text.UTF8Encoding]::new($false))
$handoff = Join-Path $repo 'HANDOFF.md'
$old = [IO.File]::ReadAllBytes($handoff)
$checkpoint = @'
Latest checkpoint (2026-11-10, mission result HUD): fixed a host teardown ordering bug that discarded each challenge's retail `central_complete` message and `audio_player_succeed` hook before the hudcentral movie read them; follow failure now preserves `audio_player_failed` too. Release viewer build succeeded in `work/audio-focus-build`; no tests or launch. Exact evidence and remaining provisional end-screen timing/options are in `research/MISSION_SYSTEM_AUDIT.md`. Start Park map and tutorial/DMO APIs remain the blockers for finishing the Shingo-to-park-editor chain. Preserve every existing audit byte.

'@
$prefix = [Text.UTF8Encoding]::new($false).GetBytes($checkpoint)
$temp = Join-Path $repo 'HANDOFF.md.result-additive.tmp'
$stream = [IO.File]::Open($temp, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
try { $stream.Write($prefix, 0, $prefix.Length); $stream.Write($old, 0, $old.Length); $stream.Flush($true) } finally { $stream.Dispose() }
$combined = [IO.File]::ReadAllBytes($temp)
if ($combined.Length -ne ($prefix.Length + $old.Length) -or
    -not [Linq.Enumerable]::SequenceEqual([byte[]]$combined[$prefix.Length..($combined.Length - 1)], [byte[]]$old)) { throw 'HANDOFF prior bytes mismatch.' }
Move-Item -LiteralPath $temp -Destination $handoff -Force
Write-Output "Additions preserved all pre-edit bytes from $snapshotDir."
