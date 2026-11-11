$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$handoff = Join-Path $repo 'HANDOFF.md'
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261108-162843-602\HANDOFF.md'
$temp = Join-Path (Split-Path -Parent $snapshot) 'HANDOFF.md.additive.tmp'

if (-not (Test-Path -LiteralPath $snapshot -PathType Leaf)) { throw "Missing pre-edit snapshot: $snapshot" }
$oldBytes = [IO.File]::ReadAllBytes($handoff)
$snapshotBytes = [IO.File]::ReadAllBytes($snapshot)
if ($oldBytes.Length -ne $snapshotBytes.Length -or
    [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($oldBytes)) -ne
    [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($snapshotBytes))) {
    throw 'HANDOFF changed after the verified pre-edit snapshot; refusing to prepend.'
}

$checkpoint = @'
Latest checkpoint (2026-11-08, mission-audit scope crosswalk): appended a status matrix covering inventory/playability, progression/lifecycle, spawn/actors, objectives/scoring, HUD/results/timers, rewards/persistence, Death Race, indicators/splines, DMO/map changes, retail build provenance and mission-run verification to `research/MISSION_SYSTEM_AUDIT.md`. All domains remain incomplete for parity acceptance; current per-mission run evidence is blank and the playable solo set is still unresolved. Every prior audit document was preserved by verifier against pre-edit snapshot `private/mission-audit-backups/20261108-162725-404`; post-edit snapshot is `private/mission-audit-backups/20261108-162748-591`. `git diff --check` could not run: Git reports this linked checkout is not a work tree (its `.git` pointer targets a sibling checkout metadata path). No build/gameplay/save test/commit/push.

'@
$prefixBytes = [Text.UTF8Encoding]::new($false).GetBytes($checkpoint + "`r`n")
if (-not (Test-Path -LiteralPath $temp)) {
    $stream = [IO.File]::Open($temp, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
    try {
        $stream.Write($prefixBytes, 0, $prefixBytes.Length)
        $stream.Write($oldBytes, 0, $oldBytes.Length)
        $stream.Flush($true)
    } finally { $stream.Dispose() }
}
$combined = [IO.File]::ReadAllBytes($temp)
if ($combined.Length -ne ($prefixBytes.Length + $oldBytes.Length) -or
    -not [Linq.Enumerable]::SequenceEqual([byte[]]$combined[$prefixBytes.Length..($combined.Length - 1)], [byte[]]$oldBytes)) {
    throw 'Temporary HANDOFF does not retain the complete prior byte stream; refusing replacement.'
}
[IO.File]::Move($temp, $handoff, $true)
Write-Output "Prepended checkpoint while retaining every original HANDOFF byte: $handoff"
