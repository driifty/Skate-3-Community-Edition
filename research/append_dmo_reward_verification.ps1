$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$handoff = Join-Path $repo 'HANDOFF.md'
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261109-005029-513'
if (-not (Test-Path -LiteralPath (Join-Path $snapshot 'snapshot.json') -PathType Leaf)) { throw "Missing pre-follow-up snapshot: $snapshot" }
$text = [IO.File]::ReadAllText($handoff)
$prefix = 'Verification follow-up (2026-11-09, DMO and reward audit): '
if ($text.StartsWith($prefix)) { throw 'DMO/reward verification already leads HANDOFF.' }
$note = @'
Verification follow-up (2026-11-09, DMO and reward audit): the native reward recheck preservation verifier passed against snapshot `private/mission-audit-backups/20261109-004628-287`; its post-edit snapshot is `private/mission-audit-backups/20261109-004732-506`. The DMO crosswalk preservation verifier passed against `private/mission-audit-backups/20261109-004943-230`; its post-edit snapshot is `private/mission-audit-backups/20261109-005029-513`. Both findings remain static only; no runtime/build/capture/save verification, commit or push.
'@
[IO.File]::WriteAllText($handoff, $note + "`r`n" + $text, [Text.UTF8Encoding]::new($false))
