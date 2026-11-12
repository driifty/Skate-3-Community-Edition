# 24 — AI trick intent pipeline (retail audit, static; no game run)

2026-11-09, audit-first. Listings (git-ignored): `research/private/follow_mission_animation/impend.txt`, `settrick.txt`. Constants decoded from the mapped image (floats big-endian). Field names are by offset. RECOVERED unless marked.

## 1. `PathController::CheckForImpendingTrick 824691A0`
* Skipped (impending flag `+796` cleared) when `this+828 > 3.0` (the float at `82063B08` = `40400000`; `+828` is the controller's own scalar read next to the speed fields; meaning UNKNOWN).
* Otherwise `Path::GetNextEventNodeIndex 82456550(path = +800, node = +652, fraction = +656, outMask = {1}, outFrames = &+776, maxFrames = 60)`: the NEXT event node of the current path within **60 frames**; `+772` = that node index (negative = none -> `+796 = 0`, `+799 = 0`), **`+776` = frames until the event**.
* When found: `+796 = 1` (impending), `+792 = node trick id` (halfword at node data `+36`), `+788 = Node::GetTrickType`; `+797 = 1` only for trick types 1 or 2 (the ollie / flip pops: the same classes as CE's `trick_class 1/2`); `+780 = 1.0` if `+797` else `0` (the anticipation weight), `+784 = 0`. For `+780 > 0` it asks whether the trick is a nollie (`AI::IsNollieType 82469048` via `Score::TrickScoringSettings`) and then sets `+784 = 3.14159265` (`82060C44`): the nollie marker value.
* Consumers: `GenerateTrickIntents` (anticipation intents) and the push / brake gates: in `GeneratePushIntents` the condition "`+796` set and `+776 < 40`" REPLACES the push threshold factor with 0.3 while speed > 2 m/s (doc 22 sec. 10): **no pushing in the last 40 frames before a pop**, via a threshold, not a hard cut-off. `CheckForImpendingOffBoard 824690B0` does the same with `+923` / `+852` at **60 frames** and ×0.3 on both the push threshold and the brake scale.
* CE vs retail: CE suppresses push AND brake for 60 line frames before a pop (PROVISIONAL, written from telemetry); retail gates push over 40 frames (threshold ×0.3 of the desired speed) and does not gate the brake for tricks. CE's anticipation window is 12 frames (PROVISIONAL); retail's impending flag spans 60 frames and the anticipation intent timing is decided in `GenerateTrickIntents` (not decoded yet).

## 2. `SetTrickIntent 82469448(this, Intents*, scorableId, fallbackId)`
1. Remap `scorableId` through a per-id table (`25256(+..)`, stride 24); a valid result (0 < id < 332) is used, else the fallback.
2. `Score::GetScorableIDString 82DA4E98` -> name -> `Attrib::hash64` -> `Gen::scoring_trick` collection record (the `scoring_trick` table CE reads for the leader names).
3. `AI::DoTrickTypesRoughlyMatch 824693E0(record.trickType (+112), this+832 state)`: the trick is only issued when its type roughly matches the controller state.
4. `OffBoardMotion::...+0x60 (82470DD8)` writes the intents for that scorable (the per-scorable intent set; `flag = state is 1 or 2`).
5. `+935 = (chosen != fallback && chosen != 128)` (the trick was swapped), `+844 = fallback`.
This is the function CE reproduces with `gesture_for_scorable` + the gesture intents (`npc_graph_skater.hpp`); retail writes the full intent set of the scorable, CE writes only `Trick` + gesture + `GestureSpeed` + `TrickHeight`.

## 3. `GenerateTrickIntents 8246A2E0` — structure from the call list
Order: read the current node's trick type (`Node::GetTrickType`), then, depending on the type, (a) `TrickPatternTrickSwap 82469E10` (the pattern / swap logic, 4 call sites), (b) `StartAerialTrick 8246A080` (aerial: `TrickPatternTrickSwap`, `IsSafeToSwapAerialTrick 82469C60`, `GetSuitableTrick 82469A28`, `GetRecordedAerialScorable 82469FA8` -> `SetTrickIntent`), (c) `StartDataTrick 82469EF0` (ground / data tricks), (d) `StartRevertTrick 8246A1E8` (revert: three hash-map intents), and every frame `GeneratePerFrameTrickIntents 824696B8` / `SetPerFrameAerialTrickIntents 824695A0` (the grab holds and tweaks: doc FTL_LEADER "Reda animation parity audit"), plus `AI::CalculateManualIntentValue 82469338` (manual intent strength).
Open: the exact trigger frame of the trick intent relative to the event node, `TrickHeight` (CE uses a guessed 0.9 / 0.4 from the air time), `GestureSpeed` (CE 0.75).

## 4. `UpdateAirborneStatus 8246A700`
Reads the skater orientation as a matrix (`Node::GetSkaterOrientationAsMatrix 82453B70`), looks ahead for the next on-ground node (`Path::GetNextNodeOnGroundIndex 824566C8`), stores generic node data (`Node::SetGeneric 82454520`), and computes the required board adjust for the landing (`CalculateRequiredBoardAdjustForLanding 8246B1F8`, which also uses the vector helper at `824536C8`). So the retail leader plans the landing orientation from the recorded line: the landing pose fix CE hand-rolls (L-... `time_to_land`, `BLEND_LAND`) is a stand-in for this plan (S-13).

## 5. Gaps recorded
| id | gap |
|---|---|
| T-01 | push gate before a pop is 40 frames / threshold ×0.3 in retail, 60 frames hard in CE (+ brake suppression in CE) |
| T-02 | impending-trick flag spans 60 frames in retail, CE anticipation window 12 frames |
| T-03 | retail writes the whole per-scorable intent set (`OffBoardMotion::...+0x60`), CE writes four intents |
| T-04 | retail `StartAerialTrick` / `TrickPatternTrickSwap` / `IsSafeToSwapAerialTrick` (ambient RandomSwap and the 1-Up follower copy) not ported beyond the recorded trick |
| T-05 | `TrickHeight` / `GestureSpeed` values are guesses (the "high ollie" the user saw was the DMO bench, but the height mapping is still unverified) |
| T-06 | landing plan (`CalculateRequiredBoardAdjustForLanding`) not ported |
