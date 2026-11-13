$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$handoff = Join-Path $repo 'HANDOFF.md'
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261109-003542-023'
$manifest = Join-Path $snapshot 'snapshot.json'
if (-not (Test-Path -LiteralPath $manifest -PathType Leaf)) { throw "Missing verification snapshot: $snapshot" }
$text = [IO.File]::ReadAllText($handoff)
$prefix = 'Verification follow-up (2026-11-09, owned-objective activation census): '
if ($text.StartsWith($prefix)) { throw 'Verification follow-up already leads HANDOFF; refusing duplicate prepend.' }
$note = @'
Verification follow-up (2026-11-09, owned-objective activation census): preservation verifier passed against pre-follow-up snapshot `private/mission-audit-backups/20261109-003542-023` for MISSION_SYSTEM_AUDIT.md, HANDOFF.md and PROJECT_MEMORY.md. The 288-row activation census reproduces with zero objective-reference misses/ambiguities; one empty `photos` group ref remains unresolved and is documented. Focused whitespace check and final post-edit snapshot follow. Static only; no build/gameplay/capture/save test or commit/push.
'@
[IO.File]::WriteAllText($handoff, $note + "`r`n" + $text, [Text.UTF8Encoding]::new($false))
Write-Output 'Prepended objective-census preservation verification follow-up.'
