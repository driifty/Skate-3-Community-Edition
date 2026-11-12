$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$pre = Join-Path $repo 'private\mission-audit-backups\20261109-010139-585'
$preManifest = Get-Content -LiteralPath (Join-Path $pre 'snapshot.json') -Raw | ConvertFrom-Json
$paths = @{}
foreach ($entry in $preManifest.files) { $paths[$entry.source] = Join-Path $repo $entry.source; if ((Get-FileHash -Algorithm SHA256 -LiteralPath $paths[$entry.source]).Hash -ne $entry.sha256) { throw "Pre-note snapshot mismatch: $($entry.source)" } }
$handoffPath = $paths['HANDOFF.md']
$oldHandoff = [IO.File]::ReadAllText($handoffPath)
$stamp = (Get-Date).ToUniversalTime().ToString('yyyyMMdd-HHmmss-fff')
$post = Join-Path $repo ('private\mission-audit-backups\' + $stamp)
New-Item -ItemType Directory -Path $post | Out-Null
$note = 'Correction note (2026-11-09, signup validation): the repair script control-character guard flagged expected CR (13) from Windows CRLF and exited after writing/snapshotting. A scoped recheck for NUL, TAB and U+FFFD found none; audit-prefix preservation and final snapshot SHA-256 checks passed. Pre-note snapshot: private/mission-audit-backups/20261109-010139-585. Post-note snapshot: private/mission-audit-backups/' + $stamp + '. No mission-audit content change, build/runtime/save test, commit or push.'
[IO.File]::WriteAllText($handoffPath, $note + "`r`n" + $oldHandoff, [Text.UTF8Encoding]::new($false))
if (-not ([IO.File]::ReadAllText($handoffPath)).EndsWith($oldHandoff, [StringComparison]::Ordinal)) { throw 'Existing HANDOFF content was not preserved.' }
$manifest = @{ created_utc=(Get-Date).ToUniversalTime().ToString('o'); files=@() }
foreach ($rel in @('research\MISSION_SYSTEM_AUDIT.md','HANDOFF.md','PROJECT_MEMORY.md')) {
  $src = Join-Path $repo $rel; $dst = Join-Path $post $rel
  New-Item -ItemType Directory -Path (Split-Path -Parent $dst) -Force | Out-Null
  Copy-Item -LiteralPath $src -Destination $dst
  $h = Get-FileHash -Algorithm SHA256 -LiteralPath $src
  $manifest.files += @{source=$rel;bytes=(Get-Item -LiteralPath $src).Length;sha256=$h.Hash}
}
$manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $post 'snapshot.json') -Encoding UTF8
foreach ($entry in $manifest.files) { if ((Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $repo $entry.source)).Hash -ne $entry.sha256) { throw "Post-note snapshot mismatch: $($entry.source)" } }
'FOLLOWUP_NOTE=RECORDED'
'EXISTING_HANDOFF=PRESERVED'
'SNAPSHOT_HASHES=PASS'
"POST_SNAPSHOT=$post"
