# Engine-core delta: R (skate 3 recomp) vs S2 (skate 2 rust rewrite vendor) vs our C++ port

Scope: skate-core physics/riding/air/input/animation/player-wipeout/triggers + skate-dynamics (all 120 files in C_files.txt).
Method: statement diff with whitespace, comments, `use`/`mod` lines AND trailing commas before `)`/`}`/`]` stripped (S2 was run through a newer rustfmt: trailing commas, import order, closure/match-arm brace wrapping). After that normalisation 63 of the 118 shared files have NO remaining difference, and the rest are listed below. Every remaining hunk was read against the real files. All 5 skate-dynamics files (deformation.rs, solid.rs, lib.rs, definition_codec.rs, model.rs) are rustfmt-only: no difference.

Key finding: the S2 delta in core is SMALL. Real behaviour changes are all in (a) the controller/intention layer (new intents NoInput, ExitGrind, AutoPumpAngle/AutoPumpMag, input quantisation), (b) one foot-IK input, (c) hippy removal in ground jump, (d) attached-body contact routing in board ground. No solver, contact-generation, skeleton-body, grind-contact, grind-force, wipeout-state, crouching, playback or phase-blend arithmetic changed at all (all those files are format-only).

## Summary table (most important first)

| id | title | C++ status | action |
|----|-------|-----------|--------|
| C1 | `NoInput` intent now emitted (new `riding_intentions::no_input`) | NOT emitted anywhere; ours = R. Coasting "NoInput" friction (`FrictionVsSpeed_NoInput`, `NoInputTime`) and spawn-pin `controls_seen` never fire | PORT S2 (high impact on speed decay) |
| C2 | `ExitGrind` intent emitted on rising edge of push-left/push-right/brake | NOT emitted; ours = R. `flags_2476` 0x20000000 never set so `user_exit` in grind_state.cpp:470 never true | PORT S2 |
| C3 | `AutoPumpAngle`/`AutoPumpMag` intents emitted (stick pump) | NOT emitted; ours = R. Stick auto-pump (crouching.cpp / riding.cpp:282) is permanently idle in the viewer | PORT S2 |
| C4 | PlayerInputData Pack/Unpack quantisation of the whole controller line (TU3 828E1F98 / 828E2260) | ours quantises only the right-stick gesture sample (gesture.cpp:361-371, "code site not found"); left stick, triggers not quantised | PORT S2 `round_trip`; drop gesture.cpp's own trunc |
| C5 | Foot-IK support-failed test reads toe contact normal y, not hips world y | ours = R (hips y > 0.7: nearly always true) | PORT S2 field + needs a producer (TU3 check) |
| C6 | Ground jump: hippy branch removed (82D93618 has none) | already = S2 (listing transcription, hippy heights "not copied") | none |
| C7 | Board reports drop contacts with the board's own skater's bodies (`owned_attached`, 82768418) | different mechanism: ours skips own-entity records inside BoardGround after closing/projection (82C07F30..7F4C) | TU3 check (see C7) |
| C8 | BoardGround `update_with_groups`: attached-body group classification -> collision_flags bits 27-30, wheel-normal invalidation, `end_on` | not ported (BoardContactReport has no other_group); latent, even the S2 host never calls it | low priority; port if attached bodies (props, other skaters) are added |
| C9 | S2-only `object_intentions.rs` (OB_ObjectMvZ/X/Rot producer, 8259C4B0) | not ported (only test attributes set by hand) | port only if off-board object carry is wanted |
| C10 | S2-only `player_input_data.rs` | = C4 (this is the file implementing it) | see C4 |

HOST/TEST/format-only items follow after the BEHAVIOUR detail.

---

## BEHAVIOUR items

### C1  `NoInput` intent (new `riding_intentions::no_input`)
1. id C1, "NoInput intent emitted".
2. S2: `input/riding_intentions.rs:59-81` (fn), caller in the Skate 2 host `crates/skate2-core/src/physics/modes/skate3/physics/animation_phase.rs:381-389`. R: no counterpart (R's `produce` never emits it; the attribute handler for `NoInput` exists in R's scalar_attributes but nothing feeds it).
3. R: never emits `NoInput`. S2:
   ```
   no_input(controller, pushing, air_reckoning_active) =
     !( axis(7)!=0 || axis(8)!=0 || axis(9)!=0 || axis(10)!=0      // words[7..10] = left X/Y, right X/Y
        || held(20) || pushing
        || axis(11)==1.0 || axis(12)==1.0 || axis(11)>0.0 || axis(12)>0.0   // triggers words[11], [12]
        || held(28)
        || toggle )
   held(b)  = words[13] & (1<<b) != 0                 // current buttons
   toggle   = !air_reckoning_active && !held(29) && held(22)
   ```
   Host use: after ALL other Fill producers (riding, grind, offboard analog/discrete) ran, `pushing = action_intents has "NewPush" || has "Pushing"` (i.e. final push after automatic push AND the actor-bit-6 simultaneous-push suppression), then `if no_input(&controller, pushing, physical.air.use_air_reckoning_452 != 0) { action_intents.insert("NoInput", 1.0) }`. The motion graph turns it into the `NoInput` attribute (scalar attribute -> Processed 2472 bit 23, 0x00800000).
4. TU3: "Fill 8259A6C0..A75C, emitted at 8259ADC8 as `NoInput` 1.0" (Fill = ActionGraphInputListener::Fill 825999F0).
5. Ours: `animation/input/src/intentions.cpp:12-110` (`produce_riding`) = R; `animation/input/src/listener.cpp:10-37` has no NoInput; `ListenerContext::air_reckoning_active` (listener.hpp:34) already exists. Consumers already ported and waiting: `tools/deck_viewer/graph_skater.cpp:1445` (NoInput -> flags_2472 0x00800000), `main.cpp:3195` (`time_since_input_1348` advances only while the bit is set), `ground_riding.hpp:462` (`elapsed_without_input > no_input_delay` -> subtract `no_input_friction(speed)*dt` from target speed) and `ground_riding.hpp:730` (`controls_seen = ... (flags_2472 & 0x800000)==0`, so with the bit never set the pin-to-spawn logic believes controls were seen immediately). Net effect today: the no-input coasting friction never applies -> the skater coasts too long / too fast with the stick released; spawn pinning latches off at once.
6. Action: PORT S2. Add `bool no_input(const DerivedControllerInput&, bool pushing, bool air_reckoning_active)` next to `produce_riding`; in `InputListener::tick` after `produce_offboard_discrete` (end of tick, matching S2 order) compute `pushing` from `out.action_intents`/`out.published` containing "NewPush" or "Pushing" and publish `{"NoInput",1.0f}`. No TU3 check strictly needed (S2 cites the listing ranges), but cheap sanity check: confirm that `held(29)` and `held(22)` ("board toggle") match the 8259A6C0..A75C bit tests and that `axis(11)==1.0 || ... >0.0` ordering is irrelevant (pure OR).

### C2  `ExitGrind` intent
1. id C2.
2. S2: `input/riding_intentions.rs:134-138`. R: `input/riding_intentions.rs` after line ~70 (nothing emitted).
3. R: not emitted. S2, inside `produce`, right after the `Brake` emission:
   ```
   let rising = |bit| current & (1<<bit) != 0 && previous & (1<<bit) == 0;   // previous=words[6], current=words[13]; NOT gated by `allowed`/actor flags
   if rising(23) || rising(21) || rising(20) { emit("ExitGrind", 1.0); }
   ```
   Output order: Brake, ExitGrind, [AutoPump*], NewPush, ... Vec capacity 17 -> 20 (no behavioural effect).
4. TU3: "8259A214..A2C8, emitted at 8259AAA4: a new press of either push button or the brake."
5. Ours: intentions.cpp:44-47 = R (no ExitGrind). Consumer present: `graph_skater.cpp:1323` (`ExitGrind` -> `attribute_flags_2476 |= 0x20000000`), `grind_state.cpp:470` (`user_exit = (p.flags_2476 & 0x20000000) && (!slide_family || kind_1464==2)`). Because the intent is never produced, user-initiated grind exit by pressing push/brake never fires in the viewer.
6. Action: PORT S2: add the three-line rising-edge emit after Brake in `produce_riding`; update `output.reserve`. Add a unit test mirroring input_unit_tests.cpp:318 style (rising only, not held).

### C3  `AutoPumpAngle` / `AutoPumpMag` intents
1. id C3.
2. S2: `input/riding_intentions.rs:139-144`. R: none.
3. S2, after ExitGrind: `if !(preferences.automatic_push_enabled && allowed) && (left[0] != 0.0 || left[1] != 0.0) { emit("AutoPumpAngle", from_forward); emit("AutoPumpMag", length); }` where `from_forward` and `length` are the already computed `pi - angle` / `-pi - angle` (0x40490fdb) and `magnitude(fma(y,y,x*x))` used by the automatic push. Note `allowed` is `actor_flags & (1<<11) == 0`.
4. TU3: "8259A510..A53C, emitted at 8259AD94: the left stick's angle from forward and its magnitude drive the stick pump, unless the automatic push owns the stick."
5. Ours: intentions.cpp:27-29 computes `from_forward`/`length` but never emits. Consumer exists: `animation/host/src/motion/riding.cpp:282` reads `motion_intent("AutoPumpAngle"/"AutoPumpMag")` into `crouching::Intents` (crouching.cpp:47-63 auto-pump state machine, `NewAutoPump` packet at riding.cpp:292). Only `tests/motion_family_riding.cpp:714` injects them. So in the live viewer stick-driven auto-pump/crouch never happens.
6. Action: PORT S2 (same edit as C2). Also port the S2 `automatic_push`/`choose_automatic_push` split only if wanted: it is a pure refactor (HOST/TEST) with identical gate (`enabled && allowed && !manual && |from_forward|<0.6 && length>0.8`).

### C4  PlayerInputData Pack/Unpack quantisation of the controller line (S2-only file `input/player_input_data.rs`)
1. id C4.
2. S2: `input/player_input_data.rs:1-59` (whole file, S2-only); wired in the host at `crates/skate2-core/src/physics/modes/skate3/input/controllers.rs:115-118`: `HistoryRecord::new(&player_input_data::round_trip(&xbox::convert(&packet.state, byte13)))`. R: absent (R feeds `xbox::convert` output straight into the pad history).
3. S2 `round_trip(buttons:[f32;24])->[f32;24]` (constants ONE_127TH = f32::from_bits(0x3C01_0204), ONE_255TH = f32::from_bits(0x3B80_8081)):
   - slots 0..10 and 12..16 (buttons): `if v > 0.0 {1.0} else {0.0}`.
   - slots 10, 11 (triggers): `packed = (v * 255.0) as i64 as u8; out = f32::from(packed) * ONE_255TH` (truncate toward zero).
   - stick pairs (16,17) (18,19) (20,21) (22,23): `packed = ((pos - neg) * 127.0) as i32 as i8`; `out[pos] = if packed>0 { packed * ONE_127TH } else 0`; `out[neg] = if packed<0 { packed * -ONE_127TH } else 0`.
   Test values cite TU3 recomp measurements: Processed+2712 with sThumbLX injected: raw 9830/13107/16384/19661/22938/26214/29491 -> 9/27/45/63/81/99/117 steps of 1/127; `i16::MAX` -> exactly 1.0 (after convert's dead-zone scaling).
4. TU3: `Sk8::PlayerInputData::Pack` 0x828E1F98, `Unpack` 0x828E2260; `PlayerUI::Update` 0x82898920 packs, `GameInputSK8::OnCommand` 0x82695438 unpacks ("every consumer reads the quantized values").
5. Ours: `animation/input/src/listener.cpp:46` calls `convert_xbox` (controller.cpp:32-45) and stores it unquantised. The only quantisation is `gesture.cpp:361-371` ("MEASURED, code site not found": `trunc(raw*127)/127` on the right stick for gestures). So the left stick (riding turn/pump/push gates: 0.6/0.8/0.9/0.91 thresholds, steering curves), right-stick (trick intents) and trigger values used outside gestures are continuous in ours but 1/127 and 1/255 stepped in TU3. This is a plausible cause of small steering/pump differences and of boundary cases such as `length > 0.8`.
6. Action: PORT S2 `round_trip` (put it in controller.cpp beside `convert_xbox`, call it in `PadInput::tick` between convert and `HistoryRecord`). Then REMOVE the extra `trunc(.*127)/127` in gesture.cpp:369 (double quantising an already quantised k*(1/127) value can drop to k-1 because k*0x3C010204*127 may land below k). Keep the 0.1 component dead zone (0x3dcccccd). Re-run the gesture recordings (tu3-20261031-101555 / 101712) to confirm 40/127, -43/127, 126/127 samples still come out. No new TU3 check needed; the code site is now known.

### C5  Foot IK "support failed" reads the toe contact normal, not hips Y
1. id C5.
2. S2: `animation/foot_ik/contact.rs:31-33` (field `toe_contact_normal: [f32;4]`, doc "SkeletonIK DataIn416, SkeletonCollision1152: the most vertical toe (part15/19) contact normal of the latest collision update") and `:85-86`; `animation/foot_ik/state.rs:74,157`; test field in `foot_ik/tests.rs:78`. R: `foot_ik/contact.rs:31,83-84`; `state.rs:74,157` (field `hips_world_position`).
3. R: `failed = requires_support || input.hips_world_position[1] > f32::from_bits(0x3F33_3333)` (0.7). S2: identical expression with `input.toe_contact_normal[1]`. Same slot (DataIn416) and same threshold; R mis-labelled the source as the hips position. A hip height in world metres is almost always > 0.7, so in R the branch is effectively "always failed"; a normal's Y > 0.7 means a mostly horizontal toe contact.
4. TU3 cited: SkeletonIK DataIn+416 / SkeletonCollision+1152 (no instruction addresses in the change).
5. Ours = R: `tools/deck_viewer/foot_ik.hpp:493,569` (`failed = requires_support || input.hips_world_position[1] > bits(0x3F333333u)`), copied at :936,:976,:1283,:1322; fed in `tools/deck_viewer/main.cpp:4409` from the hips body part (`skater_part_transform(parts[23]...)` translation). Also `foot_ik_vs_rust.cpp:159` randomises the field.
6. Action: PORT S2 (rename field to `toe_contact_normal`) AND supply a real producer. The vendor core has no producer either (the Skate 2 host feeds it); needs a TU3 listing check: find the store to `SkeletonCollision+1152` (0x480) in the skeleton-collision update (the contact loop that tracks "most vertical normal among parts 15 and 19", i.e. the toe bodies) and the copy into SkeletonIK DataIn+416 (0x1A0); confirm it is reset each update (zero vs previous kept) and what it holds with no toe contact (initial value gates `y > 0.7`). Our `skeleton_feedback.hpp` collision feedback (SkeletonCollisionFeedback, ~line 233 foot_board logic) is the natural place to compute it.

### C6  Ground jump: hippy branch removed
1. id C6.
2. S2: `air/ground_jump/mod.rs:16-22`, `types.rs` (fields `hippy_minimum_height`/`hippy_maximum_height` deleted). R: `mod.rs:17-18,36-39,49`, `types.rs:28-29`.
3. R: `hippy = flags_2480 & 0x1000 != 0`; launch if `flags_2468 & 0x00400000 != 0 || hippy`; `minimum = hippy ? hippy_minimum_height : (flags_2484 & 0x800 ? min64 : min68)`; `high` uses `hippy ? hippy_maximum_height : mode.maximum_height`. S2: launch only if `flags_2468 & 0x00400000 != 0`; minimum/maximum come only from mode (`minimum_height_64/68`, `mode.maximum_height`); comment: "A hippy jump's strength comes from Skeleton::ProcessAnimAttributes (+2624) and the board keeps the ordinary jump-mode heights".
4. TU3: 82D93618 (Toolkit_CalcGroundJump), "has no hippy branch".
5. Ours: `src/ground_jump.cpp:10-27` + `include/skate3/ground_jump.hpp:6,36` is a mechanical transcription of 82D93618 ("HippyJumpMin/MaxHeight (+440/+444) are not copied") = S2. Already correct.
6. Action: already matches S2. Nothing to do (keep the Skeleton +2624 hippy strength path, graph_skater.cpp:1596, as is).

### C7  Board contact reports exclude the board's own skater (`owned_attached`)
1. id C7.
2. S2: `physics/contact_feedback/board_reports.rs:36-69` (new parameter `owned_attached: usize`, the match arms `(Board(part), Attached(index)) if index >= owned_attached`), `physics/board_step.rs` (new `pub owned_attached: usize` field in the step state and the extra argument at the `collect` call), `physics/board_runtime.rs:269-271` (`set_owned_attached`), host call `crates/skate2-core/.../solve.rs:128`. Tests: `physics/tests/contact_reports.rs` pass `0`. R: `board_reports.rs:59-60` (`Attached(_)` always routed).
3. R: every board<->Attached pair becomes a BoardContactReport. S2: attached bodies with index < `owned_attached` (the leading attached bodies = this skater's skeleton + drive targets) are skipped (`_ => continue`) before any BoardGround use. Default 0 = R behaviour.
4. TU3: "CreateContactSpyList 0x82768418 reports no contact between two bodies of one owner (Body+32), so the board's reports leave these out."
5. Ours: different place. `tools/deck_viewer/skeleton_feedback.hpp:549-604` `BoardGround::update` skips `report.own_entity` records at 82C07F30..7F4C, but only AFTER the deck-projection range and the closing-velocity/maximum_closing_speed update (lines ~581-598), and the report still occupies one of the 16 report slots. S2 drops the report earlier (before closing velocity, projection range, 16-report cap), citing 82768418. In ours a skeleton-on-board contact still feeds `closing_velocity`, `maximum_closing_speed` and `opposing_contact`; in S2 it does not. The two TU3 sites (82768418 spy-list skip vs 82C07F38 record skip) cannot both be the only filter.
6. Action: TU3 listing check. (a) In 82768418 CreateContactSpyList confirm the owner (Body+32) equality test really removes the pair from the list handed to Skateboard's contact consumer (the one `board_reports.rs`/82C07D20 reads), and for which body kinds (skeleton parts only, or also drive-target/hat bodies). (b) If yes, the 82C07F30..7F4C skip is dead code and ours should drop own-entity reports before closing velocity/projection (move `if (report.own_entity) continue;` above `const float closing`, and don't count them toward the 16 cap). (c) If 82768418 does not filter (e.g. only the physics-event spy list, not the board's contact record list), keep ours.

### C8  BoardGround: attached-body group classification (`update_with_groups`, `end_on`)
1. id C8.
2. S2: `physics/board_ground.rs:20-39` (`end_on`), `:217-234` (`update` now delegates), `:236-307` (`update_with_groups`), test `physics/tests/board_ground.rs` (`attached_groups_classify_board_contacts`). R: `physics/board_ground.rs:183-196` (`update` has no group logic).
3. R: nothing. S2, per attached-body report, if `group(index)` returns `Some(g)`:
   - `g == 4 && end_on(deck, report.position)`: `collision_flags |= 1<<30` ("another skater's board met along this deck's length"). `end_on`: offset = point - deck.translation; flatten onto deck plane (remove component along deck column 1); `inverse_length_squared(squared, 2)`; if `squared==0` -> length 0 else `squared*inverse`; direction = `scale(flat,inverse)` if `length > f32::from_bits(0x3586_37bd)` else zero; true if `|dot(direction, deck column 2)| > f32::from_bits(0x3f6b_851f)` (0.92).
   - `g == 13 || g == 14`: `collision_flags |= 1<<29`; and if part index `i < 4`, `valid_wheel_normals[i] = false`.
   - `g == 12`: `|= 1<<28`.  `g == 11`: `|= 1<<27`.
   Inserted after the closing-velocity block and before the surface-12 (`bit 25`) check. `update()` passes `RetailAffineTransform::IDENTITY` and `|_| None`, so behaviour without groups = R. Also `collision_flags &= 0x01ff_ffff` already clears bits 25-31 (unchanged).
4. TU3: 82C07F54..80CC (group switch), 82C07F48 (other Body+24 group), 82C07F68 (deck transform), 82C07F74..8018 (end-on test), 82C08044..80A0 (bit 26 set by owner flag SkateboardBody+0x20C0 bit 6: deliberately NOT ported, "no port consumer reads").  830BD350 is the length threshold (0x358637bd).
5. Ours: `skeleton_feedback.hpp:549-` `BoardGround::update` = R (no group handling; `BoardContactReport` has `own_entity` but no `other_group`). Not ported. Even the Skate 2 host does not call `update_with_groups` yet, so it is a latent feature.
6. Action: PORT S2 when attached bodies other than the rider appear (props/vehicles/other skaters). Verify against TU3 82C07F54..80CC that group values 4/11/12/13/14 and the bit assignments (27..30) are right before relying on them; also check 82C08044..80A0 for the bit-26 owner-flag rule since ours uses 0x04000000 elsewhere (offboard_possession.hpp:1174 sets it from a different source).

### C9  S2-only `input/object_intentions.rs` (OB_ObjectMv producer)
1. id C9. S2 `input/object_intentions.rs:1-95` (S2-only; declared `pub mod object_intentions` in input/mod.rs:30).
2. What it does: `Curves::produce(&DerivedControllerInput) -> [RidingIntent;3]` publishing `OB_ObjectMvZ`, `OB_ObjectMvX`, `OB_ObjectMvRot` (in that order). If the left stick is non-zero: `angle = left_stick_angle(x,z)`, `graph_input = |angle| * f32::from_bits(0x3ea2_f983)` (1/pi), `rotation = (rotate.evaluate(graph_input) * sign(angle>=0?1:-1)) * magnitude(fma(z,z,x*x))`, `move_x = x_curve(graph_input) * x`, `move_z = z_curve(graph_input) * z`. Always: `rotation += right_x` (words[9]), clamped to [-1,1] via `-1 - rotation >= 0 ? -1 : rotation` then `1 - rotation >= 0 ? rotation : 1`. Not gated on actor flags; published even with the stick centred.
3. TU3: "Fill825999F0 -> object/BodyAdjust producer 8259C4B0", curve gate at 8259C500, centred publish at 8259C768, reciprocal-pi constant at 822F8610, graph-input 8259C694/6F0/750. "OnBoardGeneral also consumes these intents for footplant release steering."
4. Ours: not ported. `OB_ObjectMvX/Z/Rot` appear only as hand-set attributes in `animation/host/tests/action_reference_tests.cpp:296,304` and `action_unit_tests.cpp:177`. Neither R nor the vendor core calls it (only the file exists); it is a Skate 2 host feature seam.
5. Action: low priority. If off-board object carry/footplant release steering is exercised, port it (needs the three PointGraph curves from the object-adjust settings; locate their data source in TU3 near 8259C4B0).

---

## HOST / plumbing (no effect on simulated values)

- `physics/board_world.rs`: `PreparedTriangles` (+`new`, `concatenate`, `triangles()`, `triangle_bounds()`), `BoardWorld::from_prepared`, `with_query_metadata_profiled`, `with_prepared_query_metadata_profiled`, `WorldConstructionTimings`, `prepared_triangle_range`, `triangle_bounds()`, `replace_static_geometry` (keeps `external` queries across a streamed static-world swap). `BoardWorld::new` now = `from_prepared(PreparedTriangles::new(..))`; per-triangle bounds are the same values computed earlier. `external_line`/volume-bounds hunks are formatting. No change to any contact query. `physics/board_world/tests.rs`, `physics/tests/board_world.rs`: nothing.
- `physics/board_runtime.rs` `set_owned_attached` and `physics/board_step.rs` `owned_attached` field: plumbing for C7 (default 0 = R).
- `physics/skeleton_root.rs`: `orthonormalize`, `inverse_rigid` `pub(crate)` -> `pub`.
- `physics/skeleton_landing_on_board.rs`, `physics/skeleton_body/{mod,runtime,joints,drive_dynamics}.rs`, `physics/joint_records.rs`, `physics/phase.rs`, `physics/filtered_state.rs`, `physics/grind_contact*.rs`, `physics/grind_forces*.rs`, `physics/solver/contact_build/geometry.rs`, `physics/world_contact/*`, `physics/board_motion_output.rs`, `riding/ground_orientation.rs`, `animation/{crouching,channel_playback,playback_clip,pose_trajectory,skeleton_input/process_attributes}.rs`, `air/{state/mod,trajectory/grind}.rs`, `player/input_phase/{mod,runtime}.rs`, `player/wipeout/air.rs`, `player/wipeout_state/profiles.rs`: import reordering, trailing commas, closure/match-arm brace wrapping, module declaration order, `continue;` vs `continue` only. The only 2 non-rustfmt tokens in the skeleton_body group are the `mod.rs` `mod collision_filter;` move.
- `air/known/trajectory.rs`: new `pub fn perfect_body_flip_target(collision_time) = PERFECT_FLIP_NUMERATOR / collision_time` (82D35508 InitTrajectoryInfo Perfect branch); the old inline expression is replaced by a call. Same value.
- `player/wipeout/{common,ground,data,mod}.rs`: `check_plant` refactored into `check_plant_input(&Settings, &PlantInput, request closure)` using new `PlantInput`/`PlantContact` observation structs, plus `common::force_values` / `common::closing_values` that take plain arrays. Semantics unchanged: closing velocity is still only evaluated when `board_contact` (`contact: Some(..)` iff `f.board_contact`), request order (18 | 1 | 0 chain, then 2 and optionally 0) and the thresholds (`s.ground.max_squash`, `s.air.max_displacement`, `max_contact`, `max_arm_contact`, `xz_trick`, `y_trick`, force gate `(f, 1.0, 20.0)`) are identical. Our `wipeout.hpp` needs nothing.
- `input/riding_intentions.rs`: `automatic_push`/`choose_automatic_push` extraction is a pure refactor of the existing gate (see C3 note); `produce` now calls `choose_automatic_push(from_forward, length, right||left_push||new_right||new_left, allowed, prefs)`.

## TEST-only

- `physics/skeleton_body/tests/collision_feedback.rs`: new `offboard_ground_filter_retains_its_height_boundary_for_moving_bodies` (contact height 0.0/0.299 rejected, 0.3/1.0 admitted when offboard; group-8 flag and impulse). Reveals the offboard ground filter threshold 0.3 that R already had; ours has it (`skeleton_feedback.hpp:401`, `in.offboard ? 0.3f : ...`). No change needed. Plus a fixture tweak: `contact.point = [0,1,0,0]` (default y=0 would now be ignored).
- `physics/tests/board_ground.rs`: new `attached_groups_classify_board_contacts` (C8: group 4 nose contact at (0.02,0.05,0.4) -> bit 30 set, side (0.3,0.05,0.05) -> not set; group 13 wheel contact -> bit 29 and `valid_wheel_normals[RightFrontWheel]=false`; plain `update` leaves bits 27-30 clear).
- `physics/tests/contact_reports.rs`: `collect(..., &[], 0, 60.0)` (new arg).
- `player/wipeout/tests.rs`: `plant_observation_boundary_keeps_contact_rotation_and_duplicate_force_triggers` (two separate force-trigger requests: events `[(0,0),(2,0),(0,0)]`, count 3, mode 3).
- `input/riding_intentions.rs` `automatic_push_tests`: gate boundaries for both feet (stick `[0,1]` ok; `[0,0]`, `[0,-1]`, `[1,0]`, `[0,0.7]`, NaN rejected; manual push, disallowed actor, disabled preference reject); a held manual push suppresses the automatic one for the other foot.
- `animation/foot_ik/tests.rs`: field rename (C5). `physics/tests/board_step.rs`: module order.
- All other `*_tests.rs` / `tests/*.rs` in the list (gameplay_map_tests, skeleton_input/tests, grind_contact tests, grind_forces tests, hook_step, posture tests, riding/tests/ground_orientation, ...): formatting only, expected values unchanged.

## Files in the list with NO remaining difference after normalisation (rustfmt only)
physics/board_world/tests.rs, physics/tests/{board_world,hook_step,skeleton_landing}.rs, physics/grind_contact/{families,admission_tests,entry_tests,investigator_tests,manager_tests,tests}.rs, physics/grind_forces/{noise,reckoning,slide,tests}.rs, physics/{deck_angular_correction,drive_frames,manual/controller}.rs, physics/skeleton_body/{construction,drive_frames,record}.rs, physics/world_contact/{primitive_query,triangle_box_sat}.rs, riding/{ground_contact_response,tests/ground_orientation}.rs (ground_orientation.rs itself differs only in import order), air/reckoning/mod.rs, air/trajectory/grind_surface{,/classify,/landing,/tests}.rs, animation/{intent_filter,intent_filter/tests,manual,phase_blend,playback_attributes,playback_parameters,playback_transition,playback_tree,pose_add,pose_mirror,posture/tests,pumping_channel,skeleton_input/attribute_finalization,skeleton_input/contact_events,skeleton_input/extended_attributes,tests/pose_sample_vbr}.rs, input/{body_flip_signal,gameplay_map,gameplay_map_tests,manual_intentions,offboard_intentions,offboard_intentions/tests,riding_intentions_tests,trick_intentions}.rs, player/{input_phase/pose_output,wipeout_state/{body,control_air,drives,math,recovery,response}}.rs, triggers.rs, and all five skate-dynamics files. In particular, crouching.rs, playback_*.rs, phase_blend.rs, channel_playback.rs, grind_contact/*, grind_forces/*, skeleton_body construction/runtime/joints/drive_dynamics/collision_feedback, wipeout_state/*, filtered_state.rs and ground_orientation.rs are arithmetically identical between R and S2.

## Recommended port order
1. C1 + C2 + C3 (one edit in intentions.cpp/listener.cpp; consumers already exist and are currently starved).
2. C4 (input quantisation; remove gesture.cpp's own truncation).
3. C5 (field + TU3 check of the +1152 producer).
4. C7 TU3 check, then C8/C9 only if attached bodies / object carry are in scope.
