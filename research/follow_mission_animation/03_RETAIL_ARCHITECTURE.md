# 03 — Retail architecture of follow-mission NPC (AI skater) animation and locomotion

Game/build: Xbox 360 Skate 3, **candidate TU3 image** `private/menu/tu3-mapped.bin` (18,546,688 bytes at `0x82000000`) with the user's
partially symbolised database names from `private/symbol-research/fast-names.json` (59,309 names). The repo-wide base-XEX/TU3
identity warning (`PROJECT_MEMORY.md`) still applies: addresses are those of the candidate image. Reverse-engineered/imported names
are labels from the user's database, not retail-shipped symbols. All disassembly was produced by the repo's own
`tools/ppc_listing` (ReXGlue/binutils PPC+VMX128 decoder, VMX128 treated with the care `AGENTS.md` asks for: no VMX128 result is
used here as a numeric claim; only scalar flow, calls, offsets and constants are read).
Reproduce every listing: `research/follow_mission_animation/tools/dump_retail_ai_listings.ps1` (output git-ignored under
`research/private/follow_mission_animation/`).

Confidence labels: **VERIFIED** (read directly from the image/data in this audit), **HIGH CONFIDENCE** (strongly implied by verified
facts or earlier recovered research that this audit spot-checked), **PROVISIONAL** (interpretation), **UNKNOWN**.

## 1. Executive finding

> **Retail follow-mission NPCs are not a replay of a recorded pose. They are ordinary skater `Actor`s whose controller is an AI
> `PathController` that generates the same kind of *intents* a gamepad would. Those intents drive the same ActionGraph → MotionGraph
> animation pipeline and the same `PhysicalPlayerHiLOD` physics/skeleton pipeline as the human player; the recorded line only supplies
> targets (desired deck frame, desired velocity, trick starts).** (F-R01..F-R05, F-R13)

Everything the C++ port currently does for the leader (position taken straight from the line, a hand-written clip state machine)
replaces that whole chain. See `10_PARITY_DISCREPANCY_MATRIX.md` D-01.

## 2. Findings

### F-R01 — AI skaters are full Actors; the AIController replaces the pad listener — VERIFIED
`Actor::GenerateActionGraphIntents` `0x82594310` (listing `lst_actor_generate_intents.txt`): fetches the intent map (`this+1796`
vcall slot 4), clears it (`0x82BC1B68` hashtable clear), then:
* `this+1828` (AIController) non-null **and** its move stack (`+116..+120` vector) non-empty and the top move's active byte (`+8`) set →
  call the move's **vtable +28**; `ActionGraphInputListener::Fill` `0x825999F0` is **not** called on this path;
* otherwise (`0x8259439C`) `ActionGraphInputListener::Fill(this+1792, dt, intents)` runs (the human path; skipped only when
  `this+1904` bit 26 is set and the state object byte `+75` is set).

`PathController` vtable `0x822FBA1C`, word at +28 = `0x824701F8` (read from the image) — the move's update wrapper, which calls
`PathController::Update` `0x8246FA30` (`bl` at `0x824702A4`). Spawn chain (F-R10): `AISkaterManager::SpawnAISkater` `0x8245DA78` →
`SkaterManager::SpawnAi` `0x82598600` (full `Sk8::Actor`, `Reload()` for model and physics) → `Actor::CreateAiController`
`0x82592098` → `AIController` ctor `0x824658C0` (move stack: `PushMove` `0x82466250` / `PopMove` `0x82466300`; `SetBehavior`
`0x824663E8`). Consequence: NPC and player share **everything downstream of the intent map**.

### F-R02 — `PathController::Update` order of work — VERIFIED (call order of the code stream; branch conditions not recovered)
`0x8246FA30..0x82470718`, direct calls in address order (`tools/retail_lookup.py calls 8246FA30 82470718`):

| Addr of call | Callee | Role (label from database; role HIGH CONFIDENCE) |
|---|---|---|
| `8246FA60` | `AI::GetActorsPathRelativePosition` `82467FC8` | actor position relative to path |
| `8246FA6C` | `FindNewPath` `8246C7F8` | pick a line when there is none |
| `8246FB04` | `ToggleOffboardState::ResolveOffBoardStatus` `824712E0` | board ↔ off-board resolution |
| `8246FB44` | `UpdateVelocity` `8246BCF8` | measured speed (`+808`) / heading source |
| `8246FB50` | `UpdateRubberBanding` `8246F5B0` | writes the rubber-band scalar at `+872` |
| `8246FB5C` | `8246F818` | stuck/unstick state machine (state at `+568`; `AttemptToUnstickSkater` `8246D168`, `TeleportToNode` `8246E558`) |
| `8246FB64` | `UpdateNodes` `8246D560` | advance the current/look-ahead nodes |
| `8246FBF4` | `UpdateAirborneStatus` `8246A700` | air flag from the line |
| `8246FC00` | `CalculatePathDeviation` `8246AA00` | distance from the line, heading error (`+824`) |
| `8246FC20..FC70` | sub-blocks `8246FFF8`, `8246F938`, `82470120` | respawn / wipeout-time handling / ground gradient (`AI::CalculateGradient` `8246B9C0`) |
| `8246FDA8` | `GenerateSpeedIntents` `8246BAA8` | push or brake intents (F-R06) |
| `8246FDC4` | `GenerateTrickIntents` `8246A2E0` | trick start/end intents from line events |
| `8246FDF4` | `GenerateMoveIntents` `8246AE08` | generic move intents |
| `8246FE10` | `GenerateTurnIntents` `8246ACF0` | steering intents (F-R03) |
| `8246FE1C` | `BlendToPath` `8246DB50` | fill `AIPhysicsInput`, hand it to the Actor (F-R04) |

`PathController::GenerateGestureIntents` `82470718` is a separate entry used by `TriggerGesture` `824709E8` (celebrate / disappoint
gestures); no exported mission script calls `AI.TriggerPositiveGesture/NegativeGesture` (F-R11 census).

### F-R03 — Steering is intent generation, not pose placement — VERIFIED shape
`GenerateTurnIntents` `8246ACF0` (70 instructions): reads two state flags through the actor's physical-state object (`this+20` →
vcall slot 5): *off-board* → `GenerateTurnIntents` off-board helper `8246B0C8`; *airborne* → `GenerateTurnIntentsAir` `8246B358`;
otherwise → `OnBoardMotion::TurnOnGround(intents, heading_error = this+824)` `82471070`.
`TurnOnGround` (listing `lst_turn_on_ground.txt`): `norm = clamp(|err| / (attr × K), 0, 1)` with `K = 0.01745329` (π/180, float at
`0x8206D190`, read from the image) and `attr = ai_skater/default[FED24A60BD8606F7] = 18.0` (hash decoded from the `lis/ori/rldimi` loads
at `824710A8..824710B4`, fetched through `Collection::GetData` `82B72420`; value read from the retail `db.big` export
`private/mission-data/collections.jsonl`) — i.e. **full turn intent at an 18° heading error**; the sign is flipped when `err > 0`
(`0x82471118`), then the **same signed value is written to three intents** (three `FastString` hash-map accessor calls `82471818`
with runtime-initialised key objects at `0x830BFD74`, `0x830BE600`, `0x830BE1E0`; the key strings are filled at start-up and are
not readable statically). `LIVING_WORLD.md` R7 names the three intents `Turn`, `BodySpin`, `KickTurn` (**HIGH CONFIDENCE**, not
re-derived here). `GenerateSpeedIntents` (F-R06) writes push or brake. The Action/Motion graphs then interpret `Turn` exactly as they
interpret a stick deflection from a human.

### F-R04 — `BlendToPath` hands desired kinematics to physics — VERIFIED structure / HIGH CONFIDENCE semantics
`BlendToPath` `8246DB50` (listing `lst_blend_to_path.txt`): zero-fills a ≈160-byte `Physics::AIPhysicsInput` local (ten 16-byte
vectors at `sp+80..+224`, a flag word at `sp+240`), calls `AddTrajectory` `8246DA18` (recorded trajectory), then — unless a
"blending-to-path" window is open (`+920`, closed once the timer `+828` exceeds an attribute, `+932`, state `+832`) and conditions
(`+937`, `actor+1904 bit 6`, physical state id 104) apply — calls `GeneratePhysicsInput` `8246DE38`. It finally
`AIPhysicsInput::operator=` (`0x82592810`) into `Actor+1840` and sets `Actor+1904 |= 0x08000000`. Physics consumes it:
`PhysicalPlayerHiLOD::Update1_ProcessInput` `0x82DB4048` calls the same `operator=` twice (`0x82DB4564`, `0x82DB4588`).

`GeneratePhysicsInput` (listing `lst_gen_physics_input.txt`): `Node::GetMatrix` `82453AD0` → desired deck basis (rows negated when its
Z dots negatively with the actor's deck basis from `Actor::GetDeckTransform` `82592990`, i.e. switch/fakie flip), node velocity
vector normalised, speed replaced by `AdjustDesiredSpeed(speed)` (F-R07) capped by a global maximum, then stored into the input
(deck frame rows at `+0..+47`, desired velocity at `+64`). **So the recorded line is a *target* for a physically simulated skater;
the skater's real position/velocity come out of physics.**

### F-R05 — Same physics class for every skater — HIGH CONFIDENCE
Only one `PhysicalPlayer*` class has symbols: `PhysicalPlayerHiLOD` (vtable `0x82328688`) with the five-phase update
`Update1_ProcessInput` `82DB4048`, `Update2_SystemLogic` `82DB5FA8`, `Update3_State` `82DB6120`, `Update4_PostEngineAdjust` `82DB6CF0`,
`Update5_ProcessOutput` `82DB6EC0`, plus `ReloadSkeleton` `82DB90A0` and `ReloadSkateboard` `82DB9038`. No `LowLOD` sibling
was found. The AI input path (F-R04) is inside this class, so **NPC physics, skeleton drives and (therefore) skeleton foot IK
(`physics_skeletonik`, see `07_SKELETON_IK_BOARD_CONTACT.md`) are the player's**. UNKNOWN: whether far-away NPCs skip IK/cloth through
a simulation-LOD switch rather than a separate class (`LIVING_WORLD.md` R4 records pedestrian group rates; skater groups not recovered).

### F-R06 — Speed control = push or brake intent comparing measured speed with a rubber-banded desired speed — VERIFIED
`GenerateSpeedIntents` `8246BAA8` (listing `lst_gen_speed.txt`): (skipped when the physical-state flag at `…+438` is set, i.e. off-board)
builds the node velocity vector scaled by a ratio, calls `AI::CalculateGradient` `8246B9C0` (ground slope), caps the desired speed
against an attribute while a timer `+828` exceeds another attribute, then `AdjustDesiredSpeed(desired, &adjusted)` and:
`if (this+808 [measured speed] >= adjusted) GenerateBrakeIntents` `8246B810` `else GeneratePushIntents` `8246B4C8`.
(Earlier research states push when `speed < 0.97 × desired` and heading error < 40°; the 0.97 and 40° tests were not re-read here and are
inside `GeneratePushIntents`: HIGH CONFIDENCE from `LIVING_WORLD.md` R7.) **Speed therefore changes through pushing and braking in
physics, with the push/brake animations coming from the graph — not by sliding the character along a curve.**

### F-R07 — The rubber band scales the *desired speed* — VERIFIED
`AdjustDesiredSpeed(f1 = desired)` `82470830` (listing `lst_adjust_desired_speed.txt`):
```
k1 = ai_skater/default[156A65932386B08A]   (db.big value 0.30000001192092896, collections.jsonl)
k2 = ai_skater/default[DCD5DE4BE3FC0942]   (db.big value 0.125)
X  = float at (PathController+4)->+52      (UNKNOWN producer, see U-03)
s  = PathController+872                    (the rubber-band scalar, F-R08)
adjusted = desired + (k1*desired*X + k2*desired*s)
```
The hashes are decoded from the `lis/ori/rldimi` constant loads (low 32 bits in `r4`, high 32 in `r9`). The function returns whether
`|adjusted-desired|` exceeds a small constant, then clamps `adjusted` by per-physical-state limits in the physics state block
(`actor+8` offsets `5988`/`5992`, indexed by the state at `6000`). The port's `scale 0.125` therefore multiplies the right quantity,
but retail also has the `k1·X` term. U-03 asks what `X` is.

### F-R08 — Follow rubber-band scalar — VERIFIED (formula identical to the port's, mechanism different)
`CalculateRubberBandingForFollow(this, ai_actor, follower_actor)` `8246F300` (`lst_rubber_follow.txt`):
* if `this+939` (enabled byte) is zero → `s = 0` (`+872 = 0.0f`), return;
* if `AI::GetChallengeType` `824681D8` ≠ `23` → `s = 0`;
* else `d = |follower − ai|` (3D, VMX128 vector length — only the flow and constants were read); `dir` = the AI's forward vector
  (`0x82468FC0`); `behind = dot(dir, follower−ai) < 0`;
* `min = ai_skater[0FCC7FAFFA888C9A]` (5 m), `max = ai_skater[50442DAE22B63160]` (15 m) — hashes decoded from the constants and
  matched to the values listed in `FTL_MISSIONS_GUIDE.md`; `s = 0` if `d ≤ min`, `1` if `d ≥ max`, else `(d−min)/(max−min)`; `s = −s` if
  `behind` (the follower is behind the leader → the leader **slows**: it waits);
* if the follower's physical-state object byte `+59` is set (the follower is wiping out): `s = min(s, ai_skater[3DA612F5835FD79C])`
  (`−1`), i.e. full slowdown.
`UpdateRubberBanding` `8246F5B0`: clears `+872`, requires the controller-active vcall true and the manager byte `0x...(-420)+608`
clear, accepts challenge types `19/20` (race → `CalculateRubberBandingForRace` `8246F0F0`) or `23` (follow → above), looks up the
follower via a manager (`-620` global `+196` vcall slot 4) and skips if it is the AI itself. `ModuleAI::SwitchOffFollowMeRubberBanding`
`8284AD40` clears `PathController+939` for the AI belonging to the given player id. **No exported mission-script chunk calls it**
(F-R11 census), so follow rubber banding stays on for all follow challenges unless some unexported path switches it off.
The port's block reproduces the same `s` (sign, window, wipeout floor, 3-D distance) — verified against `living_world_system.hpp:1481-1492`.
It then applies `1 + 0.125·s` to **line playback time**, not to a speed target (D-06).

### F-R09 — Challenge-type map — VERIFIED
`GetChallengeType` result 19/20 selects race rubber banding, 23 follow (`research/CHALLENGE_TYPES_AND_PROGRESSION.md`: Follow the Leader =
23). All follow-the-leader missions (`ftl_univ_01/02/03`, `ftl_indu_01/02`, `ftl_dwtn_01`) use `objectives_shared` and therefore the same AI
controller path; differences are data (lines, character, distances).

### F-R10 — Mission scripting API for AI actors — VERIFIED
`ModuleAI` Lua functions (names from the database; bodies disassembled in `lst_module_ai_lua.txt`):

| Lua | Address | What it does (verified calls) |
|---|---|---|
| `AI.SpawnAIAtLocation` | `8284A248` | `Gen::ai_characters` attribute record → `AISkaterManager::SpawnAISkater(matrix, id, AIClientType, name, hash)` |
| `AI.StartPath` | `8284A708` | `AIController::SetBehavior<FollowPathBehavior>` (`82471EF8`) |
| `AI.RepositionAI` | `8284A950` | location lookup (`cLocationManager::GetLocationInfo`) → `cChallengeTeleportManager::TeleportPlayer` |
| `AI.PinAI` / `AI.UnpinAI` | `8284ADC8` / `8284AF20` | port message under a critical section (pins path motion) |
| `AI.SwitchOffFollowMeRubberBanding` | `8284AD40` | `PathController+939 = 0` |
| `AI.FollowTrickPattern` | `8284B108` | `SetBehavior<FollowPathBehavior>` + `PathManager::GetAIPathIDMatchingTrickPattern` `82459958` |
| `AI.EnterAiBasedChallenge` | `8284B5B8` | `AISkaterManager::EnterAiBasedChallenge` `8245C9D0` (stops ambient skaters) |
| `AI.TriggerPositive/NegativeGesture` | `8284B600/B688` | `PathController::TriggerGesture` |
| also: `LoadSKATEProPaths`, `UnloadPaths`, `StartLapPaths`, `UnspawnAI`, `ForceLocalPlayerStop`, `ForceLocalPlayerAndAIStop`, `ClearBehavior`, `SelectCharacters`, `SetAIRespawnBehaviour`, `SetAIBreadCrumbLocation`, `GetNumCompetitors`, `SkaterDistanceFromLocation`, `IsLocalPlayerBeingChased` | | not read here |

### F-R11 — What the retail follow-the-leader scripts actually call — VERIFIED (census of 2,895 exported bytecode chunks, `private/mission-data/logic/bytecode`)
Chunks mentioning: `PinAI` 55, `RepositionAI` 36, `StartPath` 9, `SpawnAIAtLocation` 9, `ClearBehavior` 11, `LoadPaths` 7, `StartLapPaths` 2,
`EnterAiBasedChallenge` 2, `SetAIRespawnBehaviour` 1, `FollowTrickPattern` 1 (the 1-Up "Follower copy the trick" chunk
`3c0e2b26…`), `SwitchOffFollowMeRubberBanding` **0**, `TriggerPositive/NegativeGesture` **0**, `ForceLocalPlayerAndAIStop` **0**.
The `objectives_shared` countdown chunk `3eab71e2…` calls `AI.UnpinAI(FilmAIID)` then `AI.StartPath(FilmAIID, …)`; spawn calls
`AI.EnterAiBasedChallenge` + `AI.SpawnAIAtLocation(FilmAIID, StartLocation, …)` (`MISSION_SYSTEM_AUDIT.md` 2026-11-09). **All animation of
the leader after StartPath is produced by the controller, not by the script**: no mission-script animation overrides were found for
follow-the-leader (the only trick-ordering call, `FollowTrickPattern`, belongs to the 1-Up copy-the-trick family).

### F-R12 — "Follow" is four different things in retail — VERIFIED
1. **Follow the Leader** (challenge type 23): `AI.StartPath` + follow rubber banding (this document).
2. **FollowMe races** (types 19/20): `CalculateRubberBandingForRace`, `FollowMeTarget`, remaining-time rules (`race_shared`).
3. **`AI.FollowTrickPattern`**: pattern-matched path choice for the 1-Up copy-the-trick challenge.
4. **`FOLLOW_ANIMATION_DATA`** (string at `0x820DD4DC`/`0x8231D9D8`): a mode token of the stategraph behaviour
   `Behaviours::ForcePhysics` (constructor `ClassHelper` `0x82BB2790`, enum strings `FORCE_PHYSICS_SKATEBOARD`, `FORCE_ANIM_SKATEBOARD`,
   `FOLLOW_ANIMATION_DATA`) — physics following the animation's data. It is a player/NPC motion-graph facility (already ported in
   `animation/host/src/motion/riding.cpp`) and **not** a mission mechanism; do not confuse it with follow-the-leader.

### F-R13 — Retail locomotion vocabulary available to NPCs — VERIFIED (strings in the stock stategraphs)
`MotionGraph_OnBoard.stategraph`: `Riding`/`RidingIdle`, blend tree `BTREE_RIDING`, `IsRidingFakie/Goofy/Switch`, `UpdateRidingFakie`,
87 push-related names (`B_PUSH_CYC1/CYC2/INTO`, mongo and skitch variants), 25 brake names (`B_BRAKE_INTO/CYC/OUT`), `KickTurn`,
`NewKickTurn`, `FakieHardTurn`, `FakieTurn`, `KickTurnSteering`, `TurnScale`, `Carve`, `PowerSlideDecel`, `MatchTwistAndLean`, `Crouching`,
`DistToCogKickTurn`. `ActionGraph_OnBoard.stategraph`: `Idle`, `IdleTurning`, `Pushing`, `NewPush`, `LeftPush/RightPush`, `Brake`,
`StartBrake/WaitBrake/ForceBrake/NoInputBrake`, `Turn`, `HardTurn`, `HardTurnCrouch`, `Crouch`, `IsInLocomotion`. The TU3 runs these as
compiled generated controllers (`ANIMATION_GRAPH.md` "TU3 runs the skater graphs as GENERATED controllers"; the audit there established
data = code). The CE port already runs the same graphs for the player (`animation/host`, `tools/deck_viewer/graph_skater.*`).

### F-R14 — Line data (what the NPC is told to do) — VERIFIED (retail `miscload.big`, tools in `research/follow_mission_animation/tools/`)
Over the six follow-the-leader files (`challenge_line_stats.py`):

| Challenge | Paths | Nodes | Duration | Speed m/s p10 / p50 / p90 / max | Heading-change °/s p50 / p90 / p99 | Switch / Air / Off-board nodes |
|---|---|---|---|---|---|---|
| ftl_univ_01 | 5 | 340 | 57.6 s | 5.70 / 8.11 / 9.95 / 15.54 | 20.9 / 108.9 / 274 | 42.6 % / 34.1 % / 0 % |
| ftl_univ_02 | 7 | 343 | 71.1 s | 6.00 / 8.50 / 10.75 / 13.22 | 10.9 / 68.7 / 359 | 38.8 % / 21.9 % / 9.0 % |
| ftl_univ_03 | 10 | 459 | 100.6 s | 5.91 / 8.18 / 8.94 / 10.87 | 15.9 / 100.3 / 611 | 34.4 % / 28.1 % / 3.5 % |
| ftl_indu_01 | 7 | 589 | 90.8 s | 4.22 / 7.18 / 9.19 / 12.12 | 20.9 / 145.7 / 501 | 47.7 % / 32.3 % / 7.6 % |
| ftl_indu_02 | 6 | 364 | 56.0 s | 1.62 / 7.00 / 11.01 / 14.68 | 17.5 / 133.1 / 2406 | 7.4 % / 20.6 % / 4.7 % |
| ftl_dwtn_01 | 21 | 833 | 139.9 s | 5.90 / 8.32 / 9.63 / 12.13 | 20.7 / 123.8 / 399 | 55.6 % / 31.9 % / 0 % |

Reading: leaders **cruise fast (median ≈ 8 m/s ≈ 29 km/h) with almost no stationary or slow time (0–4 % below 1 m/s)**, turn hard
(p90 heading change 70–146 °/s), spend 21–34 % of nodes airborne, and — notably — 7–56 % of nodes carry the switch/fakie flag
`0x01` (semantic from `FTL_LEADER.md`/TU3 `GetEffectiveBoardOrientationAsMatrix` `82453A58`: PROVISIONAL, see U-07). Node spacing is
p50 6–8 frames (0.1–0.13 s), p90 18–33 frames, max 178 frames (3 s). Linear position interpolation between nodes deviates from a
velocity-aware Hermite curve by p90 ≈ 0.07–0.09 m (`interp_error.py`), so **piecewise-linear interpolation of position is not a
significant cause of visible roughness** (hypothesis H-INTERP refuted for position; heading continuity is untested).
Start state: retail spawns the leader at the authored locator and the script pins it through `CountdownDelay`; locomotion state at
spawn is UNKNOWN (U-08).

### F-R15 — The recorded board and skater orientations are not in one fixed relation — VERIFIED (data, `orientation_vs_travel.py`)
For ground nodes (flags 0x04/0x08 clear, speed > 2 m/s; "forward" = image of +Z of the decoded quaternion, TU3 `82459BF0` decode, per `aipath_data.py`) the median
horizontal angle **board↔skater** and **board↔travel** differ completely between files and between the switch-flag groups:

| File | switch=0: board↔travel p50 | skater↔travel p50 | board↔skater p50 | switch=1: board↔travel p50 | skater↔travel p50 | board↔skater p50 |
|---|---|---|---|---|---|---|
| ftl_univ_01 | 20° | 33° | **1°** | 150° | 60° | **178°** |
| ftl_univ_02 (Reda) | 29° | **104°** | **174°** | 159° | 30° | **174°** |
| ftl_univ_03 | 36° | 42° | 0.4° | 111° | 72° | 172° |
| ftl_indu_01 | 41° | 39° | 1.5° | 149° | 150° | 1.6° |
| ftl_indu_02 | 34° | 34° | 1.6° | 117° | 112° | 1.5° |
| ftl_dwtn_01 | 58° | 61° | 2.1° | 114° | 106° | 13.5° |

Reading (INFERRED, to be confirmed by U-07): flag `0x01` marks nodes where the **board's** recorded forward points against travel (fakie/switch: board↔travel ≈ 110–160°), but
the **skater** frame is sometimes reversed with it (indu files: skater follows the board), sometimes reversed *against* the board (univ_01/03 flagged; univ_02 in both groups). So no single
rule "body = recorded skater quaternion, board = recorded board quaternion × fixed rest" (the C++ leader rule, `living_world_system.hpp:1519-1537`) can be right for every file and stance; retail
resolves this through physics yaw + graph stance (`physical_stance`, `IsRidingFakie/Switch`) per actor. Also, board↔travel on *unflagged* ground nodes has a median of 20–58° — the recorded board
is frequently far from the travel direction even while riding (skating at an angle/sideways stance conventions), so deriving the NPC's facing from velocity would be wrong too.

## 3. Architecture (retail), ownership and per-frame order

```
Lua mission script ──AI.SpawnAIAtLocation──► AISkaterManager::SpawnAISkater ──► SkaterManager::SpawnAi ──► Actor + AIController
        │                                                                                             │
        └─AI.StartPath──► AIController::SetBehavior<FollowPathBehavior> ──► PushMove(FollowPathMove) ──► PathController
                                                                                                      │ (per tick)
   Actor::GenerateActionGraphIntents (82594310) ──► top Move vtable+28 ──► PathController::Update (8246FA30)
        UpdateVelocity → UpdateRubberBanding → UpdateNodes → UpdateAirborneStatus → CalculatePathDeviation →
        GenerateSpeedIntents(push/brake) → GenerateTrickIntents → GenerateMoveIntents → GenerateTurnIntents → BlendToPath
              │ intents map                                                          │ AIPhysicsInput (Actor+1840)
              ▼                                                                      ▼
   ActionGraph_OnBoard ─► MotionGraph_OnBoard (BTREE_RIDING, push, brake, kickturn, tricks, ...)   PhysicalPlayerHiLOD::Update1..5
        │ playback trees / transitions / phase blends                                    │ forces, contacts, skeleton drives, foot IK
        ▼                                                                                ▼
   Actor::UpdatePhase1/2/3 + SetUpPhysics (pose, root motion packet) ───────────────► physical skeleton / board ──► render
```
Ownership: the **Actor** owns animation state and the intent map; the **AIController/PathController** own path state (current node, rubber
band, stuck/respawn state, `+568` state machine) and write only intents + the AIPhysicsInput; **physics** owns position/velocity. The AI
manager (`AISkaterManager::Update` `8245A7E8`, per `LIVING_WORLD.md` R7) schedules spawn (t=30 of 60), unspawn (t=0), behaviours every
tick (`UpdateAmbientSkatersBehaviors` `8245C8F8`); challenge AIs are created by script (`AIClientType` CHALLENGE = 1) and are never
ambient-culled.

## 4. What is **not** established (see `14_UNRESOLVED_QUESTIONS.md`)
* The actual blend durations/curves of the retail locomotion transitions (they are authored in the stategraph data and *are*
  recoverable offline — U-01 — but this audit did not extract them).
* `X` in `AdjustDesiredSpeed`; the `+568` stuck-state machine details; `PickBestPath` cost; branch choice; competitor-to-path mapping.
* Retail locomotion states at spawn / during the countdown pin.
* Whether FTL leaders can wipe out in retail (`HandleWipeouts` `8246EF78` exists; the recorded PCU Tour lines contain no wipeout events).
