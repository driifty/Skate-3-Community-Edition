$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$snapshotDir = Join-Path $repo 'private\mission-audit-backups\20261110-211253-181'
foreach ($relative in @('research\MISSION_SYSTEM_AUDIT.md', 'HANDOFF.md', 'PROJECT_MEMORY.md')) {
    $current = [IO.File]::ReadAllBytes((Join-Path $repo $relative))
    $snapshot = [IO.File]::ReadAllBytes((Join-Path $snapshotDir ([IO.Path]::GetFileName($relative))))
    if (-not [Linq.Enumerable]::SequenceEqual([byte[]]$current, [byte[]]$snapshot)) { throw "Snapshot mismatch: $relative" }
}
$audit = @'

## 2026-11-10 startup-chain HUD: sequence-gated objective row state

**RECOVERED candidate mapping:** the retail objective status setter maps objective Disabled/Enabled/Active/Complete/Failed states to hudobjective2's `kObjective_DISABLED`/`INACTIVE`/`ACTIVE`/`SUCCESS`/`FAIL` values. Raw activation mode 5 has a candidate TU3 sequence callback mapping and the bundle now carries that authored field. The native writer for indexed objective states is still UNKNOWN, so this is not proof of the complete native row schedule.

**INFERRED host slice:** the gameplay HUD model now distinguishes an unfinished but inactive mode-5 row from an active objective row, using the scoring feed's `in_sequence` edge; completed rows still take precedence and remain successful. The original movie receives its INACTIVE state where available (numeric fallback 2, as recovered); other rows retain ACTIVE (3). Owned-objective completion accounting is unchanged. This covers mode-5 behavior only and is not a generalized activation state machine.

**Build:** VS 2026 CMake Release target `skate3_deck_viewer` in `work/audio-focus-build`, command recorded in the prior result-HUD addendum; exit 0. No runtime screenshot or retail comparison was performed. The paused objective page and full objective-state array writer remain open. Pre-edit snapshot: `private/mission-audit-backups/20261110-211253-181`.
'@
[IO.File]::AppendAllText((Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'), $audit, [Text.UTF8Encoding]::new($false))
$memory = @'

## Sequence-gated mission HUD rows (2026-11-10)

The objective HUD host now represents mode-5 rows as inactive until the score feed reports an active sequence, while keeping completion latched separately. This is INFERRED from the candidate TU3 activation mapping; native indexed-state writer and in-game visibility are still unverified. See the latest startup-chain HUD section in `research/MISSION_SYSTEM_AUDIT.md`.
'@
[IO.File]::AppendAllText((Join-Path $repo 'PROJECT_MEMORY.md'), $memory, [Text.UTF8Encoding]::new($false))
$handoff = Join-Path $repo 'HANDOFF.md'
$old = [IO.File]::ReadAllBytes($handoff)
$checkpoint = @'
Latest checkpoint (2026-11-10, startup objective HUD states): Release viewer build exit 0. The original objective movie now receives INACTIVE for unfinished raw-activation-mode-5 rows outside an active sequence; completed rows remain SUCCESS. This is an inferred host slice, not verified retail HUD parity. Prior work this session also wires Get Your Trick On's missing newly-finished-sequence predicate and preserves authored central result messages/audio hooks across teardown. Start Park stream generation, tutorial/DMO predicates, pause objectives, result timing/options, rewards, and runtime screenshot comparison remain unfinished. Audit append is verified against `private/mission-audit-backups/20261110-211253-181`; preserve every prior byte.

'@
$prefix = [Text.UTF8Encoding]::new($false).GetBytes($checkpoint)
$temp = Join-Path $repo 'HANDOFF.md.objective-hud-additive.tmp'
$stream = [IO.File]::Open($temp, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
try { $stream.Write($prefix, 0, $prefix.Length); $stream.Write($old, 0, $old.Length); $stream.Flush($true) } finally { $stream.Dispose() }
$combined = [IO.File]::ReadAllBytes($temp)
if ($combined.Length -ne ($prefix.Length + $old.Length) -or
    -not [Linq.Enumerable]::SequenceEqual([byte[]]$combined[$prefix.Length..($combined.Length - 1)], [byte[]]$old)) { throw 'HANDOFF prior bytes mismatch.' }
Move-Item -LiteralPath $temp -Destination $handoff -Force
Write-Output "Additions preserved all pre-edit bytes from $snapshotDir."
