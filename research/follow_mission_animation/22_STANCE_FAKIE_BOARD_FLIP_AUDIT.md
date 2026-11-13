# 22 — Stance / fakie / board-flip audit (retail vs the CE follow leader)

Static audit written 2026-11-09 after three playtests of the leader (user reports: "goes into fakie and stays in it", "pushes backwards on the
bank", "instantly switches stances and back around a pop shuvit"). No game was run. Labels: RECOVERED (read from the retail binary or the
repo's recovered reference code), INFERRED, UNKNOWN. This replaces the guesses in 21 L-27 / L-28 / L-29.

## 1. What the line's node flag bit 0 is  (RECOVERED + INFERRED)
* `Node::GetMatrix 82453AD0` calls `82453A58`, which builds the node basis (`82453970`) and, when the node flag byte (+40) bit 0 is set, XORs the
  sign bits of the first and third axis vectors (matrix +0 and +32): X and Z negated.
* The repo's recovered player reference does the identical operation for the physical deck: `GetEffectiveTransform 82C01BF8` negates the deck X/Z
  **when the animation packet's `board_flipped` is set** (`graph_skater.cpp:595-597`). `board_flipped = orientation_bit31 != mirrored`
  (`skater_animation.cpp:60`); `orientation_bit31` is toggled by the animation attribute `animboardbackward` (`skater_animation.cpp:154`).
* INFERRED (strong): node flag bit 0 = the recorded actor's `board_flipped` at that node. Support: the PCU Tour lines' bit toggles at pop shuvits
  (in the AIR, frames 510 / 792 / 1038 / 2085 of the line) and at the powerslide revert (1263); the harness shows `board_backward` toggling in the
  air of a pop shuvit (`SMOKE_SWITCH=1`, "air switch bit"). It is NOT "switch stance" and not "fakie".
* The recorded SKATER quaternion (effective root) faces the travel from touchdown (flag-1 ground yaw 0.1 deg from travel; flag 9 off-board samples
  are 179 deg off, so the off-board skater quaternion carries the same 180 convention).

## 2. How retail turns the line into physics  (RECOVERED)
`PathController::GeneratePhysicsInput 8246DE38` (listing `research/private/follow_mission_animation/gen_phys_input.txt`, git-ignored):
1. `Node::GetMatrix` (effective matrix, flag rule above) and `Actor::GetDeckTransform` (the actual deck).
2. If `dot(node effective Z, deck Z) < 0` the node's X and Z are negated AGAIN. So the target orientation is whichever of the two 180-degree
   choices agrees with the physical deck: the node fixes pitch / roll / heading up to the 180-degree ambiguity and the deck keeps the side it is on.
3. The node velocity (+12/+16/+20) gives the desired speed (`AdjustDesiredSpeed`, rubber band) and direction; trajectory / push / brake intents
   follow (`AddTrajectory 8246DA18`).
Consequence: retail does not replay the recorded board orientation. The deck's 180-degree state comes from the physics (the shuvit / revert intents
rotate it), and the line only steers it. The CE leader replays the recorded deck quaternion kinematically, so the two agree only while the retail run
reproduced the recording.

## 3. The stance machinery the graph runs  (RECOVERED, stock XML + repo reference)
* `Riding.Turning.Switch` (B_SWITCH, 0.1 s) is entered when `IsRidingFakie` AND (`IsRidingSwitch` OR `InParentStateForTime > 0.6`)
  (`MotionGraphIncludes/ground.xml:311-319`, `switch.xml`). B_SWITCH emits the animation attributes `mirrored` and `switch`, which toggle
  `mirrored` and `relative_stance` (`AnimationState::apply_stance_events 82B98980`).
* `IsRidingFakie` comes from `UpdateRidingFakie 82BB2330`: the deck velocity against the EFFECTIVE board Z (`forward_speed = dot(deck_velocity,
  effective_z)`, `graph_skater.cpp:670`), with the doing-trick veto and the speed thresholds. Effective Z = deck Z negated when `board_flipped`.
* `GetEffectiveRoot 82BE3650`: the skeleton root axes are negated while the actor is `mirrored` (`graph_skater.cpp:598-605`).
* So for a pop shuvit: `animboardbackward` flips bit 31 in the air -> `board_flipped` -> effective Z flips with the physical 180 -> the travel is
  forward along the effective axis -> NOT fakie -> no B_SWITCH. B_SWITCH only happens when the deck points against the travel in effective terms
  (a revert that has not been flagged yet, a manual / rolling backwards, a real fakie).
* `AI::GetPushDirection 82468FC0`: the push direction is the actor's forward axis (`Actor::...82592A00`, +32 row) negated when a stance byte of the
  skater animation component (+155) is set; the push foot comes from the graph (`RightPush` / `LeftPush`, mongo vs regular by `is_switch`,
  `push.cpp:249`).

## 4. What the CE leader feeds the graph, and where it differs  (audit of `npc_graph_skater.hpp` / `living_world_system.hpp`)
| # | Input | CE today | Retail | Effect / status |
|---|---|---|---|---|
| S-01 | `fakie` | geometric: applied root vs velocity (L-29); before L-29 the line flag | deck velocity vs effective deck Z (deck flipped by `board_flipped`) | L-29 removes the false fakie; correct for the recorded stretches. A real reversed deck (after the revert) now reads fakie only through the geometry. |
| S-02 | `board_flipped` / foot frame (`PushFootFrame{..., flipped}`) | not published (`physical.foot_frame` unset, `skateboard_flipped` false) | published every tick; push.cpp:243 and sliding.cpp:49 use it to flip the feet | **OPEN, likely cause of wrong-foot / backward-looking pushes after a flip** (the shuvit animation sets bit 31 in our graph too, but the foot frame is not told). |
| S-03 | `physical_stance` (`regular_stance`, `riding_switch`) | not published | from the physics / natural stance of the character | OPEN. `IsRidingSwitch` (relative_stance) is only what the graph toggled itself. |
| S-04 | natural stance of Reda | `AnimationState` defaults GOOFY (`natural_stance = 1`, `skater_animation.cpp:140-147`); the leader's real stance record is unread (U) | per-character stance record | OPEN / UNKNOWN. Drives mongo vs regular push selection; the current "flip the foot after a mongo push" workaround hides it. |
| S-05 | skeleton root (mirrored negation) | not fed; the actor world orientation is the recorded board with the flag rule | previous tick's skeleton root, negated while mirrored | OPEN: the pose root and the placed world root agree only while the graph is un-mirrored. |
| S-06 | air stance bit | in air the stance bit is carried (L-25) | animation event in the air | consistent now. |
| S-07 | deck orientation | kinematic recorded board | physics + steering target (section 2) | structural difference (D-14 family); fidelity needs a physical board. |

## 5. What was wrong in the earlier attempts
* L-25 / earlier: fed the line flag as fakie -> false fakie dwell -> `PushFromFakie` (mongo) pushes with the body already facing the travel,
  B_SWITCH 0.6 s late or never on a stretch with pushes (the parent-state timer restarts with every sub-state entry): the reported symptoms.
* L-27: turned the world root by the graph's mirrored state -> wrong (user).
* L-28: forced the stance at touchdown -> also unneeded (user did not get to confirm; withdrawn by L-29).

## 6. Next audit steps (no implementation)
1. S-02: confirm how `PushFootFrame.flipped` is built in the player path (`graph_skater.cpp`: `physical.foot_frame = PushFootFrame{left_foot, right_foot,
   deck_position, deck_y, deck_z, flipped}`) and what the push code does with it; list what the leader would need (feet from the pose, deck frame).
2. S-04: find Reda's natural stance (character stance record / `characters_marquee`, the AI profile) and what the retail AI spawn writes into
   `AnimationState`.
3. `UpdateRidingFakie 82BB2330` thresholds (speed high/low, settings +28/+32/+36) against the leader's speeds (hysteresis: a rolling stop between pushes).
4. Face / hands: `DispatchHandsFaceAnim 82593318` (the FACE blend-pose stream the leader never evaluates; ties to the face report).
5. Compare the full recorded flag-bit timeline with a harness replay of the same intents (`SMOKE_SWITCH`-style) to see where the graph's own
   `board_backward` toggles differ from the recording (sections 1 / 3).

## 7. Addendum — inputs the NPC driver publishes as zero / reset (audited from `npc_graph_skater.hpp` against the graph code)
Everything below is read by the stock graphs; the leader's driver leaves it at its reset value (the harness only proves "no crash").

| # | Input (reader) | CE value | Retail source | What it changes |
|---|---|---|---|---|
| S-08 | `native_physical.board_reckoning_z` + `foot_frame.skateboard_flipped` -> `sliding.cpp direction()` (`slide_direction`, line 125-140: `dot(unit deck velocity, deck Z, negated when flipped)`) | `native_physical` default (Z = 0), flipped false | reckoning ground Z of the board; flipped = `board_flipped` | **FS / BS slide selection is arbitrary**: the direction is 0 with our zero Z. L-19's "mirror the slide intent when the line flag is set" was a compensation for this, not a retail rule. OPEN: publish the board Z (the recorded node's effective Z is available) and `board_flipped` (graph's own bit). |
| S-09 | `foot_frame` (`PushFootFrame::out_distance`, `push.cpp:375` PushOut OutDistanceX/Y, `conditions.cpp:304-306` MongoPushFootToFar < -0.5) | `AnimationPhysical::foot_frame` default (all zero) | world foot / deck positions from the pose | PushOut distances always 0 (the push-out blend), MongoPushFootToFar never true. Candidate cause of odd mongo / push-out poses. |
| S-10 | `physical.feedback.turning` (conditioned turn x3 + forward speed), `.crouching` (deck vertical velocity, speed, pumping...), `pumping_acceleration` | zero | `physical_feedback.rs 82DB6EC0` | the lean into turns and the crouch / pump of BTREE_RIDING come partly from these; the leader's body lean / crouch is intent-only. |
| S-11 | `body_tilt.lateral_tilt`, `spin_speed` | zero | physics frames | body tilt in turns / air spin. |
| S-12 | `bump_acceleration`, `riding_conditions` (flat ground, `Ground80`, slope) | flat, constant | ground normal and CoM velocity | slopes and banks: the leader never leans for terrain (bank area!). The PCU Tour bank stretch rides with a flat-ground observation. |
| S-13 | `landing_physical`, `prelanding_physical`, `air_leg_physical`, `runout_physical`, `wipeout_physical`, `toggle_board_physical`, `gesture_physical`, `shove_physical` | `.emplace()` defaults | physics outputs | landing leg compression / pre-landing leg reach, run-out, board toggling, shove. The landing pose is the graph's neutral one. |
| S-14 | `score_packet`, `manual_exit`, `deck_yaw_pitch`, `ground_slope_type`, `offboard_cadence_phase` / `locomotion_state` (now fed, L-21), `biped_ground_thin` | reset | score / physics | manual, slopes (ground_slope_type), thin-ground biped. |

### What this means for the playtest symptoms
* **Backward-looking / wrong-foot pushes**: S-02 (`board_flipped` unpublished, `PushFootFrame.flipped` false), S-04 (natural stance defaults GOOFY), S-09 (zero foot distances) and the earlier false fakie. The mongo-push workaround (`foot_flip`) hides S-04.
* **Slide / revert naming**: S-08.
* **Bank area**: S-12 (flat-ground observation) + the stance work above.
* **Face**: unrelated to the graph inputs; Section 6 item 4.

### Evidence boundaries
RECOVERED: sections 1-3 (disassembly + repo recovered reference), S-08 (source read), S-09, S-10..S-14 (read from `npc_graph_skater.hpp` + graph code). INFERRED: node flag bit 0 = `board_flipped`; the effect sizes in the last paragraph. UNKNOWN: Reda's natural stance, the face-stream contents, and whether retail AI skaters publish `riding_switch` through the physics stance.

## 8. Addendum — face / hand streams (static, `Actor::DispatchHandsFaceAnim 82593318`)
RECOVERED from the listing (`research/private/follow_mission_animation/dispatch_face.txt`, git-ignored):
* Signature `(Actor*, float, int level)`; the level (r24) is a presentation LOD category. Nothing is set up for level >= 6; for a NON-local actor (virtual +60 false: an AI skater) nothing is set up for level >= 3. Only the nearest AI skaters therefore get face and hand animation.
* For a skater whose face animation system exists (+15096 of the skater anim component) it asks for the face playback data name (`SkaterAnim::GetFacePlaybackDataName 82590238`: a six-word per-character name copied from +15060..15080 of the skater anim component), bumps a reference count and clears a flag.
* It then runs `Actor::SetUpBlendPoseStream 82592C90` for the hands and the face (four call sites, 82593498 / 825934FC / 8259352C / 82593570), i.e. the LEFTHAND / RIGHTHAND / FACE streams of the clip are evaluated through the blend-pose buffer (`BlendPoseBuffer::CreateStream 82D167F8`) with a per-stream priority (10000, or 12 for the hand level 2 / 5 cases).
* The pedestrian side has the matching manager (`cLivingWorldPresPedestrianHandFaceManager::UpdateFaces 827BE6D8`, `InitFaceAnimSys 827BE488`, `EvalBlendPose 827BEC80`): the face data is a recorded replay (`tLivingWorldReplayBlendPoseTokenOffsets`), not procedural.
Consequence for the CE leader: the 31 facial joints of Reda's S3SKTR06 (no OnBoard bones, doc FTL_LEADER "Reda animation parity audit") are driven in retail by the FACE blend-pose stream of the OnBoard clip plus the per-character face playback data; CE has neither, so the face is the bind pose attached to the Head (`Binding::face_follow_head`, an opt-in presentation approximation). Any rig whose face root relies on the stream for its placement (the "independently rooted" face rig) will sit at its bind placement; the clipped-eyes report (L-26) is consistent with this but is not proven.
OPEN (next static steps): the FACE stream contents in `OnBoard.abin` (which bones, whether the stream carries a root placement), the face playback data record named by `GetFacePlaybackDataName`, and whether Reda's face system is created for the AI actor at all.

## 9. Addendum — Reda's natural stance (static; the audit answer for S-04)
**Finding: Reda is a REGULAR rider; the CE leader's graph is initialised GOOFY.**
* Data: `private/menu/freeplay-roster.txt` (exported from the owned TU3 character collections by `tools/cas/export_freeplay_roster.py`; the `regular` column is the character record's boolean field `Hash_A43E91B7F8380244`) has `other|giovanni_reda|ID_COMMON_REDA|0|1|5E440DA06CC308A8`: field 5 = 1 = regular. (For scale: 16 of the 41 roster characters are regular.) The CE Free Play picker already uses the same column as `row.regular_stance` -> `graph->set_natural_stance(...)` for the player skater (`main.cpp:6750`, `1460`).
* Retail: `GetCACSettings 82590B50` indexes a 168-byte character-record table (record stride 168, table pointer at the global +28768+8): byte +120 non-zero -> `NaturalStance` 0 (regular) via `cntlzw(byte) >> 5` (zero byte -> 1 goofy), +144 gives the style (1 -> 0, 2 -> 1, 3 -> 2, else -1). `SkaterAnim::Initialize 82B97E38` takes the NaturalStance and gesture set. `Lua AI.GetIfSkaterIsRegularStance 8284B910` exposes it for AI skaters, so retail AI actors carry a real per-character natural stance.
* CE: `AnimationState` is constructed GOOFY (`natural_stance = 1`, `skater_animation.cpp:140-147`) and `GraphDriver` (npc) never calls `set_natural_stance`. `SkaterAnimation::set_natural_stance(0)` also XORs the stance flag bits (`flags ^= 0xC000'0000`: orientation bit 31 and mirrored together, `skater_animation.cpp:237-243`), so a regular rider's base state is the toggled one, and the driver's `initial_mirrored_` (captured at construction) would be stale after the call.
* Consequences already visible in the playtests (all INFERRED from this, not yet re-tested):
  1. The graph plays the MONGO (front-foot) push for the leader at the start (telemetry showed `B_MONGO_PUSH*` and the cause was chased with the `foot_flip` workaround, `living_world_system.hpp` push-foot flip, and the 2026-11-09 "pushing backward" report); `PushingSettings::attributes(regular_attributes, is_switch)` picks regular vs mongo from the natural stance (`push.cpp:249`).
  2. `LeftPush` / `RightPush` and the mirrored-clip choice (`mirrorAnim`) are inverted relative to a regular rider, which is what `s.push_right = s.fakie != foot_flip` was compensating.
  3. Every stance dependent condition (`IsRidingGoofy`, `IsRidingSwitch` through `checkpoint_stance`, slide FS/BS direction through the foot frame, S-08) starts from the wrong natural stance.
* How a fix would go (NOT implemented, audit-first): read the leader's regular flag from the same roster column (or the characters collection), call `skater_->set_natural_stance(0u)` once before `evaluate_initial_pose()`, then recapture `initial_mirrored_`; remove `foot_flip` and the "mirror the slide when flagged" compensations (L-19) and re-derive them from the retail rules; keep a `leader_goofy` diagnostic. Verification: harness push sequence must start with the regular push clips (`B_PUSH_INTO`, not `B_MONGO_PUSH_INTO`) with `RightPush`/`LeftPush` per the retail alternation.
* Remaining UNKNOWN: whether the retail AI spawn passes the character record's stance to the AI actor's `SkaterAnim::Initialize` unchanged (the Lua getter suggests yes), and the retail alternation of the first push foot for an AI.

## 10. Addendum — retail push / brake intent rules, read from the listings (`GeneratePushIntents 8246B4C8`, `GenerateBrakeIntents 8246B810`)
Listings: `research/private/follow_mission_animation/gen_push.txt`, `gen_brake.txt` (git-ignored). Constants decoded from the mapped image (big-endian floats). Names for the controller fields are by offset (`this+808` = current speed, `+620..628` = velocity, `+824` = steering / heading error, `+832` = path-controller state, `+568` = unstick state, `+926` = "pushed" flag).

**GeneratePushIntents(this, actor, intents, f1 = desired speed, f2 = slope gradient)** — RECOVERED structure:
1. Return (no push) when the controller state (`+832`) is 12, 7, 4 or 10, or the unstick state (`+568`) is 4.
2. `pushDir = AI::GetPushDirection(actor)` (the actor's forward axis, negated when the skater anim stance byte `+155` is set). **Return when `dot(velocity, pushDir) < 0`: a skater that is moving backwards relative to its push direction never pushes.** (So retail cannot push while rolling fakie; the CE leader does if its geometric fakie is true and the speed rule says push.)
3. Push threshold `= base * desired`, `base = 0.99` when `AI::GetChallengeType == 23`, else `0.97` (the 0.97 is what `GeneratePushIntents`'s CE port uses). The threshold is multiplied by `0.3` (the global at `820D06C0`) for each of: (a) a recent flag (`+796` set and its counter `+776 < 40`) while speed `> 2.0` m/s — here the factor REPLACES the base, (b) `+923` set and counter `+852 < 60`, (c) gradient `f2 < -0.22` (downhill), (d) speed `> 11.0` m/s. Push only while `speed (+808) < threshold`.
4. Gate on steering: `|+824| < dbValue * 0.0174533` (a per-profile degrees value; default object at `820D0850`; the CE `heading_ok` equivalent, `npc_intents::push_heading_ok`).
5. Foot: it finds the skater-animation component in the controller's component list and compares two of its booleans (virtual +28 vs +12; `INFERRED`: natural stance vs current mirrored stance); equal -> one push-foot intent name, different -> the other. **There is no stroke-by-stroke alternation in the AI**; one foot follows from the stance state. It then writes three intents with value 1.0 (the foot intent, `Pushing`-class intent, `NewPush`-class intent: the exact names are hash-map keys at `82471818` offsets -6056/1796, -5308, -6944, not decoded yet) and sets `+926 = 1`.

**GenerateBrakeIntents(this, actor, intents, f1, f2)** — RECOVERED partly:
* runs only when `*(this+...) >= 1` (the first word compared with 1); a scale `f0` starts at `0.3` (`820D06C0`), becomes `0.12` (`822F9418`) when `+923` set and its counter `+852 < 60`, and is multiplied by `0.4` (`82181B90`) when `f2 > 0.22` (uphill). `brakeValue = speed (+808) * f0`; **brake only if `brakeValue > f1`**, and only while `|+824| < dbValue * 0.0174533` (same steering gate).
* the intent value is continuous, not boolean: `min(1.0, (brakeValue - f1) / dbRange)` (`dbRange` from a collection value or the default at `820D0850`), written to the brake intents (hash-map keys not decoded), with a state read from `+832`. CE sends `Brake = 1.0` for ~5 % of the time using a 10 % band; the real intent strength and its 0.3 / 0.12 / 0.4 scaling are not reproduced. `f1` here is NOT the desired speed in the same sense as in the push function (argument roles unresolved).
* UNKNOWN: which controller field the counters `+776` / `+852` are (obstacle / recent-bail style timers) and what `+796` / `+923` flag.

### Effect on the playtest symptoms
* Pushing backwards: rule 2 above is the retail guard that CE lacks; with the L-29 geometric fakie the leader can again push while fakie (revert aftermath). The fix, when implementation resumes: no push intents while `geo_fakie`.
* The push foot is stance-derived, not alternating: consistent with section 9 (natural stance).
* Brake strength / push threshold scaling (downhill, speed > 11 m/s) explain why a fixed 0.97 / 10 % rule disagrees with the retail look on the bank (steep gradients).
