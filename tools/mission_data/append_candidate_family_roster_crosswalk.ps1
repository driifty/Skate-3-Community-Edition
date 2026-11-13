$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'

$auditAppend = @'

## 2026-11-08 - Single-player candidate roster by authored family

**RECOVERED static census, classification still INFERRED:** rejoined the current 493-row retail-derived availability index to the 493-row provisional scope roster. The classifier yields 347 single-player-family candidates across 20 authored family labels. Every candidate has a stategraph reference in the roster, but **none is proven playable solely by this type/family classification**. For each family, the table gives candidate count, candidates present in at least one decoded progression group, and records with a literal `ChallengeStatus.ActivateChallenge` or `ActivateChallengeGroup` target. Group membership and activation-reference columns overlap and must not be summed.

| Authored family | Candidates | In progression group | Literal Activate* target |
|---|---:|---:|---:|
| `1ups` | 15 | 5 | 4 |
| `anywhere_films` | 10 | 10 | 10 |
| `anywhere_photos` | 10 | 10 | 10 |
| `demos` | 1 | 1 | 1 |
| `films` | 26 | 23 | 22 |
| `follow_the_leaders` | 7 | 6 | 6 |
| `freeskate_activities_accumulation` | 18 | 15 | 13 |
| `freeskate_activities_gap_tag` | 68 | 58 | 48 |
| `freeskate_activities_simultrick` | 17 | 16 | 13 |
| `freeskate_activities_survival` | 12 | 0 | 0 |
| `freeskate_activities_tricklist` | 16 | 14 | 12 |
| `hall_of_meats` | 26 | 24 | 20 |
| `own_the_lots` | 12 | 12 | 11 |
| `own_the_spots` | 17 | 16 | 0 |
| `photos` | 23 | 21 | 20 |
| `races` | 13 | 10 | 10 |
| `s_k_a_t_e` | 10 | 0 | 0 |
| `street` | 12 | 9 | 9 |
| `tutorial` | 21 | 16 | 16 |
| `vert` | 13 | 9 | 10 |
| **Total** | **347** | **275** | **235** |

**Coverage consequences:** all 347 candidates have a named graph in this index, but 71 have neither a decoded progression-group membership nor a literal activation API target. Survival (12) and S.K.A.T.E. (10) are the clearest whole-family examples with neither signal; OTS has 16/17 group memberships but no literal activation target. These gaps are consistent with discovery/ownership, parent graph, dynamic selector or other native/profile paths and cannot be interpreted as unavailable missions. Conversely, the `demos` single record remains only an inferred scope candidate. Prior report entries document specific FTL, SKATE, HoM, 1-Up, OTS and other family paths; this census is an index to that evidence, not a substitute for per-record reachability.

**Reproduction and limits:** roster `private/missions/research/SINGLE_PLAYER_SWEEP_SCOPE.csv` SHA-256 `3843A52A8315F5A8AF6AA071DD13FDCEF7F6A0240CBCF34E9C0C0D97B333E904`; source availability `private/missions/research/availability.json` SHA-256 `3978CE575E342D4271F21E8E7BA597AD05BB66CF669FBFCF100D87D170933915`; classifier `tools/mission_data/classify_singleplayer_mission_scope.py` SHA-256 `B07BECDE04FD8BA4E18B2D734D69BCC284FE477FFE308D9D4E7C64D878A802AC`; availability exporter `tools/mission_data/research_challenges.py` SHA-256 `95EDD315B95338DACA679B761B3751B62B3916170AD3493A48F7CA5A0BF34202`; stategraph index `private/mission-data/stategraphs.json` SHA-256 `2A768D136856C2F4410463E2EA724783F41193A99253BD2763398E9E66622787`. Activation calls are literal constant references gathered from candidate Lua prototypes and may be unreachable behind conditions; group membership is decoded static data. No selector execution, career save, retail/native run, build or playability test was performed. Base-XEX/TU3 identity warning and ISO-only exporter gap remain.
'@

$handoffAppend = @'

Latest checkpoint (2026-11-08, candidate mission roster crosswalk): rejoined the current availability index and provisional scope roster: 347 candidates across 20 authored families, all with a graph reference; 275 have a progression-group membership and 235 a literal ActivateChallenge/Group target. Family counts and evidence hashes are in `research/MISSION_SYSTEM_AUDIT.md`. Survival and S.K.A.T.E. have neither static signal; OTS has 16/17 group membership but no literal activation target. These are unresolved discovery/selector paths, not evidence of unavailability; every row remains playability UNKNOWN. Static census only; no build/gameplay/save test/commit/push. Report and handoff were appended under the preservation protocol.
'@

[IO.File]::AppendAllText($audit, $auditAppend, [Text.UTF8Encoding]::new($false))
[IO.File]::AppendAllText($handoff, $handoffAppend, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended family-level candidate roster crosswalk.'
