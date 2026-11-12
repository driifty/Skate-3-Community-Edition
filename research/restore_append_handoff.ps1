$ErrorActionPreference='Stop'
$repo=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$snapshot=Join-Path $repo 'private\mission-audit-backups\20261108-201112-264\HANDOFF.md'
$path=Join-Path $repo 'HANDOFF.md'
$prior=[IO.File]::ReadAllText($snapshot)
$correction=@'
Correction checkpoint (2026-11-08, append-only handoff preservation): the prior checkpoint's phrase “preservation verification is pending” is superseded: verification passed for the audit append and is being rerun after this correction. Its full historical text is retained below. The attempted in-place wording replacement was rejected by verify_audit_preservation.ps1 because it would alter prior text; the handoff was restored from snapshot private/mission-audit-backups\20261108-201112-264 and this correction is prepended without deleting or changing that content. Detailed audit finding remains in research/MISSION_SYSTEM_AUDIT.md. No build/gameplay/capture/save test; audit continues.
'@
[IO.File]::WriteAllText($path,$correction+[Environment]::NewLine+$prior,[Text.UTF8Encoding]::new($false))
$current=[IO.File]::ReadAllText($path)
if(-not $current.Contains($prior)){throw 'Append-only handoff preservation check failed.'}
Write-Output 'Restored prior handoff snapshot and prepended an append-only correction.'
