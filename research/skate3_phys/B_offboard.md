# B: OFF-BOARD  R (skate 3 recomp)  vs  S2 (skate 2 rust rewrite, skate3 mode)

Method: statement diff of every file in B_files_game.txt / B_files_core.txt, then read both real files around each change, then read our C++ counterpart.
Path prefixes below: `S2g` = `skate 2 rust rewrite\crates\skate2-core\src\physics\modes\skate3\physics`, `Rg` = `skate 3 recomp\crates\skate-game\src\physics`,
`S2c` = `skate 2 rust rewrite\vendor\skate3-engine\crates\skate-core\src`, `Rc` = `skate 3 recomp\crates\skate-core\src`. `cpp` = `skate3-phys\tools\deck_viewer`.

## HEADLINE FINDING (read this first)

**None of the S2 differences in this scope touch the board-possession / retrieval / hand-back / hold logic, so none of them can explain the spread-eagle hand-back gap.**
All of these have ZERO behavioural statement-diff (only trailing commas / brace layout / `use` order / `bevy::log` -> `trace`):
`player/offboard/board_possession.rs`, `board_possession/{lifecycle,motion,angular,math,manager}.rs` (the retrieval 82D75D58 / hold / LetGo / hide state machine and the
`first_1008/second_1024/factor_1040/flag_1044` alignment, `0x3f4ccccd`, `0x3f733333` factors are identical), `ground_sync*.rs` (BoardSettings, classify_board, 0x3f733333 inner scale),
`grab_scene*.rs` (qualify, math, query), `biped_air/*`, `air_launch`, `landing_state`, `surface_frame`, `slide`, `movement_*`, `ground_entry`, `ground_job`,
and in the game layer `offboard/{hand_drives,air_selector,air_trajectory,ground_state,ground_query,ground_input,settings,runtime,contact_toolkit*}.rs`, `biped_air.rs`, `climbing/*`, `footplant/settings.rs`.
So the spread-eagle fix the friend made (if it is real) lives OUTSIDE this scope: look at the animation side (AirBodyTweak channel / ChannelBlend::Eval 82B965D8 / attribute merge / hand
IK targets / skeleton drives), the PreState/known-air/board-frame files, or the physics-air/riding files (other agents' scope). The only S2 hand-back-adjacent items in scope are the
board-manager `pushing_enter` (state 502 only) and the footplant refactor (behaviour-identical). Nothing in the footplant/plant code changes leg-collision disabling.

Core (`skate-core`) diff is otherwise formatting-only. The ONLY core behaviour change is `player/respawn.rs` (History: `suggested`, `wipeout_spot` factored, `last_resort`, `respawn`, `import`,
`entries`, `initial`); `automatic()` itself is logic-identical to R.

## SUMMARY TABLE (most important first)

| id | title | S2 vs R in one line | C++ status | action |
|----|-------|---------------------|-----------|--------|
| B1 | Off-board marker return: `manual_on_board` target persists across the reset ticks and picks the animation graph family | S2 keeps the host target until the real state family is reached (702 -> 100 -> 500) and forces `graph_offboard` from it | not ported (ours = R; our FIX B route replays TU3 702 -> 100x2 -> 500 and matched) | needs TU3 check (see B1) |
| B2 | Off-board return starts standing: zero velocity + `offboard_reset_pose_pending` physical pose reset + COM seed | S2 zeroes Processed608 and animated velocity at BipedGround Enter and resets the physical pose from the standing drive frames | not ported (ours = R: Enter reads Processed608 and `com_frame[3]`) | needs TU3 check: board velocity at 500 entry after a marker return |
| B3 | Respawn stance restore applies GivenStance immediately and re-heads the on-board checkpoint / biped reset for the new stance | `restore_foot_forward(stance!=0)` + `flip(&mut transform)` if on board and mirrored; `reset_player` `flip_heading` for biped targets when `packet.flag_10370` | not ported (ours = R) | needs TU3 check: bail in switch, checkpoint recorded in regular (facing / stance after respawn) |
| B4 | Respawn validation: `location()` and `occupants()` now ask the host (network query, living-world pedestrians/vehicles) | R returned `true` for both; S2 asks `RespawnHost` | not ported (ours = R: both `true`, respawn.hpp:291/293) | port S2 for occupants only (we have a living world); location/network = N/A single player |
| B5 | Respawn history API: `suggested` (GetSuggestedRespawnPosition 82BFC828), `respawn`, `import`, `pop_suggested`, `position_ok` | new entry points; `automatic` unchanged | not ported (only `automatic`) | port only if we add marker/NIS/PlayerUI respawn paths; otherwise ignore |
| B6 | Respawn request/answer/observe ordering moved to Actor PostUpdate (`post_update`), observation staged | answer first, then observe; same order as R in effect | already equivalent (our tick order = R) | none |
| B7 | `OffBoardPushing` (502) real implementation: `update_offboard_pushing`, `PushingFollow`, `follow`/`follow_result`, `pushing_enter` | R runs plain BipedGround walking in 502; S2 follows a host-driven grab (TU3 0x82BDF268 / 0x82D442D0 / 0x82D44AEC) | not ported (ours = R; 502 only aliased to the biped, `moving_object` flag at main.cpp:5092) | only if we want pushable props (Skate 2 prop pushing); host-driven, nothing triggers it in plain Skate 3 |
| B8 | Grab interactable scan accepts a hit with `fraction == 0` ("PC prop-menu repair") | R: `hit.fraction != 0.` required; S2 substitutes `f32::MIN_POSITIVE` for the eligibility test | = R (offboard_possession.hpp:1964 has `fraction != 0.f`) | keep ours (TU3-faithful); S2's is a deliberate PC repair |
| B9 | Teleport `request_manual` / `finish_manual_reset` / `has_pending_reply` (new state) | support state for B1/B2 | not ported | see B1 |
| B10 | Footplant refactor (`CandidatePose`, `PoseTarget`, `GroundStep`, `consume_completed_query`, `plant_wipeout_requests`) | behaviour-identical split | = R | none |
| B11 | Skitching (104) control kernel `player/skitching.rs` (S2-only) | state-control scalars of PhysState Skitching 0x82D477C0/0x82D47FC0/0x82D49580 | C++ has the state id only (state_selector.hpp:312) | N/A, not off-board walking |

Everything else is HOST / TEST (listed at the end).

---

## B1  Manual (marker) return keeps its on/off-board target through the reset ticks and drives the graph family

1. S2: `S2g\teleport_state.rs:26,33-35,38-46` (`manual_on_board`, `request_manual`, `manual_on_board()`, `finish_manual_reset`); consumers `S2g\animation_phase.rs:34-35`, `S2g\controls.rs:85-86`, `S2g\player_state\publication.rs:283`, `physics\skate3_player.rs:591,1504`. R: `Rg\teleport_state.rs` has `take_manual_on_board()` (a one-shot) and `new(#[cfg(test)] checkpoint)`.
2. R: `manual_on_board: Option<bool>` is set by `request_manual` and consumed once by `take_manual_on_board()`. S2: removed `take_manual_on_board`, added `manual_on_board(&self)` (non-consuming) and
   ```
   finish_manual_reset(state): target_reached = manual_on_board.is_none_or(|on_board| (state.category()==500) != on_board);
                               if state != Teleporting && target_reached { manual_on_board = None }
   ```
   called at the end of every ProcessOutput (`publication.rs:283`). So an OFF-board target survives Teleporting and the PhysicsGround 100 reset ticks and is cleared only when a 5xx biped state is published; an ON-board target survives until a non-5xx state. While set, `graph_offboard = !on_board` (animation_phase.rs:35, controls.rs:85) instead of `physical.state.category_12 == 500`, so the Motion/camera input remap uses the biped family on the 100 ticks of an off-board return. Test names in teleport_state.rs: `offboard_target_survives_ground_reset_until_the_native_offboard_publication`, `onboard_target_waits_for_the_actual_onboard_continuation`.
3. TU3 addresses: 82592518 (actor reset), 825926F8, State702 (comment only; no new address).
4. C++: `main.cpp` marker_step (5179-5260) builds `respawn->reply` and `teleport_reply_pending`; the graph family comes from the published state category (`graph->`); no equivalent of a sticky host target. Ours = R. HANDOFF (45) says the replay gives `702 x1 -> 100 x2 -> 500` with 702 one tick early and a standing arrival, i.e. TU3's sequence.
5. Action: needs TU3 check. Compare the animation pose on the two 100 ticks after an off-board marker return in the TU3 recording (tu3-20261031-131529 rows ~4438-4460): is the skater already in the biped/standing family (S2 behaviour) or a riding pose? If TU3 is already standing there, our graph does the right thing and B1 is not needed.

## B2  Off-board return starts standing: velocity zeroed, physical pose reset, COM seeded from the standing pose

1. S2: `S2g\biped_ground.rs:205-215` (Enter), `:234-243` (body_position_15872), `S2g\offboard\skeleton_ground.rs:67-73` (reset in update), `S2g\skeleton_input_runtime.rs:72,103` (flag), `skeleton_input_teleport.rs:30` (cleared at `reset_for_teleport`). R: `Rg\biped_ground.rs:133` `enter` has none of it; `Rg\biped_ground.rs:154` `body_position_15872: skater.animated_skeleton.board_frames.com_frame[3]`.
2. R: BipedGround Enter always uses `Processed608` and the animated COM frame. S2:
   ```
   if teleport_state.manual_on_board() == Some(false) {
       skeleton_input.offboard_reset_pose_pending = true;
       animated_skeleton.motion.velocity_world = [0.;4];
       player_input.processed.vectors_544_560_592_608[3] = [0;4];   // Processed608 zeroed
   }
   body_position_15872 = if offboard_reset_pose_pending { compose_affine(&frame, &drive_frames[23])[3] } else { com_frame[3] };
   ```
   and in `update_biped_ground` (`skeleton_ground.rs:67`): `if mem::take(&mut offboard_reset_pose_pending) { self.reset_physical_pose(owners, simulation); }` before `general_update`. The author's comment: "reckoning velocity (processed +608) is not the skater's: entered with it, the biped set off at about 5.6 m/s".
3. TU3: none cited at the change (comment reasons: "marker return", "transient board-reset pose").
4. C++: `offboard_owner.hpp:614` (`processed_velocity_608 = p.velocity_608`), `:621`, `:921` (`body_position_15872 = o.com_lift.com_frame[3]`); skeleton reset to the graph pose happens on the teleport tick in `main.cpp:3567` (`reset_skater_to_animation`). Ours = R, but our teleport tick already does ResetSkeleton 82BE2798 on the graph pose.
5. Action: needs TU3 check. Print `Processed608` and the biped body velocity on the first 500 tick after an off-board marker return when the board was moving when F8 was pressed (user's technique: Go To Marker placed off board; the board is far away / stationary there, so the TU3-recording replay may not show it). If our walker leaves 500 with a non-zero velocity after a return from a moving ride, port the three assignments (zero velocity, zero Processed608, standing COM seed). Not related to the spread-eagle gap.

## B3  Respawn applies the checkpoint stance immediately and re-heads the reset for the new stance

1. S2: `S2g\respawn.rs:127-138` (`answer`), `S2g\input_teleport.rs:26-34` (`reset_player`), `S2g\skater_animation.rs:103-120` (`restore_foot_forward`, outside this scope). R: `Rg\respawn.rs:65` `skater.animation.request_checkpoint_stance(candidate.stance)`, transform stored raw; `Rg\input_teleport.rs:24` `match_board_stance(horizontal_spawn(requested), p.flags_2468)`.
2. R: the checkpoint's stance is only queued (`request_checkpoint_stance(foot)`), checkpoint transform used raw, `reset_player` re-heads by the LIVE Processed2468 bit 20 only. S2:
   - `restore_foot_forward(candidate.stance != 0)`: queues the stance AND immediately runs `reset_animation::given_stance` (clears `flags &= 0x0ff7_ffff`, updates `relative_stance` / `skater_animation_flags`) so the new mirror state is visible at once.
   - `let mut transform = candidate.transform; if !candidate.offboard && skater.animation.stance().1 { flip(&mut transform); }` (flip = negate columns 0 and 2) before `teleport_state.reply(Checkpoint{transform,..})`.
   - `reset_player`: `let mut facing = horizontal_spawn(requested); if p.byte_1600 & 1 == 0 && self.packet.flag_10370 != 0 { flip_heading(&mut facing); } let target = match_board_stance(facing, p.flags_2468);` (`flag_10370 = mirrored`). Comments: "Biped targets use locomotion's packet mirror here. Riding Actor targets have already been converted at the host reset boundary. A checkpoint can restore a different leading foot than the live walk; compensate the CURRENT reset packet". Also the BAIL_CHECKPOINT log now prints `entries`.
3. TU3: 825926C0..E8 (SpawnFootForwardStance then Actor teleport vtable +0x70 / 0x825926f8, no adjust), 82593640, 82DB5BE0, 82592518, 82592B68/82592C08/82B97350 (stance save/restore).
4. C++: `main.cpp:4103-4114` (`graph->request_checkpoint_stance(c.stance)` then `respawn->reply=c`), `main.cpp:3544-3548` (reset deck = `match_board_stance(horizontal_spawn(target), flags_2468)` then flip if bit 20), `animation/host/src/skater_animation.cpp:226-232`. Ours = R.
5. Action: needs TU3 check. Case to test in a TU3 recording: bail while switch (or regular) with a history entry recorded in the opposite stance; compare the skater heading/stance on arrival (702 -> 100) against the port. Likely PC-host adaptation (the native graph applies the stance later in the tick than the port reads bit 20), so only port if our arrival heading is 180 degrees off in that case.

## B4  Respawn `location()` / `occupants()` ask the world

1. S2: `S2g\respawn.rs:339-358` (Scene impl), `:36-55` (`RespawnHost`, `LivingWorldRadii`), `:58-86` (Runtime::load reads two more optional floats). R: `Rg\respawn.rs:~190-200` (`location` -> `Ok(true)`, `occupants` -> `Ok(true)`).
2. R: both always accept. S2: `location`: with a host, query `host.network_position_ok(transform[3] + (0,0.1,0,0))` (INetworkGameCollisionQuery slot 4, radius -1, "asked only in a network game"); `occupants`: `host.living_world_clear(transform[3], {pedestrian: Hash_E64C980EE2114070, vehicle: Hash_59E1F2B3CDC4E658, capsule_height: settings.height, capsule_radius: settings.radius})` = TestForLWRespawnContraints 82BFB928 (checkpoint rejected if a pedestrian/vehicle is within the radii). With no host both stay `true`. The two settings are read as `optional` (a missing stock field = 0.0, "DefaultDataArea's zero"), field class `Hash_12B64C0E804B0853`. `observation.alternate_world` is set from `host.network_game()` (IsNetworkGame), false when no host.
3. TU3: 82BFBB48 (network collision query), 82BFB928 (TestForLWRespawnContraints), 82BFB1E0 (breadcrumb Update), 82BFBC18, 82BFB6F8.
4. C++: `respawn.hpp:291` `location` returns true, `:293` `occupants` returns true ("82BFB928 queries LivingWorldManager pedestrians / vehicles: none in this world"). Ours = R. We now have a living world (`living_world*.hpp`), so the comment is stale.
5. Action: port S2 for `occupants` (pedestrian/vehicle clearance with the two radii from `Hash_E64C980EE2114070` / `Hash_59E1F2B3CDC4E658`), skipping `location` and `alternate_world` (network only). Effect: a bail checkpoint is no longer chosen where a walker/car stands.

## B5  Respawn history API additions (core `player/respawn.rs`, game `respawn.rs`)

1. S2: `S2c\player\respawn.rs:66-70 respawn()`, `:73 entries()`, `:78 initial()`, `:84-88 import()` (keeps newest 32), `:220-230 suggested()`, `:235-253 wipeout_spot()` (extracted from `automatic`), `:257-263 last_resort()` (extracted); game: `S2g\respawn.rs:98-112` (`respawn`, `import`, `continue_from`, `history`), `:196-233` (`suggested`, `pop_suggested`, `position_ok`). R: `Rc\player\respawn.rs` `automatic()` (single function holding the wipeout-spot and last-resort branches).
2. `automatic` (82BFC9B0) is logic-identical (wipeout spot: ground, then location && occupants && edges; `offboard` ground puts `transform[3][1] = ground.position[1]`; else `pop_best` loop with location && occupants; else last entry or `initial` with the current stance). New: `suggested` = wipeout spot, else NEWEST entry with `occupants` true (history unchanged; no edge or network test), else last resort = GetSuggestedRespawnPosition 82BFC828. `position_ok` = IsPositionOk 82BFAFF0 (`ground().is_some() && location()`). `respawn`/`import`/`continue_from` are for SkaterManager::OnCommand case 3 actor swaps.
3. TU3: 82BFC828, 82BFC9B0, 82BFC038, 82BFC1E8, 82BFC718, 82BFC378, 82BFAFF0, 82BFB068, 82BFCB38.
4. C++: `respawn.hpp:130-143` has only `automatic`. Not ported.
5. Action: ignore unless we add Player UI / NIS / marker-by-menu respawns (HANDOFF marker route uses the stored 82591E30 instead).

## B6  Request / answer / observe scheduling

S2: `request()` only sets `requested`; `observe()` stores `observation`; `post_update()` (Actor PostUpdate 82BFB1E0) does `answer` first (if requested) then observe (with `alternate_world` and a breadcrumb trace behind `SKATE2_TRACE_SKATE3_BREADCRUMBS`); `drain_unanswered` for hosts without an Actor. R answered inside the player update and observed at the end of the tick. Order seen by `History` is the same (reply uses the history before this tick's observation). C++ (`main.cpp:4103` answer in the Teleporting update, `:4921` observe) matches R. Action: none. HOST.

## B7  OffBoardPushing (502) skeleton step

1. S2: `S2g\offboard\skeleton_ground.rs:86-` (`update_offboard_pushing`, `Push`, `clamp_within`, `root_transforms_offboard`, `reorient_upright`), `S2g\biped_ground.rs:14-20` (`PushingFollow`), `:113-170` (`follow`, `follow_result`), `:313-330,386-388` (use), `S2g\offboard\board_manager\runtime.rs:205-226` (`pushing_enter`), `S2g\player_state\transition.rs:195-199` (Enter), `S2g\skater.rs:101-103`, driven by the host `physics\skate3_pushing.rs` / `skate3_player.rs:671`. R: 502 is simply aliased to BipedGround (`Rg\biped_ground.rs:274 owner.run(job.job)` always).
2. S2 in 502: `services::update_feet`, `skeleton_collision.disable_handplant_contacts(5)`, the biped is carried by `follow.displacement` (XZ only) and turned by `follow.turn` (frames 0/64/output, position_368, `ground.frame_80`, `result.surface_frame`), then `follow_result` instead of `step_ground` once a result exists (velocity = displacement*60 with y=0, `angular_velocity = turn*60`, `sliding=false`), then `update_offboard_pushing`: `skate_root = animation_to_world * pose[0]`; `placed = clamp_within(push.follow, com+push.motion, f32::from_bits(0x3e99_999a))` (0.3 m); `update_com_lift(..., placed, 0.0)`; root = upright reorient (`interpolate_affine(..., f32::from_bits(0x3dcc_cccd))` = 0.1) then turn about up by `sin_cos(turn)` + local motion, orthonormalized; collision push-out when `|pose_error| > f32::from_bits(0x3c23_d70a)` by `rest * f32::from_bits(0x3e4c_cccd) + inside`; `p.flags_2468 |= 0x80000`; `if flags_2480 & 0x8000 { physical_board = air.apply_board(..) }`; `general_update`; `finish_ground`; NO reckoning update. `pushing_enter`: if SkateboardController state_448 is not 2|3: `word_444=0`, state 4 -> `board_possession.state.hide` + state_448=3, else `let_go` + state_448=2, then `publish_volumes`.
3. TU3: Skeleton::UpdateOffBoardPushing 0x82BDF268 (..29C, 2DC, 2F8..37C, 3BC..474), Skeleton::UpdateRootTransformsOffBoard 0x82BE1058, ReorientSkaterUpright 0x82BE0CC0, PhysicsUtility::ClampVectorAWithinRangeOfVectorB 0x82BD41B0, 82BDE310, 82BDEE08, PhysState_OffBoard_Pushing vtable 0x82327364, Enter 0x82D442D0 (..44300..44364), Update 0x82D44AEC..44B14, 0x82D45218..45260, UpdateSpline 0x82D444A0, MoveObject 0x82D45318, hand IK 0x82D45D30/0x82D46218/0x82D463D8.
4. C++: `state_selector.hpp:246,414,428` has the 502 transitions (R's, 2476 bit 0x200000); `main.cpp:2883/3999/4701` runs 502 as BipedGround. Ours = R. Nothing in our build sets 2476 bit 0x200000, so 502 is unreachable today.
5. Action: not needed for the speed-glitch / walking work. Port only when pushable world objects (Skate 2 style prop pushing, moving_object graph flag at main.cpp:5092) are wanted. The friend gated it behind env switches `SKATE2_DIAGNOSTIC_PUSHING_FOLLOW` / `_HAND_IK` and calls it a PC port, so it is experimental.

## B8  Grab "interactable" scan: touching prop accepted

1. S2: `S2g\biped_ground\grab_runtime.rs:90-100`. R: `Rg\biped_ground\grab_runtime.rs:91`.
2. R: `if hit.fraction != 0. && hit.fraction < nearest && hit.assembly.is_some() { if let Some(id) = scene.eligible_object(hit) { nearest = hit.fraction; object = Some(id) } }`. S2: `let touching = Hit{fraction: f32::MIN_POSITIVE, ..hit}; if hit.fraction < nearest && hit.assembly.is_some() { eligible_object(if hit.fraction == 0. {touching} else {hit}) ...; nearest = hit.fraction }`. A line that starts inside a prop (fraction 0) is now a candidate (and, with `nearest = 0`, wins every comparison). Comment: "PC prop-menu repair ... The native eligibility helper rejects a zero fraction".
3. TU3 cited: 82760060, 82D74888 (nearby, unchanged).
4. C++: `offboard_possession.hpp:1964` `if (hit->fraction != 0.f && ...)`. Ours = R = TU3's native rejection.
5. Action: keep ours (it is a deliberate deviation from TU3 for Skate 2's prop menu).

## B9  `Teleport` support: see B1.

## B10  Footplant refactor (behaviour-identical)

`S2g\footplant\{update,pose,ground,observations}.rs`, `S2g\footplant.rs`: `update_candidate` now builds a `CandidatePose` and calls `update_candidate_from_pose` (same toes / COM / selected_world math); `consume_and_submit` split into `consume_completed_query` / `next_query` / `accept_completed_query` (same order: consume result, `requested |= flags_2480 bit 23` only when `contact_active`, `update_pose`, set `current_up`, submit with `acceleration = gravity, duration 1.0, radius f32::from_bits(0x3d23d70a), start/end error 1.0`, store result + `completed_trajectory`, `enabled = true`); `update_pose` -> `calculate_pose_target` (same `0.15` lock clamp, `target_blend += 0.12` AFTER the IK write value is captured, `contact_time < 0.2` leg-collision disable on parts [15,16,17]/[19,20,21], count 2); `ground::update` -> `Footplant::ground_step` (+= STEP, t = 600/596, adjust, cubic Bezier, launched when 600>596, `selected_toe != Some(15)` -> right) and `plant_wipeout_requests` (descending > max_descending_speed -> request(6, descending); horizontal > max_horizontal_speed -> request(23, 0), same order). No constant changes. C++ `plants.hpp` = R. Action: none.

## B11  `player/skitching.rs` (S2-only, core)

Control kernel for physical state 104 (Skitching): phases ENTERING/MIDDLE/EDGE/EXITING/END, attribute hashes ENTER_DELAY 0xcc257f85657759a1, EDGE_DELAY, MAX_HANG_TIME, EDGE_WIDTH, EXIT_REVERSAL_TIME, REVERSED_HAND_DELAY, EXIT_DURATION, EXIT_RESKITCH_DELAY; `Control::reset_scalars` (Reset82D47318 scalar subset), CheckStateChange logic; TU3 0x82D477C0, 0x82D47FC0, 0x82D49580. Comment says geometry / hand IK / forces still need connecting before admitting 104. Skitching (grabbing a vehicle) is not off-board walking. C++ only names the state (state_selector.hpp:39,203,312). Action: ignore for now.

---

## HOST items (one line each)
- `network_proxies` -> `world_proxies` rename: `biped_ground.rs` (2x), `biped_air.rs`, `offboard/ground_state.rs` (4x), `offboard/air_trajectory.rs` (2x).
- `bevy::log::*` -> `crate::trace::*`/`skate3_native::trace`: `biped_ground.rs`, `climbing/mod.rs`, `climbing/approach.rs`, `offboard/air_selector.rs`, `offboard/contact_toolkit/world.rs`, `input_teleport.rs`, `respawn.rs`.
- `climbing/clip.rs`: `std::fs::read` -> `skate_data::asset_io::read`.
- `climbing/mod.rs`: `riding.finish_post_physics(..., &Default::default())` extra empty board-contact-group map arg (new riding param; empty = old behaviour).
- `offboard_audit_trace.rs`: `enabled(tick)` helper + new `contacts` / `contacts_result` eprintln traces (SKATE3_AUDIT_OFFBOARD_TICKS).
- `offboard/grab_scene.rs`: `HostLines` trait, `Registry.host_lines`, grab candidate logging; `offboard/grab_scene/collision.rs`: host line hits (Skate 2 world props, `source_pool_mask: bit`) merged by nearest fraction; core `grab_scene.rs`: new `Record` accessors (`frame`, `normal`, `length_unit`, `velocity`, `body_position`, `length`, `half_length`, `inverse_tensor`, `inverse_mass`) for the host's prop objects.
- `biped_ground/grab.rs`, `grab_runtime.rs`: `SKATE2_TRACE_SKATE3_GRAB` eprintln traces.
- `footplant.rs` / `footplant/settings.rs`: `#[derive(Clone)]`, `load_plant_wipeout_settings`, test accessor.
- `offboard/skeleton_ground.rs`: `test_log::event("skate3_offboard_reset_pose")` trace.
- `respawn.rs`: `SKATE2_TRACE_SKATE3_BREADCRUMBS` eprintln; `Runtime::load` optional-field accessor.
- Core: 40+ files with trailing-comma / brace / `use`-order only (ground_job, ground_sync, surface_frame, movement_*, slide, ground_entry, landing_state, position_output, board_possession/*, biped_air/*, air_launch, grab_scene/*, contact_correction tests).
- S2-only `player/skitching.rs`: see B11 (state kernel, not wired for walking).

## TEST items (one line each)
- `#[cfg(test)]` -> `#[cfg(any())]` (tests disabled in S2): `respawn.rs`, `teleport_state.rs` (`Checkpoint` field), `input_teleport.rs`, `climbing/{mod,ledge}.rs`, `biped_ground/{entry,grab_runtime}.rs`, `offboard/{air_selector,board_manager,contact_toolkit,ground_input,ground_query,hand_drives,runtime,settings,skeleton_ground,skeleton_ground/frames}.rs`.
- New S2 tests: `teleport_state.rs` marker_reset_tests (reveals B1: off-board target survives Teleporting + PhysicsGround, cleared by BipedGround; on-board target survives BipedAir, cleared by PhysicsGround; completion must not replay the external reset); core `player/tests/respawn.rs` (`suggestion_keeps_the_history_and_takes_the_newest_entry_the_living_world_accepts`: calls ground, occupants only, history len stays 3; `a_new_actor_restarts_at_its_spawn_and_takes_over_the_actor_ring`: import keeps newest 32, `import(&[])` then `automatic` falls to `initial` with stance 1).
- All other core `*/tests.rs` / `*_tests.rs` diffs: trailing commas only.
