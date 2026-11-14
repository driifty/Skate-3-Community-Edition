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
  0x82DF18B0 when the skater was teleported. **I**: not for a player teleported again to the same locator in the same graph
  state entry (`ChallengeRuntime::state_entries`): spot_battle / hall_of_meat's countdown re-teleports everyone on every
  skaterteleportcomplete (it would never end), while 1up's setup_run waits for one from every competitor, including those
  already standing at the waiting spot (an earlier "not when already there" rule stalled 1-Up with 3+ players).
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

The Party Play screens (partyplay/partyplay, partyplay/partyplay_start) and their strings come from the "play" DLC pack
(`play_00000000.big`), read at run time like the other DLC front-end movies (pause_menu_host.hpp `load_movie` -> `dlc_fe_file`;
log line "FE movie source/screens/partyplay/partyplay from DLC ..."). Without that pack the port creates no PartyPlayScreen (not
tried without it).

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
| 3-2-1-GO | hud2/hudcountdown, `HudCountdownScreen` (hud_countdown.cpp) | R movie / native, I count = whole seconds left |
| Leaderboard (scores, ranks, letters, turn) | hud2/leaderboardhud, `HudLeaderboardScreen` (hud_leaderboard.cpp), `ChallengeHud::Leaderboard` | R data / natives, I SetState order (section 6) |
| No career challenges in a party scene | main.cpp: no MissionHost with `--party-play` | I (GM_PartyPlay) |
| Versus results | `ThrowdownResultsScreen` (end_challenge.cpp) | R rows / options, I throwdown type from challenge type |

Two APT interpreter fixes the results movie needed (shared by every FE movie): (1) a frame action that sends its own clip to
the frame it is running on is not queued again (apt_renderer.cpp `queue_actions` / `run_action`): throwdownresults' constructor
does `mScreen.gotoAndPlay("intro")` from its root frame action, and re-running that action constructed the screen thousands of
times per flush (the game froze at the results); other gotos to the current frame still rerun its actions (core_menu). (2)
`String.slice` (FillData reads the letters with `"#5".slice(1)`; without it every strip showed 0 letters). The movie never calls
IntroComplete, so its input is live once open. Checked with `SKATE3_TEST_THROWDOWN=<frame>` (opens it with two rows) and
`SKATE3_TRACE_THROWDOWN=1` (natives, clip frames / labels): mcSkate1 at label "5" (frame 49) for 5 letters, screenshot.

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

Headless lab (`skate3_challenge_lab <db.big> <challenge> --party N --auto`, HeadlessPartyGame plays each state with a fixed
policy; no viewer):
- skate_dwtn_01, ots_univ_01_ol, hom_univ_01, 1up_univ_01 with 2, 3 and 4 players: all 12 reach `complete` with 0 Lua errors
  and 0 missing natives (2 players: frames 4703 / 4864 / 9910 / 11677; 4 players: 10933 / 9604 / 19696 / 24043).
- Every base-game party location (72 challenges, 2 players): all finish, 0 errors.
- `--party-all 2` with the 9 DLC packs (`--dlc`): all 90 placed party challenges (base + DLC worlds: Maloof, Danny Way, the
  Dyrdek / Black Box packs ...) finish with 0 errors.
- ctest `party_play_skate_dwtn_01`, `party_play_ots_univ_01_ol`, `party_play_hom_univ_01`, `party_play_1up_univ_01` (3 players).

Hidden viewer runs (`--hidden --mute-audio --no-controller`, a scratch copy of private\profile, one at a time; helper
`party-play-run.ps1` in the session notes folder; pads are `--script-input` files, menus `--menu-input`):
- Menu path (no debug flag): `career/120:screen=PartyPlay` (the crossbar row), select (2 players), down / right / right (player 2
  = pat_duffy), select, right (S.K.A.T.E.), select, select (location 0 = skate_dwtn_01): "PARTY_PLAY 33 skaters from db.big",
  "43 Spot Battle, 12 S.K.A.T.E., 17 Hall of Meat, 18 1-Up" (with the DLC packs), travel to DownTown, the party starts on
  arrival with mike_carroll / pat_duffy, turns alternate, ready screens answered by `ready/F:select`.
Final validated runs (2026-11-14, `--validation`, VK_LAYER_KHRONOS_validation present; every scene `validation_messages=0`;
`ready/F:select` answers the ready screens, `end/F:<select|back|option>` picks Rematch / Exit / Change Settings, `free/600:quit`
ends the scene the party returns to; `SKATE3_PARTY_SHOTS` PNGs):
- Menu path (menu2): crossbar row -> setup (33 skaters; 43 / 12 / 17 / 18 locations incl. DLC) -> skate_dwtn_01 -> travel to
  DownTown -> party starts, ready screens rounds 1..4.
- S.K.A.T.E. (skate11, skate_indu_03, standing-flick pad): letters to 5, versus results (Player 1 rank 1, Player 2 5 letters),
  Rematch -> `show_results -> restarted -> setup_skate`, a second game; 10500 frames.
- Spot Battle (spot2, ots_dwtn_10_ol, DownTown, standing-flick pad): 3-2-1-GO, "Spot Owned!", lines scored in the spot, 2 rounds,
  `leaderboard -> complete` at 11986, Player 1 522 v Player 2 469; Exit Party Play -> back in DownTown without the party.
- Hall of Meat (hom5, hom_univ_01, University; pad with the HOST `launch 14` test command so the skater goes off the pavilion
  roof): 6 turns ended by bails, scores Player 1 8950, Player 2 2850 (bone score), standings + end options; Change Settings ->
  the Party Play setup opens in the returned scene.
- 1-Up (oneup4, 1up_univ_01, University, standing-flick pad): "Player 1, Set Your Score!", "Score Set: 481", "Player 2 is
  Leading the Round: 481 pts", "Player 1 is eliminated", "Player 2 Wins!", versus results (Player 2 rank 1 1 letter, Player 1
  rank 2 3 letters), Exit Party Play.
Fixes these runs found (all committed): the results movie froze the game (APT re-entrant goto) and showed 0 letters
(String.slice); the career MissionHost hid party central messages; Spot Battle's countdown repeated its teleports forever
(teleport-complete reported for a settling skater); 1-Up never saw gameplay (SwitchCamera-only turns); "%s,%d" message
parameters; Spot Battle / Hall of Meat used the throwdown screen (TU3: types 1 / 2 only).

Earlier runs (development):
- S.K.A.T.E., skate_indu_03 (Industrial, `--party-play skate_indu_03:mike_carroll,chris_cole`), pad = a flick from standing
  every 120 ticks cycling through the 28 skater.pat flip / shuvit patterns (no pushing, so the leader stays in the spot):
  "Set the trick" / "Trick set!" / "It's Player 2's turn." / "Trick not copied" x5, `process_round -> show_results` at frame
  7275 ("Challenge Complete!"), the versus results screen with 3 options: row 1 Player 1 rank 1, 0 letters; row 2 Player 2
  rank 2, 5 letters. A pad that pushes leaves the spot ("Tricked out of bounds") and at skate_dwtn_01 the leader bails on every
  attempt, so no letters: use the standing pad for a quick game.

## 5. Not done

- **HUD movies during play**: hudabd (S.K.A.T.E.'s set / copy trick and already-been-done list), hudthrowmes, dpo and
  homscoring are not hosted; their HUD2 calls are kept in `ChallengeHud`. Drawn: the leaderboard, the central messages, the
  timer, the 3-2-1-GO, the ready screen and the results.
- The LeaderboardHUD component's own update (which SetState it sends when) was not found; the host's order is INFERRED from the
  movie script (section 6).
- Hall of Meat bonus points (82DADA30) and the homscoring HUD; bone score only (PROVISIONAL). The `scoring_wipeouts` bonus
  graphs are in research/SCORING_RETAIL_DATA_S3.md 2.3 but their layout offsets (749 / 757 / 549 / 557) are not mapped to
  field hashes.
- Party Play needs the "play" DLC pack (the screens); the 1-Up end after `Online.LeaveGame` offers the party options (INFERRED).
- One skater on show (pro swapped per turn) instead of one skater per player; no fades, fly-throughs, NIS, highlight reels,
  speech.
- Locations of DLC worlds whose start locator is only in a `.loc` table (4 of 90) keep no start and cannot be travelled to.

## 6. The leaderboard HUD (hud2/leaderboardhud)

- **R** LeaderboardHUDData (`ChallengeHud::Leaderboard`): `Reset` 0x8266A5D0 (six 60-byte rows at +12: rank = i + 1, int 0,
  team -1, index i, floats 0, name "#", flags 0; count +412 = 0, +560 dirty, +562 teams 0, +563 show players 1). The HUD2 natives
  write: `LeaderboardHUDInit` 0x82851018 (+556 layout, +412 count, +562 teams; per player row+24 "#" + PlayersBackEnd name,
  row+56 = local player, row+8 team), `SetRank` 0x82851598 row+0, `SetInt` 0x82851680 row+4, `SetFloat` 0x828517D0 row+16,
  `SetIgnoreStatus` 0x82851708 row+57, `SetPlayerHighlight` 0x82851B20 row+56, `LeaderboardSetTurn` 0x828513C8 row+58 (with
  its 4th argument only that row), `SetVariantString` 0x82851AA0 -> `SetContestVariantNameString` 0x8266A800 (+424 = the
  localized text, "#" for ID_COMMON_UNKNOWN). The graphs call Reset then Init (skate check_players, spot / hom reset, 1up
  check_players). Layouts (BindEnum 0x8284DF88): IntStringInt 0 (Spot Battle, Hall of Meat), ThrowDown 1 (1-Up), Skate 7.
- **R** The movie's natives (HUDComponentsCmdTranslator): `Leaderboard_GetSetupDataBlock` 0x8265DBC8 [+412, +384, +556, +424,
  +562, online, +563]; `Leaderboard_GetLeaderboardNameBlock` 0x8265E510 [the names in rank order, 2 team names];
  `Leaderboard_GetLeaderboardDataBlock` 0x8265DFD8 [per rank: rank, int, the value text (switch on (unsigned)(layout - 4): 0 time
  0x8265DDF8 of +20, 2 / 5 / 6 distance 0x8265DF38 of +16 ("%.1f" + ID_COMMON_DISTANCE), else FormatNumber of +4;
  ID_SCORE_NOT_COUNTED when ignored, 0x8265DCF0), highlight (+58 in GM_PartyPlay, else +56), the +58 flag, team + 1, the index
  in its team (or rank - 1), +12; then 2 team blocks]. `FELeaderboard.GetVoipStatus` is only used online.
- **R** Movie SetState: 1 Show(true), 2 Show(false), 3 SetupScreen, 4 / 5 RefreshAll, 6 UpdateVOIPIcons. **I** Host order:
  shown while any HUD group has HUD2.Show(group, LeaderboardHUD = 10, true): 3, 1, 5 on show; 3 again when the count or layout
  changes; 5 whenever the data changes; 2 on hide. **P** FormatNumber groups thousands with "," (2,850); the time / distance
  text layouts are not used by Party Play and are approximations.
- Checked (hidden, `--validation`, 0 messages; `SKATE3_PARTY_SHOT_FRAMES` screenshots): S.K.A.T.E. (title, both players, the
  SKATE strips filling as letters come, the turn marker moving), Spot Battle (rank / name / score 522 / 469, the variant line,
  the timer beside it; it stays up with the final standings beside the end options, so the earlier HOST standings message was
  removed), Hall of Meat (2,850 / 2,350), 1-Up (the 1UP strips).
