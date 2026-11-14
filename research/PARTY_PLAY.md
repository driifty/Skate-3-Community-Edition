# Party Play (TU3) in the native port

Branch `party-play` (2026-11-14). Labels: **R** = RECOVERED from TU3 code or data, **I** = INFERRED, **P** = PROVISIONAL / HOST
(the port's own stand-in, not TU3). TU3 addresses are from the partial-symbol IDB (`research/private/tu3/symbols/sk83_tu3.i64`,
worked on a copy: `sk83_tu3-partyplay.i64`, batch tool `research/private/tu3/symbols/partyplay_run.ps1` + `partyplay_find.py`,
outputs under `research/private/tu3/symbols/partyplay/<name>/`).

## 1. How TU3 runs Party Play

- **R** Menu: SinglePlayer > Party Play is FE state 31 (`partyplay/partyplay`, crossbar row 0x8261C57C). `ReceiveInput`
  0x8260F0B8: page 0 players 2..4, page 1 each player's skater (the marquee list 0x830C1220: leaf `characters_marquee` with
  Hash_95E4332C22316FF9 and Hash_9A19F602E62EC9E0 set), page 2 the event, page 3 the location, A: 0x8260F838 sets GM_PartyPlay
  and starts that challenge in its world. Port: `assets/src/pause_submenus.cpp` PartyPlayScreen (2026-10-30), lists now read at
  run time (pause_menu_host.hpp `load_skaters` from db.big, `party_play::locations` from the challenges + missions.big).
- **R** The four events are challenges with a Lua stategraph (db.big `challenge_stategraph`), lists from ChallengeAIManager
  0x82518E50 by challenge type (0x82565B28), with three skipped keys (0x82565CF8):

  | Event | Type | Graph | States | Challenges (base game) |
  |---|---|---|---|---|
  | 0 Spot Battle | 53 | spot_battle | 14 | ots_*_ol (31) |
  | 1 S.K.A.T.E. | 4 | skate | 25 | skate_* (8) |
  | 2 Hall of Meat | 33 | hall_of_meat | 14 | hom_* |
  | 3 1-Up | 32 | 1up | 21 | 1up_* |

- **R** Handlers are `Attrib::Blob` Lua 5.1 chunks (big-endian, 4-byte size_t, float numbers) defining `h_<KEY16HEX>`, called by
  `cMessageHandler::ExecuteScriptedHandler` 0x82D06DF8 from 0x82D05D38 ("global" state first, then the current state) with
  `(self, message, vars, globalvars, extra)`. ChangeState is the closure 0x82D05F10 (queues cEventChangeState); 0x82D05980 runs
  stateexit / stateenter and does nothing for the same state.
- **R** Timers: `cChallengeTimerManager::AddTimer` 0x82D57B20 (frames = (int)(seconds * 60), ids from a counter); `Update`
  0x82D57960 fires `timerexpired {TimerID}` when frames <= 0, checked before the decrement.
- **R** GameMode enum: SinglePlayer 0, OnlineChallenge 1, PartyPlay 2 (BindEnum table, `missions/src/challenge_enums.inc`). In
  PartyPlay the graphs take their "online" branches: `Online.GetNumOnlineSkaters` = the players, `Online.GetSkaterName(i)`,
  `Online.GetLocalPlayerID` = GameInputManager vt+32 (the input player), set by `ChallengeManager.SwitchCamera` /
  `Online.SwitchCamera` (vt+40).
- **R** `GameModule::ResetGame` 0x826D7070 creates `Sk8::PartyPlayUI` (ctor 0x8289AEC0) for GM_PartyPlay; its Hermes handler
  0x8289B0B8 takes message 1221864495 (`ChallengeManager.SetPlayer`: mPlayerIndex, controller) and shows that player's skater.
  Loading: `PartyPlayLoadingState` 0x827086B8 (HUD group "partyplay_challenge").
- **R** Ready screen: `FrontEnd.OpenPressADialog` 0x828545D0 pushes FE state 32 (`partyplay/partyplay_start`, +60 player, +64
  round); `FEPartyPlay.GetRoundText` 0x825BACB0 (ID_PARTY_PLAY_ROUND) and `GetPlayerReadyText` 0x825BAD18
  (ID_PARTY_PLAY_PLAYER_READY). **I**: A closes it and the challenge gets `hudcomplete` (the graphs wait for it in round_setup /
  prepare_follower / countdown).
- **R** Teleports: `AI.RepositionAI` 0x8284A950 -> `cChallengeTeleportManager::TeleportPlayer` 0x82D54C90: with a transition time
  > 0.001 the requests of one frame are batched behind one FadeOut (t * 0.5) and one `teleporttransitionfinished`;
  `TeleportPlayerNow` 0x82D550A8. `skaterteleportcomplete` (kind 419471395) comes from `PhysOutModule_MissionSystem::Update`
  0x82DF18B0 when the skater was teleported. **I**: none when the skater is already at the spot (otherwise Spot Battle's countdown
  loops).
- **R** Trigger volumes: Lua sees `tTriggerVolumeInstanceID` (+8 u64) as a 16-digit lowercase hex string, in `self` fields and
  in `message.VolumeID`. Volumes and locators are in missions.big mission groups (Sim streams 0x00EB0019 volumes, 0x00EB0009
  locations): `assets::load_mission_spatial_index` reads all 401 groups (+70 DLC) in about a second.
- **R** Results: `FrontEnd.Results_SetPlayerData` 0x82854CD8 -> 0x825ECA28 writes 76-byte rows; the HUDComponents natives
  (`HUDComponentsCmdTranslator::Initialize` 0x8265B870) read them: `Results_GetLeaderboardDataBlock` 0x8265E950 (8 items a row:
  rank, int as text, float, +38 string, time, local, row index, name), `Results_GetNumPlayers` 0x8265E888,
  `Results_GetThrowdownType` (+2456; 2 for S.K.A.T.E.), column titles 0x8265F598. The versus results movie is
  `challenge/throwdownresults` (Mission.GetEndMissionThrowDownType 1 = 1-Up frames, 2 = S.K.A.T.E.; GetWinState; GetTitle;
  options A / B / X = slots 0 / 1 / 2).
- **R** End: spot_battle / hall_of_meat `leaderboard` state: Results_* then `SetEndChallengeOption` {Rematch 2, ExitPartyPlay 16,
  AdjustSettings 17} and `OpenContinueRetryDialog` -> `hudcontinue` / `hudretry`; skate `show_results` the same way. The 1up
  party branch calls only `Online.OnlineChallengeComplete` and `Online.LeaveGame` (Flow message 15).

## 2. The port

| Piece | Where | Status |
|---|---|---|
| Lua runtime (TU3 chunk widening, cStateGraph order, timers, ChangeState) | `missions/src/challenge_runtime.cpp` | R, done |
| Challenge data from db.big + DLC (self / local / global data, refspecs, schema defaults) | `missions/src/challenge_data.cpp` | R, done |
| Natives (~230: Challenge, ChallengeManager, GameMode, Online, AI, ChallengeTimer, HUD2, FrontEnd Results, Skate, Trick, Teams, Random ...) | `missions/src/challenge_natives.cpp` | R / I per native (comments) |
| Headless game for the lab | `HeadlessPartyGame` in challenge_natives.cpp, `tools/challenge_lab` | P (test driver) |
| The game in the viewer | `tools/deck_viewer/party_play_host.hpp`, main.cpp `==== Party Play ====` | see below |
| Setup menu lists from the game data | pause_menu_host.hpp `load_skaters`, party_play_host.hpp `locations` | R lists, I order |
| Ready screen | `PartyPlayStartScreen` (pause_submenus.cpp) | R natives, I A -> hudcomplete |
| Central messages / timer | hud2/hudcentral, hud2/hudtimer (existing hosts) | R movies |
| Versus results | `ThrowdownResultsScreen` (end_challenge.cpp) | R rows / options, I throwdown type from challenge type |

Viewer host (party_play_host.hpp), **P** where noted:
- **P** One skater on show: at each `SetPlayer` / `SwitchCamera` the skater is swapped in place to that player's pro
  (`DebugViewer::replace_character`, the Free Play picker's way, marquee.big built at run time); each waiting player's spot is
  remembered. TU3 keeps one skater per player in the world.
- **P** Trigger volumes tested at the deck position; enter / exit sets reset for the skater when the graph changes state
  (**I** from cTriggerVolumeManager::ResetTriggerVolumeCollisionState 0x82DD7EB8 callers).
- Gameplay messages from the port's ScoreModule events: sequencebegin, aircompleted (first trick begun in the air; a bailed air
  sends Wipedout=1), sequencecomplete + objectivecomplete for enabled objective groups (1up_sequence_anywhere), wipeout /
  wipeoutalmostover / wipeoutover, skateroffboard.
- Hall of Meat: **R** `Trick.GetHOMScore` reads BailScoringOutData word 299 (PhysOut+60 +13532, see
  `ChallengeHOMManager::WipeoutOverMsg` 0x825694D8) = `WipeoutScorer::GetBoneScore` 0x82DAD448 + the bonus sum 0x82DADA30
  (written by `OutputBailData` 0x82DADC48). **P** The port gives the bone score only, from the existing `BailDamage`
  (UpdateBones 0x82DAE9A8 / DamageBone 0x82DAE6F0 over `scoring_wipeouts/default`); the bonus terms (moving-wipeout and drop time
  graphs, rotation 0x82DAD528, body tweaks, pedestrian / vehicle / DMO entity scorers) are 0. `bonesbroken`: **I** when a bone
  reaches BreakPart (the central 0x82DAF1D8 counts bones newly at level >= 4 into PhysOut+60 +208). Needs the profile's stats
  (`StatsFeed`) to be loaded.
- **P** Fades, fly-through presentations, NIS and highlight reels are not drawn: they complete after their authored time or at
  once. Speech is silent.
- **P** The random numbers (`Random.GetRandomNumber`) use a fixed-seed generator.

## 3. Modes

### Spot Battle (spot_battle, type 53)
Players take timed turns (`self.TimeLimit`) at the spot; **R** `challenge_running/sequencecomplete`: a line landed without a bail
inside the scoring boundary (`vars.InScoringBoundary`, or `ForceEnableScoring`) is the player's score when it beats it (the turn's
sum when `UseCumulativePoints`), with `HUD2.LeaderboardHUDSetInt` and a re-rank; `vars.NumRounds` from
`GameMode.SpotBattleHOMNumRounds` (**P** 2, the native's answer in the port); end: leaderboard state -> results + Rematch / Exit
Party Play / Change Settings.

### S.K.A.T.E. (skate, type 4)
Leader sets a trick inside `SpotVolumes` within the time limit (fail: out of bounds, repeated trick, bail, time); the follower must
copy it (`wait_for_copy`, compared by the trick's scorable id); a miss gives a letter; five letters eliminates; last player wins.
Central messages: Set the trick, Player N is the leader, Trick set!, Copy the trick, Repeated Trick!, Tricked out of bounds, Bailed!

### Hall of Meat (hall_of_meat, type 33)
Turns of one bail each from the start locator; the turn's score is `Trick.GetHOMScore` at `wipeoutover`; best score per player,
2 rounds; same leaderboard end as Spot Battle.

### 1-Up (1up, type 32)
A player sets a score with a line (`1up_sequence_anywhere` objective, `sequencecomplete`), the next must beat it ("one up") or
gets a letter; letters eliminate; last player wins. In PartyPlay the end is `Online.OnlineChallengeComplete` + `LeaveGame`.

## 4. How it was tested

(filled in below as runs finish)

## 5. Not done

(filled in below)
