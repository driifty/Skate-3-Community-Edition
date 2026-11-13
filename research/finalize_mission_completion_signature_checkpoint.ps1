$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261108-233227-423'
$handoff = Join-Path $repo 'HANDOFF.md'
$manifest = Get-Content -LiteralPath (Join-Path $snapshot 'snapshot.json') -Raw | ConvertFrom-Json
if (-not ($manifest.files | Where-Object { $_.source -eq 'HANDOFF.md' })) { throw 'Verified HANDOFF snapshot is missing.' }
$prior = Join-Path $snapshot 'HANDOFF.md'
if ((Get-FileHash -LiteralPath $prior -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $handoff -Algorithm SHA256).Hash) {
    throw 'HANDOFF changed after snapshot; refusing to overwrite.'
}
$checkpoint = @'
Verification follow-up (2026-11-08, completion-signature census): preservation verifier passed for MISSION_SYSTEM_AUDIT.md, HANDOFF.md and PROJECT_MEMORY.md; focused whitespace scan found none. `git diff --check` could not run because Git reports “must be run in a work tree.” Post-audit immutable snapshot: private/mission-audit-backups/20261108-233222-191. This supersedes the previous checkpoint's pending-verification note. Static only; no build or runtime test.
'@
$old = [IO.File]::ReadAllText($handoff)
[IO.File]::WriteAllText($handoff, $checkpoint + [Environment]::NewLine + $old, [Text.UTF8Encoding]::new($false))
Write-Output 'Prepended completion-signature verification checkpoint.'
