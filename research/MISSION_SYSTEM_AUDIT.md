# Skate 3 mission system audit

Audit started: 2026-11-04. Scope: every mission family and its authored/runtime path, including signup and career availability, starts, objectives, HUD, challenge stategraphs, success/failure/results, mission-specific AI, gates, glow/visual indicators, splines, DMO placement/data, and installer provenance. This is a living audit; do not read a subsystem as complete merely because its source data is exported or its viewer path renders.

Evidence labels follow `AGENTS.md`: **RECOVERED** = directly supported by the user's retail files or traced TU3 behavior; **INFERRED** = interpretation pending a native/runtime comparison; **PROVISIONAL** = host behavior, approximation, or missing retail producer. Hardware parity is not claimed.

## Audit baseline

- **RECOVERED, data-only:** `data/big/db.big` export covers 493 challenge definitions, 2,533 objective/group/failure records, 1,369 progression records, 508 collection banks, 2,549 mission trigger volumes, 1,039 locators, and 5,001 simulation arenas. These are authored record counts, not playable mission counts. 192 references remain unresolved and 16 trigger-box consistency checks remain warnings. See `research/MISSIONS.md`, `docs/systems/MISSION_SYSTEM.md`.
- **RECOVERED, implementation inventory:** the C++ `missions` library parses district bundles, evaluates original Lua source predicates, tracks entry state, career progress and map filters. It is not the native mission scheduler. The viewer publishes a partial set of gameplay telemetry and implements host-side completion/failure policies. See `missions/README.md`, `viewer/examples/mission_host.hpp`.
- **PROVISIONAL, parity boundary:** starting a viewer mission, rendering original APT, evaluating a predicate, drawing an arrow/glow, or logging `MISSION_COMPLETE` does not establish that native mission admission, event ordering, mission results, race AI, saves, or all career side effects match TU3.
- **Build-input risk:** most mission bundle data has an in-repo retail exporter, but leader character generation still depends on a sibling tree (`scripted-external`), and the currently used mapped TU3 image is an additional preparation input. Audit each manifest entry against the strict ISO/default.xex + TU3 rule before calling the subsystem installer-ready. Never package extracted retail assets.

## Coverage matrix

| Subsystem | Current evidence / code | Audit status and known gaps |
|---|---|---|
| Mission catalog and families | `research/MISSIONS.md`; `research/CHALLENGE_TYPES_AND_PROGRESSION.md`; `missions/src/catalog.cpp`; `prepare_district.py` | **RECOVERED** records and families. 493 is not a career-playable count. Audit each selected career mission's inherited values, unresolved refs, original predicates, stategraph callbacks and required runtime producers. |
| Career availability / prerequisites | `missions/src/progression.cpp`; `career_progress_save.cpp`; `research/CHALLENGE_TYPES_AND_PROGRESSION.md`; `MissionHost::populate_map` | Partial opening activation/completion actions. Observatory triggers, later milestones, discovery, prerequisites, native status transitions and complete save serialization remain incomplete. Map listing is host-filtered. |
| Signup / auto-signup / travel | `missions/src/entry.cpp`; `assets/src/mission_entry.cpp`; `viewer/examples/mission_host.hpp`; FTL guide section 7 | Original signup APT and some chain handlers are present. Native skater-volume overlap, priority, slowdown, loading transitions, conditional tutorial/school exits, NIS baton pass and full accept/retry choreography are not complete. |
| Spawn slots / facing | retail EB0009 locators exported; `S3MIS015+`; `MissionHost::challenge_start`, `leader_start`; recent corrections for PCU Tour and Get Your Trick On | Locator transforms are **RECOVERED**; role/facing conventions are only partly **INFERRED**. Audit every mission family/slot layout, stance, camera/teleport, player/AI identity, and retry. Existing findings are in `research/MISSIONS_ISSUES.md`. |
| Objectives and event producers | original Lua source predicates via Lua 5.1; `missions/src/objective_runtime.cpp`; `MissionHost::fill_natives` and telemetry | Predicate bytes/order are **RECOVERED**. Native scheduling, objective activation/latching/reset/order, most native API semantics and actual event delivery are incomplete. Synthetic predicate tests are not gameplay parity. |
| Mission HUD and objective indicators | owned `hud2` / `hudComponents` APT via `assets/src`; FTL distance/objective HUD; S3MIS016 indicators | Some FTL positioning and checkbox layout compared to user references. Need family-by-family audit of objective text/checkbox/completion, timers, central messages, score/medal/result values, fonts/localization, visibility and state/tick timing. |
| Follow-the-leader | `research/FTL_MISSIONS_GUIDE.md`, `research/FTL_LEADER.md`; `challenge_ai_lines.hpp`; `follow_trail.hpp`; `indicator_spline.hpp`; `MissionHost::step` | PCU Tour is a working partial route. Multi-route branching/competitors, per-mission leader characters, retail trick/landing/grind/off-board animations, DynamicIndicator decay, native end-volume collision, exact red threshold, failure/warning policy, and result presentation remain open. FTL max-distance fail and portions of visual/animation behavior are **PROVISIONAL/INFERRED**. |
| Death Race gates and opponents | `challenge_race_gates` records in `private/mission-data/mission-data.sqlite`; resolved `RaceHeats -> Legs -> Gates` arrays; `triggers.json`; race source references | **RECOVERED authored-array inventory; native behavior still open.** Thirteen `category=races` records resolve to 150 array entries across 129 distinct trigger-volume IDs; all 150 references resolve. The `Gates` arrays preserve source order, including nonalphabetic sequences and named branch variants. The per-race counts and source-ID/volume joins are recorded below and in ignored `private/mission-data/race-gates-audit.json`. All queried effective gate records currently share `IndicatorType=2`, `Time_Bonus=0`, `eRaceGateAudio=0`, ribbon `ribbon_indicator standardrace`, and colour `ribbon_spline_colour default`; meanings and native activation semantics remain unverified. This is authored data, not proof all variants are career-playable or that branches are accepted in that order. Still trace gate hit events, laps/checkpoints, opponent routes/AI, place/time scoring, wrong-way/fail/reset, HUD/audio and finish/results. Do not infer behavior from generic trigger boxes. |
| Glowing grind splines / visual indicators | `prepare_district.py` S3MIS016; `research/FTL_SIGNUP_MANIFESTO.md` §8.7; `tools/deck_viewer/main.cpp`; `indicator_spline.hpp` | One recovered example: `film_univ_05`, objective 1, arena spline GUID `2C701707002600AB`, one world-space cubic; currently drawn by host ribbon while objective open. 66 arena spline indicators packed, unresolved GUID warnings exist. Audit all kind 0/1 records, transforms, visibility/latch/fade, occlusion, width, material/colour and native owner/update. |
| Mission DMOs / arena props | `content/missions.big` per-group `*_Sim.xst` + `cSim_Global.xsf`; `tools/livingworld/waypoint_data.py` `tDMOData` decoder; `parkassets.big`; `dmo_models` in `db.big`; `research/LIVING_WORLD.md` `ProcessDMOData` 82C9B540; object-dropper runtime in `assets/src/object_dropper.cpp` | **RECOVERED placed-instance inventory:** parsed 85 `tDMOData` records containing 980 instances across 85 mission groups (395 Sim assets read from 401 group indexes; zero parser errors/warnings). 977 positions are inside their authored AABBs; three `hom_univ_02` dumpster positions sit about 0.04 m below authored minimum Y. 88 model IDs occur; 85 directly resolve to same-ID `*.rx2` assets in retail `parkassets.big`, covering 966 instances. Three IDs covering 14 instances remain unresolved. Race arenas contain 32 instances across `race_dwtn_02`, `race_indu_03`, and `race_univ_04`; other race arenas have no `tDMOData` entry in this archive. TU3 registers `ProcessDMOData` for this arena type. A search of the C++ asset/mission/viewer source found no explicit `tDMOData` consumer; this is a source-search result, not proof that no equivalent path exists under another name. Native load/activation, model fallback, collision/spline joins and arena visibility remain open. |
| Mission archives and data pipeline | `tools/mission_data/export.py`, `prepare_district.py`, `tools/installer_manifest.json` | Challenge DB/source/locator/spline extraction is documented. Verify a clean regeneration from only user ISO/default.xex + TU3, all required archive inputs, bundle consistency, and no sibling Rust/recomp requirement. Document every runtime input and producer/status. |
| Results, loss, retry, continuation | `assets/src/end_challenge.cpp`; FTL guide §4; `MissionHost::fail_follow/complete` | Shared APT option movie and some Continue/Retry/Fail paths exist. Native pause/presentation state, template-specific results, scores/medals/time/FilmAI, sound/speech, difficulty change, retry resets, auto-signup ordering and save writes require a full pass. |
| Other challenge families | challenge types in `research/CHALLENGE_TYPES_AND_PROGRESSION.md` | Tutorial, film, photo, 1-Up, Own the Spot/Lot, Hall of Meat, Street/Vert, S.K.A.T.E., Anywhere Photo/Film, Follow and Death Race have distinct stategraphs. Most are not native-playable. Audit each family separately; no generic objective probe can stand in for their state machines. |

## Mission DMO instance inventory (2026-11-04)

**RECOVERED from the user's retail `data/content/missions.big`** (archive SHA-256 `b1354c3cfd5c653b338ae6016a91f136913d38456f0387cf68bff9f935c828cd`). Each mission group's `*_Sim.xst` was paired with sibling `cSim_*.xsf` streams, ATOC/SFIL arenas decoded, then the existing local `waypoint_data.py` `tDMOData` layout applied. This was a read-only research extraction; the legacy ATOC/SFIL reader imported from the neighboring reference tree is not a build/runtime dependency. 401 mission-group indexes were present; 395 Sim assets decoded without errors; 85 `tDMOData` records yielded 980 instance entries across 85 groups. Exactly 977/980 positions lie inside authored AABBs. The other three are `DMO_UN_DumpsterOpen_*` entries in `hom_univ_02`; each position is only 0.04–0.05 m below stored minimum Y. This is an **INFERRED small bounds/data discrepancy**, not proof of a bad transform.

The 980 instances have 88 distinct `model_id` values. Direct same-ID filename matching in retail `parkassets.big` resolves 85 IDs, covering 966 instances. Three IDs covering 14 instances had no same-ID `*.rx2` filename in any of the 20 `data/content/*.big` archives indexed in this pass; their embedded instance names identify them as `PicnicTable_Wood` (`0x00018C9203E38707`, 8 instances), `woodenPalette` (`0x2C70170700110589`, 4), and `DMO_UN_HurdleTall` (`0x2C701707002201D7`, 2). Their retail model file/stream linkage is unresolved. All 980 instance GUIDs are unique in this archive. Race groups account for 32 instances: 5 in `race_dwtn_02`, 20 in `race_indu_03`, and 7 in `race_univ_04`; the other ten race groups have no `tDMOData` entry. The archive-group names below are not 85 unique career challenges; they include freeskate, test and prop-only subgroups.

| Mission archive group | Instances | Model IDs |
|---|---:|---:|
| `demo_indu_01` | 15 | 10 |
| `dom_univ_01` | 2 | 1 |
| `dom_univ_03` | 8 | 1 |
| `film_dwtn_08` | 3 | 1 |
| `film_indu_03` | 2 | 2 |
| `film_indu_04` | 1 | 1 |
| `freeskate_DLC_blackbox` | 12 | 5 |
| `freeskate_DLC_maloof` | 30 | 7 |
| `freeskate_dmo_limit_test` | 50 | 8 |
| `freeskate_downtown_central` | 29 | 11 |
| `freeskate_downtown_commerical` | 30 | 12 |
| `freeskate_downtown_memorial` | 30 | 13 |
| `freeskate_downtown_north` | 30 | 13 |
| `freeskate_downtown_south` | 30 | 12 |
| `freeskate_downtown_west` | 30 | 14 |
| `freeskate_indu_docks` | 30 | 22 |
| `freeskate_indu_north` | 30 | 17 |
| `freeskate_indu_quarry` | 30 | 17 |
| `freeskate_indu_south` | 30 | 17 |
| `freeskate_indu_spillway` | 23 | 16 |
| `freeskate_sksc_hub` | 30 | 18 |
| `freeskate_univ_testdmo` | 1 | 1 |
| `freeskate_university_central` | 30 | 12 |
| `freeskate_university_east` | 30 | 11 |
| `freeskate_university_megapark` | 30 | 14 |
| `freeskate_university_north` | 2 | 1 |
| `freeskate_university_south` | 30 | 17 |
| `freeskate_university_west` | 30 | 12 |
| `ftl_indu_02` | 5 | 2 |
| `ftl_univ_02` | 1 | 1 |
| `hom_dwtn_01` | 3 | 1 |
| `hom_dwtn_02` | 17 | 1 |
| `hom_indu_03` | 5 | 2 |
| `hom_indu_03_props` | 11 | 3 |
| `hom_indu_06` | 34 | 15 |
| `hom_indu_08` | 5 | 2 |
| `hom_univ_01` | 2 | 1 |
| `hom_univ_02` | 8 | 3 |
| `hom_univ_04` | 2 | 1 |
| `hom_univ_05` | 1 | 1 |
| `hom_univ_06` | 8 | 3 |
| `hom_univ_07` | 6 | 1 |
| `hom_univ_09` | 1 | 1 |
| `otl_bbx_01_gap_02` | 1 | 1 |
| `otl_bbx_01_tag_01` | 4 | 1 |
| `otl_bbx_01_trick_01` | 3 | 1 |
| `otl_dwtn_01_surv_01` | 10 | 3 |
| `otl_dwtn_01_trick_02` | 11 | 3 |
| `otl_dwtn_02_accu_01` | 11 | 6 |
| `otl_dwtn_02_simul_03` | 2 | 1 |
| `otl_indu_01_gap_01` | 6 | 3 |
| `otl_indu_01_list_01` | 5 | 5 |
| `otl_indu_01_surv_01` | 8 | 7 |
| `otl_indu_02_gap_04` | 1 | 1 |
| `otl_indu_03_accu_01` | 14 | 9 |
| `otl_indu_03_surv_01` | 5 | 1 |
| `otl_mmcp_01_accu_01` | 6 | 1 |
| `otl_mmcp_01_gap_03` | 3 | 2 |
| `otl_mmcp_01_tag_02` | 2 | 1 |
| `otl_mmcp_01_trick_01` | 3 | 3 |
| `otl_univ_02_gap_01` | 1 | 1 |
| `otl_univ_02_tag_01` | 22 | 2 |
| `otl_univ_03_simul_01` | 2 | 1 |
| `otl_univ_03_tag_03` | 16 | 2 |
| `ots_dwtn_05` | 2 | 2 |
| `photo_dwtn_01` | 1 | 1 |
| `photo_dwtn_03` | 1 | 1 |
| `photo_indu_06` | 1 | 1 |
| `photo_univ_05` | 1 | 1 |
| `race_dwtn_02` | 5 | 2 |
| `race_indu_03` | 20 | 6 |
| `race_univ_04` | 7 | 2 |
| `skate_indu_01` | 1 | 1 |
| `street_dtwn_01` | 7 | 1 |
| `street_dwtn_02_props_r2` | 5 | 2 |
| `street_dwtn_02_props_r3` | 5 | 2 |
| `street_dwtn_03` | 1 | 1 |
| `street_ind_01` | 4 | 2 |
| `street_indu_02_props_r3` | 2 | 1 |
| `street_univ_03` | 2 | 1 |
| `tut_sksc_01` | 16 | 1 |
| `tut_univ_01` | 2 | 1 |
| `vert_dwtn_03` | 1 | 1 |
| `vert_indu_02_props_r1` | 18 | 1 |
| `vert_skp5_01` | 5 | 1 |

**INFERRED:** `model_id` identifies the instance's model when the same ID appears as a retail `parkassets.big` model filename. **PROVISIONAL/open:** the other three model IDs, native load/activation and visibility rules, collision/spline joins, and whether mission props can mutate during play. No per-instance machine-readable file was added because the project’s ignored-private output path remained write-denied by the current shell sandbox; the exhaustive group counts above and aggregate validation are in this report.

## Mission UI / HUD asset coverage (2026-11-04)

The retail archive index lists the following original APT movies in `big/fedata.big` and `big/fedynamic.big`. Presence is **RECOVERED** from the retail archive index; the family-to-movie grouping is **INFERRED** from movie names and existing host bindings. Movie presence alone does not show that a challenge family currently reaches the correct state or matches retail timing/layout.

| UI role | Retail APT movies | Current host coverage / audit gap |
|---|---|---|
| Signup poster / objective preview | `controls/challenge_info.apt`, `screens/challenge/challenge_signup.apt`, `screens/challenge/challenge_objectives.apt` | `assets/src/mission_entry.cpp` binds signup data. FTL open-poster/accept ordering has prior scratch evidence; automatic admission, overlays, repeat signup and every family/template remain to compare. |
| Shared objective + central messages | `hud2/hudobjective2.apt`, `hud2/hudcentral.apt`, `hudComponents/centralhud.apt` | `assets/src/hud_central.cpp` binds original objective/central movies. PCU Tour objective and completion message have partial evidence; multi-objective activation/completion, family-specific message sequences, timing and localization are not audited. |
| Distance / countdown | `hud2/huddistance.apt`, `hud2/hudtimer.apt`, `hud2/hudcountdown.apt` | Distance and timer controllers exist. PCU Tour distance layout was compared to user retail captures; red threshold, warning cadence, hide/show transitions and other mode semantics still need retail evidence. |
| Challenge finish / loss | `hudComponents/endchallenge_small.apt`, `endchallengeoptions.apt`, `challengefailed_small.apt`, `endchallenge_gvr.apt`, `endchallenge_teams.apt` | `assets/src/end_challenge.cpp` uses original APT screens. Shared Continue/Retry and some FTL paths are present; select correct template/options per challenge type, loss/results, score/medal data, transitions/audio, and retry/continue side effects are not family-complete. |
| Family-specific boards / results | `challenge/photoselect.apt`, `challenge/ownthespot.apt`, `challenge/throwdownresults.apt`, `hud2/homscoring.apt`, `hud2/tutorial.apt`, `hud2/hudtutorial.apt` | Inventory only at this checkpoint. These indicate distinct Photo, Own the Spot, Hall of Meat, and Tutorial UI paths; their host bindings, state transitions, scoreboard values and retail captures remain to be audited individually. |

**Provisional coverage statement:** shared movie bindings are not full mission HUD parity. The remaining audit needs a per-family matrix naming the exact signup/objective/indicator/timer/result movies, expected state sequence, host producer, retail comparison evidence and known mismatch for every playable challenge variant. Do not infer the family list from the APT directory alone.

## DMO / spline / gate audit method

1. Build a provenance-preserving index from the user's `db.big`, `content/missions.big`, `miscload.big`, `miscboot.big`, `worlddmo.big`, and `parkassets.big`. Keep original IDs, vault/archive paths, raw offsets/hashes, owning mission/district, transform and evidence label. Mission `tDMOData` entries are now decoded below; the per-instance private JSON export is not yet persisted, and three model asset IDs remain unresolved.
2. For every challenge definition, join local/global data, stategraph, objective/failure records, mission arena, locators, volumes, `VisualIndicators`, AI paths, DMO streams and spline records. Report missing/ambiguous joins; never silently drop them.
3. For Death Races, extract each gate/checkpoint candidate from authored data and validate sequence/semantics against retail script/code and captures. Distinguish race gates from generic objective trigger boxes and world map markers.
4. For DMO use, inventory both model asset identity and placed-instance identity. A model in `worlddmo.big`/`parkassets.big` alone is not proof a mission uses it; require an authored mission-instance reference or traced runtime lookup.
5. Trace the TU3 owners that load/activate mission arena content and update gate/spline/DMO indicators. Where native semantics cannot be proven, mark INFERRED/PROVISIONAL and leave a concrete verification item.
6. Compare each implementation claim to a retail Xenia capture/log when available; keep user career saves untouched by using scratch copies. Record exact build/run command, result, screenshots/log paths and limits.

## Next audit passes

1. Resolve the three unmatched DMO model IDs (`PicnicTable_Wood`, `woodenPalette`, `DMO_UN_HurdleTall`) through the retail model/recipe registries; then join all 980 placements to collision, presentation and spline records.
2. Trace TU3 `ProcessDMOData` (82C9B540), arena-owner activation and mission-scoped DMO rendering/collision. The C++ mission/runtime sources currently have no explicit `tDMOData` consumer; the separate freeplay dropper does not prove this path.
3. Trace race gate runtime owners; validate authored branch behavior, trigger ordering, hit acceptance, score/fail/reset and results. The recovered gate arrays hold 150 entries / 129 trigger-volume IDs, but native ordering/semantics remain open.
4. Audit mission HUD/result flow per family against retail references, including signup poster timing, objective indicators, loss/win screens, retry/continue and distance thresholds. Continue the family stategraph/event producer and ISO/TU3 installer-input audit. Build/play only after a specific verification target is identified. No commit/push.

This checkpoint is intentionally explicit about what has not been done: the complete per-mission DMO/gate inventory and native family-by-family runtime audit are outstanding. Nothing in this report authorizes retail asset redistribution or touching RPCS3.

## Race gate authored-array resolution (2026-11-04)

Read-only resolution of the retail DB export confirmed 198 `challenge_race_gates` collections and 150 raw references from `Gates`, then followed the effective ownership chain: `challenge_local_data.RaceHeats -> challenge_race_heats.Legs -> referenced challenge_race_legs child collections -> Gates arrays`. This yields 150 effective array entries across the thirteen `category=races` records. All 150 `GateVolume` IDs resolve in `private/mission-data/triggers.json`; there are 129 distinct volume IDs, indicating reuse among race variants. The machine-readable result preserves source gate IDs, inheritance chain/effective fields, array order, trigger name/fullname, AABB and matrix at `private/mission-data/race-gates-audit.json` (ignored local research output; not an installer/runtime input). `db.big` also contains 285 `dmo_models` catalog collections, which are not placement instances.

Effective authored gate-array entry counts by mission (RECOVERED source order; not proof of runtime route order or career admission):

| Mission ID | Retail title | Gate array entries |
|---|---|---:|
| `race_dwtn_01` | Dennis Busenitz - Race | 13 |
| `race_dwtn_01_ol` | Bruise Cruise | 13 |
| `race_dwtn_02` | Park 'N Play Pursuit | 13 |
| `race_dwtn_03` | The Scenic Route | 10 |
| `race_dwtn_03_ol` | The Scenic Route | 9 |
| `race_ind_01` | #RaceTransition | 0 |
| `race_indu_01` | Speed Thrills | 14 |
| `race_indu_02` | Faster Than Water | 13 |
| `race_indu_03` | Rooftop Race | 10 |
| `race_univ_01` | Campus Cruiser | 12 |
| `race_univ_02` | Deadly Ditch | 11 |
| `race_univ_03` | Perilous Path | 16 |
| `race_univ_04` | Final Mountain Race | 16 |

The earlier raw-ref totals grouped by local path (172) and 150 refs to the gate class are different counting units: they include reference/overlay rows and do not equal the effective arrays reached through each race's heat/leg links. `race_ind_01` has two legs but no gate array entries in this export. Some route arrays contain named alternatives (for example `_b`, `_c`) and must not be flattened into an assumed mandatory sequence. The source-array order is recovered; native traversal, branch choice, per-arena transform application, and runtime hit acceptance remain unverified.
