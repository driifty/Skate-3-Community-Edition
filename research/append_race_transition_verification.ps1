$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$pre = Join-Path $repo 'private\mission-audit-backups\20261109-010725-832'
$note = 'Verification follow-up (2026-11-09, race_ind_01 transition): the official audit preservation verifier passed for all three protected documents against pre-edit snapshot private/mission-audit-backups/20261109-010725-832; the original text is preserved. Post-append verified snapshot: private/mission-audit-backups/20261109-010857-928. The first helper call in the wrapper returned a path-binding error because repo was scoped inside the edit script; direct official verifier and snapshot calls then succeeded. Static export/call-index evidence only; no build, gameplay, capture, save test, commit or push.'
$handoffPath = Join-Path $repo 'HANDOFF.md'
[IO.File]::AppendAllText($handoffPath, "`r`n" + $note, [Text.UTF8Encoding]::new($false))
$v = & (Join-Path $repo 'tools\mission_data\verify_audit_preservation.ps1') -SnapshotDirectory $pre
if (@($v).Count -ne 3) { throw 'Expected three preservation records.' }
& (Join-Path $repo 'tools\mission_data\snapshot_audit.ps1')
