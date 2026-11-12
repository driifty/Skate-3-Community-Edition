# 16 — Agent hand-off (resume point for the follow-mission NPC animation audit)

Created 2026-11-09 by the Sonnet 5.5 coordinator session started from `local_8c1b53a2-3a6c-4141-b051-70e68dda3f36`. The single shared checkpoint is the root `HANDOFF.md`; this file is the detailed hand-over for this audit and is linked from there. Do not create a competing checkpoint.

## Goal
Reverse-engineer retail Skate 3's follow-mission NPC (AI skater) animation/locomotion, compare with the Community Edition C++ port, produce a reconstruction specification and a phased roadmap for retail behavioural/visual parity. **Audit and planning only** — nothing was implemented.

## Paths
* Source root: `G:\Skate 3 recomp\skate3-cpp-playtest` (branch `main`, HEAD `29d6cc5`, dirty tree preserved). Build output (not source): `work/audio-focus-build/tools/deck_viewer/Release/skate3_deck_viewer.exe`.
* Audit: `research/follow_mission_animation/00_MASTER_INDEX.md … 17_*.md`; tools in `research/follow_mission_animation/tools/`; ignored disassembly in `research/private/follow_mission_animation/`.
* Pre-edit preservation snapshot of `HANDOFF.md`/`PROJECT_MEMORY.md`/`MISSION_SYSTEM_AUDIT.md`: `private/mission-audit-backups/20261109-113901-297`.
* Shared notes folder (outside repo): `C:\Users\frdri\AppData\Local\Claude-Data\claude_pzs8sxrjxfjjc\side-session-notes\local_8c1b53a2-3a6c-4141-b051-70e68dda3f36\follow-mission-animation-audit.md`.

## Phases completed
1 Resource/architecture discovery · 2 C++ pipeline trace · 3 retail architecture (controller creation → intents → physics) · 4 locomotion state reconstruction (vocabulary + transition graph; numeric transition data deferred U-01) ·
5 blending (CE numbers verified; retail values = stategraph data, not extracted) · 6 sync/update order · 7 skeleton/IK/board contact (IK = player's physical skeleton path, HIGH) · 8 asset mapping (clip inventory incomplete U-11) ·
9 mission integration (cross-reference) · 10 matrix · 11 root causes · 12 validation plan · 13 roadmap · 14–17 deliverables. **No phase is blocked; several are partial as listed in `14`.**

## Key discoveries (details in `03`, `15`)
1. Retail NPC = `Actor` + `AIController`/`PathController`; its intents replace the pad listener (`Actor::GenerateActionGraphIntents 82594310`, vtable slot +28 = `824701F8`); `BlendToPath 8246DB50` → `AIPhysicsInput` → `PhysicalPlayerHiLOD::Update1_ProcessInput 82DB4048`. The recorded line is a target; animation comes from the shared Action/Motion graphs; physics/skeleton/IK are the player's.
2. Follow rubber band: `CalculateRubberBandingForFollow 8246F300` (challenge type 23; `s` ∈ [−1,1], 5 m/15 m window, behind → negative, follower wipeout → −1) feeds `AdjustDesiredSpeed 82470830`: `desired·(1 + 0.3·X + 0.125·s)` → push/brake **intents**. CE reproduces `s` but applies it to path time. `X` unknown (U-03).
3. Turn intent = `clamp(|heading err| / 18°, 0, 1)` ×3 intents (`82471070`, attr `FED24A60BD8606F7` = 18.0).
4. No follow-the-leader mission script animates the NPC; scripts only spawn/pin/start/reposition (census of 2,895 chunks). `FOLLOW_ANIMATION_DATA` is a `ForcePhysics` graph mode, `FollowTrickPattern` belongs to 1-Up.
5. CE leader is a kinematic replay: position from `sample_path`, fixed riding clip, hand-written clip state machine, 0.15 s crossfades, root motion discarded, no IK (`02`).
6. Retail line data: leaders cruise ≈ 8 m/s, turn up to p90 70–146 °/s, 21–34 % airborne, 7–56 % switch-flag nodes, 0–9 % off-board; recorded board↔skater orientation relation varies 0°–180° by file (`03` F-R14/F-R15). Linear position interpolation is *not* a significant roughness source (p90 ≈ 0.08 m).

## Function mappings (retail, candidate TU3)
`PathController::Update 8246FA30` · `GenerateSpeedIntents 8246BAA8` · `GeneratePushIntents 8246B4C8` · `GenerateBrakeIntents 8246B810` · `GenerateTurnIntents 8246ACF0` · `OnBoardMotion::TurnOnGround 82471070` · `GenerateTrickIntents 8246A2E0` · `CheckForImpendingTrick 824691A0` ·
`BlendToPath 8246DB50` · `GeneratePhysicsInput 8246DE38` · `AdjustDesiredSpeed 82470830` · `UpdateRubberBanding 8246F5B0` · `CalculateRubberBandingForFollow 8246F300` / `ForRace 8246F0F0` · `ResolveOffBoardStatus 824712E0` ·
`HandleWipeouts 8246EF78` · `FindNewPath 8246C7F8` · `Actor::GenerateActionGraphIntents 82594310` · `Actor::UpdatePhase1/2 82592FD8/82593128` · `PhysicalPlayerHiLOD::Update1..5 82DB4048/82DB5FA8/82DB6120/82DB6CF0/82DB6EC0` ·
`ModuleAI::SpawnAIAtLocation 8284A248`, `StartPath 8284A708`, `RepositionAI 8284A950`, `PinAI 8284ADC8`, `SwitchOffFollowMeRubberBanding 8284AD40`, `FollowTrickPattern 8284B108`.
C++: `living_world_system.hpp` `update_ai 1467`, `ai_trick 1212`, `ai_locomotion 1325`, `ride 1198`, `start_leader 211`, `Policy 107`, `AiSlot 654`; `living_world.hpp` `Pedestrian 290`, `sample_path 431`; `main.cpp` leader block ≈4905-4955, update ≈7239-7257.

## Discrepancies and root causes
`10_PARITY_DISCREPANCY_MATRIX.md` (D-01 … D-26) and `11_ROOT_CAUSE_ANALYSIS.md` (RC-1 … RC-8; refuted: H-INTERP, H-FPS).

## Unresolved (priority order)
U-07 (flag 0x01 / skater-frame semantics — blocks stance handling), U-01/U-02 (graph transition and blend-space data — extractable), U-03 (`X`), U-13 (push/brake response for R3), U-04, U-06, U-08, U-05, U-09..U-15 (`14`).

## Specialist decisions
`17_SPECIALIST_ESCALATION_LOG.md`: Sonnet 5.5 only; no subagents/Opus/Haiku used; Opus final review of the R1+R2 decision recommended and **not yet performed** (E-05); U-07 is the best candidate for a scoped Opus pass (E-04).

## R0 progress (2026-11-09, after the user approved R0)
Done (read-only): stategraph state/transition dump (`tools/dump_stategraph.py`, output ignored), locomotion transition values recovered, clip-family inventory, U-07 mostly resolved — all in `18_R0_EXTRACTION_RESULTS.md`.
**Telemetry (added afterwards at the user's request):** `SKATE3_LW_DIAG="telemetry=<csv>"` in `tools/deck_viewer/living_world_system.hpp` (only file touched; unmodified vs HEAD before, opt-in, observation only), summariser `tools/telemetry_summary.py`; syntax-checked with `cl /Zs`, **not built into an exe and not run** (rebuilding would overwrite the user's latest exe) — first action for the next session: rebuild in a scratch build dir and run a PCU Tour smoke test (`12` §1).
**Not done:** per-tick telemetry/intents/graph state (R1/R2), `ActionGraph_OnBoard.xml` dump (invalid include XML), `BTREE_RIDING` blend-space dump (U-02), clip durations/fps/root-speed (U-11), writers of `(PathController+4)->+52` (U-03), trick/landing/grab/grind transition tables.

## Exact next tasks
1. (R0) Dump stategraph transitions + blend spaces + clip inventory (`--lw-list-clips` with a full launch line, or a `ClipBank` dump) into tables under `research/follow_mission_animation/`; fill U-01/U-02/U-11.
2. (R0) Resolve U-07: read `Node::GetMatrix 82453AD0/C58`, `GetEffectiveBoardOrientationAsMatrix 82453A58`; decide stance rule; confirm with a retail capture of Reda in a flagged stretch of `ftl_univ_02` (segments with flags 0x01).
3. (R0) Find writers of `(PathController+4)->+52` (U-03); map the other `ai_skater/default` fields to consumers.
4. Run the optional Opus review E-05 on `03/11/13`.
5. Implement R1/R2 behind `--npc-graph` (default off) only after steps 1–4 and with the user's go-ahead.

## Files to inspect first
`03_RETAIL_ARCHITECTURE.md`, `10_…matrix.md`, `13_…roadmap.md`; `tools/deck_viewer/living_world_system.hpp` (L1198-1572), `living_world.hpp` (L290-460), `animation/host/include/skate3/anim/skater_animation.hpp`, `tools/deck_viewer/graph_skater.hpp`, `research/LIVING_WORLD.md` R7, `research/FTL_LEADER.md` "Reda animation parity audit".

## Required validation before claiming parity
`12_VALIDATION_TEST_PLAN.md` M1–M10 and T-01…T-12; retail captures per §5 there (none exist yet). Until then claim only "graph-equivalent to the player pipeline".

## Caveats
No build, no gameplay run, no capture, no save touched, no RPCS3 interaction, no commit/push. The working tree's other modifications were left intact. The candidate TU3 identity warning (`PROJECT_MEMORY.md`) applies to every address here. `research/private/follow_mission_animation/` holds proprietary disassembly — never commit or distribute.
