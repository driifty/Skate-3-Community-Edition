# 00 — Follow Mission Animation Audit — master index (retail follow-mission NPC animation & locomotion, 2026-11-09)

**Scope:** retail Skate 3 (Xbox 360, candidate TU3 image + user's partially symbolised database + retail data) vs the current Skate 3 Community Edition C++ port. **Audit and planning only; no production code changed, no build/run/capture, no commit or push, no RPCS3.**
Source root: `G:\Skate 3 recomp\skate3-cpp-playtest` (`main`, HEAD `29d6cc5`); the latest build folder is output, not source (`01`). Required reading order for any follow-up session: `CLAUDE.md` → `AGENTS.md` → `PROJECT_MEMORY.md` → `HANDOFF.md` ("MUST READ": everything must build from the user's own ISO/XEX + TU3) → `research/FTL_MISSIONS_GUIDE.md` → this index.
Confidence scale: VERIFIED · HIGH CONFIDENCE · PROVISIONAL · UNKNOWN (the repo's RECOVERED/INFERRED/PROVISIONAL labels are kept where earlier documents use them).

## 1. Executive summary

* **Audit coverage: substantial, with explicit gaps.** Retail controller/animation/physics architecture, rubber banding, mission API and data statistics are VERIFIED from the image and data; the CE pipeline is fully traced; the numeric retail transition/blend tables and some controller internals are
  **not extracted yet** (partial: U-01, U-02, U-03, U-07, U-11, U-13). No phase is blocked.
* **Most important discovery.** Retail follow-the-leader NPCs are ordinary skater actors driven by an AI `PathController` that emits the *same intents a pad would*; those intents feed the shared ActionGraph/MotionGraph and the shared `PhysicalPlayerHiLOD` physics (`03`). The recorded line is only a target.
  The port's leader is instead a **kinematic replay** with a hand-written clip state machine — the dominant cause of the clunky look (`11` RC-1/RC-2).
* **Confirmed current problems** (`10`): fixed riding pose with random phase (no speed/turn/lean response), no push/brake/turn/landing graph states, a fixed 0.15 s crossfade (plus 0 s cuts), root motion computed then discarded, rubber band applied to path *time* instead of desired speed,
  switch/fakie (7–56 % of nodes) not mirrored, body/board orientation from two recordings whose relation varies by file (0°–180°), name-bridged tricks, no off-board/bail/IK/contact.
* **Verified formulas/values:** rubber band `s` and window (5 m / 15 m, wipeout −1) match the port; retail speed rule `desired·(1 + 0.3·X + 0.125·s)` (X unknown); turn clamp 18°; push if measured < adjusted desired else brake.
* **Refuted hypotheses:** piecewise-linear position interpolation (p90 error ≈ 0.08 m) and frame-rate-dependent position are not significant causes.
* **Root-cause priorities** (`11`): RC-1 kinematic vs intent/graph/physics; RC-2 no locomotion graph; RC-3 orientation sources/stance; RC-4 rubber-band mechanism; RC-5 root motion; RC-6 trick bridges; RC-7 no IK/contact; RC-8 off-board/bail/start/cadence.
* **Implementation readiness (Q20).** Ready for **R0** (extraction/diagnostics) now and ready at design level for **R1 + R2** (line→intent/observation producer + a second graph-driven `SkaterAnimation` for the NPC, position still line-driven, behind a flag), which removes the largest set of discrepancies
  without touching physics, pathfinding or timing. R3–R5 follow after measurements; R6 (physical NPC body) is not recommended unless validation demands it (`13`).
* **Model usage:** Sonnet 5.5 coordinator only; no subagents, Opus or Haiku were used; an Opus final review of the R1+R2 decision is recommended and not yet done (`17`). No token statistics are reported.
* **Next recommended action:** R0, then R1/R2. First implementation phase: **R1** (intent/observation producer). Evidence it needs: U-07 (flag/stance semantics), U-01/U-02 (graph transition and blend-space tables), default X = 0 flagged PROVISIONAL (U-03), and the `ai_skater/default` fields read from `db.big` (build rule).

## 2. Documents

| # | File | Contents |
|---|---|---|
| 00 | `00_MASTER_INDEX.md` | this index, summary, question map |
| 01 | `01_RESOURCE_INVENTORY.md` | source-root verification, components, retail resources, tooling, missing items |
| 02 | `02_CURRENT_CPP_ARCHITECTURE.md` | C++ pipeline in real order, call graph, ownership, state catalogue, initial discrepancies |
| 03 | `03_RETAIL_ARCHITECTURE.md` | verified retail controller/animation/physics architecture, rubber band, mission API, line data |
| 04 | `04_LOCOMOTION_STATES.md` | state table, transition graphs (retail vs C++) |
| 05 | `05_ANIMATION_TRANSITIONS.md` | blending/timing; what is known vs extractable |
| 06 | `06_PHYSICS_ANIMATION_SYNC.md` | who drives whom, update order, desired vs actual, sliding/jerk causes |
| 07 | `07_SKELETON_IK_BOARD_CONTACT.md` | rig, binding, IK, board/body orientation |
| 08 | `08_ANIMATION_ASSET_MAPPING.md` | retail resource → state → CE resource → behaviour |
| 09 | `09_MISSION_INTEGRATION.md` | mission script ↔ NPC animation ownership (cross-reference) |
| 10 | `10_PARITY_DISCREPANCY_MATRIX.md` | D-01 … D-26 |
| 11 | `11_ROOT_CAUSE_ANALYSIS.md` | ranked root causes, competing explanations, discriminating tests |
| 12 | `12_VALIDATION_TEST_PLAN.md` | metrics, scenarios, tooling, retail capture requirements |
| 13 | `13_IMPLEMENTATION_ROADMAP.md` | phases R0–R7 |
| 14 | `14_UNRESOLVED_QUESTIONS.md` | U-01 … U-15 |
| 15 | `15_EVIDENCE_INDEX.md` | F-R/F-C evidence, reproduction commands |
| 16 | `16_AGENT_HANDOFF.md` | resume point |
| 17 | `17_SPECIALIST_ESCALATION_LOG.md` | model/specialist usage and escalation decisions |
| 18 | `18_R0_EXTRACTION_RESULTS.md` | R0 results: retail on-board target orientation (U-07 mostly resolved), authored locomotion transition values (U-01 partial), push/riding/switch clip families |
| 19 | `19_FOLLOW_SKATER_MISSING_FEATURES.md` | prioritised checklist of everything missing for follow skaters (animation, behaviour/lifecycle, audio, data) with status and work order |
| 20 | `20_LIVING_WORLD_SKATERS_AUDIT.md` | living-world (ambient/Skate-With) skater system: retail map, new verified numbers, lifecycle (post-challenge conversion to ambient), CE status |
| — | `tools/` | `retail_lookup.py`, `dump_retail_ai_listings.ps1`, `challenge_line_stats.py`, `interp_error.py`, `orientation_vs_travel.py`, `aipath_line_stats.py` |

## 3. The 20 questions → where answered

| Q | Short answer | Doc |
|---|---|---|
| 1 How retail selects follow NPC animations | AI controller → intents → ActionGraph → MotionGraph (same as player) | 03 §F-R01–R03 |
| 2 States used | riding tree, push INTO/CYC/OUT, brake, turn/kickturn, tricks, grabs, grinds, slides, reverts, off-board, wipeout (vocabulary VERIFIED; IDs U-01) | 04 |
| 3 Transition triggers | speed vs desired → push/brake; heading error → turn; line events → trick; line flags → off-board/air; physics feedback | 03, 04 |
| 4 Blending | authored per-state transitions + trees on local SQTs (numbers: stategraph, U-01) | 05 |
| 5 Playback speed | graph/tree-driven; no separate speed rule recovered (U-02/U-13) | 05, 06 |
| 6 Animation/physics sync | physics owns position/velocity; graph gets feedback and feeds a physics packet; CE has neither | 06 |
| 7 NPC vs player systems | identical downstream of intents; only the intent source differs | 03 F-R01 |
| 8 Board/body orientation | physics yaw + graph twist/stance; CE uses two inconsistent recordings | 07, 03 F-R15 |
| 9 IK | same physical-skeleton foot IK as the player (HIGH; LOD UNKNOWN) | 07 |
| 10 Assets | OnBoard/OffBoard abin, stategraphs, db.big attributes, line rx2, scorable table, model | 08 |
| 11 Missions → NPC animation events | indirect only (spawn/pin/start/reposition/reset); no direct animation overrides found | 09 |
| 12 What is broken in CE and why | kinematic replay + stand-in clip machine | 02, 10, 11 |
| 13 Shared with other NPC systems | most of D-01…D-13, D-17, D-19, D-24…D-26 | 10 §2 |
| 14 Mission-specific | rubber band, leader bridges, route, start/pin, model | 10 §2 |
| 15 Root causes | RC-1…RC-8 | 11 |
| 16 Correct first | R0 then R1+R2 | 11 §3, 13 |
| 17 How to test | M1–M10, T-01…T-12 | 12 |
| 18 Unknown | U-01…U-15 | 14 |
| 19 Evidence to resolve | per-row | 14 |
| 20 Ready for implementation? | R0 yes; R1/R2 design-ready; R3–R5 after measurement; R6 no | 13 §4 |

## 4. ID glossary
F-Rnn retail finding · F-Cnn current-C++ finding · D-nn discrepancy · RC-n root cause · H-… hypothesis · U-nn unresolved · T-nn test scenario · M-n metric · R0–R7 roadmap phases · E-nn escalation decision.

* 22 — Stance / fakie / board-flip audit and the NPC driver input inventory (2026-11-09): `22_STANCE_FAKIE_BOARD_FLIP_AUDIT.md`.
* 23 — PathController frame order, gradient and speed intents (2026-11-09): `23_PATHCONTROLLER_FRAME_ORDER_AND_SPEED_INTENTS.md`.
* 24 — AI trick intent pipeline audit (2026-11-09): `24_AI_TRICK_INTENT_PIPELINE_AUDIT.md`.
* 25 - AI to graph intent contract (2026-11-09): `25_AI_TO_GRAPH_INTENT_CONTRACT.md`.
* 26 - AI per-frame trick intents (2026-11-09): `26_AI_PER_FRAME_TRICK_INTENTS_AUDIT.md`.
* 27 - Path following and obstacle avoidance audit (2026-11-09): `27_PATH_FOLLOWING_AND_OBSTACLE_AVOIDANCE_AUDIT.md`.
* 28 - FACE stream audit (2026-11-09): `28_FACE_STREAM_AUDIT.md`.
* 29 - AI event records and audio hook (2026-11-09): `29_AI_EVENT_RECORDS_AND_AUDIO_AUDIT.md`.
* 30 - PathController field map (2026-11-09): `30_PATHCONTROLLER_FIELD_MAP.md`.
* 31 - steering error / path deviation (2026-11-09): `31_STEERING_ERROR_AND_PATH_DEVIATION.md`.
* 32 - Flip tricks: skater and body reactions, goofy vs regular (2026-11-10): `32_FLIP_TRICK_STANCE_AUDIT.md`.
* 33 - Offline line replay, link-seam deck fix, corrections table, parity pass summary (2026-11-10): `33_LINE_REPLAY_AND_PARITY_PASS.md`.
