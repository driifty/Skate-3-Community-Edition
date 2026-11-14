# Career story: the whole career playable (branch `career-story`)

Started 2026-11-14 (Claude side session). Goal, set by the user that day: the complete Skate 3 career playable in the
port from a new profile to the ending, every DLC pack included, TU3-faithful, reading the game's own files at run time.
The full goal text and "done when" list are in the session notes (`career-story/NOTES.md` in the shared notes folder)
and summarised in `HANDOFF.md` (entry CAREER STORY). This file is the plan, the design and the running log.
`research/CAREER_CHAIN.md` stays the per-challenge list (goal item 5).

Labels: RECOVERED (read from the user's retail data or the TU3 image), INFERRED, PROVISIONAL (HOST stand-in).
TU3 addresses are from the partial-symbol database (own copy `research/private/tu3/symbols/sk83_tu3-career-story.i64`,
dumps under `research/private/tu3/symbols/career-story/`); names there are supplied annotations, checked against code.

## 1. Where the port stood (2026-11-14, main c57eb08)

* Challenge data came from a converted bundle `private/missions/*.s3mission` made offline by
  `tools/mission_data/prepare_district.py` from a Python export of db.big (`private/mission-data`). On this PC the bundle
  was S3MIS017 (5 Nov): older than the S3MIS020-022 career-chain work, which had only ever run on Drifty's machine.
* `MissionHost` (viewer/examples/mission_host.hpp) completes a challenge when every owned objective's Lua predicate has
  latched. There is no challenge state machine: no countdown, timers, scores, rounds, opponents or fail paths except
  Follow-the-Leader's. Families with nothing behind them: race / Deathrace, Hall of Meat, Own the Spot / Lot scoring,
  street / vert contests, 1-Up, Domination, S.K.A.T.E., team challenges, Anywhere films.
* Completion handlers were "followed" statically by the packer (straight-line calls only); reward unlocks, teammates,
  brand tiers, NIS and movies were dropped or logged.
* The deck viewer (the game) plays no movie; only `skate3_startup_viewer` does (viewer/src/startup_movie.hpp).

## 2. What the retail data holds (RECOVERED)

* db.big: 493 `challenges` records (347 single-player candidates: University 95, DownTown 88, Industrial 83, SkateSchool
  13, Maloof 13, Black Box 11, StartPark 7, no district 37), 114 `challenge_stategraph`, 398 `challenge_states`,
  955 `challenge_messagehandlers`, 1,369 progression records (280 completion actions). The DLC packs add 190 records
  (Maloof 41, San Van Party Pack 44, After Dark 18, Skate.Create 6, Danny Way 81).
* A challenge's behaviour is its state graph: states, each with message handlers; a handler is a Lua 5.1 bytecode blob.
  Example `objectives_shared` (films, photos, Own the Spot, Follow-the-Leader ...): initial, pin_player, make_objectives,
  prefilm_display, nis_overview, wait_for_assetload, check_ai, wait, countdown, challenge_running (timerexpired, wipeout,
  linetimer*, trigger*collision, allobjectivecomplete, objectivecomplete, leftobjectivescoringboundary,
  didnotgetenoughpoints, objectivefailed, sequencebegin, usemarker), challenge_cleanup, killed_it, highlight_reel,
  end_options (hudretry, hudcontinue), restarted, global (restartchallenge, abandonchallenge), complete, setup,
  spawn_player. Other graphs: 1up, contest, contest_shared, domination, hall_of_meat(_sp, _sp_flow_manager),
  hom_challenge, race, tutorials, teleport, goto, freeskate*, createaspot, the progression graphs.
* Every handler chunk has one statement: `function h_<handler key>(self, message, vars, sharedvars, globalvars)`
  (929 of 965 chunks; 36 take `(self, message, vars, globalvars)`; names from the chunks' debug records). Global calls:
  `ChangeState` (672), `print`, `assert`, `cMsgEnterRealTime`.
* The bytecode uses 72 Lua modules / 558 distinct members (counts in the notes' `bytecode-natives.json`): HUD2 69,
  FrontEnd 34, Objectives 33, Online 29, AI 26, Trick 22, Challenge 20, CreateASpot 17, FollowTheLeader 16,
  VisualIndicators 15, Race 13, GameMode 13, ChallengeTimer 11, DMO 11, Service 11, ChallengeStatus 9, ChallengeSpeech 9,
  NIS 9, HighlightReel 8, Progression 8, Spline 8, Map 7, ... Unlock (MilestoneEarned, UnlockProgressionReward,
  UnlockTeammate), Actions.ActivateAction, Events (Defer / ExecuteEventsAndChangeState), TeamBrand, Achievement, SkateFeed.
* Objectives are Lua SOURCE strings (1,828), compiled by the game's Lua at run time.
* Lua: 5.1.4 (version string 0x8216EB28), lua_Number = 4-byte float (chunk header 1B 4C 75 61 51 00 01 04 04 04 04 00),
  number format "%.14g" (0x82FDDE4C).

## 3. How TU3 runs it (RECOVERED unless marked)

* `ChallengeRuntime::cLuaPostOffice::RouteMessage` 0x82D04D48: a message id -> the subscribed `cStateGraph`s; each gets
  the message (`sub_82D05D38`).
* `ChallengeRuntime::cMessageHandler::ExecuteScriptedHandler` 0x82D06DF8: formats `h_%016I64X` with the handler's key,
  fetches that global, pushes five values already on the stack (self, message, vars, sharedvars, globalvars) and calls
  it with 0 results.
* `self` is a userdata with the metatable `MultiDataProviderMetaTable`; its `__index`
  (`cLuaStateManager::MultiDataProviderMetaTable__index` 0x82D9ED98) hashes the key string (Attrib::hash64) and looks the
  field up in the graph's data containers in order (`cStateGraph::AddDataContainer` 0x8274C820: the challenge's Attrib
  instances), pushing the first hit through `cLuaAttributes::PushAttributeValue` 0x82D9D420.
* `vars`: the activity's table, kept in the Lua registry under the activity's name, created with `kActivityID`
  (`cStateGraph::PushActivityVars` 0x82D057C0); persistent copies go through `PersistentDataSerializer` (0x82E92DB0 /
  0x82E92F50 / 0x82E93068).
* Managers behind the modules: `Sk8::Challenge::cActivityManager` (StartMainChallenge 0x82BD0490, RestartMainChallenge
  0x82BD2008, CompleteChallenge 0x82BD2090), cChallengeObjectivesManager, cChallengeRaceManager, ChallengeHOMManager,
  ChallengeAIManager, cChallengeCharacterManager, cChallengeDMOManager, cChallengeTimerManager (AddTimer 0x82D57B20),
  cChallengeCalloutManager, cChallengeCrowdManager, cFilmManager, cHighlightReelManager, cChallengeDLCManager,
  cChallengePresentationDirector, cVisualIndicatorManager, cChallengeTeleportManager, cChallengeSignUpManager ...;
  Lua modules are `Lua::Module<Name>`.

## 4. Design

Run the game's own state graphs and progression handlers instead of re-implementing each challenge family or packing
"followed" operations:

1. **Lua as TU3 builds it** (done): float lua_Number (missions/CMakeLists.txt copies the Lua sources into the build tree
   with only luaconf.h's number type changed); `missions/src/lua_chunk.cpp` re-emits a retail chunk for the x64 host
   (size_t 4 -> 8 in string lengths, nothing else).
2. **Retail challenge database at run time**: db.big's challenge / progression / stategraph banks plus the DLC packs'
   vaults through `assets::AttribDatabase` (load_attrib_database_with_dlc + add_collections); locators, trigger volumes
   and props from the world streams and missions.big (readers exist: world_district.cpp, load_group_locations, world
   DMOs). Replaces `private/missions/*.s3mission`, `private/mission-data/*` and worlds.tsv (research/RETAIL_DIRECT.md).
3. **State-graph runtime** (`missions/src/state_graph.cpp`): activities, states, the post office, ChangeState, timers,
   `self` data providers, vars / sharedvars / globalvars, persistent data; natives are registered per module; a native
   the port does not have yet is reported once (`MISSION_NATIVE missing Module.Function`) so coverage is measurable.
4. **Managers** behind the natives, each ported from its TU3 manager, reusing what the port has (objective runtime,
   leader AI, scoring feed, HUD movies, living world, park editor, save hooks).
5. **Presentation**: HUD2 / FrontEnd natives onto the retail movies the port already loads; NIS from scene.big; movies
   through viewer/src/startup_movie.hpp in the game exe.
6. **Progression** by running the progression graphs (Actions / ChallengeStatus / Unlock / TeamBrand / Achievement ...)
   against SKATER.P through the save hooks, so every completion awards what TU3 awards.
7. **DLC**: the packs' vaults merged the way TU3 does it (cChallengeDLCManager, LoadUnlocksFromFiles 0x82505220,
   IsUnlocked 0x82503AE0; to trace), in the dev tree and the playtest layout.

## 5. Order of work

A. Foundation: 1-3 above, a console test that loads every retail chunk and walks every graph. 
B. `objectives_shared` end to end on University (films, photos, Own the Spot, FTL): setup -> countdown -> running ->
   fail / retry / kill it -> end options -> complete, with the retail result screens. University playable: tell the user.
C. The other graphs: tutorials + Skate School, race / Deathrace, Hall of Meat, 1-Up, contests (street / vert), Own the
   Lot + its activities, S.K.A.T.E., Domination, Anywhere photo / film, team challenges.
D. Progression: milestones, teammates, sponsors, rewards / unlock screens, save and reload.
E. NIS and movies up to the ending and credits; new career + Coach Frank + Skate 101.
F. DownTown, Industrial, the parks; then DLC pack by pack.
G. The scripted tests: every challenge to completion, and new profile -> ending.

## 6. Log

* 2026-11-14: branch, worktree, test build `.TESTING BUILDS\builds\career-story` (Release, built clean). Surveys of the
  runtime, the inventory, movies and DLC (notes folder: survey-*.md, inventory.tsv, progression_graph.tsv).
  Float Lua + chunk loader added.
