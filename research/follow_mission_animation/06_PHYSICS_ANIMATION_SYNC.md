# 06 — Physics / navigation / animation synchronisation

## 1. Who drives whom

| Quantity | Retail NPC | Current C++ NPC | Evidence |
|---|---|---|---|
| Position & velocity | **physics** (`PhysicalPlayerHiLOD`), steered by `AIPhysicsInput` (desired deck frame + desired velocity from the line) and by forces from push/brake/turn intents | **the recorded line** (`sample_path`), time-scaled by the rubber band; physics absent | F-R04/F-R05 (V/H); F-C01 (V) |
| Speed regulation | push/brake **intents** compare measured speed (`PathController+808`) with `AdjustDesiredSpeed(…)` | none; speed = recorded speed × `(1+0.125 s)` implicitly | F-R06/F-R07 (V) |
| Heading/turn | turn intent = `clamp(|heading error|/18°,0,1)` into graph + physics steering (`+824` error from `CalculatePathDeviation`) | recorded skater/board quaternion, nlerp between nodes | F-R03 (V) |
| Animation clip/blend | graphs from intents + **physics feedback** (observations of the completed tick) | clip name state machine from line events/flags | F-R01 (V), ANIMATION_GRAPH (V) |
| Root motion | **animation → physics coupling exists**: the motion graph publishes a physics packet (`PhysicsPosePacket`, trajectory/animation translation, `ForcePhysics` modes incl. `FOLLOW_ANIMATION_DATA`) that physics may follow in specific states (e.g. tricks, off-board) | root motion computed and discarded | `skater_animation.hpp` "physics packet"; F-R12(4) (V) |

**Answer to Q6:** in retail, *both* directions exist — physics drives position/velocity (and gives the graph its feedback); the graph's output
feeds back to physics as a packet for the states that need animation-authored motion. In the CE NPC *neither exists*: the line drives
both the position and (via flags/events) the clip choice, and the clip never influences motion.

## 2. Retail update order (verified pieces)

Per simulated skater tick (`LIVING_WORLD.md` R2: `SimUpdate1 82859E70` / `SimUpdate2 8285A3C0`, 60 Hz; AI manager at `82859F20`):
1. `Actor::GenerateActionGraphIntents` `82594310` → (NPC) `PathController::Update` → intents + `AIPhysicsInput` (V).
2. `Actor::UpdatePhase1/2` (`82592FD8`, `82593128`; graph evaluation, `SkaterAnim::ToggleSkaterStates`, `AnimCommandSystem::EndCommandSet`,
   `SetUpBlendPoseStream`, `Animatable::PostBSJob`) → pose + physics packet (V: call list `lst_actor_update_phases.txt`; ordering between 1/2 and physics
   follows `ANIMATION_GRAPH`: graphs read the *completed* physics output of the preceding tick).
3. `PhysicalPlayerHiLOD::Update1_ProcessInput … Update5_ProcessOutput` (V names): input copy (AIPhysicsInput), logic, state, post-engine adjust, output.
CE player replicates this order (`graph_skater.hpp` header: "every observation the graphs consume is derived from the completed lab output of the preceding tick").

## 3. Current C++ order (V)
`main.cpp:7239-7257`: render frame → Δticks → `lw_system->update(dt)` (all AI logic once, with `dt = Δticks × timestep`) → `pose()`. The NPC update is
**variable-step per render frame but quantised to whole physics ticks**; time inside `update_ai` advances `a.seconds += dt·rate` (continuous), clip time
`+= dt·rate`, state decisions once per call. Consequences:
* sim-time speed of the NPC is frame-rate independent (line time is advanced by the true elapsed ticks) — **H-FPS (frame-rate dependent position) refuted for position**;
* state transitions and `finished()` polling are quantised to render-frame boundaries (at 30 fps a transition can fire up to 2 ticks late; at ≥60 fps
  ≤1 tick) — timing jitter is small but nonzero (U/measure T-10);
* `pose()` only runs `if (dt > 0 || !posed)`, so uncapped-fps frames without a tick reuse the previous pose (no interpolation between ticks) → **NPC motion is
  stepped at 60 Hz even when rendering faster**; the player is rendered with sub-tick `alpha` (`main.cpp:7236`) — a visible smoothness difference at >60 fps (H, measure T-10).
* the follower's rubber-band input uses the player's position from the same frame (`set_leader_follower(me,wiping)`).

## 4. Desired vs actual velocity, headings, turn rate
* Retail has two quantities: *desired* (line node, rubber-banded) and *actual* (physics). The NPC lags and overshoots physically; push/brake and graph
  state transitions react to the **difference**. CE has only "desired", so any posture that depends on the difference (push vs coast, brake lean, turn lean)
  has nothing to read — D-04/D-05.
* Turn rate: line heading changes up to p90 70–146 °/s, p99 270–610 °/s (`03` F-R14) — physics-limited in retail (the skater cannot instantly yaw; kickturn/hard-turn
  graph states exist for these) but **instantaneous** in CE (recorded quaternions nlerp'd). Body yaw therefore snaps with the board in sharp turns.
* Surface angle / slope: retail receives gradient (`AI::CalculateGradient`) and ground normal from physics; CE places the root at the recorded node (median 0.95 m above
  the collision ground per `living_world_system.hpp:431`) with no ground conformity, so it ignores any difference between today's collision mesh and the recording.

## 5. Foot/body sliding, jerk, desync — what the evidence supports
| Symptom | Mechanism in CE (V) | Confidence | Test |
|---|---|---|---|
| Foot sliding during push | clip root motion (stroke travel) is integrated then replaced by line position; speed during a stroke is the *recorded* speed, not the clip's | H | T-03 compare clip root speed with line speed over push intervals |
| Gliding statue in coast | `R_IDLE_RIDE_N_0_CYC` has no speed/turn response | H | T-02 |
| Body "swings" in turns | yaw from recorded quaternion, no lean, no counter-rotation (retail `MatchTwistAndLean`, `BodySpin`) | H | T-05 |
| Leader slowing down looks like slow motion | rubber-band 0.875 scales **path time** but leaves push cadence and clip phase at 1× (and the time-scaled root rotates 12 % slower, too) | H | T-06 |
| Pop looks late/early | event-time pop vs retail look-ahead anticipation; air half rate-fitted [0.5,3] | H | T-07 |
| Jerky corners | linear position interpolation error p90 ≈ 0.08 m → **not** a root cause (interp_error.py); quaternion nlerp and velocity discontinuities at nodes untested | refuted/untested | T-05 |
| Frame-rate dependence | position none; transitions ±1 render frame; sub-tick interpolation absent | H | T-10 |

## 6. What must be preserved
Do not alter NPC pathfinding (`FindNewPath` stand-ins/route chain), player physics, simulation timing or skateboarding rules. The recommended fix
(see `13`) keeps the recorded-line kinematics as the *driver of position* and adds a graph-driven animation layer fed by synthetic observations; whether a
physical NPC body is eventually needed is gated by validation (R6).
