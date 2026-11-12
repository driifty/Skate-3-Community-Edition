$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$handoff = Join-Path $repo 'HANDOFF.md'
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261109-003920-162'
if (-not (Test-Path -LiteralPath (Join-Path $snapshot 'snapshot.json') -PathType Leaf)) { throw "Missing pre-follow-up snapshot: $snapshot" }
$text = [IO.File]::ReadAllText($handoff)
$line = 'Verification follow-up (2026-11-09, activation census snapshot): '
if ($text.StartsWith($line)) { throw 'Snapshot completion already leads HANDOFF.' }
$note = @'
Verification follow-up (2026-11-09, activation census snapshot): the post-edit immutable snapshot was created at `private/mission-audit-backups/20261109-003606-776` after the census append and preservation verifier pass. The latest pre-follow-up preservation snapshot is `private/mission-audit-backups/20261109-003920-162`; no audit content was changed after the post-edit snapshot. No code/build/gameplay/capture/save test, commit or push.
'@
[IO.File]::WriteAllText($handoff, $note + "`r`n" + $text, [Text.UTF8Encoding]::new($false))
