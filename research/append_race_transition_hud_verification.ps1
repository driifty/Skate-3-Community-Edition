$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$pre = Join-Path $repo 'private\mission-audit-backups\20261109-010951-895'
$handoffPath = Join-Path $repo 'HANDOFF.md'
$note = 'Verification follow-up (2026-11-09, race_ind_01 HUD wording): official audit preservation verifier passed against pre-correction snapshot private/mission-audit-backups/20261109-010951-895 for MISSION_SYSTEM_AUDIT.md, HANDOFF.md and PROJECT_MEMORY.md. Post-correction verified snapshot: private/mission-audit-backups/20261109-011013-454. The exact central-message HAL ID remains UNKNOWN. No build, gameplay, capture, save test, commit or push.'
[IO.File]::AppendAllText($handoffPath, "`r`n" + $note, [Text.UTF8Encoding]::new($false))
$v = & (Join-Path $repo 'tools\mission_data\verify_audit_preservation.ps1') -SnapshotDirectory $pre
if (@($v).Count -ne 3) { throw 'Expected three preservation records.' }
& (Join-Path $repo 'tools\mission_data\snapshot_audit.ps1')
