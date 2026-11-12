# Mission DMOs (retail placed props per challenge): reference (2026-11-10)

Status labels: RECOVERED (read from the user's retail data / binary), INFERRED, PROVISIONAL. Built from the user's own
`../data` (missions.big, parkassets.big); no retail bytes are committed. The game was not started for this audit.

## 1. Where retail keeps them (RECOVERED)

* Each challenge has a mission group folder in `data/content/missions.big` (`data/content/missions/<challenge id>/`). Its sim stream
  `cSim_Global.xsf` (and per-cell `*_Sim.xst` siblings) holds `tDMOData` records: one per placed prop, with a 4x3 transform (local axes
  as rows + origin), a world AABB, a GUID, a model id and an instance name (`<two-letter sort>_DMO_<...>_<100N>`).
* Decoded by the mission-data export into `private/mission-data/mission-dmo-audit.json` (`instances[]`: `mission_group`, `position`,
  `axes`, `aabb_min/max`, `guid`, `model_id`, `name`). 980 instances in 85 groups (research/MISSION_SYSTEM_AUDIT.md "Mission DMO
  instance inventory").
* The model id is the LOD-0 `arenaid` of an object in the dynamic recipe (`data/content/parkassets.big` ->
  `recipe/dynamic/dynamic_db_x946ad45d_000.xml`, `<mod n="..."><lod idx="0" arenaid="...">`), the same catalogue the object dropper uses
  (research/OBJECT_DROPPER.md). 966 of 980 instances resolve this way; not in the dynamic catalogue: `PicnicTable_Wood` x8,
  `DMO_Glbl_woodenPalette` x4, `DMO_UN_HurdleTall` x2 (MISSION_SYSTEM_AUDIT.md 2026-11-07 registry cross-check has candidates).
* Some groups also carry DMO reset operations (`challenge_global_data` `tDMOResetInfo`, `DMO.RunDMOOperations` in contest scripts;
  `private/mission-data/dmo-reset-operations.json`). The FTL groups have none.

## 2. PCU Tour (`ftl_univ_02`, Reda)

RECOVERED: exactly one prop.

| instance | catalogue object | origin | yaw | world AABB |
|---|---|---|---|---|
| `cd_DMO_glbl_PicnicTableBroken_1001` (GUID 0x2C701706002604EB, model 0x00018AD603E38707) | `cd_DMO_glbl_PicnicTableBroken` | (248.078, 71.999, -415.321) | 25.9 deg (axes row 0 = (0.89977, 0, -0.43636)) | (244.46, 72.00, -417.65)..(248.86, 72.92, -413.79) |

This is the bench Reda ollies over early in the route (playtest: "he ollies a lot higher than retail ... there is a picnic bench where
he ollies that high but the DMO has not spawned"). The model's local bounds are (-2.94, 0, -2.23)..(0.74, 0.92, 0.27): its origin is at
one end, so the footprint centre is (246.66, 72.00, -415.72), which equals the retail world AABB centre (check of the axes convention).

Other FTL groups: `ftl_indu_02` has 5 (3 x `DumpsterGrunge`, 2 x `plywood` ramps leaning at about 14 degrees); `ftl_univ_01`, `ftl_univ_03`,
`ftl_indu_01`, `ftl_dwtn_01` have none.

## 3. What the port does (implemented 2026-11-10)

1. `python -B tools/mission_data/export_mission_dmos.py` -> `private/missions/mission-dmos.tsv` (group, instance, model id, origin,
   9 axis values) from `mission-dmo-audit.json`.
2. `tools/deck_viewer/main.cpp` "==== mission DMOs ====": when the active challenge changes, the previous challenge's props are removed
   and the new one's rows are spawned as live props (`dropper_live::Drop` with `mission` = challenge id: drawn with the DMO programs,
   solid through the object's own ClusteredMesh). They are never written to the HOST layout or to SKATER.P (`save`, world spawner
   `to_props`, `set_before_write` skip them; `set_live` keeps them). Log lines: `MISSION_DMO table: N ...`, `MISSION_DMO <id>: <instance>
   (<object>) at x,y,z`, `MISSION_DMO props of <id> removed (challenge over)`.
3. PROVISIONAL: scope = while the challenge is active (accepted until completed / quit). Retail loads the group's sim stream with the
   challenge's arena; the exact load / unload moment (signup vs start, and whether the props stay after the result screen) is not traced
   (`ProcessDMOData 82C9B540`, MISSION_SYSTEM_AUDIT.md method item 2).
4. PROVISIONAL: the props are static (no DMO physics body), so Reda's line still ollies over the table and the player can collide with
   it, but it cannot be knocked over. Retail mission DMOs are dynamic objects; adding `dropper_live::new_body(name)` would make them fall /
   be knocked like dropped props.

## 4. Tools (console, no game run)

* `skate3_mission_dmo_check ../data/content/parkassets.big private/missions/mission-dmos.tsv [GROUP ...]`: resolves each row to the
  catalogue, loads the object, prints bounds, collision size, origin and footprint centre. All rows: 980 / 966 resolved / 0 load failures.
* `skate3_save_dmo_probe PROFILE_DIR [--remove-model HEX ...]`: lists a SKATER.P's world-object records (DynamicObjectsBackEnd::Data);
  with `--remove-model` it backs the file up (`SKATER.P.before-dmo-cleanup`) and removes those records.

## 5. Test props removed (2026-11-10)

The props placed while testing on 2026-11-04 were the HOST layout `private/parks/University.layout` (four `dmo:` lines:
`bc_DMO_Glbl_RailLongCornerBendLow`, `an_DMO_UN_PicnicTableRamp`, `bg_DMO_GLBL_DumpsterMedium`, `br_DMO_glbl_WedgeRamplarge` near the
PCU Tour start, 297-306 / 74 / -433..-471). The file is removed; a copy is in `work/dmo-cleanup-20261110/University.layout.test-props`.
No SKATER.P checked holds world-object records (`private/profile`, `private/fps-test/profile`,
`private/profiles/reda-parity-audit-20261103-02`, the PCU Tour launcher's source and scratch profiles). Note: the current viewer reads
layout `dmo:` lines only in skate.Park worlds; in the open world they were shown only by older builds or when the world table lacked
the map.

## 6. For another mission

1. `skate3_mission_dmo_check ... <challenge id>`: what retail places and whether it resolves.
2. Nothing else is needed for resolved rows: the viewer spawns them when that challenge is active.
3. For unresolved models (the three names above), find the model in the static recipe / `dmo_models` in db.big and extend the lookup.
4. Contest / round props (`street_*_props_r2` style groups) need round scoping (`DMO.RunDMOOperations`), not done.

## 7. Update (same day): load / unload timing and physics

**Load at accept (INFERRED, strong).** The FTL challenges run the `objectives_shared` stategraph (missions.json `stategraphs`). Its state
script `eaa868e6...` (private/mission-data/logic/bytecode) polls `ChallengeAsset.IsChallengeAssetLoadComplete(challenge)` and only then
`ChangeState("spawn_player")`; while loading it calls `ChallengeAsset.ActivateChallengeAssetLoadScreen(challenge,
Transition.eChallengeTransitionType.ToGameplayLoadScreen)`. `objectives_friend` (`069912a6...`) has the same state. No challenge Lua names
`LoadChallengeAssets`: the load is started natively when the challenge is accepted (`cChallengeAssetManager::RunMainActivity` /
`LoadChallengeAssets`, symbol database). The mission group's sim stream is an arena asset admitted by `cProcessArenaAsset::ProcessDMOData
82C9B540` (asset type 31, MISSION_SYSTEM_AUDIT.md 2026-11-08), so its props exist from accept, before the player is placed.

**Unload at CompleteChallenge (INFERRED).** `cChallengeAssetManager::CompleteChallenge(activity, bool)` and `ShutdownActivity` release
the challenge's assets; the stategraph calls `Challenge.CompleteChallenge` in its complete state, after the result screen (MISSION_SYSTEM_AUDIT.md
"Result selection and career-persistence ordering gap"). The host ends the challenge before its end screen, so the viewer now keeps the
props while the end screen is up (`menu->end_challenge_active()`), then removes them. Retry: `RestartChallenge` keeps the assets
(`RedoDMOOperationsOnRestart` only replays authored reset operations; FTL has none). Whether a knocked prop returns to its spot on retry is
not traced.

**Physics (corrects sec. 3 item 4).** Mission props are live props, and `dropper_live::physics_tick` puts every live prop with a
collision shape into the DMO pool frozen (`next_body`, `dmo_physics::add(..., frozen)`), as TU3's living-world locators are; DMO physics is
configured on every map load (`dmo_physics::configure`). So the picnic table is knockable like the world's props. Retail mission DMOs are
LWDynamicObjectLocatorMan locators (reset / disable by trigger volume, MISSION_SYSTEM_AUDIT.md 2026-11-08), i.e. the same family.

## 8. Update (same day): which other prop sets exist around PCU Tour, and retry

**`freeskate_*` groups are not career props (RECOVERED).** The 30-prop groups `freeskate_university_central / east / megapark / south / west`
(and `_north`, 2) belong to `freeskate_locations` challenges whose titles are `ID_ONLINE_FS_LOCATION_*` ("University East", ...) and whose
stategraph is `freeskate`: the online Free Skate location spots. They are loaded by their own challenge, so they are not present during a
single-player career mission. `freeskate_university_east` has 10 props within 120 m of the PCU Tour route; correctly absent in the port.
`freeskate_univ_dmotest` ("###SMOKE TEST DMO FREESKATE##") is a retail test record.

**Open-world placed props are a separate, missing system (gap).** Each district's world streams (`content/worldDIST_<D>.big` cSim cells,
`tDMOData` 0x00EB001D) place the ambient props: University 479 entries / 49 kinds (GarbageCanContemporary 63, SOHO_GarbageCan 38,
NewsPaperBox 36, Bench_DMO 22, ...; research/LIVING_WORLD.md). Their models are the LW ModelMan packs (`worlddmo.big` DMO_Global +
DMO_University, research/park_editor/entry_exit.md 5). The port spawns none of them (no tDMOData consumer outside the mission props), so
benches / bins along any route are missing in the open world, with or without a mission. Not mission-scoped; left for its own task.

**Retry (INFERRED).** `cChallengeDMOManager::RestartChallenge 8255E9E0` only replays authored reset operations
(`RedoDMOOperationsOnRestart 8255EA68`; FTL groups have none) and `cChallengeAssetManager` has no restart override in the symbol
database, so the mission assets stay loaded and a knocked prop most likely stays where it fell. The port matches: a retry keeps the same
challenge id, so the props are not respawned. Open: whether the LW persistence table (`AddLocatorToPersistence 82C50BC0`,
`RecreateStreamedLocators 82C4F978`) brings a knocked mission prop back moved at the next accept; the port respawns it at its authored spot.
