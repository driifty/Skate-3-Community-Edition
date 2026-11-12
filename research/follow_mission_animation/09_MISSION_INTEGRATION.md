# 09 — Mission scripting integration (cross-reference, not a copy of the mission audit)

The mission/progression system is audited in `research/MISSION_SYSTEM_AUDIT.md` (3,000+ lines, append-only, **indexed here, not re-read**),
`MISSION_AUDIT_SCOPE_MERGE.md`, `FTL_LEADER.md`, `FTL_MISSIONS_GUIDE.md`, `SCORING_INTEGRATION.md` ("Missions driven by scoring"), `MISSIONS.md`,
`UNIVERSITY_MISSIONS.md`. This document only records *what in the mission layer touches NPC animation/locomotion* and where each behaviour lives.
Append-only/preservation rule for those documents was respected: nothing there was edited.

## 1. Lifecycle of a follow-the-leader NPC (retail → port)

| Phase | Retail (V = verified in this audit or cited audit) | Port | Layer |
|---|---|---|---|
| Activation / enter AI challenge | Lua `AI.EnterAiBasedChallenge` (`8284B5B8` → `AISkaterManager::EnterAiBasedChallenge 8245C9D0`; ambient skaters unspawned by `ShouldPreventAmbientSkatersCurrently 8245C4A8`) (V) | accept hook in `main.cpp`; ambient AI is just not spawned in a mission | mission script → shared AI manager |
| Spawn | `AI.SpawnAIAtLocation(FilmAIID, StartLocation, …)` → `ai_characters` record + `SpawnAISkater` (V); mission `HostCharacter`/global spawn record gives the character (`giovanni_reda`, etc.) | `start_leader` + authored slot 1 matrix (INFERRED role mapping, `FTL_LEADER.md`) | mission definition (data) + shared spawn |
| Animation resource assignment | Actor `Reload()` from the character recipe; skeleton bound to `OnBoard.abin`; graphs shared — **no per-mission animation resources found** (F-R11) | leader model binding, bank `OnBoard.abin` | shared animation |
| Pin during countdown | `AI.PinAI`/`UnpinAI` (port message), `CountdownDelay` (V in script chunk `3eab71e2…`) | `pin_leader/unpin_leader`, 1.5 s on PCU Tour | mission script → controller flag |
| Start | `AI.StartPath(FilmAIID, …)` → `SetBehavior<FollowPathBehavior>` (V); path ids loaded by `AI.LoadPaths` | `ChallengeLines` route chain (heuristic; branches/competitors not parsed) | mission script + shared nav |
| Following | `PathController` every tick; rubber band keyed on challenge type 23 (V) | time-scaled replay + same `s` (V) | shared locomotion/behaviour controller |
| Distance rules | `FTLMaxFollowDistance` (40–100 m), HUD red `>0.6×max`, `OutOfBoundsTime=5` (separate boundary path); script: leader inside `FTLEndVolume` → pin + 10 s `FollowTheLeaderRemainingTimer` → Lose | host provisional distance fail (>max for 1 s) flagged PROVISIONAL | mission definition + stategraph |
| Resets | `ResetAILinesOnBail`, `ResetAILinesOnPlayerUseSessionMarker` (local data) → `AI.RepositionAI`, `TeleportToNode 8246E558` / `FindRespawnNode 8246ED68` in the controller (V names) | `reset_leader` → start of current link (PROVISIONAL) | mission data + controller |
| Bail/recovery of the NPC | `UpdateWipingOut/HandleWipeouts/WipeoutBegin` (V names); script `AI.SetAIRespawnBehaviour` (1 chunk) | none | controller |
| Completion / failure | `EnteredVolume(FTLEndVolume)` objective; `CompleteChallenge` | ported (PCU Tour) | mission script |
| Post-mission | `AI.UnspawnAI`, `AISkaterManager::ExitAiBasedChallenge 8245CE20`, ambient AI resumes | `stop_leader` | shared AI manager |

## 2. Who owns each NPC animation-related behaviour

| Behaviour | Owner in retail | Evidence |
|---|---|---|
| Locomotion pose, blending, push/brake/turn animations | **shared animation** (ActionGraph/MotionGraph) | F-R01/F-R13 |
| Speed/steering decisions | **shared locomotion** (`PathController`) | F-R02/F-R06 |
| Rubber banding to the follower | **behaviour controller** (`PathController`, challenge type 23) | F-R08 |
| Trick selection | controller: `GenerateTrickIntents` from line events; ambient: `TrickSwapMode`/weights | F-R02, `LIVING_WORLD.md` R7 |
| Spawn/pin/start/reposition | **mission scripting** (Lua `AI.*`) | F-R10/F-R11 |
| Character, line set, distances, end volume, start slots | **individual mission definitions** (local data) | `FTL_LEADER.md` |
| Animation overrides by missions | **none found for follow-the-leader**; `FollowTrickPattern` is the 1-Up copy-trick family | F-R11/F-R12 |
| Gestures | `TriggerGesture` exists; **no exported script calls it** | F-R11 |

**Answer to Q11 (how missions trigger NPC animation events):** they do not trigger animations directly. Scripts set controller state (spawn, pin/unpin,
start path, reposition, behaviour clear, respawn policy); all animation events originate from the controller's intents (line events/flags + speed/turn
signals) and graphs. A faithful port therefore needs the *controller semantics* (pin, start, reposition, reset, rubber band switch), not per-mission animation
scripting.

## 3. Variants (Q: all follow missions share one controller?)
All six University/Industrial/Downtown follow-the-leader missions use the same `objectives_shared` flow and the same `PathController`; they differ by data:
lines (1–21 paths; single chain vs branch tables, `FTL_LEADER.md` "FTL route support audit"), leader character, `FTLMaxFollowDistance`, start slots, end volume.
Distinct *families* that share the word "follow": FollowMe races (type 19/20, `CalculateRubberBandingForRace`), the 1-Up copy-the-trick follower (`FollowTrickPattern`),
the leader-trick demonstrations (`Follower copy the trick` message), and ambient `WanderBehavior` skaters. "Being followed" vs "following an NPC": the player always follows the AI
in FTL (the AI follows a path, the player follows the AI); no mission found where an NPC follows the player's path.

## 4. Integration gaps affecting NPC animation (cross-ref; no re-audit)
1. Branch tables / competitors not parsed (`challenge_ai_lines.hpp`; `FTL_LEADER.md`): multi-leader missions (`ftl_indu_01` 4 heads, `ftl_dwtn_01` 7 heads) cannot be correct regardless of animation.
2. `PinAI`-driven hold poses and countdown locomotion state (U-08).
3. `ResetAILinesOnBail` reset point PROVISIONAL (`FTL_MISSIONS_GUIDE.md` §6).
4. Follow-distance failure is host policy; retail script path for "too far" is in `objectives_shared` (`MISSION_SYSTEM_AUDIT.md`) — not an animation concern.
5. Leader off-board segments (flag 0x08) occur in 4 of 6 FTL files (3.5–9 % of nodes) → require OffBoard graph states (D-13).

## 5. Where to verify next (mission side)
* Does the follower's `CHALLENGE`-type `AIClientType` (=1) change `PathController` options (e.g. obstacle avoidance, wipeout allowed)? Compare flags written in `AIController` ctor `824658C0` (U-05).
* Locate `X` (`PathController+4 → +52`) writers; likely per-skater skill (U-03).
