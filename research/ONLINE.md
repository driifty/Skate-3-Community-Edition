# Online play: a client of the Skate 2 Rust port's servers

HOST feature (not TU3's own online): user request 2026-11-15, "implement online that connects to the skate 2 rust
servers ... dont make a online server just make it so the client can connect to the skate 2 custom servers".
TU3's online needs EA's servers (gone) and is lockstep: every console simulates every skater from pad input
(research/ONLINE_SPEED.md). The Skate 2 Rust port (`../skate 2 rust rewrite`, GPL-3.0, `crates/skate2-net`,
`docs/online/implementation.md`) replaced that with a dedicated server and replay-frame netcode: each game simulates
only its own skater and sends it every tick; the others show it as a puppet. This port speaks that protocol as a
client, so its players meet in the same lobbies as that game's players.

## Parts

| Piece | Files |
| --- | --- |
| Wire layer (no game code): encryption, transport, messages, frame codec, threaded client | `online/` (`skate3_online`) |
| The release this build joins (build secret, default server, version string) | `online/src/release.cpp`, `online/tools/release_gen.cpp`, `online/CMakeLists.txt` |
| Interop check from the command line | `online/tools/online_probe.cpp` (`skate3_online_probe`) |
| Unit tests (`ctest -R online_net`) | `online/tests/online_net_tests.cpp` |
| The game's session, pose conversion, playout | `tools/deck_viewer/online_play.hpp` |
| Hooks | `tools/deck_viewer/main.cpp` (`==== online ====`), `tools/deck_viewer/playtest_config.hpp` |

`online/` is a C++ port of the client half of `skate2-net` (protocol 16, release 0.3.4): `crypto.rs`, `codec.rs`,
`range.rs`, `frames.rs`, `protocol.rs`, `transport.rs`, `client.rs`. The server half is not ported and nothing here
hosts games. The coding has to match bit for bit: the server decodes every run of frames and codes it again for each
receiver.

- **Encryption** (`crypto.cpp`): X25519 key exchange, HMAC-SHA256 handshake proofs keyed by the build secret,
  HKDF-SHA256 session keys salted with it, ChaCha20-Poly1305 on every datagram after the handshake (8 clear bytes, a
  4-byte counter, the body, a 16-byte tag; replay window 128). The primitives are written out (no crypto library) and
  checked against RFC 6234 / 4231 / 5869 / 8439 / 7748 vectors in the test.
- **Transport** (`transport.cpp`): UDP datagrams of at most 1200 bytes; a reliable channel (cumulative acks, resends,
  fragments of 1000 bytes) and an unreliable one (the frames).
- **Frames** (`frames.cpp`, `range.cpp`): each tick quantized, coded against frames the receiver acknowledged with the
  adaptive range coder; runs of three ticks ending in a sample (the tick with the pose).
- **Client** (`client.cpp`): the connection on its own thread (Winsock UDP), so the frame codec and the network never
  hold a simulation tick.

## The build secret (never committed, never printed)

A server takes only clients that prove they hold its release's build secret:
`SHA-256("skate2 release build\0" + release key (64 lowercase hex) + "\0" + release version)` (`apps/build_secret.rs`
in the Rust port). The release key is the Rust port maintainers' private `release-secret.txt`; the user supplied it and
`release-server.txt` (the default server) on 2026-11-15. They live in the ignored `private/online/` and are read at
BUILD time by `skate3_online_release_gen`, which writes `<build>/online/generated/online_release.inc` with only the
derived secret: the key itself never reaches the executable (as the Rust game's own executable carries only its
secret). Without the files the build works and gets the all-zero development secret, which no release server takes.

CMake cache: `SKATE3_ONLINE_RELEASE_VERSION` (0.3.4: raise it when the Rust port releases, its servers turn older
builds away), `SKATE3_ONLINE_GAME_VERSION` (`skate2-pc/0.1.0/net2`: the string players are matched on, the Rust
game's `GAME_VERSION`, which uses its core crate's version, not the release's), `SKATE3_ONLINE_KEY_DIR`.
The build prints the build id (`online: release 0.3.4, build 6342bfb2`); the server prints the same id at start.

## What the game does (v1)

- config.ini `online = on` (default off), `online_name`, `online_server`; or `--online`, `--online-name`,
  `--online-server`. A `--hidden` run stays offline unless `--online`.
- One session per process (`online_play::Session::instance()`), kept across map loads. On a district map (University,
  DownTown, Industrial) it asks for the lobby list and joins the fullest public online free skate at one of that
  district's locations, else matchmakes at the district's first location (which makes a public game). Leaving the map
  leaves the game. The locations are the `freeskate_<district>_<area>` collection names typed into `online_play.hpp`
  (key = `attrib_hash64(name)`, the `challenges` collection key). CHECKED 2026-11-15 against the bank
  (`skate3_challenge_lab db.big --challenges`, type 22): all sixteen exist with those keys. The parks' and DLC maps'
  free skates (`freeskate_park_*`, `freeskate_sksc_hub`, `freeskate_dlc_*`) are not joined: the Rust port offers
  district worlds only.
- Sends the local skater once a simulation tick (runs of three, 20 samples a second); `Busy` every 250 ms while no
  tick runs (pause, menus); the recipe (look) is sent empty: a Skate 2 game shows its default skater for one it cannot
  build.
- Shows up to seven other players on puppet slots reserved at viewer creation (copies of the player's own character
  bundle and the retail board: no remote look is built), each under its name in its player colour; hidden after three
  seconds without frames.
- Joins, leaves, chat lines and connection notices show as hudcentral messages.
- Freeskate activities are not played. A proposed activity is accepted and left as it loads (`LeaveChallenge`),
  because a proposal waits for every skater in the game's world: the other players can still play it and this game
  watches from the lobby.
- Challenges: see "Challenges" below.

## Challenges (2026-11-15)

config.ini `online_challenge = <name>` (or `--online-challenge NAME`) plays a challenge instead of free skate: the
name of a placed 1-Up, S.K.A.T.E., Spot Battle or Hall of Meat battle of the district the player is in
(`1up_univ_02`, `skate_univ_01`, `ots_univ_01_ol`, `hom_univ_01` ...; the 67 the bank marks AvailableOnline in the three districts, listed at start from
the retail challenge bank: `skate3_challenge_lab db.big --challenges`). The game joins a game of that challenge or
makes one (PlayNow Custom: type, key), arrives at the challenge's start locator, and plays its rounds.

**How a round runs (the Rust port's protocol, its docs/online/facts.md).** Not TU3's lockstep of simulations: each
game simulates only its own skater and sends, tick by tick, the facts the challenge reads of it (a `MissionFrame`:
the trigger tester's three points, air / sequence / wipeout / Hall of Meat events ..., `online/facts.hpp`, a port of
`skate2-core/src/online/facts.rs`: 23 smooth floats as Elias-gamma deltas against a two-point extrapolation, the rest
as an XOR delta of a fixed layout). Every game runs the whole challenge script for every player on those frames, in
the same tick order, so turns, scores and results come out of the shared run.

- `tools/deck_viewer/online_challenge.hpp` `online_challenge::Host`: TU3's own challenge graph (the `missions/`
  ChallengeRuntime, as Party Play runs it: research/PARTY_PLAY.md) with one seat per player. The local seat is fed from
  the ScoreModule's events (the Party Play mapping), the others from the network. Game mode 5
  (`Challenge.GameMode.OnlineChallenge`), `Online.IsOnline` true, `Online.GetLocalPlayerID` this game's index.
- Pacing (the Rust port's `Round::contributors`): before the first turn every player paces (sends its facts every
  tick; a tick runs once every pacing player's facts for it are in); once `AI.RepositionAI(..., setCamera = true)`
  names a turn player, that player and any player being teleported. Both flags are set at the call, as the Rust
  port's `challenge/natives.rs` does. FOUND: Skate 3's `1up` graph switches turns with `Online.SwitchCamera` only, so
  in 1-Up every player paces every tick. A player that begins to pace again starts a new stint.
- Script random numbers: `Sk8::Random::RandValue` as the Rust port has it (six words, add with carry), seeded from
  the Challenge reset's seed: every game draws the same start player and bonus objective.
- Sync points: `spot_battle` and `hall_of_meat` call `Online.OnlineChallengeRoundSyncPoint(round, location)` in
  `countdown` and wait for the message `onlinesynccomplete` (its handler: `Online.UnpauseSim`, `AI.PinAI(LocalPlayerID)`,
  the teleport delay timer). The host stops its ticks and facts there, the session sends `SyncPoint{round}`, and on the
  server's release every game counts its ticks from `sync points so far << 20` and the script gets the message.
- Round flow in `online_play::Session` (the server's, server.rs): `GameReset(LoadChallenge)` -> the game loads the
  challenge (database, graph, mission locations and volumes: seconds, the connection says `Busy`) and answers
  `ChallengeLoaded`; `GameReset(Challenge)` -> the round starts (its participants table = the player indices, its
  seed); `Facts` both ways; `Complete` when the script calls `Online.OnlineChallengeComplete` (its own row = this
  game's result); `Results` after `AllPlayersComplete`; `FinalResults` -> the rows as central messages, ticks stop;
  `ExitPostChallenge` -> the host sends `ResetAttributes` (the same challenge again); `GameReset(LobbySkate)` -> the
  round is over. A player who leaves is disconnected at the first tick its facts are missing (`playerdisconnected`).
- HUD: the Party Play screens the same graphs drive (hudcentral, the timer, the leaderboard, the 3-2-1), the
  challenge effect fade. The local skater is pinned / teleported by the script; the others move on their own games.
- HOST (labelled in the code): no lobby screen yet, so the game's host starts the challenge 15 s after a second
  skater is in the world (`--online-start SECONDS`, 0 = never; `--online-start-alone` test aid) and again after each
  round; voting is off (`GameMode.GetMinPlayersForVoting` answers 99 online: the voting HUD is not ported, retail
  needs 3 players for it); presentations, scenes and highlight reels are not played and complete on the next tick;
  while the simulation does not step (pause menu) the skater stands and its facts still go out; a game that fell
  behind sends up to three standing ticks more per tick to catch up.

**Which games the Rust port's players share: free skate and 1-Up.** Two games share a round only when they run the
same script the same way, tick for tick. A Rust-port game on a Skate 3 map runs Skate 3's own graph for 1-Up
(`challenge_stategraph\\1up.vlt`) and Skate 2's scripts over the Skate 3 spot for S.K.A.T.E., Spot Battle and Hall of
Meat (skate3.rs ONLINE_GRAFTS), which this port does not have. The server lists and matches a game only for clients
whose `Content` message has its key (server.rs `listed`, `play_now`), so:

- this game sends `Content` after sign-in: the free skate locations (the retail keys: shared with every player) and
  its challenges' keys;
- 1-Up games keep the retail key (`StringHash64` of the collection's name): both ports' players meet in them
  (`--online-1up-own` makes them this port's only);
- S.K.A.T.E., Spot Battle and Hall of Meat games are made under a key of this port's own
  (`StringHash64("skate3-native/" + name)`, `online_play::challenge_wire_key`): this port's players find each other
  there and the Rust port's players are never offered a game they would run differently.
- Only challenges the bank marks `AvailableOnline` are offered (10 of the 13 district 1-Ups, 9 of the 10
  S.K.A.T.E.s ...): the same set the Rust port lists (`SKATE2_DIAGNOSTIC_ONLINE=list`).

**Against a Rust-port game (RUN 2026-11-15).** The Rust game (`skate2-pc`, built from its source with the release key:
see "Testing against the Rust game") as a peer of this port's client on the local server:

- Free skate: the Rust game logs the port's player joining, builds its default skater for it ("empty character")
  and plays its frames ("delay 5.4, pace 1.000"); this game draws the Rust player's skater standing on its board at
  the location's spawn (screenshot, side-session notes `online-skate2-player-in-skate3.png`).
- 1-Up (`1up_univ_02`, the Rust game hosting): facts decode both ways, both draw the same start player from the
  seed, and with the rules below every state change of the graph lands on the same tick in both games (their trace
  counts from 1, this one from 0): initial 1 / 0, check_players 2 / 1, setup_run 33 / 32, countdown 193 / 192,
  perform_run 374 / 373, end_run 1575 / 1574 ... through the rounds; both show the same scores, leaders and round
  winners, each with its own HUD text. BEFORE the rules below the same run was already the same game (scores 220, 352,
  254; same winners) with this game's script a constant 6 ticks behind.
- 1-Up, THIS game hosting (its host start; the Rust game joining with `join:4`): a whole game, 61 of 61 state
  changes on the same tick through tick 13536 and into the rematch; the Rust game's final results carry this
  game's row (ranking 1) and its own (three letters, ranking 2); this game showed the same and started the
  rematch with it.

The Rust port's round rules the host follows (READ in its source, side-session notes `online-s2-1up-ticks.md`, then
checked by that run). They are the Skate 2 engine's and differ from TU3's as Party Play has them, so they are used
online only:

- the graph's first state change waits in the queue for the first tick's flush (`ChallengeRuntime::start(...,
  false)`);
- one tick queues, in this order: the players who left, the scene / speech ends another game announced, each
  player's mission messages in index order (air, sequence begin, sequence complete, wipeout almost over, wipeout over,
  wipeout, off board, teleport complete), the timers' expiries, the effects' ends, the trigger volumes, `hudloaded`
  for the HUD groups created since the last tick; then one flush delivers it all (`advance_timers`, `pump`);
- the game's own listeners hear a message as the queue reaches it (`ChallengeRuntime::set_receiver`): the objectives
  post `objectivecomplete` behind a `sequencecomplete`, the teleport manager moves the skaters and starts its fade in
  on `effectfinished`, the presentation director goes to its next event;
- effects (`ChallengeFades::skate2_rules`): an effect ends when its time is below 0.001 s and reports at once (TU3:
  at 0, and the fade in five updates later); `ResetEffect` reports at once; a faded teleport's fade in starts 30
  updates after the fade out ended and takes its first step in that update;
- `hudloaded` comes one tick after `HUD2.CreateGroup` (not for a group that exists already or has no components);
- a presentation group runs its events inside `StartPresentation` and reports
  `presentationeventgroupfinished` in the same flush when nothing waited; scene events are dropped (the Rust port
  drops the 1-Ups' intro scene: its log, "Skate 2 scene, skipped"); `NIS.EnterNISUsingDefinition` and
  `HighlightReel.PlayHighlightReel` report in the same flush;
- `Online.GetLocalPlayerID` is this game's index at the start of each tick and follows `Online.SwitchCamera` / a
  camera teleport within it; `Online.OnlineChallengeComplete`'s table row is picked by it;
  `Entity.DoesSkaterExist` is false for a player who left;
- a scene's or speech line's end another game announces (`FactsNotes.presented`, the Rust port's presentation
  leader) is delivered once, at the tick of the facts that carry it. This game plays no scene and announces none.

NOT matched / open: Lua numbers (the Rust port computes in float, this port's handlers in double: no difference
seen in 1-Up, whose numbers are small integers and tick counts); `Entity.IsPlayerStanceRegular`; the Rust port's fix
of `check_players` for a player who left before the graph listed the skaters (script_fixes.rs); voting.

**Physics.** No protocol field names a player's physics: the Rust port's `skate3_physics` flag stays in its own game
(its replay frames' audio record leaves it out: `online/audio_record.rs` visit()). This game has only Skate 3's
physics, and that shows where the wire carries it: its frames are that simulation's, and the tricks in a challenge's
facts (`tricks_ended`) are named by Skate 3's trick keys, `StringHash64` of the ScoreModule's trick name, as the Rust
port's own Skate 3 physics mode names them (physics/.../scoring/skate3_catalog.rs `lookup`). The log says so at sign-in
(`ONLINE physics: Skate 3, always`) and counts the tricks reported at the end of a round. Both sources agree on the
key: the hash is the one behind the shared 1-Up challenge key (the two games match on it), and both hash the lower-case
`scoring_trick` collection name (this port's `TrickSettings::name`; the Rust port's `definition.identifier`, the 332
all-lower-case `IDENTIFIERS` of its skate3-engine `scoring/catalog.rs`). Not compared on the wire.

**Testing against the Rust game.** Session scratchpad scripts (not in the repo): `rust-build.ps1` builds `skate2-pc`
(`cargo build --release --locked -p skate2-pc`, `SKATE2_RELEASE_SECRET` from the private key, target folder outside
its repo, `CMAKE_GENERATOR=Ninja` inside `vcvars64` with cmake and ninja on PATH: the Visual Studio generator's
MSBuild step fails on long paths); `rust-run.ps1` runs it as a peer: `SKATE2_GAME_ROOT` = the Skate 2 data folder, a
scratch `SKATE2_SAVE_ROOT` whose config.json links the Skate 3 data, `SKATE2_DIAGNOSTIC_BACKGROUND_WINDOW=1` (its
window opens off every monitor), `SKATE2_AUDIO_DUMP` (no sound), `SKATE2_TRACE_ONLINE`, `SKATE2_TRACE_CAREER`,
`SKATE2_DIAGNOSTIC_ONLINE=create:<net type>:<challenge name>` (or `join:<type>`, `list`),
`SKATE2_DIAGNOSTIC_ONLINE_START=<lobby ticks>`, `SKATE2_DIAGNOSTIC_TURN_TRICK`. Its `--live-skating` capture mode
cannot be used online (no main menu). Compare its `career graph <name> @<tick>: enter <state>` lines with this
game's `ONLINE_CHALLENGE @<tick> STATE a -> b` lines.

**The other games (lobby browser, HOST).** TU3's online menus are not ported. F6 asks the server for its games and
the game's own popup (popup/sk8popup) shows the ones this build can join, one at a time (Join this game / Next game /
Stay here): free skates at any of the three districts and this port's challenge games. A few seconds into the first
game the session looks once by itself and the popup comes up when there is something to join. A game on another
district is joined by travelling there (`MapTravelRequest`; the session joins once that map is up). `--online-pick`
(test aid) joins the first listed game without the popup.

**The pause menu online (TU3's online crossbar modes, 2026-11-15).** In an online game the pause crossbar is TU3's own
online mode: `ONLINE_FREESKATE` in a free skate, `ONLINE_CHALLENGE` in a challenge game (title "Online Freeskate > Xbox
LIVE" / "Online Challenge > Xbox LIVE"). The modes are read out of the executable like the others (`CrossbarTables`):
their row accessor is not a leaf, it calls a chooser for the Multiplayer tab that returns one of several row lists by
the session's state (ONLINE_FREESKATE accessor 0x825E83B8, chooser 0x8261FCB0, plain table 0x82205C88; ONLINE_CHALLENGE
0x825E8448 / 0x8261FF58 / 0x82205E10), so `crossbar_menu.cpp` `dynamic_rows` evaluates the plain path and collects the
chooser's lists (`CrossbarMode::variants`). Which list a state takes is INFERRED from the lists' contents
(`CrossbarMenuModel::online_rows`): a round under way = the plain table (Player List, Contacts, Quit Session); the
lobby = the list with Host Actions for the host (the challenge mode's also has Start Challenge), the one without for a
guest; the team, ranked and activity lists are never taken. `PauseMenuHost::set_online_mode` switches the mode while
the pause stack is closed and goes back to the mode it replaced when the game is left. HOST: TU3's Online Challenge
Map, lobby and Player List screens are not ported; the rows close the menu and the game's popup stands in
(`main.cpp`, `OnlineMenu`): Online Challenge Map = the game type (1-Up, S.K.A.T.E., Spot Battle, Hall of Meat, Online
Free Skate), then that type's spots, this district's first, three to a page; a spot of another district is travelled
to. The choice goes to `Session::choose_challenge` (leaves the game, matchmakes the challenge; kept across map
loads), Start Challenge to `start_now`, Quit Session to `quit` (offline until the next start of the game). Host
Actions, Contacts, Xbox LIVE Party, Sign In, the replay editor and the Trick Guide are greyed out in these modes.

**Checked.** Lab: `skate3_challenge_lab db.big x --party-all 2 --online --game-mode 5` runs all 72 placed challenges
of the four graphs to their end as network games (auto-play). Two hidden game clients through the real Rust server
(built locally with the release key): see HANDOFF.md for the runs. `online_net` test: the facts coder's round trip,
the `Facts` message.

## The pose on the wire

A frame is the Skate 2 replay recorder's: a 208-byte header (52 words; only words 32..51 travel: root rotation
quaternion, root world position, board speed, flags) and, on sample ticks, one local scale / rotation / translation
per bone of the Skate 2 skater's presentation hierarchy (148 bones, RIG_TPOSE of its SkaterPresentationDB), the hips
and the board (SKATEBOARD_ROOT) in the root's space, plus twist ratios, the camera, an audio record and a trick HUD
record.

COMPARED 2026-11-15 (both games' `data/anim/SkaterPresentationDB.abin`, read with this port's abin loader):

- Skate 2: 148 bones. Skate 3: 131.
- 127 are in both, in the same relative order, with the same parents and bit-identical RIG_TPOSE locals.
- Skate 3 only: LEFT/RIGHT SHOULDERHLP, LEFT/RIGHT UPLEGHLP (TU3's helper bones).
- Skate 2 only: HEADEND and twenty hair bones, at the end (wire indices 127..147).

So the wire's bone order is derived at run time from the retail Skate 3 skeleton (drop the four helper bones) and
checked against known Skate 2 indices (TRAJECTORY 0, HIPS 1, HEAD 8, SKATEBOARD_ROOT 25, RIGHTARMTWIST 70,
LEFTUPLEGTWIST 77). PROVISIONAL: the rest pose of the 21 bones Skate 3 lacks is typed into `online_play.hpp`
(`wire_extras`, Skate 2's RIG_TPOSE values): this game has to send something for them.

- **Sending**: each skin joint's world matrix (palette x inverse of its inverse bind) becomes its bone's local against
  its presentation parent; bones the skin has no joint for stay at bind. Root = the animation root
  (`roots.animation_to_world`); board bone = the deck body. Twist ratios = animation/twistbones (arm, forearm,
  forearm1, up-leg). Camera, audio record and HUD record are sent empty (accepted: no spectating view, no sound, no
  trick HUD of this player on other games).
- **Receiving**: rotations and translations from the wire on the presentation bind, the twist and helper bones made
  with TU3's own formulas (`presentation_helpers.hpp`, 82474A80) as the sender's game makes its own, hierarchy
  composed under the root, palette = bone world x the puppet skin's inverse bind. Playout: seven ticks behind the
  newest frame, advancing at 60 ticks a second and steered to that target; root and pose blended between the frames
  around the moment on show, never across a teleport flag.

## Not done / open

- How a Skate 2 Rust game DRAWS this port's skater was not seen (its capture mode cannot be used online): it takes
  the frames and shows its default skater on them; bone frames, twist bones and the board's truck and wheel bones at
  bind are INFERRED from the identical bind poses.
- No protocol field says which physics a player uses (the Rust port's `skate3_physics` flag is local only), so
  nothing is reported.
- Remote looks (recipes), remote sound (the audio record), the trick HUD record, spectating cameras, chat entry,
  the lobby browser / online menus (a challenge is chosen in config.ini), freeskate activities (Skate 3's
  `freeskate_ol_*` type 42 graphs), Death Race (`race_shared`), online voting, the results screen (the rows show as
  central messages).
- Against a Rust-port game: S.K.A.T.E., Spot Battle and Hall of Meat are not shared (it runs Skate 2's scripts for
  them); 1-Up with three or more players and a Rust player leaving mid-round were not run.
- The puppets are copies of the player's own bundle; with puppets reserved the viewer cannot swap the player's
  character in place (`replace_character` refuses while extra actors exist).
- The puppet board is the rigid retail board on the SKATEBOARD_ROOT bone (trucks and wheels do not turn).
