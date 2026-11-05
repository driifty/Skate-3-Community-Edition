# Object dropper (skate.Park DMO objects): retail recovery and first native slice (2026-11-04)

Game/build: Xbox 360 Skate 3, user's own retail data folder (`G:/Skate 3 recomp/data`) plus the TU3 image's string
table. The base-XEX/TU3 identity/signature warning in `PROJECT_MEMORY.md` still applies. No retail bytes are committed.
Private extraction output: ignored `private/dropper/`. Research helpers: ignored `work/dropper-extract/` (`big_extract`,
`rx2_probe`, linking `skate3_assets.lib`).

## What the retail feature is made of

| Piece | Where | Label |
|---|---|---|
| Object catalog: 119 `<mod>` entries grouped by `<comp>` (DMO_Barriers, DMO_Bins, DMO_Boxes, DMO_Misc, DMO_Rails, DMO_Ramps, DMO_Tables) | `data/content/parkassets.big` → `data/content/recipe/dynamic/dynamic_db_x946ad45d_000.xml` ("Skate Park Recipe v1.0", `type="Dynamic"`, built by `sk8build` on 11 March 2010) | RECOVERED |
| Per object: `id`, name (`bq_DMO_glbl_KickerRampMedium`; the two-letter prefix is the sort order), `lod idx=0 arenaid` = model file, `matinst/matvar` = material | same XML | RECOVERED |
| Capability fields per object: `cap.AdvanceSnap`, `AllowCollision`, `DescriptionID`, `DlcID`, `FPSCost`, `IgnoreFuser`, `IsColorizable`, `IsHidden`, `IsLogoable`, `Unlock`. Only 8 objects set any: 6 `FPSCost=11000`, `skatepark_unlock_tmobile_1` (T-Mobile manual pad), `skatepark_unlock_drpepper_3` | same XML | RECOVERED values; meaning of each flag INFERRED from the name |
| Materials: `<mat type="dynamicObject">` / `dynamicObjectAlphaTest` with `diffuse`, `normal`, `detailnormal`, `specular` (plus `transparency`) texture ids → `dynamic/texture/<id>.rx2` | same XML | RECOVERED |
| Models: 119 RX2 model arenas under `data/content/dynamic/model/dynamic/dmo_<group>/<arenaid>.rx2` (+ 4 empty `.loc` LocationTables) | `parkassets.big` | RECOVERED |
| Pack layout: `dynamic.layout` (`dlcLayout`), plus `.parts`/`.strings`/`.unlocks`/`.toc`/`.recipe`/`.txt` (memory report) companions | `parkassets.big` | RECOVERED (names); `.recipe` binary not decoded |
| Collision: every probed DMO model has one RX2 dictionary object of type `0x00080006`, a RenderWare ClusteredMesh with the same big-endian layout our world RWCM reader decodes (AABB, granularity 0.001 at +56, cluster table, triangle count at +40; e.g. KickerRampMedium: 128 triangles). Siblings `0x00080001` (0x60 bytes, identity-matrix volume header) and two `0x00080002` objects are present but not decoded | model RX2 | Layout RECOVERED (decode succeeds and the count agrees); 0x80001/0x80002 roles UNKNOWN (likely the physics volume/aggregate wrappers) |
| Static skate.Park pieces (rails, vert, plaza, street, premade, hubbas, mega, branded, teleports, spawner, ...) | `parkassets.big` `static/model/static/*`, `recipe/static/*` | RECOVERED (not used yet) |
| UI: `objectdropper.apt/.const/.geo`, `objectquickmenu.apt/.const` | `data/big/fedata.big` (also `fedynamic.big`), `data/fe/source/screens/objectdropper/` | RECOVERED |
| UI behaviour hints (APT constant names): modes `FEObjectDropperScreenMode_FreeCam/RefreshInfo/RefreshFengShui/ShowSelection/HideSelection/RefreshDuplicate`; shift buttons Duplicate / FineTune / LockAxis / Rotate; super/sub categories with tabs; size / style / colour swatch / bounce; "Feng Shui" budget bar with `ID_SKATEPARK_OBJECTLIMIT_WARNING`, smackable vs terrain bars; `ID_PHONELIST_RESET_ALL_OBJECTS`, `ID_SKATEPARK_RESET_OBJECT`, `ID_SKATEPARK_PICK_OBJECT`, `ID_SKATEPARK_ACTIVATE_GROUP_SELECTION`, `IsWorldSpawner` | APT strings | INFERRED from names; script logic not run yet |
| Controls ("GodHand"): cursor move = left stick cubed, elevate = D-pad up/down held, camera rotate = right stick cubed, zoom = D-pad right/left, object rotate = left stick with `GodHand_AdvancedModifier = LTrigger.held`; "Simple" variants use `.repeat` stepping | `data/big/miscboot.big` `data/config/input.cfg` lines 328-370 | RECOVERED |
| Executable: TU3 symbol tables only name the strings (`aGodhand*`, `aObjectdropper*`, `aIsfengshuishow`); no dropper function names were found in `private/symbol-research/sk83_tu3-resolved-names.json` | TU3 image | RECOVERED (absence of names); the placement code still needs locating through the string xrefs |
| Saves: placed objects in the open world / parks are stored in skate.Park content saves; the existing parser is `assets/include/skate3/assets/content_save.hpp` (terrain pieces / DMOs, `arena_from_saved`) | see `research/SAVE_PHOTOS_REPLAYS_PARKS.md` | Format RECOVERED there; link from saved DMO ids to catalog `mod id` not yet checked |

The DMO family name ("dynamic/movable object") matches `research/RETAIL_CODE_CURIOSITIES.md`; those world-stream DMOs in
`worlddmo.big` are a different, map-authored set.

## First native slice (this change)

- `assets/include/skate3/assets/object_dropper.hpp`, `assets/src/object_dropper.cpp`: parses the dynamic recipe at
  runtime (catalog, category, model, material → diffuse id, unlock, FPSCost), loads a model's RX2 render mesh, its DXT1
  diffuse (local Xenos tiled DXT1 decoder; BC1 3-colour rule INFERRED), and keeps the `0x00080006` ClusteredMesh bytes.
- `viewer` `DebugViewerOptions::MapObject` gains `retail` / `spawn_relative` / `anchor`; `debug_viewer.cpp` merges the
  render mesh through `merge_skate_object` and decodes the **retail** collision (`decode_rwcmset` over a one-mesh
  RWCMSET1 wrapper) into the world triangles, so the board/off-board/respawn worlds all see it. Surface words and edge
  cosines are kept as decoded (INFERRED: same surface encoding as world collision).
- `skate3_deck_viewer --drop-object NAME[,FORWARD[,RIGHT[,YAW_DEG]]]` (repeatable; name matching ignores the sort prefix,
  e.g. `KickerRampMedium`) and `--dropper-list`. `parkassets.big` is found next to `--game-data` (`<data>/content/`).

PROVISIONAL / HOST in the slice: placement is a load-time drop (offset in the spawn frame, `--spawn`/`--spawn-yaw`
honoured), the object's XZ render footprint is centred on the drop point (retail pivot not recovered; the kicker's model
origin is a corner), and a brute-force downward ray snaps it to the highest surface below. Flat face normals (packed retail
normals not decoded), one material, no normal/specular maps, no grind splines yet (`0x00EB0004` tSplineData decoder
exists only in the old Python pipeline; rails are therefore not grindable yet), no live cursor/UI, no save write.

## Verification (2026-11-04)

Build: VS 2026 CMake `work/audio-focus-build`, Release, target `skate3_deck_viewer` (fresh build, no warnings or errors).
Runs: `private/board-v4.s3deck private/University.skate --physical-skater --game-data "G:/Skate 3 recomp/data/big"
--audio-volume 0 --hidden --no-menu`, logs and PNGs in ignored `work/dropper-verify/`.

- `--dropper-list`: `DROPPER catalog 119 objects`; all categories listed.
- `--drop-object KickerRampMedium,4`: `render tris 128, retail collision tris 128`, ground hit y=74.0018; screenshot
  `kicker-spawn.png` shows the textured kicker ahead of the skater.
- Script `work/dropper-verify/ride-kicker.txt` (three pushes, `--pos-trace 10`):
  - yaw 0 (`ride-kicker-y0.log`): deck y 74.09 → 74.88 with the nose pitched up to forward.y 0.52 over ticks 110-170,
    then lands back on 74.09 at tick 200, i.e. the skater rode up and off the kicker.
  - yaw 180 (`ride-kicker-y180.log`, `kicker-blocked.png`): the skater hits the vertical back face at z ≈ -429.88 and stops
    (velocity ~0, then rolls back) — solid collision.
  - control without the object (`ride-none.log`): y stays 74.09 and the path is straight.
- All runs: `SHUTDOWN clean`, `validation_messages=0`, exit 0.

## Next steps

1. Find the dropper/GodHand code through the TU3 string xrefs (input actions, `IsFengShuiShowingWarning`) for the retail
   pivot, snap (`AdvanceSnap`), FPS/Feng-Shui budget and placement validity rules.
2. Live in-game placement: GodHand cursor/camera with the recovered `input.cfg` bindings, add/remove at runtime (needs a
   rebuildable collision world instead of the load-time merge).
3. Decode the tSplineData rails in C++ so DMO rails/ledges are grindable; decode packed normals, normal/specular maps.
4. Map `content_save.hpp` DMO records to catalog ids and load/save placed objects.
5. Run the `objectdropper.apt` screen through the existing APT renderer.

## Update (2026-11-04, second pass): LB + B menu in the open world, brightness fix

- **Menu.** LB + B now opens the existing retail `objectdropper.apt` screen (`assets::ObjectDropperScreen`, previously park-only)
  in any district. When no exported `private/menu/park_catalog.txt` exists, `PauseMenuHost::set_dropper_catalog` builds the
  catalogue at runtime from retail data: super/sub categories from `db.big` `fe_park_categories` (super flag
  `Hash_24F106C93466A143`, label `Hash_551FA5F0841F22A9`, `icon`, sort `Hash_EBF090FD5D04A1C6`: the fields
  `tools/menus/export_menu_data.py` reads; RECOVERED labels such as "Props" / "Benches and Barriers"), items from the
  dynamic recipe (`<comp>` = sub name). 1 super ("Props", dmo1), 117 items; the two career-unlock objects are left out.
  Item rows show the recipe name: no `ID_SKATEPARK_OBJECT_*` string matched (PROVISIONAL label).
- **Placement.** The editor's cursor, camera, A place / Y delete and preview are the existing park-editor code; the preview
  box now uses the retail object's bounds. Placing writes `dmo:<name> x y z yaw` to `private/parks/<map>.layout` (HOST save,
  not the retail content save) and closing the editor reloads the district in place; at load the layout's `dmo:` lines are
  merged with retail render mesh + retail ClusteredMesh collision, footprint centred on the stored cursor point.
- **Brightness bug (fixed).** Merging object vertices into the map before the native world step changed the geometry
  fingerprint of `private/<map>.s3frames`, so `NATIVE_WORLD` and `RETAIL_SKY` were silently skipped and the map fell back to
  the washed-out stand-in lighting. Retail object render merges are now deferred until after `load_retail_world_materials`.
- **Auto exposure (experimental, off by default).** `--auto-exposure` drives the world exposure from the retail
  `rendering/auto_exposure` tuning (RECOVERED: min 0.75, max 2.5, target luminance 0.25, damping 0.5) with HOST frame-readback
  metering. Its luminance units are unconfirmed (it settles at the 2.5 maximum on University), so the default stays the
  authored maximum.
- Verified (muted, hidden, `work/dropper-verify/menu2.log`, `menu-catalog.png`, `menu-after-reload.png`,
  `kicker-fixed-light.png`): menu opens via `--dropper-open-at` (test stand-in for LB + B), catalogue → item → place → close,
  reload places `ae_DMO_Glbl_BarrierPlastic` with 264 retail collision triangles; native world frames and retail sky present;
  validation 0. The test layout was deleted afterwards.
- Open: live placement without the reload, objects use the plain material path (no native world shading/lightmaps, look
  flatter/brighter than the map), off-board walking and respawn use the collision copy taken at load (fine after the reload).

## Update (2026-11-04, third pass): open-world dropper with live props

User report: the second pass was the park editor (only meant for parks), objects stayed invisible until the editor closed, and
then had no collision. Causes and fixes:

- **Open-world mode.** `objectdropper.apt` serves both tools: right after `kIsSpawner` / `SkatePark.IsWorldSpawner` its script
  uses `ID_PHONELIST_RESET_ALL_OBJECTS` and the `dropper` label (the park editor uses `editor`). The host always answered
  `IsWorldSpawner=false, AreWeInSkatePark=true`. `ParkEditModel::world_spawner` is now set outside `*Park` crossbar modes, so the
  movie shows its world-spawner HUD (Props bar only, Reset All Props, A Place / X New object / Y Delete). INFERRED from the
  constant order; the native implementation is still HOST. (`objectquickmenu.apt` is the properties panel: copy / paste /
  undo / style / colour; not used yet.)
- **No collision after the reload (root cause).** An in-place reload reuses the cached district `CollisionWorld`
  (`debug_viewer.cpp` retained_district_collision), so triangles merged into the rebuilt asset were discarded. All dropper
  collision now goes through new `CollisionWorld::set_dynamic` triangles (appended after the static ones, tested linearly by
  `query_bounds` / `debug_raycast`, no BVH rebuild), re-applied for every viewer.
- **Live props (no reload).** Placing in world-spawner mode adds the object to a per-map live list
  (`tools/deck_viewer/main.cpp` `dropper_live`): its retail render mesh goes to the new `VulkanRenderer::upload_dynamic_props`
  buffer (drawn with the map's opaque pipeline right after the map), its retail ClusteredMesh into the dynamic collision. The held
  object is previewed at the cursor the same way. All 119 objects' materials / textures are registered with the visual map at
  load (`DebugViewerOptions::dropper_palette`). Live props survive an in-place reload; they are session-only (not saved).
- **Too bright.** Objects had no lightmap, so the world shader showed raw albedo through the world tone chain at exposure 2.5.
  Dropper materials now set the HOST `SkateMaterial::host_dynamic_lit` flag → the sun + hemisphere-ambient path the skater uses.

Verified (fresh Release build, muted, hidden, `--no-controller`; logs in `work/dropper-verify/`):
- `live4.log`: LB + B stand-in → catalogue → Ramps → KickerRampMedium → A: `DROPPER live placed` at the cursor, collision probe
  15/25 downward rays hit live-prop triangles, top 0.64 m (kicker height); `live-preview.png` shows the held kicker at the cursor.
- `live8.log` (`--dropper-live-test KickerRampMedium`, same live path, then the push script): deck y 74.09 → 74.81 with the nose
  up 0.57 while climbing, airborne (state 201) peaking at 75.19, landing at tick 469 — ridden and launched with no reload.
- Validation 0 on all runs. Note for tests: the editor cursor reads the real XInput pad (use `--no-controller`), and scripted
  runs with `--menu-input` moved the cursor in one case; `--dropper-live-test` avoids that.

Open: off-board walking and respawn use collision copies taken at load (they do not see live props); props cast no shadows;
no grind splines; retail placement validity / Feng Shui budget / pivots still unrecovered; Reset All Props row not wired.

## Update (2026-11-04, fourth pass): the remaining gaps

- **Reset All Props.** Back while LB is held (the LB quick menu row) or while the dropper is open, Delete on the keyboard.
  The quick menu's object dropper / reset rows (PhoneListModel) are no longer greyed out. Verified: `rail2.log`
  "DROPPER reset all props (1)", worlds re-synced to the base 1,133,649 triangles, layout entry removed.
- **Saved.** Every place / delete / reset rewrites the `dmo:` lines of `private/parks/<map>.layout` (other lines kept); at load
  they come back as live props (once per map per process, so in-place reloads keep the live list). HOST save, not the retail
  content save.
- **Off-board walking and respawn.** When props change, the off-board `BoardWorld` (and the respawn world) is rebuilt from the
  live collision (`retail_collision_world(world.asset())`, which now includes the dynamic triangles). Cost ~440 ms per change
  on University (a hitch on place / delete; PROVISIONAL, could move to a worker thread).
- **Shadows.** Props are drawn in the shadow caster pass with the board / actor stream.
- **Grind rails.** `load_dropper_object` decodes the model's tSplineData (0x00EB0004) into native rails (RECOVERED layout, as
  TU3 GrindData::Add reads it); live props' rails are placed with `merge_skate_object` and the grind provider is rebuilt in place
  (`ViewerGrind::rebuild_provider`). Verified: RailLongFlatLow (9 m, 2 rails) adds 2 primitives (27,008 → 27,010) and both
  edges sit 0.51 m up along the rail at the right world position. **Not verified:** an actual grind on a dropped rail — the
  reference `scripts/grind_ledge.txt` planter grind also does not grind in the current build (its ollie no longer fires), so
  grinding needs its own investigation before dropped-rail grinds can be confirmed.
- Test hooks: `--dropper-live-test NAME[,DIST[,YAW]]` (spawn-relative, once per process), `--dropper-reset-at FRAME`.

## Update (2026-11-04, fifth pass): moving props

- **In the dropper.** With the cursor within 1.5 m of a placed prop it is outlined (cyan) and A picks it up
  (`ParkEditModel::pick_available` / `pick_request`; the screen goes to its manipulate state): stick moves it, left / right turn
  45°, up / down nudge 0.5 m, A places it again. Backing out (B / X / Y) puts it back where it was. HOST: the retail selection
  path (`ID_SKATEPARK_PICK_OBJECT`, highlight / group select) is not recovered. Verified (`move.log`): picked up, turned −45°,
  moved 0.5 m, placed and saved, its grind rail moved with it.
- **As the skater: hold RB.** Grabs the nearest prop within 3 m (on the board: the deck; off the board: the TU3 off-board marker
  transform) and carries it at the same offset and relative turn, snapped to the static ground under it; it is not solid
  while carried. Releasing RB makes it solid there and saves. HOST: retail has no recovered prop-drag input; RB was the user's
  request. Verified (`drag.log`, `--dropper-drag-test FROM,TO` stand-in): carried 24 m with the skater, collision removed on grab
  (base 1,133,649 triangles) and restored on release (1,133,777), new spot saved.

## Update (2026-11-04, sixth pass): retail object moving (recovered design; replaces the HOST RB carry)

The user rejected the RB carry. The retail mechanic, from the TU3 symbols, db.big and the Skate 2 Rust port of the same routine:

- **RECOVERED (TU3 names):** `Sk8::Physics::PhysState_OffBoard_Pushing::MoveObject` 82D45318; `PhysState_PhysicsGround::
  CheckForGrabbableObject` 82D39BB8; `GrabSplineQueryManager::GetDynamicObjectGrabSpline` 8275F858 /
  `ApplyForceToGrabSplineObject(Deferred)` 82760710 / 8275FF00; `GrabSpline::Init(eGrabbableObjectType, int, pegasus::tGrab*,
  Matrix44Affine, Vector3, rw::physics::Assembly)` 82585F58; `LWGrabbableObject::AddGrabSpline` 82E10160 (DMOs register through
  `LWDynamicObjectMan`'s `LWGrabbableObjectMan` interface); `Input::MoveObjectRumbleEvent` 8259D128;
  `PhysOutModule_Hud::UpdateHUDsAndObjectGrabbing` 82773788.
- **RECOVERED (data):** `physics_state_offboard_pushing/default` holds the MoveObject tuning (hash keys identical to the Skate 2
  Rust port): forward limit 3 (0x2258076B612569A9), backward 2 (0xF1C038722EC7D0C6), sideways 2.5 (0x096A4FA6489E5541), maximum
  torque 6 (0xAD327350D151B1E3), maximum force 20 (0x791421DDAF54C2D5), rotation curves 0xE4FF0185DA44CDBD / 0xBFB3BEF0BB2661C0,
  idle force curve 0x456327819B750B4E, normal tolerance 0x557FA142008FD7CE, height scale 0xFDE807D9B85A6AC2. Also
  `anim_moveobjects/default`, `rumble/move_object`, `scoring_tutorial/tutorial_moveobject`, speech 326..328 `dmo_move_*`.
- **INFERRED from the Skate 2 Rust port (MoveObject 82D923D0, verify against TU3 82D45318 before transfer):** off the board the
  skater qualifies against a grab spline authored on the object, holds it with both hands, and the stick (through the animation
  graph's MoveObjectZ / MoveObjectX / MoveObjectRot outputs) drives a vector PID on object velocity and a scalar PID on yaw rate;
  the clamped, jerk-limited, smoothed force and torque go to the object's physics assembly as a deferred ApplyForce message.
  The object is pushed physically; it is never carried.
- **Already in the C++ port:** the off-board grab scene (records, qualification CanGrabSpline 82E08DB8/82E08EE8, PlayerGrabSpline
  82D73FC0..) in `tools/deck_viewer/offboard_possession.hpp`, but its registry is created empty (`Registry::create({}, {}, {})`
  in `offboard_owner.hpp`), so nothing is grabbable.
- **Missing:** (1) the DMOs' `pegasus::tGrab` splines (RX2 section not yet identified among 0x00EB000x types); (2) a TU3
  transcription of OffBoard_Pushing (MoveObject and its state entry / exit); (3) the animation-graph MoveObject outputs;
  (4) a physics body for each DMO receiving the force / torque (no DMO body solver exists in either reference; mass and
  inertia must come from the DMO's RenderWare physics objects 0x00080001 / 0x00080002).
- The HOST RB carry is now off by default (`--host-prop-drag` restores it for comparison).

### Retail object moving: port progress (2026-11-04)

- **Stage 1 done: tGrab located and decoded (RECOVERED layout).** RX2 section 0x00EB001F in 102 of the 119 DMO models; absent
  exactly on props retail never grabs by hand (balls, vending machines, shipping containers, pylons, domino, I-beam, cracked ground,
  broken tile, garbage bag, cardboard box, miracle whip balloon). Layout: header {u32 grab count, u32 total points, u32 0, u32 ?,
  u32 record table (0x20), u32 point table, u32 approach table, u32 end}; 80-byte records {vec4 bounds min, vec4 bounds max, vec4 0,
  u32 points offset, u32 0, u32 approach offset, u32 word_60 (+0x3C), u32 0, u8 point count (+0x44), u8 0, u8 approach count,
  u8 0, …}; points vec4 w = 1 (pairs, e.g. the 9 m rail: 2 grabs × 4 points along the rail at y 0.5), approach vectors vec4 w = 0
  (the rail: (1,0,0) and (−1,0,0), one per side). This is exactly `grab_scene::Geometry {points, approach_vectors, word_60}`.
  `DropperObject::grabs` decodes it.
- **Stage 2 done: registration.** Live props are registered with the off-board grab registry (`offboard->grab_registry`, which was
  always empty) on every prop change: one `grab_scene::Object` per prop (frame = the prop's placement, object_vector_128 = its
  drop point), one `Spline` per tGrab record. Verified: RailLongFlatLow → "1 grabbable props / 2 tGrab splines", records accepted
  by `Record::from_geometry` validation. INFERRED / HOST: descriptor kind 1 for DMOs, `Dmo{0, 0, true}` provider fields, no
  physical assembly yet; the grab line sweep is still the `NoGrabWorld` stub (reports no occluder).
- **Remaining:** (3) transcribe TU3 `PhysState_OffBoard_Pushing` (entry / MoveObject 82D45318 / exit) from the TU3 image and verify
  against the Skate 2 Rust port; (4) the animation-graph MoveObjectZ / X / Rot outputs; (5) a DMO physics body (mass / inertia from
  RX2 0x00080001 / 0x00080002) that integrates ApplyForce (82760710) and feeds back the spline velocity and body position MoveObject
  reads; (6) confirm with a scripted off-board walk-up-and-push.
- **Stage 3 groundwork (2026-11-04).** TU3 listings produced with `skate3_ppc_listing` from `research/private/tu3/tu3-mapped.bin`
  into ignored `private/pushing/`: `MoveObject_82D45318.asm` (646 instructions) and the whole `PhysState_OffBoard_Pushing` class
  range 82D43B90..82D47278 (3,514 instructions: ctor 82D43B90, Reset 82D43D70, Enter 82D442D0, UpdateSpline 82D444A0,
  ComputePushNormal 82D448D8, MoveObject 82D45318, ComputeTargetHandIK 82D45D30, Start/UpdateTargetHandIKBlend 82D46218 /
  82D463D8, CalculateSkeletonPosition 82D46610; vtable 82327364, slots 2 / 5 = 82D44A10 / 82D449B8, 9..11 = 82D46FD0 / 82D46F68 /
  82D47108). RECOVERED: TU3 MoveObject loads the same attrib keys as the Skate 2 Rust port (`lis 0x2258` forward limit,
  `lis 0xF1C0` backward limit), so the Skate 2 modules are a valid structural guide when checked step by step. Port size: Skate 2
  `physical_player_pushing_{geometry,move,position}.rs` + `physical_player_offboard_pushing_{state,skeleton}.rs` ≈ 1,680 lines,
  plus the PlayerGrabSpline message route, the animation-graph MoveObject outputs and a DMO body.

## Update (2026-11-04, seventh pass): retail object moving works end to end (stages 3-6)

Walk up to a live prop off the board, hold **RB**, and push it with the left stick. Verified with a muted, hidden scripted
run (below). Code: new `tools/deck_viewer/offboard_pushing.hpp`, the `pushing_tick` hook in `tools/deck_viewer/main.cpp`
(after `fixed_tick()` in `control_tick`), and three fixes in existing code that blocked the chain.

### How the chain runs (and what was broken)

1. **Input.** RB → action-graph intent `GrabWorld` → Processed2476 bit 22 (`graph_skater.cpp`). INFERRED from the Skate 2
   action input fill (`action_graph_input_fill.rs`: `right_bumper → "GrabWorld"`); the C++ input already did this. So the
   retail grab button is RB, which is also what the user asked for originally.
2. **Ground qualification** (`grab::sync`, 82D324B0). Two bugs fixed:
   - The live-prop registration used descriptor kind 1 and no assembly. **RECOVERED:** query 82760508 mode 4 returns only
     kind-2 splines and skips objects without a ready assembly. Now kind 2, `assembly_ready`, assembly identity = object id
     (INFERRED), matching group −1 (wildcard).
   - `offboard_owner.hpp finish_ground` built the hips bone by composing the physical record pose, which is already
     world space, through `animation_to_world` again (bone ≈ 656,149,−808 for a skater at 294,74,−430). It now uses the
     animation record (`c.parts[23]`), as grab.rs specifies. Nothing could ever qualify before this fix.
3. **State 502.** The existing selector path (flag 304 → 2476 bit 21 → `OffBoardPushing`) now fires. The motion graph enters
   `Motion.OffBoard.MovingObjectNew` (`MVOBJ_HANDS_ON`, `MVOBJ_PUSH_*`).
4. **Motion graph.** It stopped at the first push tick on the unsupported condition `AngleAdjustByAnimationEndLessThan`.
   That condition is now in `animation/host` (`conditions.hpp/.cpp`) with the Skate 2 formula (82C9DB98: |wrap(blend target −
   last full angle)| / remaining frames < MaxDeltaAngle°). PROVISIONAL: the MovingObject behaviour's coefficients are not
   ported, so both angles stay 0 and the result is just "MaxDeltaAngle > 0". After the graph stopped, `checkpoint_stance()`
   dereferenced the dropped skater and crashed; `GraphSkater::checkpoint_stance` / `request_checkpoint_stance` now check it.
5. **Pushing** (`offboard_pushing::State`). Enter uses the descriptor qualified on the last BipedGround tick; the shared
   Ground Enter clears 152/156. Each tick: UpdateSpline, MoveObject, the DMO body, the skater follow, the registry frame
   update, and the continue decision. Pushing's Fill publishes `grab_object` as 304. The hook also writes
   `publication.offboard.flag_304` because this tick's Fill has already run.
6. **Exit** (selector back to 500): Freeze (body velocities zeroed), prop solid again, layout saved.

### Labels

- **RECOVERED (TU3 / db.big):** every tuning value (`Tuning::load`: limits 3 / 2 / 2.5, force 20, torque 6, tolerance 0.1,
  height scale 0, correction strength 0, skeleton distance 0.7, max skeleton speed 8, PID {20, 0, 40, 0.1} for both
  controllers, the curves for mass→force scale, tensor→torque scale, tensor→max rotation, rotation from push, rotation
  speed, idle force and skeleton movement, end exclusion 0.25 from `physics_state_offboard`). The TU3 MoveObject listing loads
  the attribute keys in the same order as the Skate 2 port. The correction-strength key (0xD982..) is absent in TU3, and its
  value is 0 anyway.
- **INFERRED (Skate 2 port 82D923D0 structure, checked against the TU3 load order):** the MoveObject maths order (vector
  PID P+I then D with an accumulating output; scalar PID D+I then P; the push-from-turn fnmsubs; the large/small-turn normal
  latch; the idle fade; the jerk limit; the smoothing; feeding the force back into the PID output). Also the Reset field set,
  UpdateSpline's swap/grip clamp and ComputePushNormal.
- **PROVISIONAL (host):**
  - Input cvars use their Skate 2 initial values (ForceSmoothing 0.1, PushFromTurn −0.25, MaxJerk 4).
  - Controls: left stick Y = MoveObjectZ, −X = MoveObjectRot, X = 0 (the anim_moveobjects graph node is not transcribed).
  - Hips = the Biped frame.
  - The continue test is "RB held and grip within 2.5 m" (stands in for IsSplineGrabbable / 8CC bit 24).
  - The skeleton follow keeps only the anchor term of CalculateSkeletonPosition, applied to the Biped controller's frame_0 /
    published 64 / Ground 80.
  - The DMO body: mass = render-bounds volume × 20 kg/m³ clamped to 5..200 kg, box inertia, planar Euler integration of
    force and Y torque, Y snapped to the static ground.
  - **Mass is not in the model's 0x00080001 / 0x00080002.** Decoded with the new `skate3_attrib_field_probe --dmo
    PARKASSETS NAME` mode, those are the RW collision Volume (96 bytes, type 6) and AggregateVolume (child box volumes).
    `livingworld_dynamicobject_characteristics` has only one generic collection.
  - CalculateCollisionResponse, the emergency exit, hand IK and the crouch are not ported.

### Verification (2026-11-04)

Command: `skate3_deck_viewer private/board-v4.s3deck private/University.skate --physical-skater --game-data
"G:/Skate 3 recomp/data/big" --audio-volume 0 --hidden --no-menu --no-controller --frames 30 --dropper-live-test
RailLongFlatLow,3,90 --script-input work/push-verify/push.txt`. Script steps: Y to step off, walk with RB held, push,
push and turn, release. `--dropper-live-test` now also places the prop and builds the grab registry before a
`--script-input` run. Log: `work/push-verify/push-final.log`.

- Ground qualifies at tick 258. `500 BipedGround -> 502 OffBoardPushing | MVOBJ_HANDS_ON`, then `PUSHING enter`: mass
  92.1 kg (PROVISIONAL), tensor 629.6, force scale 0.997, torque scale 0.468, max rot 0.886.
- Stick forward: force +19.95 N (clamped at the maximum), body speed 0 → 0.81 m/s. Stick released: braking −19.95 N. Turn
  input: torque −2.81 (6 × 0.468).
- The skater follows: 0.75 m behind the prop the whole push (prop z −429.60 → −427.65, skater −431.49 → −428.57).
- `PUSHING let go tick 601: GrabWorld released` → 500. `PUSHING exit: moved 1.95 m, turned −0.49°`. Collision rebuilt, saved.
- `GRAPH_SKATER summary: ... diagnostics=0`, `SHUTDOWN clean ... validation_messages=0`. The user's
  `private/parks/University.layout` was backed up (`work/push-verify/University.layout.user-backup`) and restored
  byte-identical.
- Not checked visually (hidden run). The 9 m rail turns very slowly with the provisional inertia.

### Diagnostics

`SKATE3_PUSH_TRACE=1` prints `PUSH_TRACE` (Ground grab chain every 5 ticks from tick 200) and `GRAB_QUALIFY` (the
qualification inputs: endpoints, approach, bone, box, local point).

### Next

1. Port the MovingObject motion behaviour (82CA3A30 Update / 82CB3B40 Begin, coefficients, `anim_obj_mov_*` / force / crouch
   PhysOut fields from Pushing's Fill). This makes the angle condition and the push blend real.
2. Transcribe ComputeTargetHandIK, the hand IK blend and the full CalculateSkeletonPosition from the TU3 listing.
3. Find the DMO body's real mass / inertia (the rw::physics assembly built at DMO spawn: trace `LWDynamicObjectMan` creation).
4. Read the TU3 cvar initializers for kMOVOBJ_ForceSmoothing / kPushFromTurnScalar / kMaxJerkPerFrame.
5. Body-vs-world collision for the pushed prop (it currently slides through static geometry).
