$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$pre = Join-Path $repo 'private\mission-audit-backups\20261109-005632-941'
$preCorrection = Join-Path $repo 'private\mission-audit-backups\20261109-010001-415'
$auditPath = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$reportPath = Join-Path $repo 'research\PUBLIC_SCHOOL_SIGNUP_BRANCH.md'
$handoffPath = Join-Path $repo 'HANDOFF.md'
$memoryPath = Join-Path $repo 'PROJECT_MEMORY.md'
$preAudit = [IO.File]::ReadAllText((Join-Path $pre 'research\MISSION_SYSTEM_AUDIT.md'))
$correctionManifest = Get-Content -LiteralPath (Join-Path $preCorrection 'snapshot.json') -Raw | ConvertFrom-Json
foreach ($entry in $correctionManifest.files) {
    $live = Join-Path $repo $entry.source
    if ((Get-FileHash -Algorithm SHA256 -LiteralPath $live).Hash -ne $entry.sha256) { throw "File changed since correction snapshot: $($entry.source)" }
}
$report = [IO.File]::ReadAllText($reportPath)
if (-not $report.StartsWith('# Public school exit conditional auto-signup')) { throw 'Evidence report heading mismatch.' }
$section = $report -replace '^# Public school exit conditional auto-signup', '## 2026-11-09 - Conditional public-school exit auto-signup omitted by parser'
$section = $section.TrimEnd() + "`r`n"
$audit = $preAudit.TrimEnd() + "`r`n`r`n" + $section
[IO.File]::WriteAllText($auditPath, $audit, [Text.UTF8Encoding]::new($false))
if (-not ([IO.File]::ReadAllText($auditPath)).StartsWith($preAudit, [StringComparison]::Ordinal)) { throw 'Earlier audit prefix was not preserved.' }
$handoff = [IO.File]::ReadAllText($handoffPath)
$oldLead = 'Verification follow-up (2026-11-09, conditional school-exit signup):'
$oldNext = 'Verification follow-up (2026-11-09, DMO and reward audit):'
$start = $handoff.IndexOf($oldLead, [StringComparison]::Ordinal)
$end = $handoff.IndexOf($oldNext, [StringComparison]::Ordinal)
if ($start -lt 0 -or $end -lt $start) { throw 'Expected two top conditional-signup notes were not found.' }
$historicTail = $handoff.Substring($end)
$stamp = (Get-Date).ToUniversalTime().ToString('yyyyMMdd-HHmmss-fff')
$postSnapshot = Join-Path $repo ('private\mission-audit-backups\' + $stamp)
New-Item -ItemType Directory -Path $postSnapshot | Out-Null
$verification = 'Verification follow-up (2026-11-09, conditional school-exit signup): restored the malformed formatting in the new signup section using the verified evidence report; all audit content predating the finding matches the pre-edit snapshot. The earlier HANDOFF history is preserved. Pre-correction snapshot: private/mission-audit-backups/20261109-010001-415. Final post-edit snapshot: private/mission-audit-backups/' + $stamp + '. Static only; no build, gameplay, save test, commit or push.'
$checkpoint = 'Latest checkpoint (2026-11-09, conditional public-school exit signup): static bytecode shows a hudyes handler selecting among four completion-flag targets for SignUp.SetAutoSignUp. The 13-row scanner misses the dynamic method argument. Full evidence, hashes and limits are in research/MISSION_SYSTEM_AUDIT.md and research/PUBLIC_SCHOOL_SIGNUP_BRANCH.md. Pre-edit snapshot: private/mission-audit-backups/20261109-005632-941. No build/gameplay/save test or commit/push; audit remains active.'
$fixedHandoff = $verification + "`r`n" + $checkpoint + "`r`n" + $historicTail
[IO.File]::WriteAllText($handoffPath, $fixedHandoff, [Text.UTF8Encoding]::new($false))
if (-not ([IO.File]::ReadAllText($handoffPath)).EndsWith($historicTail, [StringComparison]::Ordinal)) { throw 'Historical handoff content was not preserved.' }
if ((Get-FileHash -Algorithm SHA256 -LiteralPath $memoryPath).Hash -ne ($correctionManifest.files | Where-Object source -eq 'PROJECT_MEMORY.md').sha256) { throw 'PROJECT_MEMORY.md unexpectedly changed.' }
$finalManifest = @{ created_utc=(Get-Date).ToUniversalTime().ToString('o'); files=@() }
foreach ($rel in @('research\MISSION_SYSTEM_AUDIT.md','HANDOFF.md','PROJECT_MEMORY.md')) {
    $src = Join-Path $repo $rel
    $dst = Join-Path $postSnapshot $rel
    New-Item -ItemType Directory -Path (Split-Path -Parent $dst) -Force | Out-Null
    Copy-Item -LiteralPath $src -Destination $dst
    $h = Get-FileHash -Algorithm SHA256 -LiteralPath $src
    $finalManifest.files += @{ source=$rel; bytes=(Get-Item -LiteralPath $src).Length; sha256=$h.Hash }
}
$finalManifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $postSnapshot 'snapshot.json') -Encoding UTF8
foreach ($entry in $finalManifest.files) {
    if ((Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $repo $entry.source)).Hash -ne $entry.sha256) { throw "Final snapshot mismatch: $($entry.source)" }
}
$fixedAudit = [IO.File]::ReadAllText($auditPath)
if ($fixedAudit.Contains([char]0) -or $fixedAudit.Contains([char]9) -or $fixedAudit.Contains([char]13)) { throw 'Unexpected control character remains in audit text.' }
'PRESERVED_AUDIT_PREFIX=PASS'
'PRESERVED_HANDOFF_HISTORY=PASS'
'PROJECT_MEMORY_UNCHANGED=PASS'
'FINAL_SNAPSHOT_HASHES=PASS'
"POST_SNAPSHOT=$postSnapshot"
"AUDIT_BYTES=$((Get-Item -LiteralPath $auditPath).Length)"
