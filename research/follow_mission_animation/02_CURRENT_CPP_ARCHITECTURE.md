# 02 — Current C++ (Community Edition) NPC / follow-leader pipeline, in real order

Source root (verified, see `01_RESOURCE_INVENTORY.md`): `G:\Skate 3 recomp\skate3-cpp-playtest`, branch `main`, HEAD `29d6cc5`,
`tools/deck_viewer/living_world*.hpp` and `challenge_ai_lines.hpp` are **unmodified vs HEAD** (`git diff --stat` empty) and older
(2026-11-03) than the latest build `work/audio-focus-build/tools/deck_viewer/Release/skate3_deck_viewer.exe` (2026-11-07 03:03), so the
build contains this code. Line numbers below refer to this checkout. Labels: VERIFIED = read in source here.

## 1. Which skater system does an NPC use? — VERIFIED

**Neither the player controller nor a specialised graph controller.** There are three separate "skater" implementations in the tree:

| System | Files | Used by |
|---|---|---|
| Player: pad → input module → AG intents → `SkaterAnimation` (stock ActionGraph+MotionGraph, TU3-generated semantics) → hierarchy → physical parts → `DeckLab` physics → foot IK | `tools/deck_viewer/graph_skater.{hpp,cpp}`, `animation/host`, `animation/graph`, `animation/playback`, `include/skate3/deck_lab.hpp`, `foot_ik.hpp` | the human skater only |
| Pedestrian/AI clip sampler: a `ClipBank` over `OnBoard.abin` sampled **by clip name**, root-motion carrier `Pedestrian`, hand-written `Move` state machine | `tools/deck_viewer/living_world.hpp` (`ClipBank` 65, `Pedestrian` 290), `living_world_system.hpp` (`AiSlot` 654, `ai_*`) | ambient AI skaters, called ("Skate With") skaters **and the follow-the-leader leader** |
| Off-board prototype | `offboard_*.hpp`, `animation/host/.../offboard.hpp` | the player |

There is **no `AIPhysicsInput`, no `PathController`, no intent map, no second `SkaterAnimation`, no second physics body** for NPCs
(`grep -rn "AIPhysicsInput\|ai_physics" --include=*.hpp --include=*.cpp` finds nothing outside this audit). `DeckLab` is a single-skater lab
(`include/skate3/deck_lab.hpp:42-50`, one `skater_`).

## 2. Pipeline in real order (mission activation → render)

| # | Stage | File:function | Inputs | Outputs | State owner | Invoked when | Rate |
|---|---|---|---|---|---|---|---|
| 1 | Activation | `main.cpp` ≈4905-4955 mission block (`MissionHost` accept) | active mission id, `--game-data` big dir | `leader_lines = load_challenge_lines(big_dir,id)`, `leader_scorables`, `RubberBand{scale,min,max,wipeout}` from `ai_skater/default` | `main` locals `leader_lines`, `lw_system` | once per accept | event |
| 2 | Lines load | `challenge_ai_lines.hpp::load_challenge_lines` (52) | `miscload.big` `…/AIPATH_Challenge_ch_<id>.rx2` | `ChallengeLines{AiPaths lines, serials, route}` (route = heuristic chain, 2 m / un-fed head) | local | accept | once |
| 3 | Trick names | `challenge_ai_lines.hpp::load_scorables`, `System::set_leader_trick_names` | TU3 table `0x820862A8` via `private/menu/tu3-mapped.bin` | `leader_trick_names_[id→name]` | `System` | accept | once |
| 4 | Spawn | `System::start_leader` (`living_world_system.hpp:211`), `place_leader` (1440) | route, authored spawn matrix (slot 1) | `AiSlot.actor.world`, `join_*` easing state, pinned by `main.cpp` for `CountdownDelay` | `AiSlot` | accept | once |
| 5 | Behaviour/"navigation" | `System::update_ai` (1467) leader branch (1481-1497) | line, `a.seconds`, follower position, `leader_band_` | `a.seconds += dt × (1 + 0.125·s)`; next link via `next_leader_link` (1455) | `AiSlot.seconds`, `leader_link_` | every `System::update` | per render frame, `dt = Δphysics-ticks × timestep` (`main.cpp:7240`) |
| 6 | Movement | `update_ai` 1511-1532 | `sample_path(*line, seconds)` (`living_world.hpp:431`: linear position, nlerp quaternion between the two surrounding nodes) | `a.actor.world = pose_matrix(q,p)` (**overwrites** whatever the clip root motion produced) | `AiSlot.actor.world` | same | same |
| 7 | "Physics" | — (none) | — | — | — | — | — |
| 8 | Locomotion params | `ai_locomotion` (1325): speed `v`, `desired` at +30 frames, heading alignment (cos 40°) | line nodes | boolean `push` | local | same | same |
| 9 | State evaluation | `ai_trick` (1212), `ai_end_trick` (1315), `ai_locomotion` (1325), `ride` (1198) | node events (1 trick, 2 end), flags (0x04 air), `Move` | next `Move` + clip name | `AiSlot.move` | on node crossing / clip end | same |
| 10 | Clip selection | `Pedestrian::play` (`living_world.hpp:303`) with literal clip names | name, start, loop, blend s | `clip*`, `time`, snapshot `from` pose | `Pedestrian` | on state change | same |
| 11 | Blending | `Pedestrian::locals` (328): smoothstep `w = b²(3−2b)` between the snapshot pose and the new clip, `blend_rate = 1/blend_seconds` (`ai_blend` 0.15 s) | | local pose | `Pedestrian.blend` | each `advance` | same |
| 12 | Clip advance | `Pedestrian::advance` (314): `time += dt × rate` (`rate`=1; pop air half fitted to line air time, clamp 0.5..3), root motion integrated into `world` then overwritten by stage 6 | | `time`, `world` | `Pedestrian` | each update | same |
| 13 | Leader extras | `apply_leader_helpers` (685: twist/helper joints, TU3 `82474A80` port), `leader_board` (1304: board = recorded board quaternion × rest), Head→face palette bridge | | skin palette, board palette | `System` | `pose()` | per pose |
| 14 | IK | none for NPCs | | | | | |
| 15 | Render | `System::pose(viewer)` (459): `viewer.set_extra_actor_poses` body + board, opacity/fade | | GPU palettes | viewer extra actor | `main.cpp:7257` only `if (dt>0 \|\| !posed)` | per render frame that advanced a tick |

Update order inside one frame (`main.cpp:7239-7257`): player physics ticks → `lw_system->update(dt,…)` [spawn/cull, pedestrians, vehicles, `update_ai`] → `pose()`.
The leader runs **after** the player's physics for the frame and uses the player's *position* only (rubber band). The follower's
animation is never an input to the leader.

## 3. Call graph (leader)

```
main.cpp mission tick
 ├─ load_challenge_lines / load_scorables / RubberBand(ai_skater/default)
 ├─ lw_system->start_leader ─► place_leader ─► ride(R_IDLE_RIDE_N_0_CYC, random phase)
 └─ every render frame: lw_system->update(dt)
      └─ update_ai
          ├─ rubber band s → a.seconds += dt·(1+0.125 s)          [kinematic time scaling]
          ├─ next_leader_link | join_line (ambient: FindNewPath stand-in, 4 m, 0.5 s ease)
          ├─ node events: ai_trick (event 1) / ai_end_trick (event 2, leader only)
          ├─ ai_locomotion ─► Pedestrian::play(literal clip) / finished() polling
          ├─ Pedestrian::advance (clip time, root motion integrated)
          └─ sample_path → a.actor.world            [overrides root motion; recorded quaternions]
 └─ lw_system->pose: palettes(body, board) → apply_leader_helpers → leader_board → viewer
```

## 4. Data-flow / ownership diagram

```
 .rx2 line (retail) ──► AiPath{nodes: pos, vel, board q, skater q, frames, event, flags, trick class/variant}
        │                         │ time = Σ frames/60
        ▼                         ▼
   AiSlot.seconds ──► node_at / sample_path ──► world pose (position+orientation)  ◄── only source of position
        │ events/flags                                              ▲
        ▼                                                           │ (discarded)
   Move state machine ──► Pedestrian.play(clip name) ──► clip time ─► sample pose ─► skin palette
                              ▲ rate ← air-time fit
```
Ownership: everything lives in `System::AiSlot` (owned by `System::ais_`); there is no physics owner and no animation-graph owner.

## 5. State catalogue (current)

`enum class Move { ride, push_into, push, push_out, pop, air, trick_into, trick_cycle, trick_out, grind, slide, revert }`
(`living_world_system.hpp:653`). See `04_LOCOMOTION_STATES.md` for triggers, resources and the retail mapping. Never set in the code
path today: `Move::slide` (class-9 slides use `trick_into/cycle/out`).

## 6. Key numeric policy in force (`Policy`, `living_world_system.hpp:107-159`)

`push_ratio 0.97`, `push_heading_deg 40`, `push_lookahead 30 frames`, `push_high_speed 6 m/s` (selects `R_PUSHHSP…` over `R_PUSHLSP…`; **HOST**),
`high_air 0.6 s` (HIGH vs LOW pop; HOST), `ai_blend 0.15 s` (HOST), `ai_join_radius 4 m`, `ai_join_remaining 2 s`, `ai_join_blend 0.5 s`
(HOST), spawn ring 60–90 m, unspawn 120 m, ambient AI cap 3, Reda spawn ease 0.5 s (INFERRED). The comment at
`living_world_system.hpp:237-238` cites rubber-band addresses `0x824bfa00 / 0x824bf6f8 / 0x824bfb80`; these are **not** TU3 addresses of the
candidate image (they are the Skate 2 rewrite's); the TU3 functions are `UpdateRubberBanding 0x8246F5B0`, `CalculateRubberBandingForFollow
0x8246F300`, `AdjustDesiredSpeed 0x82470830` (F-R07/F-R08). The comment should be corrected when code is next touched (documentation only).

## 7. Observed runtime behaviour on record (not retail comparison)

`work/ftl-final-route-verify-20261103/run.log`: `MISSION_LEADER tick … rate 1` at start, `rate 0.952597` at 9.0 m, and `rate 0.875` whenever the
`--mission-follow-diag` stand-in follower was ≥ 15 m behind — i.e. **the leader's whole motion (and only its path time, not its clip
rates) runs at 87.5 % during far-follow**. `exact pops` rises 0→6 over the 71 s route. These logs show behaviour, not visual quality.
Screenshot `shot-650.png` shows Reda 42 m ahead on the follow ribbon (HUD "42.5 ft"); no close-up of locomotion exists in the logs.

## 8. Initial discrepancy list (full matrix in `10_PARITY_DISCREPANCY_MATRIX.md`)

1. Kinematic replay instead of intent → graph → physics (D-01, D-02).
2. One fixed riding clip with random phase instead of the speed/turn/crouch-driven `BTREE_RIDING` (D-03).
3. Clip root motion computed then discarded (D-07).
4. Rubber band implemented as time scaling (D-06).
5. Hand-tuned 0.15 s smoothstep crossfade instead of authored transitions (D-08).
6. Switch-stance (up to 56 % of line nodes) not mirrored (D-12).
7. No off-board locomotion for flag-0x08 nodes (D-13), no bail/recovery, no gestures, no obstacle avoidance (D-14..D-16).
8. No ground contact / IK for NPCs (D-17).
