# 19 — Everything missing for follow-mission skaters (priority list)

User direction (2026-11-09): "focus on all the missing things for the follow skaters first" (goal: all follow-mission skaters at parity). This is the consolidated checklist; each row links the evidence (`03`, `15`, `18`) and the discrepancy ID (`10`). Status column tracks work. Living-world (ambient/Skate-With) skaters are audited in `20_LIVING_WORLD_SKATERS_AUDIT.md` and share most of the animation items.

Priority: **P0** dominant visual gap · **P1** clearly visible · **P2** situational · **P3** polish/behavioural completeness.

## A. Animation and locomotion

| # | Missing / wrong | Retail evidence | Pri | D-ID | Plan | Status |
|---|---|---|---|---|---|---|
| A1 | Graph-driven pose (BTREE_RIDING responding to speed/turn/crouch/lean; push/brake/kickturn/landing/trick states with authored transitions) | F-R01..R05, F-R13, `18` §2 | P0 | D-01/02/03/08 | R1 intent+observation producer → R2 second `SkaterAnimation` | **partly done** (ground riding, push, brake, turn from the stock graph via `npc_graph_skater.hpp`; tricks/air/grinds/off-board/switch still clip bridges) |
| A2 | Retail blend times and CYC1/CYC2 push sequence | `18` §2 | P1 | D-08 | direct (stopgap until A1) | **done** (scratch-verified) |
| A3 | Root orientation = effective board orientation | `18` §1 | P0 | D-26 | direct (stopgap) | **done** for ground nodes; air/off-board still skater frame |
| A4 | Switch/fakie riding: `R_SWITCH_RIDE_*` clips / graph mirroring on flag 0x01 (7–56 % of nodes) | `18` §3, F-R14/15 | P0 | D-12 | A1 (graph) or stopgap clip swap | **stopgap done** (`R_SWITCH_RIDE_N_0_N` on flag-0x01 ground nodes); graph fakie flaps (U-16) |
| A5 | Push variants by steering/direction/mongo/left-right foot (120 push clips, only `LSTR_N_0` used) | `18` §3 | P1 | D-04 | A1; stopgap: choose LEFT/RIGHT/HSTR by heading error sign (threshold from `ai_skater` attrs) | open |
| A6 | Brake/decel states (rubber-band slow-downs, stops) | `18` §2 (`B_BRAKE_*` 0.2 s) | P1 | D-05 | A1 | open |
| A7 | Turn / lean / kickturn / hard-turn states | F-R03, `18` §2 | P0 | D-05 | A1 (turn intent already specified: `clamp(|err|/18°)`) | open |
| A8 | Rubber band applied to desired speed (push/brake), incl. `0.3·X` term | F-R07/08 | P1 | D-06/21 | A1 + U-03 | open |
| A9 | Clip root-motion vs line speed reconciliation; push cadence tied to speed | `06` | P1 | D-07/24 | R3 | open |
| A10 | Trick anticipation (look-ahead ≤ 60 frames) and graph trick phases; landing states | F-R02, `05` | P1 | D-09/10/25 | R5 | open |
| A11 | Grabs/grinds/slides/reverts via graph trees (twist/CoG/decel branches), grind contact | FTL_LEADER audit, U-12 | P2 | D-11 | R5 | open |
| A12 | Off-board segments (flag 0x08; 3.5–9 % of nodes in 4/6 files): dismount, run/hop, remount | F-R02/18, `18` §1 | P1 | D-13 | R5 (offboard host) | open |
| A13 | Start/countdown pose and pin behaviour | U-08 | P2 | D-18 | capture needed | open |
| A14 | Board↔foot contact, ground conformity, IK | F-R05, `07` | P1 | D-17 | R4 / R6 | open |
| A15 | 60 Hz stepping + sub-tick interpolation for NPCs | `06` §3 | P2 | D-19 | R7 | open |
| A16 | Face/hand streams, helper joints for all models | FTL_LEADER | P3 | D-22 | R7 | open |

## B. Behaviour and lifecycle

| # | Missing / wrong | Retail evidence | Pri | Plan | Status |
|---|---|---|---|---|---|
| B1 | **Wipeout / bail / respawn** of the leader: `HandleWipeouts 8246EF78` → `WipeoutBegin 8246EE30` (max duration from `ai_skater/default`: **follow 3.0 s** `D77CC010017FCCD0`, race 3.0 s, ambient 2.0 s `ECEC585830D72610`; clamp table `kLongestAIBailAllowed` max 7.9) → `UpdateWipingOut 8246EA90` (skeleton `CollideWithWorldOnly`) → `FindRespawnNode 8246ED68` → `TeleportToNode 8246E558` / `FullReset` | F-R02 + new (`20`) | P2 (recorded runs have no wipeout events; reachability U-06) | after A1 + U-06 | open |
| B2 | **Post-mission conversion:** `ExitAiBasedChallenge 8245CE20` → for every player of type 3 (challenge AI) `ConvertToAmbientSkater 8245D7C8` (finds paths within a radius, best by `CalculateConvertToAmbientPathScore 8245BBA0`, places the skater on that node with `82453C58` placement, `CreateAiController` as ambient) — the leader keeps skating after the challenge if the ambient cap (`+592/+596`) allows and the recipe is usable; otherwise unspawned | new (`20`) | P2 | needs ambient AI (models/lines) | open (CE: `stop_leader` removes him) |
| B3 | Obstacle avoidance (pedestrians, vehicles, skaters, DMOs; `ObstacleAvoider` strategies, `CalculateSpeedAdjust`, skitching, safe position) applied in `UpdateNodes` (`PickAvoidanceStrategy 82465578`, `AdjustDesiredDestinationNode 82464E30`) | `20` | P2 | after A1 (needs physical-ish NPC) | open |
| B4 | Stuck/unstick state machine (`+568`; `AttemptToUnstickSkater 8246D168`) | F-R02 | P3 | with B1 | open |
| B5 | Gestures (`TriggerGesture`) — **no exported script calls them** | F-R11 | P3 | skip unless seen | n/a |
| B6 | `ResetAILinesOnBail` / session-marker reset point | FTL guide §6 | P2 | read `TeleportToNode` semantics | PROVISIONAL |
| B7 | Per-mission data: branch tables, competitors, multiple leaders (`ftl_indu_01` 4 heads, `ftl_dwtn_01` 7), start slots for 3-matrix records | FTL_LEADER | P1 (mission-specific) | mission-side | open |
| B8 | Leader character recipes for the other FTL missions (model producer) | FTL guide §5 | P1 (mission-specific) | converter | open |

## C. Audio and presentation

| # | Missing | Evidence | Pri | Status |
|---|---|---|---|---|
| C1 | **Skater audio for AI actors** (board roll/grind/pop/land, foley). Retail NPCs are full actors with the player's audio path; `AISkaterManager::UpdateAudioEvents 8245EAA8`, `TrickObservedEvent 8245E8C0`, `WipeoutObservedEvent 8245E6C8`, `RespawnObservedEvent 8245E848` (character-indexed through `characters_marquee`) post AI trick/wipeout/respawn events. CE AI files contain no audio code | new | P1 | open (audio session owns the audio chain; coordinate) |
| C2 | Distance callback messages (`UpdateSkaterDistanceCallbackMessages 8245E4A0`) — host already feeds `Leader.GetDistanceToSkater` | FTL guide | — | **present** (host) |
| C3 | Opacity/fade, hats/hair, clothing variants for leaders | LIVING_WORLD | P3 | partly present |

## D. Data/buildability

| # | Item | Pri | Status |
|---|---|---|---|
| D1 | Read `ai_skater/default` values (turn 18°, push thresholds, rubber band, bail durations, `+0.3`) from `db.big` at runtime instead of `Policy` constants | P1 (build rule) | open |
| D2 | Leader model producer from ISO/XEX only (`convert_fingers.py` needs sibling recomp tree) | P1 | open (manifest PROVISIONAL) |
| D3 | `ActionGraph` XML include invalid XML (`T_Antic_Ollie.xml`) breaks a text dump | P3 | note |

## Order of work
1. A2/A3 (done) → 2. R1 pure intent producer (A5/A6/A7/A8 signals, testable) → 3. A4 switch riding (graph or stopgap with a visual check on a flagged stretch) → 4. R2 graph pose (A1, subsumes A5–A7) → 5. A10/A12 tricks and off-board → 6. B1/B3 behaviours → 7. C1 audio with the audio owner → 8. mission data B7/B8.

## Status update 2026-11-09 (late)
Done in the scratch build: A2, A3, A4 (graph switch riding, then stable), A5 partly (non-mongo push foot), A6 (brake), A7 (turn, sign PROVISIONAL), landing handover (part of A10/D-10). Next: trick states through the graph (A10/A11), off-board (A12), bail/respawn (B1), obstacle avoidance (B3), post-mission ambient conversion (B2), leader audio (C1), mission data (B7/B8).

## Off-board segments (A12) — retail facts gathered 2026-11-09 (implementation still open)
* `ToggleOffboardState::ResolveOffBoardStatus 824712E0` (listing `lst_resolve_offboard.txt`): a small debounce — when the state (`this+0`) is 1 or 2 (selected by the two boolean arguments) and its counter (`this+4`) exceeds 4 frames, it writes **two Action-graph intents with value 1.0** (hash-keyed, strings runtime-initialised; the stock graphs name them `OB_Dismount` and `OB_Toggle`, `MotionGraph_OnBoard.xml` `AttachIntent` lines) and resets the counter; otherwise the counter increments. So an NPC leaves the board by *intents*, like the player.
* `OffBoardMotion::GenerateMoveIntents 82470D08` and `GenerateTurnIntents 82470D78` write the run direction/magnitude intents (two `FastString` writes each; the turn variant also reads `scoring_trick` for the current scorable via `GetScorableIDString`).
* `CheckForImpendingOffBoard 824690B0` looks fewer than 60 frames ahead so the dismount starts before the flagged node (`FTL_LEADER.md`); `kOffboardFinalMaxDot` = 0.95 (final heading alignment).
* The player-side off-board graph states and observations already exist (`animation/host/.../offboard.hpp`, `offboard_owner.hpp` in `tools/deck_viewer`, ~60 observation fields in `OffboardAttributes`); an NPC feed needs a reduced subset (biped ground state, locomotion state, cadence phase, look direction). Plan: extend `GraphDriver::Signals` with `offboard` (+ run speed/heading) once the ground/air/trick set is stable; verify on `ftl_univ_02` segment 10 (31 samples with flags 0x09) and `ftl_indu_01`.

## Status update 2026-11-09 (evening)
Done and verified in the scratch build on PCU Tour (details in `21_*` L-08…L-18): graph ground riding incl. push/brake/turn/switch, graph pops (ollie/flips/shuvits), air grabs with tweaks, graph landing, stance-agnostic push foot, `db.big` attributes, 4 m route radius for all six missions (real-loader test `challenge_route_chains`).
Still clip bridges: grinds (class 5), slides (9), reverts (11), grab kinds other than bs, ground grabs, grind-exit pops. Still missing: off-board behaviour (the leader stands beside the board; retail walks/runs: PCU Tour frames 2326–2519, the last ~6 s before the end volume), bail/respawn, obstacle avoidance, post-mission ambient conversion, leader IK/contact, hand/face streams.
**C1 audio (requirement for the audio owner):** retail AI skaters are full actors with the skateboard audio path, fed from per-skater `SkateBoard` physics outputs (rolling voices `SFXObj_SkateBoard::UpdateRolling 824C6198` / `UpdateVoices 824C9058` per `rolling-voice-chain.md`, grind/pop/land events) and with `AISkaterManager::UpdateAudioEvents 8245EAA8`. The port's board audio (`board_audio`, `class_rolling_audio` in `main.cpp`) is wired to the player's physical board only. A leader hookup needs: a second board-audio object whose inputs (speed, ground contact, surface, grind/pop events) come from the leader's line (speed/flags/events), 3D-positioned at the leader, distance-attenuated. Not started; coordinate with the session that owns the audio chain.
Grinds: graph grind states need a physical grind classification (family 400..405, animation chromosome, `GrindState` name; `grind_state.hpp`, `graph_skater.hpp` `PhysicalPublication` grind fields). A name → (family, approach) mapping for `bs_50_50`, `bs_nosegrind`, `bs_5_o`, `fs_crook` still has to be derived from the grind chromosome tables before the graph can select the retail grind trees.

### Status update 2026-11-09 (late)
* A11 grinds: **done via graph** (L-20; names only, chromosome fields reset-valued). Slides/reverts FS: done (L-19). Off-board walking: **wired, unverified** (L-21). Still open: bail/respawn, obstacle avoidance, ambient conversion, leader audio, IK/contact, hand/face streams, per-mission leader data, BS slides/reverts, BF_ grinds, ground-grab tree.
* Bail/respawn (2026-11-09, L-22): retail trigger is physics-driven; the CE leader has no physics body, so this is deferred until a collision source exists (not an animation gap). Graph wipeout states are available.
