# 23 — PathController frame order, gradient and speed intents (retail audit, static)

Written 2026-11-09 (audit-first). Listings in `research/private/follow_mission_animation/` (git-ignored): `gen_speed.txt`, `grad.txt`, `gen_push.txt`, `gen_brake.txt`, `resets.txt`, `gen_phys_input.txt`. RECOVERED unless marked.

## 1. `PathController::Update 8246FA30` — order of work in one AI frame (from the call list)
1. `AI::GetActorsPathRelativePosition 82467FC8` (where the actor is on its path); if there is no current path: `FindNewPath 8246C7F8`.
2. `ToggleOffboardState::ResolveOffBoardStatus 824712E0` (mount / dismount decisions; research 03).
3. `UpdateVelocity 8246BCF8` (the speed the controller works with, `this+808`), `UpdateRubberBanding 8246F5B0` (+ its sub-blocks `8246F6E8`, `8246F818`, `8246F938`: follow / race scalars and the wipeout floor).
4. `UpdateNodes 8246D560` (advance the node cursor along the recorded line), `UpdateAirborneStatus 8246A700`, `CalculatePathDeviation 8246AA00`.
5. Sub-blocks `8246FFF8` (unstick: `Path::FindSafeNodeIndex 82455728`, `AIController::SwapControllers 824661A8`) and `82470120` (`AI::CalculateGradient`, move + turn intents for the off-path case).
6. Intent generation, in this order: `GenerateSpeedIntents 8246BAA8` (push / brake), `GenerateTrickIntents 8246A2E0`, `GenerateMoveIntents 8246AE08`, `GenerateTurnIntents 8246ACF0`, then `BlendToPath 8246DB50` and the tail block `8246FE38`.
7. A second routine (`82470200..`) runs after the intents: `HandleWipeouts 8246EF78`, `GetCachedDeckTransformForPhysics 8246DD40`, `GeneratePhysicsInput 8246DE38` (doc 22 section 2), `ResolveOffBoardStatus` again, `Skateboard::SetVelocity 82C04168`, `GenerateGestureIntents 82470718`.
CE (`living_world_system.hpp`) merges steps 3-6 into `graph_locomotion` and replays 4 kinematically; step 5 (unstick / safe node) and 7 (physics input, wipeouts) have no counterpart (D-14, S-07).

## 2. `AI::CalculateGradient 8246B9C0` (`grad.txt`)
`gradient = (A.y - B.y) / hypot(A.x - B.x, A.z - B.z)` when the horizontal distance exceeds a small epsilon (`82060C50`-region constant at `14920(r7)`), else 0. Called from `GenerateSpeedIntents` (`8246BBF0`) with the controller's two world points (the actor's position and a point derived from the path, argument roles in `8246BB00..BBF0`: the node velocity `this+608..616` scaled and the frame vector `this+480/496`); the result is `f2` of `GeneratePushIntents` / `GenerateBrakeIntents`. A gradient below -0.22 (steep downhill) multiplies the push threshold by 0.3; above +0.22 (uphill) multiplies the brake scale by 0.4 (doc 22 section 10). CE passes no gradient, so banks and ramps are ridden with the flat-ground rule (S-12).

## 3. `GenerateSpeedIntents 8246BAA8`
* Returns immediately when the actor's physics block byte `+438` is set (read through the actor component at `+44` virtual `+20`, `+8` of its result): INFERRED = the skater is not under normal ground control (off-board / airborne); push and brake intents are therefore not produced in that state.
* Computes the gradient, reads two collection values (hash keys `0xB1B6D...` / `0x3B4318...` style 64-bit ids; defaults at `820D0850`) and compares them with `this+828`, then `AdjustDesiredSpeed 82470830` (rubber band: `desired * (1 + 0.3 X + 0.125 s)`, doc 03), then `GeneratePushIntents 8246B4C8` and `GenerateBrakeIntents 8246B810`.

## 4. Turn path
`GenerateTurnIntents 8246ACF0`: ground -> `OnBoardMotion::TurnOnGround 82471070` (the same motion message as the player), air -> `GenerateTurnIntentsAir 8246B358` (`OnBoardMotion::TurnInAir 82471188`, `AI::CalculateManualIntentValue 82469338`, `OnBoardMotion::SetBoardAdjust 82471008`). So retail turns by sending the same `OnBoardMotion` requests a pad would; the graph's `Turn` intent is not written directly.

## 5. Gaps this opens for CE (no implementation)
| id | gap | where |
|---|---|---|
| P-01 | no gradient input to push / brake (banks, ramps) | doc 22 sec. 10, this doc sec. 2 |
| P-02 | brake is boolean, retail strength is continuous | doc 22 sec. 10 |
| P-03 | no "skip speed intents while physics byte +438" state | sec. 3 |
| P-04 | turn intent is written to the graph directly; retail sends OnBoardMotion turn requests (air turn / board adjust too) | sec. 4 |
| P-05 | unstick (`8246FFF8`) / safe node / physics input / wipeout have no CE counterpart | sec. 1 |
| P-06 | field map of the controller (`+776`, `+796`, `+852`, `+923`, `+808`, `+824`, `+828`, `+832`, `+568`) known only by use; `MinimalReset 82468AC8` / `FullReset 82468C10` store zero/initial values (`resets.txt`) | open |
