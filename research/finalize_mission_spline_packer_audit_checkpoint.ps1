$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261108-231852-886'
$handoff = Join-Path $repo 'HANDOFF.md'
$manifest = Get-Content -LiteralPath (Join-Path $snapshot 'snapshot.json') -Raw | ConvertFrom-Json
if (-not ($manifest.files | Where-Object { $_.source -eq 'HANDOFF.md' })) { throw 'Verified HANDOFF snapshot is missing.' }
$prior = Join-Path $snapshot 'HANDOFF.md'
if ((Get-FileHash -LiteralPath $prior -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $handoff -Algorithm SHA256).Hash) {
    throw 'HANDOFF changed after snapshot; refusing to overwrite.'
}
$checkpoint = @'
Verification follow-up (2026-11-08, spline indicator packer audit): preservation verifier passed for MISSION_SYSTEM_AUDIT.md, HANDOFF.md and PROJECT_MEMORY.md; focused whitespace scan found none. `git diff --check` remains unavailable because Git reports “must be run in a work tree.” Post-audit immutable snapshot: private/mission-audit-backups/20261108-231845-008. This supersedes the prior checkpoint's pending verification note; no code, bundle, runtime, commit or push changes were made.
'@
$old = [IO.File]::ReadAllText($handoff)
[IO.File]::WriteAllText($handoff, $checkpoint + [Environment]::NewLine + $old, [Text.UTF8Encoding]::new($false))
Write-Output 'Prepended spline audit verification follow-up checkpoint.'
