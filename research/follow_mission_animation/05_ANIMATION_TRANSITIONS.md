# 05 — Blending, timing and transitions

Rule for this document: **no retail duration or curve is stated unless it was read from retail data/code.** Retail transition timing is
authored in the stock stategraph (`transType`, `time`, `transitionUnder`, matching, parameters — `ANIMATION_GRAPH.md` §"How the game
chooses and blends") and executed by the playback layer ported in `animation/playback` (`TransitionBlend::Eval 82B961F8`,
`TransitionBlend::GetBlend 82B963D8`, `Sequence::AddTime 82B95C18`, `PhaseBlend::Eval 82D24D80`, `AddSQT::Eval 82533660`,
`AnimCommandSystem::Blend/ChannelBlend/AddSQT 828CAE48/828CC210/828CCC08` — names/addresses from `ANIMATION_GRAPH.md`, HIGH CONFIDENCE).

## 1. What the current C++ does (VERIFIED, source)

| Aspect | Current C++ | Source |
|---|---|---|
| Clip change blend | snapshot of the *current local pose* (`locals()` at the moment of `play`) crossfaded to the new clip with `w = b²(3−2b)`, `b` ramps at `1/blend_seconds` | `living_world.hpp:303-335` |
| Blend duration | `ai_blend = 0.15 s` for every clip change that passes a duration; **0 s (hard cut) for several** (`play(..., 0.f)` for pop `_A` half, push `CYC2`, grab cycle, `place_leader`'s `ride(a,0.f)`) | `living_world_system.hpp:136, 1330, 1345, 1377-1386` |
| Blend type | whole-pose single-weight crossfade; no per-channel weights, no additive layers, no upper/lower split, no priorities, no interrupts | `living_world.hpp:328` |
| Phase handling | looping clip starts at random phase (`ride`: `uniform(0,1)` seconds, not phase-matched to the previous clip); one-shot clips start at 0 | `living_world_system.hpp:1199` |
| Clip rate | 1.0 except air half fitted: `rate = clamp(clip_len / remaining_air, 0.5, 3)` (leader only) | `living_world_system.hpp:1340` |
| Transition completion | polled with `finished()` once per update (`time ≥ duration`), so a transition fires 0..1 render frames after the clip ends (1..N ticks at low fps) | `ai_locomotion` |
| Pose-source mixing | body clip vs recorded *board* quaternion (leader) vs recorded *skater* quaternion (root) are three unsynchronised sources | `update_ai`, `leader_board` |
| Line join/link change | position lerp + quaternion nlerp over `ai_join_blend = 0.5 s` (HOST) | `living_world_system.hpp:1523-1531` |
| Spawn ease | 0.5 s from the authored locator to the line (INFERRED) | `start_leader` |

## 2. What retail does (what is known)

* **Selection and blending are done by the graphs** (Action → Motion) per tick; each state carries its own authored transition (type, time,
  condition for interruption), and trees (`BTREE_RIDING`, push, brake, trick trees) blend several clips by continuous parameters
  (speed, turn, crouch, lean) with channel-weighted blends. VERIFIED as architecture (`ANIMATION_GRAPH.md`; names F-R13).
* Pose blending happens on local bone SQTs before the hierarchy (`ANIMATION_GRAPH.md` L22-24) with the VBR sampler and add/blend/mirror
  commands (`animation/playback`), so cross-fades between *graph outputs* are sample-accurate rather than snapshot-based.
* The NPC uses the identical machinery (F-R01). Therefore **retail NPC transition timings = the stategraph's authored numbers**, available
  offline from the user's own `MotionGraph_OnBoard.stategraph` (16,297 elements; `transType`/`time` attributes).

### Recoverable numeric values (and how)
| Quantity | Retail source | Status | How to obtain |
|---|---|---|---|
| Per-state transition `time`, `transType`, `transitionUnder` | stategraph attributes | **not extracted in this audit** (U-01) | run the repo's graph decoder (`animation/graph`) to dump all states with transitions; filter push/brake/turn/trick/landing states |
| Blend-tree weights vs speed/turn | abin blend-space metadata (`BTREE_RIDING`) | not extracted (U-02) | dump blend/selection spaces with `AnimationMetadata` (`animation/data`) |
| Push/brake/turn intent thresholds | `ai_skater/default` db fields + `GeneratePushIntents/BrakeIntents` | partly: turn clamp 18° (V, F-R03), rubber-band 0.125/5/15/−1/0.3 (V) | read remaining hashes from `collections.jsonl` (38 fields; map by call sites in `lst_pathctl_all.txt`) |
| Playback speed rule | graph: clip rates are *not* scaled to travel speed except where the tree/phase blend or the clip's root-motion matching does so | UNKNOWN for push/ride | measure on the player (see `06`), then on an NPC in the new pipeline |
| Update/blend timestep | skater sim at fixed 60 Hz (`LIVING_WORLD.md` R2), `SimUpdate1/2` | H | confirm per-skater dt passed into `Actor::UpdatePhase*` (U-09) |

## 3. Specific transitions

| Transition | Current C++ | Retail | Gap / test |
|---|---|---|---|
| push → coast | `push_out` clip then `ride` (0.15 s) | graph `PushOut` → `Riding` tree with authored time | measure: end-of-push pose continuity (foot/hip position delta) — T-04 |
| coast → turn | none | turn intent changes tree weights continuously (no state change) and may enter `KickTurn`/`HardTurn` | needs graph parameter feed — R2/T-05 |
| trick start | `ride`→`pop` 0.15 s crossfade at the node event (pop clip begins at its own t=0) | graph state entry from `TrickIntent`, anticipation via `CheckForImpendingTrick` (≤60 frames ahead) so the **wind-up starts before the recorded pop node** | CE starts the pop *at* the event; retail looks ahead → CE pop is late by the anticipation length (H; measure) — T-07 |
| trick recovery / landing → ride | `air`→`ride` when `flags&4` clears or clip finished, 0.15 s crossfade, random ride phase | landing states chosen by physics landing quality, then riding tree | "dark catch"-type artefacts documented in `living_world_system.hpp:1331` were worked around with rate fitting (HOST) — T-07 |
| bail | none | wipeout states + respawn | U-06 |
| scripted trick / stop | event 2 ends trick for leader only | `end` intents | D-25 |

## 4. Consequences
Visible "clunk" sources attributable to blending/timing alone (each is HIGH CONFIDENCE from source; magnitude needs measurement):
hard cuts (0 s) at push stroke/pop air/grab cycle joins; ride loop restarted at a random phase after every landing/push (pose pop at the
0.15 s blend start); landing blend fixed 0.15 s regardless of airtime/landing quality; transitions polled once per render frame.
