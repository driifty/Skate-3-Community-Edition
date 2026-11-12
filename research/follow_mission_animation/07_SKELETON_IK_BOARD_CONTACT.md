# 07 — Skeleton, rig, IK and board contact

## 1. Skeleton and rig (VERIFIED from source + existing research)

| Item | Player | Leader (Reda) / ambient AI |
|---|---|---|
| Animation hierarchy | `OnBoard.abin` hierarchy, bind pose `RIG_TPOSE`, 24 physical parts | same bank: `ClipBank(OnBoard.abin, "RIG_TPOSE")` (`main.cpp:817-819`); clips carry deltas over the bind pose (`anim::add(motion, bind, true)`, `living_world.hpp:121`) |
| Character model | CAS skater (35-joint bundle) | Reda `S3SKTR06` **101 joints**: 24 direct OnBoard bindings, 34 finger joints, 12 twist/shoulder/upper-leg helpers, 31 facial joints (`FTL_LEADER.md` "Reda animation parity audit") |
| Helper joints | TU3 `helpers::update 82474A80` | ported for the leader (`apply_leader_helpers`, `living_world_system.hpp:685`); not for ambient AI |
| Face | face streams in clips | Head palette copied to unanimated face joints (leader-only bridge); LEFTHAND/RIGHTHAND/FACE streams in OnBoard clips ignored |
| Board | physical 7-body board assembly | single rigid `board.s3skater` extra actor on bank bone `SKATEBOARD_ROOT`; leader: board pose replaced by recorded board quaternion × rest (`leader_board`) |
| Coordinate conventions | graph/physics frame +Z forward, +Y up | line nodes: +Z forward, +Y up; `pose_matrix(q,t)` → column-major viewer matrix; clip mirroring flips X (`lateral_x_`) |
| Quaternion handling | exact TU3 sampler | nlerp of normalised lerp with sign fix between nodes (`sample_path`) — not slerp; node spacing is p50 0.1–0.13 s but p90 0.3–0.55 s and max 3 s (`03` F-R14); nlerp changes angular speed non-uniformly across a span, magnitude not measured (U-10) |
| Composition order | local SQT → hierarchy → `binding.palette(world, globals)` | same functions (`ClipBank::globals`, `Binding::palette`); alignment matrix `binding.alignment` |

Asset decoding: the same VBR/`sample_key_vbr` sampler is used for the player and for AI (`living_world.hpp:108-125`); no NPC-specific decode defect was found by inspection, and
`animation/host/tests` cover the shared sampler against the TU3 listing interpreter (`ANIMATION_DECODER.md`). Not independently re-tested in this audit.

## 2. Retail IK for NPCs — what is and is not known

* Retail foot/hand IK is part of the **physical skeleton** (`physics_skeletonik` settings; Rust/C++ reference `foot_ik/*` mapped to TU3 `82BDCA38 GeneralUpdate`,
  `82BEDCF8 UpdateStatus`, `82BF0FA8 SolveDrives`, `82BF1480 SolvePhysical`, `82BF0D70 CheckFootAgainstBoard`, `82BF0680 PostWipeoutCheck`, `8296F8C0 _TwoBoneIKSolve` — per `foot_ik.hpp`
  header, HIGH CONFIDENCE) and runs as part of the player's skeleton step. Because every skater `Actor`, NPC included, owns a `PhysicalPlayerHiLOD` (F-R05), **NPCs use the
  same IK path as the player (HIGH CONFIDENCE)**. Retail strings also include `FootPlant`, `FootPlantAbsorb`, `ShouldPrepareOneFootAirForFootplant`, `LookAt`
  (stategraph behaviours/conditions, V as names).
* UNKNOWN (U-04): whether retail disables or degrades skeleton IK for far/low-priority AI; whether the NPC IK uses identical `physics_skeletonik` settings (it reads the same
  db.big collection, so identical unless the AI skater profile overrides). Resolution: scan the skeleton-IK entry (`82BDCA38`) callers for an AI/LOD guard, and compare a
  retail NPC foot capture to the player's.
* No solver assumption is made here: the retail solver is the TU3 `_TwoBoneIKSolve` + drive-based physical solve already ported for the player (`foot_ik.hpp`).

## 3. Current C++ (V)
* NPCs have **no IK, no ground probe in the pose path, no board–ground contact** (grep of `living_world*.hpp` finds no `foot_ik`/ground conformity). `System::update` only logs
  "AI skater off the ground" when `|y − ground − 0.95| > 0.5` (diagnostic, `living_world_system.hpp:426-434`).
* Board orientation: ambient AI board rides the clip's `SKATEBOARD_ROOT` bone; the leader's board follows the recorded board quaternion (flips, shuvits, slides) while the body follows the
  recorded **skater** quaternion — i.e., body and board orientation come from two recorded signals instead of from physics coupling (feet on deck by contact). Result: feet are not constrained
  to the deck during flips/slides (feet may slide/float relative to the board in any frame where the clip's implied deck differs from the recorded deck).
* The player's hand/foot targets, deck-contact checks and cloth/“skeleton feedback” are physics outputs the NPC lacks.

## 4. Board ↔ body orientation interaction (Q8)
Retail: body yaw/twist is produced by the graph from `Turn`/`BodySpin`/`KickTurn` intents and physics yaw; the board follows physics (deck/trucks). The skater's feet are driven to the deck by
the skeleton drives/IK. CE leader: both come from recordings and are joined only at the root (`skater_frame`) → any frame where the two recordings disagree (e.g. at node
interpolation, slides, switch flag, off-board flag) shows as a body/board mismatch. A diagnostic can print the angle between the recorded board and skater forward vectors per node: if it
is > few degrees on the ground outside tricks the "leader leans against his board" symptom is explained (T-05 / U-10).

## 5. Implication for the fix
Foot placement and deck contact for the NPC cannot be fixed with clip choice alone. The minimum viable approach (R4, `13`): drive the NPC's *pose* from the retail graph (so that clips encode the correct
foot-on-deck posture relative to the board bone) and reuse the player's IK only if a physical-skeleton NPC is introduced (R6). A kinematic board attached to the clip's board bone (as for ambient AI) already
guarantees feet-on-deck in coast/push; the recorded board quaternion should only override during flips/slides where the clip authors the board motion anyway.
