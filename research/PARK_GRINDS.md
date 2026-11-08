# Grinds on skate.Park objects (TU3 Xbox 360, Easy)

Branch `park-grinds` (2026-11-08). User report: "grinds on park objects dont work".
Labels: RECOVERED = read in TU3 code / data, INFERRED = deduced with a stated gap, PROVISIONAL = stand-in.
IDA copy `research/private/tu3/symbols/sk83_tu3-parkgrinds.i64`, dumps `research/private/tu3/symbols/parkgrinds/run1..run15`
(scripts `parkgrinds_vt.py`, `parkgrinds_raw.py`, `parkgrinds_scan.py`, `parkgrinds_st.py`, `parkgrinds_tables.py`, `parkgrinds_name.py`,
and `parked_dump.py`). The base-XEX / TU3 identity warning of `research/RETAIL_BUILD_PIPELINE_AUDIT.md` still applies.

## What failed (the port before this branch)

- The deck viewer built its grind provider once, from `DebugViewer::map_rails()`: the map's rails plus a load-time copy of every
  live-park piece's and object's rails (`viewer/src/debug_viewer.cpp`, "only its rails join the map"). Editor commits rebuild the
  provider from that same snapshot (`dropper_live::dirty` block), so:
  - pieces / objects **placed** in the editor after the park loaded had **no grind edges** (the reported bug);
  - pieces **moved** kept their edges at the old spot, **deleted** ones kept theirs;
  - park DMOs kept their load-time edges after their bodies fell, settled or were pushed.
- The template's own pieces (Starter Full: 256 pieces + 3 objects, 3513 primitives) grind at their load positions; stock-map
  rails / ledges were never affected.

## How TU3 does it (RECOVERED unless marked)

`Sk8::Physics::GrindData::Implementation::BoxTest` **82C1EAD8** (callers include GrindManager PreUpdate 82D8A828 and
TrajectoryBoxTest 82C1F310) answers every grind query, at most 0x28 = 40 results of 48 bytes {start, end, header ptr, flags}:

1. a gate on the box (82C1EB00..), then the static asset records `dword_830846A4` (GrindData_AssetRecord 82C1ED60 /
   AssetRecord 82C1E6C0, per-asset octree) - the district's world-space rails (the port's StaticProvider, unchanged);
2. `dword_8308469C` vt+4 (set by Simulation 82858290 at 8285873C = Simulation+0xD4 +4, the living-world manager; Reset
   82857FB0 swaps it): the living-world entities. LWDynamicObjectMan's interface vtable **0x82323318**, slot +4 = **82C4C4E0**
   (the same body in LWVehicleMan's 0x82322530; IDA's name "LWVehicleMan::QueryGrindSplinesWithBoundingBox"): per entity
   - skip when |entity translation - box centre|^2 >= **225.0f** (0x822F8F68; 82C4C5D0..5F4, centre = (min + max) * 0.5);
   - for each spline in its LWGrindableObject map (DynamicObject::InitSplines 82C535C0 -> AddGrindSpline 82E10798, the
     model's tSplineData list), each 144-byte segment whose AABB (segment +0x50) through the entity matrix (entity+0xA4 +0x50..)
     overlaps the box: start = M D, end = M ((A + B) + (C + D)), header pointer; bit 31 of the flags is copied from an
     unwritten stack word (var_14C).
3. `dword_830846A0` vt+4 (= Simulation+0x120, the skate.Park **terrain manager**, set at 82858738): vtable **0x82315440**
   (stored by the TM ctor 82865898 / dtor 82865B90), slot +4 = **82868860**:
   - `cManagedOctTree::GetCollisions` on TM+0x3B64 (the committed pieces), skip ghosts (`piece+0xC0`, the held copies;
     collision_bake.md: 828671C0 walks `piece+0xC0 == 0`);
   - the model AABB (modelData +0x40 / +0x50; modelData = piece+0x90) through the piece matrix (piece +0..+0x3F) must overlap;
   - **82C1F098**(box, modelData+0x88 = the model's tSplineData, matrix, result): per segment as in 2, plus the near-vertical
     bit: |end - start| in x and z (y, w zeroed) none > 2^-16 (0x820C1E98) -> 0x80000000 (82C1F25C..F284).
   Each provider adds while the count is < 40 and returns once full.
- AABB through a matrix = `AABBoxTemplate::Transform` 8258C1E0: centre (min + max) * 0.5 (0.5 = 0x8209975C) through the rows,
  extent (max - min) * 0.5 through the absolute rows; [c - e, c + e].
- Spline identity: TU3 stores the model's tSplineHeader pointer, so every instance of a model shares its splines' identity.

So TU3 has no load-time copy: a piece's edges exist exactly while it is committed, where it is, and a DMO's where its body is.

## The port (this branch)

- `tools/deck_viewer/grind_world.{hpp,cpp}`: `PlacedSplines` and `StaticProvider::set_placed / move_object`; `query` = BoxTest
  with the two providers after the static records, under the same gate and cap. The per-segment math is done once per placement
  (the same float operations TU3 does per query; vmaddfp chains as `std::fma`, as `grind_core.cpp` does). Owners of placed
  primitives = 2^32 + (model, rail) ordinal (HOST stand-in for the header pointer; diagnostic only).
- `tools/deck_viewer/grind_owner.hpp`: `ViewerGrind::set_placed / move_object / sync_objects` (objects re-read every tick before
  PreUpdate; the set changes -> placed again).
- `tools/deck_viewer/main.cpp`: `dropper_live::placed_objects` (the open world's dropped props and the live park's DMOs, both LW
  dynamic objects in TU3) and `placed_pieces` (the live park's committed pieces; rails = the palette model's tSplineData,
  bounds = `park_session::validity_model` = RX2 0x00EB000D); `sync_park_grinds` runs at load and on every `dropper_live::dirty`
  (editor commits, DMO freezes). The open world's props moved from the old HOST merge into the static provider to the 82C4C4E0
  path too.
- `viewer/src/debug_viewer.cpp`: the live park's rails no longer join the map's rails (except with the diagnostic below).
- Diagnostics / hooks: `--host-park-grinds` (the old snapshot behaviour, for A/B); `--park-commit-test NAME,X,Y,Z,YAW,AT` commits a
  catalogue item the way the editor's `world.commit` does (`park_editor::commit_test_item`; AT = script tick with
  `--script-input`, else presented frame); an unknown NAME lists the matching recipes. Log lines `PARK_GRINDS placed ...`,
  `PARK_GRINDS newest piece / object edge ...`.

INFERRED / PROVISIONAL:
- INFERRED: the order of pieces in 82868860 (octree order) and of entities in 82C4C4E0 (hash order) is taken as the park's list
  order; it only matters with more than 40 hits.
- PROVISIONAL: 82C4C4E0's bit 31 comes from an uninitialised stack word in TU3; the port writes 0.
- HOST: a model without a readable 0x00EB000D / own collision box uses the union of its rails' segment boxes as its bounds.
- Not done: the vehicles (LWVehicleMan, same 82C4C4E0 body) have no grind splines in the port.

## Verification (hidden, Easy, `dist_startpark_full`, build-parkgrinds Release)

Scripts in `research/park_grinds/`. Command (scratch profile copy, `--spawn -110,2.07,25.02 --spawn-yaw 90 --spawn-ground`):
`--script-input park_side.txt --park-commit-test <item>,<x>,0,<z>,1.5708,100` with and without `--host-park-grinds`.
The ledge / rail is committed at script tick 100, after the park loaded, beside the riding line (0.3 m to the side, as
`trick_matrix/ledge1504_cases.txt` x_n_70_0 grinds ledge 1504 on University).

| Item (provider) | before (`--host-park-grinds`) | after |
|---|---|---|
| ca_LedgePlanter at -102,0,24.53 (terrain, 82868860) | 3513 primitives after the commit (no edges); pops into the ledge, wipeout at -102.09, 0.04, 24.79 | 3553 (+40); `GRIND tick 314: enter GrindFiftyFifty from KnownAir, point -103.397,0.750,24.780`, 5-0 at 328, off the end, rides on |
| bf_DMO_Glbl_RailLongFlatLow at -99,0,24.62 (DMO, 82C4C4E0) | ollies over, no grind | `GRIND tick 319: enter GrindFiftyFifty from KnownAir, point -103,0.509,24.647 kind 0`, 5-0 at 374; the edges follow the rail as the grind nudges it |

Logs: `private/park-grinds/`. Unit check (no game data): `skate3_grind_tests` "park grinds placed providers" (piece chord
through the rows, the vertical bit on pieces only, objects then pieces, the 15 m gate, move in place, the 40 cap).
Regression: the 37 scripts in tools/deck_viewer/scripts on University (hidden, Easy, fresh profile copy; main ff00cc1 exe vs this
branch): 37 / 37 identical tick lines and SCRIPT_DONE, all exit 0. ctest 160 / 160 (build-parkgrinds Release, all modules ON).
The editor's catalogue could not be driven by `--menu-input` in a hidden run (no item preview), hence the commit hook.
The user's OBS clips Replay 2026-11-08 12-22-49 / 12-40-55 show another game, not this bug.
