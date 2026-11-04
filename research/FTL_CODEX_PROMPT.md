# Codex hand-off prompt: follow-the-leader missions and the early-career chain (2026-11-03)

Paste everything below the line into Codex.

---

**START HERE.** The primary brief is `research/FTL_SIGNUP_MANIFESTO.md` (full follow-mission, sign-up and auto
sign-up system, leader spawn and animation plan, bugs, parity list, done-means). Read it first, then this file for the
build / run / test details, then:
- `research/FTL_MISSIONS_GUIDE.md` - reusable guide; section 4 end screen, section 7 the auto sign-up chain table.
- `research/FTL_LEADER.md` - per-step evidence, addresses and verification logs for PCU Tour.
- `research/private/ftl/ftl_all.json` - all 7 FTL records parsed from the retail data.
- `research/private/ftl/objectives_shared_flow.txt` - every objectives_shared state / event handler with its Lua calls.
- Research scripts that regenerate those: `tools/mission_data/ftl_dump.py`, `tools/mission_data/stategraph_flow.py`,
  `tools/mission_data/autosignup_chain.py`.
- `HANDOFF.md` top checkpoints (after the MUST READ block) for the latest state.
Where this file and the manifesto disagree, the manifesto is newer and wins.


You are continuing the Skate 3 native C++ port in `G:\Skate 3 recomp\skate3-cpp-playtest` (branch `main`, Windows,
VS 2026). Goal: make PCU Tour (`ftl_univ_02`) and the early career chain behave exactly like retail Skate 3 (Xbox 360,
TU3), then reuse the same code for every follow-the-leader (FTL) mission.

## 0. Rules (read first, non-negotiable)

1. Read `CLAUDE.md` -> `AGENTS.md` -> `PROJECT_MEMORY.md`, then the **"MUST READ BEFORE ANY WORK"** block at the top of
   `HANDOFF.md` and the top checkpoints. Every change must be buildable from the user's own Skate 3 ISO or
   `default.xex` + the TU3 package: data comes from retail files (read at runtime, or produced by a script from
   `tools/prepare_game.py` / `tools/prepare_tu3.py` / `tools/mission_data/*`). No hand-made, copied or Rust-converted
   files without a retail-based generator. Prefer values from retail data over typed constants. Every new runtime input
   gets an entry in `tools/installer_manifest.json` (producer + status; PROVISIONAL if not yet retail-based). IDA /
   Rust references / captures are research aids only. Never ship or commit retail assets.
2. Never commit or push without the user's explicit permission. Never touch RPCS3. Preserve other streams' uncommitted
   work (the tree has a lot of it). Use one shared `HANDOFF.md`; add a checkpoint line at the top (after the MUST READ
   block) before you stop.
3. Label all evidence RECOVERED / INFERRED / PROVISIONAL with addresses / file offsets. Record details in
   `research/FTL_LEADER.md` (per-mission evidence) and `research/FTL_MISSIONS_GUIDE.md` (reusable guide, section 7 is
   the auto sign-up chain table). Read both fully before starting.
4. Test runs must never touch the user's real saves: always pass `--profile-dir <scratch copy>` and
   `--career-progress-save <scratch file>`. (An early automated run marked PCU Tour completed in the real
   `private/` career save; the user now tests on a save where it is NOT completed.)
5. Shell heredocs in this environment mangle backslashes (a `'\n'` char literal becomes a real newline): write edit
   scripts to files with the file tool, or check the result for `<<'` followed by a newline.

## 1. Build and run

- Build: `& "C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe" --build work/audio-focus-build --config Release --target skate3_deck_viewer -- /m /v:minimal`
  from PowerShell (Git Bash rewrites `/m` into a path). If `cmake --build` stalls at "Checking File Globs", build the
  vcxproj directly with MSBuild (`/t:Build /p:Configuration=Release /p:Platform=x64 /p:BuildProjectReferences=false`).
- Game data: `--game-data ../data/big` (that folder holds db.big, miscload.big, miscboot.big, shaders_final.big).
  The extracted game is also at `G:/Skate_3/data`.
- PCU Tour test run (hidden, scripted):
  `work\audio-focus-build\tools\deck_viewer\Release\skate3_deck_viewer.exe private/board-v4.s3deck private/University.skate --physical-skater --mission-inspect ftl_univ_02 --mission-bundle private/missions/University-auto.s3mission --menu-open 0 --hidden --mission-entry-input "20:up,60:accept,4950:accept" --script-input work/scoring-scripts/ftl_follow.txt --game-data ../data/big --frames 5300 --profile-dir <scratch> --career-progress-save <scratch>`
  - `--mission-entry-input "FRAME:up|accept|decline,..."` drives the sign-up and the end screen (accept = A, decline = B).
  - `--mission-follow-diag LAG` is a HOST stand-in follower (teleports the skater LAG s behind the leader every 2 s;
    occasionally blows up physics with "Nonfinite board body state" - just rerun). Omit it to test falling behind.
  - `--mission-shot-at FRAME PATH` (repeatable) captures screenshots; `--mission-complete-shot PATH` captures the
    challenge-complete message and `<name>-timer.png` at 5 s left on the follow countdown. Presented-frame timing
    varies between runs; the `MISSION_TIMER countdown started at presented frame N` log gives the real frame.
  - Interactive (user) run: same without `--hidden` / scripted inputs, plus `--no-vsync`.
- Useful log tags: `MISSION_ENTRY`, `MISSION_LEADER`, `MISSION_FOLLOW`, `MISSION_TIMER`, `MISSION_FAILED`,
  `MISSION_COMPLETE`, `MISSION_END_SCREEN`, `HUD_CENTRAL`, `MISSION_ENDPOINT`, `MISSION_TRAIL`, `CAREER_*`.
- Research tools: `work/ppc-listing-build/Release/skate3_ppc_listing.exe research/private/tu3/tu3-mapped.bin 82000000 <start> <end>`
  (TU3 disassembly); symbols `private/symbol-research/sk83_tu3-resolved-names.json`; Lua disassembly
  `private/mission-data/logic/bytecode/*.txt` (owner paths in `progression.json` / `logic-index.json`); APT movie
  bytecode `private/hud-data/actions/*.txt`, movie structure `private/hud-data/movies/*.json`; attribute field names by
  hash: `tools.asset_pipeline.vlt.hash64` in `G:/Skate 3 recomp/skate 3 recomp` (Bob Jenkins lookup8, EA seed);
  diagnostics `work/audio-focus-build/viewer/assets/Release/skate3_attrib_class_layout.exe ../data/big/db.big <class> [collection]`,
  `skate3_big_grep.exe <text> <archives...>`, `skate3_rx2_texture_dump.exe`; `tools/shader_math.py` translates retail shaders.

## 2. What already works (verified in this session; do not regress)

- Leader: Reda (`private/npcs/leaders/giovanni_reda.s3skater`, made by `tools/cas/convert_fingers.py --only giovanni_reda --out private/npcs/leaders`;
  the older non-finger `private/npcs/reda.s3skater` crashes the AI slot) rides the retail challenge AI lines read at
  runtime from `miscload.big` `data/content/aipaths/AIPATH_Challenge_ch_<id>.rx2` (`tools/deck_viewer/challenge_ai_lines.hpp`,
  chain head = path nobody feeds). Leader slot in `tools/deck_viewer/living_world_system.hpp` (`start_leader`,
  `reset_leader`, `leader_finished`, rubber band).
- Retail rubber band from `db.big` `ai_skater/default` (scale 0.125, 5..15 m, wipeout -1).
- Leader pops the exact recorded tricks: scorable IDs resolved through the TU3 table at 0x820862A8 read from
  `private/menu/tu3-mapped.bin` (`load_scorables` / `apply_scorables`); 24 trick nodes, all 10 pops exact.
- HUD: `hud2/hudobjective2` card, `hud2/huddistance` meter (red > 0.6 x max, TU3 0x826647E8), `hud2/hudcentral`
  "Challenge Complete!" / "Challenge Failed" (`assets/src/hud_central.cpp`), `hud2/hudtimer` 10 s countdown
  (`assets/src/hud_timer.cpp`; root kept visible; state 4 every whole-second change < 10 s, TU3 82663940).
- Too-far rule (RECOVERED, objectives_shared): no distance fail; when the leader enters FTLEndVolume the meter hides
  and a 10 s HUD countdown starts; expiry = Lose -> "Challenge Failed" -> `challengefailed_small` (A Retry, B Quit,
  X Change Difficulty). Win -> `endchallenge_small` "Stomped!" (A Continue, B Retry). `assets/src/end_challenge.cpp`;
  options from the objectives_shared Lua + TU3 825BC6A0 / 825BC700 / 825ECF80 / table 0x8221EB28.
- Retry restarts at the authored start (`MissionHost::restart`, accept-edge spawn tracks every accept).
- Follow trail ribbon (`tools/deck_viewer/follow_trail.hpp`, renderer ribbon pass) and the endpoint arrow
  (`indicator_spline.hpp`, authored GUID 0001AE2203E38707 + locator `ftl_univ_02_vi_01`), now shown for the whole challenge.
- Sign-up camera: `SignupCameraEnabled / SignupCameraLocation / SignupCameraDirection / SignupCameraFOV` (attrib-hash
  RECOVERED: A972EAEFC6C106B6, B4F74CB7A94FC13B, D94A3802549310F3, 9BAF23F097645AB2) packed in mission bundle
  **S3MIS013** (`tools/mission_data/prepare_district.py`, `missions/src/catalog.cpp`), held while the sign-up poster
  is open (main.cpp, after `viewer.set_gameplay_camera(cam);frame_camera=cam;`). Screenshot-verified for PCU Tour.
- Test bundle: `private/missions/University-auto.s3mission` = S3MIS013 generated by
  `python -B tools/mission_data/prepare_district.py --catalog private/mission-data-endpoint --out private/missions/University-auto.s3mission`
  (output must be under `private/`). The default `private/missions/University.s3mission` is still S3MIS011 (no
  endpoint / camera / auto sign-up); regenerate it with the same command into the default path once verified.

## 3. Bugs the user found in the latest interactive test (fix these first)

### 3.1 Get Your Trick On does NOT auto sign-up after PCU Tour (user save: PCU Tour NOT completed)

Retail (user Xenia captures): after PCU Tour's end screen -> A Continue, the **Get Your Trick On** sign-up poster opens
immediately with its own sign-up camera (clock tower view); same after Get Your Trick On -> **This Is How We Do It**,
and after that -> **Shingo's Turn** ("following Reda to the Chan Center", Stay within 150.0 ft). The player is moved to
the next sign-up (it is 14 m / 67 m away).

RECOVERED data path: completion script `progression_stategraph/ftl_univ_02/initial/stateenter` (Lua `5f246000...`):
`ChallengeStatus.ActivateChallenge("photo_univ_08", false)`, `Actions.ActivateAction("photo_univ_8_complete")`,
sets `CompletedFirstFTL = true`, `SignUp.SetAutoSignUp("photo_univ_08")`, `ChangeState("complete")`.

Current implementation (check each link, add logs):
- `prepare_district.py` keeps `SignUp.SetAutoSignUp` operations (verify with the bundle report
  `private/missions/University-auto.json`: `ftl_univ_02 -> photo_univ_08`).
- `missions/src/catalog.cpp` accepts the method; `missions/src/progression.cpp` `apply()` stores `auto_signup_`;
  `CareerProgression::take_auto_signup()`.
- Completion actions only fire inside `CareerProgression::complete()` when the action id is in `actions_` and not in
  `fired_` and its mission is completed. **Suspects:** (a) the `ftl_univ_02_complete` action is not in `actions_` for
  the user's save (career_start activates it; a save restored from SKATER.P / career-progress may lack it or already
  have it in `fired_`); (b) `complete()` returned false (mission not `available`); (c) the end screen's Continue path
  (`main.cpp` block `if(menu&&menu->end_challenge_active())` -> `take_auto_signup()` -> `teleport_to` -> `map_signup`)
  never ran, or `teleport_to` threw ("Invalid or locked map mission entry") because `photo_univ_08` is not
  `available` / `start` missing / freeplay; (d) the user ran the default bundle (S3MIS011) instead of
  `University-auto.s3mission` - make the default bundle S3MIS013 once fixed; (e) the pending auto sign-up is not
  persisted across a save/load (it is session state only).
- Also persist the pending auto sign-up in the career snapshot (retail keeps it until consumed) and consume it the way
  retail does. Find the native: Lua binding for `SignUp.SetAutoSignUp` (search symbols for `ModuleSignUp` /
  `SetAutoSignUp`) and the code that opens the poster afterwards (`cChallengeSignUpManager` 82D522F8..82D53F70,
  `FrontEndState_SignUpPoster` OnLeave 82608F58, `Lua::ModuleFrontEnd::OpenSignUpPoster` 82854570). Recover: when it
  fires (right after Continue? after the end-screen outro? on next free-skate frame?), whether it teleports (to the
  global `Location` / `MapStartLocation` locator?) and how the camera blends.
- Verify with a scratch career where PCU Tour is not completed (build it from a copy of the user's
  `private/profile` + a `career-progress.s3host` without `ftl_univ_02` in `completed`/`fired`; a brand-new empty
  profile runs the start-of-game flow instead). Expected log: `MISSION_ENTRY auto sign-up photo_univ_08 (SignUp.SetAutoSignUp)`
  and a screenshot of the Get Your Trick On poster from its sign-up camera (compare with the user's capture: poster
  "Get Your Trick On / Own it: Trick Off The Banked Ledge", clock tower on the right).

### 3.2 Reda spawns in the wrong place

User (retail): at PCU Tour's start **Reda is ahead of the player on the route**. Port: Reda starts at the chain head =
serial 11 node 0 (310.04, 74.09, -440.23), 0.94 m from the player's authored start `ftl_univ_02_startlocator_01`
(310.058, 74.117, -439.29) - i.e. side by side. Serial 11 is a 3 s, 9-node near-stationary roll-in; serial 2 starts at
(299.19, 74.09, -434.69).
Investigate (do not guess an offset):
- Which path / node the retail challenge AI spawns on: `cChallengeAIManager` / competitors (`ChallengeAIManager` in
  the Skate 2 rewrite `crates/skate2-core/src/challenge/ai.rs` as a map; S3 symbols `Sk8::Challenge::cChallengeAIManager`,
  `AISkaterManager`, `PathManager`), the AIPathID filter used (class 1, challenge type 6, index 2, serial?), any
  "start path" / respawn locator in the challenge local or global data (`Competitors` = 0x3FAA, global spawn records
  `Hash_555C505A36C3353A` = tGlobalSpawnCharacterInfo with locator `ftl_univ_02_challengelocator_01` (294.64, 74.12,
  -432.60) for the sign-up host), and whether the leader starts at serial 2 (skipping the serial 11 roll-in) or at a
  later node / a time offset. The countdown Lua `h_1194EBF421D1AC5E` (`3f374581...`) has "Anywhere restart reset player
  location" / Teleport / SessionMarker calls - read it fully; `AI.*` natives in objectives_shared scripts may place the AI.
- Also check the countdown: retail shows a countdown (CountdownDelay 1.5 s, local data) before Reda starts riding;
  confirm whether the leader waits at his spawn until the countdown ends.

### 3.3 Endpoint arrow is rotated 90 degrees (flat on the ground, wrong compass direction)

The arrow geometry comes from the retail spline (47 cubic segments, RW4 record 0x00EB0021 in
`visual_indicators_sk82.rx2`) placed by the locator matrix of `ftl_univ_02_vi_01` (translation (170.958, 66.938,
-178.542), X axis ~(-0.707, 0, -0.707), Z ~(0.707, 0, -0.707)). User: it must turn 90 degrees about the vertical axis.
Likely an axis-convention error in how the spline's local frame is mapped (spline local X/Z vs the locator's
Ri/Up/At rows, row vs column major, or which column is the forward). Recover the native path: `AddLocationIndicator`
0x82D4F0B0 copies the matrix, `Spline::InitFromSplineHeader` 0x827B0490, `SplineIndicator::SetLocalToWorldMatrix`
0x827B14E0, `SplineIndicator::Update` 0x827B1B70; compare with how other locator matrices are used in the port
(`docs/rendering/COORDINATES.md`). Fix the transform, not a hard-coded 90 degree rotation, and verify by screenshot.

## 4. Other open work (after the bugs)

1. Auto sign-up chain completeness (table in `research/FTL_MISSIONS_GUIDE.md` section 7): export the Skate School
   tutorial handlers (event `initial/hudcomplete`: tut_sksc_01->02->06->03->04), the conditional resolvers
   (`tut_sksc_basic/prompt_skateschool_exit/hudyes` Lua `ea49d844...` keyed on CompletedFirstFTL / CompletedFirstPhoto /
   CompletedFirstFilm / CompletedSecondFTL / ... flags; `public_school/prompt_school_exit/hudyes` Lua `032f8d8b...`),
   and the `Completed*` career flags they read (set by the completion scripts: `SETTABLE` on the career table).
   The next states `trigger_baton_pass` (film_univ_05 -> Shingo NIS) and `trigger_reda_leave` (ftl_univ_03) are NIS
   presentations - recover and port or label PROVISIONAL.
2. Sign-up poster description is truncated (PCU Tour poster shows only "Now that you are back on your board,"):
   check the `challenge_signup` movie text field / line breaking against the user's capture (full text "Now that you
   are back on your board, follow Reda around to get a feel for the area.").
3. Sign-up camera: confirm FOV convention (vertical vs horizontal degrees) and whether retail blends into / out of it;
   the port cuts. Also: is the sign-up host character (Reda standing at the challenge locator) shown in retail? Not
   spawned by the port.
4. Leader animation: grinds (bs_50_50, bs_nosegrind, bs_5_o, fs_crook), ground grab gnd_bsgrab, fspowerslide, fsrevert
   have no AI clip path; serial 10's 31 off-board samples (flags 0x08) are not routed to off-board locomotion.
   Recover from `PathController` (GenerateTrickIntents 8246A2E0, CheckForImpendingTrick 824691A0) rather than inventing.
5. Leader end volume: the port uses the leader's route end as the FTLEndVolume entry proxy (PROVISIONAL); use a real
   volume test against the bundled `FTLEndVolume` box.
6. Reset point for ResetAILinesOnBail / SessionMarker (PROVISIONAL: start of the current link).
7. End screen: retail pauses the game / locks presentation behind it (`Pause.EnablePauseMenuAndBackpack`,
   `Progression.LockForPresentation`); the port keeps running. Win speech, FE sounds `challenge_success`,
   `FE_SOUND_RESULTS_SCREEN`, the timer tick (event 0xA2855FF0ABBBE111) and `Audio.PlayGenCentralMsge` are not played.
8. Change Difficulty option is only logged (difficulty screen not ported). Hold time of the central message (3 s) is
   PROVISIONAL.
9. Other FTL missions: `ftl_univ_01` (single chain), `ftl_univ_03` Shingo's Turn (1 off-chain path, 2 branch tables,
   150 ft limit), `ftl_indu_01` (4 heads), `ftl_indu_02` (12 branch tables), `ftl_dwtn_01` (21 paths, 7 heads) need
   branch tables (tAIPathData branch destinations) and per-competitor selection; each mission's own VisualIndicators,
   HostCharacter / leader model (convert with convert_fingers.py), sign-up camera and auto sign-up.
10. Regenerate the default `private/missions/University.s3mission` (S3MIS013) when the above is verified, keep
    `tools/installer_manifest.json` entries current (mission bundle producer; vitextures.rx2; tu3-mapped.bin used_by).

## 5. Key file map

- `viewer/examples/mission_host.hpp` - MissionHost: accept/restart, completion latch, follow countdown, failures,
  auto sign-up, HUD models, sign-up camera access (`definition().signup_camera`).
- `viewer/examples/pause_menu_host.hpp` - loads/updates/renders the retail HUD/FE movies (hudcentral, hudtimer,
  endchallenge_small, challengefailed_small, objective, distance) and the APT texture table.
- `tools/deck_viewer/main.cpp` - search `==== missions ====`: leader lifecycle (accept edge), telemetry, rubber band,
  trail/arrow submit, end-screen input, auto sign-up, sign-up camera, diagnostics.
- `tools/deck_viewer/challenge_ai_lines.hpp`, `living_world_system.hpp`, `follow_trail.hpp`, `indicator_spline.hpp`.
- `assets/src/hud_central.cpp`, `hud_timer.cpp`, `end_challenge.cpp`, `rx2_ui_textures.cpp` (`decode_rx2_texture`).
- `missions/src/catalog.cpp`, `progression.cpp`, `objective_runtime.cpp`; `missions/include/skate3/missions/runtime.hpp`.
- `tools/mission_data/prepare_district.py` (bundle writer, S3MIS013), `tools/mission_data/export.py` (retail export).
- `renderer/src/vk_renderer.cpp` ribbon pass, `renderer/shaders/ribbon.vert/.frag`.

## 6. Done means

PCU Tour from a not-yet-completed career: sign-up poster from its authored camera -> accept -> Reda starts ahead of the
player exactly as retail -> arrow at the end correctly oriented and visible all challenge -> follow -> "Challenge
Complete!" -> "Stomped!" A Continue -> Get Your Trick On poster opens automatically from its camera (and the chain
continues to This Is How We Do It and Shingo's Turn). Screenshots for each step, logs, evidence labels in research,
a HANDOFF checkpoint, no commit.
