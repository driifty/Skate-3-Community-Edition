param(
    [Parameter(Mandatory = $true)]
    [string] $SnapshotDirectory
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$reportPath = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoffPath = Join-Path $repo 'HANDOFF.md'
$snapshot = (Resolve-Path -LiteralPath $SnapshotDirectory).Path
$manifest = Get-Content -LiteralPath (Join-Path $snapshot 'snapshot.json') -Raw | ConvertFrom-Json
foreach ($relative in @('research\MISSION_SYSTEM_AUDIT.md', 'HANDOFF.md', 'PROJECT_MEMORY.md')) {
    $entry = $manifest.files | Where-Object { $_.source -eq $relative }
    if (-not $entry) { throw "Snapshot does not contain $relative" }
    $source = Join-Path $repo $relative
    if ((Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -ne $entry.sha256 -or
        (Get-Item -LiteralPath $source).Length -ne $entry.bytes) {
        throw "Source changed after snapshot; refusing to edit $relative"
    }
}

$reportEntry = @"
## 2026-11-08 - Objective API gaps broken down by mission family

**RECOVERED current-source/retail-source lexical decomposition:** Recomputed the prior objective API-gap scan from the hash-checked regenerated 493-definition catalog and the current objective_runtime.cpp. The evaluator registers 43 named Module.Method APIs. Objective challenge/failure source in 135 definitions contains 1,207 occurrences of names absent from that registry, across 90 distinct absent names. This is a lexical source census, not 1,207 runtime failures: source branches may be unreachable, templates may not be career missions, and calls can be gated by event/state conditions.

| Catalog family with an absent objective API | Definitions with a gap | Absent call occurrences | Most frequent absent APIs in that family |
|---|---:|---:|---|
| Tutorials | 15 | 526 | Terrain.IsInVolume (75); ObjectDropper.GetSelectedItemTerrainID (53); Tricks.BeganTrick (30) |
| Hall of Meat | 26 | 309 | Wipeout.IsWipeoutOver (101); Flow.GetObjectiveStatus (37); ObjectiveHOM.DidSpecificBodyTweakThisFrame (26) |
| Films | 11 | 131 | Flow.DeactivateObjective (32); Reset.ResetAllObjectives (25); Flow.ActivateObjective (22) |
| Photos | 23 | 59 | ObjectivePoints.IsSequenceNewlyCompletePoints (46) |
| Freeskate Gap Tag | 11 | 49 | Flow.GetObjectiveStatus (16); Reset.ResetAllObjectives (8); ObjectiveLocomotion.IsInAir (7) |
| Anywhere Photos | 10 | 40 | AnywherePhoto.HasUserPlacedPhotographer (10); Input.IsRightBumperHeld (10); Input.IsLeftBumperHeld (10); AnywherePhoto.GetDistanceToPhotographer (10) |
| Freeskate Trick List | 6 | 40 | Stance.IsSwitch (12); Grind.IsGrindingGUID (7); Stance.IsGoofy (6); Stance.IsRegular (6) |
| Own the Spot | 17 | 17 | ObjectivePoints.IsSequenceNewlyCompletePoints (17) |
| Freeskate Simultrick | 2 | 14 | Grind.IsGrindingGUID (6); Stance.IsSwitch (4) |
| Death Race | 4 | 12 | Wipeout.IsWipeoutOver (12) |
| Anywhere Films | 9 | 9 | Reset.ResetAllObjectives (9) |
| Follow the Leader | 1 | 1 | Wipeout.IsWipeoutOver (1) |

Tutorial and Hall-of-Meat sources account for 835/1,207 (about 69%) of absent-name occurrences. The tutorial cluster is specifically heavy on Terrain and ObjectDropper predicates: tut_skpk_01 through tut_skpk_05 supply 75 Terrain.IsInVolume and 53 ObjectDropper.GetSelectedItemTerrainID call occurrences. Hall-of-Meat includes 101 Wipeout.IsWipeoutOver occurrences across 15 records, plus separate objective-status, score, body-tweak and bone-state APIs. These are useful implementation/audit priorities, but do not on their own establish which records are career-selectable.

**RECOVERED host consequence when a missing call is reached:** ObjectiveRuntime creates each predicate with the explicit modules/functions registered in missions/src/objective_runtime.cpp. Predicate evaluation runs the Lua function with lua_pcall and stores a Lua error in PredicateResult.error. MissionHost::check_completion only latches results whose error is empty and value is true; its status string separately reports owned objectives with missing gameplay APIs. Thus a reached call to an unregistered API cannot latch success through this host path. This conclusion follows from source; it does not claim every listed call is reached or that no alternate native event path exists.

**Boundary check:** the earlier finding that PCU Tour, This Is How We Do It and Shingo's Turn have no absent API names in this lexical pass remains narrow. It does not generalize to the other families, objective reset/status/event lifecycle, HUD/value producers, or mission result paths. The 1-Up family has no row in this API-gap ledger, but that does not establish 1-Up timer, standings, result-screen, reward or save parity.

Reproduction inputs: tools/mission_data/export_objective_api_gap_ledger.py logic (comment/string-masked Lua CALL scan and runtime module registration scan); regenerated catalog SHA-256 6D7D1741B562B1BBEF89211EED12D5CC566AA0E3C6AEE82F5B5F4BF7C534F7A9; objective_runtime.cpp SHA-256 E29F8F7BB6FA66B5E888EF15845905F6AF55FD8A5ED079C057793A48A5298229; prior full ledger private/mission-audit-regenerated-20261107/objective-api-gaps-restart-20261107.csv SHA-256 31DAC2ABEA3FA5E1C6F21BA2D8D90512E57943B1FE373D3CA10029A71D9068A4. The recomputed per-API counts above use the same CALL regex/comment-and-string masking and registration extraction from the committed audit helper, grouped by catalog template and mission ID. Static source/data analysis only; no Lua call execution, build, runtime, HUD capture or career-save test. Base-XEX/TU3 identity warning remains.
"@
$reportText = [IO.File]::ReadAllText($reportPath)
if ($reportText.Contains('## 2026-11-08 - Objective API gaps broken down by mission family')) {
    throw 'The report section already exists; refusing to duplicate it.'
}
$newline = [Environment]::NewLine
[IO.File]::AppendAllText($reportPath, $newline + $newline + $reportEntry + $newline, [Text.UTF8Encoding]::new($false))

$checkpoint = @"
Latest checkpoint (2026-11-08, objective API gap family breakdown): recomputed the 1,207 absent objective-call occurrences across 135 definitions and 90 API names. Tutorials account for 526 calls and Hall of Meat for 309; the main clusters are ObjectDropper/Terrain, Wipeout, and objective-state/score APIs. Current ObjectiveRuntime errors on reached unregistered calls and MissionHost refuses to latch errored predicates, with a status diagnostic. Complete family table, source hashes and limits appended to research/MISSION_SYSTEM_AUDIT.md. Pre-edit snapshot: 20261108-013016-227. Static only; no build/game/HUD test/commit/push.
"@
$oldBytes = [IO.File]::ReadAllBytes($handoffPath)
$encoding = [Text.UTF8Encoding]::new($false)
$prefix = $encoding.GetBytes($checkpoint + $newline + $newline)
$newBytes = New-Object byte[] ($prefix.Length + $oldBytes.Length)
[Buffer]::BlockCopy($prefix, 0, $newBytes, 0, $prefix.Length)
[Buffer]::BlockCopy($oldBytes, 0, $newBytes, $prefix.Length, $oldBytes.Length)
$tempPath = $handoffPath + '.objective-api-gap.tmp'
if (Test-Path -LiteralPath $tempPath) { throw "Refusing to overwrite temporary path: $tempPath" }
[IO.File]::WriteAllBytes($tempPath, $newBytes)
Move-Item -LiteralPath $tempPath -Destination $handoffPath -Force
$installed = [IO.File]::ReadAllBytes($handoffPath)
$suffix = New-Object byte[] $oldBytes.Length
[Buffer]::BlockCopy($installed, ($installed.Length - $oldBytes.Length), $suffix, 0, $oldBytes.Length)
$sha = [Security.Cryptography.SHA256]::Create()
$suffixHash = [BitConverter]::ToString($sha.ComputeHash($suffix)).Replace('-', '')
if ($suffixHash -ne $manifest.files.Where({$_.source -eq 'HANDOFF.md'}).sha256) {
    throw 'Installed handoff does not retain the snapshot bytes exactly'
}
Write-Output "Appended report section and prepended ASCII checkpoint. Original handoff bytes retained exactly ($suffixHash)."
