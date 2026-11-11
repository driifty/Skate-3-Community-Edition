$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$report = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'
$reportAppend = @'

## 2026-11-07 restart: raw mission census versus usable single-player sweep

**RECOVERED static ledger coverage:** the current retail-derived `private/missions/research/availability.json` contains 493 records and the matching `MISSION_SWEEP_LEDGER.csv` contains 493 candidate rows. Its producer `tools/mission_data/research_challenges.py` reads the regenerated catalog, progression groups and progression-handler Lua references. The export labels availability `Not evaluated: requires runtime action/counter/profile state.` Across the 493 rows, 252 have at least one lexical `ActivateChallenge`/group activation candidate, 276 have a progression-group membership, and 492 reference a stategraph. These are independent static indexes, not mutually exclusive classes or verified playable missions.

**RECOVERED limit of the current ledger:** every row has blank retail/native run results, evidence paths, signup, spawn, objective/event, live HUD/world-indicator, success/failure, rewards/save and retry/continue fields. The CSV is a fillable test template, not a completed per-mission parity matrix. The 493 rows also include catalog/template/support records such as `main`, `teleports`, `gotos`, `unlocks`, `flow`, `default`, `contests` and `demos`; conversely, zero lexical activation calls do not prove a mission is unavailable (the 17 `own_the_spots` entries include `ots` progression memberships, and their separate discovery/ownership path is already documented). Thus neither the raw 493 count nor activation-call presence is a defensible single-player mission count.

**Next classification rule:** construct the single-player test universe by joining each challenge definition to its actual family/type, parent/template, progression/discovery path, selector/map entry and candidate stategraph, then mark playability as RECOVERED/INFERRED/UNKNOWN with the specific evidence. Keep multiplayer/Party Play out of the single-player acceptance set, but retain shared records as dependencies. Populate sweep outcomes only from separate retail/native runs and evidence; do not backfill behavior from static calls. The available ledger currently does not meet that per-mission acceptance requirement.

**Evidence/provenance:** `availability.json` SHA-256 `3978CE575E342D4271F21E8E7BA597AD05BB66CF669FBFCF100D87D170933915`; `MISSION_SWEEP_LEDGER.csv` SHA-256 `E2BAFD42418113FEA652A49A2CA9FEF823C2A0C209F6F2EDF5CF5B1B2D3CC90A`; source `research_challenges.py` and `export_sweep_ledger.py`; catalog/stategraph provenance remains as recorded in the restart baseline. Static index/count audit only. No build, game run, save test, screenshot or parity result is claimed; base-XEX/TU3 identity and a clean ISO/default.xex + TU3 regeneration remain open.
'@
$handoffAppend = @'

Latest checkpoint (2026-11-07, raw mission census and sweep-ledger audit): rechecked the 493-record `availability.json` against the 493-row `MISSION_SWEEP_LEDGER.csv`. The source explicitly says career availability requires runtime action/counter/profile state; 252 records have lexical activation candidates, 276 progression-group membership, and 492 graph refs, none of which independently proves playability. All per-run result/evidence fields in the sweep ledger are blank. The catalog includes templates/support records, while OTS can be available through discovery without an activation literal. Appended the counts, hashes and classification rule to `research/MISSION_SYSTEM_AUDIT.md`; static only, no build/gameplay/save test or commit/push. Pre-edit verified snapshot `private/mission-audit-backups/20261107-231059-179`. Next classify the actual single-player test universe from retail availability/progression evidence, then continue family behavior and observable sweep.
'@
[IO.File]::AppendAllText($report, $reportAppend, [Text.UTF8Encoding]::new($false))
[IO.File]::AppendAllText($handoff, $handoffAppend, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended raw census and sweep-ledger audit to report and shared handoff.'
