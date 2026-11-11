$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$pre = Join-Path $repo 'private\mission-audit-backups\20261109-012043-916'
$auditPath = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoffPath = Join-Path $repo 'HANDOFF.md'
$marker = '## 2026-11-09 - Street contest DMO operations do not uniquely map to the round bench'
if ([IO.File]::ReadAllText($auditPath).Contains($marker)) { throw 'Street contest DMO ambiguity already appended; refusing duplicate.' }
$section = @(
'',
$marker,
'',
'**RECOVERED authored round and call path (static):** `street_dwtn_03` (DC King of the Street, `street`, `dist_downtown`) contains three `ContestRounds` references. In the shared graph, `challenges/contest_shared/setup_round/timerexpired` calls `DMO.RunDMOOperations` before `ChallengePresentation.StartPresentation` and `ChangeState("countdown")`. This establishes a round-setup call site, but not that each DMO operation corresponds one-to-one with a particular round.',
'',
'**RECOVERED operation/instance crosswalk:** all three `street_dwtn_03` operation rows have raw type `0` (Reset per the recovered operation-enum map), each volume ID resolves to exactly one trigger, and each trigger AABB fully contains the only DMO instance in that mission group: GUID `0x2C70170600270506`, model `DMO_DT_BenchFlat_1016`.',
'',
'| Operation index | Trigger name | Volume ID | Raw type | Group instances | AABB-contained instance |',
'|---:|---|---|---:|---:|---|',
'| 0 | `street_dtwn_03_challengeboundary_01` | `2c70170600270396` | 0 | 1 | `0x2C70170600270506` |',
'| 1 | `street_dtwn_03_roundboundary_03` | `2c7017060027038a` | 0 | 1 | `0x2C70170600270506` |',
'| 2 | `street_dtwn_03_clear_DMO_01` | `2c7017060027051b` | 0 | 1 | `0x2C70170600270506` |',
'',
'**INFERRED limitation / implementation consequence:** geometric containment associates the same bench with all three operation volumes; it cannot identify which round callback selects or changes that instance. The row named `clear_DMO_01` is raw type 0 / Reset, so the volume name alone does not establish a Clear operation. This case makes the unresolved join concrete: do not infer signs, bleachers, or round-specific prop visibility from a trigger name, round suffix, or AABB overlap. Native selection/visibility semantics and a round-by-round retail capture are still needed.',
'',
'**Reproduction / provenance:** `python research/build_dmo_operation_instance_crosswalk.py`; inspect `research/MISSION_DMO_OPERATION_INSTANCE_CROSSWALK.csv` for `challenge_global_data=street_dwtn_03`, the mission detail `private/mission-audit-regenerated-20261107/missions/street_dwtn_03-56FA11037B4E500C.json`, and `python tools/mission_data/stategraph_flow.py challenges/contest_shared/setup_round/`. Hashes: operation export `8C9B5BCF7047DEB22E2DFD5FE776CAC33D93CE30976B23E1540CC72049B5929A`; DMO inventory `025F94E1884713D3214E395D8C4B42F9DCFBDF58AC265FAFE256471F4A238852`; trigger export `191BDA652B9CFB62482C9CDB7A08C79D42C9560A8D881B12CBAB54897B78F510`; crosswalk CSV `068930DD9F2D23E7D677E05D79678234B14830FCC275E10EE3DADD081788B9EB`; crosswalk builder `3D2668EFBB7BD202D8E2FB8A9D770AA98BDBF4E443F16D6B31808B803A51609F`; mission detail `1E2AA74F4426ADAC9FBC6D88F8F9CC957DB5A49B927D4637AA09132CFA003E1C`; stategraph corpus `2A768D136856C2F4410463E2EA724783F41193A99253BD2763398E9E66622787`; `setup_round/timerexpired` Lua chunk `2944F96D3B8355A3056C2AB83721BE5EDFCF68F64653C3287C1EB9C68127EE6B`.',
'',
'**Limits:** this is a static name/trigger/AABB join, not proof of native instance selection, prop activation, collision changes, visibility or cleanup. The private exports retain the sibling-reader/retail-producer gap; no build, runtime, capture, or save test was performed.'
) -join "`r`n"
[IO.File]::AppendAllText($auditPath, $section, [Text.UTF8Encoding]::new($false))
$checkpoint = @(
'',
'Latest checkpoint (2026-11-09, Street contest DMO ambiguity): `street_dwtn_03` runs DMO operations during round setup; three raw Reset operations spatially contain the same single BenchFlat DMO candidate, including a trigger named `clear_DMO_01`. This is not a proven round-to-prop mapping; exact visibility/selection stays open. Evidence appended to research/MISSION_SYSTEM_AUDIT.md. The first pre-edit snapshot attempt was denied before any edit; after restoring the already-authorized write scope, the official snapshot succeeded at private/mission-audit-backups/20261109-012043-916. Preservation verification pending; no build/gameplay/capture/save test or commit/push.'
) -join "`r`n"
[IO.File]::AppendAllText($handoffPath, $checkpoint, [Text.UTF8Encoding]::new($false))
