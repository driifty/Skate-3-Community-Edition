# 33 Offline line replay and the 2026-11-10 parity pass

Status labels: RECOVERED (read from the retail binary / data), INFERRED (follows from recovered facts), PROVISIONAL (chosen without proof).
Built from the user's own `../data` (miscload.big, db.big) and the TU3 image `private/menu/tu3-mapped.bin`. The game was not started.

## 1. Tool: `skate3_npc_line_replay` (tools/deck_viewer/npc_line_replay.cpp)

Console only. It plays each FTL challenge's recorded route (`challenge_ai_lines.hpp` route chain) at 60 Hz through the leader's
`npc_graph::GraphDriver` using the same controller rules as `living_world_system.hpp` `graph_locomotion` (push / brake via
`npc_intents::push_intent` / `brake_intent`, pop gestures with antic, grabs, grinds, powerslides, reverts, off-board, crouch flag 0x02),
then places the skeleton as the viewer does. It reports, for ground nodes moving faster than 2 m/s:

| metric | meaning |
|---|---|
| flag-agree | the node's flag bit 0 (recorded `board_flipped`, doc 22 sec. 1) equals this actor's `board_flipped` |
| facing | the effective root (skeleton forward, negated while mirrored) points along the travel direction |
| yaw-jumps | the placed skeleton turns more than 120 degrees between two ticks (the "instant 180" the user reported) |
| switches | `B_SWITCH` entries |
| pops / grinds / reverts | recorded events whose trick reached its tree |

```
skate3_npc_line_replay . ../data private/menu/tu3-mapped.bin regular|goofy ftl_univ_01 ftl_univ_02 ftl_univ_03 ftl_indu_01 ftl_indu_02 ftl_dwtn_01
```
Environment: `REPLAY_VERBOSE` (tree changes), `REPLAY_SEAMS` (one line per link seam), `REPLAY_TRACE_SEAM` (per-tick trace around seams),
`REPLAY_NO_SEAM_FIX` (old behaviour, for comparison).

## 2. Finding: link seams turned the deck 180 degrees in one node (fixed)

RECOVERED (line data): the route's links are separate recordings. At 11 of the seams of the six FTL routes the recorded deck quaternion
points the opposite way on the first node of the next link (deck dot product -0.86 .. -1.00), and the node's flag bit 0 changes with it,
so the **effective** deck (82453A58: deck with X / Z negated on flag bit 0) is continuous while the raw deck snaps. Example
`ftl_dwtn_01` seam into path 20: raw (0.07, -1.00) flag 1 -> raw (-0.27, 0.96) flag 0.

INFERRED: retail's leader is a physical skater steering toward `Node::GetMatrix` (the effective frame, doc 27), so its own deck cannot snap;
CE placed the body on the raw recorded deck, turned by the graph's bit 31, so each such seam produced a one-tick 180-degree body turn and
(through the geometric fakie test) an immediate `B_SWITCH`.

Fix (living_world_system.hpp `next_leader_link`, `AiSlot::deck_turn`): at each seam the new link is read turned 180 degrees (deck
quaternion turned about local Y and flag bit 0 inverted) when its first recorded deck opposes the deck the leader is riding. The flag
used for stance bookkeeping (`switch_stance`, clip bridge, `regular_stance`) is the inverted one, so the effective deck is unchanged.

Result (regular; goofy gives the same numbers, the stance model is symmetric):

| challenge | yaw-jumps before -> after | B_SWITCH before -> after | flag-agree after | facing after |
|---|---|---|---|---|
| ftl_univ_01 | 1 -> 0 | 3 -> 2 | 95.8 % | 99.1 % |
| ftl_univ_02 | 0 -> 0 | 1 -> 1 | 98.9 % | 99.3 % |
| ftl_univ_03 | 3 -> 0 | 5 -> 2 | 98.7 % | 99.6 % |
| ftl_indu_01 | 1 -> 0 | 9 -> 8 | 93.9 % | 96.8 % |
| ftl_indu_02 | 0 -> 0 | 0 -> 0 | 100 % | 100 % |
| ftl_dwtn_01 | 6 -> 0 | 11 -> 5 | 96.8 % | 99.2 % |

Pops reach their trick tree 106/108 (two short hops land before 14 ticks), grinds/slides 50/51, the one revert 1/1. Push share 18-25 % of
ticks, brake 0-0.2 % (retail brakes only when speed x 0.3 exceeds the desired speed, doc 26).

The remaining flag disagreement (1-6 %) sits after recorded stance changes: the graph needs `IsRidingFakie && InParentStateForTime > 0.6`
before `B_SWITCH`, so this actor's `board_flipped` follows the recording about 0.6 s late (PROVISIONAL that retail lags the same way; a physical
retail leader runs the same graph rule).

## 3. Corrections to earlier docs (append-only; the earlier text stays)

| where | earlier claim | correction |
|---|---|---|
| doc 22 sec. 10, doc 27 | retail never pushes while fakie | wrong: `GetPushDirection 82468FC0` negates the effective deck Z while `IsRidingFakie`, so the push gate (dot(vel, pushDir) >= 0) passes riding fakie; CE now uses the same push direction |
| doc 25 | Trick + HoldPattern held through the air | wrong: `SetPerFrameAerialTrickIntents` writes only `HoldPattern` and only while +935 (swapped trick) is set; `Trick` there was a lookup, not a write. CE no longer sets HoldPattern |
| doc 28 | SkaterFacePres holds 102 expression poses | wrong: it holds the 49-bone hierarchy plus one pose per CHARACTER (GIOVANNI_REDA, SHINGO, ...); the ~100 ids are FACE stream pose ids |
| doc 32 | "right foot in front in both bases" | model space only; in the world a regular actor has the left foot forward after the root turn. Full 30 x 2 x 2 matrix: Rfront except 1-3 of 37 samples on the 360 inward-heelflip variants; board_backward toggles confirmed for VarialHeelflip / InwardHeelflip |
| doc 32 | "line frames 510 / 792 / 1038 / 2085 / 1263" | these are telemetry frames of the PCU Tour run, not line node indices |
| log L-42 | revert names swapped for the goofy base; goofy slide side mapping | wrong; replaced by: reverts by name (SlideFs180 id 4 / SlideBs180 id 5, `StartRevertTrick`), slide start side = sign of steering error with Left = FS when mirrored. A REGULAR SlideFs180 enters B_BS_REVERT (goofy-authored name): retail-correct |
| doc 31 | 10 % brake band | a guess; retail brakes only when speed x scale (0.3, 0.12 within 60 frames of off-board, x 0.4 on gradient > 0.22) > desired and |err| < 40 deg, strength min(1, (scaled - desired) / 0.1), never on the first node |
| doc 31 detail | +304 is a target point | +304 is a direction; the error is measured from `GetPushDirection` and averaged with the path-tangent angle when on the path |
| log L-29 | reasoning for the forced stance | superseded by doc 22 (bit31 / mirrored model) and L-43 |
| HANDOFF L-43 | regular stance hard-coded | now read from `private/menu/freeplay-roster.txt` (column 4) |

## 4. What this pass implemented (all unverified in the game)

* Retail push / brake rules (`npc_intents.hpp` `push_intent`, `brake_intent`, `SpeedInputs`; ai_skater push / brake gates and brake range read from db.big).
* Push direction = effective deck, negated while riding fakie; steering error measured from it to the look-ahead target.
* NewPush held while pushing (retail writes it every call); push foot = RightPush iff mirrored.
* Anticipation only before pop events, nollie by name; crouch from flag 0x02; no HoldPattern; DontMirrorTrick + GestureSpeed 1 + TrickHeight 1 on the trick pulse.
* Reverts by name with a Trick pulse; powerslide start side from the mirrored state.
* Natural stance from the roster; skeleton root = recorded deck turned 180 degrees while bit 31 is set; air continuity.
* Link-seam deck continuity (sec. 2).

## 5. Still not parity (needs a physical leader or more recovery)

Position-based following and obstacle avoidance (doc 27), physics contact / IK and bails, FACE expression streams (neutral per-character
pose only), AI audio event records (doc 29), per-mission leader models, BF_ grinds, foot_frame / slide reckoning inputs (S-08 / S-09), slope
feedback inputs, TurnInAir / board adjust, the route chain heuristic (branch tables not parsed).

## 6. Second replay pass (2026-11-10, same day): fakie stretches, mongo pushes, reverts, slide side

New replay options: `REPLAY_STRETCHES` (runs of flag disagreement / wrong facing), `REPLAY_TRACE=link,from,to` (per-tick trace),
`REPLAY_MONGO` (every mongo push entry), `REPLAY_SLIDES` (slide start side, name rule vs error rule, with the error 6..30 ticks later),
`REPLAY_REVERT_HOLD` (old 0.5 s revert hold). Smoke: `SMOKE_REVERT_HOLD=N`.

**Facing metric corrected.** Riding fakie the rider faces against the travel, so the metric is now `(effective root . travel > 0) != riding_fakie`.
With it every route is 99.5-100 % (the 96.8 % before was the fakie stretches themselves). Fakie share of ground ticks 0-3.1 %.

**Remaining flag disagreement = switch timing.** Every remaining disagreement stretch starts at a `B_SWITCH` entry and ends at the next push:
the graph switches once `IsRidingFakie && InParentStateForTime > 0.6` (about 0.3-0.5 s after the revert tree), the recording's flag bit 0
changes 0.6-1.1 s later, at the push. The recordings are of a human player, so they are not evidence of the AI's timing; the retail AI
runs the same graph on the same intents. Left as is (INFERRED, not proven).

**Mongo pushes (13 over six routes, 0 on indu_02).** Every one is `B_MONGO_PUSH_INTO/FromFakie` entered from `B_SWITCH`: the graph's own
"push out of a switch" leaf. The steady-state foot rule is unchanged and harness-confirmed (`RightPush` iff mirrored gives `B_PUSH_INTO` in both
bases, switched or not). Not the old alternating-foot bug. Retail would pick the same leaf for a push intent at that moment (same graph
data); whether retail's AI pushes at that moment is not proven.

**Revert is a one-shot (implemented).** Doc 26 sec. 4: state 11 writes nothing per frame and `StartRevertTrick 8246A1E8` writes `Trick` +
`SlideFs180/Bs180` once. CE held SlideFs180 for 0.5 s and blocked push / brake during it. `SMOKE_REVERT_HOLD=0/1/5/29`: the same
`B_BS_REVERT` plays in all cases (31 ticks), so the leader now sends both intents for one tick and holds nothing
(`living_world_system.hpp`, revert start). PCU Tour replay: push share 20.3 -> 20.5 %, otherwise unchanged.

**Slide start side (not changed).** Retail picks `LeftSlideStart` when the steering error +824 >= 0 at the start tick. In a replayed line the
error at the start tick is 3-13 degrees of noise (the recorded deck has not swung yet); 6-30 ticks later the recorded deck's swing gives a
clear sign, and the name rule (Left = FS while mirrored) agrees with that swing in 5 of 6 slides (indu_01 link 6 disagrees). Since the
deck swing comes from the recording, the name rule keeps body and deck consistent; the error rule would only be right for a physical leader.

## 7. Playtest 7 (2026-11-10): "so much better ... but Reda jitters a bit when moving" -> steering error from the travel heading

User report after L-55/L-56: everything else right, a small jitter while riding. Replay jitter metrics (ground riding, `REPLAY_JITTER_ONLY=1`):

| route | turn sign flips / min, deck-based error (L-54) | same, travel heading | push toggles / min (short runs < 6 ticks) |
|---|---|---|---|
| ftl_univ_02 (PCU Tour) | 34.9 | 3.2 | 26.4 (1) |
| ftl_univ_03 | 38.1 | 7.3 | 37.3 |
| ftl_dwtn_01 | 48.5 | 10.3 | 54.8 (12) |

Cause (INFERRED, measured): L-54 measured the steering error from the push direction of the RECORDED deck, as retail 8246AA00 does from its
own deck. Retail's deck answers the turn intent (closed loop), so the error settles; a replayed deck wobbles node to node independent of the
intent, so the error and the Turn / BodySpin / KickTurn intents built from it flipped sign 35-48 times a minute. Fix: the error is measured from
the travel heading (what the retail deck settles to); the push direction still gates pushing (`moving_with_push_dir`). This is a HOST
deviation, labelled in `living_world_system.hpp`. `REPLAY_ERR_DECK=1` replays the deck-based error.

Not changed: push on/off toggles. They come from the retail rule itself (push while speed < desired) applied to the recorded speed; on PCU
Tour only one run is shorter than 6 ticks. Other routes have 9-12 short runs (candidates if a later playtest shows push stutter there).
Body yaw acceleration (placement on the recorded deck) is unchanged by this and small (rms 0.24 deg/tick^2 on PCU Tour).

## 8. Lessons for the other follow missions (reusable)

1. Run `skate3_npc_line_replay` on a new FTL id first: it needs no game run and reports seams, stance agreement, facing, switches, pops,
   grinds, reverts, slides, mongo pushes and jitter in seconds. Trace any stretch with `REPLAY_TRACE=link,from,to`.
2. Retail rules that close a loop through physics (steering error from the own deck, slide start side from the error sign) do not transfer to
   a replayed leader: use the recording's outcome (travel heading, recorded deck swing / name) and label it HOST.
3. Retail rules that are pure intent bookkeeping transfer as is: push / brake gates, push foot = RightPush iff mirrored, NewPush held,
   crouch from flag 0x02, antic only before pops, revert = one-tick Trick + SlideFs180/Bs180, DontMirrorTrick on gestures.
4. Route seams can turn the recorded deck 180 degrees; keep the deck continuous (`deck_turn`).
5. The recordings are of a human player: their stance timing (switch at a push) is not evidence of AI timing.

## 9. Leader per FTL mission, and the two "pops not played" (2026-11-10)

**Leader characters (RECOVERED, `private/mission-data/character-spawns.json`, challenge global spawn records):**

| challenge | index 0 (on_start_type 0, at the challenge locator) | index 1 (on_start_type 1) | converted model in the user's tree |
|---|---|---|---|
| ftl_univ_02 PCU Tour | giovanni_reda (navigation / animation `marquee`, scoring `male_skater`) | - | `private/npcs/leaders/giovanni_reda.s3skater` |
| ftl_univ_03 | giovanni_reda | - | same |
| ftl_univ_01 | rob_dyrdek | josh_kalis at `ftl_univ_01_kalis_locator_01` | both in `private/npcs/pros/` |
| ftl_indu_01 | mike_carroll | lucas_puig | both in `private/npcs/pros/` |
| ftl_indu_02 | lizard_king | terry_kennedy | lizard_king NOT converted; terry_kennedy in pros |
| ftl_dwtn_01 | chris_haslam | - | `private/npcs/pros/chris_haslam.s3skater` |

The port always loads Reda (`main.cpp` `mission_leader_model`, PROVISIONAL note "only Reda has a converted model"), which is right for
PCU Tour and ftl_univ_03 only. For the others: choose the index-0 entity's model per accepted challenge (the natural-stance lookup already
keys on the model stem: roster column 4 gives regular for lucas_puig / terry_kennedy / reda, goofy for the rest). The role of the index-1
character (on_start_type 1, its own locator) is not traced; candidates: a second rider or a spectator at the end (FTL_LEADER.md line 143).
Not changed now (a parallel session is editing `main.cpp`).

**"Pops not played" were a metric artifact.** The two misses (`ftl_univ_01` VarialHeelflip at link 3 node 74, `ftl_dwtn_01` Ollie at node 42)
pop out of a grind / slide (`GRIND_OUT_TAIL` -> `B_VARIALHEELFLIP_A`): the graph goes straight to the air tree with no `_G` ground takeoff.
The replay now accepts `_A` too: all 108 pops on the six routes reach their trick tree.

## 10. Per-mission leader model (implemented 2026-11-10, unverified in the game)

`python -B tools/mission_data/export_mission_leaders.py` -> `private/missions/mission-leaders.tsv` (challenge, index, entity, on_start_type,
location) for the six follow_the_leaders challenges. `main.cpp` (before `lw_system` is built): with `--mission-inspect <ftl id>` and no
`--mission-leader-model`, the index-0 entity's model is taken from `private/npcs/leaders/` or `private/npcs/pros/`; log
`MISSION_LEADER <id>: retail leader <entity> (<path>)`, or "has no converted model" (lizard_king) and the default stays. The natural
stance follows automatically (roster lookup by the model stem). PCU Tour resolves to the same `giovanni_reda.s3skater` as before.

Limits (HOST): the leader model is loaded once at start-up (`lw_system` + `extra_actor_models`), so a follow challenge accepted later in
the same session keeps the start-up rider. The `pros/` conversions were made for Call Skater (`tools/cas`); whether they carry the finger
joints the leader's hand streams need is not checked (the leader skips hands when `has_hands` is false). Index-1 records: josh_kalis
(on_start_type 1, `ftl_univ_01_kalis_locator_01`), lucas_puig / terry_kennedy (on_start_type 2, at `film_indu_02_challengelocator_03 / _02`):
not spawned; role untraced.

## 11. The challenge characters at the sign-up spot (audit 2026-11-10, not implemented)

**What the spawn records are (RECOVERED + INFERRED).** Field `555C505A36C3353A` = `Sk8::Challenge::tGlobalSpawnCharacterInfo` (40-byte
records: LivingWorldEntity, Location, OnStartType, AlternateLocation; research/FREEPLAY_RETAIL_PARITY.md 2026-10-30), consumed by
`cChallengeCharacterManager` (825543E0, 82553DD0). `OnStartType`: 0 Remove, 1 Keep, 2 AlternateLocation (TIL enum; live branches not all
checked). So each record is a living-world character standing at the challenge's locator before it is accepted; at the challenge start it is
removed (0), stays (1) or moves (2). For FTL: the host / leader (index 0) stands at `<id>_challengelocator_01` and is removed at the start
(the AI leader is spawned by the challenge instead); `josh_kalis` stays at his own locator during `ftl_univ_01`; `lucas_puig` and
`terry_kennedy` (OnStart 2, at `film_indu_02` locators) move to an alternate location (the record's `alternate_location` is empty: untraced).

**How they look (RECOVERED, skatercollections).** The entity's `AnimationInfo` (`livingworld_entity_animation`): Reda = `marquee`
(motion graph `state/livingworldentities/marquee/motiongraph_marquee.xml`, idles `IP_HRL_STND_F/R/B_0_N`: standing without a board, he is
the filmer); every other FTL pro = `marquee_board` (same motion graph, idles `IP_HRL_STNDWBOARD_F/R/B_0_N`: standing holding the board).
Navigation `marquee`, post-adjust `ip_with_skateboard`; audio character id 104 for Reda.

**Port.** Nothing spawns these characters (no consumer of character-spawns.json in the viewer), so before accepting PCU Tour there is no Reda
at the sign-up spot, for every challenge with spawn records (90 records). The PCU Tour launcher accepts at once, so it is not visible there.
Separate task (proposed): spawn each available challenge's records as standing marquee entities at their locators, apply OnStartType at accept.
