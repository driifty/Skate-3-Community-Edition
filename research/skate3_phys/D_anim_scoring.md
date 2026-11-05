# S2 vs R vs our C++: animation integration, input/gestures and trick scoring

Read-only research. Nothing was edited, built or run. "S2" is the Skate 2 Rust port's Skate 3 mode, "R" is the upstream recomp, "C++" is the worktree at HEAD c7cec44, "29d6cc5" is the teammate's retail scoring commit (read through `git show`; copies in the scratchpad `m\` folder).

Path shorthand
- R_GH = `skate 3 recomp\crates\skate-game\src\graph_host`
- S2_GH = `skate 2 rust rewrite\crates\skate2-core\src\physics\modes\skate3\graph_host`
- S2_IN = `...\physics\modes\skate3\input`
- S2_V = `skate 2 rust rewrite\vendor\skate3-engine\crates\skate-core\src` (the engine copy S2's Skate 3 mode links; `skate3_core` is this crate)
- S2_SC = `skate 2 rust rewrite\crates\skate2-core\src\physics\player\output\conditioning\scoring`
- CPP = `skate3-phys` (animation\..., tools\deck_viewer\...)

## 0. Key findings in one paragraph

1. Input and gestures: S2's flick-it recogniser files (`gesture_input.rs`, `gesture_mapping.rs`, `gesture_catalog.rs`, core `input/gesture.rs`, `trick_intentions.rs`) are identical to R apart from formatting. The only recogniser-relevant change is where S2 puts the 1/127 stick truncation. S2 does it for every pad consumer, at the platform layer, and cites the code site (TU3 `PlayerInputData::Pack` 0x828E1F98 / `Unpack` 0x828E2260). Our C++ does it only inside `GestureInput::publish` (HANDOFF 44 FIX 3: "code site not found").
2. S2 does NOT have our transition-node pool (FIX 1). S2 `play()` is R's `play()` (no 4-node/3-blend caps; `under` nests under the top-level transition). We are ahead of S2 there.
3. Real behaviour gaps in C++ found in S2: the `NoInput`, `ExitGrind`, `AutoPumpAngle`, `AutoPumpMag` action-graph intents are never produced; the Shove channel ignores its attributes (so the strike attribute never reaches physics); landing-quality output is reset every tick (S2 keeps it until the next landing); the MovingObject behaviour is a stub.
4. Scoring: S2 scores Skate 3 with the Skate 2 `ScoreModule` engine, fed with Skate 3 data, plus about 20 `skate3_enabled()` branches that are TU3-address-cited corrections. C++ HEAD has no scoring at all (base points of a trick when its name is first published, multiplier fixed at 1). The teammate's 29d6cc5 engine is a generic Score2 port (Skate 1 source + Skate 2 rewrite, "nothing verified against the Skate 3 XEX") and differs from S2 in the areas listed in section 3.
5. R also has its own TU3 scoring port (`scoring_runtime.rs`, 822 lines, plus `skate-core/src/scoring/*`). S2 replaced it, and kept only `rotation.rs` (identical to R's).

## 1. Summary table (most important first)

C++ status columns: HEAD = this worktree, 29d6cc5 = teammate scoring. "= R" means our C++ matches R, "= S2" matches S2.

| id | title | C++ status | action |
|---|---|---|---|
| D1 | Pad-wide PlayerInputData quantisation (sticks 1/127, triggers 1/255) | HEAD: gestures only (gesture.cpp:358-374); other consumers un-quantised (= R) | Move into `PadInput::tick` (listener.cpp:46); delete the gesture-local trunc (do not stack the two) |
| D2 | `NoInput` / `ExitGrind` / `AutoPumpAngle` / `AutoPumpMag` intents | not ported (= R) | Port S2 `no_input` + the two rising-edge/pump emits into `produce_riding` and feed `NoInput` from `PadInput` |
| D3 | Shove channel `use_attributes` | = R (false) | Set `!anticipation` in hand.cpp:76 |
| D4 | Landing-quality output retained between landings | = R (zeroed every tick, graph_skater.cpp:1065) | Keep it across ticks, reset on teleport only |
| S-A | Whole scoring engine | HEAD: base points only. 29d6cc5: generic Score2 | See S-series below; adopt S2's TU3 branches in 29d6cc5 |
| S1 | Collector selection override for flatground tricks (animation category) | 29d6cc5: not ported | Port module_selection.rs:62-84 rules |
| S2 | Trick conversion / `LINKS` table (darkcatch etc.) | 29d6cc5: conversions never registered | Port LINKS from R `conversions.rs`; settle consumed (.0, S2) vs base (.1, R) in IDA |
| S3 | Clean-landing factor 1.1 and sketchy rule | 29d6cc5: clean factor missing; sketchy by graph-state string | Add 0x5a2d... factor; feed CalcLandingQuality kind |
| S4 | Manual scoring rules (no speed gate, ids from bits, along-velocity 0.005 m, base not banked) | 29d6cc5: different on all four | Port ground.rs/timed.rs rules |
| S5 | Powerslide and revert banking (max(), RevertPoints) | 29d6cc5: sum, plus RevertPoints | Port ground.rs rules, drop RevertPoints |
| S6 | Rotation tracker (82DAC880/82DAC9D0) | 29d6cc5: yaw delta stand-in | Port `rotation.rs` verbatim (141 lines, identical in R and S2) |
| S7 | Air-reckoning (locked trajectory) trick-score hold, ScoreHolder+0x1C5D | not ported | Port once the scoring engine exists; C++ already has air_trajectory/known-air |
| S8 | Hippy jump / offboard collector and hippy flip bonus | 29d6cc5: not ported (hippy states mapped to air) | Port offboard.rs rules |
| S9 | Hall of Meat (WipeoutScorer 82DAE4F0) | not ported | Port wipeout_skate3.rs when HoM is wanted |
| S10 | Most-recent-trick repeat scalar timing | 29d6cc5: differs | Align with air_tricks.rs |
| S11 | Line/sequence end conditions (runout, retrieving board, manual hold) | 29d6cc5: partial | Align with module_finish.rs / module_dispatch.rs |
| S12 | Trick naming (spin/flip/cab/nollie composition) | 29d6cc5: base names only | Port R `display.rs` or S2 `hud_frame.rs:30-37` |
| S13 | Data adapter: first-collection-wins ids, enabled-type filter, id 67..69 | 29d6cc5: see detail | Verify |
| D5 | MovingObject push/pull behaviour | stub (= R) | Low priority |
| D6 | Gesture channel end when no selections are published | HEAD: throws | Optional guard |
| D7 | Offboard reset animation settle | not ported | Optional (PC host feature) |
| D8 | Transition-node pool | HEAD has it (FIX 1) | Keep; S2 has none |
| H* | Host/test items | n/a | none |

## 2. Animation integration, input and gestures

### D1 Pad-wide PlayerInputData round trip (sticks 1/127, triggers 1/255)

- S2: `S2_V\input\player_input_data.rs:1-24` (`round_trip`), applied at `S2_IN\controllers.rs:115-117` inside `Controllers::collect`, before the history cache (`self.cache[next][device] = HistoryRecord::new(&values)`).
- R: no equivalent. `controllers.rs` stores `xbox::convert(...)` directly.
- What S2 does, exactly. Buttons slots 0-9 and 12-15: `value > 0.0 -> 1.0 else 0.0`. Triggers (slots 10, 11): `packed = (v*255) as i64 as u8; out = packed * 0x3B808081`. Sticks (pairs 16/17, 18/19, 20/21, 22/23): `packed = ((pos - neg) * 127) as i32 as i8` (truncate toward zero), then `out_pos = packed>0 ? packed * 0x3C010204 : 0`, `out_neg = packed<0 ? packed * -0x3C010204 : 0`.
- TU3 addresses cited: `Sk8::PlayerInputData::Pack` 0x828E1F98, `Unpack` 0x828E2260; `PlayerUI::Update` 0x82898920 packs; `GameInputSK8::OnCommand` 0x82695438 unpacks; `xbox::convert` is 8296D5F8, device byte 13 is 8296D480. S2's test comment: "TU3 recomp, Processed +2712 with sThumbLX injected: k/127 at each deflection" (raw 9830/13107/16384/19661/22938/26214/29491 -> 9/27/45/63/81/99/117 steps).
- C++: `animation/input/src/gesture.cpp:358-374` truncates `raw*127` toward zero inside `GestureInput::publish` only, with the note "MEASURED, code site not found ... the step sits between the pad and 82696030". `listener.cpp:46` (`convert_xbox` into the pad history) is un-quantised, so steering/crouch/manual/trigger consumers (`produce_riding`, `produce_trick`, `produce_steering`) see plain floats.
- Status: partly ported. The gesture path is equivalent to S2 (Y negation does not change truncation toward zero). Everything else is = R, i.e. different from S2.
- Recommended action: add the same round trip to `PadInput::tick` right after `convert_xbox` (listener.cpp:46) so the history, `Pad` and all intents read quantised values, then remove the local truncation in `GestureInput::publish`. Do not keep both: `trunc(k * 0x3C010204 * 127)` can land at `k - 1` through float rounding, so a second truncation can drop a step. Keep the 0.1 component dead zone (0x3dcccccd) where it is. Re-record the Nate-pop replay (HANDOFF 44 divergence (a)) after the change.

### D2 Missing action-graph intents: NoInput, ExitGrind, AutoPumpAngle, AutoPumpMag

- S2: `S2_V\input\riding_intentions.rs:23-82` (`automatic_push`, `choose_automatic_push`, `no_input`), `:134-144` (ExitGrind and AutoPump emits), `:108-115` (push uses the shared chooser); producer call at `S2 physics\animation_phase.rs:382-389` (`action_intents.insert("NoInput", 1.0)` when `riding_intentions::no_input(controller, pushing, use_air_reckoning_452 != 0)`).
- R: `skate-core/src/input/riding_intentions.rs` has none of the three emits and no `no_input`; R `animation_phase.rs` never inserts `NoInput`. (The consumer exists: `scalar_attributes.rs:137`.)
- What S2 does:
  - `NoInput` = 1.0 when there is no stick (words 7-10 all zero), no brake (word 13 bit 20), no push (any final NewPush/Pushing intent, after automatic push), neither trigger (slots 11/12 zero, plus the `==1.0` tests), no bumper (bit 28), and no board-toggle (bit 22 held, bit 29 not held, only when the air trajectory is not locked).
  - `ExitGrind` = 1.0 on the rising edge of word 13 bit 23, 21 or 20 (the push buttons and the brake).
  - `AutoPumpAngle` = angle from forward and `AutoPumpMag` = stick length, emitted whenever left stick is non-zero and the automatic push does not own the stick (`!(automatic_push_enabled && allowed)`).
- TU3 addresses cited: NoInput Fill 8259A6C0..A75C, emitted at 8259ADC8; ExitGrind 8259A214..A2C8, emitted 8259AAA4; AutoPump 8259A510..A53C, emitted 8259AD94; automatic push branch 825999F0.
- C++: `animation/input/src/intentions.cpp:12-95` (`produce_riding`) has none of them; `listener.cpp:18` is the only caller. Consumers exist: `animation/host/src/motion/riding.cpp:282-292` reads `AutoPumpAngle`/`AutoPumpMag` (so the stick pump never runs), `tools/deck_viewer/graph_skater.cpp:1445` maps the `NoInput` attribute to `flags_2472` bit 23, which gates the coasting-friction timer (`ground_riding.hpp:462`, `NoInputTime`/`FrictionVsSpeed_NoInput`). Also `action_reference_tests.cpp:162/230` feed `NoInput`/`ExitGrind` by hand, so the graphs do use them.
- Status: not ported (= R).
- Recommended action: port the three emits and `no_input` (the formula above is complete). `ExitGrind` also removes the need for any host workaround of dropping out of grinds with a new push. Expect a visible change in coasting deceleration and stick pumping.

### D3 Shove channel uses its attributes

- S2: `S2_GH\motion_shove.rs:175` (`use_attributes: !anticipation`) with the reasoning at :168-174.
- R: `R_GH\motion_shove.rs` same function with `use_attributes: false`.
- What S2 does: the Shove clip channel (not the SkitchAntic anticipation) is started with `use_attributes = true`, so the `Shoving` attribute of the shove clip (Processed2484 bit 19, the strike window that `ProcessOutput 82DB7E38` requires) reaches physics. S2's comment: Update 82BBCDF0 never writes the settings' use-attributes byte, "shoves land in TU3, so the shove itself uses its attributes".
- C++: `animation/host/src/motion/hand.cpp:76` `settings.use_attributes = false;` for both channels.
- Status: = R. Action: `settings.use_attributes = !anticipation;`. Related physics-side hit plumbing in S2 `physics\animation_phase.rs:214-252` (a strike moves Ground240 and hands the game a type 2 hit with 0x82db7fc0's velocity; `probe_1792` fields) is a separate physics task.

### D4 Landing-quality output retained until the next landing

- S2: `S2 physics\animation_phase.rs:424-446` calls `skater.landing_quality.update(...)` but does not reset it first (comment: "retains its conditioner fields on nonlanding frames ... the delayed air reward must still see the completed landing analysis"). The only reset is at teleport: `S2 physics\frame.rs:132` ("PhysicsConditioner Reset 82DE3F38, not the ordinary per-frame packet").
- R: `R physics\animation_phase.rs:354-373` sets `skater.landing_quality = Default::default()` every tick, then updates ("ProcessOutput 82DE53F0 resets the animation packet").
- TU3 addresses: CalcLandingQuality 82DE61D0, FilteredState 82DE5BA0, ProcessOutput 82DE53F0, Reset 82DE3F38.
- C++: `tools/deck_viewer/graph_skater.cpp:1065-1066` declares `core::landing_quality::Output landing{}` as a local each tick ("reset every tick (publish_feedback)"), then `landing.update(...)`; `Output::update` (animation/host/src/core/landing_quality.cpp:46) returns early on every non-landing tick, so outputs only exist for the landing tick. `m.landing_physical` (spin_92, landing_type_96) therefore reads zero on every later tick.
- Status: = R. Action: make `landing` persistent state and zero it only at teleport/respawn. Affects the landing animation conditions that read the type/spin over several ticks and the sketchy/clean decision for the delayed reward (S3 below).

### D5 MovingObject push/pull behaviour

- S2: `S2_GH\motion_moving_object.rs` (396 lines, S2-only file), `motion_gameplay_conditions.rs` (`IsMovingObject{start,end}` sector test), `motion_conditions.rs` (`AngleAdjustByAnimationEndLessThan{MaxDeltaAngle}`), `motion_execute_leaf.rs` (`InitMovingObjects` resets the coefficients, `MovingObject` Begin/Update call into the new module), `motion.rs:258` (loads `Settings`).
- R: `R_GH\motion_stock_gameplay.rs` has only a path registry (`MovingObjectRegistry`): register, begin, update return "is registered/active".
- What S2 does: ports the 0x28-byte SkaterAnim `MovingObjectsCoefficients` state machine (angle, speed, strength, rotation, crouch smoothing with kMOAngleMaxDelta 2 degrees 0x3d0efa35, strength 0x3c23d70a, speed/crouch 0x3cf5c28f, raw speed max 2.5, PhysOut+0x48 movement/force/crouch from the pushing state), plus the two conditions.
- TU3 addresses: MovingObject ctor 0x82bb64b8, Begin 0x82bb6860, Update 0x82bb6a20, ClampAngle 0x82bb79d8; InitMovingObjects::Begin 0x82bb63d8; AngleAdjustByAnimationEndLessThan factory 0x82bc6398, Activation 0x82ba7598; pushing-state FillPhysOut 0x82d46fd0.
- C++: `animation/host/src/motion/stock_gameplay.cpp:71-92, 219-225, 431, 487` (registry only, = R); `conditions.cpp:159/217` has `IsStandingOnMovingObject` but no `AngleAdjustByAnimationEndLessThan`.
- Status: not ported (= R). Action: only needed for pushing objects/vehicles; low priority. If the stock graph reaches `AngleAdjustByAnimationEndLessThan` the C++ condition parser will reject it.

### D6 CharacterGesture with no selections published

- S2: `S2_GH\motion_execute_leaf.rs` (gesture update): `host.gesture_publication = if physical.selections.is_some() { state.update(...)? } else { state.end(&mut host.animation); None }`.
- R: always `state.update(...)?`, which errors with "CharacterGesture needs the actual skater gesture selections" when a gesture starts without selections.
- C++: `animation/host/src/motion/gesture.cpp:279-300` (`execute_character_gesture`) calls `update` always; `selection()` at :139-149 throws via `require(selections, ...)`.
- Status: = R. Action: optional guard, only matters if gesture selections can be absent in our host (S2 hits it because Skate 2's gesture set may be selected). Also `motion_character_gesture.rs` adds `GesturePublication::started` (host-only edge fact for S2's hand cues; HOST).

### D7 Offboard reset animation settle (PC host feature)

- S2: `S2_GH\motion_animation.rs:364-374` (`prepare_offboard_reset`) and :483-507 in `play()`; flag `host_offboard_reset` set from `physics\animation_phase.rs:398-401` (`manual_board_target == Some(false)`).
- What it does: for the clip `BR_SPAWN_DISMOUNT_INTO_STAND_0` under a host marker/map arrival, forces transition kind 1/0 s/under 0 and sets the tree time to its end, so the skater appears standing instead of replaying the crouched dismount at half speed after the physical reset. Related: `animation_phase.rs:34-35, 267-287` publish Teleport/Offboard category 5/1 while the reset is pending; `skeleton_input_runtime.rs` `offboard_reset_pose_pending`.
- C++: nothing (HEAD's recent "marker/respawn fixes" commit may cover the symptom differently). Status: not ported; Action: optional, port only if the marker arrival still plays the dismount.

### D8 Transition-node pool (FIX 1): S2 does not have it

- S2: `S2_GH\motion_animation.rs:479-543` (`play()`): no node or blend caps, no serial numbers, `request.transition.under != 0` nests under `transition.to` of the top-level current transition (not under the newest node's target). Identical to R's `play()` except the offboard-reset hook.
- C++: `animation/playback/src/playback.cpp:27-60` pool (82D181D0/82D186F8/82D18658, 4 nodes, 3 blends), HANDOFF 44 FIX 1.
- Status: C++ ahead of both. Action: keep. If we ever rebase on S2, do not take its `play()`.

### Other animation items

- FIX 3 equivalence: the S2 gesture recogniser (gesture.rs, gesture_input.rs) is unchanged from R, so after D1 our recogniser and S2's see the same quantised samples. S2 has no other trick-recognition changes. For back-to-back flick-it clips nothing else in S2 changes the recogniser; the Nate-pop knife edge (HANDOFF 44 (a)) is explained by D1.
- `Controllers::collect` samples every simulation tick even for an unchanged packet number (S2_IN\controllers.rs:101-103); C++ `PadInput::tick` does the same by design.
- `S2_GH\motion_stock_gameplay.rs`: `InitMovingObjects` carries no path; `MovingObject(Behaviour)` parses `direction`/`BlendOutOverNextCycle` (part of D5).
- `S2_V\input\riding_intentions.rs:108-115`: automatic push now goes through `choose_automatic_push` with identical behaviour (HOST refactor, same gates as intentions.cpp:30-40).

### HOST/TEST items (one line each)

- H1 `motion_hand_services.rs`, `pushing.rs`, `motion_execute.rs`, `motion_shove.rs trace_channels`, `ground_animation/board.rs`: only env-gated trace output (SKATE2_TRACE_*).
- H2 `motion_animation.rs` `skate3_stance_reset` log and `crate::trace::info!` replacing `bevy::log`: logging only.
- H3 `motion_channels.rs` `names()` iterator: accessor for the shove trace.
- H4 `skater_animation.rs` accessors `banks()/evaluator()/metadata()/body_commands/gesture_flags()/natural_stance()`: Skate 2 Actor integration.
- H5 `animation/runtime/actor_skate3_gestures.rs`, `skate3_gesture_playback.rs`, `skate3_gesture_streams.rs`: run `CharacterGesture` (82BAA320) on the Skate 2 Actor's ACS channels and decode `_GSTR_` finger/expression cues from banks; host plumbing.
- H6 `physics/assembly/skate3_world.rs`, `skate3_player_backend.rs`, `parts/skate3_part_mirror.rs`: rigid-body/collision mirroring into the Skate 2 solver pool; host.
- H7 `challenge/skate3_natives.rs`: Skate 3 challenge Lua natives by TU3 address (e.g. HUD2.ShowCustomCentralMessage 0x82850968); host.
- H8 `apps/skate2-pc/src/skate3_link.rs`: data-folder linking UI; host.
- H9 Every `#[cfg(test)]` -> `#[cfg(any())]` change in graph_host and input: tests disabled in S2's tree; no behaviour.
- H10 `physics/animation_phase_packet.rs` `external_impulse`, `skeleton_input_runtime.rs` `toe_contact_normal_1152`: Actor-owned living-world impulse and IK data; physics-side, other brief.

## 3. Trick scoring

### 3.0 What each side is

- S2: `S2_SC` is the Skate 2 `ScoreModule` (Skate 2 addresses 82df.../82de...) driven with Skate 3 data. `skate3_catalog.rs` resolves TU3 names/ids into it (`data()` loads `ScoringData` from the linked Skate 3 collections; `lookup()` sets `base_score = definition.points`, `min_trick_time = definition.completion_delay`, `trick_type`, `fakie_variant_id`, label hash; `trick_type >= 14` is an error; `entries()` builds `consumed`/`base` from `skate3_core::scoring::conversions::LINKS`). The Skate 3 behaviour differences from Skate 2 are the `skate3_enabled()` branches, each with a TU3 address. Curves/scalars are read from the Skate 3 classes 0x546c36b656038e04 (states) and 0x349215e2e817703c (general) (`attributes.rs`), and Hall of Meat from 0x9e4c471bc6eab615.
- R: separate TU3 port in `scoring_runtime.rs` (822 lines) with `skate-core/src/scoring/*` (`session.rs`, `carrier.rs`, `conversions.rs`, `catalog.rs`), HUD names in `scoring_runtime/display.rs`. Used below as a cross-check.
- C++ HEAD: `tools/deck_viewer/trick_feed.hpp:56-93` only. Behaviour: when the graph skater publishes a new `ScoringTrick` name that is in tricks.csv, `sequence_ += points` (the base score), `multiplier = 1`, `line_score = sequence_`, sequence closes after 2.0 s idle (`kCloseAfter`, HOST). No repetition penalty, tap rule, min trick time, air/spin/flip points, momentum/line meters, landing factors or bail handling. Every scoring item below is "not ported" at HEAD.
- 29d6cc5: `src/scoring.cpp` (605 lines) + `tools/deck_viewer/score_feed.hpp` (359) + `scoring_retail.hpp` (100): a generic Score2 engine "ported from the Skate 1 source and the Skate 2 retail-parity rewrite; nothing here is yet verified against the Skate 3 XEX". Tuning is read from the Skate 3 vault classes `scoring2_general`/`scoring2_states` and 314 `scoring_trick` collections (SCORING_RETAIL_DATA_S3.md), so numbers are the same data S2 reads. Mostly matches S2's Skate 2 core (momentum meter, line timer, DuplicateTrickPenalty, tap scalar, reward factors, over-entity bonus, gaps, handplant). The differences below are what S2 changes or adds.

### Common data (both sides read the same values)

Vault values quoted in SCORING_RETAIL_DATA_S3.md: multiplier x1.5 at 50, x2 at 450, x3 at 800; momentum max 801, 100 points/s; line timer 50 points/s, max 400; MomentumMeterMinSequenceScore 799; TapTrickPointScalar 0.3; DuplicateTrickPenalty 1, 0.5, 0.25, 0.125, 0.06125; PointRateScalarVsBaseScore 20..1000 -> 0.5..5; ManualMinSpeed 2; MinSideSpeedForSketchyLanding 0.5; AirThresholdFor180Spins 80; AirPointsPerFlip 300; AirLaunchMinGroundSpeedForNonStationary 4; AirFromStationaryBonusScale 0.2; AirFromManual/Grind 1.1; AirFromFakie 1.25; AirToSketchyLandingPointScale 0.9; `Hash_5A2D1476F08690EC` = 1.1 (the clean factor, listed in the vault doc but unused by 29d6cc5); RevertPoints 10; `Hash_1CA631042D292121` = 4 (hippy flip). These are not differences.

### S1 Collector selection: animation-category override (flatground tricks)

- S2: `S2_SC\module_selection.rs:62-84`: `match (filtered, state.collector_type, category)`: `(Air, 0 /*current collector Ground*/, Some(0 /*Ground-category animation*/)) => Ground` and `(Ground, 1 /*Air*/, Some(3 /*Flips*/)) => Air`; `category` is read from the raw current animation name via `info(db.animation_id(&animation.name))` "without ProcessAnimData's bit mask or enabled-trick filtering". Also: a requested teleport returns Wipeout; `skater_has_been_on_ground` gate returns Teleport until the first ground/grind/offboard tick; handplant (physics state 600 with filtered Air or Ground) returns Handplant only if `enabled[6]`; `Filtered::Air` needs `enabled[1]`, grind needs `enabled[5] && !grind_scoring_blocked`.
- R: `scoring_runtime.rs:431-445` has the same two overrides (class 0 -> Ground, class 3 -> Air) and `f.state == 600 => Special`, so this is TU3-confirmed, not only Skate 2.
- 29d6cc5: `score_feed.hpp:97-108` maps the physics state straight to a collector (cat 100/200/300, grind states, 600 handplant; 601/602/501/503 forced to air; 500/502 other). No animation-category override.
- Why it matters: a flatground trick (pop shove-it, flip) shows physics Air for a few ticks while the Ground collector owns the trick; without the override the Ground collector exits, the trick ends early (counted as a tap) and an Air collector starts. This is very likely the S2 changelog's "flatground tricks parity" fix (inference: the changelog text is the only evidence, the git history of S2 is a single squashed commit).
- C++ status: HEAD n/a, 29d6cc5 not ported. Action: add the override using the Scorable category of the current published trick name.

### S2 Trick conversions (`LINKS`) and category plumbing

- S2: `air_tricks.rs:139` `if info(item.consumed).is_some() { convert_to_trick(...) }` where `consumed = LINKS[id].0` (`skate3_catalog.rs:46-61`). `convert_to_trick` -> `holder.convert(old, new)` ends the old scorable as "converted from" without banking it and begins the new one (`holder.rs:161-170`). Other branch: an unannounced grab replaced by another grab keeps the start tick, `tweaked_grab_sequence_count`, extra min time `AdditionalMinTrickTimeForTappedGrabTransitions` (0xc4bdc0cd02c83a58) after the second (`air_tricks.rs:147-158`); otherwise end current and start new.
- R: `scoring_runtime.rs` (carrier()): `LINKS[*new].1 >= 0` (the base link, not `.0`). R and S2 disagree on which field gates conversion; both read `LINKS` from the 820862A8 stride-24 table. Resolve in IDA before porting (which of the two ints the air collector tests).
- 29d6cc5: `scoring.cpp:315` calls `db.converts(cid, nid)`, but `scoring_retail.hpp:78-94` never calls `add_conversion`; the conversion table is empty, so darkcatch-type tricks (kickflip -> kickflip_darkcatch) are scored as a finished trick plus a new trick instead of a conversion (`TrickEventType::trick_converted` never fires).
- C++ status: 29d6cc5 not ported. Action: load `LINKS` + `IDENTIFIERS` (332 names, `skate-core/src/scoring/{conversions,catalog}.rs`) and register conversions; port R's/S2's rule after the IDA check.

### S3 Landing reward: clean factor, sketchy decision

- S2: `module_finish.rs:85-111` (`reward_air_sequence`): `factor = 1; if switched&&!fakie: factor = AirToSwitchedBonusScale (assignment); if fakie&&!switched: factor *= AirToFakieBonusScale; if grind: *= AirToGrindBonusScale (0x77dd0728b4736957); if manual: *= AirToManualBonusScale (0xb0d7a3876d2d274e); if landing_was_sketchy: *= AirToSketchyLandingPointScale (0x62b9c3daa846e240); if skate3 && holder.skate3_clean_landing: *= 0x5a2d1476f08690ec (=1.1)`. Comment cites TU3 RewardAirSequence 82DA32F0..3304: "applies the authored clean factor AFTER the sketchy branch".
- Sketchy/clean source: `holder.rs:31-52` (`check_air_reward`, TU3 CheckForAirSequenceReward 82dea800): on `just_analyzed_sketchyness`: `skate3_clean_landing = result == 0`; sketchy = `result==1 && !(side_speed <= general[0x6dc5982591f80a4c /*MinSideSpeed*/] || |anim_scalar| <= minimum_sketchy_scalar)`; result 0 and 2 are not sketchy; Skate 3's result 3 is neither clean nor sketchy ("TU3 checks kind==1 for sketchy and kind==0 for clean; its valid kind3 is neither"). Reward is due two frames after the air exit (`air_sequence_reward_pending_frame_count = 2`). Flag at ScoreHolder+7246 (clean) is separate from +7245 (sketchy). `skate3_clean_landing` is cleared at each air exit (`air_lifecycle.rs:244-245`). HUD grade: `hud_frame.rs:134-146`.
- R: `scoring_runtime.rs` (reward): switch, fakie, grind, clean (`scalar(0x630)`), sketchy (`0x620`) with `clean = landing_type_96 == 0`, `sketchy = landing_type_96 == 1 && sideways_speed_84 > sketchy_side_speed && |spin_92| > 0.5`; R has no manual factor (value is 1 in the vault, so no numeric effect).
- 29d6cc5: `scoring.cpp:348-362` has switch/fakie/grind/manual/sketchy but no clean factor; `score_feed.hpp:157-164, 211` decides sketchy by the graph state name `.Land.Normal.Sketchy` plus a host-computed deck side speed, and `clean_ = !sketchy_seen_`. So every non-sketchy landing misses the 1.1x and "CLEAN" is shown for any landing.
- C++ status: HEAD n/a; 29d6cc5 other/missing. Action: add the clean factor and drive both flags from CalcLandingQuality (D4: `landing_type_96`, `sideways_speed_84`, `spin_92`) instead of the state-name test. R's exact sketchy test (spin > 0.5, side speed > 0.5) and S2's (animation result 1 plus the `minimum_sketchy_scalar` cvar) agree in structure; take R's version (it uses the same CalcLandingQuality fields we already compute).

### S4 Manual scoring

All S2 references are `S2_SC\ground.rs` unless noted.

1. Speed gate. S2 :454-462 (`any_speed`): "TU3 UpdateManual 82DAA8E0 has no speed condition: a slow manual scores" (`fast = any_speed || ...`). 29d6cc5 `scoring.cpp:381,391` requires `deck_speed > ManualMinSpeed` (vault 2) to start and to score. Port: remove the gate in Skate 3 mode.
2. Id from animation bits. S2 ~:497 `id = (((!bits >> 27) & 1) | 2)`: bit 27 of the ScoringTrick flags -> id 2 (nose), else id 3 (tail). R `scoring_runtime.rs` Ground: `0x08000000 -> 2`, `0x04000000 -> 3`. 29d6cc5 `score_feed.hpp:119-129` uses `balance_2720 != 0` for "manual" and guesses nose from the published trick id. Port: use `TickOutput.score_flags` bits 27/26 (the flags are already carried; bit 24 is read at score_feed.hpp:114).
3. Distance. `timed.rs:50-70` + `ground.rs:38-45`: for a manual the step is measured as the dot product with the board velocity direction (SkateboardReckoning+160) and counts only if the step > 0.005 (0x3ba3d70a); other timed scorables (powerslide, grab, grind) use the plain step length but with the same 0.005 threshold (`ArcMeasure::Skate3`; TU3 TimedArcLengthScorable::Update 82DB0588). R matches (`scoring_runtime.rs`: projects on `f.forward` for the manual slot, `delta > 0x3ba3d70a`). 29d6cc5 `scoring.cpp:125` adds the full 3D step with no threshold.
4. Banking. S2 banks only the tracker score: `TimedArcLength::update` exit calls `end_trick(id, tracker.score)`; `end_manual` (:158-170) only announces the ending; the scorable's own base score is not added (test `ground_tests.rs` "manual_release_banks_tracker_once"). 29d6cc5 `scoring.cpp:229, 392-394` banks `manual_s.score` (base) via `end_line_trick` AND the tracker.
5. Other rules 29d6cc5 lacks: `manual_revert_count` (> 6 reverts ends the manual, :449) and `revert_exited_normally`; the `!manuals_are_connectors` drop (:466-479) tests `total_trick_score < 0.0001`, `!reverting`, `bits & 0x01000000 == 0`; the PC-only `manual_holds_line` (module_dispatch.rs:423-448): an announced manual keeps the line timer from being held by the 1-second ground cap and keeps `num_frames_ground_sequence_maintains_line` at 0 until release.
6. Worthiness extras (ground.rs:48-97): wall-ride (`deck_up_y < 0.65`) and pumping (`> 0.1`) keep the sequence when `was_in_sequence`; `bits & 0x3000_0000` (revert animation) keeps it; `extra_off_ground_frames` when manuals are not connectors. 29d6cc5 `worthy()` (:481-492) has pumping but not wall-ride or the revert bits.
- C++ status: 29d6cc5 other; HEAD not ported. Action: port items 1-6.

### S5 Powerslide and revert banking

- Powerslide. S2 `ground.rs:335-372, 148-160`: id from flag bits `0xc000_0000` (`bits & 0x80000000 == 0` -> id 1, else id 0), banked score = `max(tracker.score, scorable.score)` at end (the scorable's base and the timed score are alternatives, not a sum); gated by `enabled[9]`. R: `0x80000000 -> 0`, `0x40000000 -> 1`, and `carrier.reward.max(metric_reward)` for score_type 9. 29d6cc5 `scoring.cpp:397-411` banks base and tracker separately (a sum, via `end_line_trick` + `power_t`), direction from the sign of `slide_2732` (INFERRED).
- Revert. S2 `ground.rs:540-585`: bits 29/28 pick id 4/5 (`previous_animation_revert` 1 -> id 4, 2 -> id 5); skate3 starts a revert "whatever side was last seen (an unseen side is id 5)" and ends an invalid one without banking (TU3 UpdateRevert 82DAAC10); only `revert_scorable.score` is banked, once, through `end_trick(id, score)`. `RevertPoints` (0x66216d696eead314) is read nowhere in S2 or R. 29d6cc5 `scoring.cpp:371, 419` banks `revert_s.score` and ALSO `end_trick(id, t.RevertPoints)` (+10), and `score_feed.hpp:127-128` guesses the side from `revert_direction_2744` sign.
- C++ status: 29d6cc5 other (extra +10, summed powerslide). Action: use max() for powerslide, remove the RevertPoints bank, take direction from the flag bits.

### S6 Rotation tracker (spin and body flip scoring)

- S2: `scoring_runtime/rotation.rs` (141 lines, byte-identical to R's), driven from `S2_SC\air_metrics.rs:45-103` (`update_spin_metric`). TU3: AirCollector::UpdateSpinMetric 82DA8BE0 drives RotationTracker 82DAC880/82DAC9D0 (reject discontinuities beyond a quarter turn per tick: 82DACB20; orthonormal frame from reckoning up and deck Z: 82D2CDC0).
- Behaviour: two trackers (player root, board). While a trick animates (`air_scorable.valid_id().is_some()`) the skater root angle is tracked and the board tracker is reset ("Deck flicks are not skater rotations"); while no trick animates the board is tracked projected against reckoning up (relative to the player, which is then banked). Per tracker: project new Z onto the previous Y plane (`cross(cross(up, z), up)`), `angle += atan2(dot(cross(prev_z, fwd), up), cos)`, ignored if cosine < 0. Result `banked + board.angle + (both ? 0 : player.angle)`.
- Points: `count = trunc((|angle_deg| + AirThresholdFor180Spins(0x25b11e405c140e61)) * 1/180)` with sign; `points = curve(880 /*AirPlayerSpin*/, |count*180|)`; `player_spin_points = (points * in_air_scalar) * most_recent_trick_point_scalar` (TU3 82DA8E88 scales by the in-air scalar then the repeat penalty; Skate 2 multiplied the product of the two). Body flips: `player_num_flips = +-1` only while `flipping && announced && category == grab`; `points = |n| * AirPointsPerFlip(0x694410fc8d57e794) * factor` (`air_metrics.rs:105-141`).
- 29d6cc5: `scoring.cpp:284-298` and `score_feed.hpp:165-173`: yaw delta of the graph's reckoning heading per tick (`player_angle`), board spin never fed (always 0), ignored board during tricks; same count formula and curve. Missing: the quarter-turn rejection, banked/both switching, the relative-board mode.
- C++ status: HEAD not ported (ROTATION.md is a different subject: rigid-body rotation); 29d6cc5 other. Action: port rotation.rs verbatim (small, no dependencies) and feed it the skeleton-root basis, deck basis and reckoning up.

### S7 Trick-score hold while the air trajectory is locked (ScoreHolder+0x1C5D)

- S2: `module_update.rs:73-83` copies the air output's locked-trajectory byte (PhysOut_Air+452, `use_air_reckoning_452`) into `ScoreHolder+0x1C5D` each tick (TU3 ScoreModule::Update 82DA3520). `trick_score_held()` (score_holder.rs:43-52) then suppresses: live `trick_score` additions in the air (82DA8E90 spin, 82DA8FD8 flip, 82DA9160/917C trajectory, 82DA992C thresholds), hold/hippy-flip points (82DA976C, 82DA9890), powerslide/manual/grab/grind/handplant live scores (82DAA840, 82DAAAFC, 82DAB284, 82DA9FD8, 82DABC4C, 82DAB8E0), history and quicklists (EndTrickGeneric 82DA6198 records no history but the callers still bank points; EndAirTrick 82DA629C banks nothing; 82DA5F4C, 82DA6034), and `Update2_TrickAnalysis 82DA8A70` skips context, metrics, tweak and the air frame counter (`air_update.rs:24-55`).
- R: `scoring.rs` `ScoreHolder::suppressed` (+7261 = 0x1C5D) makes `credit_trick` and `end_trick` return without banking at all, which differs from S2 for the non-air collectors (S2 banks the points but skips the history). R's "ground credit" behaviour is therefore a likely R bug; follow S2.
- C++: `tools/deck_viewer/air_reckoning.hpp` and `air_trajectory.cpp/hpp` already compute the known-air trajectory, so the locked flag exists on the C++ side. Status: not ported. Action: when the engine is built, wire the flag as S2 does.

### S8 Hippy jump / offboard collector

- S2: `offboard.rs:20-195`: `Offboard` collector (filtered OffBoard/OffBoardAir); active when `filtered_scorable_id == 234 && enabled[10]` or landing on deck while hippy jumping. Skate 3: start scalar `skate3_hippy_point_scalar` (TU3 82DABE98): `0x3e4ccccd` (0.2) unless the system velocity across its up vector exceeds 4 m/s (`16 > |across|^2`); count = the physics' `landing_half_turns` and `points = curve(880, |180*count|) * 0.5` (TU3 UpdateHippyJumps 82DAC068) instead of S2's tracker-based spin; `hippy flip` bonus `base * Hash_1CA631042D292121(4)` once (`check_hippy_flip` = Nursary::CheckForHippyFlip 82deb658, ground probes straddling an object); the air trick category 3 variant does the same in `air_tricks.rs:207-217`. Offboard curve 0x140 is the time score.
- 29d6cc5: no offboard collector ("States mapped to Other ... The Handplant and Offboard collectors are not ported"; hippy states forced to air; hippy flip bonus listed as todo).
- Status: not ported. Action: port with the ground probes the host already has.

### S9 Hall of Meat (bail scoring)

- S2: `wipeout_skate3.rs` (649 lines) + `skate3_hom.rs` (95): TU3 WipeoutScorer::Update 82DAE4F0 with bones (525-word layout), curves at layout +2100.. (12 curves), body tweaks (4 ids), run-up window (airborne or within 0.1 s), apex/airtime/drop scores 82DAEBC0/82DAECB8, rotation on +2260/+2900 curves 82DAD640, DamageBone 82DAE6F0, Reset 82DAD0A8, heavy landing 82DADB48, OutputBailData 82DADC48, bonus 82DADA30, response-strength tracker. `module_update.rs:142-151` also uses the filtered state for the wipeout test (FillAirPeriodData 82DA83B0).
- 29d6cc5: not ported (`research/SCORING_INTEGRATION.md` next action 5). Bail simply zeroes the air pending and applies `WipeoutSequencePenalty`.
- Status: not ported. Action: separate task; data classes already identified.

### S10 Repeat scalar for the air metrics

- S2: `air_tricks.rs:59-67, 179-184`: `most_recent_trick_point_scalar` is set once per air, at the first trick whose beginning is announced (`attempt_beginning` / `update_active` returned true), to `holder.penalty(id)`; taps never set it (it stays at its reset value). Metrics use `trajectory/spin/flip * (in_air * most_recent)`.
- 29d6cc5: `scoring.cpp:326` sets `recent_scalar = penalty(nid)` whenever a new non-converted trick starts (every trick, at start, not at announce).
- Status: other. Action: port the once-per-air announce-time rule.

### S11 Sequence/line end conditions

- S2: `module_finish.rs:131-165` (`check_line`): the line finishes when `just_entered_wipeout || is_running_out || line.just_reached_zero || retrieving_board`; `module_update.rs:59` `check_runout`; sequence ends through `holder.wipeout`/`offboard_runout` and the penalty scale `WipeoutSequencePenalty` (0xb0b56ff046508506) only for wipeout or runout; the multiplier applied is the one BEFORE the finishing score raises the meter, and the line is stoked only if the new multiplier > 1.01. 29d6cc5 matches the meter order (`scoring.cpp:504-511, 530-535`) but has no runout or retrieving-board finish.
- S2 line decrement fractions per collector (`module_dispatch.rs` ~380-440): air AirLine/AirMomentumCountdown, grind Grind*, handplant 0xad14.../0x04a1..., ground trick `GroundTrick*` only when `total_trick_score > 0`, else 1.0; offboard collector uses the 0x608/0x604 pair (R: same table). 29d6cc5 (`scoring.cpp:569-577`) has no offboard entry.
- Status: partial. Action: add runout/retrieving-board and the offboard fractions with S8.

### S12 Trick names

- S2: `hud_frame.rs:30-37`: `accepts_spin = trick_type in {1,2,3,7,10,12,13} || (trick_type == 4 && name != "coffin")`, `nollie` flag, `fakie_variant` (label of the fakie/nollie variant) -> the Skate 2 TrickDisplay (RefreshTrickDisplay 82619580) composes spin/flip/switch/fakie into the displayed name; labels from `LANGUAGE_English_*_skate3ng.BIN` (`skate3_catalog.rs::localized_tricks`).
- R: `scoring_runtime/display.rs` (TU3 825E51A0 / 825C2700 / 82DA4EE8): variant substitution when a nollie trick is switch xor fakie, Cab/Half-Cab (`ID_TRICK_AUTHENTIC_FS_HALFCAB` etc.) when fakie and spinning, `ID_TRICK_AIR`, `ID_TRICK_AIR_FS_SPIN`/`BS_SPIN` for a spin without a trick, "Miracle Whip" for id 252 with a body flip, `" {turns*180}"` suffix, front/back flip labels.
- 29d6cc5: `score_feed.hpp:332-338` sets only the base name and fires `modified_trick` on conversions; the spin count (`spin_180_count`) is computed but not appended.
- Status: not ported. Action: port `display.rs` (about 70 lines) and feed `spin_turns`/`body_flip`.

### S13 Data adapter details

- 29d6cc5 `scoring_retail.hpp:86-87`: "Several collections share an id (variants); the first one read wins" - base score, min time, category and type of later collections with the same id (fakie/switch/nollie variants) are discarded. S2 keys everything by identifier through the 332-entry `IDENTIFIERS` table and `definition.variant`, so variants keep their own points/labels. Verify whether any shared-id collections differ in `points`.
- S2 `analysis.rs:48-62`: `raw_scorable_id` is resolved only when the published flags have bit 24 or 25 (`0x0300_0000`); `filtered_scorable_id = -1` if the trick is invalid or `!enabled[trick_type]` (the 14 challenge-controlled per-type enable flags); with bit 25 set and ids 67..69 the id is dropped and the bit cleared (R: the same filter at `scoring_runtime.rs:423`). 29d6cc5 reads names without the enabled-type filter.
- Static `CAPACITY = SCORABLES.len() + IDENTIFIERS.len()` ids and the audio record per scorable (`skate3_catalog.rs::audio`, AudioPresentation::FillSkaterData 827A1F80..2014) are host-side for sound.

### S14 Smaller engine points

- Over-entity (clearing) bonus: both sides use the same group scales (1: vehicles assignment, others multiply). Only float multiplication order differs (S2 `air_lifecycle.rs:171-196`).
- `started_from_manual/grind` in S2 is `sequence.most_recent()` trick_type 8 / 5 (`air_lifecycle.rs:43-62`), where `most_recent()` prefers the active quicklist; 29d6cc5 uses `last_type` of the last ended scorable (`scoring.cpp:218, 236`). Equivalent for simple lines; re-check after a tap.
- Handplant: both sides use the curves at layout 320 (time) and 400 (height) and bank id 253 at exit; S2 measures height as the larger of the hips and deck ground-probe drops (handplant.rs:128-150), gated off the `use_air_reckoning` hold; 29d6cc5 uses a single host ray (`height_above_ground`).
- Gap trackers (grass/stairs/small/large drops): same structure; 29d6cc5 feeds host rays and guesses surface ids (stairs 8, grass 9).
- Sequence activity worthiness for air: identical (`was_in_sequence || air_frames > 5 || bit24`).

## 4. Where C++ is ahead of S2

- Transition-node pool (D8).
- The recogniser quantisation was measured and fixed independently (S2 has the same maths but at a better site, D1).
- `CharacterGesture`, `ScoringGrabs`, input/gesture tests exist in C++ with reference replays; S2 disables its tests (`#[cfg(any())]`).

## 5. Suggested order of work

1. D1 (pad quantisation) and D4 (landing-quality persistence): small, affect parity everywhere.
2. D2 (NoInput/ExitGrind/AutoPump) and D3 (shove attributes).
3. Scoring: adopt S2's branch set in 29d6cc5 in this order: S1, S3 (+ clean factor), S4, S5, S6, S10, S2 (after the IDA check), then S7/S8/S9/S12.
