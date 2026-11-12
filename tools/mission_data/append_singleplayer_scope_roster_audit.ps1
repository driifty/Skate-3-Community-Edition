$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$report = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'
$reportAppend = @'

## 2026-11-07 restart: provisional single-player scope roster

**INFERRED roster classification:** added `tools/mission_data/classify_singleplayer_mission_scope.py`, an audit-only classifier that reads the existing retail-derived `availability.json` and creates a complete 493-row scope roster in ignored `private/missions/research/SINGLE_PLAYER_SWEEP_SCOPE.csv` plus its count/provenance manifest. The taxonomy separates 347 single-player-family candidates, 63 multiplayer-family records (Domination, Hall of Meat Battle, Spot Battle), 32 related free-skate-location records, 50 root/template/support records, and one record without a decoded challenge type. The family/type list follows `research/CHALLENGE_TYPES_AND_PROGRESSION.md`; Demo and type-42 Free Skate activity inclusion is an inferred family/template candidate, not proof of stand-alone campaign availability.

**Hard limit:** all 493 rows explicitly retain `playability=UNKNOWN`. The candidate label only means “review this against the single-player mission scope”; it does not claim selector visibility, unlocked status, career eligibility, solo reachability, or successful runtime. The scan carries through district, stategraph, progression groups, literal activation/deactivation candidates and the source's unevaluated availability note. This gives the next audit pass a bounded roster while avoiding the false claim that 493 catalog rows are 493 playable missions or that 347 is the final mission count.

**Verification/provenance:** the generated roster has 493 rows and 493 unique mission IDs; the manifest records source `availability.json` SHA-256 `3978ce575e342d4271f21e8e7ba597ad05bb66cf669fbfcf100d87d170933915`. Output CSV SHA-256 `3843a52a8315f5a8af6aa071dd13fdcef7f6a0240cbcf34e9c0c0d97b333e904`; manifest SHA-256 `36f38405cc1469d4acfe42e2fd6f2c63675fda2b8083452eb6aba9ea385913fe`. It is marked `runtime_input=false`; no installer/runtime input was created. This is a static roster check only; it does not classify actual career playability or record any retail/native gameplay run. The ISO/default.xex + TU3 regeneration gap remains open.

**Next:** resolve the actual single-player candidate set against native prerequisite evaluation, progression action semantics, map/signup selectors and discovery routes. Then use verified playable entries as rows in the retail-vs-native sweep; retain ambiguous Demo/Free Skate activity entries and cross-mode shared dependencies with UNKNOWN status until resolved.
'@
$handoffAppend = @'

Latest checkpoint (2026-11-07, provisional single-player scope roster): generated `private/missions/research/SINGLE_PLAYER_SWEEP_SCOPE.csv` and JSON manifest from the 493-row retail-derived availability index; 493 unique IDs, all explicitly `playability=UNKNOWN`. Taxonomy is 347 family candidates, 63 multiplayer out-of-scope records, 32 related free-skate locations, 50 root/template/support records, and 1 undecoded-type record. Demo and type-42 activity candidate inclusion is explicitly inferred; the 347 figure is not a playable-mission count. Source/output hashes and limits are in `research/MISSION_SYSTEM_AUDIT.md`. Tool: `tools/mission_data/classify_singleplayer_mission_scope.py`, audit-only and not a runtime input. Pre-edit verified snapshot `private/mission-audit-backups/20261107-231815-348`. Next resolve prerequisites/selectors/discovery routes to establish actual solo playability, then populate the per-mission behavior sweep. No build/gameplay/save test or commit/push.
'@
[IO.File]::AppendAllText($report, $reportAppend, [Text.UTF8Encoding]::new($false))
[IO.File]::AppendAllText($handoff, $handoffAppend, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended scope-roster audit to report and shared handoff.'
