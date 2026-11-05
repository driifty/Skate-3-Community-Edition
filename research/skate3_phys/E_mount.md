# E: OFF-BOARD -> ON-BOARD transitions (getting back on the board): S2 wiring vs our C++

Read-only research. Nothing edited, built or run. Evidence: S2 source (`S2g` = `skate 2 rust rewrite\crates\skate2-core\src\physics\modes\skate3\physics`,
`S2c` = `skate 2 rust rewrite\vendor\skate3-engine\crates\skate-core\src`), R (same code, no relevant difference in these files: statement diff of
player_state/{transition,selection,pre_state,post_input}, ground_phase, air_phase, landing_on_deck, biped_air is path renames + trace only), our C++
(`cpp` = `skate3-phys\tools\deck_viewer`), the baseline logs (`reg\base\offboard_*.log`) and the TU3 pad recordings in
`Skate3Recomp-Windows\Mods\TU3Trace\recordings\*.trace.tsv` (column `phys` = state per tick; I used them as ground truth).

## 0. Verdict first

1. The Enter / Exit / SetPhysicsState / selection wiring of all four transitions is a faithful port. I found no missing Enter/Exit side effect, no wrong order
   inside SetPhysicsState, no wrong selector bit, in the standing-mount, air-mount and landing-on-deck code (list of what I checked is in section 6, so nobody redoes it).
   The standing-mount STATE SEQUENCE is tick-for-tick identical to TU3: TU3 `143423` rows 349..362 = `200 x1, 201 x7, 100 x1, 103 x1, 100 x1, 103 x2, 100`;
   ours `offboard_drop_pickup.log` ticks 419..432 = the same run lengths (1, 7, 1, 1, 1, 2). The 100/103/100/103 flapping after a mount is therefore NOT a bug, TU3 does it.
2. What is wrong or unverified is in the places the scripts do not reach, and in two architectural orders the port still keeps from the pre-S2 days:
   * **Every mount script mounts at rest (<= 1.9 m/s). TU3's recordings show that most real mounts are RUN-mounts.** Of 20 recorded `500 -> 200` mounts, 11 happen at
     6.7..9.8 m/s horizontal COM speed with the board pulled in at 9..22 m/s (table in 2.E1). Nothing in `scripts/` covers it, and no TU3 recording contains a 503 at all.
   * The marker return into the off-board family (known B1/B2) is the one place with a proven visible bug (500 requests 18 -> 300). S2's fix is small and local.
   * Landing ticks (201/200/103/503 -> 100) do not re-derive the skeleton heading and run the root update against the previous state's reckoning (documented OPEN in HANDOFF).
     Every mount ends with such a tick, four times with the 103/100 flapping.
3. Nothing S2 changed relative to R touches mount wiring except B1/B2 (marker target), A2 (air-trajectory batch latency), A6 (already ported in `src/deck_lab.cpp:236..239`, my grep
   shows the port is ahead of the earlier report) and A7 (collision-plane override bit, off-board only, not ported).

## 1. Summary table (most likely to cause visible bugs first)

| id | transition | divergence (ours vs S2/TU3) | symptom | fix (where) | confidence |
|----|-----------|------------------------------|---------|-------------|------------|
| E1 | marker / location return INTO off-board, then 500 | B1+B2: no sticky `manual_on_board` target (graph runs the riding family on the two 100 ticks), 500 Enter reads stale riding Processed608 + `com_frame`, no standing physical-pose reset | proven: `702 -> 100 -> 500 -> 300` on the 3rd tick, "500 requests 18 ... pose error 1.0379"; the "explode / bug the character out" | `main.cpp` marker/location block + `offboard_owner.hpp:603 enter_ground` + biped update (details in 3.E1) | high |
| E2 | all mounts end `2xx -> 100` (and 103 -> 100, 503 -> 100) | the landing tick keeps the previous state's root: no heading re-derive (`initialize_heading`), and `update_roots` uses the graph tick's reckoning of the PREVIOUS state instead of Ground Update's reckoning (82D8C8F0) | a one-tick yaw/pose snap at touchdown, repeated at each 103 -> 100 flap; unverified magnitude | move the ground reckoning after selection, then drop the exception at `main.cpp:3624..3628`; test with the new run-mount script | medium |
| E3 | mount while RUNNING (the common case) | untested path: no script, no comparison. Speed-dependent code: PhysicsAir Enter COM seed (`velocity.y*0.65, <=3.0`), board pulled at 9..51 m/s then LetGo at 500 -> 200, 201 for 17+ ticks, landing at 9 m/s | unknown; this is where I would look first for "very buggy" | add `scripts/offboard_run_mount.txt` and diff against TU3 (section 2.E3) | medium that a bug exists, low where |
| E4 | air mount 501 -> 200 -> 201 -> 100 landing | after the hand-back the port lands tail-first: `offboard_air_mount.log` ticks 256..263 `wheels 1111,1001,0001,0100,0101,0001,0001,0011`, pitch 0.4 -> 3.5 deg, speed 5.3 -> 3.3 m/s in 2 ticks, `B_LAND_SKETCH` | "snowboard", scraping landing | not a wiring bug found; same cause class as HANDOFF 45 spread-eagle hold drift; see 3.T3 | low |
| E5 | 500 -> 503 (jump onto the board), 503 -> 100 | no script and no TU3 recording of 501 -> 503 -> 100 (only the hippy 100 -> 503 -> 100 replay vs the Rust reference). 503 -> 100 root also uses 503's reckoning (E2) | unknown | script: jump (X) beside a rolling board; compare with Rust reference, there is no TU3 truth | low |
| E6 | OB_* attribute subset in `graph_skater.cpp:1321` is `a.kind == 0` only | S2 `process_attributes.rs:26` dispatches every kind != 3 (kinds 0, 1 and 2 = scalar, vector, curve). A flag authored as kind 1/2 is dropped by the port | would silently lose a mount flag (IsGroundMount, BipedBoardOnGround, DoLandOnBoard, OB_Mounting) | change to `a.kind != 3`, add a one-off count of non-zero-kind OB_* attributes in the stock clips | low-medium |
| E7 | PhysicsAir Update 82D91660 `UpdateAirCollision` (skeleton collision request 7 <-> 6 on ascent change) | not ported at all (HANDOFF 45 calls it minor) | skeleton legs may stay in the wrong collision policy for 200 ticks after a run-mount jump | port `SkeletonControllerState::update_air` (S2 `skeleton_controller.rs`) in the PhysicsAir case at `main.cpp:3947`, keep `flag_18` per Enter | low |
| E8 | A2: air-trajectory batch can only complete on a later tick (S2 `air_trajectory/mod.rs` `submitted_tick`) | ours completes in the launch tick (`launch` then `update` back to back, `main.cpp:2441`) | shifts the 200 -> 201 / KnownAir clock by <= 1 tick; may explain 74 vs 60 tick air times | port, then re-run the HANDOFF 44/45 replays | low |
| E9 | order: `state_timer_1344 += dt` | S2 `frame.rs`: timer then possession update; ours `main.cpp:4136` possession then timer (4150). `observe` reads no timer | none | none needed | n/a |
| E10 | `offboard_owner.hpp:880` sync_grab bone | HOST: physical record hips; S2 `biped_ground/services.rs sync_grab` uses the animated record pose[23] | none without grab objects (the viewer registers none) | switch to `(*c.parts)[23]` when grab objects exist | n/a |

## 2. Evidence the summary leans on

### E3 / the coverage gap (the strongest finding)
TU3 recordings, every `500 -> 200` (script `mount_speed.py`, speeds from the `speed`, `com_vx/vz` columns on the first 200 tick):

| recording | tick | board speed | COM horiz speed | kind |
|---|---|---|---|---|
| 143423 | 349 / 987 / 4931 | 1.05..1.08 | 1.05 | stand |
| 190843 | 6197 / 6823 | 1.64 / 1.07 | 1.75 / 1.05 | stand |
| 182033 | 2454 / 3530 | 4.14 / 1.68 | 1.92 / 1.76 | stand/walk |
| 181930 | 3381 | 12.57 | 8.95 | RUN |
| 182128 | 1213, 1818, 2921, 8639, 22601, 23498, 30313, 35578, 37501 | 9.1..22.3 | 7.5..9.7 | RUN |
| 193629 | 459 | 13.30 | 8.86 | RUN |
| 182033 | 2646 / 3086 / 3290 | 13.4 / 22.0 / 8.1 | 9.8 / 9.2 / 6.7 | RUN |

Our scripts: `offboard_walk_remount` (stick released, RunToStand, then Y), `offboard_throw_mount` (`left 0 1 60`, stop, Y at tick 260), `offboard_drop_pickup` (stop, Y),
`offboard_jump` (Y after the jumps), all mount at 0.95..1.9 m/s. A run-mount never executes.

TU3 reference for a run-mount (193629 rows 440..540): Y at 450 (board on the ground, `board_8384` 0x80000000 = released), retrieval pulls the board 6 -> 17.7 -> 51.9 m/s (rows 450..454), hold
(`board_8384` 0x40000000, row 458), `500 -> 200` at 459 (LetGo again: 0x80000000), `201` rows 460..476 (17 ticks, COM 8.6 m/s, `proc_2480` 00080004/00080204/00080404/00080604), `100` at 478 with
`wo_count` 0 (no wipeout at 8.7 m/s touchdown), then `103/100` flapping 498..502 and a second `201` at 504 (the user ollied). Reuse these rows as the compare target for a new
`offboard_run_mount.txt` (`0 hold Y 6`, `100 left 0 1 200`, `hold Y 6` at ~190 while the stick stays held).

### Symptom ties from our logs
* `offboard_walk_remount.log` 270..280: `500->200 (270) ->201 (271) ->100 (278) ->103 (279) ->100 (280, BTREE_RIDING)`: matches TU3's pattern; riding resumes 2 ticks after touchdown (TU3 stand-mount: ~21 ticks of 100/103 until the clip ends, but different clip, FromWalk).
* `offboard_air_mount.log` 239..256: `501->200 (239) ->201 (240) ->100 (256)` and the E4 scraping landing.
* None of the 37 baseline logs shows a wipeout on any mount; the bugs are not "bail on mount" in the covered cases.

## 3. Transition by transition (S2 tick order, TU3 addresses, our path)

Common S2 tick (`S2g\frame.rs`): `consume_selector` (82DB3C78) -> clear forces -> start wheel / foot queries -> **graphs** (`animation_phase::advance`) -> `input_phase::advance` (ProcessInput 82DB4048, may teleport) ->
finish wheel queries, grab `execute_queries` -> `post_input_and_select` (PostInput 82DB5588 incl. trajectory selector 82D68800, then CalcSuggestedState 82D8ADE8, then `transition::set` = SetPhysicsState 82DB8540) ->
`pre_state` (PreState 82DB6050/60EC: state count++, predicted board 82D2D860, `support_failed` reset, grab `sync` 82D74270) -> the selected state's Update -> `state_timer += dt` ->
`board_manager::runtime::update` (82DB6150, only while `system_on_452`) -> solve -> `finish_skater` -> `player_state::publish`.
Ours: `main.cpp` `fixed_tick` (consume_selector `:4553`, graphs `:4584`), `game_owner_tick` (ProcessInput `:3101..3510`, selection `:3592..3640`, updates `:3780..4130`, possession `:4136`, timer `:4150`, post `:4640..4790`). Same order except the two exceptions in E2.

SetPhysicsState 82DB8540 in S2 (`S2c\player\lifecycle.rs`): (1) controller branch first: requested not in 500..502 -> StopController 82D75EA0 (LetGo 82D75440 when 448 != 0, 448 = 0, 452 = false); requested in 500..502 and
452 off -> `word_444 = 0`, 2480 bit 7|8 ? LetGo (448 = 2) : Hold 82D75370 (448 = 1), 452 = true; (2) Player1312 = 0, Player1344 = 0, 2664 = 0, 2564 = 0; (3) publish 2504/2508/2512/2516/2520/2500; (4) old Exit; (5) new Enter.
Ours: `main.cpp:2766..2987 set_state`: `obo::set_physics_state` (controller branch, `offboard_owner.hpp:566`) first, timers/2504/2516 `:2774..2776`, Exit `:2790..2825`, Enter switch `:2830..2920`. Equal.

### T1 Standing mount (500 -> 200 -> 201 -> 100), TU3 143423 rows 330..362 as the picture

| tick | S2 / TU3 | ours |
|---|---|---|
| Y .. T-1 (rows 330..348) | state 500; graph plays `Mount.Ground.IntoMount`; 448 = 1 (held) or retrieval 4 (board pulled to the hand); `proc_2480` 0x80000 (OB_Mounting); 2476 0x8000 (OB_Traj) still set; BipedGround Update every tick (`biped_ground.rs update`) incl. `ground_board::update_possession` (82D31D1C: 2484 bit 0 -> 448 = 5/1) | `update_ground` `offboard_owner.hpp:767`, `ground_board::update_possession` call `:808..817`; scripts 270-10..270 |
| T (349) selection | `select_biped_or_plant`: not wipeout, 2484 bit 16 clear, 2476 0x200000 clear, 2476 0x8000 clear AND 2480 0x40000 clear -> `!2484&1 && !2488&0x10000000 && !2488&0x80000000` -> **PhysicsAir 200**; (BipedBoardOnGround / IsGroundMount / OB_DropIn would give PhysicsGround 100; never seen in TU3) | `state_selector.hpp:411..417` identical |
| T SetPhysicsState | Stop -> LetGo: `released_board` (8384 bit 7, angular drag 0x416fffff, group 7, SkateboardFriction on all volumes), 448 = 0; Exit 82D30CC0 (`offboard_contact.reset_history`, `biped_ground.geometry.reset`) | `obo::set_physics_state` -> `exit_ground` `offboard_owner.hpp:630` |
| T PhysicsAir Enter 82D34388 | `skeleton_controller.flag_18 = true; request(7); foot_ik.enable_feet; request(6); hook angular only; footplant reset`; `use_com = prev not in {100,103,201}`; seed COM trajectory with Processed592 / 608, `y = min(y*0.65, 3)` when prev == 500, `CalcVelFromJump` when 2576 < 12; `initialize_heading = true` | `main.cpp:2871..2881`; `air_trajectory.cpp:1339` (the 0.65); heading flag `:2874..2876`; request 7 then 6 `:2878..2880` |
| T first 200 Update (82D346C0) | `update_air` (82D91660), selector launch (COM helper 82D34570: start y -0.65, board y -0.8, 5 trajectories, cone x0.4), update, landing normal, air reckoning, **COM integrate one step -> `update_known_air` (82BDE600) at that position**, apply_board fast, every board body := TargetPositionWithVelocity, `finish_known_air`, `general_update`, `board::advance` (steering 82C040F0(0)) | `main.cpp:3947..3982`; E7 = missing `update_air`; the early root update is skipped for this tick by `main.cpp:3616..3617` (FIX D) |
| T+1..T+7 | 200 -> **201** when 2468 bit 10 (selector valid); KnownAir Enter 82D352D0 (request 7); KnownAir Update with `update_known_air` each tick | `:2910..2918`, `:3640..3690`; sequence matches TU3 exactly |
| T+8 (357) | 201 -> 100 (`!2472&0x8000 && !2472&0x4000`, else 103); KnownAir Exit 82D35920 (RestoreVelocity because next == 100, selector reset); PhysicsGround Enter 82D37538: **SetStandard first** (group 4, standard materials, 8384 bit 7 cleared), feet on, request 6, spin reset, entry angular velocity, manual enter, `landing wobble` from category 200, force from 503 | `ground_enter` `main.cpp:2236..2275`, standard board `:2244`, Exit `:2778..2789` |
| T+8.. | 100/103 flapping while `IsSkateboardAnimated` 82BDC6C8 holds; 100 Update `update_ground_reckoning` -> `ground_phase::advance` -> `input_phase::update_ground` (heading re-derive, E2) | `main.cpp:3785`, E2 |

Board in hand vs on the ground: same machinery. TU3 with the board on the ground (193629 row 440, 8384 = 0x80000000): Y -> retrieval (448 = 4, board pulled 6 -> 52 m/s), Hold at arrival (0x40000000, row 458), then the same 500 -> 200 LetGo. Ours `offboard_possession.hpp` is the bit-exact kernel; `offboard_throw_mount` / `offboard_drop_pickup` log `holds 2, let-gos 2` as S2 would. No divergence found; speed variant is E3.

### T2 Landing on the deck from the air (501 -> 503 -> 100)

S2: BipedAir (500..503 group `select_biped_or_plant`): `!2480&0x10` false (DoLandOnBoard set) -> **LandingOnDeck 503**; 503 -> PhysicsGround when 2476 bit 16 (OffBoard 315 near deck), -> BipedAir when 2476 bit 7, wipeout -> 300.
SetPhysicsState(503): 503 is outside the 500..502 range, so the controller branch runs **StopController** (LetGo if 448 != 0). Enter 82D4D418 (`landing_on_deck.rs enter`): request(6); `landing_state.enter` on the SAME LandingDeck manager that BipedAir used (hippy strength from 2480 bit 12, TrickHeight); `clear_ik`; `disable_animation`; **`standard_board`** (SetStandard at 503 Enter, so the board is already standard when we land on it); hippy: `trigger_wobble(false, ..)`.
Update 82D4D838: manager update, `align`, `skeleton::update` (82BDE428: skate root + COM lift on the OLD root, new root from manager position + applied spin), accurate time-to-land and IK offset, near-deck wobble `trigger_wobble(true, ..)` when `time < 0.016`, IK gate `unadjusted_board.Z.z.abs() >= 0.97` and `2484&2 == 0 && time < 0.2`.
Exit 82D4D830: `landing_deck.reset()`. Post 82D4DF08: manager sync; `!can_land` -> request 24; `dangerous` -> 27; air collision check.
503 -> 100: PhysicsGround Enter with `state_2504 == 503` adds `AddSkateboardForce` type 19 (`motion::landing_on_deck_force`: (608 - 400) minus its part along 544, x LandingOnDeckEffectScalar, x mass, x 1/(1/60), at (0, LandingOnDeckOffset, 0)).

Ours: Enter `offboard_owner.hpp:1046..1056` (request 6, kernel `enter`, `disable_animation`, `standard_board`, wobble returned to `main.cpp:2902`), Update `:1066..1100` + `finish_landing :1101`, Exit `:1058`, Post `:1111`, force `main.cpp:2262..2272` (checked multiplication order: commutative, identical), root update after the transition `main.cpp:3616` with `ground=true`.
Divergences: none in the kernels. E2 applies (the 503 -> 100 root update uses `out.reckoning_system` = 503's reckoning `up = root[1], forward = root[2], blend 0.5`, `offboard_owner.hpp:953`, while S2 runs `update_ground_reckoning` first). **No script and no TU3 data cover 501 -> 503 (E5).**

### T3 Air-mount hand-back (501 -> 200 -> 201 -> 100), the speed-glitch path
Fully worked in HANDOFF (45); S2 behaves identically to R on it. Recap for the record, all present in ours: 501 -> 200 selection (`select_biped_or_plant` BipedAir: 2480 bit 4 clear, 2484 bit 16 (OffBoard 328) SET, and neither 2476 0x8000 nor 0x80 set; if 2484 bit 16 is clear it goes to BipedGround 500 instead); Stop/LetGo; PhysicsAir Enter sets `initialize_heading` (prev 501 is outside {100,103,201}), and FIX D makes the first Update's `update_known_air_roots` take the heading from the Biped root x inverse reckoning (`skeleton_root.hpp:151..157`) without a prior 82BE0318 update (`main.cpp:3616..3617`); first PhysicsAir tick on the COM trajectory (`update_known_air` -> every board body velocity to the COM-trajectory board target = the 47 m/s glitch); 2468 bit 14 (FIX A) keeps later PhysicsAir ticks off the COM trajectory once the board touches; PreState board frame (FIX C, `skeleton_root.hpp:174..189`); hand-back leg contact (request 7 / 6 policy so legs do not touch the held deck, `main.cpp:2878`).
Remaining known gaps from HANDOFF 45 plus mine: the spread-eagle hold drift (ChannelBlend::Eval 82B965D8 base-then-channel order, frozen channel attributes), E7, E8, E2. The landing after the air mount is E4.

### T4 Throw / drop / pick-up then mount
S2 controller states (448): 0 stopped, 1 held, 2 free (LetGo, throw bit word_444 = 8 -> eight UpdateFreeBoard torque applications), 3 hiding (beyond MaxDistance 30 m), 4 returning/retrieving, 5 put on the ground by the animation (`ground_board::update_possession`, 2484 bit 0). 82DB6150 `update` runs after the state Update every tick while 452 is on; `Transition` in `board_manager.rs` merges only the throw countdown back (`finish`).
Ours: kernels `offboard_possession.hpp`, glue `offboard_owner.hpp:874..903 update_possession`, `main.cpp:4136`; scripts `offboard_throw_mount`, `offboard_drop_pickup` log `holds 2, let-gos 2`, controller `448 0 system 0` at the end, as S2. `pushing_enter` (502) is not ported and unreachable (nothing sets 2476 bit 21), irrelevant here.
The mount after any of these is T1 with the retrieval in front of it.

## 4. E1 detail: marker / location return into the off-board family (how B1/B2 interact with the transitions)

S2 chain (all already named in the earlier pass; only the interaction is new):
* `teleport_state.rs request_manual(on_board = false)` stores `manual_on_board`; `finish_manual_reset` (called last in `publication.rs:283`) clears it only when a 5xx state has been PUBLISHED (target `off board`) or a non-5xx state (target `on board`).
* While set, `animation_phase.rs:34` and `controls.rs:85` select `graph_offboard = !on_board`, i.e. the Motion graph and the input remap use the biped family during `702` and the two `100` ticks.
* `biped_ground.rs:205..243` (Enter): `manual_on_board() == Some(false)` -> `offboard_reset_pose_pending = true`, `animated_skeleton.motion.velocity_world = 0`, `Processed608 = 0`; Ground placement seeded with `body_position_15872 = compose_affine(frame, drive_frames[23])[3]` instead of `com_frame[3]`.
* `offboard/skeleton_ground.rs:67`: before `general_update`, `reset_physical_pose` (82BE2798 on the standing drive frames: parts, rates, record, COM publication, `pose_errors.reset_history`).

Interaction with the mount transitions:
1. The same 702 -> 100 -> 500 route is used by the bail respawn off-board, the Challenge Map locations (`main.cpp location_teleport :5245`) and district arrival. They all end in a BipedGround Enter with `state_2504 == 100`.
   `enter_feet` (S2 `services.rs:12`, ours `offboard_possession.hpp:640`) correctly resets the feet because prev not in 500/501/502.
2. Because the graph is still in the riding family on those 100 ticks, `FilteredState` is category 1 (`graph_skater.cpp:105`, `case 100`), `must_change` (`graph_skater.cpp:101`, "previous == 702") fires, and the riding pose is what `reset_skater_to_animation` (`main.cpp:3567`) puts on the physical skater; the Biped drives then target the standing pose, so the physical skater is ~1 m off its drive targets and Biped post-check reason 18 (pose error) fires (the logged 1.0379). With the S2 family override the reset pose IS the standing pose.
3. The stale velocity: `offboard_owner.hpp:614 in.processed_velocity_608 = p.velocity_608` (riding COM velocity after the reset, ~5.6 m/s) and `:621 body_position_15872 = o.com_lift.com_frame[3]`.

Fix in our code (all HOST glue, no kernel change):
* `main.cpp` marker block (`marker_step :5188..5230`) and `location_teleport :5245`: store `manual_on_board = !offboard` next to `teleport_reply_pending`; clear it where `publication` is built each tick with S2's rule (`state != 702 && (category(state)==500) != on_board`).
* Pass it to the graph tick as the family override (the `phase` argument at `main.cpp:4213`, `air==Air::biped` when the target is off-board; `graph_skater.cpp` category mapping for the Motion input remap).
* `offboard_owner.hpp enter_ground :603..628`: when the flag says off-board, `in.processed_velocity_608 = {}` and `in.body_position_15872 = compose_affine(effective_192/frame, drive_frames[23])[3]`; zero the animated velocity (`offboard_p.skeleton_motion_velocity`), and set `offboard_reset_pose_pending`.
* In the BipedGround update (`main.cpp:3999..4020`), before `actor.update_animation(drives,...)`, call the existing `reset_skater_to_animation` with `drives` (standing drive frames) when the flag is set, then clear it, and reset the pose-error history in the wipeout owner (`wpo` pose errors) like `owners.pose_errors.reset_history()`.
Confidence high (this is S2's own fix for the exact symptom; the comment in `biped_ground.rs:205` says "entered with it, the biped set off at about 5.6 m/s").

## 5. E2 detail: landing tick root and reckoning

S2: `PhysicsGround` Update (`frame.rs:196..222`): `update_ground_reckoning` (82D8C8F0, new state's ground reckoning) -> `ground_phase::advance` -> `input_phase::update_ground` -> `animated_skeleton.prepare_ground` which sets `roots.initialize_heading = true` ("82BDF550, on every Ground update", `animated_skeleton.rs:225`) and `update_roots`. Only 82BDF530 (ground) and 82BDDA10 (animated, keeps the heading) call 82BE0318.
Ours: root update is done in ProcessInput keyed on the state BEFORE selection (`main.cpp:3356..3359`), redone only for ground -> non-ground (`:3624..3628`). For air/103/503/500 -> 100 the early update runs with `roots_ground == false` (no re-derive) against the graph tick's reckoning of the previous state, and the next tick re-derives. HANDOFF line 2570 (`OPEN (landing half)`) already states why: the reckoning is computed in the graph tick before the selection; re-deriving against the stale air reckoning put the root ~120 deg off in the first-line tail-grab landing (pose error 1.32).
For mounts: the kept air root is "within a few degrees" for ordinary landings per that note (0.9..3 deg), but a mount's landing happens under `Mount.Ground.IntoMount` where the animated board moves under the feet, and then 103 <-> 100 flips four times, each 103 -> 100 flip is again a "landing" without re-derive.
Fix: compute the ground reckoning after the selection (move `update_ground_reckoning` out of the graph tick, as S2 `frame.rs:196`), feed it to `update_roots` for the selected state, then delete the exception comment at `main.cpp:3624`. Verify with the new run-mount script plus the tail-grab case that failed before.
Confidence medium: the mechanism is certain from both sources, the magnitude on a mount is not measured.

## 6. What I verified is equal (do not chase)

* Selector: `state_selector.hpp:411..451` vs `selector/offboard.rs` (500 -> 100/200 gate on 2484 bit 0, 2488 bits 28/31; 501 -> 503 on 2480 bit 4; 503 -> 100 on 2476 bit 16; 503 -> 501 on bit 7; 500 -> 501 on 2484 bit 16; 501 -> 200 requires 2484 bit 16 set, neither 2476 0x8000/0x80).
* Attribute -> flag mapping (`graph_skater.cpp:1286..1385`) vs `extended_attributes.rs` (every OB_* flag/bit matches; only the `kind` filter differs, E6).
* ProcessInput off-board flag merges (`main.cpp:3209..3228`) vs `publication.rs` (2476 bits 6/5/4/21/17/16/8, 2480 bit 15/1/3, 2484 bit 23/16/1/31/24, 2488 bit 24 all present).
* SetPhysicsState order and the controller branch; `prepare_skateboard_controller` ported kernel; BipedGround Enter/Exit; BipedAir Enter/Exit; 503 Enter/Exit; PhysicsAir Enter (incl. 0.65 vertical scale, heading flag, requests 7/6); KnownAir Exit RestoreVelocity (next == 100 only, S2 `lifecycle.rs:65`); PhysicsGround Enter (SetStandard first, 503 force, landing wobble).
* Possession update after the state Update and before the solve (`main.cpp:4136`); hand drives; LetGo/Hold counts in the logs.
* Teleport reset sequence (`teleport_player_state :3027..3067` vs `input_teleport.rs reset_player` + `frame.rs` teleported branch): equal, including controller reset, standard board and ragdoll `restore_normal`.
* A6 (per-part world culling) is ALREADY ported: `src/deck_lab.cpp:236..239`, `:257`.

## 7. Suggested next steps (cheapest first)
1. Implement E1 (S2's fix, ~40 lines of glue) and re-run the University marker returns (HANDOFF "Marker return" script set): the expected result is `702 -> 100 x2 -> 500` standing, no 300.
2. Add `scripts/offboard_run_mount.txt` (run, `hold Y` with the stick held) and diff its state sequence, COM speed, board 8384 and `proc_2480` against TU3 193629 rows 450..480 / 182033 rows 2640..2680. This both validates T1 at speed and measures E2.
3. Add a 501 -> 503 -> 100 script (jump beside a rolling board) and compare with the Rust reference only (no TU3 truth exists).
4. E6 (one-token change plus a count), E7, E8 as clean-ups once 1-2 give a baseline.
