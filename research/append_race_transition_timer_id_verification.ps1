$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$pre = Join-Path $repo 'private\mission-audit-backups\20261109-011317-517'
$note = 'Verification follow-up (2026-11-09, race transition timer IDs): official audit preservation verifier passed against private/mission-audit-backups/20261109-011317-517 for MISSION_SYSTEM_AUDIT.md, HANDOFF.md and PROJECT_MEMORY.md. Post-append verified snapshot: private/mission-audit-backups/20261109-011356-303. Timer-ID branch mapping is static decoded-bytecode evidence only; runtime dispatch and visible timing remain open. No build, gameplay, capture, save test, commit or push.'
[IO.File]::AppendAllText((Join-Path $repo 'HANDOFF.md'), "`r`n" + $note, [Text.UTF8Encoding]::new($false))
$v = & (Join-Path $repo 'tools\mission_data\verify_audit_preservation.ps1') -SnapshotDirectory $pre
if (@($v).Count -ne 3) { throw 'Expected three preservation records.' }
& (Join-Path $repo 'tools\mission_data\snapshot_audit.ps1')
