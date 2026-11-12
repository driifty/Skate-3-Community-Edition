$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$preSnapshot = Join-Path $repo 'private\mission-audit-backups\20261109-005632-941'
$manifestPath = Join-Path $preSnapshot 'snapshot.json'
if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) { throw "Missing pre-edit snapshot: $preSnapshot" }
$manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
$paths = @{
    'research\MISSION_SYSTEM_AUDIT.md' = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
    'HANDOFF.md' = Join-Path $repo 'HANDOFF.md'
    'PROJECT_MEMORY.md' = Join-Path $repo 'PROJECT_MEMORY.md'
}
$old = @{}
foreach ($entry in $manifest.files) {
    $src = $paths[$entry.source]
    if (-not $src) { throw "Unexpected snapshot path: $($entry.source)" }
    $currentHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $src).Hash
    if ($currentHash -ne $entry.sha256) { throw "Pre-edit file changed since snapshot: $($entry.source)" }
    $old[$entry.source] = [IO.File]::ReadAllText((Join-Path $preSnapshot $entry.source))
}
$auditPath = $paths['research\MISSION_SYSTEM_AUDIT.md']
$handoffPath = $paths['HANDOFF.md']
$memoryPath = $paths['PROJECT_MEMORY.md']
$audit = [IO.File]::ReadAllText($auditPath)
$handoff = [IO.File]::ReadAllText($handoffPath)
$marker = '## 2026-11-09 - Conditional public-school exit auto-signup omitted by parser'
if ($audit.Contains($marker)) { throw 'This finding is already in the audit; refusing duplicate append.' }
$section = @"

## 2026-11-09 - Conditional public-school exit auto-signup omitted by parser

**RECOVERED from the current retail-derived mission export (static):** progression handler `data/db/progressionbanks/main::B0764F22F87D1B47/C17557B8E0698825`, named `progression_stategraph/public_school_stategraph/prompt_school_exit/hudyes`, links to Lua bytecode hash `032f8d8b2c37fce720aa7c250e2b1d34cecc946938d18fc5415ebc5ce46a832d`. Its constants and conditional branches choose a dynamic `SignUp.SetAutoSignUp` target:

| Completion flag checked | Target challenge | Retail title |
|---|---|---|
| `CompletedFirstThrasher` | `photo_univ_05` | First Thrasher Photo |
| `CompletedMeatTrain` | `hom_univ_04_sp` | Meat in Training |
| `CompletedClockHoM` | `hom_univ_02_sp` | Clock-Knocker |
| `CompletedChanOTL` | `otl_univ_01` | Chan Center |

At bytecode PCs 37–40 the handler loads global `SignUp`, looks up the `SetAutoSignUp` method, retrieves the target from a branch-selected register, and calls it. The existing 13-row output from `tools/mission_data/autosignup_chain.py` reports this handler's auto-signup as `-`: the scanner only captures literal `LOADK` strings leading into a global `SignUp` call, while this is a method call with a dynamically selected argument. This is a parser coverage gap, not evidence that the retail handler has no auto-signup. The handler's later bytecode also calls `ChangeState("complete")`.

**Evidence / reproduction:** inspect the listed bytecode around PCs 0–50; join the hash to `private/mission-data/progression.json` record `C17557B8E0698825`; map the four target IDs in `private/mission-data/missions.json`; run `python tools/mission_data/autosignup_chain.py` from the repository root to reproduce the missing target in its current table. Input SHA-256: bytecode `7FB4022B9872E113BF493EFA414220F3ECCCAE442B9D44740FEE917BD03BE357`; `progression.json` `DAA5D429406A5E587D51AC08B5E2B28966E0BCCF34F97A73EBBFDDFF91FBF056`; `missions.json` `6D7D1741B562B1BBEF89211EED12D5CC566AA0E3C6AEE82F5B5F4BF7C534F7A9`; scanner `3D7A052BA98E0C85603F967CAC9585BF8E6F69533C6E4BD24B627C2591BF4C85`.

**Limits:** static decoded-bytecode evidence does not prove which completion flag is set for a given save, that this prompt handler is reached during a particular playthrough, or that the viewer opens the intended mission poster after signup. The data is from the current private retail-derived export; candidate base-XEX/TU3 identity/signature and clean ISO/default.xex + TU3 regeneration remain subject to the repository's retail-build provenance caveat. No parser, runtime, build or save behavior was changed or tested in this audit step.
"@
[IO.File]::WriteAllText($auditPath, $audit + $section, [Text.UTF8Encoding]::new($false))
$checkpoint = @"
Latest checkpoint (2026-11-09, conditional public-school exit signup): recovered a progression `hudyes` handler that branches on four completion flags and calls `SignUp.SetAutoSignUp` with First Thrasher Photo, Meat in Training, Clock-Knocker, or Chan Center. The 13-row scanner misses it because the target is selected dynamically and passed through the method call. This is static authored-bytecode evidence, not proof of runtime branch reachability or poster display. Evidence and source hashes appended to `research/MISSION_SYSTEM_AUDIT.md`; pre-edit preservation snapshot: `private/mission-audit-backups/20261109-005632-941`. Preservation verification and post-edit snapshot pending; no build/gameplay/save test or commit/push. Full audit remains active.
"@
[IO.File]::WriteAllText($handoffPath, $checkpoint + "`r`n" + $handoff, [Text.UTF8Encoding]::new($false))
$auditAfter = [IO.File]::ReadAllText($auditPath)
$handoffAfter = [IO.File]::ReadAllText($handoffPath)
if (-not $auditAfter.StartsWith($old['research\MISSION_SYSTEM_AUDIT.md'], [StringComparison]::Ordinal)) { throw 'Audit append failed preservation check.' }
if (-not $handoffAfter.Contains($old['HANDOFF.md'])) { throw 'Handoff prepend failed preservation check.' }
if ((Get-FileHash -Algorithm SHA256 -LiteralPath $memoryPath).Hash -ne ($manifest.files | Where-Object source -eq 'PROJECT_MEMORY.md').sha256) { throw 'PROJECT_MEMORY.md unexpectedly changed.' }
if ([regex]::IsMatch($section, '(?m)[ \t]+$')) { throw 'New audit section contains trailing whitespace.' }
$stamp = (Get-Date).ToUniversalTime().ToString('yyyyMMdd-HHmmss-fff')
$postSnapshot = Join-Path $repo ('private\mission-audit-backups\' + $stamp)
New-Item -ItemType Directory -Path $postSnapshot | Out-Null
$verification = @"
Verification follow-up (2026-11-09, conditional school-exit signup): append/prepend preservation checks passed against `private/mission-audit-backups/20261109-005632-941`; the pre-existing audit is byte-for-character preserved as the audit prefix, the original HANDOFF remains intact beneath the new checkpoint, and PROJECT_MEMORY.md is unchanged. Focused new-section trailing-whitespace check passed. Final post-edit immutable snapshot: `private/mission-audit-backups/$stamp`. Static export analysis only; no build, gameplay, save test, commit or push.
"@
$handoffAfter = [IO.File]::ReadAllText($handoffPath)
[IO.File]::WriteAllText($handoffPath, $verification + "`r`n" + $handoffAfter, [Text.UTF8Encoding]::new($false))
$finalManifest = @{ created_utc = (Get-Date).ToUniversalTime().ToString('o'); files = @() }
foreach ($rel in @('research\MISSION_SYSTEM_AUDIT.md','HANDOFF.md','PROJECT_MEMORY.md')) {
    $src = $paths[$rel]
    $dst = Join-Path $postSnapshot $rel
    New-Item -ItemType Directory -Path (Split-Path -Parent $dst) -Force | Out-Null
    Copy-Item -LiteralPath $src -Destination $dst
    $h = Get-FileHash -Algorithm SHA256 -LiteralPath $src
    $finalManifest.files += @{ source=$rel; bytes=(Get-Item -LiteralPath $src).Length; sha256=$h.Hash }
}
$finalManifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $postSnapshot 'snapshot.json') -Encoding UTF8
foreach ($entry in $finalManifest.files) {
    if ((Get-FileHash -Algorithm SHA256 -LiteralPath $paths[$entry.source]).Hash -ne $entry.sha256) { throw "Final snapshot verification failed: $($entry.source)" }
}
"PRESERVATION=PASS"
"PRE_SNAPSHOT=$preSnapshot"
"POST_SNAPSHOT=$postSnapshot"
"AUDIT_BYTES=$((Get-Item -LiteralPath $auditPath).Length)"
