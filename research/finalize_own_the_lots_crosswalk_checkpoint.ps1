$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261108-231044-182'
$handoff = Join-Path $repo 'HANDOFF.md'
$manifest = Get-Content -LiteralPath (Join-Path $snapshot 'snapshot.json') -Raw | ConvertFrom-Json
if (-not ($manifest.files | Where-Object { $_.source -eq 'HANDOFF.md' })) {
    throw 'Verified pre-edit HANDOFF snapshot is missing.'
}
$prior = Join-Path $snapshot 'HANDOFF.md'
if ((Get-FileHash -LiteralPath $prior -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $handoff -Algorithm SHA256).Hash) {
    throw 'HANDOFF changed after snapshot; refusing to overwrite.'
}
$checkpoint = @'
Verification follow-up (2026-11-08, Own-the-Lots activity crosswalk): the 102-row CSV has 102 unique activity IDs and every retail-run field is NOT_RUN. The audit-preservation verifier passed for MISSION_SYSTEM_AUDIT.md, HANDOFF.md and PROJECT_MEMORY.md; focused trailing-whitespace scan found none. Post-edit immutable snapshot: private/mission-audit-backups/20261108-231024-511. `git diff --check` could not run because Git reports “must be run in a work tree”; repository state remains unverified. This supersedes the previous checkpoint's pending verification note. No build, gameplay, capture, save test, commit or push.
'@
$old = [IO.File]::ReadAllText($handoff)
[IO.File]::WriteAllText($handoff, $checkpoint + [Environment]::NewLine + $old, [Text.UTF8Encoding]::new($false))
Write-Output 'Prepended Own-the-Lots verification follow-up checkpoint.'
