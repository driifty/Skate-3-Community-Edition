# 12 — Validation plan

Principles: reuse existing tooling first; never present a retail *observation* that was not made; where a retail comparison is needed and no capture exists, define the capture instead.
Numbers marked **PROPOSED** are engineering thresholds chosen for this plan, not retail facts; they must be confirmed or replaced with values measured on the player pipeline (the oracle that exists)
or on a retail capture when available.

## 1. Existing tooling to reuse (all verified present)

| Tool | Use |
|---|---|
| `--mission-inspect <id> --menu-open 0 --mission-entry-input 20:up,40:accept --game-data ../data/big` (+ `--profile-dir`, `--career-progress-save` scratch copies) | start a follow mission headless/visible (recipe in `FTL_LEADER.md` TEST SESSION and `FTL_MISSIONS_GUIDE.md` §5; **never the user's real save**) |
| `--mission-follow-diag LAG` | HOST stand-in follower LAG s behind the leader (drives the rubber band) |
| `--mission-shot-at FRAME PATH` | frame capture |
| `MISSION_LEADER …` log lines (`tick`, `rate`, `exact pops`, `pop`, `trick class`) | leader state/trace (`main.cpp:4953`) |
| `SKATE3_LW_DIAG="events=1;…"`, `LIVING_WORLD tick` counters (`living_world_system.hpp` `Diagnostics`) | AI diagnostics (off-ground, joins, pops) |
| `--lw-list-clips` | clip inventory (needs a full launch line) |
| `--script-input`, `GRAPH_SKATER` / `GROUND` / `SLIDE` / `OFFBOARD` logs | **player oracle**: the same graph under scripted input |
| `animation/host/tests` (`graph_parity_replay.cpp`, `anim_skater_animation_smoke`) | graph-level parity for the shared graph |
| `skate3_ppc_listing` + `research/follow_mission_animation/tools/*` | retail constant/flow checks and line statistics |

## 2. Instrumentation

**Implemented (R0, 2026-11-09, observation only, off by default):** `SKATE3_LW_DIAG="telemetry=<path.csv>"` (in `tools/deck_viewer/living_world_system.hpp`, `Diagnostics::telemetry`, `System::write_telemetry`) writes one row per AI skater update:
`time,frame,slot,leader,x,y,z,speed,yaw,link,node,line_t,rate,move,clip,clip_t,clip_rate,blend,airborne,flags,join_t,dt` (speed = horizontal displacement / dt; yaw = atan2 of the world matrix +Z). Summarise with `tools/telemetry_summary.py`. **Verified 2026-11-09:** built in a scratch dir (`work/telemetry-build`, exe `tools/deck_viewer/Release/skate3_deck_viewer.exe`; the user's `work/audio-focus-build` exe untouched) and smoke-run on PCU Tour (`ftl_univ_02`, `--hidden`, 1,800 frames, scratch profile/save, `--script-input work/scoring-scripts/ftl_follow.txt`): exit 0, 486 rows / 16.5 s of leader time in `work/telemetry-run-20261109/leader.csv`. Summary: speed p10/p50/p90/max 3.65/7.60/9.29/14.37 m/s; state seconds push 6.3, ride 3.6, air 2.4, push_out 1.3, trick_into 0.9, push_into 0.9, pop 0.6, trick_out 0.5; 23 clip changes of which 7 were hard cuts (blend = 1 at the change); rate 0.875..1.085. Command: see `work/telemetry-run-20261109/` (same line as `research/FTL_CODEX_PROMPT.md` with `--hidden`, no `--mute`, which this build does not accept). Earlier note: Rows are per render-frame update (dt = whole ticks), not per tick; per-tick rows, foot/IK, intents and graph state arrive with R1/R2.

**Planned (still to add with R1/R2):** per-tick fields below.

`--ai-telemetry <csv>` (opt-in, no behavioural effect) writing one row per **simulation tick** per NPC:
`tick, mission_state, npc_id, pos(xyz), vel(xyz), speed, heading_yaw, body_fwd(xyz), board_fwd(xyz), board_quat, grounded, line_link, line_node, line_time, rate, rubber_s, state_name,
clip_name, clip_time, clip_rate, blend_weight, blend_from, intent_turn, intent_push, intent_brake, foot_L_world(xyz), foot_R_world(xyz), foot_L_contact, foot_R_contact, ik_target_L/R(xyz) (if any),
board_to_ground_gap, player_dist, dt_render, render_frame`. Analysis in a Python script producing the metrics below. For the **retail side**, no per-tick data can be produced without a runtime hook; see §5.

## 3. Metrics and pass/fail

| ID | Metric | Pass criterion | Basis |
|---|---|---|---|
| M1 | Root position vs recorded line at the same line time | median ≤ 0.05 m, p99 ≤ 0.25 m (**PROPOSED**; line interpolation itself deviates up to ~0.09 m p90 from a Hermite curve, `interp_error.py`) | line data |
| M2 | Stance-foot world speed while that foot is in contact (push, coast) | ≤ 1.25 × the player pipeline's value for the same graph state on the same surface (baseline measured with `--script-input`) | player oracle |
| M3 | Max per-tick joint rotation delta at state transitions | ≤ player graph's max for the same transition | player oracle |
| M4 | Transition duration (blend 0→1) | equals the authored stategraph `time` ± 1 tick | stategraph (U-01) |
| M5 | Frame-rate invariance of tick-sampled state | identical per-tick CSV at 30/60/144/uncapped (presentation excluded) | determinism |
| M6 | Graph-state sequence under a replayed intent stream | NPC `SkaterAnimation` state sequence == player's for the identical stream | graph parity |
| M7 | Body–board angle during ground riding | within ± 5° (**PROPOSED**) of the clip-authored angle between hips and `SKATEBOARD_ROOT` | clip data |
| M8 | Push cadence vs speed | stroke period tracks the speed delta, no stroke while `intent_push=0` | intent data |
| M9 | Rubber-band effect | leader speed ratio over a 15-m lag run equals `1 + 0.125·s (+0.3·X)` ± 2 % (**PROPOSED**) of the unscaled recorded speed; clip phase locked to travel | F-R07 |
| M10 | Trick timing | pop-clip apex vs recorded apex frame offset ≤ 2 ticks (**PROPOSED**) | line data |

## 4. Scenarios (each run at 30 fps, 60 fps, 144 fps and uncapped; seeds fixed; scratch profile)

| Sc | Description | Source of stimulus | Key metrics | Retail comparison needed? |
|---|---|---|---|---|
| T-01 | Start / countdown / unpin / first 5 s of `ftl_univ_02` | `--mission-inspect ftl_univ_02` | state_name, clip, blend, pose continuity at unpin | **yes** (U-08): retail start pose |
| T-02 | Coast on straight line section (p50 speed ≈ 8 m/s) | line segment with no events | posture variation (should respond to speed), M3 | yes (retail riding pose) |
| T-03 | Push and accelerate (starts with spawn and after slow segments; `ftl_indu_02` has 4.4 % < 1 m/s) | line | M2, M8, clip root speed vs line speed | partial (player oracle first) |
| T-04 | Push→coast and coast→push transitions | line/synthetic desired-speed steps | M3, M4 | no (stategraph oracle) |
| T-05 | Gentle and sharp turns (heading rate p50 / p90 / p99 of the line) | line | body/board yaw, lean, M7, nlerp angular-speed error | yes for lean amplitude |
| T-06 | Decelerate / stop / direction change; player falls behind (`--mission-follow-diag 15` and `30`) | rubber band | M9, clip phase vs time scaling | no (formula verified) |
| T-07 | Scripted trick, land and resume (24 pop/grab/grind nodes per route) | line events | M10, landing blend, ride phase | yes for landing pose |
| T-08 | Switch/fakie stretches and flag edges (`ftl_indu_01` 47.7 %, `ftl_dwtn_01` 55.6 %) | line | orientation consistency, M7, spikes at 0x01 edges | partial (stance semantics from retail data U-07) |
| T-09 | Off-board segments (`ftl_univ_02` serial 10 has 31 samples with 0x09) | line | state entry/exit, board visibility | yes |
| T-10 | Frame-rate cases: 30/60/144/uncapped, hitch injection | host options | M5, per-frame delta jitter, sub-tick interpolation | no |
| T-11 | Bail/recover, reset on `ResetAILinesOnBail` / session marker, objective change, mission end | host triggers | reset point, pose continuity, no popping | yes for NPC bail (U-06) |
| T-12 | Slopes / uneven terrain (University ramps, stairs on the PCU route) | line | board-ground gap, foot placement, M2 | yes (retail IK behaviour) |

Per scenario also run the **graph-parity check M6**: record player intents with `--script-input`, replay them into a second graph and assert identical state sequences (confirms the second `SkaterAnimation` plumbing).

## 5. Retail comparison — what is needed (no retail observation is asserted here)
1. **Capture** (Xbox 360 or the user's existing emulator capture workflow — *not* RPCS3, which this project must not touch): `ftl_univ_02` from the start for ≥ 40 s, 60 fps, fixed/orbit camera on the leader, no HUD if possible, plus
   a close side view of the leader for: spawn/countdown, first push, a hard turn, the first trick (kickflip at ≈ 3.5 s of segment 2), a landing, a grab, and the off-board section (segment 10). The user's earlier Xenia captures
   (`FTL_MISSIONS_GUIDE` §7) are the starting point: check whether they contain the leader in close view.
2. **Alignment:** use retail leader world positions from the recorded line as the time base (`challenge_line_stats` gives node times), so frames can be aligned by position/time rather than by eye.
3. **Measurements from video:** body/board relative yaw, lean angle, push stroke timing, trick start frame relative to the recorded event node, landing recovery duration, start pose.
4. Until that exists, report parity against the **player pipeline oracle** (M2–M8) and label every claim "graph-equivalent to player", not "matches retail NPC".

## 6. Regression guard
Add an opt-in test (`ctest` target in `tools/deck_viewer`) that loads one challenge line and runs the intent producer + NPC graph for 60 s of line time, asserting: no graph diagnostics, state sequence M6, M1, and determinism M5. This
lives in R1/R2 of the roadmap, not here.
