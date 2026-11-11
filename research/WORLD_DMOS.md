# World DMOs: the open world's streamed dynamic map objects (2026-11-09)

User (2026-11-09): "go through and get all the dmo data for the world so the maps have dmos now". Game/build: Skate 3 Xbox 360 TU3,
the user's retail data; the base-XEX/TU3 identity warning of `PROJECT_MEMORY.md` applies. Labels: **R** RECOVERED (read in TU3 code
or data), **I** INFERRED, **P** PROVISIONAL / HOST, **NF** NOT FOUND.

IDA: copy `research/private/tu3/symbols/sk83_tu3-worlddmo.i64` (from `sk83_tu3-pe-last.i64`), dump `worlddmo/run1` (826B9D58,
82C4F1A0, 826BAD98, 82C52A10, 82C528B0, 826B7D60 and callees); the earlier dumps `pe-dmo-mm/run1` (82C9B540, 8285B080, 8285AC70,
82BFDD08), `pe-entry/run1` / `run16`, `pe-phys8/run4..6`, `pe-phys10/run2` / `run4`, `pe-ops/run6`, `pe-last/run2` / `run6`. The
function-by-function read of those dumps: the shared notes `world-dmos-tu3.md` (session notes folder), summarised here.

## 1. The data (R)

* Every 100 m Sim cell of a world stream (`content/world<Stream>.big` `data/content/world/stream/<Stream>/cSim_*.xsf`, a DLC pack for
  a DLC world) holds RW4 arena records; type **0x00EB001D `tDMOData`** (Unfix 82961078 / Fixup 829610E0) is a header (u32 0, u32
  count, u32 count, u32 entries offset 0x20, u32 strings offset) and 128-byte entries: 4 vec4 rows (axes, position), vec4 aabb
  min / max, u64 **+0x60 locator id**, u64 +0x68 guid (= tWayPointData's dmo_guid), u64 **+0x70 model id**, u32 +0x78 slot (cleared by
  Fixup), u32 +0x7C name offset (`<instance>_<ids>::[<ids>]_HighLOD`).
* University 479 entries (42 models), DownTown 800 (45), Industrial 180 (31) (tools/livingworld/waypoint_data.py and the port's
  reader agree).
* The model id is the model's arena id = its Instance_DMO record +0x68 (the LW ModelMan key, `GetSimModelIDFromInstanecID` 82C57310),
  compared as a full u64: 90 of the 96 distinct ids appear in the worlddmo.big packs' Instance_DMO records (`DMO_Global`,
  `DMO_<District>`; the other 6 not there). The same id names the model's own `0x<id>.rx2` in `content/parkassets.big`
  (`data/content/dynamic/model/dynamic/dmo_*/`): 1427 of the 1459 instances have it (all of University, DownTown 786 / 800, Industrial
  162 / 180). Missing there: UR_MailBox_DMO, UR_Bench_DMO, TrafficBarrier_DMO, PicnicTable_Wood, DMO_RailLong_Low, DMO_Glbl_woodenPalette
  (they exist only in the worlddmo.big packs, which bundle several models per Pres asset: not decoded by the port).

## 2. What TU3 does with it (R unless marked)

| Address | Role |
|---|---|
| 82C9B540 ProcessDMOData | registers each record as a Sim registry asset (type 0x1F, id = the TOC guid); nothing per entry |
| 8285B080 RegDMOArena | a world cell (`userdata & 4` clear): `LWDynamicObjectLocatorMan::AddStreamedLocatorData(chunk, flags, persistence 1, priority tracking 1, static 0)` (the skate.Park / online path, `& 4`, goes to the DmoSimManager instead) |
| 82C4F228 AddLocatorsForStreamedLocatorChunk | per entry: locator id = +0x60, transform = initial stream transform = the matrix, model = +0x70; an existing locator is kept; else a persistence record of the id (SKATER.P `DynamicObjectsBackEnd::Data`) replaces the transform; CreateLocator 82C4F5B8 puts it into the passive 2-D (X / Z) KD tree; flags 0x80 / 0x40 / 0x20 |
| 826B71F0 EvaluateCensus | round robin pedestrians / vehicles / dynamic objects / props, one per call (all on the initial fill) |
| 826B7980 EvaluateDynamicObjectCensus | `livingworld_census_ranges/dynamicobjects` (two tLWCensusCircle: low E0C6647F889A71FC, high D993B45FFEB335F6 = {inner 0, outer 90, cull 100, shift 0, 0 km/h} both; skatepark_dynamicobjects 0 / 150 / 200, extended_challenge_dynamicobjects 0 / 100 / 130), speed lerp 826B7D60 when low.speed < high.speed, centre = skater + normalize(velocity) x shift; cull 826BAD98 then spawn 826B9D58 |
| 826BAD98 | every live census-managed DynamicObject (core +0xF0 & 0x80) outside the cull radius -> RequestExplicitRecursiveCull -> OnCullRequested 82C528B0 -> DetachObjectFromLocator 82C50748 (the locator passive again) |
| 826B9D58 EvaluativeSpawnDynamicObjects | budget 49 (`li 0x31`), 100 on the initial fill (`li 0x64`); `FindNear(centre.xz, outer, max 0x100)` nearest first (82C57AF8), entries nearer than inner skipped (not on the initial fill); per locator: skip unless enabled (0x80), no object (+0x94 == 0) and not deleted (flag 4 clear); the model must be in ModelMan; GeneratePriorityIndexForLocator / BuildModelOverlapIDList (an overlapping lower-priority DMO or vehicle is culled, a higher one blocks); SpawnDynamicObject with the locator's transform and model, `--budget` on success |
| 826B8830 SpawnDynamicObject | fails at >= 49 live dynamic objects (`liveCount >= 0x31`) |
| 82C52718 OnSpawnComplete | AttachObjectToLocator (out of the passive tree) |
| 82C50950 UpdateObjectPersistentData | each frame a moved object's transform goes into its persistence record (cap 512); the record is read back when the cell streams in again |
| 82C4F408 RemoveLocatorsForStreamedLocatorChunk | cell stream-out: a locator without a live object is destroyed unless it has a persistence record |

NF: the BodyState a spawned object's collision starts in (82C52A10 only allocates the component); the priority / safety numbers;
the source of the world stream's `userdata` 0x80 (immediate cull on stream-out).

## 3. The port

| TU3 | port | label |
|---|---|---|
| the cells' tDMOData | `skate3::assets::load_world_dmos` (assets/src/park_world_data.cpp): the world's own Sim stream (the base `world<Stream>.big`, else the first DLC pack holding it) read at map load, each unique Sim arena once | R |
| locators (82C4F228) | `world_dmos::locators_of` (tools/deck_viewer/world_dmos.hpp): id +0x60, model +0x70, transform = initial = the matrix; the first entry of a repeated id kept | R |
| persistence records | `world_spawner::record_transforms` (every SKATER.P record by locator id, any model) replaces a locator's transform at load; restore()'s catalogue records of this world's locators stay in the live list as their objects, other worlds' records leave it | R (the world test: TU3 reads the record's world field, the port the locator set) |
| ModelMan | the model's `0x<id>.rx2` from parkassets.big through the dropper loader (render mesh, own collision, hull boxes, grind rails, grab splines, Instance_DMO characteristics); the park palette (retail materials) | R (key); P (the parkassets copy of the model, not the worlddmo.big pack's) |
| the census | `world_dmo_census` (main.cpp) after each frame's DMO physics tick and each script tick: every 4th lab tick (the round robin's third slot), the first evaluation of a map = the initial fill; centre = the lab body position / velocity (the living world's census centre); `world_dmos::evaluate`: the cull (3-D distance >= cull radius, I: 826BAD98's distance term read from a garbled decompile), FindNear in X / Z within the outer radius nearest first (max 256), inner skip, deleted skip, budget 49 / 100, cap 49 live props (every live prop counts, as LWEntityMan<DynamicObject, 50> does) | R; I (cull distance) |
| the spawned object | a live prop (`dropper_live::Drop`, locator = the id) at the locator's transform: a body in the DMO pool (asleep, `physics_tick`), drawn with the distance fade (0x827C1188: opaque to 75 m, transparent at 90 m), solid, grindable (park grinds' placed objects), grabbable / pushable off-board | R; P (asleep at spawn) |
| the cull | the prop removed; its locator keeps the object's last transform | I (no cell streaming in the port: TU3's persistence record does the same when the cell streams in again) |
| flag 4 (the dropper's delete) | a locator whose object left the live list without a cull: not respawned this session | R (flag); I (detected by absence) |
| priority / overlap / eviction (826B9D58) | not ported | P |
| the world copies (off-board / respawn BoardWorld) | built with every passive locator's object at its transform too, so a census change needs no re-sync (only the grab registry: `dropper_live::census_dirty`); a freeze elsewhere re-syncs as before | P (HOST copies) |
| saving | the profile save rewrites a record of a live object or of a culled one with a record (`world_spawner::persist`); new records for moved objects are not added | R (rewrite); P (no new records: priority / safety / world fields of a new record NF) |
| skate.Park worlds | not loaded (their DMOs come from the park; TU3's RegDMOArena `& 4` path) | R |

Flags: `--no-world-dmos` (HOST diagnostic: the old behaviour), `--world-dmo-trace` (a line per spawn / cull and census turn).
Log lines: `WORLD_DMOS <world> (...): N tDMOData entries, L locators, M of K models from parkassets.big; census ...`,
`WORLD_DMOS census tick T (initial fill): +S spawned, -C culled, ...`.

## 4. Checks (hidden, Easy, build-dropper-held Release; logs private/world-dmos/)

* University (fresh scratch profile): `479 tDMOData entries, 479 locators, 42 of 42 models from parkassets.big` (375 ms); the initial
  fill spawns the 19 locators within 90 m of the spawn (294.6, -432.6), nearest first (bins, newspaper dispensers, vending machines, a
  mailbox), on the ground at their authored transforms; 4959 vertices, 4225 collision triangles; bodies asleep (models without
  decodable hull boxes stay static). DownTown: 800 / 40 of 45 models (14 instances have no parkassets.big model), +29 then +1.
  Industrial: 180 / 28 of 31 (18 without), +14; the off-board copy holds 36406 passive world-DMO triangles.
* Moving (University, `--spawn -127.6,49.6,15.4 --spawn-yaw -47.2`, scripts/camera/road_push_coast.txt): objects beyond 100 m culled
  and locators within 90 m spawned while pushing along the road, about 2 ms per change, no full world-copy sync.
* The fade (DownTown, standing): 48 full re-uploads before the in-place path; after it 4 full and 43 in-place opacity rewrites.
  `--validation`: 0 messages.
* The locator id against the game's own saves: a copy of the user's PS3 profile `2 Pixel Black Box` holds 512 records; 328 of their
  ids are University stream locators, 148 DownTown, 36 Industrial: all 512 are streamed world DMOs keyed by entry +0x60 (R, data).
  restore() had put every record inside a map's bounds into each district (the bounds overlap: 510 / 465 / 498 props); a record now
  belongs to the map whose stream holds its locator (182 / 317 / 462 other worlds' props removed), and the census culls the far
  ones: University 18 record objects + 2 spawned live, DownTown 30, Industrial 14. An autosave (`--autosave-at 120`) leaves the
  DynamicObjectsBackEnd::Data leaf unchanged (persist's early return, no record line).
* The 37 regression scripts (University, `--frames 1 --script-input`, each with and without `--no-world-dmos`, same exe): 36 / 37
  identical SCRIPT_DONE. wallride.txt without its documented `--advance-ticks 60` differs (with DMOs the trajectory selector picks the
  wall at tick 590, without it the board bumps: the path passes the census's newly spawned DMOs); in its documented setup both are
  identical (and neither rides the wall: the script is stale on main as well).
* `world_dmos_census` (tools/deck_viewer/world_dmos_tests.cpp): nearest-first order, the outer circle, budgets 49 / 100, the 49 cap
  counting every live object, the cull circle, the inner skip, deleted / model-less locators, the speed lerp.

## 5. Open

* The 8 models only in the worlddmo.big packs (32 instances in DownTown / Industrial): the packs' Pres assets bundle several models
  (vertex / index buffers per model, research/DMO_BLENDER_EXPORT.md); decoding a bundle into the dropper's object is not done.
* 826B9D58's priority / overlap rules and the full-pool eviction; new persistence records (AddLocatorToPersistence's safety /
  priority test and the record's world field).
* Mission DMOs (`content/missions.big` streams) and the DLC worlds' streams: the reader handles any WorldStream, not run on DLC maps.
