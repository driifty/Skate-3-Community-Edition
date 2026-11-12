$ErrorActionPreference='Stop'
$repo=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$path=Join-Path $repo 'HANDOFF.md'
$checkpoint=@'
Latest correction checkpoint (2026-11-08, audit preservation verified): the append-only retail pause crossbar entry is complete. verify_audit_preservation.ps1 passed against private/mission-audit-backups\20261108-201112-264 for MISSION_SYSTEM_AUDIT.md, HANDOFF.md, and PROJECT_MEMORY.md; all prior text is intact. Post-edit snapshot: private/mission-audit-backups\20261108-201205-642. The earlier correction note's “being rerun” wording is superseded by this completed result; no historical checkpoint text was edited or removed. Static/source and user-reference review only; no build/gameplay/capture/save test. Full mission audit remains active.
'@
$old=[IO.File]::ReadAllText($path)
[IO.File]::WriteAllText($path,$checkpoint+[Environment]::NewLine+$old,[Text.UTF8Encoding]::new($false))
if(-not [IO.File]::ReadAllText($path).Contains($old)){throw 'Append-only checkpoint verification failed.'}
Write-Output 'Prepended final audit preservation checkpoint.'
