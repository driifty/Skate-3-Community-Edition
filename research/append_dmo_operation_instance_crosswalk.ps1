$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261109-004943-230'
$heading = '## 2026-11-09 - Mission DMO operation to instance spatial crosswalk'
foreach ($path in @($audit, $handoff)) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing shared audit file: $path" }
}
if (-not (Test-Path -LiteralPath (Join-Path $snapshot 'snapshot.json') -PathType Leaf)) {
    throw "Required pre-edit preservation snapshot is missing: $snapshot"
}
$beforeAudit = [IO.File]::ReadAllText($audit)
if ($beforeAudit.Contains($heading)) { throw 'DMO crosswalk finding already exists; refusing duplicate append.' }

$section = @'

## 2026-11-09 - Mission DMO operation to instance spatial crosswalk

**Evidence status: RECOVERED exact-name operation/group candidates, trigger-volume ID joins and AABB containment results from current retail-derived exports; associating those spatial pairs with runtime DMO dispatch/visibility remains INFERRED / NOT_RUN.** This adds a practical operation-to-instance lead to the previous separate inventories of authored DMO reset records and placed DMO instances.

The reset-operation export contains 106 records across 97 collections. Exact string matching `challenge_global_data` to `mission_group` identifies 28 operation rows spanning 26 DMO groups. All 28 volume IDs resolve to exactly one trigger row in the current trigger export. For each matched operation, the crosswalk tests whether a DMO instance from that same group has its entire exported AABB inside the resolved trigger AABB; this produces 136 operation/instance pairs covering 134 unique instance GUIDs. Pair counts by authored raw operation type are `0=3`, `1=21`, `2=112` (Reset/Clear/Save per the separately recovered enum map). Five of the 28 matched operations contain no same-group DMO AABB under their trigger AABB. Other 78 operations without an exact challenge-group name match are not classified as having no DMO data: name mismatch or use of a different data path remains possible.

**Example:** `demo_indu_01`, operation index 0, raw type 1 (Clear), volume `2c701706002507e0` / `demo_indu_01_round01_challengeboundary_01`, resolves to the `demo_indu_01` DMO group and fully contains all 15 instances in that group's export. This is a stronger spatial candidate than the earlier unmatched archive census, not proof that the native operation actually clears those 15 records.

**Native/runtime boundary:** candidate TU3 `ProcessDMOData` admits typed tDMOData to the arena asset list, while `cChallengeDMOManager::RunDMOOperations` reads authored operations and dispatches type 0-2 through indirect collaborators. Neither the name/AABB join nor those native static paths identify the indirect Reset/Clear/Save target's instance-selection behavior, reset state, visibility, collision, or map restoration. The operation export and DMO export are private converted research data with the existing sibling-reader producer gap; this crosswalk is not an ISO/default.xex + TU3 generator or a host feature.

**Reproduction / provenance:** `python research/build_dmo_operation_instance_crosswalk.py` writes `research/MISSION_DMO_OPERATION_INSTANCE_CROSSWALK.csv`. Builder SHA-256 `3D2668EFBB7BD202D8E2FB8A9D770AA98BDBF4E443F16D6B31808B803A51609F`; output SHA-256 `068930DD9F2D23E7D677E05D79678234B14830FCC275E10EE3DADD081788B9EB`. Inputs: `private/mission-data/dmo-reset-operations.json` SHA-256 `8C9B5BCF7047DEB22E2DFD5FE776CAC33D93CE30976B23E1540CC72049B5929A`; `mission-dmo-audit.json` SHA-256 `025F94E1884713D3214E395D8C4B42F9DCFBDF58AC265FAFE256471F4A238852`; and `triggers.json` SHA-256 `191BDA652B9CFB62482C9CDB7A08C79D42C9560A8D881B12CBAB54897B78F510`. Static export join only; no mission run, DMO visual/collision test, build, save test or commit/push. Base-XEX/TU3 identity caveat remains.
'@
[IO.File]::AppendAllText($audit, $section, [Text.UTF8Encoding]::new($false))

$checkpoint = @'
Latest checkpoint (2026-11-09, DMO operation/instance crosswalk): 28/106 authored reset-operation rows exact-match a DMO `mission_group` name (26 groups); all 28 trigger IDs resolve uniquely. Full DMO AABB containment yields 136 operation-instance pairs across 134 GUIDs (raw type 0=3, 1=21, 2=112); five matched operations contain no same-group instance. `demo_indu_01` Clear index 0 spatially contains all 15 group instances. This is a static geometric join, not proof of runtime dispatch/visibility; 78 unmatched operation names remain unresolved. Reproducer, CSV, hashes and limits appended to the audit. Pre-edit snapshot: `private/mission-audit-backups/20261109-004943-230`. Preservation verification and post-edit snapshot pending. No build/gameplay/capture/save test or commit/push; audit remains active.
'@
$beforeHandoff = [IO.File]::ReadAllText($handoff)
if ($beforeHandoff.StartsWith('Latest checkpoint (2026-11-09, DMO operation/instance crosswalk)')) {
    throw 'DMO checkpoint already leads HANDOFF; refusing duplicate prepend.'
}
[IO.File]::WriteAllText($handoff, $checkpoint + "`r`n" + $beforeHandoff, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended the DMO operation/instance crosswalk and prepended the shared checkpoint.'
