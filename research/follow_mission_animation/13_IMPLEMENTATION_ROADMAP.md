# 13 — Phased implementation roadmap (plan only; nothing here has been implemented)

Ground rules (from the task and `AGENTS.md`): no rewrite of working NPC pathfinding, player physics, simulation timing or skateboarding rules; build everything from the user's ISO/XEX + TU3 (values read from `db.big` / archives, no typed-in constants without a PROVISIONAL label + `installer_manifest.json` entry);
each phase behind a flag so the current behaviour stays the rollback; preserve other sessions' uncommitted work; no commit/push unless the user asks.

## 0. Strategy

Retail = recorded line as *target* + controller intents + shared graphs + physics (`03`). The port cannot (yet) run a second physical skater (`DeckLab` is single-skater, `02` §1), but it **can** run a second graph-driven animation instance: `anim::SkaterAnimation::advance(graphs, dt, intents, AnimationPhysical, …)`
(`animation/host/include/skate3/anim/skater_animation.hpp:149-190`) takes exactly *intents + physical observations* and is already used for the player. So: keep the line as the kinematic truth for position, but **synthesise the intents and observations retail's controller/physics would
have produced**, and let the retail graph choose, blend and time the animation. That removes the dominant root cause with no change to physics or pathfinding (`11` §3). Escalate to a physical NPC body (R6) only if validation proves it necessary.

## 1. Phases (ordered by dependency)

### R0 — Evidence extraction and diagnostics (no behaviour change) — *ready now*
* **Objective:** turn open recoverable facts into data tables and add measurement hooks.
* **Root problem addressed:** U-01, U-02, U-03, U-07, U-11, U-13; no telemetry.
* **Files:** new read-only tools under `research/follow_mission_animation/tools/` (stategraph transition dump using `animation/graph` decoder or `animation/host/tools/export_collections_listing.py`; clip inventory/durations/fps/root-speed via `ClipBank`; `ai_skater/default` all 38 fields by hash with consumer map from `lst_pathctl_all.txt`; writers of `(PathController+4)->+52`);
  opt-in `--ai-telemetry` CSV in `tools/deck_viewer/living_world_system.hpp`/`main.cpp` (diagnostics only; `12` §2).
* **Retail refs:** `ActionGraph/MotionGraph_OnBoard`, `OnBoard.abin` blend spaces, `0x82470830`, `0x8246F300`, flag semantics `0x82453A58 / 82453AD0 / 82453C58`.
* **Changes:** none to runtime behaviour. **Dependencies:** none. **Risk:** very low. **Tests:** reproducibility of the dumps; telemetry-off byte-identical logs. **Expected improvement:** removes guessing from R1–R5. **Rollback:** delete tool/flag.

### R1 — Line-to-intent/observation producer (kinematic, no new physics)
* **Objective:** compute per NPC tick the intents and physical observations the retail controller/physics would produce from the recorded line.
* **Root problem:** D-02, D-04, D-05, D-06 (mechanism), D-12 (stance), D-24.
* **Files:** new `tools/deck_viewer/npc_intents.hpp` (+ tests); reads `AiPath` nodes (`living_world.hpp`), rubber band from `main.cpp`/`System`; writes an `anim::input::IntentMap` and an `AnimationPhysical` subset.
* **Retail refs (all VERIFIED unless noted):** `GenerateSpeedIntents 8246BAA8` (brake if measured ≥ adjusted else push), `AdjustDesiredSpeed 82470830` (`desired + 0.3·desired·X + 0.125·desired·s`, X=0 until U-03), `GenerateTurnIntents 8246ACF0` / `TurnOnGround 82471070` (clamp(|err|/18°,0,1), signed; three intents), `CheckForImpendingTrick 824691A0`/`GenerateTrickIntents 8246A2E0` (HIGH, `FTL_LEADER.md`), look-ahead nodes +2/+15/+30/+45 frames and push rule 0.97/40° (`LIVING_WORLD.md` R7, HIGH),
  `ResolveOffBoardStatus 824712E0`, `CheckForImpendingOffBoard 824690B0` (<60 frames).
* **Changes:** (1) read `ai_skater/default` fields from `db.big` at runtime instead of `Policy` constants (build rule; installer-manifest entry); (2) derive *measured speed* from the line (speed at the current time × rubber-band rate) and *desired speed* at +30 frames × `(1+0.125 s)` → push/brake intents; (3) heading error = angle between current heading and the look-ahead node direction → turn intents; (4) grounded/air/time-to-land from node flags and air spans; (5) stance from flag 0x01 plus the character's natural stance (after U-07); (6) apply `s` to the desired speed intent **and** keep the line-time rate for position (R3 refines).
* **Dependencies:** R0 (U-03, U-07). **Risk:** medium: observation coverage (the player's 81 HOST stand-ins vs. what an NPC can supply; 71 graph conditions unsupported in the reference); mitigated by the graph's explicit "unsupported = error/flag" policy. **Tests:** unit tests on synthetic lines; M6, M8, M9. **Expected improvement:** push/brake/turn signals exist for the first time. **Rollback:** unused unless R2's flag is on.

### R2 — Graph-driven NPC pose (second `SkaterAnimation` per leader)
* **Objective:** the leader's pose, blends, timing and board bone come from the retail graphs.
* **Root problem:** D-01, D-02, D-03, D-08, D-10, D-24 (the dominant gap).
* **Files:** `tools/deck_viewer/living_world_system.hpp` (new optional `AiSlot::graph` replacing `Pedestrian::play` for the leader), new `tools/deck_viewer/npc_graph_skater.{hpp,cpp}` modelled on `graph_skater.cpp` (load stock graphs once, `SkaterAnimation` per NPC), `animation/host` unchanged; leader skin binding (existing `Binding`/`apply_leader_helpers`).
* **Retail refs:** `Actor::UpdatePhase1/2 82592FD8/82593128` + `SetUpPhysics`, `Actor::GenerateActionGraphIntents 82594310` (AI branch), graph runtime already TU3-generated-semantics.
* **Changes:** instantiate `SkaterAnimation` with the pro-skater/stance of the NPC, feed R1's intents/observations each **simulation tick** (not per render frame), take `pose`/`hierarchy` → existing palette path; board = graph board part (R4 refines); root placement still from the line (position) with orientation policy per R4/D-26.
* **Dependencies:** R1. **Risk:** high-ish but contained: per-NPC graph cost (budget ≤ 3 ambient + 1 leader), uncovered conditions, binding of 101-joint Reda to the graph hierarchy (already done for clips). **Tests:** T-01..T-06, M3/M4/M6/M7; compare against player graph on same stream. **Expected improvement:** largest single improvement (RC-1/RC-2). **Rollback:** `--npc-graph off` (default off until T-01..T-06 pass) falls back to the existing path.

### R3 — Playback-speed, root-motion and cadence synchronisation
* **Objective:** reconcile graph-authored motion with line-authored position (feet vs ground, push cadence vs speed, rubber-band slow-downs).
* **Root problem:** D-06, D-07, D-24, U-13.
* **Files:** `npc_graph_skater.*`, `update_ai`.
* **Changes:** (a) measure the graph's root-motion/physics-packet translation vs line speed per state (R0 tools + T-03); (b) rubber band: instead of scaling path time instantly, low-pass the line-time rate with the time constant measured from the player's push/brake response (U-13) so the visible deceleration is physical; (c) optional play-rate matching only where the retail tree/phase blend does it (do not invent); (d) residual position correction smoothing (never > M1 bound).
* **Dependencies:** R2, measurements. **Risk:** medium (tuning without retail NPC capture). **Tests:** T-03, T-06, M2, M9. **Expected improvement:** removes foot slide/slow-motion read. **Rollback:** feature sub-flag.

### R4 — Board, orientation and contact
* **Objective:** consistent body/board orientation and ground contact.
* **Root problem:** D-12, D-17, D-26; F-R15.
* **Changes:** orientation policy from graph stance + physical yaw proxy (line heading), board on the graph's board bone except during flips/slides where the recorded board quaternion composes (existing `leader_board` logic reduced); ground clamp (host ground probe with the recorded 0.95 m offset as tolerance, not as a constant — derive per-line median); optional reuse of `foot_ik.hpp` only after a physical-parts mapping exists (R6 gating).
* **Dependencies:** R2, U-07. **Risk:** medium. **Tests:** T-05, T-08, T-12, M2, M7. **Expected improvement:** removes "board walking under feet"/facing artefacts. **Rollback:** sub-flag.

### R5 — Tricks, specials, off-board
* **Objective:** retail-equivalent trick starts/landings and off-board transitions.
* **Root problem:** D-09, D-11, D-13, D-25.
* **Changes:** trick intents from the scorable class table (class 1/2 `TrickIntent` + height; class 4 `RightAirGrab/RightGroundGrab` with `TweakY=-1` for id 55 and `TweakX=1` for id 57; class 9/11 slide/revert intents), 60-frame anticipation; grind class 5 stays on leaf bridges until a synthetic grind publication exists; off-board through the existing off-board host (`offboard_*`, `animation/host/.../offboard.hpp`) with `ResolveOffBoardStatus` logic; stance mirroring.
* **Dependencies:** R2 (+R1 intents), `offboard` modules. **Risk:** medium-high (grinds). **Tests:** T-07, T-09, M10. **Expected improvement:** clean tricks, no riding clip during dismount. **Rollback:** per-class flags.

### R6 — Physical NPC body (conditional; **not recommended until evidence demands it**)
* **Objective:** give NPCs a physics body fed by `AIPhysicsInput` (desired deck frame + desired velocity) like retail.
* **Evidence required to start:** M2/M3/M7 fail after R1–R5, **or** retail captures show physical interaction with the player/world that the kinematic NPC cannot reproduce (collision, bail, push reactions).
* **Work:** multi-instance `DeckLab` + skeleton drives + IK per NPC, `PhysicalPlayerHiLOD` 5-phase equivalent (`82DB4048…82DB6EC0`), `BlendToPath/GeneratePhysicsInput` equivalents. **Risk:** very high (touches physics lab and timing — forbidden by current constraints without explicit user direction).

### R7 — Presentation cadence and clean-up
* **Changes:** step NPC logic at the 60 Hz sim tick with sub-tick interpolation for rendering (D-19; matches the player's `alpha`), face/hand streams (D-22), helper joints for ambient AI, correct stale TU3 address comments (D-20), manifest entries (D-23). **Dependencies:** R2. **Risk:** low. **Tests:** T-10. **Rollback:** trivial.

## 2. Dependency graph
`R0 → R1 → R2 → {R3, R4, R5} → R7`; `R6` only after validation; mission-side route work (D-16 branch tables/competitors) is independent and should proceed in parallel by whoever owns missions.

## 3. Smallest set with the largest improvement
**R0 + R1 + R2**, with the stance subset of R4 (mirroring from the graph). This covers D-01/02/03/04/05/08/10/12/24 and part of D-06/D-26.

## 4. Readiness (Q20)
R0: ready. R1/R2: specification-ready at the design level (verified controller semantics, verified interfaces, known unknowns that do not block: U-03 default X=0 flagged PROVISIONAL; U-01/U-02 are extractable during R0). R3–R5: ready after R0 measurements and R2. R6: not ready, not requested. See `00_MASTER_INDEX.md`.
