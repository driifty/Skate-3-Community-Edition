$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261108-230607-709'
$report = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'
$manifest = Get-Content -LiteralPath (Join-Path $snapshot 'snapshot.json') -Raw | ConvertFrom-Json
if (-not ($manifest.files | Where-Object { $_.source -eq 'research\MISSION_SYSTEM_AUDIT.md' }) -or
    -not ($manifest.files | Where-Object { $_.source -eq 'HANDOFF.md' })) {
    throw 'Required immutable pre-edit audit snapshot is missing or incomplete.'
}
$auditBefore = Join-Path $snapshot 'MISSION_SYSTEM_AUDIT.md'
$handoffBefore = Join-Path $snapshot 'HANDOFF.md'
foreach ($pair in @(@($auditBefore, $report), @($handoffBefore, $handoff))) {
    if ((Get-FileHash -LiteralPath $pair[0] -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $pair[1] -Algorithm SHA256).Hash) {
        throw "Shared audit changed since snapshot; refusing to overwrite: $($pair[1])"
    }
}
$csv = Join-Path $repo 'research\MISSION_OWN_THE_LOT_ACTIVITY_INDEX.csv'
$builder = Join-Path $repo 'research\build_mission_own_the_lot_activity_index.py'
if ((Get-FileHash -LiteralPath $csv -Algorithm SHA256).Hash -ne 'CC827FA898B42BA0B847A8BAB42D02975B8A806D7291870CBB8E5F9AF26C0672' -or
    (Get-FileHash -LiteralPath $builder -Algorithm SHA256).Hash -ne 'C2421155810FBD94CFBEA085FE4E4E78198329A9DF2E459FAF649647323310C2') {
    throw 'Own-the-Lots crosswalk hashes do not match the reviewed output.'
}

$entry = @'

## 2026-11-08 - Own-the-Lots location-to-activity crosswalk

**Evidence status: RECOVERED authored activity references and catalog/detail joins; parent-selector meaning and runtime behavior remain INFERRED / UNKNOWN / NOT_RUN.** This follows up the 12 per-location `own_the_lots` rows left without directly joined HUD/result handlers in the broad coverage index. It does not reclassify the separate type-52 team-mode record or claim these parent rows are playable as standalone challenges.

Each of the 12 location records has challenge type 52, definition template `own_the_lots`, stategraph template `freeskate`, a location locator, zero parent objective records, and zero parent triggers in the current export. Its decoded retail-derived `challenge_global_data.OnlineFreeSkateActivities` array contains references to child mission definitions. All 102 references are unique, and every referenced ID resolves to exactly one row in `missions.json` and a corresponding detail export. This establishes the authored parent-to-child catalog relationship. It does not establish which selector consumes the array, whether each child is offered in Career, or how the parent participates in lot selection/progression at runtime.

| Location record | Authored child activity refs |
| --- | ---: |
| `otl_bbx_01` Black Box Park | 8 |
| `otl_dwtn_01` Park’n’Play | 9 |
| `otl_dwtn_02` Rippon Towers | 10 |
| `otl_dwtn_03` Carverton Memorial Park | 10 |
| `otl_indu_01` New Factory | 9 |
| `otl_indu_02` Quarry | 8 |
| `otl_indu_03` Harborside | 9 |
| `otl_mmcp_01` Maloof Money Cup | 9 |
| `otl_univ_01` Chan Center | 6 |
| `otl_univ_02` Campus Entrance | 8 |
| `otl_univ_03` The ’Burb-a-tron | 9 |
| `otl_univ_04` Super Ultra Megapark | 7 |

The 102 children resolve to four templates: 57 `freeskate_activities_gap_tag`, 16 `freeskate_activities_simultrick`, 15 `freeskate_activities_accumulation`, and 14 `freeskate_activities_tricklist`. In the refreshed coverage join, child rows have 8 or 9 result-related handlers and 18, 19 or 20 HUD-call handlers, all static shared-graph evidence; all 102 have `retail_run_status=NOT_RUN` and reward delivery `NOT_PROVEN`. The parent records having no direct result/HUD handlers therefore cannot be read as evidence that their listed child activities lack those systems. Nor does this crosswalk prove the parent calls or launches those children.

**Audit consequence:** keep the 12 rows classified as inferred location/context records with embedded activity rosters, not confirmed nonplayable or confirmed Career missions. For implementation planning, audit each resolved child activity separately for its objective, HUD, result and reward flow, then recover the parent lot selector/progression route before assuming how these children are entered. The complete ordered mapping, locators, authored ref keys, child templates, objective/trigger counts, handler joins, statuses, detail paths and per-detail hashes are in `research/MISSION_OWN_THE_LOT_ACTIVITY_INDEX.csv`.

**Reproduction / provenance:** `python research/build_mission_own_the_lot_activity_index.py`. Builder SHA-256 `C2421155810FBD94CFBEA085FE4E4E78198329A9DF2E459FAF649647323310C2`; CSV SHA-256 `CC827FA898B42BA0B847A8BAB42D02975B8A806D7291870CBB8E5F9AF26C0672`. Inputs: retail-derived `private/mission-audit-regenerated-20261107/missions.json` SHA-256 `6D7D1741B562B1BBEF89211EED12D5CC566AA0E3C6AEE82F5B5F4BF7C534F7A9`; `research/MISSION_AUDIT_STATIC_INDEX.csv` SHA-256 `41A8F0EC22A31E95D20992BE0D20DD91CB323DC1F196B2AD17FBE2549D8A00B1`; `research/MISSION_IMPLEMENTATION_COVERAGE_INDEX.csv` SHA-256 `D2B475ED8627220E502BD703ECFDEE9C0E3E4B2EEFBF6E8A8ADCD6B0E53366E7`. Static local-export join only: no build, gameplay, screenshot, save or retail-run test. Existing sibling-reader/retail-input producer and base-XEX/TU3 identity caveats remain open.
'@
$checkpoint = @'
Latest checkpoint (2026-11-08, Own-the-Lots authored activity crosswalk): all 12 per-location `own_the_lots` rows contain `OnlineFreeSkateActivities` refs; 102/102 unique child IDs resolve to one mission catalog/detail record. The crosswalk enumerates per-location counts and child families (57 Gap/Tag, 16 Simultrick, 15 Accumulation, 14 Trick List) with HUD/result/reward coverage fields. Parent selector meaning remains INFERRED and all child runtime statuses remain NOT_RUN. Evidence and provenance are appended to research/MISSION_SYSTEM_AUDIT.md. Pre-edit immutable snapshot: private/mission-audit-backups/20261108-230607-709; preservation verifier and focused whitespace checks pending. Static export/index generation only; no build, gameplay, capture, save test, commit or push. Full audit remains active.
'@
[IO.File]::AppendAllText($report, $entry, [Text.UTF8Encoding]::new($false))
$oldHandoff = [IO.File]::ReadAllText($handoff)
[IO.File]::WriteAllText($handoff, $checkpoint + [Environment]::NewLine + $oldHandoff, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended Own-the-Lots crosswalk finding and prepended one HANDOFF checkpoint.'
