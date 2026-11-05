# Grinds: C++ (deck_viewer) vs Skate 2 port's Skate 3 game layer (S2) / R (skate3 recomp)

Read-only research. Nothing was built, run, or edited.

Paths (abbreviated):
- `S2/` = `M:\Skate 3 Modding and saves\Native build\skate 2 rust rewrite\crates\skate2-core\src\physics\modes\skate3\physics\`
- `V/`  = `M:\Skate 3 Modding and saves\Native build\skate 2 rust rewrite\vendor\skate3-engine\crates\skate-core\src\`
- `C/`  = `M:\Skate 3 Modding and saves\Native build\skate3-phys\tools\deck_viewer\`

Method: I read S2's grind runtime (`grind/*`, `player_input/grind*`, `player_state/{post_input,transition,publication,selection}.rs`, `frame.rs`, `ground_phase.rs`, `ground_runtime/*`, `animation_grind.rs`, `grind_camera.rs`, `air_trajectory/grind.rs`) and V's input-phase publication. I compared them with our `grind_*.{hpp,cpp}`, `grind_owner.hpp` and every grind block in `main.cpp`.

Finding: the kernels (forces, orientation, release, investigator, camera, chromosome, Fill) line up with S2 and are bit-tested against R. The bugs are in integration. The items below are things S2 feeds or runs that our C++ does not feed (zeros or missing producers) or does not run.

## Summary table (most likely to cause visible bugs first)

| ID | What | Ours | S2 | Likely visible symptom | Fix (file:line, both sides) | TU3 addr | Conf. |
|---|---|---|---|---|---|---|---|
| G1 | Processed2468 bit 9 (Grinds 318 "on front") and bit 8 (Grinds 322) are never published | `C/main.cpp:3112` builds `flags_2468` from scratch with no bit 8/9. `grind_core.cpp:361` `tip_contacts` reads `flags_2468 & 0x200`. | `V/player/input_phase/publication.rs:245-246` `replace_byte(flags_2468, 9, grinds.flag_318); (8, flag_322)`. Consumer `V/physics/grind_contact/families.rs:65`. | Tipslide (402) and backslash (404) hold only the tail-tip contact. A nose tipslide/backslash (on_front true) loses its contact the tick after entry. Expect pops out, flicker, or ChangeGrind to the wrong family. Nose/tail slides are very unreliable. | In `game_owner_tick` right after the `flags_2468=` build (`main.cpp:3112-3120`): `if(grind){replace_bit(flags_2468,9,grind->output().flag_318!=0);replace_bit(flags_2468,8,grind->output().flag_322!=0);}`. `replace_bit` is a lambda defined later at `main.cpp:3216`, so move it up. `grind->output()` still holds the previous tick's published block when ProcessInput runs. | tip_contacts 82C20130; ProcessInput publish ~82DB4C74 area | high |
| G2 | Ground-side consumers of the grind proximity observation are hard-zeroed: hang-up 82D39510, halfpipe wheel catch 82D39868 | `main.cpp:2362-2364` `build_hang_force(){return {};}`, `detect_hung_up_geometry(){return false;}`. `main.cpp:2420-2421` `in.hang_up={0u,...}`, `in.halfpipe_wheel_catch={0u,...,/*edge point 1232 = 0*/}`. | `S2/player_state/post_input.rs:209-220` stores `ground_lifecycle.edge = (flags_1516 & 0x0800_0000)` with `point=vector_1232`, `start=second_start_1312`, `end=second_end_1328`, `flags=flags_1516`. `S2/ground_phase.rs:184-190, 232-235, 269-270` and `ground_runtime/input.rs:90, 267-279` feed `HangUpInput`, `HalfpipeWheelCatchInput` and `HangGeometryInput`. | Riding slowly into a rail, ledge or coping edge: no hang-up nudge after 20 frames. No "hung up" wipeout (reason 12) after 20 hung frames. No halfpipe wheel catch at coping. The board stalls or sits on edges instead of being pushed or bailed, so the approach to grinds feels dead. | (a) Keep a per-tick `edge` = `{flags_1516,vector_1232,second_start_1312,second_end_1328}` (from `grind->processed.grind` after `post_update`, only if `flags_1516 & 0x08000000`, else zeros). (b) Feed it: `main.cpp:2420` flags and `signed_deck_distance=dot(t.deck_y, t.position-edge_point)` at `:2421` (S2: `dot3(t.deck[1], deck[3]-edge_point)`); `geometry_axis_dot_positive = |physical.ground.vector_128|^2>0` (S2 `p.vectors_720..[4]`). (c) Port the 3 missing services: `ground_correction_math::hang_force` (V/riding/ground_correction_math.rs) and `ground_hang_geometry::detect_hung_geometry` (V/physics/ground_hang_geometry.rs), and `apply_hang_force` = world force at the deck part translation with the point = deck translation (`S2/ground_runtime/corrections.rs:64-79`). Replace `main.cpp:2362-2364`. `request_wipeout` (reason 12, `:2365`) is already wired. | 82D39510, 82D39868 | high (data path), medium (visible impact) |
| G3 | Skeleton collision response 82D944E8 (force 15) not run in 400..405 and 701. In S2 it also pre-empts the pop. | `grind_state.cpp:448` and `:494` "HOST: collision_force ... not run". `substate_execute` runs the pop first (`:494-512`). | `S2/grind/substate.rs:29-40` `collision_force()` first; only `else if flags_2468&0x400000` does the pop. `:118-157` `collision_force` queues `QueuedPointForce{tag:15,...}` and returns the target velocity. It then feeds the predicted board position (`:92-104`). 701 calls it and discards the velocity (`nonspecific.rs:91`). | Rider limbs hitting rails, walls or ledges during a grind produce no board push. The rider clips, and bails come late or not at all. A pop on a frame where S2 would take the collision branch happens in ours. | The C++ pieces exist. `main.cpp:2323` `skater_collision_response(out,"...")` (as used for GrindTrick at `:3948`, SlideGround `:2633`) returns `{applied,force,point,target_velocity}`. Add a `std::function<std::optional<CollisionResponseResult>()> collision_response` to `GrindBoard` (`grind_state.hpp:172`) plus `queue_force(tag,force,point)` (= `lab.queue_force({15u,...})`). In `substate_execute` (`grind_state.cpp:493`): `if(r=collision_response(); r&&r->applied){queue_force(15,...);prediction_velocity=r->target_velocity;} else if(pop){...} else if(!already_jumped){...}`. The 701 non-pop branch calls it and ignores the result. NB `collision_response` needs Processed2472 bit 17 (the skeleton-collision producer, `--host-skeleton-collision` off). | 82D944E8, 82D40BC8, 82D40CFC | high |
| G4 | Boardslide/darkslide rail bail impulse (Wipeout16 = direction*136, 2472 bit 11) is dropped | `grind_owner.hpp:107` "HOST ... no wipeout owner". `ViewerGrind::fill` returns only `air_jump_velocity_128`; `fx.wipeout_impulse_16` (`grind_state.cpp:71`) is discarded. `wipeout_owner.hpp:769-770` `move_board=(2472&0x800)` "no viewer producer", `board_offset={}`. `:937` throws if `move_board` were set. | `S2/grind/wipeout_output.rs:8-17` writes `physical.physics.vector_16=impulse`, `flag_32=1`. `V/player/input_phase/publication.rs:255-256` republishes next ProcessInput as 2472 bit 11 and Processed816. `S2/wipeout_states/lifecycle.rs:93-94` (Enter) caches them, `update.rs:195-208` (Update) applies `apply_world_force(deck, deck_translation, board_offset, toolkit.deck[3])` for 21 frames. | Bailing off a rail boardslide (request 10, `involuntary_advance`): in S2 the board is shoved along the rail direction. In ours there is no shove, so the board just rides on. | (1) In `main.cpp:4207`, on a non-empty `wipeout_impulse_16`, keep `pending_wipeout_16` / `flag32` for one tick. (2) At the ProcessInput block (`main.cpp:3174`): `replace_bit(flags_2472,11,flag32)` and pass the vector to the wipeout owner Processed816. (3) `wipeout_owner.hpp:769-770` set `move_board`/`board_offset` from them. (4) Replace the `:937` throw with the Update apply (`lab.add_deck_world_force(board_offset, deck_translation)` while `board_move_frames<21`, then `++board_move_frames`). Return it from `ViewerGrind::fill` (change the return type to include `wipeout_impulse_16`). | 82D41250, 82DB4CCC/4CDC, Wipeout 82D3B5E8 / 82D3BFEC | high |
| G5 | Nonspecific (701) anti-flip torque missing | `grind_state.cpp:446` "HOST: anti_flip (82C075B8 angular displacement) is not ported". | `S2/grind/substate/nonspecific.rs:62-81` `anti_flip::calculate(ground_settings.board().anti_flip, {flags_2468, balance, axis_96=deck[2], axis_64=deck[0], projection_axis_544=up})`, then `apply_angular_displacement`, then the -40*up force. | 701 is the state after every grind and on edges. Without the torque the board can tumble/flip while "Nonspecific" and then go to a bad landing or wipeout. | `gr::anti_flip(settings, AntiFlipInput)` already exists (`ground_riding.hpp:537-540`, used at `main.cpp:2407, 2663`). Add `apply_angular_displacement` (`lab.apply_angular_displacement`) to `GrindBoard`. In `GrindRuntime::advance` 701 non-pop branch (`grind_state.cpp:445-448`), after the steering/error capture, call it with `balance=animation balance (out.balance_2720)`, `axis_96=frame[2]`, `axis_64=frame[0]`, `up=p.up_544`. NB order: S2 does steering(0), `capture_physics_error`, anti-flip, -40*up force, collision. Ours currently does capture, force; add anti-flip between. | 82D42F50, 82C075B8, 82D94190 | high |
| G6 | **FIXED 2026-11-05 (GrindBoard::apply_reckoning; it bailed every board / tip slide on its first tick, report G6)** Common-grind reckoning (UpdateGrindStates 82D8E3E0) is applied one tick late | `ViewerGrind::update` stores `call_` and `graph_tick` applies it on the next tick (`graph_skater.cpp:714-745`, `grind_owner.hpp:81-96`). The same-tick skeleton update (`main.cpp:3786-3792`) and `collision_force` use the previous tick's frames. | `S2/grind/advance.rs:61` `reckon()` runs FIRST, before the substate, so `reckoning_frames.system`, `reckoning.ground_normal` (used by `update_ground` and `collision_force`) are the current tick's. 701 is the opposite and matches ours (reckon last, `advance.rs:23`). | A 1-tick lag in the support normal / heading used for skeleton placement in 400..405: slight board/skater orientation lag on entry and when the rail direction changes. Hard to see alone, but adds to jitter. | Cheap approximation: invoke the same reckoning math inline at the top of `GrindRuntime::advance` (before `substate_execute`), i.e. run `graph_skater` reckoning immediately in `ViewerGrind::update` (expose a `GraphSkater::apply_grind_reckoning(call)`), and do not apply it again in `graph_tick`. | 82D8E3E0 | medium (design lag, same pattern as KnownAir) |
| G7 | Grind head tracking and look-ahead not run at all | `grind_state.cpp:155` (`look_ahead` loaded, `settings.look_ahead` unused); comment `:437` "head tracking ... are the caller's". There is no `head_tracking` anywhere in `C/`. | `S2/grind/advance.rs:90-104`: `skeleton_input.head_tracking_history[5] = velocity*look_ahead + point_1120` and `head_tracking_active = true`; the steering update at `:90`. | Rider's head does not look along the rail during grinds (cosmetic). The steering update itself is covered by the graph tick's `else` branch (`graph_skater.cpp:1556-1560`). | Only if a head-tracking consumer is wanted: write the history[5] vector each grind tick. | 82D3F614, 82D3F6E0 | medium |
| G8 | Enter/Exit foot-collision details simplified | `main.cpp:2698-2704` sets only `actor->collision_disabled[19,15,20,16]=disabled`. Exit re-enables all four unconditionally. | `S2/grind/lifecycle.rs:19-23` sets `volume_group=4`, `enabled=false`, `disable_count=0` per part; Exit (`:36-39`) restores each via `normal_bone(part, BoneHasCollision)` from the skeleton definition (`phase.rs:55`). | Feet that are not BoneHasCollision (if any of 19/15/20/16) get collision wrongly turned on after every grind. The group-4 assignment (which collides with what) is not applied. | In the `set_feet_collision_disabled` lambda also set the volume group (4) and clear the counted-disable (`plants->disable_count[part]=0`, `plants->pending_reenable`). On enable use the bone's stock `has_collision` for 19/15/20/16. Needs the definition table (record/definition). | 82D91330 | medium |
| G9 | Chromosome inputs: deck COM vs part translation conflated | `grind_owner.hpp` `CompletedPose`; `main.cpp:4240-4241` sets `deck_position = deck_com = lab.body()[4..6]`. | `S2/grind/condition.rs:46-65`: `basic_position_48 = part_transform.translation`, `basic_location_position_144 = bodies[Deck].rates.position` (dynamics COM, "not part translation48"). | Only matters if the deck COM is offset from the part origin. Feeds the trick/approach naming chromosome and thus `Grinding.*` animation selection. A wrong approach angle picks the wrong grind animation. | Pass the part transform translation for 48 and the dynamics COM for 144 (check `lab.body()` indices 4..6 are the COM or the part origin). | 82DEE508 | low-medium |
| G10 | Grind line batches see one world pool only, with no matching-id filter | `grind_game.cpp:grind_line` walks `world.query_bounds` over a single triangle list. | `S2/player_input/grind/world.rs:84-142`: pools Ground, Island, Conditional (if `island_flags==3`), mesh `matching_group` gate `matching==-1 || mesh.group==-1 || matching==mesh.group` with `matching = Processed2952`. | Rail faces on island/conditional meshes (dynamic pieces) or meshes keyed to a matching group are invisible to the surface probes and force-exit lines. Mostly affects non-static park objects. | Only if the viewer world exposes mesh pools / matching groups. Otherwise accept as known. | 82C20728, 82E0AAD0 | low |
| G11 | KnownAir grind-assist: Skitching 82D4A0C0 not ported | `grind_air_adjust.hpp:32, 489` "HOST". | Not in S2 either (only `time_to_skitch` plumbing). | None for grinds. Listed for completeness. | none | 82D4A0C0 | n/a |
| G12 | Grind camera consumer not ported | `GrindCamera::condition_fields` runs and publishes `camera_target_96` / `direction_0`, but no camera state reads it (HANDOFF: grind camera state not ported). | `S2/camera_output.rs:143-146` -> camera grind shot. | Camera does not follow the grind line. | n/a for physics. | 82DF0640 | n/a |

## Details

### G1: Processed2468 bit 9 / bit 8 (certain; simplest, biggest)

S2 `V/player/input_phase/publication.rs:245-246`:

```rust
replace_byte(&mut out.flags_2468, 9, physical.grinds.flag_318);
replace_byte(&mut out.flags_2468, 8, physical.grinds.flag_322);
```

These are the completed tick's PhysOut Grinds bytes. `flag_318` is written by Fill only for Tipslide/FiveO/Backslash (`S2/grind/output.rs` `fill_fields`, ours `grind_state.cpp:62-63`) as `flags_1516 & 0x20000000` ("front"). That makes bit 9 self-sustaining for the whole slide.

The reader is `tip_contacts` (`V/physics/grind_contact/families.rs:65`, ours `grind_core.cpp:361`):

```
if state in (402, 404) && ((flags_2468 & 0x200 != 0) != (i == 0)) { skip contact i }
```

Our `flags_2468` never has bit 9, so while in 402/404 `i == 0` (nose) is always skipped and only `i == 1` (tail) is considered. Entering a nose tipslide or backslash works (state is 201, no restriction). On the next tick the nose contact is suppressed, so the investigator finds nothing, the grind drops (substate 2 / exit) or flips to ChangeGrind.

Bit 8 (`flag_322`) is not written by grind Fill (always 0), but `V/player/selector/air.rs:147` (select_grind) reads `has_2468(0x100)` -> `air_variant_from_2468`. Publish it with the same line for fidelity.

Also check `selector_input`/`rf::StateSelectionInput` gets the same `flags_2468` (it does: `main.cpp:3456`).

### G2: grind proximity observation -> Ground (hang-ups, halfpipe catches)

`S2/player_state/post_input.rs:209-220`: after `GrindManager PostUpdate`, `edge = (g.flags_1516 & 0x0800_0000 != 0).then(...)` with flags, point (`vector_1232`), start (`second_start_1312`) and end (`second_end_1328`) (those are the proximity fields set in `pre.rs` for the non-candidate branch: `vector_1232 = proximity.contact.position`, second primitive start/end, `flags_1516 = 0x0800_0000 | deck_contact*0x0400_0000`). `S2/ground_phase.rs:184` defaults to zeros when `None` (`life.edge.unwrap_or`).

The ground update (`S2/ground_runtime/input.rs:267-279`) feeds:
- `HangUpInput{flags_1516, deck_speed_2652, scalar_84 = deck[1].y, geometry_axis_dot_positive = |p.vectors_720...[4]|^2 > 0}`
- `HalfpipeWheelCatchInput{flags_1516, speed, deck_x.y, deck_y.y, signed_deck_distance = dot(deck[1], deck[3] - edge_point)}`
- `HangGeometryInput{edge_start, edge_end, reference_point}` -> `detect_hung_geometry(world, input, deck_center_to_truck)` and `hang_force(edge_start, edge_end, deck_translation)`.

Ours has the two predicates ported (`ground_riding.hpp:696-722`, 82D39510 / 82D39868). The inputs are literally `0u` and the services are stubs (`main.cpp:2362-2364`, `2420-2421`). `C/main.cpp:4966` already derives `ground_suppressed` from `grind->investigation().flags_1516` (bit 27), so `grind->investigation()` has everything needed (`vector_1232`, `second_start_1312`, `second_end_1328`, `flags_1516`).

`detect_hung_geometry` and `hang_force` are not in C++. Port from `V/physics/ground_hang_geometry.rs` and `V/riding/ground_correction_math.rs`.

### G3: collision response (82D944E8) in grinds

S2 `substate::execute` order is `collision_force` -> `pop` -> `entry-velocity` -> `contact/involuntary`, and the collision branch can pre-empt the pop. Ours is `pop` -> `entry-velocity` -> `contact/involuntary`, with no collision branch. S2 inputs (`substate.rs:122-135`): `flags_2472`, `collision_pose_error_736` (= `processed_736` in `main.cpp:2327`), `velocity = vectors_400_416[1]` (angular 416), `forward = toolkit.travel_direction`, `up = vectors_544[0]`, `ground_normal = riding.reckoning.ground_normal`, `time_step`, `mass = toolkit.total_mass`. The C++ lambda already builds an identical `CollisionResponseInput` at `main.cpp:2323-2339`.

When the response applies (`applied`), the force goes to the queue as tag 15 (a queued force, unlike `add_deck_world_force`), the `target_velocity` is the prediction velocity (`roots.supplied_prediction = position + v*dt`, `main.cpp:3777-3781` already does this for `result.prediction_velocity`), and the ordinary contact bodies for that tick are skipped (they are the `else` of the same chain). "A full native queue drops the append but still takes the true branch" (S2 comment).

### G4: Wipeout16 / MoveBoard

Producer chain end-to-end in S2: `involuntary_advance` (Boardslide/Darkslide, `kind != 2`) sets `slide_wipeout`, `slide_impulse = direction_1136*136`, requests wipeout 10 -> `grind::fill` -> `pending_wipeout_impulse` -> `wipeout_output::publish` writes `physical.physics.vector_16/flag_32` -> next ProcessInput publishes 2472 bit 11 and Processed816 (`V publication.rs:255-256`) -> WipeoutGround Enter caches `move_board`/`board_offset` -> Update applies the deck force for 21 frames. Ours stops at `fill_fields`. `wipeout_owner.hpp:937` is a latent throw: do not just set `move_board` without adding the apply.

### G5: Nonspecific

S2 701 non-pop branch order (`nonspecific.rs:46-91`): target (animated if `is_skateboard_animated && 2472 bit 22`, else ground) -> `steering.update(0, ground board tilt_blending)` -> `capture_physics_error` -> anti-flip torque (`apply_angular_displacement`) -> `-40*up` force at deck -> `collision_force` (discard result). Ours: target, capture, -40*up. Missing: anti-flip and collision. 701 pop branch matches (launch, animated skeleton, then `set_animated_velocity`).

### G6: reckoning timing (design)

S2 common grind: reckon(normal, heading, smoothing) is the first thing in `advance`. Ours defers it to the next `graph_tick` (`graph_skater.cpp:714`, `grind_owner.hpp:81`). For 701 S2 reckons last, so deferral is equivalent there. For 400..405 the same-tick skeleton update (`update_roots(out,true)`, `main.cpp:3790`) and the collision response read last tick's frames. The HANDOFF treats this like KnownAir ("run in the next graph tick"). If G3/G6 are both fixed, reckon inline first.

### G7: head tracking

Only S2 `advance.rs:96-104`. No consumer exists in C++. Skip unless the head-look is needed; physics unaffected.

### G8: foot collision

`lifecycle.rs`: `FEET=[19,15,20,16]`: Enter -> `volume_group=4; enabled=false; disable_count=0`. Exit -> `normal_bone(part, bone_has_collision)`; the booleans come from `skater.skeleton.definition.bones[i].has_collision`. Our lambda only toggles `collision_disabled[part]`.

### G9: condition inputs

See `S2/grind/condition.rs:42-65`. Items that match: category, `air_event_439` (2468 bit 21), family, deck right/forward (part transform columns 0 and 2), `effective_forward` (riding effective basis column 2), `fakie_155`, point/direction/normal/across from the Grinds block. Items to verify: 48 vs 144 (above) and `feet_256_272 = record.pose[19][0], pose[15][0]` (ours uses `part[0..3]`, fine).

## Verified identical (no action; do not re-port)

- Per-tick order in S2: ProcessInput pre (82D8A828) -> PostInput: Grind PostUpdate (82D8AB08) -> trajectory selector Update (82D68800) with `flags_2476` re-read -> CalcSuggestedState (reads only `family_1248`, `valid_1488`, `flags_1516`) -> `set` (Exit old, Enter new) -> `pre_state` prediction -> state Update -> solve -> reset outputs -> Fill + chromosome + camera. Ours matches this (`main.cpp:3378-3430, 3456-3466, 2784-2790, 2981-2990, 3753-3796, 4207, 4234-4251`).
- Enter/Exit bodies: deck angular drag 3.6 (`0x40666665`), standard drag on Exit, wheel drag clear, hook off/on, 701 Enter/Exit empty besides the latch, state arrays kept per family, `leaving` cleared on Exit.
- Common Update arithmetic: direction/normal/across, `should_exit` conditions, `leaving_updates > 35 -> wipeout 17`, crouch, `updates` increment; contact op order for the 6 families; release bodies; tip nudge; Fill; camera conditioner (0.95 error decay).
- Manager: permission/history/material mode, investigator `forbidden`, geometry/balance/engagement/control/jumper, observation. Kernel-tested against R.
- Trajectory grind targeting (`air_trajectory/grind.rs` vs `grind_game.cpp::evaluate`), KnownAir Exit (reset selector, grind-air flags), wipeout `grind_post_check` dispatch (`main.cpp:4737`; 701 uses it too, same as S2 `phase::post`).
- Animation publish (`animation_grind.rs` vs `graph_skater.cpp:1153-1170`), filtered grind cache (400..405 only), `last_grind_distance = 0`.

## Not checked (outside the asked scope)

- The `StaticProvider` contents (S2 uses its University test provider and `surfaces()` test-level rail faces; ours loads the real map's WMET rails, so no equivalent).
- Selector internals (`rf::StateSelection`), PhysicsAir/KnownAir Enter after-grind specifics (HANDOFF says RECOVERED).
- S2's `has_2468(0x8000)` (Collision 3478 -> bit 15) in the air selectors; not grind-specific, but also not published in ours.
