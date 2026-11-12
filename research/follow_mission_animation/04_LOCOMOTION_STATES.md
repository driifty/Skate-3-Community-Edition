# 04 — Locomotion state reconstruction (retail vs current C++)

Evidence legend: V = VERIFIED, H = HIGH CONFIDENCE, P = PROVISIONAL, U = UNKNOWN. "Retail state" names are Action/Motion stategraph
element names found as strings (`private/stock/data/state/*.stategraph`); *numeric IDs of graph states were not extracted* (U-01) —
the numeric `PhysicalStateId`s below come from `graph_skater.hpp`/`HCDelegate_MotionGraph_OnBoard` symbol names where available.

## 1. How retail chooses a state (answers Q1–Q3)

1. `PathController::Update` computes *intents* (speed → push/brake; turn; trick; move) — `03_RETAIL_ARCHITECTURE.md` F-R02/F-R06.
2. `ActionGraph_OnBoard` converts them (`CreateMGIntentFromAGIntent`, `CreateConstMGIntent`, conditions `Pushing`, `Brake`, `Turn`, `HardTurn`,
   `IsInLocomotion`, …) into Motion-Graph intents.
3. `MotionGraph_OnBoard` selects a state by priority/conditions on those intents plus **physics feedback** (speed, ground contact, time
   to land, stance, crouch) and plays its tree/clip with the state's authored transition (`transType` play/blend/channelblend/sequence,
   `time`, `transitionUnder`). Triggers are therefore **continuous signals** (turn 0..1, push yes/no, brake yes/no) + physics feedback, not
   per-node scripted clip switches.
4. The same graph is what the human player drives; the CE port already implements it for the player (V: `ANIMATION_GRAPH.md` Status).

## 2. State table

Columns: current-C++ state = `Move` value in `living_world_system.hpp`; "retail equivalent" = graph facility that produces the behaviour (state
names are labels from the stategraph strings, V as names; entry/exit conditions inside the data are U-01).

| # | Behaviour | Retail trigger (intent/feedback) | Retail resource family | Current C++ | Discrepancy |
|---|---|---|---|---|---|
| S1 | Stationary / idle on board | no push, speed ≈ 0, `Idle` | `R_STAND_IDLE*`, `RideIdle`, random idles (`RidingIdle/Random` Rand1/Rand2) | none (leader never stops; spawn plays `R_IDLE_RIDE_N_0_CYC`) | start/countdown pose differs (U-08) |
| S2 | Riding / rolling (coast) | no push/brake, speed > 0: `Riding` → `BTREE_RIDING` | one blend tree: speed-, turn-, crouch/lean-weighted riding clips (`MatchTwistAndLean`, `Crouching`, `BodyTilt`) | `ride()`: `R_IDLE_RIDE_N_0_CYC` looped, random start phase, no weights | **D-03** fixed pose; no speed/turn/lean posture |
| S3 | Push start | push intent (`Pushing`/`NewPush`, left/right foot) | `B_PUSH_INTO`, `R_PUSH*_INTO` (87 push names incl. mongo, skitch) | `push_into`: `R_PUSHLSP_LSTR_N_0_INTO` / `R_PUSHHSP_…` (v>6 m/s) | clip chosen by CE rule; foot selection (L/R, mongo) not modelled |
| S4 | Push stroke(s) | repeating push intent while speed < desired | `CYC1`, `CYC2` alternation | `push`: `CYC2` repeated while `push` still true | cadence not tied to speed; stroke count ignores physics |
| S5 | Push end | push intent drops | `…_OUT`, `R_PUSH_L/H_N_OUT_BACK` | `push_out` | similar clip, graph timing differs |
| S6 | Brake / decelerate | brake intent (speed ≥ desired) | `B_BRAKE_INTO/CYC/OUT`, `PowerSlideDecel` | none | **D-05**: leader slowdowns (rubber band 0.875) show no brake or deceleration posture |
| S7 | Turn (gentle) | turn intent 0..1 (|err|/18°) | `Turn`, `Carve`, riding-tree lean | none: yaw follows recorded quaternion | **D-05** |
| S8 | Hard turn / kickturn | `HardTurn`, `KickTurn`, `NewKickTurn`, `FakieHardTurn` | `B_BS/FS_KICKTURN` | none | **D-05** |
| S9 | Pop / ollie | trick intent from line event 1 (`CheckForImpendingTrick` 60 frames ahead; `GenerateTrickIntents` `8246A2E0`) | ollie/flip motion-graph states with INTO/air/land phases | `pop` → `air`: `<TRICK>_<LOW\|HIGH>_G` then `_A` (air half rate-fitted 0.5..3×), name from TU3 scorable table (leader) or RandomSwap (ambient, uniform) | **D-09**: bypasses graph phase blends/landing |
| S10 | Air | air flag (line `flags&4`) / physics state | air trees, landing quality | `air` until flag clears | no landing state, no landing blend into ride other than 0.15 s crossfade |
| S11 | Land / roll away | physics landing, `LandingQuality` | landing states → `BTREE_RIDING` | `ride()` + 0.15 s | **D-10** |
| S12 | Grab (air/ground) | `RightAirGrab/RightGroundGrab` intents (scorable class 4) | `GR_*_INTO/CYC/OUT` trees with twist/CoG branches | `trick_into/cycle/out` leaf triplets, neutral upright (INFERRED) | **D-11** |
| S13 | Grind | scorable class 5 + grind contact | grind trees chosen by physical grind state (`G_*_CYC`) | `grind`: one leaf `G_5050_FS_HI_0_CYC` … | **D-11**; no contact |
| S14 | Powerslide/slide | class 9 | `SL_FS` tree (decel/twist/out) | `R_SLIDE_FS_LSP_INTO/CYC/OUT_000` | **D-11** |
| S15 | Revert | class 11 one-shot | `B_FS_REVERT`, … | `R_TURN_180SLIDE_FS_N_0_N` | **D-11** |
| S16 | Switch / fakie riding | line flag `0x01`; `IsRidingFakie/Switch`, `UpdateRidingFakie`, mirrored trees | mirrored/fakie variants | not mirrored; only board rest uses flag | **D-12** |
| S17 | Off-board (dismount, run, hop, re-mount) | line flag `0x08`; `ResolveOffBoardStatus`, `OffBoardMotion::Generate*Intents`, `CheckForImpendingOffBoard` (<60 frames) | `OffBoard.abin` (3.98 MB), off-board graphs | skater quaternion only; riding clip continues | **D-13** |
| S18 | Bail / wipeout / recover | `HandleWipeouts` `8246EF78`, `UpdateWipingOut` `8246EA90`, respawn `FindRespawnNode` `8246ED68`, `TeleportToNode` | wipeout graph states | none (leader); ambient: none | **D-14** (retail leader behaviour U-06) |
| S19 | Gestures | `TriggerGesture` | gesture clips | none (no script calls them: F-R11) | low priority |
| S20 | Pinned / countdown | `AI.PinAI`/`UnpinAI` | idle or hold | pinned = no motion; clip at spawn pose | U-08 |

Mission-specific differences: none found in retail for animation (F-R11). Difference between follow-the-leader and ambient AI is only data +
controller flags (challenge AI client type 1, rubber banding on, pinned during countdown).

## 3. Transition graph

Retail (derived from intent/state names; edge conditions not extracted — U-01):

```
 Idle ──push──► PushInto ──► Push(CYC1/CYC2 alternating) ──no push──► PushOut ──► Riding(BTREE_RIDING)
   ▲                                                                       │  ▲
   │ brake→stop                          turn intent ──► Turn/Carve/HardTurn/KickTurn (blend within/over Riding)
 Brake(Into/Cyc/Out) ◄── brake intent ───────────────────────────────────────┘  │
 Riding ──trick intent──► Trick (pop→air→grab/flip phases)──► Landing ──► Riding │
 Riding ──grind/slide/revert intents──► Grind / Slide / Revert ──► Riding        │
 Riding ──off-board status──► OffBoard (dismount/run/hop) ──► remount ──► Riding │
 any ──wipeout──► Wipeout ──► respawn/recover ──► Idle/Riding ───────────────────┘
```
Current C++:
```
 ride ──push(v<0.97·desired(+30f) && heading<40°)──► push_into ─finished─► push ─(stroke ends: push? repeat : push_out)─► push_out ─finished─► ride
 ride/push* ──event1(class1/2)──► pop ─finished─► air ──flags&4 clears or clip finished──► ride
 ride ──event1(class4)──► trick_into ─► trick_cycle ──event2──► trick_out ─► (air? air : ride)
 ride ──event1(class5)──► grind ──event2──► ride          ride ──event1(class9)──► trick_into(slide)… ──event2──► out
 ride ──event1(class11,id4)──► revert ─finished─► ride
```
Edges missing in C++: brake, turn states, switch mirroring, off-board, bail/recover, landing, idle.

## 4. Questions this table answers / leaves open
* Q2 (which states): the retail set above is **VERIFIED as a vocabulary** (strings) but the per-state conditions/IDs are U-01.
* Q3 (triggers): VERIFIED at the intent level (speed → push/brake; heading error → turn; line events → trick; line flag → off-board).
* Resolve U-01 with the offline stategraph dumper already in `animation/host/tools/export_collections_listing.py` / the C++ graph decoder
  (`animation/graph`): dump states, `transType`, `time`, conditions into a table (no new RE needed).
