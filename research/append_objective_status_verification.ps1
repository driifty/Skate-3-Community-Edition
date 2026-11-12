$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$handoff = Join-Path $repo 'HANDOFF.md'
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261109-004310-612'
if (-not (Test-Path -LiteralPath (Join-Path $snapshot 'snapshot.json') -PathType Leaf)) { throw "Missing pre-follow-up snapshot: $snapshot" }
$text = [IO.File]::ReadAllText($handoff)
$prefix = 'Verification follow-up (2026-11-09, objective status/HUD row trace): '
if ($text.StartsWith($prefix)) { throw 'Status/HUD verification already leads HANDOFF; refusing duplicate prepend.' }
$note = @'
Verification follow-up (2026-11-09, objective status/HUD row trace): preservation verifier passed against pre-follow-up snapshot `private/mission-audit-backups/20261109-004138-190` for MISSION_SYSTEM_AUDIT.md, HANDOFF.md and PROJECT_MEMORY.md. Focused whitespace check found none. Post-audit immutable snapshot: `private/mission-audit-backups/20261109-004310-612`. The row-state writer/checkbox mapping remains unknown; static only, no build/gameplay/capture/save test or commit/push.
'@
[IO.File]::WriteAllText($handoff, $note + "`r`n" + $text, [Text.UTF8Encoding]::new($false))
