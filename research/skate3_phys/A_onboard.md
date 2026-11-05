# On-board game physics: S2 vs R (and our C++)

Paths. R = `skate 3 recomp\crates\skate-game\src\physics` (plus `crates\skate-core\src`). S2 = `skate 2 rust rewrite\crates\skate2-core\src\physics\modes\skate3\physics` (plus `vendor\skate3-engine\crates\skate-core\src`). C++ = `skate3-phys\tools\deck_viewer\*`, `animation\*`, `src\*`.
Line numbers are from the real files, not the statement diff. Per-file statement diffs are in `...\scratchpad\s2delta\e\*.diff`.

## Result in one paragraph

Of the 64 files in `A_files.txt`, most changes are tracing, host plumbing, `#[cfg(test)]` -> `#[cfg(any())]`, or Skate 2 world integration. Only a handful change the on-board physics or animation state machine. The largest is a missing `NoInput` intent, which means our coasting (no-input) friction never engages. Next are a one-tick latency on the air-trajectory batch, the landing-quality fields no longer being reset every tick, and the foot-IK support-failure test using the foot contact normal instead of the hips Y position. Three S2 changes (hippy branch removed from `CalcGroundJump`, WipeoutControlX not negated, State83 camera remap) are already how our C++ behaves. Skate 2 puddles and shoves are Skate 2 content, not TU3 physics.

## Summary table (most important first)

| id | title | C++ status | action |
|----|-------|-----------|--------|
| A1 | Riding `NoInput` intent (Fill 8259A6C0..A75C, emitted 8259ADC8) never produced in C++ | not ported: neither R nor C++ has it; S2 adds it | port S2 (add `no_input()` to the listener, emit after the push intents are final) |
| A2 | Air-trajectory batch can only complete on a later tick than the one that submitted it | = R (completes in the same tick, `launch` then `update` back to back in main.cpp) | port S2, then re-run the nate-pop / air-length recordings |
| A3 | `landing_quality` no longer reset every tick; only reset on teleport | = R (reset every tick, `graph_skater.cpp:1065`) | port S2, check 82DE61D0 / 82DE53F0 first |
| A4 | Foot-IK support failure uses foot contact normal Y > 0.7, not hips world Y > 0.7 | = R (`hips_world_position`) | port S2 (plumbing exists: `foot_normal` is already in `skeleton_feedback.hpp`) |
| A5 | Graph sees physical category 5 (Teleport) while a respawn is pending, not only in state 702 | partial: C++ maps 702 -> 5 only | needs a check of tick ordering (graph vs. `TeleportPlayerNow`) |
| A6 | Skater parts are culled against the world by their own part group, not only the assembly group | = R (assembly group only, `src/deck_lab.cpp:236`) | port S2 when biped (off-board) parts 17/18 are active; no effect for ordinary riding |
| A7 | Skeleton collision plane override reads Processed2480 bit 0, not bit 1 (off-board only) | not ported at all (plane point is always the ground-history position) | port S2 together with the off-board work; ignore for on-board |
| A8 | `CalcGroundJump` hippy branch and HippyJump settings removed | already matches S2 (`ground_jump.hpp` is a listing transcription with no hippy branch) | none |
| A9 | `WipeoutControlX` no longer negated; stick remapped camera-relative via State83 | already matches S2 (`graph_skater.cpp:1005-1013`) | none |
| A10 | Puddle physics (drag force, wheel grip scale, wipeout request 12) | not ported | HOST (Skate 2 content); do not port |

Nothing in the list touches the places C++ was changed on purpose for TU3 recordings (HANDOFF 44/45): PreState board frame (`skeleton_root.hpp`), PhysicsAir Enter heading flag, Processed2468 bit 14, animation transition pool. The only interaction is A2: HANDOFF 44 records the nate-pop air time as 74 ticks in the port vs 60 in TU3, and A2 changes the first-airborne-tick trajectory timing. It may be related, so re-check that replay after A2.

---

## BEHAVIOUR items

### A1. Riding `NoInput` intent
- S2: `animation_phase.rs:382-389`. R: nothing; in R it would sit after the produce loops, around `animation_phase.rs:319`. Core function: S2 `vendor/.../skate-core/src/input/riding_intentions.rs:59-81` (`no_input`). R's `riding_intentions.rs` has no such function.
- R: no `NoInput` intent is ever put into `action_intents`.
- S2: after all producers run, `pushing = action_intents has "NewPush" or "Pushing"`, then
  `if no_input(&controls.controller, pushing, physical.air.use_air_reckoning_452 != 0) { action_intents.insert("NoInput", 1.0) }`.
  `no_input` is true when none of these hold: stick axes 7, 8, 9, 10 non-zero; word 13 bit 20 (brake) held; `pushing`; trigger axes 11/12 == 1.0 or > 0.0; bit 28 (RB) held; or the board toggle (`!air_reckoning && !bit29 && bit22`).
- TU3 cited: "TU3 Fill 8259A6C0..A75C, emitted at 8259ADC8 as `NoInput` 1.0".
- Effect: the motion graph attaches it as the `NoInput` attribute. That sets `Processed2472` bit 23, which drives the coasting friction timer (`physics_friction` `NoInputTime` and `FrictionVsSpeed_NoInput`). In S2, riding with no input decelerates by that curve.
- C++ counterpart: `animation/input/src/listener.cpp:19-35` builds the intent list, and `animation/input/src/intentions.cpp:12-101` (`produce_riding`) has no `NoInput`. The consumer exists: `graph_skater.cpp:1445` (`kNoInput` -> `flags_2472 |= 0x0080'0000`), `main.cpp:3195`, and `ground_riding.hpp:462/902-903` (`no_input_friction`). Because nothing emits the intent, the consumer only ever sees it if the graph produces it on its own, and no code path does. **Ours differs from both R and S2.**
- Action: port S2. Add a `no_input` function next to `produce_riding`, called from `InputListener::tick` after the riding, manual, gesture, grind and offboard-discrete producers. The "pushing" input is any final `NewPush` or `Pushing` intent in `out.action_intents` after the automatic-push and simultaneous-push suppression. To confirm: compare coasting deceleration against a TU3 recording with a hands-off roll.

### A2. Air-trajectory batch completes at least one tick after submission
- S2: `air_trajectory/mod.rs:25` (new field `submitted_tick`), `:82-84` (`begin_tick`), `:95-97` (gate), `:154` (`submitted_tick = tick` inside `submit`). `frame.rs:45` calls `skater.trajectory.begin_tick(tick)` at the start of every tick. R: `air_trajectory/mod.rs:66-68` and no tick counters.
- R: `update()` completes any `pending_results` immediately, including a batch that `launch()` submitted earlier in the same tick.
- S2: `if pending_results.is_none() || submitted_tick == tick { return update_without_completion() }`. A batch submitted in tick N is first completed in tick N+1 or later. The second-pass submit after completion also stamps the current tick.
- TU3 cited: none near the change. Related text in `frame.rs:66-68`: "8285A06C/A080 completes prior trajectory batches, then A0D0 calls Player slot16=82DB3C78". Selector update is 82D68800 (comment in `air_trajectory.hpp`).
- Also added in the same file (HOST): `SKATE2_DIAGNOSTIC_TRAJECTORY_MAX_TIME` env override, `trace_launch`.
- C++ counterpart: `air_trajectory.cpp:1219-1230` (`launch`), `:1223-1233` (`update`). There is no tick gate. `main.cpp:2441-2442` and `:2747-2748` call `trajectory->launch(...)` and then `trajectory->update(...)` back to back, so the C++ completes the batch in the launch tick. **= R.**
- Action: port S2 (add a tick stamp and `begin_tick`), then re-run the HANDOFF 44 nate-pop replay (air 74 ticks vs TU3 60) and the HANDOFF 45 hand-back replay. Check that the first `PhysicsAir` tick still follows the COM trajectory (Processed2468 bit 14 fix) after the latency change. A TU3 listing check of the Update 82D68800 call sites vs the 8285A06C world completion would settle which call order is correct.

### A3. `landing_quality` retained between ticks
- S2: `animation_phase.rs:427-431` (comment, no reset) and `frame.rs:129-132` (reset inside the teleport branch only). R: `animation_phase.rs:353-356` (`skater.landing_quality = Default::default();` every tick before the update).
- R: resets the whole `landing_quality::Output` every tick, then recomputes it only when `filtered_output` is present.
- S2: no per-tick reset. Comment: "CalcLandingQuality 82DE61D0 retains its conditioner fields on nonlanding frames. They are not part of ProcessOutput's per-frame packet reset: the delayed air reward must still see the completed landing analysis." It is reset to `Default` only when the skater teleports ("PhysicsConditioner Reset 82DE3F38").
- TU3 cited: 82DE61D0 (CalcLandingQuality), 82DE53F0 (ProcessOutput, in the R comment), 82DE3F38 (conditioner Reset).
- C++ counterpart: `graph_skater.cpp:1065-1068` creates `core::landing_quality::Output landing{}` fresh each tick ("reset every tick (publish_feedback)") and feeds `m.landing_physical = {animation_height, landing.spin_92, landing.landing_type_96, ...}`. **= R.**
- Effect: after a landing, the landing type and spin stay readable on later ticks (animation landing graph, air reward) instead of reverting to zero on the next tick.
- Action: needs a TU3 listing check of 82DE61D0: which output fields it writes only on a landing frame, and whether 82DE53F0 zeroes them. If 82DE61D0 keeps them, keep a persistent `Output` in the skater state and reset it on teleport only (port S2).

### A4. Foot-IK support failure test
- S2: `skate-core/src/animation/foot_ik/contact.rs:84-86` (`failed = requires_support || input.toe_contact_normal[1] > f32::from_bits(0x3F33_3333)`; 0x3F333333 = 0.7). R: `skate-core/src/animation/foot_ik/contact.rs:82-84`, `hips_world_position[1] > f32::from_bits(0x3F33_3333)`.
- Plumbing S2: `skeleton_input_general.rs:86-101` (`if p.state_2508 != 702 { owners.ik.toe_contact_normal = collision.toe_contact_normal_1152 }`, comment "GeneralUpdate82BDCAF8 skips UpdateIKData for 702"), `foot_ik.rs:27/41/83/177`, `input_phase.rs:191` (`toe_contact_normal_1152: skater.collision_feedback.foot_normal`), `skeleton_input_runtime.rs:37`, `wipeout_states/skeleton.rs:86`. Source of the value: `skate-core/.../skeleton_body/collision_update.rs:248` (`foot_normal` = highest-Y normal among contacts of parts 15 or 19 that are not ragdoll); initial value `[0, 1, 0, 0]` in `collision_feedback.rs:192`, cleared to zeros each update at `collision_update.rs:189`.
- R: the "foot not supported" branch compares the hips world position Y (`owners.body.part_transforms()[23][3]`, `skeleton_input_general.rs:86/98`) against 0.7. That is a world height, so it fires based on altitude, not on the foot surface.
- S2: compares the foot contact normal Y against 0.7, i.e. support fails when the toe sits on a steep-enough-up (flat) surface that failed the other requirement. Value is kept from the last tick when the state is 702.
- TU3 cited: 82BEFFB4..FFCC (penetration fix in the neighbouring branch, unchanged); 82BDCAF8 (GeneralUpdate, "skips UpdateIKData for 702").
- C++ counterpart: `foot_ik.hpp:569` (`failed = requires_support || input.hips_world_position[1] > bits(0x3F333333u)`), struct fields `:493`, `:936`, `:976`, `:1283`, `:1322`; fed at `main.cpp:4408-4409` from the hips part world position. **= R.** The C++ `CollisionFeedback` already tracks `foot_normal` (`skeleton_feedback.hpp:190, 381-382, 411-412`), reset to zero each update, so it only needs to be routed in.
- Action: port S2. Replace `hips_world_position` with `toe_contact_normal` (from the wipeout owner's `fb::CollisionFeedback::foot_normal`) in `foot_ik.hpp` and `main.cpp:4409`. Keep the previous value when state is 702. Affects when `support_failed_this_update` is set, which feeds `push_brake` (`skeleton_disables_push_brake`) and animation.

### A5. Pending teleport makes the graph read physical category 5
- S2: `animation_phase.rs:267-287` (also uses `manual_board_target` from `skater.teleport_state.manual_on_board()`, lines ~110, 277-284). R: `animation_phase.rs:219-229`, no override.
- R: category comes from `grind::publish(...)` and is used as is.
- S2: `resetting = pending_teleport || teleport_state.has_pending_reply() || state == Teleporting`; if `resetting`, `physical_state.category = 5`. (With a manual board target: `5` while resetting, else `1`; that part is Skate 2 host marker logic.)
- TU3 cited: none for the line itself. Comment: "TeleportPlayerNow runs in Update1, before the native graph reads that frame's filtered Teleport. Here the graph dispatches before the physics input phase, and the State61 placement (whose skeleton reset 82BE3508 clears Skeleton16420) runs while the state is still 702".
- C++ counterpart: `graph_skater.cpp:120` maps state 702 to category 5 only. The reply route is `main.cpp:3166` (`teleport_reply_pending` -> 2468 bit 1), `:4102`, `:5202`, `:5228`. Partial.
- Effect: only on the respawn tick, whether the graph starts the Teleport leaf one tick earlier.
- Action: needs a check of our tick order (does the graph read before or after the reset is consumed?). Low priority; port only if the C++ graph reads the category before the 702 state is entered on the request tick.

### A6. Skater parts culled against world by their own part group
- S2: `skeleton_colliders.rs:25-38` (`retain_world_volumes`); `collision_groups.rs` (new file, below). R: `skeleton_colliders.rs:27-35`.
- R: keeps volumes where `volume_group != 4`.
- S2: also requires `collision_groups::pair_allowed(collision.parts[part].part_group, 0)`. Comment: "8277BD40..BD7C culls Part+92 against the world assembly group 0 before the separate group/surface table. Biped legs 17/torso 18 must not generate floor impulses or soften the arm drives."
- TU3 cited: 8277BD40..BD7C. The table is the same 21-row table as R's `assembly_contacts.rs` (`0x1876fd,0,0x120001,1,0x79d1,0x1079e1,0x1079f1,0x279f1,0x1676f0,0x7101,0x5101,0x1008f0,0x1d77f1,0x233f1,0xa57f1,0,0x1000,0x6184,0x1100,0x5001,0x1965`); only its location changed. Row 17 (0x6184) and 18 (0x1100) do not have bit 0 set, so groups 17/18 never touch the world.
- C++ counterpart: `src/skater_assembly.cpp:5-8` holds the same table. `src/deck_lab.cpp:236` skips a part only if `!collision_enabled(i) || !native_collision_groups_allow(assembly_group, 0)`. It uses the assembly group for every part, not each part's group. **= R.**
- Effect: normal riding parts use the assembly group, so no change on board. It changes off-board (biped) behaviour and anything that sets per-part groups.
- Action: port S2 (use `pair_group(i)` vs 0 in the world loop) when off-board is touched. No on-board effect expected.

### A7. Collision-plane override bit (off-board)
- S2: `skeleton_feedback.rs:33-39` (`offboard && p.flags_2480 & 1 != 0`, comment "82BD8328..8334 tests the low bit of Processed+9B0 (2480)"). R: `skeleton_feedback.rs:33` (`& 2`).
- R: tests bit 1; S2: bit 0. The override replaces the contact plane point and normal with `vectors_880_896_912_928_944[0]/[1]`.
- TU3 cited: 82BD8280, 82BE2538, 82BD8328..8334.
- C++ counterpart: `wipeout_owner.hpp:571,688-689` always uses the ground-history point and `ground_normal_1216`; no 601/602 point selection and no 880 override. Not ported.
- Action: port S2 with the off-board work; irrelevant for on-board riding.

### A8. Hippy branch removed from `CalcGroundJump` (skate-core, noted because the settings load is in this tree)
- S2: `skate-core/src/air/ground_jump/mod.rs:16-22`; `ground_animation/settings.rs` loses `hippy_minimum_height` / `hippy_maximum_height` (R: `ground_animation/settings.rs:47-48`, `skate-core/.../ground_jump/mod.rs:34-50`).
- R: `hippy = flags_2480 & 0x1000`; if hippy, the jump launches without the jump flag and uses `HippyJumpMinHeight`/`MaxHeight`. S2: launches only when `flags_2468 & 0x0040_0000`, always uses the jump-mode heights.
- TU3 cited: 82D93618. Comment: "It has no hippy branch: a hippy jump's strength comes from Skeleton::ProcessAnimAttributes (+2624) and the board keeps the ordinary jump-mode heights."
- C++: `include/skate3/ground_jump.hpp:6-36` is a listing transcription with no hippy branch ("HippyJumpMin/MaxHeight (+440/+444) are not copied"). **Already matches S2.** No action.

### A9. Bail steering sign and State83 camera remap
- S2: `controls.rs:63-98` (`remap_enabled`, `graph_offboard`, `:300-302`), `:184` (no negation); `controls/bail_tests.rs` updated. R: `controls.rs:82-86` (remap only for category 500), `:172-185` (negates `WipeoutControlX`, "PC bail steering convention").
- R: the stick is camera-remapped only off-board; bail X is negated.
- S2: when on board, remap is enabled by `skater.player_state.state_flags[83-52]` (State83, published by Wipeout Fill 82D3EF84 and Footplant Fill 82D7112C); off-board it is `!grabbing && state != 503`. No negation, since the remapped stick already has the native sign.
- TU3 cited: 82898B80..BC4, 82898BC8..BE0, 82898D20.
- C++: `graph_skater.cpp:1005-1013` sets `reverse_wipeout_control_x = false` and `remap = category_12 == 500 ? !flag_304 && state_16 != 503 : publication && publication->state_83`; State83 is published at `main.cpp:4163, 4756`. **Already matches S2.** No action.

### A10. Puddle physics (Skate 2 content, listed for completeness)
- S2: `frame.rs:153-171, 296-311` (drag force, tag 20, on the deck while riding; `physics.puddle_decision`), `solve.rs` (static and dynamic friction of wheel contacts multiplied by `puddle_physics::grip_scale(depth)` when any depth > 0.003; wheel mapping RightFront->3, LeftFront->2, RightBack->1, LeftBack->0), wipeout request 12 after the solve. Not in R. Based on Skate 2 world puddle data (`crate::ui::puddle_physics`), not a TU3 mechanic. Not ported in C++. Classification: HOST, no action.

---

## Checked and found identical or equivalent

- `boneless.rs`: the S2 copy only moves the launch arithmetic into `Boneless::calculate_launch`, `configure_drive` (constants `[0x426f_ffff, 0, 0x4560_fffe, 2]` and `enable_angular_soft`) and `begin(right, anchor)` (toe 19 right, 15 left). Statement for statement the same maths as R's inline code (curves g[0..3], 10.0 speed check, 1.92 forward minimum, +0.25 up offset). No behaviour change.
- `ground_runtime/update.rs`, `ground_runtime/input.rs`: only `SKATE2_TRACE_*` logging (steer, foot force, manual turn, coast, push force), plus `#[cfg(any())]` test modules.
- `air_phase.rs`, `wipeout.rs`, `animation_phase_packet.rs` (except as below), `ground_animation/board.rs`, `player_state/selection.rs`, `revert_state.rs`, `handplant.rs`, `air_reckoning.rs`: tracing, `bevy::log` -> `crate::trace`, visibility, or loader helper only.

## HOST items (one line each)

- `frame.rs`: split into `prepare()` and `finish()` (same statement order), `PreparedFrame`, `drain_unanswered`, `respawn.request()` (host answers the respawn, R's `respawn::request` computed it inline), `camera.reset_after_teleport()`, `shove_probe::update/capture`, per-tick push-cycle logging (`SKATE2_TRACE_SKATE3_PUSH_TICKS`), scoring `advance` removed (scoring moved to the host), `landed` variable, `skater.hips_ground_start`.
- `skater.rs`: `teleported_this_tick`, `shove`, `host_contacts`, `hips_ground_start`, `pushing_follow`, scoring runtime removed, `animation_metadata` cache for linked roots, `crate::modding` path rename.
- `controls.rs`: `host_actor_input` (scripted pin of the Actor input, `skate3-runtime` feature), `object_curves` (`controls/object_settings.rs`, S2-only: inputlistener_default `Hash_9ADFC2E222938C1E/1A1A7AC37A72DF87/05BA8B52C23B3481` curves -> `object_intentions::Curves::produce`, Skate 2 objects), `update_for_physics_with_entry_camera`, `sample()` Bevy system removed, `sampled_camera_axes`, `#[derive(Resource)]` removed.
- `animation_phase.rs`: `manual_board_target` / `graph_offboard` (host marker on/off board), `host_offboard_reset`, shove-hit direction and `skater.shove.hit`, `host_actor_input.apply_map`, `external_impulse` handling.
- `animation_phase_packet.rs`: `external_impulse` profile field written to flags_10375_10496_10784[1] and vector_10480; `pub(crate)` visibility.
- `player_state.rs` / `player_state/publication.rs` / `transition.rs`: `push_style` ([mongo, regular] from Processed2468 bits 25/26 and stance), `finish_manual_reset`, `pushing_enter`, teleport target forced to `PhysicsGround`.
- `riding_outputs.rs`: `update_with_groups` (skate-core `board_ground.rs:240`): contacts with host-world bodies classified by their group (flags 0x7c00_0000, 1<<29/30 for groups 4, 13, 14). Only applies to `CollisionBody::Attached` objects, which exist only in the Skate 2 world.
- `solve.rs`, `solve/assembly_contacts.rs`, `collision_groups.rs` (S2-only: the 21-row group table moved out of `assembly_contacts.rs`, and `pair_allowed_online` which, for online play, also culls board/board, rider/rider, rider vs groups 6/7; island culling 82765EF0, flags != FLAG_Both), `world_proxies.rs` (S2-only, 118 lines: Skate 2 world moving bodies as finite-mass shadow bodies in the solve; renamed from R's `network.rs`), `solid_contacts.rs` (mesh proxies `append_meshes`, `culled()`, triangle primitives skipped as kick-tails), `skeleton_feedback.rs` (`HostContact` list, `network_proxies` -> `world_proxies`), `solve.rs` `set_owned_attached`.
- `shove_probe.rs` (S2-only, 185 lines): TU3 `PhysicalPlayerHiLOD` 0x82db3ce8 shove probe (0x82d7a440, strike zone 0x82d7a770, pedestrians via `LivingWorld::Manager` 0x826bed80); drives the shove hit and `external_physics_flag_10689`. Host feature.
- `foot_ik_queries.rs`: `start_position` captured for the hips query (output only). `render_pose.rs`: uses `animation.packet.hierarchy/local` instead of re-evaluating. `camera_output.rs`: `invert_look: camera.invert_look()`. `skeleton_input_runtime.rs` / `skeleton_input_teleport.rs`: `offboard_reset_pose_pending`. `wipeout_states/update.rs`: `turn_bail_limit` (Skate 2 mode setting that forces a teleport after a time limit). `wipeout.rs`: `plant_settings` loader; `air_reckoning.rs`: `load_assist_settings`; `air_trajectory/mod.rs`: `SKATE2_DIAGNOSTIC_TRAJECTORY_MAX_TIME`.
- `network.rs` / `camera_angle_tests.rs`: only in R (S2 renamed or dropped them).

## TEST items (one line each)

`tests/clock.rs` (new host sim-rate parity test), `controls/bail_tests.rs`, `solve/assembly_contacts_tests.rs` (`collision_group` field removed, `motion` -> `linear_velocity`), and the many `#[cfg(test)]` -> `#[cfg(any())]` switches in `ground.rs`, `input_phase.rs`, `player_input/*`, `player_state/registry.rs`, `ground_runtime/{settings,launch,entry}.rs`, `ground_phase.rs`, `grind_trick.rs`, `grind_chromosome.rs`, `grind_camera.rs`, `animation_grind.rs`, `dev_trace_buffer.rs`, `handplant/trajectory.rs`, `wipeout_states/{mod,skeleton}.rs`, `riding_outputs/ground_input.rs`, `revert_state.rs`. (`foot_ik_queries.rs` and `solid_contacts.rs` also disable their tests and switch `crate::modding::bridge::MovingQueries` to `moving_queries::MovingQueries::new`, HOST.)
