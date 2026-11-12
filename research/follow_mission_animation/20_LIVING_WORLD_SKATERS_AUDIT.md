# 20 — Living-world skaters (ambient AI, Skate-With "called" skaters) — retail vs Community Edition

Scope: every AI skater that is not a follow-mission leader. They share the controller and animation chain with follow skaters (`03`), so most animation findings of `10`/`19` apply to them unchanged. This document covers the **manager, lifecycle, selection, behaviours and
supporting systems**. Sources: `research/LIVING_WORLD.md` R7 (earlier RECOVERED work, spot-checked), the retail listings read in this audit (`research/follow_mission_animation/tools/retail_lookup.py`, `ai_inventory.py` → 285 functions in 42 classes in
`research/private/follow_mission_animation/ai_inventory.txt`), and the C++ source (`living_world*.hpp`, `main.cpp`). Labels: VERIFIED / HIGH CONFIDENCE / PROVISIONAL / UNKNOWN.

## 1. Retail system map (VERIFIED names/addresses; roles HIGH unless noted)

| Layer | Classes / functions | Role |
|---|---|---|
| Manager | `AISkaterManager` `Update 8245A7E8` (→ `UpdateAmbientSkaters 8245BA28`, test-skater spawn/behaviours, `UpdateSkaterDistanceCallbackMessages 8245E4A0`, `UpdateAudioEvents 8245EAA8`); `SpawnAISkater 8245DA78`, `UnspawnAISkater 8245DCE0`, `ConvertToAmbientSkater 8245D7C8`, `EnterAiBasedChallenge 8245C9D0`, `ExitAiBasedChallenge 8245CE20`, `UnloadExcessSkaterModels 8245CC78`, `GetFurthestAmbientSkaterId 8245CA28` | schedule, caps, spawn/unspawn, challenge hand-over |
| Assets | `SkaterAssetManager` (`LoadSkaterRecipe 82461450`, `IsRecipeUsable 82461878`, `IsRecipeUsedByPlayer 82461790`, `IsEquivalentRecipeUsedByLivingWorld 82461690`, `GetAnUnlockedUsableSkater 82461B68`, `GetCurrentlyUnusedRecipeId(s)`), `SkaterAsset` (`ReplaceRecipe`, `FreeRecipe`, `Unregister`), `GetProfileNameFromRecipeId 8245A320`, `Gen::ai_characters`, `Gen::characters_marquee`, `Gen::ai_skater_profiles` | which skaters exist and which profile they use |
| Spawn | `SkaterManager::SpawnAi 82598600` (Actor + `CreateAiController 82592098`), `AdjustSpawnPosition 82598428`, `Actor::DestroyAiController 82592138` | actor creation |
| Controller | `AIController` (move stack: `PushMove/PopMove/ClearMoveStack`, `SetBehavior`, `ClearBehavior`, `SwapControllers 824661A8`), behaviours `WanderBehavior` (`OnBegin 82465858`) and `FollowPathBehavior` (`OnBegin 82465820`) — **both push the same `FollowPathMove`** (`VFollowPathMove::PushMove 824733A0`) → `PathController`; `NavMeshController` (`FindNearestPath 82467440`, `GenerateMoveIntents 82467B00`: nav-mesh based intents using `Math::AngleBetweenVectors`) is the alternative controller reached through `SwapControllers` | steering |
| Paths | `PathManager` (`GetPathsInRadius`, `GetPathsInDistanceRange`, `GetNearestPath`, `LoadStaticChallengePaths`, `GetAIPathIDMatchingTrickPattern`, `IsPathLocked`), `Path` (18 helpers: safe node search, nearest node, event/ground node queries, `MatchesPattern/SpinCount`, `SetInterpolatedNode 82459D08`), `Node`, `ExtendedNodeData::GetTrajectory` | line database and queries |
| Avoidance | `ObstacleAvoider` (`AddPedestrian/Vehicle/Dynamic/SkaterObstacles`, `PickAvoidanceStrategy 82465578`, `PickOptimumAvoidanceWidth`, `CalculateSpeedAdjust`, `CalculateSkitching`, `CalculateSafePosition`, `AdjustDesiredDestinationNode 82464E30`), `Obstacle` (`TestIfApproaching`, `TestIfSkitchable`, `CalculateMinMaxAvoidanceSpeeds`), `ProxyObstacle`, `NavigableWidthRatios` | speed/width adjustment around obstacles; called from `PathController::UpdateNodes` (`82464E30` at `8246D940`, `82465578` at `8246D874`) |
| Tricks | `WeightGroup::Init 8245FDD0`, `GetRandomTrick 8245FE58` (3.4 KB) over `ai_skater_profiles` (`ProfileTrickEntry`), `PathController::TrickPatternTrickSwap`, `GetSuitableTrick`, `IsSafeToSwapAerialTrick`, `DoTrickTypesRoughlyMatch` | ambient `RandomSwap` of recorded tricks |
| Bail | `PathController::HandleWipeouts/WipeoutBegin/UpdateWipingOut/FindRespawnNode/TeleportToNode/GetAppropriateRespawnTransform`, `AI::GetMaxWipeoutDurationInSeconds 8246E9B8`, constant `kLongestAIBailAllowed` | wipeouts and respawn |
| Audio | `AISkaterManager::UpdateAudioEvents`, `TrickObservedEvent 8245E8C0`, `WipeoutObservedEvent 8245E6C8`, `RespawnObservedEvent 8245E848`, `GetCharacterFromObservedIndex 8245E740`, `AIOut_Audio::SetValidation` | AI trick/wipeout/respawn events → audio |
| Physics link | `PathController::BlendToPath → AIPhysicsInput → PhysicalPlayerHiLOD::Update1_ProcessInput`; `PhysState_Nonspecific::UpdateSkateboard` calls `Skateboard::FollowPath_NoGeometry 82C05D78` (clamp-to-path board update with no geometry; caller verified, purpose INFERRED: board follows the path without world collision) | physics |
| Challenge link | `ChallengeAIManager::CheckCharacterValidity 82566F08` (per challenge type validity of the AI character), Lua `ModuleAI` (29 functions, `03` F-R10) | missions |

## 2. Verified numbers read in this audit

| Quantity | Value | Source |
|---|---|---|
| Ambient unspawn distance (front end) | **45 m** | `kfAmbientUnspawnDistanceInFE` `0x82256FE4` (float read from the image) |
| Ambient unspawn distance (game) | 120 m (3-D) per `LIVING_WORLD.md`; height difference threshold array `kfAmbientUnspawnYDifferenceInGame` starts `1000.0` (then 20, 5, 2, 6, 20, 500, 200: neighbouring constants, meaning UNKNOWN) | `0x82256FE8` |
| Longest AI bail | 7.9 s clamp (array continues 14, 4.5, 6, 3, 0.5, 0.94: neighbouring constants) | `kLongestAIBailAllowed` `0x822572EC` |
| Max wipeout duration by challenge type | follow (type 23) **3.0 s**, race (19/20) 3.0 s, otherwise (ambient) **2.0 s** | `GetMaxWipeoutDurationInSeconds 8246E9B8` reads `ai_skater/default` `D77CC010017FCCD0` / `0C7F6466F4191E92` / `ECEC585830D72610` (values from `collections.jsonl`) |
| Off-board final max dot | 0.95 (plus 1.2, 0.05 neighbours) | `kOffboardFinalMaxDot` `0x82072818` |
| Spawn/unspawn schedule, caps, rings (60–90 m spawn, 5 m rejection from a human skater, 3 ambient / 5 total) | per `LIVING_WORLD.md` R7 (not re-read) | HIGH |

## 3. Lifecycle facts new to this audit

1. **Shared controller.** Ambient (`WanderBehavior`) and challenge (`FollowPathBehavior`) skaters run the same `FollowPathMove`/`PathController`; there is no separate "ambient" locomotion (VERIFIED: both `OnBegin`s call `ClearMoveStack` + `PushMove<FollowPathMove>`).
2. **Challenge end → ambient.** `ExitAiBasedChallenge 8245CE20`: when the in-challenge flag (`+606`) is set and its argument is false, every player slot of type 3 (7 slots, stride 168) goes through `ConvertToAmbientSkater 8245D7C8`; the ambient cap (`+592` / `+596` selected by `+607`) and recipe usability decide whether it stays; it is re-placed on the best path within a radius (`GetPathsInRadius`, `CalculateConvertToAmbientPathScore 8245BBA0`) and receives a new ambient `AIController`; then excess models are unloaded and the manager tick is re-synchronised (`+584 mod 60`). **After a follow mission the leader may keep skating as an ambient skater.** (VERIFIED flow; "player type 3 = challenge AI" is HIGH, the enum value was not read.)
3. **Entering a challenge** (`EnterAiBasedChallenge 8245C9D0`) unspawns ambient skaters (`UnspawnAISkater`), and `ShouldPreventAmbientSkatersCurrently 8245C4A8` keeps them away while a challenge AI exists (`LIVING_WORLD.md`).
4. **Recipe choice.** Candidates come from `characters_marquee`; `IsRecipeUsable 82461878` rejects recipes used by the player or equivalent to a tracked living-world model (`RecipeMan::IsLivingWorldModelTracked`), so ambient skaters are never the player's own character and never duplicate a living-world pedestrian model.
5. **Audio.** AI skaters publish trick/wipeout/respawn events through the manager into the audio system keyed by character index; they are full actors with the skateboard audio path.

## 4. Community Edition status

| Retail element | CE | Status |
|---|---|---|
| Manager schedule, 60–90 m ring, 5 m rejection, 3 cap, 120 m unspawn, 1/s spawn | `System::update_ai` second half (`living_world_system.hpp` ≈1540-1590), policy constants | **present** (HOST timing: once per `ai_spawn_period`, not the 60-tick `t=30` pass) |
| Prevent conditions (party play, AI challenge, cutscene) | `allowed()` lambda only for the Free Play toggle and leader | partial |
| Recipe selection from `characters_marquee` with usability rules | fixed list `private/livingworld/aiskaters/*.s3skater` (9 recipes), one slot each | HOST |
| Path choice cost (`PickBestPath`, `CalculateAmbientPathScore`) | random line on the ring; join = nearest line within 4 m heading the same way with ≥ 2 s left | HOST |
| Controller/graph/physics chain | kinematic replay + clip state machine (`02`) | **missing** (D-01/02) |
| Obstacle avoidance | none | missing |
| Wipeout/bail/respawn, stuck handling | none (ambient and leader) | missing |
| Trick selection `WeightGroup` with `ai_skater_profiles` weights | uniform random over the flip lists | HOST (weights unread) |
| Post-challenge conversion to ambient | leader removed by `stop_leader` | missing |
| Audio events / skater audio for AI | none in the AI code | missing |
| NavMesh controller fallback | none | missing |
| Skate With / called skaters: up to 3 reserved recipes (`LivingMan+8`), accepted even with the Free Play AI option off, spawned first | `called` list, `reserved` slots, `pass==0` first | **present** |
| Packed lines and models in this checkout | `private/livingworld/aiskaters` and `*.s3aipath` **absent** (only regions.json) → ambient AI cannot run here without regenerating (`tools/livingworld/convert_aiskaters.py`, `pack_aipaths.py`) | environment gap |
| Model/helper presentation for ambient AI (twist helpers, face bridge) | leader only | missing |

## 5. Shared problems (fix once, benefit both)
Graph-driven pose (R1/R2), retail blend times (done for both: the change is in the shared `ai_locomotion`), root orientation policy (leader only so far; ambient already uses the board frame on ground), switch riding, brake/turn/landing states, root motion, audio, IK/contact, obstacle avoidance, bail/respawn. Leader-only: rubber band, scorable-named tricks, pins, route chain, mission data.

## 6. Open items (also in `14`)
U-05 (flags of challenge AIControllers), U-06 (leader bail reachability), U-09 (per-skater dt), plus new: (a) the AI skater `type` enum values (2 ambient, 3 challenge?), (b) `ObstacleAvoider` strategy maths, (c) purpose of `FollowPath_NoGeometry` for AI boards, (d) how `UpdateAudioEvents` selects sounds, (e) `kfAmbientUnspawnYDifferenceInGame` and `kLongestAIBailAllowed` array indexing.
