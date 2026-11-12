# 14 — Unresolved questions (Q18, Q19) with reasons and the evidence that would resolve them

Status uses the task scale (UNKNOWN / PROVISIONAL). "Blocks" says which roadmap phase cannot finish correctly without the answer.

> **R0 update (see `18_R0_EXTRACTION_RESULTS.md`):** U-01 partially resolved (locomotion transition values recovered); U-02 partially (tree leaf families; `BTREE_RIDING` blend space unread); U-07 mostly resolved (per-tick target = effective board orientation, flag 0x01 negates X/Z; skater quaternion only for placement onto off-board nodes); U-11 partially (2,672-name clip list; no durations). Other rows unchanged.

| ID | Question | Why unresolved | Current best statement | Evidence that resolves it | Blocks |
|---|---|---|---|---|---|
| U-01 | Authored transition data of the retail locomotion states (`transType`, `time`, `transitionUnder`, conditions, state priorities) for push/brake/turn/riding/landing/trick | not extracted in this audit (task was architecture + spec); data is local | exists in `MotionGraph_OnBoard.stategraph` (VERIFIED as data); semantics decoded by `animation/graph` | dump states/transitions with the existing graph decoder into a table (R0) | R2 validation M4 |
| U-02 | Contents of `BTREE_RIDING` and other blend spaces (which clips, parameter ranges: speed, turn, crouch, lean) | blend-space metadata in `OnBoard.abin`, not dumped | tree exists (V, name) | dump selection/blend spaces via `animation/data` metadata (R0) | R2 pose parity |
| U-03 | What is `X` in `desired·(1+0.3·X+0.125·s)` — the float at `(PathController+4)->+52` | writer not located; reading requires tracing the object at `PathController+4` set in `MinimalReset/FullReset 82468AC8/82468C10` and the AI skater profile (`ai_skater_profiles`, 193 profiles) | 0 or a per-skater skill factor (PROVISIONAL) | find stores of `+52` for that object type; read the profile entry for the challenge leader; or capture leader speed vs recorded speed | D-21, R1 default X=0 |
| U-04 | Does retail skip/degrade skeleton IK or cloth for distant/low-priority NPCs? | no `LowLOD` class; LOD switch location unknown | same `PhysicalPlayerHiLOD` (HIGH) | scan callers of skeleton-IK entry `82BDCA38` for AI/distance guards; compare retail NPC foot capture | R4/R6 |
| U-05 | Do challenge-type AIs (`AIClientType` 1) enable different `PathController` options (obstacle avoidance, wipeouts) than ambient AIs? | `AIController` ctor `824658C0` flags not read | `+156` = client type compared with 1 in `UpdateRubberBanding` (V) | read ctor and flag consumers; dump `AIController` fields | D-14/D-15 |
| U-06 | Can a follow-the-leader leader wipe out / respawn in retail? what does `ResetAILinesOnBail` reset to? | recorded lines contain no wipeout events (PCU Tour events {0,1,2}); `HandleWipeouts 8246EF78` exists | leader never bails on authored runs (PROVISIONAL) | read `HandleWipeouts/FindRespawnNode/TeleportToNode` conditions; capture an FTL where the player wipes out | D-14, R5 |
| U-07 | Exact meaning of line flag `0x01` and of the recorded skater-frame orientation (`03` F-R15: board↔skater from 0° to 180° depending on file/segment) | only inferred from `GetEffectiveBoardOrientationAsMatrix 82453A58` | `0x01` = board forward reversed vs travel (fakie/switch) (HIGH); skater-frame convention varies per recording (VERIFIED data) | read `Node::GetMatrix 82453AD0/82453C58` and the recorder (`encode_quat 82459B48` callers) fully; map to character natural stance; check retail video for Reda in the flagged stretches | D-12/D-26, R1 stance, R4 |
| U-08 | NPC locomotion state at spawn/during `CountdownDelay` pin and when `PinAI` is applied | script only pins; controller/graph state not observed | idle/rolling hold (PROVISIONAL) | retail capture of the first seconds; read `PinAI` consumer | D-18 |
| U-09 | Per-skater `dt` fed to `Actor::UpdatePhase*` (fixed 1/60 vs variable) and the exact interleaving with physics for NPCs | only call lists, no dt tracing | fixed 60 Hz sim (HIGH, `LIVING_WORLD.md` R2) | trace the caller chain from `SimUpdate1/2` into AI actor update | R3/R7 |
| U-10 | Retail interpolation of `AIPath::InterpolatedNode` (position/orientation between nodes) | not read | CE linear/nlerp; position error small (V: `interp_error.py`); orientation unmeasured | read `UpdateNodes 8246D560` / `UpdateApproximatedNode 8246C930` / `InterpolatedNode` code | D-26 detail |
| U-11 | Full clip inventory with durations/fps/loop/root-motion speed, and independent confirmation that NPC clip decoding equals the player's | clip names are hashed in abin; direct viewer launch needs full args | decoder shared with the player; no defect seen | `--lw-list-clips` run + a ClipBank dump tool (R0); run `animation/host/tests` for the shared sampler | `08` completeness |
| U-12 | Retail grind contact/type for leader grinds (class 5 trees chosen by physical grind state; `scoring_trick` tuple arrays empty) | requires physical grind simulation | leaf bridge (HIGH that it differs) | player-side grind publication reuse + retail video | D-11 |
| U-13 | Physical response of the skater to push/brake intents (time constants) needed to low-pass the rubber-band rate | not measured | none | scripted player runs (`--script-input`) measuring speed vs push/brake; later retail NPC capture | R3 |
| U-14 | Branch tables, `PickBestPath` cost, competitor-to-path assignment | known gap (mission side) | `FTL_LEADER.md` "FTL route support audit" | read `CheckForBranch 8246BEE0`, `PickBestPath 8246C1C8`, `FindNewPath 8246C7F8` | D-16 (mission) |
| U-15 | `+568` stuck/unstick state machine (`8246F818`, `AttemptToUnstickSkater 8246D168`) behaviour for challenge leaders | flow only | recovery from being blocked | read the function | D-14 |

## Answers to the audit questions that remain partly open
* Q4 (how blended), Q5 (playback speed): architecture VERIFIED; numeric values need U-01/U-02/U-13.
* Q9 (IK): same physical-skeleton IK as the player (HIGH); LOD behaviour U-04.
* Q10 (assets): list in `08`; completeness U-11.
* Q19: every row's "Evidence that resolves it" column.
| U-16 | Why does the stock graph re-enter `B_SWITCH` repeatedly for the synthetic fakie observations of an NPC? | `UpdateRidingFakie`/`IsRidingSwitch` inputs not fully modelled (see `18` §7) | switch clip stopgap (HIGH) | trace `core/riding_fakie.hpp` + the `Switch` state conditions with a debug dump of the condition values per tick | A4 graph path |
> U-16 update: with the graph-owned fakie flag the NPC graph is stable but never enters switch riding (see `18` §7); the clip stopgap remains.

### Update 2026-11-09 (L-22)
* U-06: PARTLY ANSWERED. `HandleWipeouts 8246EF78` is edge-driven from the physics wiping-out flag; the recorded lines carry no wipeout events, so a leader only bails through physics. See 21 L-22.

### Update 2026-11-09 (L-40)
* U-03: PARTLY ANSWERED. In `AdjustDesiredSpeed 82470830` X is `AIController+52`, a float copied in by `82471458` from another object's `+76` (externally supplied modifier); the gains are 0.3 and 0.125 (ai_skater default fields `156A6593...` / `DCD5DE4B...`); the result is clamped by the profile min / max speed (`profile+5988` / `+5992`, mode word `+6000`). See 26 sec. 8.
