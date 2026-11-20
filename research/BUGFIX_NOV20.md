# Playtest bug pass 2026-11-20 (branch bugfix-nov20)

Side session for the coordinator. Worktree `..\skate3-bugfix-nov20` off main 9651413; test build
`.TESTING BUILDS\builds\bugfix-nov20`. Hidden runs: scratch profile under `M:\S3T\bugfix` (deleted at the end).
The worktree's `private` is a folder of junctions to main's `private\*` except `private\cas`, which is a copy
(CAS runs write `private\cas\preview` / `custom.*`; they must not land in the main checkout).

## 1. "Option 2 of the jumper renders very broken (a vertex spike)" - FIXED

The user, after the first search: "it was a hoodie on option 2 that was broken". It is the hoodie's STYLE option 2: Edit Skater
> Merchandise > Hoodies > (any zip-up, e.g. option 2 adidas Trefoil, `hoodie_zipup_male` 9ca4468c26d40737) > Accept > Edit
Clothing "Option 2" = the hood-up wear style `hoodie_zipup_male_hood_up` (9ca58a8c26abbf5a). Reproduced on a copy of the
user's playtest save: a long hoodie-coloured spike from the head to the set's origin.

- Cause: the hood-up models (hoodie_zipup_male_hood_up, hoodie_zipup_logoable_male_hood_up, windbreaker_hoodie_hood_up_male:
  51 joints) skin the hood to the face rig's 15 `Offset_*` joints (Offset_LeftLowerLip .. Offset_UpperLip), which the
  canonical parent table (rx2_skeleton.CANONICAL_PARENT, kept as the old pipeline wrote it) does not know: parent -1. Edit
  Skater swaps parts in place (DebugViewer::replace_character); joints the set's pose does not cover ride on their nearest
  posed ancestor (set_character_joint_poses / ride_on_posed_ancestor), and a joint with no parent got the identity skin matrix:
  its vertices stayed at their model-space bind position while the skater stands at the cac_body spot.
- TU3 resolves bone names against the presentation skeleton (Sk8::RemapBones over SkaterPresentationDB.abin, 131 bones); the
  port already does that for the player, the picker, Party Play and the actors ("==== skin ancestry ====",
  helpers::presentation_skin_parents). The CAS swap now does it too (main.cpp, before replace_character): 19 palette roots
  re-parented for the hood-up hoodie (Offset_* -> Jaw / Face / Head as the presentation skeleton has them, the 4 helpers).
- Check: hidden run on a copy of the user's save, Hoodies > option 2 > Accept > Style option 2 / 3 / 4: hood up over the head,
  open, closed, no spike (before: the spike). Finish -> team photo with the hood up; gameplay load repairs the same 19.
  compose_cas_skater / the saved S3SKTR06 parents are unchanged (cas_geometry_tests compares them with the old pipeline).

### First search (Sweaters, before the user's correction)

- The Sweaters list (Edit Skater > Merchandise > Sweaters; filter TopType "sweater", PruneWearStyles, SortPartList)
  with the playtest's DLC (cas_db `_015`): male 5 entries, option 2 = DLC Analog "Nimrod" `v_neck_male`
  (model f21d52091f1773ba, material 2c7f381700460015, in player1p_00000000.big); female 11 entries, option 2 =
  `v_neck_female` (9e193069b33ef1f4). Without DLC: male option 2 = sweater_pullover_male (Fallen Vertigo material),
  female option 2 = longsleeve_mens_shirt_vneck_female (the only ROPA cloth sweater).
- Every sweater model's reader output checked (scratch tool `cas_scan`): bind-pose positions, edge lengths, palette
  (22 slots, all < bone count), joint table (36 canonical joints), morph streams (fat / thin, dense, remap words 0,
  factor 1.0, max delta 0.16 m like the base sweaters). Nothing out of place.
- In-game (hidden runs, CAS set, `--mission-shot-at` captures): every male entry on the default skater and on a copy of
  the user's playtest save (male, plaid ROPA shirt, cap), every female entry 1..9: all render cleanly at the chest camera.

## 2. Volume sliders only apply after leaving the menu - FIXED

- Cause: Options > Audio Settings writes GameSettings at once and main.cpp writes the sliders into the game's MixMap every
  frame (Master input 1 = music, input 2 = SFX), but the MixMap only TICKED inside the gameplay tick
  (BoardRollingAudio::update). The pause menu holds the game (no ticks), so the Music object's volume output and the
  Ambience object's outputs kept their old values until play resumed. (FE cues already took the SFX slider live.)
- TU3: AudioSystem::Update 0x82485190 runs every frame whatever the game is doing (research/AUDIO_CORE_PORT.md), so its mixer
  follows the sliders at once.
- Fix: a held frame (`pad_sim_held`: the last frame ran no game tick by design) ticks the shared MixMap once after this
  frame's inputs (BoardRollingAudio::held_tick, dt = the frame, max 0.1 s) and hands the world ambience its outputs
  (WorldAmbienceAudio::refresh_shared_outputs); before the Music object's output is read. Gameplay frames are unchanged (the
  game tick still ticks it; frames between ticks at high frame rates do not tick).
- Not ported (as before): TU3's Pause object (MAIN object; in0 / in2 silence the world while paused).
- Check (hidden, `--audio-out wav:`, scratch profile, University, music playing): pause > Game Settings > Audio Settings,
  Music Volume 10 x left: before the fix the recording stayed at ~-29 dB for the whole menu; after it it falls to ~-49 dB
  (the ambience floor) within the presses. Then SFX Volume 10 x left: -46 dB -> silence, still in the menu.

## 3. Exiting Free Play moved the skater back - FIXED

User: "exiting freeplay puts you back where you were in freeplay it should just have you where you were at".
- Port before: opening the Free Play picker from Career saved `session.career_transform` (and the career map); Resume
  Career travelled back to that map and dropped the skater on that saved spot: the spot Free Play was ENTERED from.
- TU3 (RECOVERED, existing decompile research/private/tu3/symbols/freeplayback/r6/8261BC30-c.txt): the crossbar row kinds are
  the item table indices (ReplayEditor 0 .. SoloFreeskate 27, SoloFreeskateOptions 28, SkateFeed 29, Leaderboards 30,
  MusicPlayer 31, ResumeCareer 32, ... ExitPartyPlay 48; strings pe-save/strtab2.txt). Case 32 sends Flow message 30 and calls
  0x8261AFA0 (unpause, pop the crossbar). Message 30 (StateMainGameFlow 0x8270B3D0, research/PARTY_PLAY.md): loading screen,
  UnloadAll, game mode single player, ResetGame, ApplyPlayerAttributes(0): the career skater again, NO world reload and NO
  teleport. Free Play itself never unloads the gameplay world (research/FREEPLAY_BACK.md). So the career goes on where the
  Free Play skater is, as the user says.
- Fix (main.cpp, take_resume_career_request): the request takes the live board transform and the current map as the
  career's (HOST: the port still travels; the arrival restores that spot). Log line `FREEPLAY_RESUME_CAREER here: x,y,z on map`.
  Test hook: SKATE3_SCENE_INPUT action `resume_career` (as the ResumeCareer row).
- Check: hidden run Career -> picker -> Andrew Reynolds -> Free Play -> resume_career: `FREEPLAY_RESUME_CAREER here:
  294.62,74.09,-432.51` and the career arrival `FREEPLAY_RESTORE root=294.62,74.09,-432.51 mode=career`. NOT exercised: moving
  in Free Play first. In hidden scripted runs the Free Play arrival crossbar never closes (back / pause ignored, 0 game ticks,
  so a test teleport never completes), which looks like a hidden-run harness issue (the user leaves the crossbar in play).

## 2b. Volumes went back to the defaults in Edit Skater / the Free Play picker - FIXED

User (mid-session): "the volumes stop working ... and it goes back to default volumes when your in like edit skater or freeplay
select make sure it works in there too".
- Cause: each scene makes its own BoardRollingAudio, whose MixMap starts with the Master inputs at full scale
  (initialise_mixmap). The sets hold the game (scene_picker), so that mixer never ticked: the sliders main.cpp writes every
  frame never reached its outputs, and the music played at the default level for the whole visit.
- Fix: the held-frame tick of section 2 covers the sets (they are held); and a new scene's mixer is seeded with the
  profile's sliders (Master input 1 = music, 2 = SFX) and settled with 5 ticks when it is created (TU3 keeps one mixer for the
  session), so the first frames of a set or a district are not at the defaults either.
- Check (hidden, `--audio-out wav:`): Career > Game Settings > Audio, SFX and Music to 0, then the Free Play picker / Edit
  Skater. main's build (build-main exe): ~-30 dB music for the whole picker visit. This branch: silence in the picker and in
  Edit Skater (before the seeding a ~0.2 s -33 dB blip at the set's first frame; gone after it).

## 4. Pedestrians did not play back in replays - FIXED

- Before: the recorder (viewer/examples/replay_host.hpp) kept the board, the skater's joints, the camera and the hips per sim
  tick; the living-world actors were not recorded (research/REPLAY_EDITOR.md "M living-world actors ... are not recorded (TU3
  records them: LivingWorldPresentation ...)"). The editor holds the game, so the crowd, the traffic and the AI skaters stood
  frozen in their pause-time poses for the whole replay.
- Fix: every kept sample also records the extra actors as the viewer draws them that frame (after every system has posed
  them: living world, sign-up characters, NIS cast): each shown instance's joint poses packed (unit quaternion, millimetres from
  the actor's origin and a scale per axis, all 16-bit: 20 bytes a joint; an unpackable actor keeps its matrices) and the actor
  look slots (colours, fade). Playback blends an actor shown in both samples (rotation as the skater's blend, translation and
  scales lerped) and draws the recorded set over the held world each editor frame (others hidden), then the living world takes
  over again when the editor closes. New DebugViewer getters extra_actor_poses / extra_actor_looks / set_extra_actor_looks.
  The crowd's skin matrices carry ~0.3 % shear and the feet ~1 % non-uniform scale (measured); the packing keeps the scale
  per axis and drops the shear (< 1 %).
- Memory: University with living world on, ~19 actors shown: ~24 KB a tick, ~130 MB for a full 5400-tick (90 s) recording
  (`REPLAY_RECORDING ... actors N KB` with --replay-trace; REPLAY_FRAME lines now print `actors N`).
- Checks: ctest replay_recorder_tests (pack / unpack within 1 mm, a 1 % non-uniform scale kept, shear refused, actors made only
  for kept frames, blending halfway, an actor new in the newer sample taken as it is). Hidden run (living world, 800 frames,
  Back replay, RB play, SKATE3_REPLAY_SHOTS): 18-20 actors per editor frame; frames at take time 4.7 s and 10.9 s show the
  pedestrians at different places, walking.
- Not done: Replay Mode's "skaters visible" flag (the recorded AI skaters are always drawn); particles and audio still not
  recorded.

## 5. Gender switch kept the skin colour and the board - still wrong on main, FIXED

- Main 9651413: SwitchGender only swapped the gendered parts to that gender's defaults; colours (skin), the board (a unisex
  part), morphs and stamps stayed. Checked on a copy of the user's save: the female kept his dark skin and his board.
- TU3 (RECOVERED on copies of the symbol IDB, research/private/tu3/symbols/bugfix-nov20/r1..r7; scan script
  research/private/tu3/symbols/bugfixnov20_scan.py): CASSimManager::SwitchGender 0x825373F8 queues CASSwitchGenderOperation;
  its record step sub_82546418: StoreCurrentOutfitInCloset(record.male ? 0 : 1) (0x82DDF3A0: the record into closet outfit 0
  male / 1 female, and "last worn" for that gender); if the other gender's outfit holds parts, SwitchToOutfit 0x82DDF428
  (recipe bytes, the 13 colourisations, gender, the installed parts, 19 morphs, the texture stamps, stance +0x2010, style
  +0x2014, the body name +0x2031); else CASPlayerInitializer::InitializePlayer 0x8253D470 for that gender (morphs at the
  defaults, truck / wheel 0.7, GetDefaultPartID for every slot - RemovePartID where there is none -, every colour slot at its
  zone's default cac_colour) and StoreCurrentOutfitInCloset for it. The pres side (ReceivePresCASSwitchGender 0x8253BD58) only
  flips the animation set's gender. So the first switch gives that gender's new default skater, and switching back gives the
  old outfit again (the popup: "not all clothing will be used, but will be stored if you want to switch back").
- Port: CasSession::closet (two outfits as whole records, process lifetime) and the switch above in CreateSkaterScreen's Gender
  row; CasSession::default_colour (zone default; slots 3..5 the skin zone). Arms have no IsDefault part (none of 70), so the
  new skater's arms come from Correct (GetArmPartForTorso), which needs the skin colour set: InitializePlayer's explicit zone
  colours give it (with "" the tone was empty and the arms vanished).
- HOST: the profile's own closet bytes (save_cac `closet`, two Outfit v4) are kept as read and not mapped into the session, so a
  gender not worn in this session starts as the new default skater (TU3 would bring back the save's stored outfit).
- Check (hidden, copy of the user's save): male -> female: light default skin, the default blue stampable board, default
  clothes, arms; female -> male again: his dark skin, his board and clothes back.

## 6. Feature: the startup sequence, on by default in the playtest exe

- What existed: the standalone `skate3_startup_viewer` (viewer/src/startup_preview.cpp, VIEW_STARTUP.cmd): the recovered boot
  (ESRB 4 s, fe_movie ea_intro, Press Start) and the new-career flow, but it reads the extracted work/retail-ui and decoded
  local/startup-audio and launches the game as a second process: not usable in the ISO playtest (one exe, retail files only).
  The game exe already had the pieces: the menu host loads FE movies straight from the game's front end archives, and the
  career story plays VP6 movies full screen (StartupMovie + the movie overlay; FFmpeg on PATH, as for the story movies).
- Now (main.cpp "==== startup sequence ====", pause_menu_host.hpp BootScreen): the first scene of the process, before play:
  bootflow/esrb for 4 s, the EA / Black Box movie (db.big fe_movie ea_intro: FileName EA_Blackbox, Folder, volume; A / Start
  skips it after its InterruptTime, 5000 ms), then bootflow/pressstart (intro, SetState(1), titlescreen_startfx; Start / A
  after 1.5 s plays titlescreen_start and SetState(2), the outro 1.4 s later), then play. The game is held and drawn black
  under it, the HUD and the pause menu get nothing (and the pad reaches the menus only once the accepting Start is released),
  and career events wait for it. HOST: the world is loaded first (TU3 loads after Press Start); the new-career welcome flow of
  the startup viewer is not part of it.
- Setting: config.ini [dev] `startup_sequence = on / off` (playtest_config.hpp; in default_text). Unset = on in the playtest
  exe (SKATE3_PLAYTEST_BUILD), off in dev builds. `--startup-sequence` / `--no-startup-sequence` override. Never in a travel's
  arrival, a set, Party Play, or a --hidden / --frames / --screenshot / --menu-input / --script-input / --record /
  --virtual-pad-input run (test hook: SKATE3_TEST_BOOT=1 lets a scripted run show it, pressed with --menu-input pad=).
- tools/make_playtest.py keeps a tester's config.ini and now appends missing new [dev] keys (NEW_DEV_KEYS: startup_sequence)
  with their default comment to its [dev] section; nothing else changes, CRLF kept, a second run adds nothing, a key already
  set (e.g. off) is left alone. Checked on a copy of the user's build-dist config.ini and on synthetic files.
- Checks: ctest playtest_config_tests (60 checks, + startup_sequence on / off / bad). Hidden run with SKATE3_TEST_BOOT=1
  --startup-sequence: ESRB screen (skate 3 logo, copyright, ESRB line) -> EA logo movie (8.94 s, ended) -> Press Start (title
  art, "Press Start to continue") -> accepted -> play; the pause menu stays shut after the accepting Start. Dev build without
  the flag: no boot. The playtest preset itself was not built here (only the default differs: #ifdef SKATE3_PLAYTEST_BUILD).
