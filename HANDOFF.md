LIVING WORLD BUG PASS (2026-11-12, Claude side session, branch `living-world`, worktree `..\skate3-living-world`; user: "all of
living world is extremely buggy: peds get stuck, collision sometimes doesnt work, the zombie cheat is really buggy with its pathing,
the animation of the peds skaters is really broken they like snap animations ... aim to get this done as accurate to TU3, use ida
if needed ... headless"). NOT merged, NOT pushed. The branch CONTAINS `cheat-codes` (merge 4cf950b: the zombie cheat only exists
there), so merging `living-world` into main brings the cheat codes with it; merge `cheat-codes` first or accept both.
Test build `.TESTING BUILDS\builds\living-world`, launcher `.TESTING BUILDS\living-world.bat` (living world on, save copy in the
build's test-data, muted). Full write-up with every address: research/LIVING_WORLD.md "Bug pass 2026-11-12". Research reports and
hand-over note in the session notes folder: `lw-fix-ped-locomotion.md`, `lw-fix-nav-zombie.md`, `lw-fix-collision.md`,
`living-world-bugpass.md`.
- MEASURED BEFORE (University spawn, 7200 ticks standing): 43% of all pedestrian walking time was walking in place, at every
  navmesh tile border (the tiles end 0.2..0.35 m apart; a walker in the gap was put back every update), others stood behind them
  for up to 90 s; a foot pop on every walk-cycle wrap; AI skaters turned 43 / 21 degrees in one tick at each ollie's take-off /
  landing, jumped 21 cm at every push stroke, and all three rode ONE recording a second apart; no collision body for vehicles or AI
  skaters; pedestrian contacts were placed round and gated by the BOARD (a ragdoll or a walker away from it touched nobody).
- FIXES (all in tools/deck_viewer unless named):
  - `living_world_nav.hpp`: bridge quads over the tile gaps (University 1419), `connected()` for the per-step test.
  - `living_world_locomotion.hpp` (new): TU3's IntentGen (82E29D98, 82E2A500, 82E2ABF8; rotate-to-target 4.25 deg a tick, 1 deg
    dead zone) and the locomotion states of MotionGraph_Pedestrian.xml (start / stop / turn clips, branch windows, blend times),
    with the clips, windows and speed rows read from db.big `livingworld_entity_animation` at run time (default / female / bum /
    zombie). `living_world.hpp`: open cycles play over frames / fps, crossfades keep the clip being left playing, channel layers.
  - `living_world_system.hpp`: retarget only when the navigation is done, the follower's turn-in-place rule, GeneralNavModifier
    from the asm (5.04 m, 6 s prediction, Stop / Oncoming -10 degrees: the 2026-10-31 notes' 4 m / 2 s / 51 degrees were wrong),
    ZombieFollow 826A9250 (zombie animation set + ZombieChannel layer, target and replan rules, walk within 15 m, run beyond),
    AI skaters rooted in the recorded skater frame, one path per recording (824586E0), push clips INTO -> CYC1 -> CYC2.
  - Collisions: `src/deck_lab.cpp` + `include/skate3/deck_lab.hpp` `ExternalBox` / `set_external_shapes` (box bodies);
    vehicles are group 8 boxes of the model's bounds (`DebugViewer::extra_actor_bind_bounds`, viewer/), AI skaters a body
    (group 5) and a board (group 4) capsule; main.cpp hands the population the skater's own body once it is 1.5 m from the board;
    a pedestrian contact staggers under a 3.0 m/s closing speed and knocks down above it (no 1 m/s gate).
  - HOST kept / added, each labelled in the code: the 6 s stuck safety net (TU3 has none; it has physics contacts), walking
    round a standing obstacle, the cycle's start phase by leg matching, the 0.25 s zombie path throttle, AI skaters as capsules.
- MEASURED AFTER: the same 7200-tick run: 0.6% of walking time stuck (two 5 s spans), 0 long stands, the safety net never fired;
  pedestrian pose snaps 1131 -> 19 (all the stock evaluator's block-boundary key in a stand-turn clip), AI skater snaps 483 -> 26
  (all inside pop clips, no root turns); 0.15 ms an update. Zombie (`SKATE3_LW_DIAG=zombie=1`): 21 zombies run at a skater pushing
  away and walk the last 15 m (mean distance 41.7 m -> 8.0 m), mill round a standing one; screenshot checked (arms layer over
  walking legs). A parked test car (`car_ahead=14`) is hit at 4.4 m/s: RidingIdle.Bumped, the board comes back off its side.
  DownTown: 3905 bridges, 0.9% stuck, and its cars no longer step 6 m sideways at the road 215 -> 86 join (they merge).
- CHECKS: fresh full Release build of the final tree in `.TESTING BUILDS\builds\living-world` (`cmake --build <build> --config
  Release`, /W4 /WX clean) and `ctest -C Release --parallel 8`: 178 / 178, including the new `living_world_navmesh` and
  `living_world_locomotion_stock`. (The first ctest of the branch failed `long_paths_runtime_opens` on two plain opens in the merged
  cheat-codes code, viewer/examples/pause_menu_host.hpp add_unlocked_skater: now skate3::io.) Hidden runs: the test build's
  `skate3_deck_viewer.exe`, University and DownTown, `--script-input ... --script-live`, logs in the session scratch `runs\final-*.log`.
  build-main, build-vulkan-debug and the playtest were not touched.
- NOT DONE / OPEN: AI skaters are still played-back lines (no physics, no bails, they ride on when hit); Light arm hits and the
  pedestrian world body; vehicle collision meshes (box only); the NavRig's corner rule; which animation set an entity uses comes
  from the recipe name. Not played by a person: everything above is from hidden scripted runs and their logs.
- SHARED CODE TOUCHED (merge care): `src/deck_lab.cpp` / `include/skate3/deck_lab.hpp` (set_external_capsules is now an inline
  wrapper of set_external_shapes), `viewer/src/debug_viewer.cpp` + header (one accessor), `tools/deck_viewer/main.cpp` (the living
  world block: `lw_at` / `lw_velocity`, `lw_shape_owners` replaces `lw_capsule_peds`, the clip probes after the bank loads, the
  `LIVING_WORLD tick` trace line), `tools/deck_viewer/CMakeLists.txt` (+ skate3_living_world_tests).

EDIT SKATER PHOTO OFF SCREEN (2026-11-11 / 12, Claude side session, branch `cas-photo-offscreen`; playtest 654014 bug: "when Edit
Skater finishes, the game briefly flashes the skater photo on screen. Retail never shows it"). MERGED into main as b9ed530
(user 2026-11-12: "merge and clean up your branch and folder"; rebased onto 69a775b first as d2250e2 + 83d2875), NOT pushed. Branch,
worktree `..\skate3-cas-photo-offscreen`, test build `.TESTING BUILDS\builds\cas-photo-offscreen`, launcher
`.TESTING BUILDS\cas-photo-offscreen.bat` and the scratch run folder `..\skate3-cas-offscreen-run` removed.
- Cause: the port drew TU3's Edit Skaters card photo as frames of the window: after Finish, 3 pose-hold frames with the photo camera /
  pose, the photo frame itself (grey clear colour + teal background + skater), and 1 more frame with the photo camera were presented
  (research/CAS_SKATER_PHOTO.md 4 "When" was HOST). TU3 renders into RenderMan +664 and reads that texture back (827E2738
  PhotoEffects::AllocateTargetImageData, 827E2C48 TextureHelper::Extract, render thread 8278E960): never the screen.
- Fix: `VulkanRenderer::draw_offscreen(params, size, capture)` (renderer/src/vk_renderer.cpp): the photo's own colour + depth (+ the
  scene's MSAA) images at the internal image's size (the size the photo was captured at), swapped in for the scene pass of that one
  draw; no swapchain acquire / blit / present, no semaphores; read back, then the images are released. Bloom / FE blur / park post /
  UI forced off (as the photo frame already had them). DebugViewer: `PhotoFrame::done` (the off-screen image; one shot) replaces
  request_capture for the photo, and `set_presentation_held(bool)` (frames update but draw / present nothing). main.cpp "skater photo":
  held while `job.step > 0` and until Edit Skater leaves the set, so the window keeps the last Edit Skater frame until the loading
  screen. Same crop (460, 0, 360, 720 of 1280 x 720) and bilinear 128 x 256 as before.
- HOST diagnostic `SKATE3_PRESENT_DUMP=<folder>[,<frames>]` (debug_viewer.cpp): every presented frame read back, each viewer's last
  <frames> written as scene<n>_presented<k>.png when it finishes; held / off-screen frames are logged.
- Checked: hidden muted runs from a scratch run folder (`..\skate3-cas-offscreen-run`: private\cas + profile copied, the rest junctions /
  hard links), Team > Edit Skater > Back > Yes, `--frames 400 --screenshot`, retail big folder as --game-data. Baseline = build-main
  (654014's exe) presents 265 frames in the set, the fix 260 (the 5 photo frames are gone). 806 dumped presented frames vs the
  off-screen photo frame: closest mean |d| 25.9, 0 % of pixels within 2; photo clear colour 71.9 % of the photo frame, <= 1.7 % of any
  presented frame; last presented CAS frame = the "Are you finished" dialog, next = loading screen. Off-screen photo frame = the
  baseline's presented one exactly (max 0); saved photo and TeamData slot 1 bytes (131,072 at SKATER.P byte 570139) byte-identical to
  the baseline's; arrival logs `CAS_PHOTO shown from the profile's TeamData slot 1`, card shows it; validation 0.
  Sheet research/private/cas_skater_photo/offscreen_2026-11-11.png. Release build clean; ctest 168/168 (-j 1). Repeated with the launcher's arguments (no --game-data) and --validation
  (VK_LAYER_KHRONOS_validation): validation_messages 0 in all 6 scenes, photo and photo frame byte-identical to the run above.
- Not tried by hand: a visible window (the user's playtest is where the flash showed; the hidden run's presented-frame dump is the
  evidence). A non-16:9 window still stretches TU3's 1280 x 720 frame (unchanged, logged): the target keeps the internal image's size.
- Rebase (onto 9c32e5a, then 69a775b): replay-camera-menu reuses the viewer's `photo_params` as the Replay Editor's per-frame look (presented), so
  only a frame with a PhotoFrame set goes off screen (`photo_frame && photo_params`); draw_offscreen also clears ice_postfx /
  scene_overlay; the present dump creates its folder through skate3::io (long_paths_runtime_opens, 83d2875).
  On 9c32e5a: the hidden Finish run again (5 frames held, photo off screen, slot 1 saved, byte-identical to 654014's, and shown;
  no presented frame near the photo frame; validation 0) and a hidden Replay Editor run (`--menu-input 300:replay`, --validation):
  every frame presented, 0 held, validation 0. On 69a775b: Release build clean, ctest 175 / 175 (-j 1); the merge b9ed530 adds
  only main's d967918 docs to that tree.

PARK SETUP PICTURES (2026-11-11, Claude side session, branch `park-setup-pictures` off main d2b340c, worktree
`..\skate3-park-setup-pictures`, build `.TESTING BUILDS\builds\park-setup-pictures`, launcher `.TESTING BUILDS\park-setup-pictures.bat`;
playtest-654014 bug: Create > skate.Park > New Park opens on Lot Zen Plaza / Template Zen Plaza - Empty with an empty picture box).
MERGED into main (69a775b) on the user's "merge and clean up your branch and folder", NOT pushed; rebased onto 56a2a61 first
(over long-paths, trick-analyzer, challenge-map-panel). Branch, worktree, test build, launcher, the scratch playtest copies
(M:\S3T\park-setup, park-setup-aside) and the IDA copy sk83_tu3-parksetup.i64 removed (dumps kept in symbols\parksetup).
Write-up with addresses and R / I / P labels: research/PARK_SETUP_PICTURES.md.
- Not a playtest data gap: the dev tree (main) shows the same empty box. The port read the pictures from the converted
  work/retail-ui/authored/source/images/skatepark (16 base pictures from fedynamic.big); the DLC lots' pictures are in their packs
  (Zen Plaza: play_00000000.big; Downtown Night Park, Back Lot Park: creator_00000000.big). The DLC lots join once park_db (db.big
  + DLC vaults) is set, and Zen Plaza sorts first. `--menu-screen ParkSetup` opens before that (base lots only): use the crossbar.
- TU3 (R): ParkSetup_GetSelectedThumbnail 825B4638 = "fe\source\images\skatepark\" + the template's Hash_6327D79EE89200D8
  (825D2CC0); one picture, the template's. ImageRenderer_Load 825A5D08 -> FEImageRenderer::AddTexture 825E1B50 ->
  FETextureData::Load 825E37F0 loads "data\" + name + ".rx2" through the asset manager (FilenameToAssetID + cAssetLoader::LoadAsset),
  i.e. from whichever mounted archive holds it (base bigs + the DLC packs under dlcbig:; I: the lookup covers every mounted archive).
- Port: pause_menu_host.hpp load_park_setup_pictures reads data/fe/source/images/skatepark/*.rx2 from the retail big/fedynamic.big
  (find_cas_game_file) and then each DLC pack (find_dlc_bigs, the first holding a name wins) when the screen is built; fe_image()
  falls back to the lower-cased name. The converted skatepark folder is no longer read. installer_manifest entry, RETAIL_DIRECT
  item marked done, PAUSE_SUBMENUS line.
- Checked: playtest-layout copy outside the repo (M:\S3T\park-setup, copied from build-dist 654014, its converted skatepark folder
  moved out, this branch's exe): `PARK_SETUP pictures: 16 from private\game-data\big/fedynamic.big`, 2 from play, 4 from creator,
  all 14 templates `loaded`; a hidden muted run through every lot and template (`--menu-open 1 --menu-input "150:right,180:right,
  210:down,230:down,260:select,330:select,..."` + `--mission-shot-at`): every lot shows its template's picture
  (research/private/park_setup_pictures/sheet_2026-11-11.png; the before shots beside it). Dev tree: the same 16 + 2 + 4. Problem
  lines 10 before / 10 after, SHUTDOWN clean, 0 validation messages. Fresh Release build of
  `.TESTING BUILDS\builds\park-setup-pictures` clean (0 errors, no new warnings in pause_menu_host.hpp); ctest -j 1 168/168.
  After the rebase onto a1ce141 (main = that + a HANDOFF line): Release build clean, ctest -j 1 175/175, the lot sweep repeated in
  the playtest copy with the rebased exe: the same 16 + 2 + 4 pictures, 14 shots identical, 10 problem lines, SHUTDOWN clean.
- Playtest: ships nothing new (fedynamic.big and the 9 DLC packs are already in _internal\private\game-data); it may drop
  _internal\work\retail-ui\authored\source\images\skatepark (16 files, 0.8 MB). build-dist not touched.
- Not done: no TU3 capture of this screen to compare (the match is by file name + archive).

CHALLENGE MAP PANEL + TEXT WRAP (2026-11-11, Claude side session, branch `challenge-map-panel` off main d2b340c, worktree
`..\skate3-challenge-map-panel`, build `.TESTING BUILDS\builds\challenge-map-panel`, launcher `.TESTING BUILDS\challenge-map-panel.bat`;
user's playtest-654014 report: Campus Entrance shows the title and one description line, no photo; "descriptions don't word-wrap").
MERGED into main 6aee3c9 on the user's "merge and clean up your branch and folder" (2026-11-12), NOT pushed: rebased onto 9c32e5a,
Release build clean, ctest 174/174 serial, hidden Campus Entrance run identical; the merge picked up trick-analyzer (b3de588), and
the merged tree built clean with ctest 175/175 serial. Branch, worktree, test build, launcher and the IDA copy sk83_tu3-cmpanel.i64
removed (dumps kept: research/private/tu3/symbols/cmpanel). Write-up with addresses and R / I / P labels: research/CHALLENGE_MAP_PANEL.md.
- TU3 (R): challenge_info's map mode asks CIC (82640380) for the current listing node's image and description; for an fe_locations
  row the handler (82648108) returns the db.big field 786A2D24F475342B (e.g. `fe\source\images\locations\campus_entrance`, default
  `...\locked`), loaded by FETextureData::Load (825E37F0) as `data\<name>.rx2`: big/fedynamic.big (44 photos) or a DLC pack's own
  `DLC_location_*`. The movie places the description 10 below the photo and the next section 26 * maxscroll + 10 below it.
  The FE text builder (82CA14D0) wraps multiline fields at the whole box width, maxscroll = the line count (-> mnMaxScroll), and
  the draw (82CA2118) shows every line (no clip to the field height). HasHelper (826485A0) is true only for map_filter /
  map_listing rows: challenge and location rows have no map helper box.
- Port: assets/src/challenge_map.cpp (CIC RefreshData / IsImageEnabled / GetImage / IsDescriptionEnabled / GetDescription as TU3;
  `challenge_map_location_image` reads db.big at run time); viewer/examples/pause_menu_host.hpp (`map_photo`: data/<name>.rx2 from
  fedynamic.big then the DLC packs, decoded into UI slots that `prepare_map_images` reserves per photo size before the UI upload;
  `location_image` from db.big + DLC vaults); tools/deck_viewer/main.cpp (calls prepare_map_images); viewer/examples/mission_host.hpp
  (no helper on challenge / location rows: was the category helper / the location description, HOST); assets/src/apt_renderer.cpp
  (wrap on multiline at the full box width, no vertical clip, maxscroll = line count). installer_manifest entry (retail-direct).
- Checked: Release build clean; ctest 169/169 serial (new `challenge_map_panel`: image names from db.big, the University helper
  breaks exactly as the user's retail capture of 2026-10-28, Campus Entrance over 4 lines, every glyph drawn, maxscroll = lines);
  hidden muted runs (0 validation messages, SHUTDOWN clean): Campus Entrance, Aletown, 2nd & Navy, Maloof Money Cup 2010 NYC (DLC
  photo), University helper box (pixel-identical to main), a challenge's details (full description + objective, was one line);
  Game Settings and Trick Guide pixel-identical to build-main. Sheet + shots: research/private/challenge-map-panel-2026-11-11.
- Not done / open: TU3's single-line "none" box truncation and a multiline field's textWidth = box width (not ported); no retail
  capture of this panel to pixel-compare (the 4-line Campus wrap matches the user's description). The playtest exe in build-dist
  renders the trick guide differently from build-main (its folder's config), so build-main is the "before" in the sheet.

TRICK ANALYZER (2026-11-11, Claude side session "Bug work", branch `trick-analyzer` off main d2b340c; playtest 654014 bug: "trick
analyzer is really wrong": no flip for stance, no stick line). MERGED into main as b3de588 on the user's "merge and clean up your
branch and folder" (2026-11-12; rebased onto 9c32e5a first, build clean, ctest 174/174 serial), NOT pushed; the branch, worktree
..\skate3-trick-analyzer, test build and launcher .TESTING BUILDS\trick-analyzer.bat removed. Write-up with the TU3
addresses and R / I / P labels: research/TRICK_ANALYZER.md; IDB copy `research/private/tu3/symbols/sk83_tu3-trickanalyzer2.i64`
(the first copy broke: IDA internal error 1228; moved to the session scratchpad), dumps `trickanalyzer1..23/`; run evidence
`research/private/trick_analyzer/`.
- 2026-11-12, user on the first build: "the line shows up now but its so delayed, in the normal game it draws the line as about as
  quick as you do it, look for the exact value in tu3". Found: TU3 presents every vblank (XBox2GraphicsMan::Init 8280A200:
  refresh 60, PresentationInterval 1 -> InitPresentParameters 82A7A6B0 -> Direct3D_CreateDevice) and runs one 1/60 sim tick per
  presented frame without catch-up (18 TU3Trace recordings, 116,721 ticks); the HUD's Apt list is drawn once per frame
  (825D4E50 passes, AptRenderElement::Render 82E852D0 level mask). So 82669A08 runs once per tick: one more quad every 2 ticks
  (was every 4 on a 30 fps guess). Same run: trick at 166, trail complete at 175 (was 184); strip
  research/private/trick_analyzer/analyzer_rate_2026-11-12.png.
- TU3: GameInputManager (+112) keeps the dead-zoned right stick history (200, Y negated, 826962D8) and 16 right-stick match slots
  (pattern, tick) while On Screen Help +0x9F is on; cMsgTrickBegun (0x714CAED3, GenerateScoringMessages 82DF0878, one per begun
  scorable) -> 82693EA0: the first slot whose pattern maps (GestureTrickMapping, any group, normal or mirrored name) to the trick
  gives the trail 82694260 (2 ticks after the match back in time, 5-tap mean, stops on the 5th still sample / 200); SetTrick
  8266B560 = quad list x*50 -+ 2, y*50, the art of scoring_trick TrickButtonInputs[0], isRegular = is_regular_stance XOR
  started_switched (+0x9E / record +0xB3; fakie does not flip). TrickAnalyzerHUD 82669A08 draws one more quad every second
  rendered frame (= every second tick) in the movie's `trickanalyzer` custom control, colour db.big player_tool_colours.trick_analyzer_user_gesture
  (248, 148, 28), then SetScreenState 3 shows the art; 181 ticks after the trick (or at the next right-stick match) it clears.
  Grabs / manuals / grinds never match a gesture (nothing changes for them).
- Port: assets trick_analyzer.{hpp,cpp} (TrickAnalyzerInput + trick_analyzer_quads), TrickAnalyzerHud rewritten (data,
  component, custom_control draw; the placeholder hiding is gone), GestureInput::samples(), graph_skater TickOutput
  right_stick_sample / right_stick_matches / regular_stance, scoring ScoreEvent::switched, pause_menu_host trick_analyzer_input /
  _begun / _tick (the old trick_analyzed, which showed any published trick's art at once with !--camera-goofy, is removed),
  main.cpp per tick input -> scoring trick_begun -> HUD tick. Test aids: --trick-analyzer-trace, --natural-stance regular|goofy,
  --record-only T1,T2 (with --record); --on-screen-help now wins over the save's settings (the profile used to overwrite it).
  Scripts tools/deck_viewer/scripts/trick_analyzer.txt (normal) and trick_analyzer_switch.txt (180, fakie, switch).
- Checked: new ctest trick_analyzer_tests (quads, trail start / clamps / add order / still stop / cap, slots, append, clears,
  db.big colour). Hidden muted runs (University, scratch save copy, --record --record-only): regular normal = heelflip art
  mirrored, goofy normal = kickflip, regular switch (after B_SWITCH) = kickflip, goofy switch = heelflip mirrored; in all four
  the art arrow and the orange trail point the same way (sheet research/private/trick_analyzer/analyzer_stances_2026-11-11.png);
  the clear at tick 347 (= 166 + 181) empties the circle; every run SHUTDOWN clean, 0 validation messages.
  Fresh Release build of `.TESTING BUILDS\builds\trick-analyzer` clean; ctest 169/169 (-j 1; main's 168 + trick_analyzer_tests).
- INFERRED / not done: quads drawn as (0,1,2)(0,2,3); the trail starts when the scorable begins (15 ticks after the Kickflip
  gesture in the runs; TU3's order, not checked against a trace); 826941B8's second
  condition and the handler's place in the frame not traced; the art still comes from private/menu/analyzer.txt (RETAIL_DIRECT
  list); not compared with a TU3 capture.

LONG FOLDER PATHS (2026-11-11, Claude side session, branch `long-paths` off main d2b340c; playtester bug: the game breaks when
the playtest folder sits deep, e.g. Downloads\...\..., so the README told testers to unzip to C:\Games). MERGED into main as
3ffe2d2 on the user's "merge and clean up your branch and folder" (2026-11-12; rebased onto d8d72b1 first), NOT pushed; the
branch, worktree ..\skate3-long-paths, test build, launcher .TESTING BUILDS\long-paths.bat and the test folder M:\S3LP removed.
Write-up, test layout and the launch.bat / README changes for the next playtest: research/LONG_PATHS.md. HOST only (no TU3
behaviour: the Xbox game opens game:\ paths; nothing here changes what is read).
- Cause: Windows' 260-character MAX_PATH. The playtest's deepest files are 173 characters below its root (installation state
  graphs; DLC packs 97; work\retail-ui), so any root over ~87 characters loses files; MSVC streams / std::filesystem pass paths
  through unchanged and relative opens are joined to the working directory first. LongPathsEnabled (registry) + a longPathAware
  manifest would lift it, but testers can't be asked to set the registry.
- Fix: platform/include/skate3/io/long_path.hpp (header-only skate3::io: long_path(p) = absolute "\\?\" / "\\?\UNC\" form;
  ifstream / ofstream / fstream, directory_iterator / recursive_directory_iterator and the disk-touching std::filesystem calls
  applying it at the open). All 71 source files compiled into skate3_deck_viewer / skate3_controller_config were rewritten mechanically
  (tools/long_paths/long_paths_check.cpp --fix: same arguments, include added); CreateFileW / MoveFileExW / _fsopen sites wrap
  long_path by hand; listings whose paths are kept or logged rebuild them as <folder> / filename (logs unchanged). longPathAware
  manifest (tools/long_paths/long_path_aware.manifest) merged into both exes. Root CMakeLists (+ viewer/, animation/,
  tools/feature_viewer/ standalone) adds platform/include. AGENTS.md: open files through skate3::io.
- New tests: long_path_io (wrappers on a > 300-character temp chain, absolute and cwd-relative, + MoveFileExW / CreateFileW; the
  plain std call fails there) and long_paths_runtime_opens (skate3_long_paths_check <repo>: fails on plain opens in shipped code).
  MERGE NOTE: after merging branches that add std::ifstream / std::filesystem opens, run
  `"<build>\Release\skate3_long_paths_check.exe" <repo> --fix` (Win32 / fopen calls are only reported: wrap by hand); on a
  conflict in a rewritten line take the other branch's line and re-run --fix.
- Evidence (hidden, muted, scratch copies; root 183 characters via M:\S3LP\deep\...\Skate3Native-playtest, a junction to
  M:\S3LP\pt = copy of M:\S3T\slim with game-data junctioned read-only; deepest file 356): main d2b340c exits after 7 s
  ("work/retail-ui not found", "The game closed with an error"). Branch, with the manifest's longPathAware stripped (this PC has
  LongPathsEnabled = 1, so the stripped copy behaves like a tester's PC; main has no entry either): University, Danny Way's
  Hawaiian Dream DLC world, Edit Skater (Team > Edit Skater > Back > Yes: CAS thumbs + set, CAS_PHOTO saved, SKATER.P written
  x2 into the deep profile) and --living-world all SHUTDOWN clean, validation 0, logs identical to the same runs from the
  10-character root except the lines that print the root; main from the short root = branch from the short root (same problem
  lines). Access times: 61 files over 260 characters read in three runs (deepest 303, ActionGraph_OnBoard.stategraph), plus the
  Vulkan pipeline cache saved through MoveFileExW each run. slim's game-data unchanged (62 files, no writes).
  Fresh Release build clean (no warnings); ctest 170/170 (-j 1; main had 168). After the rebase onto d8d72b1 (--fix rewrote the
  opens main had added since, incl. trick_guide.cpp and marquee_skater.hpp): build clean, ctest 173/173 (-j 1), deep University
  (identical to the short-path run) and deep Edit Skater + save re-checked; the merged tree is that tested tree (0 diff).
- Not done (user / coordinator, at the next playtest refresh): the playtest's launch.bat (only in build-dist) needs the "\\?\"
  installation check and the warning moved from 60 to 226 characters (both edits spelled out in research/LONG_PATHS.md; a copy
  of the changed file: long-paths-playtest-launch.bat in the 2026-11-11 side-session notes folder; the exe itself must start
  under 260 characters on a PC without long paths, so the root can be at most 226); README step 1 / HOW_TO_ADD_GAME_DATA text in
  research/LONG_PATHS.md. Not covered: research tools, tests, skate3_lab, the standalone collision / startup viewers (startup
  movie ffmpeg child), physics demo, the rexglue shader-dump shim.

TELEPORT / RESPAWN LANDS STANDING (2026-11-11, Claude side session, branch `teleport-respawn` off main d2b340c, worktree
`..\skate3-teleport-respawn`, build `.TESTING BUILDS\builds\teleport-respawn`, launcher `.TESTING BUILDS\teleport-respawn.bat`; bugs
from playtest 654014: Go To Marker sometimes explodes the skater or walks it forward; Challenge Map locations / walk-in teleports
explode or bail it). MERGED into main as 4bba4ad at the user's request ("merge it", 2026-11-12, rebased onto f369201), NOT pushed; branch,
worktree, test build and launcher removed on the user's "Yes, clean up" (junctions unlinked first). Write-up with every TU3 address and R / I / P label: research/TELEPORT_RESPAWN.md.
- TU3: every arrival (marker, map location, walk-in, bail recovery) is AdjustSpawnPosition -> Actor::Teleport -> Teleporting 702 ->
  TeleportPlayerNow 82DB8998; inside it, after the board reset: 82BE3508 (board offset, SkeletonIK::Reset 82BED780), ResetSystems
  82DB92D0 (the Reckoning re-seeded from the NEW board: +1200 = its Z at 82DB9348), ProcessData on this tick's AnimOut,
  UpdateGroundSkateboard -> ResetSkeleton in state 702 (no IK), SetPhysicsState(100) last; that tick's PostWipeoutCheck skips the
  post-physics IK on Processed2508 == 702 (82BD8508); line tests start after 1-Input (8275E6E8). TU3Trace 143423: nothing moves.
- Causes in the port (reproduced on d2b340c; the user's last_run.log of 654014 has 65 respawns: 30 off-board marker returns, 26 of
  them entered 500 at > 2 m/s, 19 walked / ran within 20 ticks, 3 bailed; 5 of 35 bail respawns bailed again):
  (1) the root used the graph tick's OLD reckoning heading (reset facing where it was going, swung up to 115 deg on tick 2: COM
  25..40 m/s -> bail / explosion); (2) drive frame 0 kept this tick's board offset; (3) foot IK ran on the teleport tick (pre and
  post solve), kept its old history and its old-place line tests (feet at 14..92 m/s); (4) a return from walking dropped the
  off-board target before 702 (no standing reset: sprinted off with the walk velocity); (5) the district's own fe: Challenge Map rows
  and the walk-in teleports used the HOST drop (+1 m, no 702: kick-out bail).
- Fixed (tools/deck_viewer/main.cpp, graph_skater.*, viewer/examples/mission_host.hpp): GraphSkater::reset_reckoning (ResetSystems'
  reckoning part), drive frame 0 re-mapped / offset cleared, `teleport_drives_702` / `teleport_post_ik_702` /
  `teleport_restart_line_tests`, FootIkState reset in teleport_player_state, finish_manual_reset not on the reply's input, fe: rows
  give their matrix, `location_teleport(m, on_board)` (walk-ins on board; other-world walk-ins via `--spawn-teleport`).
  HOST diagnostics: `--teleport-trace`, `--location-test TICK:ID[:1]`.
- PROVISIONAL: 82D8C8F0's one ground-orientation step at the reset is not run (up = J); the S2 P7 manual target stays (HOST).
- Checked (hidden scripted runs, University + DownTown / Industrial / MegaPark arrivals, Easy, the playtest config + a save copy,
  `--teleport-trace`; harness in the session scratchpad, classifier: bail within 3 s, COM > 4 / part > 12 m/s / spread > 1.3 m,
  hips > 0.5 m from the 500 entry, root-vs-deck yaw jump > 30 deg): fixed build 98 respawn teleports, 0 failures, from 100 (39,
  9 of them < 0.5 s after a landing), 200 (6), 201 (4), 403 grind (5), 500 walking (16), 300 mid-bail (17: 11 on-board mark, 6
  off-board mark) + 10 bail auto-respawns + 9 location / walk-in arrivals. Baseline (d2b340c + the trace) on the same lines: every
  off-board return while running bailed (COM 33 m/s, root snap 115 deg), every mid-bail / ledge-line return exploded (COM 8..10
  m/s, parts 35..38 m/s, root snap 81..85 deg). The wipeout_bad_landing line no longer bails on current main (it grinds the
  ledge); the real bails use a script `boost` in the air. ctest 168 / 168 (`-j 1`; cas_material_tests once lost a temp file to
  another session's run and passed alone). Riding scripts without a teleport (ride_ollie_kickflip,
  trick_tour, grind_ledge, offboard_walk_remount, powerslide, wallride): baseline vs fixed 6 / 6 identical.
- Rebased onto main f369201 for the merge (code a9059e8; only HANDOFF.md conflicted): Release build of every target clean,
  ctest 171 / 171 (`-j 1`), 8 teleport re-checks on that exe clean (from 500, 200, 403, 300 to on- and off-board marks, a bail
  auto-respawn, a Challenge Map location and an on-board location arrival).
- Test build `.TESTING BUILDS\builds\teleport-respawn` (exe = the rebased a9059e8), launcher `.TESTING BUILDS\teleport-respawn.bat`
  (--mute-audio, a copy of the playtest save + config.ini in builds\teleport-respawn\test-data).

TRICK GUIDE DEMONSTRATION (2026-11-11, Claude side session, branch `trick-guide` off main d2b340c, worktree `..\skate3-trick-guide`,
build `.TESTING BUILDS\builds\trick-guide`, launcher `.TESTING BUILDS\trick-guide.bat`; playtest 654014 bug "trick guide is
completely wrong": the port showed only the menu). Write-up with every TU3 address and R / I / H labels: research/TRICK_GUIDE.md.
MERGED into main as 568385c on the user's "looks good merge it" (rebased onto 4888e48 first: Release build clean, ctest 171 / 171
serial, hidden travel / grind-name / sky reruns; the merged tree is that tree), NOT pushed. Branch, worktree, test build and launcher removed on
"Yes, clean up" (the worktree folder moved to the session scratchpad; the IDB copy research/private/tu3/symbols/sk83_tu3-trickguide.i64,
its dumps and research/private/trick_guide/*.png screenshots are kept).
- TU3: FrontEndState_TrickGuide (FE 14; OnEnter 82618A40, OnUpdate_CC 82619A20, SetNewTrickName 82619D38) sends
  NISManager::EnableTrickGuide / SetTrickGuideAnim (8285F598 / 8285F628) to the SceneManager, which plays the "ViewScene"
  (hash 0x7F298808) at the origin: the player's skater on the clip scene.big data/scene/trickguide/<anim>1.abin (db.big
  scoring_trick Hash_3B71EA27D53D7C4F), the ICE camera take of ice_000.bin numbered by trickbook_camera_tracks
  (Hash_3D3A79F16DCB54BB), on the loose-world stage DIST_TrickGuide (miscload.big). TIME_SCALE 75 % on tracks 0 / 1 / 3 (I: the
  scene's speed), FREEZE_CMD 9 TrickGuideLoop (8267F168) sets the scene time to 0 near the take's end. Backing out pops to
  the crossbar.
- Port: assets/trick_guide.{hpp,cpp} (stage, ICE take decode with TU3's 148-element table, camera spaces / avatars,
  TIME_SCALE, loop; tests/trick_guide_tests.cpp), TrickGuideScreen reads its menu + clip + camera from db.big at run time
  (private/menu/trickguide.txt only without db.big) and sends the demo like OnUpdate_CC (60 ms), pause_menu_host.hpp
  (take_trick_guide_enter / open_trick_guide / trick_guide_closed, the crossbar kept and re-blurred on return),
  main.cpp (TrickGuideState, `--trick-guide-scene`, travel to `private/TrickGuide.skate` = the stage read from miscload.big
  and back via leave_scene / picker_transform, the clip on the CAS-scene pose path with TRAJECTORY as the roots' parent, the
  ICE camera), debug_viewer.cpp (stem TrickGuide like CreateSkater, render location trick_guide), retail_world.cpp (a model's
  own sky.default material takes the location's skyAnchor instead of dereferencing a missing parameter: the crash on the
  stage), cas_bank.hpp (clip with trajectory). Diagnostic: SKATE3_UNBUFFERED=1 flushes every log line (a crash keeps the log).
- H difference: the port travels to the stage (a load each way, as Edit Skater's set); TU3 keeps the world loaded.
- Checked (hidden, muted, scratch save): Release build of the final tree clean (the new test /W4 /WX); ctest 169/169 serial (-j 1; main has 168 + trick_guide_tests); University -> Start > Learn >
  Trick Guide -> stage (fs_noseblunt on track 1: nose on the stage's ledge) -> Flip Tricks > Ollie / Kickflip / Heelflip
  (track 0) -> Grab Tricks > BS Grab (track 3, on the quarter pipe) -> Terminology (track 19 wide shot) -> back x2 ->
  University at the saved spot (FREEPLAY_RESTORE picker-return) with the crossbar on Career > Learn, blurred; validation 0.
  Screenshots research/private/trick_guide/*.png. The launcher was run (hidden) through the travel.
- Not done (research/TRICK_GUIDE.md 7): the world staying loaded, the loading tag, the character probe 0xACA07C1F37518686,
  DUTCH roll, depth of field, the demo flag sub_82743FC0; no retail footage to compare framing / timing.
- 2026-11-12 follow-up (user, on the test build: "using code names instead of language files" / "also no skybox??"):
  - Names: grind collections carry keys like GRIND_BS_50_50 (no ID_ prefix) that the retail english table holds ("BS 50-50");
    the port's FE localizes only ID_ keys, so TrickGuideScreen::shown resolves the others and passes literal text. Global rule unchanged.
  - Sky: the stage's sky.default dome (University's dome at 0.29 scale) was drawn as plain geometry past the far plane (white) and
    the native path rejected its material (unused detail binding). trick_guide::load_set makes it a sky (family 40, position + uv,
    no collision); retail_world.cpp gives a model's own sky anchor 0 (a LooseWorldPresEntity stays at its authored place; the world's
    SkyPresEntity takes the location's 165) and skips the detail check for sky_defaultPS. Log line NATIVE_SKY per sky material.
    H: the dome follows the camera's x / z like the world sky (< 4 % parallax). research/TRICK_GUIDE.md 5.
  - Checked: Release build clean, ctest 169/169 (-j 1, trick_guide_tests now checks the dome); hidden runs: grinds read "BS 50-50",
    blue sky with the skyline on entry / Terminology, University's own sky still anchor 165, the round trip unchanged.

FREE PLAY CHARACTERS (2026-11-11 / 12, Claude side session, branch `freeplay-characters`, worktree `..\skate3-freeplay-characters`,
build `.TESTING BUILDS\builds\freeplay-characters`, launcher `.TESTING BUILDS\freeplay-characters.bat` (--all-skaters, a copy of the
playtest's save); playtest 654014 bug "freeplay characters are really broken" (Cuz's head a spike), then the user's retail shots of
Benny Fairfax / Chris Haslam / Dan Drehobl / Terry Kennedy ("youve made terry kenedy white"; "were doing this": read each pro's
materials and board from marquee.big at run time). MERGED into main as ad81ada on the user's "Merge it" (rebased onto 106b456 first:
Release build clean, ctest 170 / 170 serial, hidden picker swap rerun; the merged tree is that tree), NOT pushed. Branch, worktree,
test build and launcher removed on the user's "Remove them" (junctions unlinked first; main's private / work / research\private /
src\generated intact). Kept: research/private/freeplay_characters (the before / after sheets and shots), the IDA copy
research/private/tu3/symbols/sk83_tu3-fpchars.i64 + fpchars/ + fpchars_dump.py (deletable) and the runtime cache private/cas/marquee
(rebuilt on demand). Write-up: research/FREEPLAY_CHARACTERS.md.
- Shader include (done at the merge): main's src/generated/character_native.glsl regenerated with the tools/installer_manifest.json
  command (16 programs: + defaulthair, defaulthair_ropa, defaultcharacter_ropa, defaultcharacter_light; strict superset, byte-identical
  to the branch's tested copy; pre-merge copy in the session scratchpad). private/character-native-programs.json (shared) already
  listed the 16 (unchanged by the regeneration). Other builds pick the new programs up on their next build; no Edit Skater part (base
  or DLC) uses the 4 new effects. The playtest needs a rebuilt exe (the user's call; build-dist untouched).
- 1) Face (R): 27 of the 35 pros_f bundles have no Face / Offset_Jaw joint, so 27 face joints were stored as roots and fell on the
  physics skater (picker spike, gameplay "beak"). TU3 SkaterPresEntity::InitSkinning 82782178 -> Sk8::RemapBones 827A53A0 binds
  every RX2 bone by NAME to the presentation hierarchy (SkaterPresentationDB, InitAnimation 82787EA8; posed whole by 8278CBA0 /
  PoseWithMatMult 828CF000). Fix: helpers::presentation_skin_parents (presentation_helpers.hpp) + main.cpp presentation_skeleton()
  (log SKIN_ANCESTRY). IDA copy sk83_tu3-fpchars.i64, dumps research/private/tu3/symbols/fpchars/.
- 2) Materials and boards: the native shader took a pro's textures from the default skater's slot maps by name (grey jeans, white
  shoes, his skin) and he held the stock board: Drifty's 0b5e024 code is in main, but its inputs (npcs/native-inputs, npcs/boards,
  from his converter scripts on his PC) never reached this PC or the team pack. Now tools/deck_viewer/marquee_skater.hpp builds
  every Free Play skater from marquee.big at run time as Edit Skater builds the player: recipe data/content/recipe/marquee/<r>.xml
  (parse_cas_db), each part's LOD 0 RX2 + textures, build_cas_part_material per part, compose_cas_skater; his SkateBoard part ->
  his own S3SKTR09 weighted board (7 bodies, RX2 blends, stock physics settings). Runtime cache private/cas/marquee/<r>.* (key:
  marquee.big path / size / time, builder version), ~140 ms per skater, main.cpp marquee_character() swaps the pros_f argument for
  it; the converted bundle plays only if marquee.big / the bank inputs are missing (log MARQUEE_SKATER). The picker enables any
  roster row with a marquee recipe (pause_menu_host.hpp): Lizard King, the Deerman, Dem Bones, Reda, Steak, the Skate Ambassador,
  Dr Pepper are now pickable when unlocked. read_cas_part_geometry gained hair_uv2 (default true = Edit Skater unchanged; marquee
  parts may lack the hair's TEXCOORD_1: the Deerman's head). P: modulate colours white; no CAS morphs on marquee parts.
- Checked: Release build (all targets) clean; ctest 169/169 (-j 1) incl. new marquee_skater_tests (all 41 roster recipes from the
  retail marquee.big: every part its own native bank and base colour, 41 boards on 7 bodies, S3SKTR09 round trip; 87,585 checks).
  Hidden muted sweep (scratch save copy): The Legend + all 41 roster skaters x picker + gameplay (University, fixed front camera):
  84 shots, every run SHUTDOWN clean, 0 validation messages; the user's four retail references match (clothes, shoes, skin, hair,
  decks; research/private/freeplay_characters/benny_haslam_drehobl_tk_2026-11-12.png). Sheets (left main d2b340c, right this
  branch): research/private/freeplay_characters/freeplay_characters_{picker,picker_head,game,game_head}.png; yesterday's face-only
  sheets face_fix_2026-11-11_*.png. 7 runs over the two days lost the GPU (VK_ERROR_DEVICE_LOST) at nvlddmkm event 153 times, also
  with none of this session's viewers running (shared GPU): rerun clean. Not tried: a visible window.
- 3) Picker scrolling + the seven new skaters (user: "i cant scroll without it freezing on every skater", "some skaters are missing
  like the dear man"): each rested highlight reloaded the whole set (~1 s frozen), and the picker's swap and Go Skate still required a
  converted pros_f/pros file, so the seven without one were listed but never shown or pickable. Now a rested row (30 frames, HOST
  value) is read on a worker (marquee_character, character_board, skater_material_maps, DebugViewer::load_character_swap = the load's
  own bundle reader) and swapped in place by DebugViewer::replace_character, which now also swaps the board; the menu never waits,
  a read for a row already left is dropped, the set reloads only for a skater the swap cannot take. Joints the live table lacks
  ride on their nearest posed presentation ancestor (ride_on_posed_ancestor). freeplay_row_model / freeplay_model_available name and
  test a row (file or marquee.big recipe) for the swap and Go Skate. Checked hidden (SKATE3_SCENE_INPUT): fast scroll = no reads,
  stop = one read (0.6-1.4 s on the worker) + 34-69 ms swap; Deerman / Busenitz / Dill / Steak / Andrew Reynolds / The Legend in
  place and the same as their reloaded sets; a dropped read; Career > Pause > Free Play > Deerman > Go Skate plays him on his board.
- Not done: Call Skater / living-world copies of the pros still use the converted pros_f bundles + the shared maps (default
  clothes) and the stored joint parents (face at the actor base): marquee_character() + presentation_skin_parents would fix them the
  same way (call-skater's area; shared note freeplay-characters.md). FACE blend-pose stream / facebinds poses not ported (faces at
  bind). pros_f is still read by Call Skater and the leaders (RETAIL_DIRECT.md "Character models" updated).

SPEED WOBBLE (2026-11-11, Claude side session, branch `speed-wobble` off main d2b340c, worktree `..\skate3-speed-wobble`, build
`.TESTING BUILDS\builds\speed-wobble`, launcher `.TESTING BUILDS\speed-wobble.bat`; playtest 654014 bug "speed wobble is off").
MERGED into main as bf06843 on the user's "Merge it" (rebased onto 8fb3158 first: Release build clean, ctest 169 / 169 serial,
a hidden muted 40 m/s ride bit for bit the pre-rebase one), NOT pushed. Branch, worktree, test build and launcher removed on
the user's "Remove them" (junctions unlinked first; main's private / work / research\private / src\generated intact). Kept:
research/private/speed-wobble (the speed_wobble_tu3 CTest's TU3 stretches + analysis scripts) and the IDA copy
research/private/tu3/symbols/sk83_tu3-speedwobble.i64 + speedwobble/ (deletable). Write-up: research/SPEED_WOBBLE.md.
- Result: the port's speed wobble already runs TU3's code path and values and matches TU3's recordings; NO behaviour change.
  TU3: SpeedWobble 82C0DBE8 via UpdateSpeedWobble 82C03638 inside PhysicsGround::UpdateSkateboard 82D38800 (SteeringTilt ->
  wobble -> truck targets 82C040F0). Easy start speed = 22 + 5 x truck tightness (Processed2760, the CAS record's Trucks
  slider) + 3 x crouch (COM height 0.5..0.9 m) on the SIGNED forward speed 2612 (fakie without the stance flip never wobbles);
  0.84 s amplitude ramp; 6 Hz near the start speed, ~4.3 Hz at 40 m/s; trucks get (sin x 0.3 x amp x 0.25 + steering) / 2.
  It feeds the trucks (physics + drawn axles) and the animation turn smoothing (SpeedWobbleTurnBlend, 82DEFF38); no camera /
  sound / wipeout reader (scan); it ends below the start speed or at the next PhysicsGround entry (82D376D0).
- Key fact: truck tightness. The TU3 recordings' save (%APPDATA%\skate3\...\ALIAS_SKATER\SKATER.P) and the user's playtest save
  both have 0.30 (start ~25.9 m/s crouched); private/profile has 0.70 (~27.9 m/s), which made 0.7-profile port runs look
  weaker than the recordings.
- Evidence: TU3 tu3-20261031-143423 rows 1470..1537 (41 m/s, after the 2468 bit-20 stance flip; before it 2612 < 0 and TU3
  shows no wobble) and tu3-20261101-193629 rows 1300..1422 (29.7 -> 27.2 m/s): the port's speed_wobble with k 0.30 predicts
  TU3's deck roll at correlation 0.982 / 0.886, 14.8 / 13.3 deg roll per unit tilt (k 0.70: 0.46 / 0.03). Hidden muted runs
  (scratch copy of the recording save, HOST boost on the same road): 40 m/s roll / yaw p-p 1.76 / 2.72 deg (TU3 1.65 / 2.86),
  period 14.0 ticks (TU3 14.5), roll p-p at 27.5 / 28 / 29 m/s 0.078 / 0.083 / 0.158 deg (TU3 0.065 / 0.097 / 0.139), the
  port's own displacement -> roll 0.989 at 2 ticks (TU3 model 3 ticks).
- Added: `--wobble-trace` (main.cpp: one WOBBLE line per ground tick: speed2612, com_h, threshold, time, amp, disp, tilt in /
  out, pcom_dy), ground_riding.hpp speed_wobble_threshold / time() / displacement() accessors and steer's optional traced
  input, graph_skater TickOutput ground diagnostics, CTest `speed_wobble_tu3` (skate3_ground_riding_tests --tu3-wobble: per-mode
  values, the physics_speed_wobble layout, both TU3 fits; private stretches research/private/speed-wobble/), README line.
- Open: PhysState_Skitching 82D4AC38 also runs the wobble (no skitching state in the port).
- Follow-up (user: "High-speed shimmy ... like the camera seems to shake too much"): the camera at speed, research/SPEED_WOBBLE.md
  "The camera at speed". Two sources, both TU3 code and run the same in the port: the wobble steering the board (camera yaw
  ~1.2 deg p-p at ~4.3 Hz at 40 m/s) and Iris::ShakeEffect's speed shake (82E05800 / caller 82DFEE80 / settings 8252EDD0, raw VMX
  checked: amplitude 0.3 -> 6 between ~10 and 26 m/s, x4 rotation; port at 40 m/s sways yaw / pitch ~6 deg and 40 cm within ~1 s).
  No port-vs-TU3 code difference found in the shake or the buzz path (TU3 subject = raw deck, compass blend 90 %/tick).
- 2026-11-12: the user meant the fast buzz. TU3Trace now records the camera (tu3_trace.ini cam_* watches, CameraMan+16 frame via
  `gm +4 * +8 * +A4 * +110 * +0 *`); the user's first ride (tu3-20261112-094126) only reached 22-27 m/s: there TU3's camera sways
  and jitters MORE than the port (yaw fast rms 0.58 vs 0.11 deg, roll +-1.5 deg vs 0). Port difference found, NOT changed: the
  drawn view (CameraRig::update) takes the orientation trackers, not the shaken frame.basis, so the shake's rotation / roll never
  reaches the picture (only its translation does). The buzz band (35-45 m/s) is still unmeasured in TU3.
- 2026-11-12, user: "i think the speed wobble is fine, but case were at higher res can we add a speed wobble config in the dev
  section of the config file". Added config.ini [dev] (HOST tuning, defaults = TU3, bit for bit unchanged at the defaults):
  `speed_wobble_strength = 1` (0..5: x the mode's amplitude multiplier and the SpeedWobble+36 the turn conditioner reads;
  GraphSkater::set_speed_wobble_tuning), `speed_wobble_start = 0` (-20..50 m/s on the mode's activation term) and
  `speed_camera_shake = 1` (0..5: x camera_shake/default AmplitudeMin / Max; landing impulse unscaled). Flags
  `--speed-wobble-strength / --speed-wobble-start / --speed-camera-shake`; CTest playtest_config_exposure covers the keys.
  Existing config.ini files don't get the lines (unset = TU3); new ones are written with them. Hidden 40 m/s rides with scratch
  configs: defaults bit for bit the earlier run; strength 0.5 halves the wobble; start +20 never starts it; camera shake 0 =
  `--no-camera-shake`. CORRECTION of the 2026-11-11 camera note: the board wobble does not reach the port's camera (camera
  yaw 1.51 / 1.52 / 1.53 deg p-p at wobble full / half / off; 1.17 deg with the shake off, wobble or not), so
  `speed_camera_shake` is the key that calms the camera (table in research/SPEED_WOBBLE.md "Tuning"). Release build of
  `.TESTING BUILDS\builds\speed-wobble` clean, ctest 169/169 serial; the test build's own test-data\config.ini got the three
  lines appended, speed-wobble.bat names them.
- WHERE IT STANDS: physics wobble DONE (matches TU3), user calls it fine; tuning knobs in [dev]. Open only if the user asks again:
  (1) a 35-45 m/s TU3 camera recording to measure the buzz, (2) whether to draw the shaken frame (TU3 does; makes the port
  rougher). Small extra: the port reads the .shk samples from private/stock/data/camera (byte-identical copies) instead of
  miscload.big at run time (a RETAIL_DIRECT item).
- Checked: fresh Release build of `.TESTING BUILDS\builds\speed-wobble` clean; ctest 169/169 serial (-j 1, speed_wobble_tu3
  included); hidden muted runs above (scratch profiles only). The launcher speed-wobble.bat (copies the playtest's SKATER.P,
  read only, so the skater keeps its 0.30 trucks; private/profile as fallback) was started by the user at 22:38 and ran
  clean (SHUTDOWN clean, 0 validation messages, CAS_RECORD trucks 0.3); no sustained fast ground riding in that session.
  The IDA copy research/private/tu3/symbols/sk83_tu3-speedwobble.i64 (+ speedwobble/ dumps) can be deleted with the branch.

GRIND FRICTION (2026-11-11 / 12, Claude side session, branch `grind-friction` off main d2b340c; playtest 654014 bug "grind
friction is wrong"). MERGED into main as dd88a97 on the user's "Feels right, merge" + "clean up your workspace and branch
too" (rebased onto 899d8d2 first: Release build clean, ctest 168 / 168 -j 1), NOT pushed; branch, worktree, test build and
launcher removed. Write-up with every TU3 address: research/GRIND_FRICTION.md; tools and results: research/grind_friction/.
- Finding: the port's grind friction already equals TU3 for ordinary grinds (caveman grinds: fixed, below). Read in the TU3 image: the friction op
  0x82D3FD88 (formula, -0.48, curb x1.9, material jump table 0x82D3FDF8: 2/13 1.7, 3 2.6, 4 0.6, 5 4, 6 5, else 1.3), the six
  family callers' strengths (boardslide / darkslide 55,55,60; 50-50 and 5-0 50,40,40; tipslide 60; backslash 70,80,80), their
  op lists, align / pin / coping / exit lean, the FrictionVsTime clock (PreUpdate 0x82D8A828), the surface material + curb test
  (0x82C216A0 / 0x82C21410), the exit test 0x82D40DA0, grind materials 0x82D89DC0 (all zero, Skateboard init 0x82C08C28) and
  Enter / Exit: all equal the port.
- Measured (hidden, muted, Easy): TU3 recordings fit a = g sin(slope) - F / 11.56 kg (board mass only). The port launched into
  TU3's own grind (182128 row 1300) slows by 0.85 m/s2 (TU3 0.87) with the same family switches on the same rows; a sweep of
  University rails / ledges (flat, 8-10 deg down and up, 50-50 / 5-0 / boardslide) matches that model within 0.04 m/s2.
  TU3's slow 5-0 that stops slowing (181930 row 3738) is the player's A press = user exit, which the port has.
- Added: `skate3_grind_tests` friction checks (data-free + the material table re-derived from the TU3 image, 4th argument),
  `--grind-friction-trace` (GRIND_FRICTION lines; the launcher turns it on), script command `TICK launch SPEED [HEADING]`.
- Checked: Release build clean, ctest 168/168 (-j 1), the rail1923_side178 script identical to build-main's exe for all 420
  ticks, the launcher hidden for 240 frames (clean shutdown, 0 validation messages).
- CAVEMAN GRINDS FIXED (2026-11-12, user: "when cavemanning its still wrong ... get back to it"): a caveman (BipedAir 501 ->
  PhysicsAir 200 -> grind) kept the released board's SkateboardFriction (0.36 / 0.36 / 0, LetGoOfSkateboard 0x82D75440) on every
  board volume through the grind: DeckLab's override outranks the zero grind triplets and only the 100 Enter's SetStandard
  0x82C03AF8 cleared it. TU3's material mode 0x82D89DC0 (GrindManager PreUpdate 0x82D8A9F8, every tick except state 300 /
  category 500) WRITES the grind triplets (82D89EA8) or the standard ones (82C090C0) on every volume, so the released material is
  gone from the first on-board tick. main.cpp `grind_materials` now does the same (clears the override, standard wheels in
  Standard, the off-board owner's slots back to standard); `--host-caveman-materials` = the old path. Caveman onto the University
  planter (offboard_air_mount.txt, --spawn 274.6,73.09,-451.3 --spawn-yaw 43): before OVERRIDE 0.36 in the 50-50, 4.67 -> 0 m/s in
  56 ticks and a bail (request 17); after 4.78 -> 0.38 m/s over 112 ticks (friction model + the planter's segments, as TU3's own
  grind there) and rolls off. Fix vs --host-caveman-materials, same exe: riding / grind scripts and the TU3 run-mount replays unchanged in state, off-board scripts differ by millimetres after the mount; Release build clean, ctest 168/168 (-j 1). research/GRIND_FRICTION.md section 6.
- Open: the approach / air phase and KnownAir lock-on give TU3 replays a different line and entry speed. Seen in passing: main.cpp's revert calls 82C040F0(0) "zero
  linear drag" and zeroes the board's linear drag, but TU3's 0x82C040F0 only filters the truck steer angles.

REPLAY EDITOR COLOUR EFFECTS + REPLAY SETTINGS DRAWN (2026-11-11 / 12, same side session, branch `replay-camera-menu`, on top of
f0be197; user: "Do this task here"). MERGED into main as 421f526 on the user's "ye merge and clean up your code workspace and
branch" (rebased onto 0e0287d first: Release build clean, ctest 168 / 168, a hidden smoke run of the Camera panel), NOT pushed;
branch, worktree, test build and launcher removed. research/REPLAY_EDITOR_SKATE_CREATE.md section 7 (addresses, labels);
the research agent's report: side-session notes `replay-colour-fx.md`.
- TU3: while ICELITE::EditorOn the post-effect set is 4414 (= park set 286's passes: bloom, visualfx, effect 8, full uber);
  ICELITEUserChannelBrightness / Contrast / Saturate::UpdateFrameEnd write the keyed values (interval *_OVERRIDE on) into post-fx
  block B, which SetParameters' ICE branch turns into the visualfx colour matrix (ApplyFX_NEW near / far, far saturate = the near
  one); Tint = a full-screen alpha quad 0x827FE770 in the scene before the post effects (under the UI); Green Screen (RenderMan
  +0x347AC): no bloom, default post branch, every non-skater entity skipped, opaque green quad first; Player / Skaters Visible
  (+0x347B4 / +0x347B0) skip the local / other skaters (predicate 0x827F9D40); defaults 0 / 1 / 1, never reset by the editor.
- Port: `FrameParams::ice_postfx`, `FrameParams::scene_overlay` + `overlay_pipeline` (clip-space quads at the end of the scene pass,
  no depth), `DebugViewer::set_replay_look` (one frame; colour rows from the stored post_fx/colour_matrix inputs + the keyed values;
  Green Screen; Player Visible incl. its shadow), `PauseMenuHost::replay_frame` (the take's values at the playhead), Replay Mode flags
  with TU3's defaults kept across sessions.
- P: the un-keyed inputs are post_fx/colour_matrix's (TU3's block A fill not traced) and the other ICE-branch constants stay set 286's.
  I: Green Screen hides the static world / sky; a hidden skater drops its shadow. M: Skaters Visible (no other skater is replayed),
  set bits 0x20 / 0x1000.
- Checks: Release build clean (build-5); hidden muted runs (Brightness +60, Contrast 2.0, Saturate +50, Tint R 250 A 100, Green
  Screen, Player Visible off) all SHUTDOWN clean / 0 validation, each visibly right (sheet `research/private/replay_camera_menu/
  fx_sheet.png`; menus untinted); ctest -j 1 168 / 168 (build-5).
- The editor's plain picture changes too: it now uses the set-286 passes (visualfx x1.414, motion blur, full uber) like TU3's 4414,
  not the fast uber.

REPLAY EDITOR MENUS = TU3's SKATE.CREATE EDITOR (2026-11-11, Claude side session, branch `replay-camera-menu` off main d2b340c,
worktree `..\skate3-replay-camera-menu`, build `.TESTING BUILDS\builds\replay-camera-menu`, launcher
`.TESTING BUILDS\replay-camera-menu.bat`; playtest-654014 bug: "the Replay Editor uses pre-patch menus"). MERGED into main as
421f526 with the colour-effects follow-up above (not pushed); branch, worktree, test build and launcher removed.
Write-up with addresses and R / I / H / M labels: research/REPLAY_EDITOR_SKATE_CREATE.md.
- TU3 has two editors. FE state 12 OnEnter 0x826102A8 loads screen 71 `replay2/replay_editor3` when `sub_82518AD0(.., "CCF0007")`
  (an unlocked DLC_PRODUCT unlockable = the Skate.Create pack's `data/unlocks/creator0_product00000000.unlock`), else 72
  `replay_editor2`; the help 0x82616AD0 74 `replay_help2` / 73. editor3 / help2 ship in the pack (`creator_00000000.big`), not in
  the base front end; the port always loaded editor2 (its comment said Replay3's movie was not in the data). The "Pro Edit Menu"
  is the no-DLC editor; the user's retail (with the pack) shows editor3's "Camera" panel.
- The CCF0007 branches change the whole editor: per-channel clips (Y cycles Camera / Speed / Shake / Brightness / Contrast /
  Saturate / Tint, 0x82612C28 case 4 + sub_82507FC8; Insert 0x825083E0 cuts the current channel only), the effects input
  0x82612328 (A Apply, X Create Key, B back without applying, tint rows), X = editor menu 0x82614F38 (offline: Replay Mode, Reset
  Current Channel, Reset Timeline), B = quit popup 0x82614E58, top-bar bands white off the Camera tab (DrawHardCuts 0x82508E08),
  the natives GetMode / GetModeText / GetModeSliderValue / tint getters (0x825AE070..0x825AE470).
- Port: `assets::dlc_unlock_granted` (cas_sources; LoadUnlocksFromFiles line parser shared with the CAS sources); PauseMenuHost
  picks editor3 / help2 with it and its movie loader reads a movie the base FE lacks straight from the DLC packs' .big at run time
  (no copy); `ReplayEditorScreen(.., skate_create)`: tab, colour channels in `replay::Take` (element ids / defaults from
  RegisterElements 0x82C8FAD8), marker functions and the top bar on the current channel, effects_key_create, editor_menu,
  quit_or_menu, reset_channels (0x82C7F728), apply_channel (0x82507438). Stock path unchanged. installer_manifest entry,
  PROJECT_MEMORY Replay Editor bullet, REPLAY_EDITOR.md / PAUSE_SUBMENUS.md corrected.
- I: "Create Key" key writes (ICELITE states 15 / 16 not decoded), colour elements linear and unquantised, reset = one default
  interval. H: CanSaveMedia false (rows Upload / Save / Photo absent, as offline without a saved profile). M: the colour effects
  and the Replay Mode toggles are stored but not drawn (render side not researched); FE sounds not played (as before).
- Checks: fresh Release build clean (`--parallel 4`, Idle); ctest -j 1: 167 / 168, `asset_loading` failed once ("Native unlock save
  fixture mismatch", native_unlock_save_tests.cpp: it writes fixed-name files in %TEMP%, while other sessions' ctest ran) and
  passed twice alone; nothing in it is touched by this branch; 14 hidden muted runs (University,
  `--menu-input` replay + rpad=, `--replay-trace`), all SHUTDOWN clean / 0 validation: Camera panel as the user's retail
  screenshot, Speed / Brightness / Tint panels, menu, Replay Settings, quit, help2 (`_DLC` text), a Speed cut leaving the Camera
  channel uncut, Speed 80 applied at the cursor, and the stock Pro Edit Menu with `SKATE3_DLC_DIR` = an empty folder. Shots +
  sheet: research/private/replay_camera_menu/ (also side-session notes `replay-camera-menu-shots.png`).
- The playtest folder already ships the pack (`_internal\private\game-data\dlc\E33EB431...`), so a rebuilt playtest gets editor3.
- Follow-ups: the colour-effect / Replay Mode rendering (TU3's visual-treatment side of BRIGHTNESS_* .. TINT_* *_OVERRIDE);
  the other CCF0007 callers outside the editor (research note section 6.4).

EDIT SKATER PART TABLE FROM THE .RECIPE (2026-11-11, Claude side session, branch `cas-stripes` off main d2b340c, worktree
`..\skate3-cas-stripes`, build `.TESTING BUILDS\builds\cas-stripes`, launcher `.TESTING BUILDS\cas-stripes.bat`; playtest 654014 bug:
Jackets item "Stripes", blank icon, plain white long-sleeve shirt). MERGED into main on the user's "Merge it" (rebased onto
61100c3 first), NOT pushed; branch, worktree, test build + launcher and the scratch run folder removed (PROJECT_MEMORY rule).
Write-up: research/CAS_PART_TABLE.md.
- Cause (R): the item is `windbreaker_closed_male` / `defaultShadingGroup1` (material type `pedestrian_low`), a stray third matvar
  in the cas_db .xml. TU3 never reads the .xml: CACPartDB::Initialize 0x82DDC668 reads the binary cas_db_*.recipe (schema ->
  CACDBStringContainer 0x82DDD6E8 -> part container Init_V6 0x82DDD178, 208-byte RawPartDataV6, CACPart::SetUp 0x82DDE1B8),
  whose table has no such part (4593 records vs 4595 .xml rows; _015: 5094 vs 5096; the other extra is `female_thin_head` /
  `lambert1`, never listed). "Stripes" is the retail text of ID_CAC_COMPONENT_TYPE_OUTERTORSO (the no-name fallback), not a
  pattern; no thumbnail exists for it; pedestrian_low has no CAS shading -> white.
- Port: `cac::PartDb::load_recipe` (create_skater.cpp) reads TU3's table: order (slot, then model / material descending, which
  GetRostralID / GetArmPartForTorso / PruneWearStyles / SortPartList ties depend on), the compiled values ("1" / "0" where the
  .xml says on / off / no) and the load-time part hacks sub_82DDD2F8 (heads / hairs without a hairline style -> "0"; the four
  Holborn tees' brand "es" -> "analog"; the After Dark Bloodshed deck's unlock -> dark clothing pack). `CasSources::part_recipe`
  holds the chosen .recipe; `CasSession::ensure_loaded` uses it (log `CAS_PARTS part database cas_db_xfd1ca62f_015.recipe: 5094
  parts`), the .xml rows only if it cannot be read; the .xml still supplies CasDb (models / LODs / textures).
- Also fixed: the "#Bryant" description (0x825FF160) tested the model id, TU3 tests the material id (CACPart +4).
- Other affected items: the two After Dark tees "Mucho" / "OGBC" (T-Shirts, male) showed blank icons with the .xml order (two
  IsDefaultWearStyle members per group; the first in TU3's order is the `DLC_` material, which has its icon). With TU3's table
  every grid part has its icon (test).
- PORT POLICY: a save / record.txt naming one of the two stray parts (older port builds listed the shirt; the dev tree's
  private/cas/record.txt does) takes the slot's default part (GetDefaultPartID) instead of an empty slot (no torso / arms).
- Checked: skate3_cas_dlc_tests new section (both .recipe files: order, exactly the two pedestrian_low extras, every value equal
  spellings / hacks aside, 0 grid parts without an icon; .xml rows: 1 base / 3 with DLC); hidden runs on a copy of the playtest
  save (scratch run folder `..\skate3-cas-stripes-run`): Jackets 16 -> 15 entries, entry 13 "Stripes"/blank/white -> "Wind" with
  icon and texture; record.txt with the shirt -> default tank top; every run SHUTDOWN clean, 0 validation messages. Sheet:
  research/private/cas_stripes/compare_2026-11-11.png. Fresh Release build of `.TESTING BUILDS\builds\cas-stripes` (all
  targets, --parallel 4, idle priority) clean; ctest -j 1: 168/168 passed. Launcher smoke run (hidden, muted): game data found
  from its run folder, save copy from the playtest, Jackets 15 entries, SHUTDOWN clean.
- Visible change: list order inside Merchandise grids follows TU3's table (e.g. Jackets now starts with the Track Jacket).
  Open (I): SortPartList's eastl::quick_sort tie order on long lists is still std::stable_sort here.

FREE PLAY PICKER BACK -> PAUSE MENU (2026-11-11, Claude side session, branch `freeplay-back` off main d2b340c, worktree
`..\skate3-freeplay-back`, build `.TESTING BUILDS\builds\freeplay-back`, launcher `.TESTING BUILDS\freeplay-back.bat`; playtest 654014
bug: "exiting freeplay menu should take you to the pause screen"). MERGED into main at the user's request ("that works merge it into main"; 61100c3), NOT pushed; branch, worktree, test build
(with its save copy) and launcher removed on "Yes, clean up". Write-up with addresses: research/FREEPLAY_BACK.md.
- TU3 (RECOVERED): the Free Play row (StartHub row dispatch 8261BC30, mode 200) sends Flow message 82 (the CAC flow state loads the
  DIST_CreateSakter set as a sub-state over the paused world) and PushState(62) over the crossbar (state 7). B in the picker
  (8264DF18 key 3) plays 0x4CC8B818 and sends Flow message 140 -> 827064D8: PopState(62), fade to black, unload the set and the
  previewed skater, fade in, exit. The crossbar re-enters (ExecutePopState 82D09F90 -> UpdateOnEnter -> OnEnter 8261ACA8, which keeps
  its tab / row): same world and skater, paused, pause menu on the Free Play row.
- Port before: B in the set reopened the crossbar there; on the return the reused host's prepare_mode closed it and the
  `--menu-open 1` toggle was refused during its outro -> live gameplay, no pause menu (and no B sound).
- Change: assets/src/challenge_map.cpp PauseFrontEnd: a picker opened for the set (open_spawn_picker) closes on B without reopening
  the crossbar over the set; the return's `--menu-open 1` then opens it over the world, on the same tab / row (reused host model).
  B queues 0x4CC8B818 on both picker routes (a hash cue: PauseMenuHost plays only named FE_SOUND_* cues, so it is silent until the
  FE sound work maps hashes, as StartHub's level-2 B already is). PauseFrontEnd / PauseMenuHost::in_crossbar(); freeskate_options_authored_ui checks the
  set route (B -> no crossbar over the set -> arrival toggle -> crossbar on SoloFreeskate).
- Checked: Release build clean; hidden muted runs (scratch save copies, SKATE3_SCENE_INPUT career/ picker/ freeplay/ scripts):
  Career Start > Free Play > B -> `FE push crossbar` on arrival, Career > Main, Free Play row, no sim ticks; Free Play mode (after Go
  Skate) Start > Free Play > B -> Free Play > Main, Free Play row; set X > B > B -> pause menu. Every scene SHUTDOWN clean, 0 validation.
  Before / after sheet + logs: research/private/freeplay-back-2026-11-11/compare.png. ctest 168/168 (-j 1, Release, fresh build of
  `.TESTING BUILDS\builds\freeplay-back`); freeskate_options_authored_ui prints FSO_SET_BACK ok.
- HOST gaps kept: the port reloads the map (TU3 never unloads it); the return restores the root only (no velocity), respawn camera
  instead of TU3's saved one; the port's loading screen instead of TU3's 0.04 / frame fade + 60-frame hold. Not touched: A (Go Skate),
  X, Call Skater's B (`call-skater`), the picker heads (`freeplay-characters`). Seen in passing: `sound_crossbar_leave` is 0x83ADA44B
  but its comment and TU3's crossbar OnLeave 8261B000 give 0x83AD974B.

KNOWN ISSUE, NOT TO FIX NOW: BEAN PLANT LEDGE POPS (2026-11-11, Claude coordinator; user, testing 654014: "bean plant
ledge pops dont work ... not a issue to fix right now just something to keep in mind").
- Retail reference (RPCS3 capture, 3 s): research/private/retail-clips/beanplant-ledge-pop-rpcs3.mp4 (+ -frames.png).
  The skater ollies onto a low ledge, does a Bean Plant (footplant) on it and pops off far higher than an ollie, up over
  the rooftops (HUD: Bean Plant 82, "Over: Line" gap). In the native build that launch does not happen.
- Not investigated. Related: the pop search (branch pop-hunt, research only, research/FLAT_GROUND_POPS.md on that branch).

TEAM PACK SCHEMA 2 (2026-11-11, Claude coordinator; user: "is the shared build inputs still good" -> no (f3970f3, 2 Nov) ->
"Yes, update it"). Commits 4b62e5d, 1f1aff8, 509d0f4 (main, not pushed). docs/TEAM_SETUP.md describes it.
- tools/private_build_bundle.py: schema 2 (the importer refuses schema 1). Exports what current main reads: the retail
  files unchanged under private/game-data (big/{db,miscboot,miscload,scene,shaders_final,fedynamic}.big, content/worldDIST_*,
  proxy*_100_Proxy, createacharacter, livingworld, marquee, missions, parkassets, worlddmo .big, content/global_locators +
  world, anim/cac_edit_*.abin, the DLC packs via --dlc as dlc/<hash>/*.big), src/generated (+ world/shadow_native.json),
  the private runtime set from the slim playtest trace (living-world roads and the peds' .lod2 models included) and
  private/third-party/lua-5.1.5 (required). Dropped: --map, University.skate and other maps, retail-sky, s3frames, CAS
  clips / set map / thumbnails, parks, startup audio, deck / ollie profiles. MAKE_PACK.cmd passes the Xenia DLC folder.
- scripts/Build-Viewer.ps1: SKATE3_BUILD_MISSIONS=ON when the Lua source is there (a clean BUILD_VIEWER build failed:
  FreePlaySession::saved_unlocks is inside #if SKATE3_HAS_MISSIONS but used outside it, main.cpp ~1863: the deck viewer
  does NOT compile with missions off; not fixed), SKATE3_STOCK_ASSET_ROOT / SKATE3_SCORING_DB from the imported data.
- scripts/Run-Viewer.ps1 (VIEW_SKATER): University by name when private/game-data has worldDIST_University.big (no
  .skate needed); passes --game-data private/game-data/big. Without --game-data the viewer looked in ../data (no dropper,
  no park templates, no world objects) and CRASHED loading the Zen DLC world (log stops after NATIVE_DMO materials;
  not investigated).
- Pack: private\sharing\skate3-build-inputs-509d0f4.zip (schema 2, 2320 files, 3.77 GB; game-data 62 files = the playtest's). Drafts 4b62e5d / 1f1aff8 deleted; the old f3970f3 pack is still there. Teammates need main pushed (new importer, BUILD_VIEWER / VIEW_SKATER) before importing it with --replace.
- Checked from a clean detached checkout OUTSIDE Native build (M:\S3PK\skate3, removed after): import 2320 inputs OK,
  BUILD_VIEWER.cmd build clean, ctest 133/133 (the other suites need research/private files the pack doesn't carry);
  hidden muted runs with VIEW_SKATER's arguments (University, Edit Skater Finish -> CAS_PHOTO saved / shown, DownTown
  living world, Danny Way + Zen DLC worlds, park editor): every run SHUTDOWN clean, the same problem lines as the
  playtest's runs of each scenario (0 new).
- Found on the way: the dev tree has the pedestrians' low-detail models (livingworld/peds/*.lod2.s3skater), 6 more AI
  skaters (ai_skater_04..09) and more vehicles (mongo_patrol_01, reda_car, suv_01 / 02, ...) that the playtest never shipped (its living world came from an older hand-picked set).

PLAYTEST BUILD 654014 (2026-11-11, Claude coordinator; user: "lets build the new playtest with stuff thats currently in main
now"): build-dist\Skate3Native-playtest refreshed in place, NOT zipped.
- _internal\skate3_deck_viewer.exe = build-main 9715d3b (cas-skater-photo merged; md5 0b331f0b8378, was 00cde9621556 = 236133);
  Release build clean, ctest 168/168 (-j 1).
- Data: + _internal\private\game-data\big\fedynamic.big (retail, 28.7 MB, from skate 3 data\game\data\big): the card
  photo's background and the CAS part thumbnails now read it. - _internal\private\menu\cas\thumbs (2099 converted .rx2,
  34 MB; no longer read) moved to the coordinator scratchpad playtest-before-654014 with the old exe / launch.bat / README /
  config.ini. NOTE: a playtest inside the dev tree finds `skate 3 data` by walking up (cas_sources up()), so a missing
  retail big only shows on a copy outside the repo: check there.
- launch.bat BUILD_ID 654014; README title / console line, a NEW in 654014 list (card photo, item icons), the Edit Skaters
  line no longer says the picture is taken 1.5 s after a map loads. config.ini unchanged (no new settings).
- Verified on M:\S3T\slim (outside the dev tree, synced to 654014): Edit Skater Finish logs CAS_PHOTO team_profile_00 / captured / saved to TeamData slot 1, the next scene CAS_PHOTO shown (card screenshot: photo on the teal background, board upright); CAS_THUMBS from private\game-data\big/fedynamic.big (the copy has no menu\cas\thumbs); a University run; run.bat --hidden --no-controller --frames 300: console = the build line only, exit 0, SHUTDOWN clean, 0 validation messages.
- Discord changelog since 430589 (two messages, each < 2000 chars): build-dist\discord-changelog-654014.md (ignored).

SKATER PHOTO ON THE EDIT SKATERS CARDS (2026-11-11, Claude side session, branch `cas-skater-photo` off main 8878408, worktree
`..\skate3-cas-skater-photo`, build `.TESTING BUILDS\builds\cas-skater-photo`, launcher `.TESTING BUILDS\cas-skater-photo.bat`; user:
"look into the icons the photos that show up on the edit skater menu that shows the skater ... the render is still correct").
MERGED into main on the user's "looks good merge and delete the branch and testing folder" (rebased onto 8bb31d5 first), NOT
pushed; branch, worktree, test build + launcher and the scratch run folder removed. Write-up with addresses and R / I / P labels:
research/CAS_SKATER_PHOTO.md.
- TU3: the card shows a SAVED photo (TeamData slot 2N + 1, 128 x 256 A8R8G8B8), taken when Edit Skater finishes (825372F8 ->
  827CB3B8 -> render thread SkaterPresentationPhoto 8278E960 -> PhotoEffects 827E23B0 -> TeamManager 827CB700). Data-driven: db.big
  `skater_photo.team_profile_0N` (eye / look-at / 45 deg / clear colour / background fedynamic.big
  `data/fe/source/images/photo/team_profile_background_N.rx2` / cac_body `single_pose_*` -> CAS_Single_Pose_N / render location
  cas_photo) and `photo_effects.team_profile` (crop 460,0 360x720 of a 1280x720 frame, bilinear to 128x256). No post effects.
  User saves' slots decode to exactly that card (background + frame + skater + board).
- Port: assets/skater_photo.{hpp,cpp} (records from db.big at run time, crop / extract / TeamData slot / camera), cas_photo.hpp
  (pose from data/anim/cac_edit_*.abin at run time), FrameParams::backdrop (renderer: drawn first in the scene pass), DebugViewer::
  set_photo_frame (skater-only frame, no post), save_hooks read_team_slot / collect_team_slot, main.cpp "skater photo" (Finish waits
  for the photo, then the card shows it and the profile keeps it; the old HOST gameplay-frame portrait is removed).
- CAS part thumbnails (follow-up, user: "Do this task here"): PauseMenuHost reads `data/fe/cas/<name>.rx2` from the retail
  big/fedynamic.big at run time (found by assets::find_cas_game_file, as the rest of Edit Skater), then the DLC packs as before;
  `private/menu/cas/thumbs` (tools/cas/cas_export.py) is no longer read (log `CAS_THUMBS from ...`). Sponsor logos still come from
  work/retail-ui. research/CAS_SKATER_PHOTO.md 6, installer_manifest entry. Checked: hidden run with the thumbs folder absent,
  Edit Skater > Slappy's > Hats (`--menu-input "150:select|100:down,130:select,190:select"`): the grid's 400x390 px are identical
  to main's build-main exe reading the folder (0 differing pixels; research/private/cas_skater_photo/cas_thumbs_vs_main_2026-11-11.png);
  Release build clean, ctest 166/166 serial. DLC-only thumbnails not exercised in that run (same fallback code as before).
- Also: the photo pose uses cas-retail-direct's `PartCoverage::leading` (this branch's own copy of it was dropped in the rebase);
  installer_manifest entries (retail-direct); research/PAUSE_SUBMENUS.md portrait paragraph; research/RETAIL_DIRECT.md thumbnails
  item marked done. After the rebase: Release build clean, ctest (see the merge line below), hidden photo + thumbnail runs repeated.
- Checked: fresh Release build of `.TESTING BUILDS\builds\cas-skater-photo` clean; ctest 166/166 serial (165/166 at --parallel 4:
  animation_pose_candidate failed once under load and passes alone); new skater_photo_tests (retail db.big + fedynamic.big).
  Run-time pose decode = tools/cas/bake_cas_clip.py's bake of CAS_SINGLE_POSE_5 within 4e-7. Hidden run from a scratch run folder
  (`..\skate3-cas-photo-run`, private\cas and the profile copied; Finish writes there): Edit Skaters > Edit Skater > Back > Yes ->
  `CAS_PHOTO team_profile_00 ... saved to the profile's TeamData slot 1`, next scene `shown from the profile's TeamData slot 1`,
  validation 0. Comparison sheet research/private/cas_skater_photo/compare_2026-11-11.png: matches TU3's own member-0 photos
  (teal background_0, frame, CAS_Single_Pose_5, framing). The user's reference is teammate 1's card (background_1, Pose_2).
- Not tried by hand: a visible window (the photo frame shows for one frame as Edit Skater closes: HOST), a female skater (bank
  cac_edit_female, pose not compared), a non-16:9 window (logged, the crop is stretched). P: cas_photo's sun / 828012D0 light rig,
  shadows off in the photo, W = HIPS fitted to TU3's photos. Not done: team_banner / cas_profile photos, teammates 1..4, a photo
  for a profile that never finished Edit Skater (empty card, as TU3 with an empty slot).

PLAYTEST BUILD 236133 (2026-11-11, Claude coordinator; user: "edit skater is done now, can we push that in and rebuild the
playtest also in game data ... lets remake the game data folder from scratch cause the zip seems to be getting quite large"):
- cas-retail-direct merged (d62973e; build-main Release clean, ctest 167/167 run -j 1) and pushed with everything before it.
- build-dist\Skate3Native-playtest REBUILT FROM SCRATCH, NOT zipped: 10.8 GB / 22981 files -> 4.56 GB / 4242 files. The old
  folder (build-dist\Skate3Native-playtest.old-104707) was deleted on the user's "Delete it".
- Method: a copy outside the dev tree (M:\S3T\full) with every file's LastAccessTime reset to 2020, then 31 hidden muted runs
  of the new exe (University, University + living world, DownTown living world, all 9 other base maps, all 7 DLC worlds,
  Edit Skater via Team > Edit Skater with a skin change + save, the Spawn Skater picker on the set map (rows 2/5/9 -> pros),
  the park editor (StartPark --dropper-open-at), menus MyCareerTeam / Extras). Files whose access time moved = read.
- Kept: everything read, plus whole folders whose files depend on the player's choice: private\game-data (retail bigs,
  DLC), livingworld, npcs, menu (minus cas\attrib.txt / parts.txt / gestures), mission-data, missions, hud-data,
  retail-board, stock, work\retail-ui, the installation's assets\private\stock\data\{anim,state,joystick,camera} and
  particles, input_configs, recomp-mod, recordings, game_data\profile, private\cas record / profile / custom.*.
- Dropped: installation maps\*.skate (859 MB; native world streams read only the name), assets\private\customisation (2.3 GB)
  and assets\private\audio (1.3 GB) (only Windows media indexing touched random PNG / WAV files there; a fixed-camera
  skater shot full vs slim shows only pose-edge noise, same textures), private\maps (455 MB), parks (498 MB), *.s3frames,
  retail-sky, private\cas preview cache (508 MB) + CreateSkater.skate + clips / sqt, vulkan caches, the unused installation
  folders (native-*, menu-movies, hud, session-marker, default_skater, skater.glb).
- Added: private\game-data\anim\cac_edit_{male,female}.abin from the retail anim folder (Edit Skater no longer uses the
  installation copy).
- _internal\skate3_deck_viewer.exe = build-main d62973e (md5 00cde9621556). launch.bat: BUILD_ID 236133; the installation is
  found by assets\private\stock\data\state\ActionGraph_OnBoard.stategraph (old University.skate checks kept as fallback);
  --mute-audio kept. config.ini: new default text with the tester's values kept (online_speed on, debug_camera on) +
  v10_bounce_pop / world_dmos / exposure_ev. README: build 236133, the new settings and a NEW in 236133 list.
- Verified from M:\S3T\slim: run.bat console = the build line only, exit 0, University from the world stream without the
  .skate; the same 31 scenarios: no new problem lines vs the full build, same worlds / Edit Skater set / pros / living world
  loads, every run SHUTDOWN clean. M:\S3T (the two trace copies, ~15 GB) still needs deleting (the harness blocked the rm).

RULE: NEVER CONVERT GAME FILES (2026-11-11, Claude coordinator; user: "can you look into if what were no loading directly from
the game files and note it down as something to fix ... and in future add a rule to never convert files and always attempt
to read directly from the big files"):
- AGENTS.md now says it: read every asset straight from the retail .big archives (and retail audio / movie / xex files) at
  runtime; no offline extract / convert / bake output the game loads; runtime caches built from the retail files are fine.
- research/RETAIL_DIRECT.md is the fix list from a read-only audit (world, skater/animation, UI/audio): what's already direct,
  small fallback removals, medium converter-to-runtime moves (anim/state banks via --anim-assets, skater/board/camera
  profiles incl. the unknown deck.s3deck seed, FE/HUD UI from fe bigs, menu/mission tables from db.big), and large decoders
  (missions, living world, skinned character models incl. Isaac on cheat-codes, EA SNR/SNS + XMA2 audio, runtime xex+xexp
  for the TU3 tables, VP6 without ffmpeg). Keep it current when an item is fixed.

BAIL PHYSICS (2026-11-11, Claude side session; branch `bail-physics` MERGED into main at the user's request ("looks really
good merge this"), NOT pushed; branch, worktree and test build removed; user: "we need to get bails physics looking correct"). The layer under the matching 300 logic was
checked against TU3 code and db.big (research/BAILS.md section 8, with addresses; IDA dumps in
research/private/tu3/symbols/bail-physics/, agent reports and frame sheets in research/private/bail-physics-2026-11-11/;
the IDA database copies and full recordings were deleted after the merge). FIXED, all RECOVERED: (1) the ragdoll inverse masses never reached the solver:
TU3's SetUpRagdoll / SetUpNormal also write body word 31 (82BE6FA4..6FB8 / 82BE7438..744C), the inverse mass every row
builder reads; the port ran every bail on the ANIMATED masses (hips 99.9 kg instead of 3.1 kg, total 192 vs 33 kg)
(`wipeout_owner.hpp refresh_world_inverse_inertia`); (2) TU3's ragdoll self-collision table (CreateRagdollCullingTable
82BE8728, 68 colliding part pairs in single player; decoded by emulating the builder) is installed by the ragdoll set-up,
the port culled every self-pair (`skater_ragdoll_culling()` in src/skater_assembly.cpp); (3) the material-11 ragdoll mode's
material is {0, 0, 0} (82BE5130..5140), not {0.5, 0.3, 0.4}; (4) the selector's > 300 air-frames request now goes
State69 -> Processed2472 bit 18 -> Teleporting 702 -> checkpoint teleport (82D8B034, 82DB7128) instead of a same-tick reset
like T (`main.cpp air_teleport_69`; the HOST reset stays with --host-wipeout). Section-7 leads closed (BAILS.md 7): the
broken-bone slow-mo gate is the Game Settings "Hall of Meat mode" option (default OFF), Subject+689 is the "Killed It"
shake (0 in free skate), the wipeout root equals PhysOut+432, the ProcessAnimAttributes table matches. MATCHING TU3 (checked): ragdoll limits 82BE59A8 (0.5 / 0.6
scalars), UpdateRagdoll 82BEB0C8, SetWipeoutDrag 82BE32D0, drags, materials, the solver (50 iterations, contact -> joint ->
drive, no warm start / post pass), DynamicUpdate 82AE6590, gravity, sleeping (Part::Activate every tick: never freezes).
RIDING (second commit, user asked): the viewer builds the skater with TU3's normal self-collision table 82BE82C0 (each forearm
vs SPINE / its thigh / HIPS; installed by body init / SetUpNormal, the only other table writer): 39-script regression 0
diagnostics, pops equal to 0.1 mm, end speeds within ~2 % (solver path through mostly zero-impulse rows). Verified: build `.TESTING BUILDS\builds\bail-physics` Release clean, ctest 163/163; hidden runs (9 m drop +
chord, manual chord after an ollie, kickflip off the stairs into a bail) 0 diagnostics; before/after frame sheets
research/private/bail-physics-2026-11-11/sheets. The user approved it ("looks really good"); no TU3 bail trace exists (retail footage has no full ragdoll fall; only two settled poses).

EDIT SKATER FROM THE RETAIL FILES (2026-11-11, Claude side session, branch `cas-retail-direct` off main 8878408, worktree
`..\skate3-cas-retail-direct`, build `.TESTING BUILDS\builds\cas-retail-direct`, launcher `.TESTING BUILDS\cas-retail-direct.bat`;
user asked whether Edit Skater still uses "the weird convert pipeline"). MERGED into main by the coordinator (user: "edit skater is done now, can we push that in"), not pushed.
- Edit Skater / the Free Play picker set read nothing converted any more (research/CREATE_A_SKATER.md "Runtime data"):
  - Attrib collections (sponsors, morphs, cameras, colours): db.big (assets/src/cas_attrib.cpp). Before: private/menu/cas/attrib.txt.
  - The set: miscload.big DIST_CreateSakter (assets/src/cas_set.cpp, the water reader). Before: private/cas/CreateSkater.skate.
  - Waiting / posture loops: data/anim/cac_edit_<gender>.abin, else the SHA-identical stock copy under --anim-assets.
  - Gestures and posture poses: miscload.big (tools/deck_viewer/cas_bank.hpp). Before: the baked .clip / .casp files.
  - The parts.txt fallback and the Python build fallback (tools/cas/cas_build.py) are removed.
- Proof: skate3_cas_retail_tests and skate3_cas_bank_tests (new) compare with the converted files.
  - Attrib: 612 collections, 13,496 fields identical.
  - Set: field-identical (texels, 170 vertices bit-identical).
  - Animation: 8 loops, 88 gesture clips, 2 posture tables bit-identical.
  - ctest 167/167 serially (main's 165 + 2 new). cas_animation_owned_edit_idle races cas_animation_playback for one temp file
    under `ctest -j2` (not this branch's change).
  - Hidden captures on scratch playtest copies: "before" = main's exe with the converted files, "after" = this branch with
    them removed. Edit Skater main, Body Shape and the T-shirt list are 0 px different with --no-world-textures (the set
    in the RGBA form the packed file held). With the default stored set textures (BCn + mips, as the districts) 57-61% of the
    pixels differ by at most 57 (7 on the T-shirt close-up). That is the set's texels and what shows through or reflects them;
    the exact check is the RGBA mode.
    research/CREATE_A_SKATER.md "Runtime data".
- Shared code touched: animation_frames (new PartCoverage::leading; other coverages unchanged), world_district
  (load_world_model_map, retail_frames switch), cas_sources (find_cas_game_file), memcard_save_tests (the CasSession check now
  uses the cas_db + --db-big).
- Not changed: thumbnails (cas-skater-photo's), private/cas/profile.txt default skater; the set keeps the packer's frames
  (CasSetOptions::retail_frames false).

MERGES + CLEANUP (2026-11-11, Claude coordinator; user: "can we merge and remove testing builds, world marker static" and
"clean up the testing builds that we already merged like the frustum culling and world streaming and anything else"):
- Merged into main: marker-static (41ee73b, clean) and world-dmos incl. dropper-held (fc14864). Conflicts: main.cpp keeps
  world-dmos's background world copy plus main's drop-in attach_grind_edges on the rebuilt off-board / respawn worlds;
  playtest_config.hpp (v10_bounce_pop + world_dmos both kept) and HANDOFF.md kept both sides.
- build-main reconfigured + Release build clean, ctest 164/164 (new world_dmos_census). Hidden University smoke: WORLD_DMOS
  from worldDIST_University.big (479 locators, initial census +19), retail world stream, no audio, SHUTDOWN clean,
  validation 0; DROPPER missing-texture notes 41 -> 5.
- Removed (all merged): worktrees skate3-bug-scan / -frustum-cull / -world-streaming / -marker-static / -dropper-held
  (junctions unlinked first), branches bug-scan, frustum-cull, world-streaming, marker-static, world-dmos, dropper-held,
  and .TESTING BUILDS builds + launchers for the same (launchers moved to the coordinator scratchpad).
- pop-hunt is research only (finding undiscovered pops in the real game): never merged into the build.
- Still unmerged: sounds, bail-physics, cheat-codes (exposure merged later the same day). Playtest NOT rebuilt (still 104707).

EXPOSURE SETTING (2026-11-11, Claude side session, branch `exposure` off main 15394e5, worktree `..\skate3-exposure`, build
`.TESTING BUILDS\builds\exposure`, launcher `.TESTING BUILDS\exposure.bat`; user: "adds a exposure setting, and allow the up and
down arrow keys to modify the exposure and save that to the config please"). MERGED into main by the coordinator (user: "expose is perfect, merge that").
- What it is (HOST, not a TU3 setting): config.ini `exposure_ev` (EV stops, -3..3, default 0 = the retail image), `--exposure-ev N`
  (wins over the file for that launch), Up / Down arrow in play (0.25 EV, held keys repeat; title "exposure +0.5 EV (Up/Down)",
  log `EXPOSURE` lines), written back to the --config file 0.75 s after the last press (playtest_config::save_exposure_ev: only
  that line changes; an older file gets the key above its first section's comment block). Details: tools/deck_viewer/README.md
  "Exposure".
- Where in the frame: render::FrameParams::user_exposure = 2^EV multiplies the frame exposure push value (extra.z, so the game's
  g_envattributes[2].x) for every native world program (sky included) and the native character, before ToneOut, bloom and the
  colour cube. Stand-ins without that input (approximate character, living-world ped / vehicle stand-in, glass) read
  ShadowFrame `host_exposure` (map.frag). --auto-exposure meters with the user scale divided out. HUD / menus unaffected.
- Up / Down clash check: nothing in the deck viewer binds the arrows; only a Keyboard-handler player in an RPCS3 input config
  (RPCS3's keyboard default: D-pad on the arrows) does, and then the exposure keys stay off (one `EXPOSURE keys off` line).
  No pause-menu slider: TU3's Game Settings have no brightness row (Video Calibration = three static pages).
- Proof: fresh Release build, ctest 164/164 (main 163 + new playtest_config_exposure). Hidden University captures,
  --no-character --fixed-camera U2 street / U3 overview: --exposure-ev 0 = main's exe 0 px of 1.44M at both; +1 mean luma
  153.5 -> 191.3 (U3), -1 -> 115.9. Key path via --exposure-key-test on a scratch copy of the playtest config.ini (CRLF, no key):
  3 Up -> +0.75 saved, next start reads +0.75, 5 Down -> -0.5 saved, next start reads -0.5; only that line changed.
- Not tried by hand: real arrow presses in a visible window, hold-repeat timing, a Keyboard-pad input config (the clash gate).

SILENT TEST RUNS (2026-11-11, Claude coordinator; user: "can we tell all testing version to not yk add audio unless needed
cause i keep hearing it, even better would be when testing put the audio on a different audio channel so i cant hear it"):
- tools/deck_viewer/main.cpp: after the argument loop, `--hidden` sets menu_options.mute_audio unless the new
  `--hidden-audio` is given (HOST test plumbing; same gate as --mute-audio: the gameplay audio block and FE sounds).
  Cause of the noise: in-repo builds find private\game-audio through resolve_demo_asset's parent-folder walk, so every
  session's hidden run played the board rolling sounds.
- AGENTS.md: test runs must be silent (hidden default, --hidden-audio only for audio work, `sounds` branch prefers
  --audio-out null / wav:<path>, test .bat launchers and playtests pass --mute-audio).
- .TESTING BUILDS\*.bat (ignored, not in git): --mute-audio added after --config in cheat-codes, frustum-cull, marker-static,
  pop-hunt, v10-bounce-pop, world-dmos, world-streaming (bail-physics had it); sounds.bat stays audible (listening build).
- The `sounds` session was asked to make --hidden default to --audio-out null on its branch when it rebases onto this,
  so its audio checks still run in hidden runs while nothing reaches the speakers.
- Verified: build-main Release build clean, ctest 163/163; hidden smoke from the repo root (University, --menu-input
  replay/quit, scratch profile): no BOARD_AUDIO / AEMS_* lines, validation_messages=0, SHUTDOWN clean. The
  --hidden-audio path was not run (it would be audible).

V10 BOUNCE POP (2026-11-11, Claude side session, branch `v10-bounce-pop` off main c4848b8, worktree `..\skate3-v10-bounce-pop`,
build `.TESTING BUILDS\builds\v10-bounce-pop`, launcher `.TESTING BUILDS\v10-bounce-pop.bat`; user: "look for the code that
changed between TU3 and 1.0 release cause theres a pop that stopped work that id like to add a toggle to turn on and off").
MERGED into main by the coordinator on the user's "Merge it" (2026-11-11), after 89ae3a9 (silent hidden runs). Write-up: research/V10_BOUNCE_POP.md.

- 1.0 image: research/private/v10/base-mapped.bin, regenerated from the base default.xex. Function matcher and semantic
  diff: research/private/v10/*.py. Both `..\s3 debug symbols` .i64 files are TU3 builds (sk83_tu3.xex MD5); none is 1.0.
  The TU3 package patches no game data.
- What TU3 added:
  - two KnownAir wipeout gates in CalcSuggestedState 82D8ADE8 (1.0 82D5FF10): a late off-board request, and a touchdown
    mid-dismount;
  - the "OB_Dismount last tick" chain feeding the second gate: PostInput 82DB5DDC, ProcessInput 82DB4128, and a new
    Processed2480 0x10000 bit that shifts every later flag down by one.
- Port changes:
  - `--v10-bounce-pop` / config.ini `v10_bounce_pop` / F5 run the 1.0 selection (default off = TU3);
  - the TU3 ProcessInput transfer is now published (it was missing; `--host-dismount-latch` restores the old behaviour).
- Proof:
  - ctest 163/163;
  - scripts/v10_bounce_pop.txt: TU3 bails at tick 163, the toggle lands and throws the rider ~9 m (port physics; size
    INFERRED).
- Open:
  - gate 1 (late OB_Air) is not exercised;
  - PhysicsGround Enter's entry speed also changed in TU3 (82D37538 vs 82D0C6D0) and is not in the toggle;
  - F5 is not tried in a live session.

PLAYTEST BUILD 104707 (2026-11-10, Claude coordinator; user: "can we pulldown if theres anything merge push and rebuild
playtest not the zip tho, do not add the audio in the playtest still super buggy"): build-dist\Skate3Native-playtest
refreshed in place, NOT zipped.
- origin/main had nothing new; main e54919d (bug-scan 41e5846, world-streaming 6336904, frustum-cull ba62787, all merged by
  their sessions) pushed (e2ce134..e54919d). The `sounds` branch is NOT merged (audio stays out, per the user).
- build-main e54919d Release: build clean, ctest 163/163.
- _internal\skate3_deck_viewer.exe md5 6fd62b48932b (was d42445657086 = 581947); skate3_controller_config.exe unchanged
  (no controller changes since 581947). launch.bat BUILD_ID 104707; README title, console line, "NEW in 104707" list.
- Data: the playtest bundled only the parks' world bigs, so University / DownTown / Industrial would have fallen back to
  the .skate. Added from `skate 3 data\game\data\content` to _internal\private\game-data\content (2.16 GB):
  worldDIST_University / DownTown / Industrial.big, proxy{University,Downtown,Industrial}_100_Proxy.big, marquee.big,
  livingworld.big, global_locators\ and world\ (all read at runtime by debug_viewer.cpp find_district_stream /
  character_archives and world_district.cpp). The .skate installation is still there (launch.bat finds INST by it).
- Smoke (same command as 581947, save / config.ini / last_run.log restored): WORLD_DISTRICT University from
  private\game-data\content [retail world stream], water 0 unresolved, PROXY_WORLD 230 proxy cells, MAP_ISLANDS from the
  district read, validation_messages=0, SHUTDOWN clean. The run's private\career-progress.s3host (new, not there before)
  moved to the coordinator scratchpad smoke-104707. Previous exe / launch.bat / README in scratchpad playtest-before-e54919d.
- No audio (user: "some how theres audio in the build you made make sure it has no audio please"): launch.bat now passes
  --mute-audio (skips every gameplay sound and the FE sounds). The sound the user heard was BOARD_AUDIO / AEMS_ROLLING: the
  playtest ships no decoded audio, but resolve_demo_asset (pause_menu_host.hpp) walks up 8 folders from the exe, so the copy
  inside the repo (build-dist\...) found the repo's private\game-audio. A run via C:\S3PT or a tester's copy would not.
  Smoke from the in-repo path: no BOARD_AUDIO / AEMS_* lines, SHUTDOWN clean, validation 0. README: "No sound in this build".

BUG SCAN (2026-11-10, Claude side session, branch `bug-scan` off main 1363d6b, worktree `..\skate3-bug-scan`, build
`.TESTING BUILDS\builds\bug-scan`; user: "setup a bug scanning session its only job scower the code weve already got inplace
double check it against tu3 code"). NOT merged, NOT pushed; playtest NOT rebuilt. Running log with every finding (fixed with
commit / dropped with reason / open / other branches): research/BUG_SCAN.md.
- All 13 subsystems + the 5 unmerged branches reviewed against TU3 (every cited address decompiled on IDA copies
  sk83_tu3-bugscan*.i64, research/private/tu3/symbols/bugscan/). 26 fix commits, each with its TU3 addresses, e.g.:
  IsGrindApproach was inverted (frontside / backside approach swapped, 9a18a7d); the ground blend survived every jump
  (1d261d1); ConsiderPinning tested bit 0 not 24 (168e7e7); spin pair / teleport / respawn resets (5884e51, 458fc8a,
  a3b1814, cd84723); trick intents (8161f55); park marker rays went down (7121506); living world 2D vs 3D census (93317e5);
  Replay footage frames (8e57c9e); Music Player keys (99f687e); crash-safe saves (4f596cb, 71447be).
- tools/deck_viewer/rust_parity.hpp: test-only switches so each *_vs_rust recording still compares word for word for
  everything except the TU3 fixes it predates (each test also checks the TU3 behaviour).
- Checks: build clean; ctest 162 / 162; 39 regression scripts (hidden, Easy, University) main exe vs fixed exe: 39 / 39
  identical (the scripts do not reach the changed paths: no respawn, grind lock, slope landing or plant -> ground).
- Open (not fixed, reasons in the log): renderer stalls (upload_dynamic_props 2 x vkDeviceWaitIdle per moving-DMO tick,
  update_ui_texture per movie frame; left for the renderer sessions), and a list of LOW items.
- Other branches (not edited): world-dmos census stalls after every respawn (next_tick vs lab.ticks reset); sounds
  MusicStream release race; cheat-codes wipeout clock underflow; details in the log and side-session notes bug-scan.md.

NEXT UP 2026-11-10 (Claude coordinator, 2026-11-09 night; user: "tommorow when i wake up ima just say go, when i say that i
want you to do 4 things"). On "go":
1. Bug-scan session: scour the code already in place and double-check it against TU3's code (fidelity + bugs, verified;
   fixes on its own branch).
2. Game sounds (session local_8552e29a, branch `sounds`, research/SOUND_PROGRESS.md "Next (pick up here)"): goal ALL of
   Skate 3's sounds, including everything to do with music and all its UI (Music Player, playlists, track popups).
3. Restart the pop search (session local_f5cbe5ea, branch `pop-hunt`, research/FLAT_GROUND_POPS.md).
4. LODs, frustum culling, streaming and texture GPU memory. Today University loads 1.65M triangles + 2488 textures
   (1158 MB, mip 0 only, uncompressed: the .skate converter drops mips / BC) at once and draws everything every frame;
   only back-face culling exists (research/CULLING.md); TU3 keeps districts as WorldStreams (research/WORLDS.md).
PC load: --parallel 4 max, idle priority, one hidden viewer per session (parallel builds lagged the user's PC on 11-09).
Stale empty branches / worktrees from the agents stopped on 11-09: cas-idle, challenge-icons, dlc-map-icons, dropin-state,
frustum-cull, prop-buffers, replay-keyjumps, small-fixes, teleport-question, traffic-collision (no commits). Unmerged with
work: cheat-codes, world-dmos (+ dropper-held), marker-static, pop-hunt, sounds. Main a6d32ff; origin/main e2ce134.

PROXY WORLD / PRES CELL RESIDENCY (2026-11-10 evening, frustum-cull session; user: "Yes, build it"). Commits 33fce11 + 58cb7a6 on
`frustum-cull` (after merging world-streaming f7b95c0 as b0284a2). MERGED into main ba62787 (user: "can you merge the into main dont push ill do that"; not pushed); main's src/generated/world_native.glsl regenerated with 45 programs (proxyworld + ocean).
- TU3 (research/RENDER_CULL_LOD.md 1.6, IDA r5 / r6 on the cull-lod copy): full-detail Pres cells only in the 5 x 5 block around the
  skater's cell (sub_8247CB80, reach 195 m); cProxyWorldManager registers the whole proxy stream; cAssetStreamSystem::LoadComplete 8247BB50
  / UnloadComplete 8247BD28 pass the cell's proxy (sub_8247F158) to NotifyCollectionPresReg 82C985A8 / PresDReg 82C98850, which
  deregister / re-register it: a proxy draws exactly while its full cell is not loaded. proxyworld_defaultPS: diffuse^2 x m_params.y +
  fog, no fade.
- Port: the proxy (assets::load_proxy_district) is read with the native district (its islands too) and merged after it (no collision,
  not park geometry); per material a residency set (District::asset_cells, new); per frame select_residency from the stream focus
  (skater / --fixed-camera, shared with the texture stream); clusters, anti-frustum quads, blended triangles and world-shadow casters of
  undrawn sets leave every pass. proxyworld_defaultPS joins the native world programs (tools/generate_world_shader.py, 43 programs,
  the other 42 byte-identical). The worktree's src/generated is a COPY (was a junction): main's world_native.glsl is untouched; a merge
  into main needs the generator re-run there (`python -B tools/generate_world_shader.py <bundle> src/generated/world_native.glsl`,
  bundle C:/Users/manni/AppData/Local/Temp/skate3-cpp/shader-math-20261026-verified, package-venv python).
- Switches: --no-proxy-world (previous draw), SKATE3_PROXY_AB=1 (in-process A/B), SKATE3_CULL_PROBE adds "proxy world vs all full
  detail". RENDER_STATS resident_cells / proxy_cells / focus_cell.
- Numbers (log 3.1): University overview map tris 795k -> 226k, GPU 4.97 -> 2.99 ms, CPU 0.57 -> 0.30 ms; DownTown overview 632k ->
  105k, GPU 4.01 -> 2.53, CPU 1.37 -> 0.36; spawns GPU -1..-7 %, CPU recording about -40 %. Near block 0 px vs all full detail; hidden proxy
  leaves no trace (0 px / noise corner); culled vs unculled unchanged (0 px apart from the known curtain seams). Parks: no change.
  Validation 0. rendering tests PASS 1136; ctest 163/163 (animation_pose_stock only alone, its known -j flake).
- Follow-up commit 0ef8598 (coordinator relaying: "check the DLC worlds next ... then do TU3's multi-frame cell load timing if it's
  cheap"): the proxy stream comes from the world row (TU3 stage sub_828A1058: fields 0xD8EC8C8C6985EC4C name, 0x3FB332C626AD7C24 /
  0xFAECC10508848373 archive; `skate3_district_check <data> x - --proxy-row <streams>`); only University / DownTown / Industrial name
  one, the parks and all seven DLC worlds none. The cell grid comes from the Pres .xss / .xsm (each cell's box, width, origin; flagged
  never resident; all 100 m, 0 flagged). DLC spawns lose 0 / 329 / 9,066 / 21,196 px of far scenery (AGPark / Sanitarium /
  MegaCompund / MaloofMoneyCupDLC), TU3's rule; the other DLC worlds have no grid cells. TU3's request timing: render::pump_cells, one
  request per update (Pres unloads, Sim unloads, Sim loads, Pres loads nearest first; first update / jump > 1 cell = teleport); a
  straight crossing settles in 16 updates (PROXY_STREAM log). Base images unchanged; validation 0; rendering tests PASS 1149; ctest 163/163.
- Open: no read time in the pump (TU3's swaps land later), Tex requests not counted, Sim on the Pres grid; the proxy's anti-frustum
  quads; what loads DIST_AGParkProxy (no world row names it).

LIVING-WORLD INSTANCE CULL (2026-11-10 later, same session; user: "Yes, do it here" to the per-actor cull). Commits 0c8eb1a + the probe
commit after it on `frustum-cull`. Each living-world instance (pedestrians at LOD 0 / 2, cars, AI skaters and boards) gets its index runs
in the stream's lists (build_visual_map positions + attach_actor_instances); per frame the host passes posed / world box
(FrameParams::actor_instances); hidden instances leave every pass, posed ones outside the camera frustum or behind an anti-frustum leave
the scene / park-mark passes, outside a near tile's x / y planes leave that tile (TU3 827FA630 / 827FC0E0). DownTown --living-world:
primitives 2.94M -> 300k, GPU 4.00 -> 1.66 ms, CPU recording 3.79 -> 1.22 ms (A/B in one process). Same-frame probe (SKATE3_CULL_PROBE=1):
frustum + instance culling vs no culling 0 px at five views (three with the living world), instance culling alone 0 px everywhere; the
anti-frustums add 0-21 seam pixels (TU3's occluders). Validation 0.

FRUSTUM CULLING: RETAIL DATA AT LOAD (2026-11-10 later, same session; coordinator relaying the user: "our game should be able to
run of retail game files", "reading the data directly from skate 3s bigs not like converting it then reading it").
- Branch `frustum-cull` merged branch `world-streaming` at 279598f (07e4203: their rx2_world WorldArchive reader; conflicts device features
  + HANDOFF, both kept) and now reads the cull data at map load from content/worldDIST_<map>.big or the DLC pack (assets/world_cull:
  CPU sections of the Pres model / simulation assets only; University 81 ms, DownTown 107-114 ms, SanitariumDLC 31 ms), mapped onto the
  .skate by material provenance (renderer map_cull_from_world). tools/prepare_world_islands.py and the S3ISLE01 reader are gone; the 17
  sidecars were moved out of private/maps (scratchpad removed-sidecars). Commits 296bb70 + the fast-test commit after it.
- Verified with no sidecar present: identical cull counters and images to the sidecar build at the fixed cameras (0 px U2 / U3 / D2 / I1;
  D3 noise corner only), culled vs no-cull 0 px (D2: the 14 facade-crack pixels), validation 0. A/B (one process): CPU recording now at or
  below the unculled frame everywhere (University spawn 0.55 -> 0.48 ms, DownTown spawn 3.15 -> 0.61 ms) after precomputing box centre /
  extent and plane |n| (cull 0.70 -> 0.41 ms at the University overview); GPU University spawn 3.89 -> 2.42 ms, DownTown 3.98 -> 2.67.
- Then merged world-streaming 8da8f93 (356b223: districts read straight from worldDIST_*.big / DLC packs, no .skate): the cull data is
  collected from that same read (WorldCullCollector via DistrictLoadOptions::on_asset; NativeDistrict::cull), so it costs no extra I/O
  (district load equal to world-streaming's own build within run noise; mapping 9-12 ms). The slot-index reader stays only for maps
  loaded from a converted package. The materials keep the (asset_id, mesh_index) provenance, so map_cull_from_world is unchanged.
  Verified: identical cull counters at the fixed cameras, culled vs no-cull 0 px (D2 14 crack px), validation 0; A/B University CPU
  0.56 -> 0.50 ms / GPU 2.37 -> 1.52 ms, DownTown CPU 3.20 -> 0.61 ms / GPU 2.72 -> 2.06 ms.

FRUSTUM CULLING + LOD, DRAW SIDE (2026-11-10, Claude side session "go" item 4, culling / LOD half; the world-stream-textures session
has streaming + texture memory). Branch `frustum-cull` (the stale empty 11-09 branch, fast-forwarded to main 1363d6b and reused;
worktree `..\skate3-frustum-cull`), merged into main ba62787, NOT pushed. Build `.TESTING BUILDS\builds\frustum-cull` (Release, deck viewer +
rendering tests), launcher `.TESTING BUILDS\frustum-cull.bat [map] [--no-frustum-cull | --no-anti-frustums | --living-world]`.
Full log with TU3 addresses: research/RENDER_CULL_LOD.md. Commits 4512c28, af4f876, d84bfd2, a500474 (+ the timing / pruning commit).
- TU3 (RECOVERED): the scene view culls entity AABBs then each WorldPresEntityOptimesh island AABB (DoFrustumCulling 82816A40: centre /
  extent test against ComputeFrustum's 6 normalised planes, no guard band); visible islands are one DrawIndexed each. Its island area
  ("detail") test never fires on retail data (82817034 skips 4-island groups whose area.w are all 0; area.w = 0 in all 17 maps).
  Anti-frustums ("viz curtains", TOC 0x00EB0025, 725 facade quads in University / DownTown / Industrial + 19 in two DLC worlds):
  up to 32 quads within 300 m (rendering/viz_curtains 0x26E595493AC54662) in view, each a 5-plane shadow pyramid from the eye; a box
  wholly inside one is culled (Select_Antifrustums 827FD548, GetAntiFrustumPlanes 827FD730). CSM cascades cull entity AABBs per cascade
  (827FC0E0 / 827FC220); the world-shadow view culls entities + islands without area / anti-frustums. LOD: the static world has one LOD;
  only skinned entities switch, by squared camera distance vs renderview 0xF412FC7B191F16C8 [15, 15, 25] m (characters) /
  0x5D6975B42DACE3A7 [65, 80, 85] m (vehicles), down to the first LOD with parts, no hysteresis, LOD 0 forced in replays
  (UpdateLODs 827FA9A8, UpdateEntityLOD 827E1D60, UpdateLOD 8277E8C8).
- Port: renderer/visibility.{hpp,cpp} (planes of the exact scene matrix + 1 cm HOST guard, TU3's box test, island area test behind the
  per-island flag, model-group -> island hierarchy, anti-frustum selection / test with exact per-group pruning); visual_map (island
  sidecar reader, islands -> clusters, HOST blocks for the sky / merged park objects); vk_renderer (visible opaque ranges as
  multi-draw-indirect per cull mode, blended triangles of visible clusters only; RENDER_STATS line; SKATE3_CULL_AB=1 in-process A/B);
  tools/prepare_world_islands.py -> private/maps/<map>.s3islands (S3ISLE01 v4) made for all 17 maps (10 base exact; AGPark /
  DownTownSkateParkNightDLC / DLC_DW_MegaCompund leave 1-2 multi-model assets to HOST blocks); pedestrians use their LOD 2 bundle beyond
  15 m (living_world_system.hpp; 49 of 50 recipes), distances read from db.big.
- Verified (hidden runs, fixed cameras without the character, 1600x900, scratch profile; pixel diffs vs --no-frustum-cull of the same
  exe; the pure pre-change exe at U2 is 0 px from --no-frustum-cull): frustum culling alone 0 px at University U2 / U3, DownTown D2,
  park P2; DownTown D3 7-22 px <= 2 levels and P3 / U4 differences only on the animated board overlay = run-to-run noise (present between
  any two runs there). With anti-frustums: University U2 / U3 0 px, DownTown D2 14 px (single-pixel facade cracks that showed far geometry
  through the occluder; TU3's behaviour), U5 was an under-the-terrain camera (not valid for occluders). Validation 0 in every run.
- Numbers (map opaque triangles drawn / frame primitives incl. UI and shadows; nocull -> frustum -> frustum + anti-frustums):
  University U2 street 1.64M -> 86.6k -> 35.4k (primitives 1.69M -> 135k -> 82k); U3 overview 1.64M -> 797k -> 794k; DownTown D2 street
  1.83M -> 40.7k -> 33.5k (primitives 1.94M -> 97k -> 89k); D3 overview 1.83M -> 1.13M -> 631k; park P2 49.8k -> 16.4k. Draw calls
  unchanged (~75-105 API calls: the map is 2 indirect calls); indirect draws 170-1100. CPU: the DownTown blended-triangle sort shrinks
  with the cull (cull+sort 3.0 -> 0.11-0.17 ms at D2, recording 3.9 -> 1.1 ms).
- A/B in one process (SKATE3_CULL_AB=1, medians of 7 windows per mode, frustum + anti-frustums vs none): GPU frame University spawn
  3.67 -> 2.79 ms, DownTown spawn 4.03 -> 2.50 ms, overviews 5.01 -> 4.49 / 4.35 -> 3.91 ms; CPU recording DownTown 3.18 -> 1.28 ms,
  University 0.54 -> 0.95 ms (the cull costs more than University's small blend sort saves); primitives 1.71M -> 258k / 1.96M -> 254k
  at the spawns (islands behind curtains there: 6250 / 8189).
- Not done / next: per-instance cull of the board / actor stream (hidden living-world actors still go to the scene and 3 cascades as
  collapsed triangles, ~1M primitives with --living-world; TU3 culls each entity per view and cascade); the player skater's LOD 1 / 2
  (no CAS LOD parts in the port's data) and replay LOD 0 forcing for pedestrians; world-shadow casters still HOST 256-triangle blocks
  (TU3: model boxes for the 827FCD28 height range + islands for casters; switching changes the shadow ramp, needs its own check); TU3's
  hash-bucket order of the anti-frustum trees (here stream order; only matters past 32 candidates); TU3's draw distance (full-detail
  Pres cells only within +-195 m of the skater, the proxy stream beyond; world-streaming session's finding, RENDER_CULL_LOD.md 4) needs
  the proxy geometry loaded first.

WORLD STREAMING + TEXTURE GPU MEMORY (2026-11-10, Claude side session world-streaming, branch `world-streaming` off main 1363d6b,
worktree `..\skate3-world-streaming`, build `.TESTING BUILDS\builds\world-streaming`, launcher `.TESTING BUILDS\world-streaming.bat`;
NOT merged, NOT pushed; user: "implement all of the stuff you just said about lods, frustum culling streaming and texture gpu memory",
this session has the texture memory + streaming half, session cull-lod the draw side). Running log with addresses and numbers:
research/WORLD_STREAMING_TEXTURES.md; TU3 decompile report: side-session notes world-streaming-tu3.md.
- SECOND STEP (user, relayed: "reading the data directly from skate 3s bigs not like converting it then reading it, our game should
  be able to run of retail game files"): the district is read from its retail world stream at run time (assets/world_district.cpp
  load_district + resolve_district_start; research log sections 8-9): geometry, materials, lightmaps, vertex frames, RWCM collision,
  WMET rails, start, sky (byte-identical to private/retail-sky), textures. A map path <District>.skate only names the district (the file need not exist); the converted .skate
  is a HOST fallback behind --skate-package. All 10 base districts are field-identical to their packages (materials, indices, rails,
  collision bytes, start) except environmentsimple.default normals / frames (natively every vertex takes its stored RX2 frame).
  University reads in 0.48 s (237 MB), DownTown 1.2 s (308 MB). The texture stream has no slot index and no .s3wsi cache any more
  (cells read whole on request, cube maps stream too). Travel / Free Play / the playtest launch accept a district with a stream and
  no .skate (viewer::map_available, WorldDirectory::map). DLC worlds: the packs' vaults + locators give 4 of 7 their authored start
  (their packages had geometric spawns); the other 3 take map_writer's geometric rule as before. Measurements (research log 5.6):
  40-script harness native vs --skate-package identical tick lines up to SCRIPT_DONE (grinds included), collision fingerprints
  identical, fixed-camera pixel diffs mean 0.005-0.083 (environmentsimple frames), load 3.4-3.7 s vs 4.1-5.0 s (University), peak
  working set 1565 vs 1690 MB, rides 0 spikes, validation 0, teleport 120 ms, Challenge Map travel with no .skate anywhere works;
  ctest 163 / 163.
  Blockers still needing converted / private files (water, worlds.tsv, missions, characters, animation copies, UI, audio):
  research log section 9; full inventory side-session notes world-streaming-converted-deps.md.
- THIRD STEP (user: "Character / board textures from the game's originals"; research log section 10): the park / dropper palette
  models (most of the non-district textures) keep their parkassets.big stored data (ParkModelOptions::original_textures; all 4,295
  park-model textures level-0 identical to the old RGBA decode), and the character / board bundles' textures are matched to the
  createacharacter.big textures they were decoded from (assets/cas_originals.cpp: cas_db slot + channel candidates, exact level-0
  match; tinted albedos and the HOST maps keep RGBA): board 3 / 3, default skater + maps 27 / 30. University texture_gpu_mb
  220 -> 96, DownTown 245 -> 121, peak working set -190 / -230 MB, load 3.69 -> 3.43 s, pixel diffs at the noise floor,
  validation 0, ctest 163 / 163. A/B switch: SKATE3_MODEL_TEXTURES_RGBA=1. Still RGBA: the live Create-A-Skater build in the set.
- FOURTH STEP (research log section 11): the world list is read from the game data (assets/world_list: db.big + DLC vaults,
  string tables, locators incl. the packs' .loc tables; 47 / 47 rows identical to private/missions/worlds.tsv, which is now only a
  fallback); all 17 districts start at authored locators (Zen, DownTown Night via .loc; AGPark at its fe_locations row); pro / AI /
  pedestrian / vehicle textures matched to marquee.big / livingworld.big originals (attach_archive_originals). --living-world:
  texture_gpu_mb 368 -> 159, peak working set -370 MB, load 4.0 -> 3.7 s (actor bundles now read in one parallel offload),
  validation 0, ctest 163 / 163.
- Also: a Challenge Map arrival streams its destination's texture cells first (82e218e); every sky from the game data, incl.
  DLC_DW_MegaCompund's dome and its background mountains / mist / trees (the old path had an empty horizon there; 3c5beab, 7a5c1f5);
  the proxy world (TU3's far LOD) readable: load_proxy_district, University 148k triangles, every texture via texture-reference
  GUIDs (2ece600; drawing it is cull-lod's draw side, they were told). Final check: 8 harness scripts identical to the earlier runs.
- WATER (user: "add the water ... to the industrial district ... it sits by the pier near 2nd and navy"; research log section 13):
  the district stream has no water; TU3 takes the sea from the world row's water model (fields 951898F6C0FA6856 / CA5A157A65E75934,
  sub_82476608 +1644 / +1900): world/models/DIST_Water (+ _Textures) in miscload.big for Industrial (the ocean, 13 waterline
  reflection cards, ships / boats, a tree band on the hills), DIST_Water_DownTown / DIST_Water_University (far sea planes, a tree
  wall). assets load_world_water reads it like the sky; the viewer merges it (drawn, not solid). ocean_defaultPS /
  oceanreflection_defaultPS are native world programs now (generator; map.frag layouts 6 / 7, since 5 is frustum-cull's proxyworld).
  University's dam reservoir (25 ocean.default materials in its own stream) was a flat white diagnostic fill and is water now.
  6 harness scripts identical up to SCRIPT_DONE, ctest 163 / 163, validation 0.
  Needs private/retail-water.s3water (the PCA table). The tree band floats until the proxy world is drawn (frustum-cull draws the 59
  proxy-only backdrop cells it stands on); fog is still off. This worktree's src/generated is a local copy (world_native.glsl
  regenerated with the two programs; the shared folder untouched).
- District textures now come from the game's own world streams (content/worldDIST_<map>.big, DLC packs for DLC worlds): the stored
  DXT1/3/5, DXN, 565, 8888, 8 data with every stored mip (assets/xenos_texture: untile, byte swap, packed tails; 2,735 / 2,735
  University layouts equal their resource sizes, level 0 byte-identical to University.skate for 2,045 / 2,046), uploaded as Vulkan
  BC1/2/3/5 / R5G6B5 / B8G8R8A8 / R8 with those mips (textureCompressionBC enabled when supported, else CPU decode with the same mips).
  The .skate's RGBA for them is no longer inflated.
- TU3's texture stream (RECOVERED: cAssetStreamSystem, radii {200,100,100} at 0x8225185C minus 5 in sub_8247CB80, Tex cut to the 4
  nearest in FindCollections 8247B3A0, one request per update, unloads first, nearest load first; focus = the skater): every
  district texture's Pres copy is resident, the Tex stream's high-resolution copies stream in for the 4 nearest 100 m Tex cells
  (background thread, uploads inside the frame's command buffer, 8 MB/frame, per-frame-in-flight descriptor sets, pooled memory);
  teleports (focus jump > 100 m) and the first frame block until the focus cells are loaded (TU3 sub_828A3708).
- HOST: collision and geometry stay fully resident (Sim streaming would risk collision; dropping Pres geometry needs TU3's proxy
  world, which is cull-lod's LOD side; they were told).
- Numbers (hidden, 4070 Ti SUPER): University texture_gpu_mb 1160 -> 242, load_ms 6049 -> 3835 (texture upload 1997 -> 451 ms);
  DownTown 1400 -> 257 MB, 7481 -> 4502 ms (stream index cached in private/world-streaming/<district>.s3wsi). Riding (camera path
  1.55 km at 30 m/s): texture memory 245..263 MB, no frame spikes, stream main-thread work <= 0.67 ms/frame. Fixed-camera pixel
  diffs vs before: mean 1.5-4.0 (foliage alpha mips, reflections' cube mips, sharper original mips); noise floor 0. Go To Marker
  800 m: blocking focus load 155 ms. DownTown ride (1.7 km): 262..278 MB, no spikes. Challenge Map travel University -> Downtown >
  Aletown works (hidden, `--mission-entry-input 100:pause,130:select,170:tab_next,190:tab_next,220:select,260:select,300:select`).
  0 validation messages (rides, travel). ctest 163 / 163 (+ xenos_textures).
- New flags: --no-world-textures, --no-texture-streaming, --stream-path X,Z:... (+ --stream-speed/--stream-height, HOST test);
  SKATE3_FRAME_TIMES=<csv>. Tools: skate3_xenos_textures (layout / mip / .skate checks, --stream path sim).
- Open: character / board / living-world textures still RGBA (+178 MB); Pres geometry streaming with the proxy world; the
  0x2c70170a00060009 texture whose level 0 differs from the package.

OFF-BOARD GESTURES FLAIL (2026-11-08, Claude side session, branch `offboard-gestures`, worktree `..\skate3-gestures` off ff00cc1,
build dir `build-gestures` with run.bat; rebased on main e2ce134 and merged 2026-11-09 (user: "Yes, merge"), NOT pushed, playtest NOT
rebuilt; user: "gestures offboard are broken" / "see how the arms flail around").
- Cause: off board the physical arms trailed their drive targets and bounced (hands 0.10 m off at best lag, 1.3-1.4x the target's
  travel; on board 0.002 m). Chain: the skater-vs-world cull used only the assembly group (skate3-phys K5 revert), so the standing
  biped's feet (biped policy group 17, no world bit in the native table) touched the ground; under DangerZone (Processed2472 bit 15,
  set off board by the animated board |X.y| > 0.71 at 82BD8CB0, TU3 has it on most off-board ticks) SkeletonCollision 82BD4A30
  keeps those contacts, its timer pins mUnrideableContact at 0 and SkeletonDrives::Update 82BEB488 puts head/arms (mask 1-5, 7-9)
  on the soft collision drive (mode 3, root channel strength 0). TU3 culls assembly then per-part group (8277AF90, 8277BD40..BD7C).
- Fix: `src/deck_lab.cpp` per-part world cull restored (assembly AND pair_group). K5' precondition met: 077cf08's PhysicsAir/KnownAir
  Enter requests 7/6 reset the groups at the mount. research/SKATE3_PHYS_REPORT.md P5/K5' updated.
- Verified (hidden, Easy, University): TU3 tu3-20261101-192030 D-pad roll replayed with the board dropped
  (`scripts/offboard_gestures_roll.txt`, `--gesture-selections 18,7,12,10`): weight stays 1, hands track like on board (1 tick,
  0.002 m), hand height vs TU3 0.14-0.16 -> 0.05-0.07 m. Frames/video: private/offboard-gestures/. ctest 160/160 (needs the `work`
  junction + `-DSKATE3_RESEARCH_GESTURE_TESTS=<main>/build-vulkan-debug/Release/skate3_gesture_tests.exe` in a worktree).
  37 scripts before/after: 30 identical, 7 changed only in off-board stretches (6 offboard_*, ollie_kickout), same outcomes
  (phase, launches, landings, final state; end speed within 0.01 m/s). TU3 run-mounts (182128 8434 / 2300) still land:
  8434 lands 1 tick later than before (201 x24 / 100 x22 vs TU3 22 / 24), 2300 identical.
- Not found / open: gesture selection, timing and clips were already TU3 (CharacterGesture 82BAA320). The user's clip came from the
  playtest build; not re-checked in a live session. Diagnostics: `--parts-trace` (PARTS / TARGETS with weight / WTARGETS),
  `--gesture-selections U,D,L,R`.
PLAYTEST BUILD 581947 (2026-11-09, Claude coordinator; user: "right we should have the last 4 bugs merged can we build the
playtest now please", "dont zip tho"): build-dist\Skate3Native-playtest refreshed in place, NOT zipped.
- Main 29a2a83 = 430589's b337a8d + drop-ins (0a30497), manual-pulldowns (200953c), code-review (2f5444e, 10 fixes),
  save-icon (a8eb511), all merged by their sessions on the user's word; then merged here: replay-topbar (3b00888 = the
  session's trial merge e2ec71d onto a8eb511, HANDOFF only), manual-distance (4203def, HANDOFF only) and back-replay
  (29a2a83). back-replay conflicted in assets/src/replay_editor.cpp with the code review's update_buttons split:
  kept main's update_buttons / tick and added back-replay's hold_buttons (+ its button_levels helper) in front.
- build-main 29a2a83 Release: build clean, ctest 162/162.
- _internal\skate3_deck_viewer.exe md5 d42445657086 (was 7b534031f767 = 430589); _internal\skate3_controller_config.exe
  md5 0927a4d7ceae (was ab9e967311f2; pad_manager / pad_mapping changed). launch.bat BUILD_ID 581947; README title and
  console line, "NEW in 581947" list. No data files changed. Previous exes / launch.bat / README in the coordinator
  scratchpad playtest-before-581947.
- Smoke: C:\S3PT run.bat --hidden --no-controller --replay-trace --menu-input "300:replay,700:quit" (save, config.ini,
  last_run.log copied aside): exit 0, FE push ReplayEditor, SHUTDOWN clean, 0 validation messages; profile and
  config.ini unchanged, last_run.log restored. The controller config app was not started (it opens a window).
- Not in this build (branches, not merged): offboard-gestures (needs eb5188c, now in main), cheat-codes, world-dmos
  (includes dropper-held), pop-hunt (research / tools only). Main not pushed (origin/main 5039f9e).

SAVE ICON PLACE (2026-11-09, Claude side session save-icon, branch `save-icon` off main df7608b, rebased onto main 200953c;
merged into main 2026-11-09 after code-review 2f5444e (user: "merge this in and delete this branch and folder"; only HANDOFF.md
conflicted, with the drop-ins / manual pull-downs / code-review entries: all kept), NOT pushed; branch, worktree `..\skate3-save-icon` and its build-save-icon deleted; playtest NOT rebuilt (user does it
after the other merges); user: "when not coming out of edit skater it sits in the bottom left but like when coming out of edit
skater its in the centre look into the logic that decided its location"). Full evidence: research/SAVE_ICON.md.
- TU3 (RECOVERED): every memcard write shows the icon via Sk8IFEMemcard::ShowMemcardActivityIcon 82522310 ->
  FrontEndManager::EnableAutoSaveTag 825DF4F8 -> autosave.apt _global.Save_EnableTag(FrontEndManager+0x1A0 ? "true" : "false").
  "true" plays the root's "central" section (stage 640,360); anything else "corner" (1148,630 = BOTTOM RIGHT, less
  Screen_EdgeOffset in 4:3). +0x1A0 is set by FrontEndState_CaC::Shutdown 82603358 (Edit Skater's Finish) and cleared when the
  CAS shutdown op ends (825FAAF0 case 2) / CaC::OnUpdate state 3; Keyboard, Options, Replay Editor, Extras' cheat codes,
  MagazinePromo and an online state also set / clear it (table in the note), nothing in gameplay does. While central, +0x14B makes
  main.apt's "fadebackground" custom control draw (0,0,0,0.8) (CustomControlRender 825D4828, colour 8232FA80). The icon stays
  until the write is done and > 3.0 s since it first appeared (OnUpdateIconVisibility 825223F0). PS3 BLES autosave.apt / main.apt
  are byte-identical to the 360's. The user's RexGlue capture 2026-11-01 17-50-26 shows the Edit Skater exit centred on black.
- Port before: always "central" (the host jumped the root label), 2.0 s from the latest write, a 0.5 s tail; Save Park / My
  Parks delete showed no icon; after Edit Skater the arrival scene's new host dropped the icon after ~8 loading frames.
- Changed: assets/save_icon_state.hpp (new: the +0x1A0 flag, notify_write captures it at the write); save_indicator.hpp/.cpp
  (show(central) calls the movie's SetSavingVisible(true, "true"/"false"); 3.0 s from the first write and 2.0 s from the latest;
  the 0.8 black quad while central; State / restore; wider than 16:9 the corner goes to the HUD's screen edge, INFERRED port
  extension: apt_hud_edge_offset, host sets root _x = -offset); profile_save.cpp (notify on write); create_skater.cpp (Finish ->
  set_central(true)); main.cpp (cleared after the CAS final build; adopt_save_icon when the next scene's host does not adopt the
  loading screen; --save-icon-shot PATH capture hook); pause_menu_host.hpp (poll + log SAVE_ICON shown central|corner / hidden,
  adopt_save_icon, the capture hook); park_session.hpp (Save Park + delete notify); tests/rendering/crossbar_tests.cpp
  (test_save_icon, 17 checks: places at 16:9 / 4:3 / 21:9, dim, timer, flag capture).
- Checked: build-save-icon Release; ctest 161/161 (asset_loading 1661 checks, main 1644). Hidden runs from a scratch run folder
  (`..\skate3-save-icon-run`: private\cas copied so the CAS exit could not touch the main tree; scratch profile copies):
  gameplay --autosave-at 200 -> "SAVE_ICON shown corner", bottom right at stage (1148,630); team-screen profile write -> corner;
  Team > Edit Skater > Back > Yes (`--menu-open 1 --menu-screen MyCareerTeam --menu-input "150:select|200:back,260:select|"`)
  -> "SAVE_ICON shown central", centred on black in the loading screen and the arrival scene, hidden there after 3 s; 4:3
  (1024x768) corner at 1012; 21:9 (2560x1080) corner at stage 1329. Contact sheet: side-session notes save-icon-shots.png.
- Assumptions / not done: the user said "bottom left"; TU3's data (both consoles) and the capture's loading wheel (same clip, same
  corner) say bottom right, so the port follows the data. Save Park / team-screen corner placement is INFERRED (the keyboard has
  closed before the write starts; frame order not traced). The 2.0 s write time for content saves is INFERRED. The dim is drawn
  just under the icon (TU3: under popups and the _level1 HUD too). Options / keyboard / Replay Editor / cheat-code / MagazinePromo
  centre cases have no port save yet (cheat-codes branch: set_central(true) at the code's effect, false when Extras closes).

CODE REVIEW OF THE RECENT WORK (2026-11-09, Claude side session, branch `code-review` off main df7608b, worktree
`..\skate3-code-review`, build dir `build-review`; user: "have a worker go over all of our recent code and double check shi").
Merged into main 2026-11-09 after drop-ins and manual-pulldowns (user: "merge this in and delete this branch and folder";
only HANDOFF.md conflicted: both entries kept), NOT pushed; branch, worktree and build-review deleted; playtest NOT rebuilt
(user does it after the other merges). Scope: main since 2026-11-06 (62 commits) and the unmerged branches manual-distance, back-replay,
manual-pulldowns, drop-ins, offboard-gestures (each vs main). Eight Sonnet reviewers read it area by area; every finding below
was checked here against the code (and TU3 where it is about fidelity, IDA copy research/private/tu3/symbols/sk83_tu3-review.i64,
scripts in research/private/tu3/symbols/review/); unconfirmed ones were dropped (list at the end).
- FIXED on `code-review` (one commit each):
  - da0508e Replay Editor recording out of order after every respawn (high). The recorder stamps frames with (DeckLab ticks - 1 +
    alpha) / 60 and DeckLab::reset (wipeout teleport, Go To Marker, debug-camera spawn: drop / drop_at) sets the ticks to 0, so the
    ring went [0..t1, 0..t2]: first() / seconds() covered only the time since the last reset and sample()'s binary search ran on
    unsorted frames. The recorder now keeps its own clock (a backwards cut continues one step after the last frame; DataSysMan
    records on through a respawn). Hidden run (University, --debug-camera-test 150,210, editor at 360, RB play): before take length
    5.05 s, only the respawn spot; after REPLAY_RECORDING 298 frames 10.40 s in time order, the playback goes through the ride
    before the respawn and cuts to the respawn spot at 5.4 s. New ctest replay_recorder_tests.
  - a0987b4 Replay Editor: the press that closes the help / a popup became a new press for the editor on the next tick (the
    editor's button records froze while the popup had the pad): B closing the help opened the Quit popup, A confirming Delete clip
    went on into the effects menu. The records now follow the pad without firing keys (cInputPad::Update 0x82966F30 runs whatever
    has the focus). Hidden run (editor 300, Start 340, B 400): before help 1 -> popup 1; after help 1 -> nothing open.
  - 860d5f0 Replay Editor (RECOVERED from TU3): 0x82613988 ends the instant replay's follow camera (+176 flag, ICELITEController::
    EndSetup) on A / RB / the key jumps; the port's A / RB left the setup open (its temporary cut stayed as a clip). And the
    100-marker limit 0x82613500 counted every key ever made: ICELITETake::Delete 0x82C89528 removes a deleted clip's keys
    (ChangeSize -1 / -2), Channel::remove_boundary did not, so ~25-50 placed + deleted clips blocked all new markers;
    Channel::live_keys() now counts the used keys. Test: 60 placed + deleted hard cuts leave 2 live keys of 122. Hidden run
    (editor 300, LT scrub back, right stick 390 = follow camera, A 440): before the edit timeline kept 2 clips (the temporary
    cut), after 1. Not ported: the instant replay's key jumps (keys 18 / 19 in 0x82613988).
  - eacc101 Park editor: a park load resets the undo history and the park's DMO bodies. TU3's world unload 828A2A08 -> park
    backend reset 82511688 (RECOVERED) empties the history (82516D20(P1+600)) and the DmoSimManager (82883D48(.., 0, 1, 1)). The
    port kept both: Undo after a My Parks / template load restored the previous park's pieces into the new one (serials clash,
    from_saved restarts at 1), and dmo_physics bodies keyed park_body | serial took over the new park's objects with the same
    serial (wrong shape / pose / collision, the new object got no body). Also: history entries now keep the teleporter slots
    (block E: TU3's entry is the saved park block, 82516E18 / 82514318), and after an undo into an older editor session's
    snapshot its start marker becomes this session's marker (the history outlives OnEnter 825C79E0; the port's marker gets a
    new serial each session, so leave_editor lost the park start and saved the old marker as a piece).
  - f29994a Park editor per-tick cost: while an item is held the placement tests ran world_bounds over every triangle of every
    pool piece's model several times a tick; the model now carries its triangle box (same results).
  - f326c53 Renderer UB: the retained map-layout cache (RetainedMapPipelines) did not keep the park foreground / mask / character
    mark and DMO ghost pipelines built on that layout; after a round trip between maps with different texture / cube capacities
    they were the other map's and were bound with this map's descriptor set (incompatible set layout). Saved / restored /
    destroyed with the layout now; the shadow alpha casters keyed by the layout handle are purged when it is destroyed.
  - d155118 Controllers: a failed PS pad output write was retried on every worker pass (up to 50 ms each, one worker for all
    pads): now 1 s back-off, lightbar setup marked sent only on success. normalize_stick_deadzone: an anti-deadzone above the
    handler's thumb maximum (allowed by the yml reader) sent a negative float to an unsigned cast; clamped to 0..255 first.
  - 21fc2a5 tools/make_playtest_zip.py also bundled this machine's _internal\private\career-progress.s3host (launch.bat passes
    no --career-progress-save) and _internal\last_run.log; both left out now. The script was not run.
  - b4a99de Park saves: parse_park_body / parse_park_block resized to a u32 count from the file before reading (a corrupt count
    allocated gigabytes before failing); counts are checked against the bytes left first.
  - eb5188c Skater collision: restore_normal (SetUpNormal 82BE7280, the teleport) and apply_ragdoll_properties (82BE6D60) set only
    assembly_group, so after a respawn / bail from off board the legs / torso kept the biped groups 17 / 18 (part_group) for the
    board / skater and pedestrian pairs until the next air Enter. Both clear part_group now (INFERRED from the port's own
    "set_group writes every part" model; part_enabled left as is, not checked in TU3).
- Checks: build-review Release (all modules ON, -DSKATE3_RESEARCH_GESTURE_TESTS = main's build-vulkan-debug gesture exe) clean
  (/W4 /WX); ctest 162 / 162 (161 + replay_recorder_tests). 37-script harness (tools/deck_viewer/scripts, hidden, University,
  Easy, --frames 5, --advance-ticks 60 where the header says; scratch profile / career save), main df7608b exe vs this branch's
  final exe (and vs the build after the first seven commits): 37 / 37 identical tick lines, SCRIPT_DONE and summaries, all exit
  0, 0 graph diagnostics, 0 validation messages (wall-clock lines excluded: _ms timings, CAMERA_CHECK, SHUTDOWN presented=, the
  FOOT_IK summary that counts the real-time ticks after the script). No script reaches a respawn, the editors or a park, so the
  harness only shows the fixes leave riding unchanged. Evidence logs in the session scratchpad (runs\, harness\).
- Confirmed, NOT fixed (for a follow-up):
  - Renderer per-frame stall: dropper_live::physics_tick (main.cpp ~730) calls rebuild every frame while any DMO body is awake;
    upload_dynamic_props then does two upload() calls, each vkDeviceWaitIdle + a new device-local buffer + a staging buffer and a
    queue-wait submit (vk_renderer.cpp upload / upload_dynamic_props). Needs persistent per-frame host-visible prop buffers.
  - tools/controller_config: the manager logs from the HID worker and the UI thread into one static std::ostringstream (data
    race; the viewer logs to std::cout, which is fine). Low.
- Unmerged branches (not edited; for those sessions):
  - offboard-gestures 55a5eb4 src/deck_lab.cpp:299 (world cull now reads pair_group): with main's restore_normal / ragdoll not
    clearing part_group, a respawn or bail from off board left the legs / torso culled against the WORLD (fall / ride through it).
    eb5188c on this branch fixes it at the source; merge it with (or before) offboard-gestures.
  - Checked and fine: manual-distance (feet = metres x 3.0 is TU3: 824FE848 fmuls by 0x82063B08 = 0x40400000 in tu3-mapped.bin;
    thresholds by position = the documented 82DAC710 indexing), back-replay (the mission sign-up modal is refused through
    entry_model.view = modal(); Back is no longer the HOST reset once 150 frames are recorded, which is TU3's Back), drop-ins
    (put_on_ground through 82D31D1C -> 82D75AC8 matches TU3 instruction for instruction, no extra precondition). The reviewer
    found nothing in manual-pulldowns (Processed160 / 352 sign from 2468 bit 20, composed the same tick); not re-checked here.
    Low, not shown to matter: drop-ins' edges() / candidates() now run a grind octree query and allocate per call each off-board
    tick.
- Dropped after checking (not bugs or not shown): debug-camera B still held after the spawn; zip `with_suffix` on dotted
  names; config.ini BOM / tiny max_fps; no comply rewind also on the HandPlant 600 entry (consistent with the commit's own
  t / t+1 reasoning); prepared_jump_controls never reset (TU3 zeroes it only in the ctor, per the code); Road camera branch
  order / XZ-only test (documented port scope); landing heading re-derive (intended); park_validity save edge cases (sorted
  INDEX, empty DDATA); a carried world-spawner prop keeping grind rails; grind set_placed throwing mid-update (retail rails are
  well formed); the replay camera guard for takes under 3.7 s (matches the port's TU3 order); controller log spam, Shift
  binding names, keyboard handler while typing, slot moves on hot-plug (design / not shown).

REPLAY EDITOR TOP BAR (2026-11-09, Claude side session, branch `replay-topbar` 0db4117 off main df7608b; merged into main
2026-11-09 (user: "merge this in and delete this branch and folder"; only HANDOFF.md conflicted, with the manual pull-downs and
drop-ins entries: all kept), NOT pushed; branch, worktree `..\skate3-replay-topbar` and its build-topbar deleted; playtest NOT
rebuilt (user does it after the other merges); user: "replay editor top bar renders incorrectly compared to retail, check your
work and dont guess"). Two differences proven and fixed; details, addresses and labels in research/REPLAY_EDITOR.md section 6
"Top bar":
- Draw order: the port drew the clip bands and markers after the whole movie, over the In / Out heads, playhead, ticks and
  bottom line. TU3 draws the custom control "CustomTimeline" (mCustomRender, root depth 1) in its own slot of Apt's render
  list (AptRenderableCustomControl 0x82E82780, AptRenderListSet::Render 0x82E85D00 in order, CopyFromSprite 0x82E84768),
  under mReplay (depth 3). New generic hook `AptHost::custom_control(type, draw)` called from `AptPlayer::emit` at the
  control's slot (apt_renderer.hpp / .cpp); `ReplayEditorScreen::custom_control` draws DrawHardCuts / DrawMarkers there.
- Lit band: DrawHardCuts 0x82508E08 lights the current clip only when the playhead is off every marker and the mode is not
  5 (instant replay); the port always lit it.
- Checked and already right (no change): TU3 draws no geo LINE units (GenerateUnit 0x825D5DC8), same blend state as Apt
  shapes (dword_83068094), marker quad + UVs (0x8309A770 from 0x82F72488), band y 3..30 / x = param x 817, colours.
- Evidence: the movie data (port readers), IDA copy `sk83_tu3-replay-topbar.i64` (dumps `symbols/replay-topbar/`), and the only
  retail capture of the editor found: Instant Replay in `M:\videos\channel shit\DRK\clips\tls\bowl random speed glitch\
  lSAMl_Skate3_20220903_20-31-13_Trim.mp4` (paused 13.0 s: dim band, crisp ticks; playing 11.0 s: lit band). The fixed port
  matches both. Comparison sheet (retail / before / after): side-session notes `replay-topbar-compare.png`.
- Checks: build-topbar Release clean; ctest 161 / 161; hidden runs (University, Easy, `--menu-input` replay + `rpad=`):
  instant replay paused and playing, edit timeline off / on a new marker, Pro Edit Menu (bands hidden), Follow camera edit;
  SHUTDOWN clean, 0 validation messages. After the merge onto main 200953c: build-topbar rebuilt clean, ctest 161 / 161
  (serial).
- Not verified: edit timeline and camera views against retail (no capture); the dimmed-button alpha during playback (retail
  looks slightly fainter; not measurable from the video, the movie script sets it in both).

MANUAL PULL-DOWNS (2026-11-09, Claude side session manual-pulldowns, branch `manual-pulldowns` 3f9aa9b off main df7608b;
merged into main 2026-11-09 (user: "merge this in and delete this branch and folder"; only HANDOFF.md conflicted, with the
drop-ins entry: both kept), NOT pushed; branch, worktree `..\skate3-manual-pulldowns` and its build-mpd deleted; playtest NOT
rebuilt (user does it after the other merges); user: "pulldowns still dont work properly in nose manual", "they are working
when just doing normal tricks just not out of manuals/nosemanuals"). Full write-up: research/PULLDOWNS.md "Pull-downs out of
manuals / nose manuals".
- Cause (RECOVERED, TU3 listing): 82D93618 builds the pull-down push from Processed352 (side = cross(up, 352), forward =
  cross(side, up)) and its 2488 bit 28 branch from Processed160. PrepareBoardToolkit 82C013F0 writes both as the EFFECTIVE
  forward: 352 = deck Z x Processed2620, 2620 = Processed2468 bit 20 (board flipped) ? -1.0 : +1.0 (82C01528..C01544,
  constants 8216DEE0 / 8231A844), multiplied at 82C015BC..C015E4; 160 = GetEffectiveTransform 82C01BF8 row 2. Our two 82D93618
  call sites passed the RAW deck Z ("old HOST values"), so whenever the board was reversed under the skater (after a shove-it,
  a 360 flip / laser flip / 360 inward heelflip dark catch, a dark-to-light shuvit...) the pull-down pushed BACKWARDS (and a
  sideways push was mirrored). S2 (Skate 2 port's Skate 3 physics) already uses the toolkit's effective forward.
- Why "out of manuals" (INFERRED, written down because the user is away): the code path is not manual-specific; the user's
  manual lines are dark-catch chains. Their playtest log (build-dist ... _internal\last_run.log, 430589) has 116
  `Takeoff.FromManual` pops, 64 with the board reversed, landing in a nose manual and flicking the next nollie flip 1-3 ticks
  later (mostly via NoseManual.Out). Everything else on the manual pop path matches TU3: PrepareJump fires on the FromManual
  _G clip's first tick and launches 5 ticks later (TU3 traces: every TrickFromManual pop +5, normal pops +13, port the same);
  physics_jump has one layout; with a normal board the port already gave the push out of both manuals.
- Fix: tools/deck_viewer/main.cpp, both 82D93618 call sites (GroundAnimation game owner; --host-air-owner takeoff) put
  deck Z x control sign (2468 bit 20 / out.board_flipped) into Processed160 and 352. Nothing else changed.
- Port before / after (hidden, Easy, University, scripts research/pulldowns/manual/, lsfwd minus ls0 = deck speed 10 ticks
  after landing), board reversed by a pop shove-it first: tail manual -> Ollie -0.542 -> +0.522, nose manual -> Nollie -0.575 ->
  +0.511, tail manual -> Laserflip -0.605 -> +0.605, nose manual -> N_Laserflip -0.540 -> +0.549, plain pull-down Ollie -0.609
  -> +0.544 m/s. Normal board (unchanged, line-identical): +0.521 / +0.512 / +0.602 / +0.555 / +0.544. Pop heights / timing
  unchanged; neutral-stick runs line-identical.
- TU3 recordings (supporting, research/pulldowns/tu3_launch_push.py, 16 TU3Trace files, 326 launches): TU3 players held the
  left stick sideways, not forward; the sideways push keeps its side whether the board is reversed or not (stick right +0.385
  flip 0 / +0.173 flip 1, stick left -0.187 / -0.507 m/s), as the effective forward predicts. No TU3 recording has a manual pop
  with the left stick forward, so the reversed-board forward push itself comes from the listing.
- Checks: build-mpd (fresh cmake, Release, animation / deck / feature / missions / viewer ON) builds clean; ctest 161 / 161
  serially (main now has 161 tests incl. the controllers pad test; one --parallel 4 run failed animation_pose_candidate
  "Missing frame refused", which passes alone and serially: a parallel collision, not this change). Regression, the 37
  tools/deck_viewer/scripts with the fix: all SCRIPT_DONE, 0 graph diagnostics; only trick_tour pops with a reversed board
  (2 of 9, stick neutral) and it is line-identical to the before build, as are push_ollie_kickflip_tre180, shuvit_push and
  spin180_16 (the other scripts never pop with a reversed board, so 82D93618's inputs cannot change). Two runs
  (spin180_16, f0_pd_Ollie_lsfwd) hit a Vulkan device-lost (vkQueueSubmit2 -4) after the scripted part had shut down (shared
  GPU); their reruns exit 0 and are identical. Before-exe copy and all logs: this session's scratchpad (runs/, before_bin/).
- Try it: pop shove-it (or a 360 flip / laser flip dark catch), land, nose manual, hold the left stick forward, nollie or
  nollie flip out: the pop now gains speed instead of losing it. build-dist / the playtest are untouched (coordinator's call).
- Not verified: the user playing it; a scripted 1-tick Kickflip / N_Kickflip flick leaves the manual before the trick in both
  builds (Manual.Out / Idle, no pop), so the flip cases use the user's Laserflip / N_Laserflip patterns.

DROP INS (2026-11-09, Claude side session drop-ins, branch `drop-ins` d7cf213 off main df7608b; merged into main 2026-11-09
(user: "merge this in and delete this branch and folder"; clean, main had not moved), NOT pushed; branch and worktree
`..\skate3-dropins` deleted; playtest NOT rebuilt (user does it after the other merges); user (playtest 2026-11-08): "drop ins dont
work", no other details, user away, so the call was made from TU3 code; no TU3 recording contains a drop in). Full write-up with
addresses: research/DROP_INS.md.
- TU3's drop in is the off-board one (MotionGraph Motion/Mount/Ground/IntoDropIn): off the board, standing within 1.5 m of an edge
  with the board in hand, Y -> Into.BigStep / SmallStep / NoStep (walks to the coping, IsAnimInterpToEdge) -> Cycle (board on the
  coping, BipedBoardOnGround) while Y is held -> release Y: TryToLeave -> OutOfDropIn (DROPIN_STAND_OUT) -> PhysicsGround / the tipslide
  drop in (GrindTipslide 402, Grinding.DroppingIn.Nose, DROPIN_RIDE_CYC) -> riding. Stick back while holding Y: BackToLoco.
- Four breaks, all fixed (RECOVERED from the TU3 listing / sk83_tu3 copy sk83_tu3-dropins2.i64):
  (1) DistToEdge (OffBoard 116, 82BA8238) was always 1e10, so Y at an edge was a plain IntoMount: TU3's level edges are the grind
      data (82D32808 Ground geometry, 82D81610 contact toolkit and 82BFB6F8 respawn all call GrindData::BoxTest 82C1EAD8), but
      retail_collision_world (as the Rust reference's) authors no static edges. board_world::BoardWorld::set_grind_box_test: the
      off-board / respawn worlds now query the map's grind provider (StaticProvider::query: octrees in order, placed objects / park
      pieces, 40 cap); `--host-offboard-edges` = the old behaviour (no edges).
  (2) 82C20C08 blocks on CollResults[5] (the raised cross line); the port (from the Rust reference's consume.rs) tested line 4 (the
      centre line), which grazes every coping whose spline sits on the deck corner: kind 3 "impossible", still no DistToEdge.
  (3) MotionGraph IsArmChannelPlaying (82BA84F0: channels GestureBoth / GestureLeft / GestureRight / Shove) and
      IsDropInWithoutTransition (82BA4268: grind output byte 325) were unsupported: on releasing Y "Unsupported MotionGraph
      condition", "GRAPH_SKATER stopped: static bind pose", then a segfault. Both ported (animation host + grind publication 325).
  (4) BipedBoardOnGround (2484 bit 0) ran StopController (Controller+452 off) where TU3's 82D31D1C calls 82D75AC8 (hand drive off,
      hook linear {Globals+12, 0, Globals+912, 2} + HookEnableAngularDriveSoft, SetStandard, volumes, 448 = 5, system stays on).
      With the system off the later Hold could not be let go at 500 -> 100: the board stayed on the hand drive, the board-locked
      root and the hand dragged each other to ~14 m/s, bail. board_possession::State::put_on_ground (the Rust replay test keeps the
      reference's Stop through ground_board::update_possession<true>).
- Diagnostics: `--offboard-trace` adds OFFBOARD_EDGE (OffBoard 116, contact flags / position) per Biped tick. Scripts (subfolder,
  not in the 37): tools/deck_viewer/scripts/dropin/dropin_hold.txt / dropin_tap.txt (spots in the header).
- Verified (hidden, University, Easy, after --advance-ticks 60): far skatepark quarter pipe (coping z -623.54), BigStep hold and
  tap, SmallStep from 0.45 m, the side quarter pipe (x 419.44): IntoDropIn -> Cycle -> OutOfDropIn, OFFBOARD summary `holds 1,
  let-gos 1; controller 448 0 system 0`, no wipeout, rolls into the bowl (deck y 97.1) and ends riding. The 0.45 m spot goes
  500 -> 501 -> 200 -> 201 -> 402 GrindTipslide, Motion.OnBoard.Grinding.DroppingIn.Nose. Hold Y + stick back: BackToLoco ->
  Locomotion.Stand.WithBoard, board back in hand (448 1, system 1). Before (main df7608b exe, same script):
  Mount.Ground.IntoMount, the board rolls off the coping. ctest (build-dropins, Release, all modules ON): 161 / 161 (153 plus
  the 8 anim_input_research_gesture_* tests after -DSKATE3_RESEARCH_GESTURE_TESTS=<main>\build-vulkan-debug\Release\
  skate3_gesture_tests.exe; the same 161 names as build-main). 37 scripts (main df7608b build-main exe vs this branch,
  --hidden --advance-ticks 60 --frames 1): 37 / 37 exit 0 with identical end state, landings, launches, diagnostics, final deck, possession summary and
  state sequence; offboard_* logs identical apart from offboard_grind_runout's respawn checkpoints (the respawn edge test now sees
  the planter's grind edge and skips 3 spots next to it: 19 instead of 20 recorded).
- Still open / not verified: (a) BigStep release goes 500 -> 100 -> 103 / 200 flapping, the board tips in through KnownAir and lands
  riding; the DropIn tipslide is found from the 8th tick but GroundAnimation / PhysicsAir do not select grinds, and on the one 100
  tick the board (still DROPIN_STAND_OUT's nose-up pose) is ~7 cm off the coping along its up (82D89428 allows 6 cm). Whether TU3
  reaches DroppingIn there is unknown without a recording. (b) SmallStep from ~0.8 m: the contact toolkit (now seeing edges) drops
  the support bit 0.24 m before the coping and Ground launches BipedAir mid-step; the skater falls in and lands riding. (c) The
  edges also change ordinary off-board walking near ledges and the respawn edge test (TU3 behaviour; in the 37 scripts
  only the respawn checkpoints next to a ledge changed). (d) Next lead for (a): TU3's Skeleton::ProcessAnimAttributes
  82BDA0D0 sets AnimOut+20 bits from the clip tags DropInLock 0x1000000 (published at tick 308, board onto the coping) and
  DropInRelease 0x800000 (tick 397, after the switch), plus OB_DropIn 0x400000 and IsTakeDownByBoard 0x2000000. The port ignores them. The only reader found in the
  physics ranges is Update5_ProcessOutput 82DB6EC0 copying DropInRelease into a PhysOut byte (+52 -> 62), i.e. for the graph,
  not physics; DropInLock's reader was not found. The on-board slow roll off a coping is not a TU3
  DropIn (82D89428 rejects it once the nose dips), so it stays a plain roll-off.

MANUAL DISTANCE COUNTS UP LIVE (2026-11-09, Claude side session, branch `manual-distance` off main df7608b, worktree
`..\skate3-manualdist`, build dir `build-manualdist`; user playtest 2026-11-08: "manual distance should count up not after
landing"). Not merged, not pushed. Full TU3 evidence: research/TRICKDISPLAY2_HUD.md section 8.
- Cause: the port showed the "Manual Distance <n>" big-trick popup only from the metrics_finished event (the tick the
  manual ends), so it appeared once the manual was over, and always in metres. TU3 feeds it every tick.
- TU3 (RECOVERED, IDA copy research/private/tu3/symbols/sk83_tu3-manualdist.i64, script manualdist_dump.py):
  GroundCollector::FillPhysOut 82DAB5E8 publishes the live manual arc distance (Scoring2 +0x3C) every ground tick and
  GroundCollector::UpdateScoreThresholds 82DAB588 sets threshold 0 = fsel(live - finished-this-tick). The PhysOut is
  re-copied from a default every tick (sub_82DE53F0 from PhysicalPlayerHiLOD::Update5_ProcessOutput), so thresholds are per
  tick, not a running maximum (SCORING_1TO1.md corrected). BigTrickUpdate 82773418 (every tick) -> TricksBackEnd::AddBigTrick
  82501A70: restarts the entry's 2000 ms and keeps the largest value (max 3 big tricks up). sub_82500EB0 (TricksBackEnd vtable
  +0x14, 16 ms per game tick from FrontEndManager::Update(0x682)) ages the 7 slots and calls ContextTrickDone on the 16th dirty
  update, so the number refreshes every 16 ticks (256 ms) and the popup stays 125 ticks after the manual ends. Text =
  ID_SCORETHRESHOLDTYPE_MANUAL "Manual Distance {0:distance.1}" through FEBackEnd::ProcessDistance 824FE848: imperial profile
  (ProfileBackEnd +0xA8 != 0) = metres x 3.0 + ID_COMMON_METRIC_NEW_FEET ("ft"), metric = metres + ID_COMMON_METRIC_DISTANCE.
- Port: ScoreState::ground_manual_distance / ground_powerslide_distance (src/scoring.cpp fill_state = +0x3C / +0x44);
  tools/deck_viewer/score_feed.hpp: per-tick thresholds, BigTrickUpdate, TU3's 7-slot list (AddBigTrick; the entity popups
  through UpdateContextTrickLanded: one per group, max 3), 16 ms ageing, the 16-update ContextTrickDone cadence, and
  ProcessDistance with the profile units (main.cpp passes menu->game_settings().units every tick). Powerslides get the same
  live popup (same TU3 function). The log line is now "SCORE big trick <text> @tick N", printed each time the shown text changes.
- Checked: build-manualdist Release clean; ctest 161 / 161 (configured with -DSKATE3_RESEARCH_GESTURE_TESTS = main's
  build-vulkan-debug gesture exe, as build-main); scoring_retail_tests now also checks the published manual distance follows
  the arc every tick and is 0 after the manual ends. Hidden University Easy run, script research/private/manual-distance/
  long_manual.txt (3 pushes, tail manual 300 ticks; scratch profile copy, imperial): new build logs "Manual Distance 35.4 ft"
  @426, 40.9 @442, 46.4 @458, 51.7 @474, 56.9 @490, 60.1 ft @506 while the manual is held; main's exe on the same script
  logs one "Manual Distance 20.0 m" when it ends (60.1 ft = 20.0 m x 3.0). --record run (960x540): HUD crops in
  research/private/manual-distance/manual_distance_strip.png show the popup climbing 35.4 -> 60.1 ft, holding 60.1 ft about
  2 s after the manual, gone by tick 660. SHUTDOWN clean, 0 validation messages.
- Not done / assumptions: TU3 also refreshes the air thresholds every airborne tick (AirCollector::UpdateScoreThresholds
  82DA9920, gated by +0x95E) and the sequence size every tick (ScoreModule::FillPhysOut, count + 0.1): not ported, those
  popups still appear at landing. GrabTime / AirTime (types 4 / 5, ID_COMMON_METRIC_TIME_FLOAT) are never fed. Entity popup
  text is still the host label (TU3's sub_82502458 formatter not ported). INFERRED: the trickdisplay HUD +140 gate is always
  set; English ',' grouping and printf rounding in FormatNumberInternal; BigTrickUpdate runs before the back-end ageing in a
  tick. A metric-unit profile was not run (the code path prints metres + ID_COMMON_METRIC_DISTANCE). The nose manual in the
  script was too slow to reach the big threshold, so a nose manual popup was not seen (same code path, threshold type 0).

BACK OPENS THE REPLAY EDITOR (2026-11-09, Claude side session, branch `back-replay` off main df7608b, worktree
`..\skate3-back-replay` (junctions private, work, research\private, src\generated -> main), build dir `build-back-replay`; NOT merged,
NOT pushed; user's playtest bug "back should open replay editor"; user away, calls made from TU3 code, assumptions below).
- TU3 (RECOVERED, full write-up research/REPLAY_EDITOR.md section 1 "Back", agent notes back-replay.md, dumps
  research/private/tu3/symbols/backreplay): Back is not handled by an FE state. StateManagerFrontEnd::ReceiveInput 0x825EC0E8 runs the
  manager's pre-handler 0x825EB998 for every FE keycode first; keycode 1 (AptSelect = Back.pressed, so PS Select through RPCS3's
  layout) sends Flow message 144, the same message as the Start hub's Replay Editor row (only these two senders exist), so FE state 12
  opens with no hub under it. Refusals: ScreenHider fade, teleport + 5-frame countdown, SaveLoadManager busy, loading screen, a popup /
  empty stack, the active state's or the hub's screenState != 0, the SM+0x82 latch, online sessions (except MP type 22), and
  0x8250B8F8 = fewer than 150 (0x96) recorded DataSysMan frames (2.5 s of 60 Hz ticks). No skater / challenge checks (on board, off
  board, bail, air, challenges all allowed). Inside the editor, instant replay mode 5 with the UI hidden takes Back as the editor menu
  (0x82613988 case 1; X does nothing there); UI shown: Back ignored. Exit = the menu / quit popup -> Flow 145, as before.
- Port: viewer/examples/pause_menu_host.hpp `back_replay_refusal()` + Back in `frame()` -> `PauseFrontEnd::open_screen_alone
  ("ReplayEditor")`; the editor's exit closes it back to play (recording cleared, as before). assets/src/replay_editor.cpp: the
  UI-hidden menu key is Back in instant replay (was X), `hold_buttons()` marks the buttons already down at open as held (global
  cInputPad records: the Back / hub A that opened it has no new edge; before this a held A on the hub row dropped straight into the edit
  timeline). Controller layer: `--virtual-pad-input "FROM-TO:select+cross,..."` (ManagerOptions::virtual_input) scripts the virtual PS
  pad; pad_input_tests checks a scripted DualSense Select arrives as Back 0x0020. `--replay-trace` now also prints BACK_REPLAY lines.
- ASSUMPTIONS (INFERRED): LB held / the LB quick menu open refuses Back (825EC0E8 sends input only to a HUD-popup state when one is up;
  taken to be hud2/hudphonelist, whose Back row stays Reset All Props); the challenge poster, end-of-challenge screens, free skate
  options and CAS count as "an active state with a screen". NOT ported: the teleport / save-busy / online / Flow-type-20 refusals and
  0x8250B8F8's FEMgr mode word + list test (no port state); Back's FE cue 0x394015B6_8783BE9E (record name not recovered, not played);
  Back = DebugResetWorld input event 4 to the skater graph (TU3 effect unknown). The Start hub row is not gated by the 150 frames
  (0x8261E208 is a generic row-enabled fallback, not clearly the row's rule).
- Checked (hidden, University, Easy, scratch profile, build-back-replay Release): xbox scripted pad (`--menu-input pad=back`): frame 300
  Back -> "BACK_REPLAY open ... 298 recorded frames", FE push ReplayEditor (no crossbar), mode 5; L3 hides the UI, Back -> quit popup,
  Down + A -> FE pop all (back to play); Back right after -> refused (< 150 frames, buffer cleared); frame 900 Back -> opens again.
  Virtual DualSense (`--virtual-pad dualsense --virtual-pad-input ...`): PAD_STATE Select = 0x0020; refused at frame 20 (< 150 frames),
  same open / popup / exit / re-open sequence; Back while open refused (latch). Gates run: Back with the Start hub up refused, hub
  unchanged; LB + Back refused; the hub route (menu-input replay) still opens and exits. Select + Cross held at open: the editor stays
  in mode 5 for all 100 frames. All SHUTDOWN clean, 0 validation messages. ctest 161 / 161 (= build-main's count; with
  SKATE3_RESEARCH_GESTURE_TESTS pointed at main's build-vulkan-debug exe as build-main has it; animation_pose_stock failed once
  under a parallel run before the fix and passed alone, then passed in the full run).
- Not checked: a real pad on screen; Back while off board / bailing / in the air / in a challenge (no gate exists, so allowed).
DONE (user, 2026-11-09: "make a note that in the config file should have a toggle for dmos"; built on request the same evening):
config.ini `world_dmos = on / off` (tools/deck_viewer/playtest_config.hpp, read with `--config` in main.cpp next to online_speed)
drives `world_dmos::enabled` (the same switch as `--no-world-dmos`, which still wins when given later). Default on: a missing file
is written with `world_dmos = on` and a comment above the DEV banner; an unset or bad value keeps them on (CONFIG lines report it).
Checked hidden: fresh / off / bad. Still to do at the next playtest refresh: the README line (the playtest config.ini gets the key
from the exe only when the file is missing; add it by hand to the shipped config.ini).

CYLINDER / CAPSULE / SPHERE DMO HULLS GET POOL BODIES: THE BIN FALLS OVER (2026-11-09, Claude side session, branch `world-dmos`,
build `.TESTING BUILDS\builds\world-dmos`; follows the pushing entry below). Not merged, not pushed.
- The TU3 rw::collision cylinder (GP type 5) is recovered and ported: GP instance 82ADB780, interval 82ADB4B0, GetMaximumFeature
  82ADA958, the separating direction 82ACFE70 / 82ACFEC8 (GetCandidates 82AD15D0, RimToEdge 82AD02A8, AddLineToEdgeCandidate 82ACFF30,
  ChooseBestCandidate 82AD2710); RimToRim (cylinder pairs) not ported. Full read: research/CYLINDER_GP.md.
- dmo_physics: sphere / capsule / box / cylinder volumes are hull entries; the cylinder / capsule mass branches of 82AE7228. The 27 models
  without a body (bins incl. the University bin, oil drum, keg, mailboxes, benches, barriers, beach ball, garbage bag...) have one now.
- Checked hidden: all world DMOs of the three maps have bodies; the bin tips when pushed, leans toward the skater when pulled, sleeps
  upright after a nudge. world_query_tests 225 checks (new cylinder cases). Open: RimToRim; the drag ends in an emergency exit when the
  skater's body meets the leaning bin.

RETAIL OBJECT PUSHING ON THE DMO'S OWN BODY, HANDS ON THE GRIP, NO RE-SYNC HITCH (2026-11-09, Claude side session, branch
`world-dmos` (worktree `..\skate3-dropper-held`, build `.TESTING BUILDS\builds\world-dmos`, launcher `.TESTING BUILDS\world-dmos.bat`);
user on the world-dmos build: "frame drops still there hands dont attach at the correct point, the dmos dont have physics like falling
over for example the bin and also dmos like flicker"). Not merged, not pushed. Write-up: research/OBJECT_DROPPER.md "Update
(2026-11-09): the grab pushes the DMO's own rigid body".
- Fixed: the old HOST RB-carry block ended every retail grab one frame after Enter (held prop solid again, its pool body woken under
  the stand-in: two movers = the flicker / buggy collision); the world-copy (BoardWorld) rebuild on every grab / release / freeze
  (260..480 ms frames) now runs on a worker (main thread ~0.5..11 ms + ~5 ms swap).
- TU3 (RECOVERED, dumps worlddmo/push1..push14): MoveObject's force / torque reach the DMO's rigid body as RigidBody +0x90 += force
  (an acceleration, not / mass) and +0xA0 = torque (82D9CC78 / 82D9CCF0 via 8275FF00 -> 827601F0); the record velocity is the body's
  COM velocity (GetPartVelocity(0) 82C565C0); DisableHandCollision(5) and the hand IK targets +560 / +576 (0.65, blend +1132) each
  Update; Exit 82D449B8 sends the object nothing. Port: dmo_physics::push, the prop stays solid in the pool while pushed
  (dropper_live::drag_in_pool), the 502 case sets the SkeletonIK hand targets.
- Checked hidden: rail and newspaper box pushes (the box tips onto its side and is dragged, no wipeout), the bin on the stand-in,
  screenshots of the hands on the box, no grab / release hitch; ctest 162 / 162 (before the last viewer-only rebuilds).
- Open: the bin and 26 other models have cylinder (RW type 5) / capsule hull volumes, so no pool body (they stay on the stand-in and
  cannot tip); the TU3 cylinder GP is in the session notes' cylinder-gp.md, RimToEdge / RimToRim numerics still to read.

WORLD DMOS: THE OPEN WORLD'S STREAMED DYNAMIC MAP OBJECTS (2026-11-09, Claude side session, branch `world-dmos` stacked on
`dropper-held` 7a42c7d (off main df7608b), same worktree `..\skate3-dropper-held` and build dir `build-dropper-held`; user: "go through
and get all the dmo data for the world so the maps have dmos now"). Not merged, not pushed. Merging world-dmos brings dropper-held
with it. Full write-up: research/WORLD_DMOS.md (TU3 table, port table, open points); the dump-by-dump read: the session notes
folder's world-dmos-tu3.md.
- Before: the open-world maps had no streamed DMOs at all (bins, benches, newspaper boxes, barriers, rails); only props the player
  spawned or SKATER.P records of catalogue models were live.
- TU3 (RECOVERED; IDA copy research/private/tu3/symbols/sk83_tu3-worlddmo.i64, dump worlddmo/run1 + the earlier pe-* dumps):
  each Sim cell's tDMOData record (0x00EB001D) becomes a streamed locator chunk (82C9B540 -> RegDMOArena 8285B080 ->
  AddStreamedLocatorData 82C4EFF0); AddLocatorsForStreamedLocatorChunk 82C4F228 makes one passive locator per 128-byte entry (id
  +0x60, model +0x70 = the Instance_DMO +0x68 ModelMan key, transform = initial = the matrix; a SKATER.P record of the id replaces
  the transform). Nothing spawns with the cell: CensusMan's round robin (826B71F0) gives the dynamic objects every 4th turn;
  826B7980 with livingworld_census_ranges/dynamicobjects (inner 0, outer 90, cull 100, shift 0) culls live objects beyond 100 m
  (826BAD98) and spawns passive locators within 90 m nearest first (826B9D58: FindNear max 256, budget 49 a turn / 100 on the
  initial fill, skip disabled / attached / deleted (flag 4)); SpawnDynamicObject 826B8830 caps live dynamic objects at 49.
- Port: assets park_world_data `load_world_dmos` reads the world's own Sim stream at map load (base world<Stream>.big or the DLC
  pack); tools/deck_viewer/world_dmos.hpp (locators, census rules, ranges from db.big); main.cpp loads each model's
  parkassets.big 0x<id>.rx2 through the dropper loader (a catalogue item's name when it is one) into the objects and the palette,
  applies the SKATER.P records by locator id (world_spawner::record_transforms), and runs `world_dmo_census` after each frame's and
  each script tick's DMO physics: spawned objects are live props with the locator id (asleep bodies, collision, distance fade,
  grind rails, grab splines, off-board pushing); a culled object's locator keeps its last transform; the dropper's delete of a world
  object = flag 4 (not respawned this session). The HOST world copies (off-board / respawn BoardWorld) now hold every passive
  world DMO at its transform, so census changes only refresh the grab registry (`dropper_live::census_dirty`). The open-world
  distance fade rewrites a fading prop's opacity bytes in place (dropper_live::uploaded / ghost_ranges ->
  update_dynamic_prop_vertices) instead of re-uploading every prop when only bytes changed. Flags: `--no-world-dmos` (HOST
  diagnostic, the old behaviour), `--world-dmo-trace`. New test world_dmos_census (data-free census rules); manifest entry added.
- Checked (hidden, Easy, scratch profile): University 479 entries / 479 locators / 42 of 42 models (375 ms read), initial fill
  +19 within 90 m of the spawn (bins, newspaper dispensers, vending machines, a mailbox) on the ground at their authored
  transforms, 4959 vertices, 4225 collision triangles; DownTown 800 / 40 of 45 models (14 instances have no parkassets.big model:
  Bench_DMO 3, DMO_RailLong_Low 1, MailBox_DMO 6, PicnicTable_Wood 2, TrafficBarrier_DMO 2), +29 then +1; Industrial 180 / 28 of 31
  (18 without: DMO_Glbl_woodenPalette 10, PicnicTable_Wood 5, TrafficBarrier_DMO 3), +14, copies + 36406 passive DMO triangles.
  Moving (University road_push_coast from -127.6,49.6,15.4): culls beyond 100 m and spawns within 90 m while pushing, ~2 ms per
  census change, no full world-copy re-sync. DownTown standing: fade 48 full re-uploads -> 4 full + 43 in-place rewrites.
  `--validation` 0 messages. 37 regression scripts with / without `--no-world-dmos`: 36 / 37 identical SCRIPT_DONE (wallride.txt only
  outside its documented --advance-ticks 60 setup; identical inside it). The user's own PS3 profile copy (2 Pixel Black Box): its 512 records = 328 University + 148 DownTown + 36
  Industrial stream locator ids (confirms +0x60); restore() used to put every record into each district (overlapping bounds,
  510 / 465 / 498 props); now a record belongs to the map whose stream holds its locator; an autosave leaves the leaf unchanged. build-dropper-held Release (all modules ON) clean; ctest 162 / 162
  (world_dmos_census added). Logs and scripts: private/world-dmos/.
- PROVISIONAL / open: 826B9D58's priority / overlap / eviction rules not ported; objects spawn asleep (the BodyState is NOT FOUND);
  no new SKATER.P records for moved world objects (existing ones are rewritten); the 8 models only in the worlddmo.big bundles are not
  loaded (32 instances); no cell streaming in the port (the whole map is loaded, a culled object's locator keeps its transform);
  mission DMOs and DLC worlds not run.

PARK EDITOR HELD ITEMS: COLLISION AND THE GRAB HITCH (2026-11-09, Claude side session, branch `dropper-held` off main df7608b,
worktree `..\skate3-dropper-held`, build dir `build-dropper-held`; user playtest: in the skate.Park editor (LB + B in a park) "when
holding them their collision is extremely buggy and drops frames when grabbing it"). Not merged, not pushed. Full write-up with the
TU3 table and the before / after numbers: research/park_editor/held_items.md.
- Causes (measured in hidden StartPark runs, the new `--park-edit-timing` per-frame lines): (1) pick-up never re-fused the park, so
  the held piece's collision (and a park DMO's own triangles) stayed solid, invisible, where it was picked up; the editor camera's
  sphere casts start at the held item and hit it: the camera sat at 2.5 m instead of its 5 m target, jumping 2.5 / 4.3 / 5 m while
  carrying; (2) every frame the held item moved, the whole park's dynamic props were re-transformed and uploaded twice, each upload
  with vkDeviceWaitIdle and a new buffer (3.2 ms mean CPU + a GPU drain per frame); (3) the grab frame uploaded the collision and
  synced the HOST world copies for no change (84 ms frames vs 34 ms normal); (4) place ran the park fuse synchronously: 1.85 s,
  because the weld compared every vertex with every earlier vertex of its cube-root-of-volume cell (O(n^2)).
- TU3 (RECOVERED from the existing specs, no new IDA): pick-up 0x8287BF78 = AddPiece(ghost 1) held copy + 0x82866838 removal of the
  committed piece (view rebuild); ghosts are never in SkateParkView, so the held copy has no collision; any view change marks the
  view dirty and the fuserJob (0x827762D0 -> 0x827765C0) replaces the fused volume when done (INFERRED: off the game thread; who ticks
  it NOT FOUND); the held item is its own entity (matrix only); DMO pick-up 82882988 removes the DMO; the camera's lines (82886500,
  flags 1) see the GroundPool (static + fused park).
- Fix: park_session::request_collision / poll_collision = the fuserJob (worker thread, its own mesh copy; the result installed when
  the park still matches, a known input reused at once), used by pick-up, group pick-up, release, place, delete, style, undo / redo and
  the editor entry; loads and leaving stay synchronous. park_fuse_weld (src/park_collision.cpp): the same cells, passes, order and
  updates, partners from a 4 x tol grid (exact). Held items moving: park_session::update_ghost_vertices ->
  DebugViewer / VulkanRenderer::update_dynamic_prop_vertices (vkCmdUpdateBuffer between barriers at the next frame's start, no host
  wait). The HOST world copies (off-board / respawn BoardWorld, grab registry, grind provider) wait while the editor is open (the
  skater is unspawned; leaving sets dirty and they sync then).
- Checked (hidden, StartPark dist_startpark_full, Easy, `--dropper-open-at 40`, scratch profile; before = main df7608b + the
  instrumentation only, built in the detached worktree ..\skate3-dropper-held-before): fused-collision hashes identical in both builds
  at load / editor entry / after a place-back; load fuse 1845 -> 99 ms; grab frame 84-86 -> 47-48 ms (the job lands 3-4 frames later:
  65-74 ms, the collision upload); place frame 1852 -> 45 ms (+ 72 ms when its job lands); carry frames 3.2-3.4 ms full uploads ->
  0.04 ms in-place moves; camera with the held item in a valid spot pulled in on 41 / 54 and 65 / 74 frames -> 3 / 54 and 4 / 74 (before
  the job lands). `--validation` run: 0 messages. park_collision_tests: the new weld = the old loop (kept as reference_weld) on 24
  random clouds. A park DMO (bg_DMO_Glbl_RailLongFlatMed): its 66
  triangles leave the collision on the pick-up frame (57877 -> 57811 dynamic triangles, no fuse job), carried with in-place moves
  (camera never pulled in), placed -> spawned falling, triangles back. build-dropper-held Release (all modules ON, configured with
  main's gesture-test exe) clean; ctest 161 / 161.
- Not done / open: the collision upload when a fuse lands (CollisionWorld::set_dynamic: copy + BVH, 25-35 ms) is still one frame on
  the game thread (TU3 builds its tree inside the job); a held valid <-> refused technique change and hover changes still re-upload the
  props with vkDeviceWaitIdle; not run: a 700+ piece saved park, the open-world spawner (FE state 55, unchanged), a real pad on screen.
  Logs + the run script / summary script: private/dropper-held/ (before2/3, after2/3, after4_validation, after6_dmo). The detached
  worktree ..\skate3-dropper-held-before (the before exe, build dir build-before) can be deleted: rmdir its four junctions
  (private, work, research\private, src\generated) first so nothing in main's folders is touched.
TEXT ENTRY FRAMEWORK (2026-11-12, the same Claude side session and branch `cheat-entry-popup` as the block below, its second
commit; user, after playing the cheat-entry build: "holding keys doesnt do anything it just types it once / copy and paste doesnt
work / selecting all doesnt work / home/end button / also make a note in thing that any ui that requires typing now uses this
framework"). Not merged, not pushed. THE RULE is now in AGENTS.md (Project rules) and PROJECT_MEMORY.md "Text entry": any UI that
needs typing uses this framework; no per-screen key handling, no typing on the menu screen itself.
- The framework: `assets::TextEdit` (new, assets/include/skate3/assets/text_edit.hpp: text, caret, selection, clipboard keys,
  length limit, valid characters; ctest `text_edit_tests`), shown by `assets::TextEntryPopup` (popup/sk8popup over the asking
  screen) and fed by the window's key queue (`Win32Window::set_text_keys / consume_text_keys / text_clipboard`, through
  `DebugViewer::set_text_input / consume_text_keys / text_clipboard`): WM_CHAR characters (the keyboard layout, so every character
  of TU3's valid set types) and WM_KEYDOWN editing keys in the order typed, auto-repeat included (a held key repeats at the
  Windows rate; before, keys were edge-detected per frame). Keys: Backspace, Delete, Left, Right, Home, End (Shift selects),
  Ctrl+A, Ctrl+C / Ctrl+Insert, Ctrl+X / Shift+Delete, Ctrl+V / Shift+Insert, Enter = A, Esc = B. The popup line is
  "<title>: <text>" with the caret as `|` or the selection in `[...]` (HOST; the glyphs are in the game font and none is in
  TU3's valid character set). ASCII only.
- Every typed entry uses it now. Extras' cheat code and Save Park's name already were `TextEntryPopup`. Edit Skaters' team name
  (X) and teammate name (Change Name) were typed in place on the team screen and are now `TeamManagementScreen::name_popup`
  (`PauseMenuHost::name_entry_`): TU3 (RECOVERED from 0x82652118 / 0x82651C70, IDA copy sk83_tu3-cheatentry.i64, dumps
  symbols/cheatentry/run3) calls Keyboard::SetData with the titles ID_TEAM_MANAGEMENT_ENTER_NEW_TEAM_NAME / ..._TEAMMATE_NAME, the
  current name, callbacks 0x826521E0 / 0x826522A0, mask 0, length 0x10, empty accepted; `TeamManagementScreen::type / erase /
  submit / cancel / entering` are gone. The new career's team / profile names (skate3_startup_viewer) keep their framed popup
  rows but edit through the same TextEdit and key queue (`Win32Window::begin_text_entry / text_entry_value / end_text_entry` are
  gone). main.cpp has ONE keyboard block for all entries (`PauseMenuHost::typing()`), replacing three copies.
- `--menu-input`: `key=NAME` (backspace delete left right home end, `shift+` before the last four, selectall copy cut paste; each
  prints the text with its caret) and `paste=TEXT`; a script's clipboard is its own, the system clipboard is never touched by a
  script. `type=` / `enter_code` act on whichever entry is open (`enter_code` on a team name now presses A on the popup and, like
  the others, is ignored while its intro plays, about 24 frames).
- Checked: Release build in `.TESTING BUILDS\builds\cheat-entry` (incremental over the first commit's build, every changed file
  and its dependants rebuilt, /W4 /WX clean), `ctest -C Release --parallel 8` 179 / 179 (the new `text_edit_tests` included; run again after the last rebuild). Hidden runs (`--hidden --no-controller
  --mute-audio --living-world`, scratch save copies, University): cheat popup caret mid-text "zomb|ie" and select-all "[zombie]"
  (screenshots); one script of select all / copy / End / paste / Home / type / Shift+End / cut / paste / Delete / Backspace x6 /
  Shift+Home / paste=mc%fly gave the expected text at every step and `CHEAT code 'mcfly'` (the `%` dropped); a 32-character code
  with the title still fits between the popup's frame lines; B with a selection up cancels; team name: X opens
  "New Team Name: ..." over the team screen, Home + Shift+Right x4 = "[Test] Crew", accepted name shown on the screen and saved;
  teammate name: Change Name opens "Enter Skater's Name: The Legend|", B leaves it unchanged, an accepted paste is saved, Start
  with the popup up closes it with the screen. (The team runs write private/cas/team.txt: kept and restored byte-identical.)
  skate3_startup_viewer `--hidden --mute --test-profile-name-direct` / `--test-team-logo-screen-direct`: same picture as the
  build before the change except the caret after the name.
- Not verified: no real key was pressed and the system clipboard was not used (hidden runs cannot press keys, and a test must
  not overwrite the user's clipboard): the WM_KEYDOWN / WM_CHAR queue and the Win32 clipboard calls are checked by reading and
  by the build only; the editing itself is covered by the unit test and the scripted runs. Nobody has played it.
- Seen in passing, not changed: the startup viewer's direct name-entry test modes draw the two name rows at the bottom of the
  frame and "undefined" in the popup (the same in the build before this change).
CHEAT CODE ENTRY POPUP (2026-11-12, Claude side session, branch `cheat-entry-popup`, worktree `..\skate3-cheat-entry` off
`living-world` 4ba3f7f, build dir `.TESTING BUILDS\builds\cheat-entry`, launcher `.TESTING BUILDS\cheat-entry.bat` (living world on,
muted, save copy in the build's test-data); user, after playing the cheat-codes build: "cheat code entry should happen on a different
screen, look into the way drifty did it he used the games existing popup system (eg the controller disconnected/backout of edit
skater confirmation)"). Not merged, not pushed; the lead session merges it into `living-world`. Write-up: research/CHEAT_CODES.md 1a.
- TU3 (RECOVERED; IDA copy sk83_tu3-cheatentry.i64, dumps symbols/cheatentry/run1..2 + the older cheats2 / pe-save / pe-fe / casdlc
  dumps, strings from private/menu/tu3-mapped.bin): Extras OnMenuSelect 0x826558E8 option 0 = Keyboard::SetData 0x826397D8 (title =
  Localizer(GetOptionTitle(0)) = `ID_EXTRA_CHEAT_CODE` "Enter Cheat Code" from off_83025EE0, default text "" (0x820627D7), accept =
  KeyboardAcceptCallback, no cancel callback, mask 0, length 0x200, empty text accepted) + PushState(46); XboxKeyboard::Open
  0x82639CD8 passes no description. Accept: the text is checked against the localized `ALL_VALID_ALPHANUMERIC_CHARACTERS`
  (0x82639590; a miss = popup 0x107 ID_VIRTUALKEYBOARD_ALPHA_NUMERIC_STRING_ERROR, then the keyboard again), then the callback, then
  the keyboard state pops and Extras handles the event. Cancel: the state pops, nothing else.
- Port: the code is no longer typed on the Extras screen. The cheat row opens `assets::TextEntryPopup` (Save Park's class, on the
  retail popup/sk8popup movie) over Extras: `ExtrasScreen::code_popup` (opened, updated, drawn and fed A / B by the screen, the way
  `CreateSkaterScreen::popup_screen` works), owned by `PauseMenuHost::cheat_entry_` / `code_entry()`. Title `ID_EXTRA_CHEAT_CODE`,
  empty, 32 characters, only characters of TU3's valid set (read from the localization at run time; HOST: per key instead of popup
  0x107). A closes it and, once its outro has finished, the text goes to the unchanged `on_code` handler (compare, effect, TU3's
  result popup); B / Esc closes it with nothing changed; Start closes it with the screen. `ExtrasScreen::type / erase / submit /
  entering` removed. `TextEntryPopup` gained `valid_characters` and stops taking keys once A / B is pressed. HOST: the popup itself
  (stand-in for the console keyboard), its one-line "<title>: <text>_" layout and A = Continue button.
- `--menu-input`: `type=TEXT` types into the open popup, `enter_code` presses A on it (logged and ignored while the popup's intro
  plays, about 24 frames after the row's `select`); README updated.
- Checked: Release build in `.TESTING BUILDS\builds\cheat-entry` (fresh full build of the branch tip, then every changed file
  rebuilt; /W4 /WX clean), `ctest -C Release --parallel 8` 178 / 178. Hidden runs (`--hidden --no-controller --mute-audio
  --living-world`, scratch save copies, University): the row opens the popup ("Enter Cheat Code: zombie_" over Extras); career mode
  `zombie` -> "This cheat can only be entered when in Freeplay Mode."; `notacode` and an empty code -> "Verification failed..."; `back`
  -> Extras as before, no code run; `Zo%Mb^ie~` typed -> `ZoMbie` (invalid characters dropped, case kept) -> failed; Start with the
  popup up, then the row again, works; Free Play: `zombie` -> "Valid Code: Zombie Mode Enabled", `LIVING_WORLD zombie mode on`, 21
  zombies closing in (mean distance 19.6 m -> 10.3 m), then `mcfly` through the popup again -> hoverboard; Save Park's entry
  (StartPark) still opens and types. Screenshots in the session notes folder (`cheat-entry-popup-*.png`).
- Not done / unverified: nothing was played by a person (no pad, no real keyboard: the key path is the Save Park one with the
  target changed); popup 0x107 is not ported (unreachable); the result popup still replaces Extras on the FE stack and reopens it
  (unchanged). Merge care: viewer/examples/pause_menu_host.hpp `build` gets three lines in the sk8popup block (before Save Park's
  entry), tools/deck_viewer/main.cpp the keyboard block and the `type=` / `enter_code` actions.
- Seen in passing, not changed: TU3 calls SetData for Save Park with the "empty text accepted" byte 0, so an empty park name shows
  the keyboard again there (0x82639890); the port's Save Park accepts an empty name and keeps the old one.
CHEAT CODES (2026-11-09, Claude side session, branch `cheat-codes`, worktree `..\skate3-cheats` off main df7608b, build dir
`.TESTING BUILDS\builds\cheat-codes`, launcher `.TESTING BUILDS\cheat-codes.bat` (living world on, plays on a save copy in the build's
test-data); coordinator's task: the user wants cheat codes implemented "including what they do"). Not merged, not pushed. The
user was away: no questions asked; the calls made are marked below. Write-up with every TU3 address: research/CHEAT_CODES.md.
- TU3 (RECOVERED): Extras option 0 -> system keyboard -> KeyboardAcceptCallback 0x82655F98 (max 32 chars) -> 0x82656080 scans the
  8-record table 0x83025F00 with StringCompare 0x82AE89B0 = a plain strcmp: CASE-SENSITIVE ("MCFLY" is invalid; the port used to
  lowercase, now it keeps the text, Shift = capitals) -> effect handler 0x82656198 -> popup (title / enabled-or-disabled text /
  ID_COMMON_OK) -> a profile save for every valid code. No match: "Validating code / Verification failed. Key is invalid..." with
  Continue. Ids 5..7 only in free skate (gameMode 0 / 3 / 4), else "This cheat can only be entered when in Freeplay Mode." and
  nothing changes. Unlocks are saved; the three switches are session globals (not saved) and go off outside free skate (0x8278E270,
  0x826BDB50). Nothing found that disables achievements or career saving (no reader of the switches outside the effects; the FE+0x1A0
  flag the handler sets is a generic one). Telemetry 'CHET'/'ENBL'/'DSBL' is online only (not ported).

  | code | TU3 effect (address) | port | status |
  |---|---|---|---|
  | (anything else) | ID_VALIDATE_CODE_TITLE / ID_UNLOCK_CODE_FAILED, Continue (0x82656080) | same popup, back to Extras | done |
  | `streetsweeper` | DynamicObjectsBackEnd::ResetAllDynamicObjects 0x82510850: LW locator persistence cleared, every locator destroyed and the streamed ones recreated (moved / knocked / deleted world objects back where the map put them), profile saved | SKATER.P DYNAMICOBJECTS records cleared + saved; restored world objects (locator != 0) moved to their record's initial stream transform, deleted ones re-added; dropped DMOs (null locator) untouched (INFERRED in TU3 too) | partial: the port has no streamed world DMOs, so unmoved map props are not shown before or after |
  | `zombie` | LW manager +0x21640 toggled (vt+0xA4 -> SetZombieMode 0x826C1490); peds run ZombieFollow (0x826A9250: > 8 m target = skater, else a random point 1..8 m around him; <= 15 m speed 3 + ZombieChannel `ZOMBIE_WNDR_CHN_N_0_CYC`, beyond speed 8); census ceiling 30 unscaled; vehicles / props not spawned and culled; no ambient AI skaters (0x8245C4A8); knocked-down zombies removed after 0.5 s (0x8269E170); off: behaviour reset, all but 15 removed in 0.5 s; zombie post-FX bit 0x2000 (colour_matrix_zombiemode); chase / audio changes | living_world_system.hpp: all of the pedestrian / census / vehicle / AI-skater / knock-down / switch-off parts (needs `--living-world`); the channel clip played as the base clip and moved at the navigator speed (it has no root motion); ZombieFollow targets projected onto the ped navmesh | partial: no colour matrix (the code that picks matrix +2832 from bit 0x2000 is in PostFX::SetParameters, not found), no audio / chase-music / collision-pipeline / teleport-check branches, no ped motion graph (the 13 graph uses of IsZombieMode) |
  | `miniskaters` | pose pass 0x8278E270: local scale x hips 0.75, Spine 2/3, Neck1 3, Up legs 2/3, feet / toes / hands 2, arms / forearms 1.2, Left/RightNose 1.5; hips translation x 0.55 (-> 1.0 over the first 15 ticks of a wipeout) | the player's gameplay render pose in main.cpp (after the physics part override, before compose), wipeout ticks from the port's Air::wipeout; the living world's AI skaters (TU3 runs the pass per skater from 0x8278ABE0): living_world_system.hpp `pose()` scales their bank's local SQT pose the same way, hips translation x 0.55 (they never wipe out) | done except LeftNose / RightNose (not in the port's rigs, logged); the wipeout ramp (units = ticks, INFERRED) not checked in a run |
  | `mcfly` | same pass: Truck_Front / Truck_Back scale (0,0,0,1), so trucks and wheels vanish; no physics change | DebugViewer::set_board_trucks_hidden: the board's bodies 0..5 (wheels, trucks) drawn at zero scale, deck and physics untouched; AI skaters' boards: joints under Truck_Front / Truck_Back, else (retail-board/board.s3skater names none) its 7 rigid-body joints 0..5 like the player's | done |
  | `deadspacetoo` | Unlock(1, FNV-1 "z_legend") = Isaac Clarke | unlock chunk + SKATER.P write; Spawn Skater gets the "Isaac Clarke" row at once (PauseMenuHost::add_unlocked_skater); model converted 2026-11-09 (`tools/cas/convert_fingers.py --only z_legend` -> `private/npcs/pros_f/z_legend.s3skater`), so the row is enabled | done (loads as the player with `--character`; not picked from the list in a scripted run); a playtest refresh must copy the new file into its private |
  | `dontbesomayo` | Unlock(7, "skatepark_unlock_miraclewhip_dlc") + Unlock(5, "cac_dlc_unlock_clothing_miraclewhip"); the popup really says "Shouldn't see this!" (the record's literal) | both unlocks + SKATER.P write (park catalogue unlock_query and CasSession::unlocked read them); TU3's literal text kept (the old port's "Miracle Whip items unlocked" was invented) | done |
- Code: assets/include/skate3/assets/cheat_codes.hpp + assets/src/cheat_codes.cpp (table, compare, handler, constants), test
  assets/tests/cheat_codes_tests.cpp (new ctest `cheat_codes_tests`); ExtrasScreen (pause_submenus.*: case kept, `on_code` to the host,
  header back to the title); main.cpp (the handler on every map's menu, profile write, popup that reopens Extras, the free-skate gate,
  the mini-skater pass, the hoverboard switch, `--menu-input` `screen=ROW` / `spawn_picker` / `career|picker|freeplay/` prefixes, Shift
  in the cheat box); living_world_system.hpp (zombie mode, `SKATE3_LW_DIAG=zombie_trace=N`); debug_viewer (hoverboard draw);
  world_spawner_host.hpp (reset_world_objects); pause_menu_host.hpp (add_unlocked_skater); README / PAUSE_SUBMENUS.md updated.
- Checked: Release (all modules ON, fresh worktree build; rebuilt into .TESTING BUILDS: 161 passed in the full `--parallel 8`
  pass, animation_pose_candidate lost a race for its shared temp file with animation_pose_stock and passed alone; the launcher
  checked once with `--hidden`: miniskaters accepted in Free Play, mini skater on screen), ctest 162 / 162 (main's 161 + cheat_codes_tests; a first
  `--parallel 8` pass had cas_animation_owned_edit_idle fail once with "Accepted NaN fps", it passes alone and in the second full
  pass: load flake, nothing here touches CAS animation). Hidden runs (`--hidden --no-controller`, scratch profile /
  career copies, University; scripts and logs in the session scratchpad):
  career mode: `MCFLY` -> "Validating code: Verification failed..." (case), `miniskaters` / `zombie` -> "Invalid Code: This cheat can
  only be entered when in Freeplay Mode.", `deadspacetoo` -> "Valid Code: Isaac Clarke Unlocked", `CHEAT unlock z_legend category 1
  ... granted (new)`, `CHEAT Spawn Skater now lists z_legend`, profile saved; reload: `UNLOCK_SAVE loaded from SKATER.P active=1`.
  Free Play (picker -> The Legend): mcfly / miniskaters / zombie / streetsweeper / dontbesomayo popups, `CHEAT miniskaters pose pass:
  15 of 17 bones scaled, hips translation x 0.55; not in this rig: LeftNose RightNose`, both Miracle Whip unlocks granted (reload:
  active=2); the end screenshot shows the mini skater (big head / hands / feet), the deck without trucks or wheels and arms-out zombie
  peds (notes folder `cheat-codes-mini-hover-zombie.png`). Zombie on / off with the living world: peds 15 -> 19..21, within 8 m up to
  15, nearest ~1 m, AI skaters 3 -> 0, knocked-down zombies `removed in 0.5 s`; off: `behaviour reset 20, removed in 0.5 s 5`, then
  15 peds wandering off, AI skaters 3 again. Streetsweeper on a copy of a sample save (2 Pixel Black Box): `512 SKATER.P locator records
  cleared, 510 world objects of University back at their initial stream transform (mean 0.24 m, farthest 47.9 m)`; reload reads 0
  records.
- AI skaters (2026-11-11): Free Play with miniskaters + mcfly and the camera on an AI skater (`SKATE3_LW_DIAG=follow=ai`,
  `--standard-camera --no-retail-camera --advance-ticks 1`): `CHEAT miniskaters AI skater pose pass: 15 of 17 bones in the skater
  bank`, `CHEAT mcfly AI skater boards: 6 of 7 board joints hidden`; the screenshot shows a mini AI skater on a deck with no trucks or
  wheels; the same run with two invalid codes shows her full size with wheels. Isaac: `--character private\npcs\pros_f\z_legend.s3skater`
  loads (19115 vertices, 81 joints) and renders.
- Not checked / open: vehicles (none spawn near the University start in these runs, so the zombie cull is not shown); the miniskater
  wipeout ramp in a run; CAS / park editor screens showing the Miracle Whip items (the profile chunk has them); the Free Play arrival
  crossbar ignores `pause` and keeps the sim paused until popped (pre-existing, worked around with `back` in the scripts).

NEXT UP 2026-11-09 (2026-11-08, Claude coordinator; user: "right notes these down dont worry about implementing them well
start off with these tmr"): four bugs from the user's playtest, not looked at yet. Start here tomorrow:
- Manual distance: the user says it "should count up not after landing". It should count up live while you
  manual, not only show up once the manual is over. Check what TU3's HUD does and match it.
- Drop ins: "drop ins dont work" (no other details yet).
- Back button: "back should open replay editor". In the real game Back / Select during play opens the Replay Editor.
  The port only opens it from Start > Create > Replay Editor.
- Pull-downs in a nose manual: "pulldowns still dont work properly in nose manual" (added later the same night).
  User, 2026-11-09: "they are working when just doing normal tricks just not out of manuals/nosemanuals".
  So pull-down pops work from normal tricks but not out of a manual or a nose manual. Compare with TU3.
  2026-11-09: one side session per bug was started (user: "spin up a session for each bug").
State at the time: main 3d64b39 (controllers merged, playtest 430589), not pushed (origin/main 5039f9e). Branch
offboard-gestures 55a5eb4 (off-board gesture flailing fix) is not merged and the user hasn't played it yet.

PLAYTEST BUILD 430589 (2026-11-08, Claude side session controllers; user: "Refresh playtest" after the controllers merge):
build-dist\Skate3Native-playtest refreshed in place, NOT zipped. _internal\skate3_deck_viewer.exe = build-main b337a8d (md5
7b534031f767, was 622fcff04496 = 924324); new _internal\skate3_controller_config.exe (md5 ab9e967311f2), _internal\controller_config.bat
(starts it on _internal\input_configs) and _internal\input_configs\README.txt; new visible controller_config.bat next to run.bat
(calls the _internal one; the user asked for it, a 5th visible file). launch.bat BUILD_ID 430589 (+ the visible-files comment);
README title, Setup 3 (PS pads) and 5 (controller_config.bat, RPCS3 files) and a "NEW in 430589" line; config.ini got the
[controls] block (controller_profile =, pad_trace = off) above the DEV banner, the tester's values kept. tools/make_playtest_zip.py
leaves _internal\input_configs\*.yml out (this machine's controller settings). Previous exe / launch.bat / README / config.ini in
the controllers session scratchpad playtest-before-430589. Smoke via C:\S3PT run.bat --hidden --no-controller --virtual-pad
dualsense --pad-trace --frames 300 (save / config / last_run.log copied aside): exit 0, CONFIG ... controller_profile (unset),
pad_trace off, PAD config none (automatic), PAD slot 0 DualSense, Cross -> 0x1000, SHUTDOWN clean, 0 validation messages; the
config app ran from _internal (capture, wrote nothing); config.ini and save unchanged, log restored. Main NOT pushed.

CONTROLLERS (2026-11-08, Claude side session, branch `controllers`, worktree `..\skate3-controllers` off main ff00cc1, build dir
`build-controllers` with run.bat + controller_config.bat + probe_pads.bat; merged into main 2026-11-08 (user: "coool so add this to main when and build"; only HANDOFF conflicted, both sides kept), NOT pushed; user: "ps controllers dont work
nativly ... can we also look how rpcs3 handles its controller configs and all a exact replica that can read rpcs3s controller config
files"; plan answers: no download, copy-in only; then "why are we putting shit in skate 3s ui, just make a seperate app that is pretty
much rpcs3 config editor ... controller_config.bat ... the game just reads the config ... we dont need themeing just dark mode").
Research: research/RPCS3_INPUT_CONFIG.md, research/RPCS3_PAD_HANDLERS.md (format and behaviour reimplemented, no RPCS3 code copied:
RPCS3 is GPL-2.0).
- Library skate3_pad_input (src/input, include/skate3/input): Win32 HID (hid.dll + SetupAPI, no SDL) DualShock 4 / DualSense (USB +
  Bluetooth, CRC32, full-mode feature reads, lightbar / player LEDs / rumble) and DualShock 3 (DsHidMini SXS feature 0xF2 / 0x00);
  RPCS3 input_configs reader / writer (76 cfg_pad keys, per-handler defaults, combos `,` / `&`, Saved Configurations, title-id
  BLUS30464 / BLES00760 and active_input_configurations.yml order); RPCS3's mapping maths (thresholds, deadzone / anti-deadzone,
  squircle, multipliers, analog limiter, pressure, DS4 averaging, keyboard lerp, vibration); handlers DS3 / DS4 / DualSense / XInput /
  MMJoystick / Keyboard / Null, SDL configs mapped onto the native handler. PS3 -> Xbox by position (Cross A, Circle B, Square X,
  Triangle Y).
- Deck viewer: pad::Manager replaces the per-slot XInput loop. Automatic mode (no yml): XInput exactly as before, PS pads take free
  slots with RPCS3's defaults. Config mode: players 1-4 = slots 0-3. Flags --input-configs DIR (default exe dir\input_configs),
  --controller-profile, --pad-trace (PAD / PAD_STATE lines), --virtual-pad ds4|dualsense|ds3[:bt] (scripted, no hardware);
  config.ini [controls] controller_profile / pad_trace. The manager looks at the *.yml files every 2 s and reloads them on a change
  (`PAD config reloaded`; a file that does not parse keeps the loaded config; no file = automatic again); saves go through a .tmp +
  rename. The game's UI is untouched (the in-game Controller Settings page added in a2493c6 was removed: pause_submenus /
  pause_menu_host are back to main's version).
- Config app skate3_controller_config.exe (tools/controller_config, model pad::Editor in pad_editor.hpp; Win32 + GDI, dark, no UI
  library): RPCS3's Gamepad Settings layout: Player 1-7 tabs, Handlers (+ Refresh), Devices (connected / battery), Configuration
  Files (Add New / Remove, per-game BLUS30464 / BLES00760), every button (click = press the input, Shift+click = alternative,
  right-click = clear, live highlight), stick preview (raw grey / emulated blue, deadzone / anti-deadzone rings, trigger thresholds,
  "The game gets: ..." Xbox word), vibration, battery + LED, deadzones / anti-deadzones / thresholds / multipliers / squircle, analog
  limiter, pressure; keyboard: mouse + stick interpolation. Numbers: click selects (arrow keys +-1 fine step, Shift 10), double-click
  types a value (Enter / click elsewhere keeps, Esc cancels). Binding (pad::BindingCapture) ignores inputs already "pressed" when
  it starts until they are let go, and never uses XInput's LT+ / LT- / RT+ / RT- (LT- reads fully pressed at rest: the first
  version never started listening on an Xbox pad, user: "rebind doesnt work"). Save writes the RPCS3 file (Standard class -> vendor 1356 / product 616 as
  RPCS3) and the active file; the footer says which file the game reads. With no file it shows the automatic layout. Flags:
  --input-configs DIR (default exe dir\input_configs = the game's); captures: --screenshot PNG --frames N --no-devices --virtual-pad
  --player N --bind KEY --script "F:click:X,Y;...". build-controllers\controller_config.bat opens it on build-controllers\input_configs.
- Verified: pad tests (editor: automatic layout, live input, bind / alternative / clear, handler switch, Add New / Remove rules,
  save -> a second "game" manager reloads within 2 s, broken file kept, deleted file -> automatic); app captures with a virtual pad
  (remapped config, binding countdown, open handler list, scripted bind + Shift+bind + right-click + Save -> the yml has
  `Cross: Cross&LS X+,LS Y+&R2`, `Circle: ""`, Add New "Street" -> keyboard profile); hidden University Easy run, virtual DualSense,
  no config at start, a remapped Default.yml copied in mid-run: `PAD config reloaded`, Cross A 0x1000 before -> X 0x4000 after,
  SHUTDOWN clean, 0 validation messages; ctest 161 / 161. NOT verified: a real PS pad; the app's real window (DPI / mouse) on screen.
- Open: playtest packaging: `_internal\input_configs` plus the exe and a visible controller_config.bat (a 5th visible file next to
  run.bat; build-dist untouched); battery LED colour gradient is a guess.

PLAYTEST BUILD 924324 (2026-11-08, Claude coordinator; user: "check all the rest of the shi is now in the main and playtest so i
can check em", everything except the still-running offboard-gestures and controllers): replay-editor 521fead (In / Out heads at the
ends of the timeline) merged into main as 5e3ca5f and push-phase dee9f1e (SKATE3_TRACE_CROUCH diagnostic, no behaviour change) as
073472b (HANDOFF conflict only; the open CYC1 bullet replaced by the resolved one). build-main (main 073472b, Release, all modules
ON) clean, ctest 160 / 160. build-dist\Skate3Native-playtest refreshed in place, NOT zipped: exe = build-main 073472b (md5
622fcff04496, was cb93d79c7378 = 843260); BUILD_ID 924324 in launch.bat / README ("NEW in 924324" line). Previous exe / launch.bat /
README / config.ini in the coordinator scratchpad playtest-before-new-843260. Smoke via C:\S3PT run.bat --hidden --no-controller
--replay-trace --menu-input "300:replay,700:quit" (profile / config / last_run.log copied aside; profile and config unchanged, log
restored): exit 0, road surface loaded, FE push ReplayEditor, 400 REPLAY_FRAME lines (heads 0,1), SHUTDOWN clean, 0 validation
messages. Not on main / not in the playtest: offboard-gestures and controllers (still in progress). Main NOT pushed (origin/main
5039f9e).

PLAYTEST BUILD 843260 (2026-11-08, Claude side session nocomply-speed; user: "only add it to the playtest dont rebuild the zip"
= add the speed camera): build-dist\Skate3Native-playtest refreshed in place, NOT zipped. exe = build-main c3c2b15 (= 476048 +
speed-camera 91f0c75; md5 cb93d79c7378, was 110e8f829be9 = 476048); NOT in it: replay-editor 5e3ca5f (In / Out heads) and
push-phase 073472b (merged after the build). Added `_internal\private\livingworld\{DownTown,Industrial,University}.s3roads` (the
Road camera's data). BUILD_ID 843260 in launch.bat / README ("NEW in 843260" line). build-main Release clean, ctest 160 / 160.
Previous exe / launch.bat / README in the session scratchpad playtest-before-843260. Smoke via C:\S3PT run.bat --hidden
--no-controller --frames 1 --spawn -127.6,49.6,15.4 --spawn-yaw -47.2 --camera-trace 1 --script-input road_push_coast.txt (save /
config / career / last_run.log copied aside and restored, all unchanged): exit 0, "Camera: road surface
private/livingworld\University.s3roads (1210 triangles)", 586 ticks state=Road.RoadStraight, 0 graph diagnostics, SHUTDOWN clean,
0 validation messages.

PLAYTEST BUILD 476048 (2026-11-08, Claude side session nocomply-speed; user: "just merge it into playtest", "dont rebuild the
zip"): nocomply-speed merged into main as df6f844 (HANDOFF conflict only, both entries kept); build-main Release clean, ctest
160 / 160. build-dist\Skate3Native-playtest refreshed in place, NOT zipped (the user's 08-11-2026--14-42.zip untouched): exe =
build-main df6f844 (md5 110e8f829be9, was bf528ab60ebe = 681880), so it also carries everything merged since 681880: no comply
camera (00569df), Replay Editor (07aa5cf), Wispp mongo push fix (ff00cc1), trick CLEAN / SKETCHY colours (380651a), park grinds
(659300e), no comply speed (df6f844). NOT in it: speed-camera (merged after, 91f0c75). Added `_internal\private\game-data\big\
scene.big` (the Replay Editor's shake takes, ICELite.bin; it was missing). BUILD_ID 476048 in launch.bat / README ("NEW in
476048" list). config.ini untouched. Previous exe / launch.bat / READMEs / config.ini in the session scratchpad
playtest-before-476048. Smoke via C:\S3PT run.bat --hidden --no-controller --advance-ticks 60 --frames 1 --script-input
pnc_edge_flip.txt --plants-trace (save / config / career / last_run.log copied aside and restored, all unchanged): exit 0,
physics_mode easy, CONFIG online_speed on 3.33, boost 15.0 m/s -> no comply launch vy 4.730, 100 -> 103 -> 602 -> 201 -> 100,
B_LATE_KICKFLIP, air 256..317, "Air Distance 10.5 m", 0 graph diagnostics, SHUTDOWN clean, 0 validation messages.

SPEED CAMERA = TU3'S ROAD CAMERA (2026-11-08, Claude side session, branch `speed-camera`, worktree `..\skate3-speedcam` off
main ff00cc1, build dir `build-speedcam` with run.bat; merged into main 2026-11-08, not pushed (user: "eh merge it ill check it if not well revert it"); user: "speed camera is wrong (thing its skate 2
speedcam not sure)"). Full write-up: research/CAMERA.md "Road camera (the speed camera)".
- Cause: not Skate 2 code. Our rig's speed terms match TU3 term by term (blend value 82E07708 -> 82E03060, filter 82E07378,
  pair 82E07240, double sine ease 82E06E38 / 82E074A8, anchor lag 82E041B8 (8 - |v|) / 4, distance tracker 82E01948). What was
  missing is the camera graph's OnBoard `Road` state (cameragraph_low.xml, before `Ground`): on a RAIN road TU3 uses `bl_road` =
  `bl_chase` up to 8 m/s blending into `bl_road_fast` (road_fast: 1.46 m, -1 deg, heading -155.5, framing yaw 17.85) by 15 m/s.
  We always stayed on `bl_chase`, whose fast end (2.5 m, 5 deg, behind, 10 -> 20 m/s) is the generic high chase.
- SkaterIsOnRoad RECOVERED: 82DF5EF0 reads GlobalConditionData+36, written every tick by 82DF68A0..68FC from the LivingWorld
  RAINMan (InitLWMan 826BBC40) slot +44 826B3880 = GetRoadData 826B3B18 (KD 10 m over road-triangle centroids, then
  PointInTris_XZ; triangles (E0,E1,E2) / (E1,E2,E3) of each tRAINSegment's +0x50 edge points, built in 826B3280). INFERRED: the
  tested position is the deck's; inclusive triangle edges.
- Port: `tools/livingworld/pack_road_edges.py` -> `private/livingworld/<District>.s3roads` (new files, generated for DownTown 2072,
  Industrial 1154, University 605 segments; maps without RAIN data never enter Road, as in TU3), `tools/deck_viewer/camera_road.hpp`,
  `CameraSubject::on_road`, `choose()` Road branch (RoadTurning / RoadStraight), `describe()` adds `blend=`, camera test checks,
  scripts `tools/deck_viewer/scripts/camera/road_hill_roll.txt` / `road_push_coast.txt` (subfolder: not in the 37).
  PLAYTEST PACKAGING must copy `private\livingworld\*.s3roads` (without them the log says "Camera: no road surface" and the
  camera behaves as before). Not ported: road_fast's FXBlurShot 4 / FXSubjectOpacity 0.8 (no renderer hook), the DeathRace and
  Grinding graph states, the bone-slow-mo fast distance set (Subject+688).
- Verified (hidden, Easy): DownTown 22% road, 2 pushes + roll + power slide: before bl_chase at 15.7 m/s dist 1.95 m, elev 6.3,
  eye 0.84 m above the deck; after Road.RoadStraight bl_road dist 1.46, elev -0.5, eye 0.53; the slide brings it back to 1.80 / 8.4
  by 9.5 m/s. FOV 66.7 throughout (every leaf lens 12 mm, as TU3). Blend vs TU3's formula replayed from the trace: max 0.215 m/s
  (DownTown), 0.018 (University flat push: top 8.5-9.3 m/s, so the camera there stays the chase, as in TU3). Frames:
  private/speed-camera/downtown_hill_before_after.jpg. ctest 160 / 160. 37 scripts: 37 / 37 exit 0 on both builds, deck path and camera identical
  on every tick (no script reaches a RAIN road from the University spawn); only the new "Camera: road surface" line and timing lines
  differ (grind_ledge: the old build traced one more tick at shutdown).

NO COMPLY POP VS SPEED (2026-11-08, Claude side session, branch `nocomply-speed` off main ff00cc1, worktree `..\skate3-nocomply`,
build dir `skate3-nocomply\build-nocomply` with run.bat; merged into main 2026-11-08 + playtest (user: "just merge it into playtest"), NOT pushed; user: "nocomplys dont account speed, they are always
the lowest" / "test right on the edge of whats allowed you should easily be able to get a flip around with that"). Full write-up:
research/NOCOMPLY_SPEED.md, scripts research/nocomply/.
- TU3's no comply (RECOVERED, recording tu3-20261031-182128, 5 events): push tap, then an ollie flick during PushStart ->
  Trick.PushTrick.NoComply.FootPlant -> GroundAnimation 103 -> Boneless 602, launched by CalcBonelessJump 82D4CC18 (via DoJump
  82D4CB18). Its speed curve (collection "default" 0xD7EDBD362D7D2152, key 0x0BCB1850) is flat, so the vertical is 3.0 m/s along
  Processed544; the speed enters through the reckoning up (Reckoning96 -> 544), which blends toward the pitched deck by
  physics_reckoning DeckAngleUsageVsSpeed (0 below 3 m/s .. 0.55 at 12+) while the tail is down.
- Cause (INFERRED): the viewer runs the ground reckoning after the physics step, so its update on tick t is TU3's update on t+1;
  at the 103 -> 602 / 601 entry it ran one update TU3 never runs, decaying that tilt (14 m/s: 9.2 -> 6.7 deg) before 602 froze it.
  Not the recent merges (deck force point A/B 4.0998 vs 4.1017 m/s; pulldowns / comp-trick touch other paths).
- Fix: tools/deck_viewer/graph_skater.cpp restores the reckoning from before the last ground update on a 601 / 602 entry from a
  ground-reckoning phase. `--host-reckoning-order` = old behaviour. Also: `--plants-trace` prints the boneless curves, the launch
  inputs and a per-tick PLANTS_UP line; script command `TICK boost SPEED` (HOST speed-glitch stand-in).
- Verified (hidden, Easy, before = --host-reckoning-order), launch vy: 2.6 m/s 3.010 -> 3.011, 4.8 m/s 3.036 -> 3.040, 7.8 m/s
  3.250 -> 3.334, 9.5 m/s 3.477 -> 3.651 (TU3 ~3.66), 14.0 m/s 4.234 -> 4.673 (TU3 ~4.6-5.0); air at 14 m/s 54 -> 60 ticks (TU3 62).
  14.4 m/s + late kickflip: lands with 13 ticks to spare (was 7), 10.3 m Air Distance now scores. CTest 160 / 160; 37 scripts:
  74 / 74 exit 0, 36 / 37 identical, boneless.txt launch 3.022 -> 3.025 (same states).
- Open: TU3's physical COM rises ~0.15 m more after launch (body in the air, not the launch); WipeoutGround 300 holds frames with
  the same one-update offset (unchanged). superdude-bounce: no shared code found; this fix only changes the frames held on a
  601 / 602 entry from a ground phase, and the no comply launch has no jump-strength input (unlike the 82D93618 pop).
PARK GRINDS (2026-11-08, Claude side session, branch `park-grinds`, worktree `..\skate3-parkgrinds` off main ff00cc1, build dir
`skate3-parkgrinds\build-parkgrinds` with run.bat (Starter Full, Easy); merged into main on the user's "naw merge it", NOT pushed; user: "grinds on park objects dont
work"). Full write-up: research/PARK_GRINDS.md.
- Cause: the grind provider was built from a load-time snapshot of the map rails that included the live park's pieces / objects
  (debug_viewer.cpp), and editor commits rebuilt it from that snapshot: pieces placed in the editor had no grind edges, moved /
  deleted ones kept theirs at the old spot, park DMOs kept their load-time edges. TU3 (RECOVERED) has no copy: GrindData::BoxTest
  82C1EAD8 queries the static records, then dword_8308469C vt+4 = LWDynamicObjectMan 82C4C4E0 (vtable 0x82323318; entities within
  15 m, their LWGrindableObject splines at the entity matrix) and dword_830846A0 vt+4 = the skate.Park terrain manager 82868860
  (vtable 0x82315440; committed non-ghost pieces of TM+0x3B64 whose model AABB meets the box -> 82C1F098 with the model's
  tSplineData and the piece matrix, near-vertical bit), at most 40 results.
- Fix: grind_world StaticProvider::set_placed / move_object (both providers, TU3 order, gate, cap, segment math), ViewerGrind
  set_placed / sync_objects (objects re-read each tick), main.cpp placed_objects (open-world props + park DMOs) / placed_pieces
  (committed pieces), synced at load and on every dropper_live::dirty; the live park's rails no longer join the map's rails.
  Diagnostic `--host-park-grinds` = the old behaviour; test hook `--park-commit-test NAME,X,Y,Z,YAW,AT` = an editor commit
  (park_editor::commit_test_item). PROVISIONAL: 82C4C4E0's vertical bit (uninitialised stack in TU3) written 0.
- Verified (hidden, Easy, dist_startpark_full, commit at script tick 100 beside the riding line): ca_LedgePlanter (terrain) before
  no edges (3513 primitives), wipeout into the ledge; after +40 primitives, `GRIND tick 314: enter GrindFiftyFifty` -> 5-0 -> rides
  on. bf_DMO_Glbl_RailLongFlatLow (park DMO) before no grind; after `GRIND tick 319: enter GrindFiftyFifty` (thin rail) -> 5-0,
  edges follow the body. Logs private/park-grinds/, scripts research/park_grinds/. ctest 160 / 160 (build-parkgrinds Release, all
  modules ON); skate3_grind_tests gained data-free placed-provider checks. 37-script harness (University, hidden, Easy, main ff00cc1 exe vs this one): 37 / 37 identical tick lines and SCRIPT_DONE, all exit 0 (no open-world props in the profile, so the placed layer is empty there).
- Notes: the editor catalogue cannot be driven by --menu-input in a hidden run (no item preview), hence the commit hook.
  grind_ledge.txt / grind_rolloff.txt no longer grind on University on main either (timed for Normal-mode pops); the Easy grind
  case is trick_matrix/ledge1504_cases.txt x_n_70_0. The user's OBS clips 12-22-49 / 12-40-55 show another game.
TRICK HUD CLEAN / SKETCHY COLOURS (2026-11-08, Claude side session, branch `trick-cleans`, worktree `..\skate3-trickcleans` off
main ff00cc1, build dir `build-trickcleans` with run.bat; NOT merged, NOT pushed; user: "tricks cleans show up weirdly" + clip
`M:\videos\Videos\skate 3 cpp build\broken text.mp4`, "see its black here it shouldnt do that"). Evidence: research/TRICKDISPLAY2_HUD.md 7.
- Symptom (clip 6.6-6.7 s): after a sketchy landing the score "170" and "SKETCHY" drew black, then dark blue; CLEAN drew black too.
- Cause: AptColourTransform::from_words decoded the placement colour BIAS bytes as int8, so bytes >= 0x80 went negative
  (trickdisplay2 CLEAN cyan 00009FC7, SKETCHY red 00C71313, score flash 00FEC7B3). RECOVERED: TU3 sub_825D4138 (writes
  AptRenderingIntegration::ColourScale 830B8610 / ColourTranslate 830B8630) zero-extends both words' bytes (srwi/lbz/clrlwi, no extsb)
  and scales by flt_82140F5C = 1/255; AptColorHelperTemplate<255>::SetValuef 82E874D0 clamps to 0..255. Fix: bias read like the
  scale (assets/src/apt_renderer.cpp). Same fix reaches 8 more HUD movies with such bytes (hudcentral, hudobjective2, centralhud,
  unlock, leaderboardhud, homscoring, manualmeter, controls/panel). No scripted ActionScript Color path exists in the port.
- Verified: ctest 160 / 160 (new checks in crossbar_tests and trick_display_authored_ui: SKETCHY renders red). Hidden University
  Easy `--record` of a kickflip landed into a manual (scratch script), pre-fix exe vs fixed exe: identical scoring; CLEAN maroon/black
  before, cyan after: private/trick-cleans/clean_before_after.png, clean_manual_sequence.png. No stock script shows SKETCHY on screen
  (spin180_22's sketchy landing banks the combo at once), so the sketchy colour is covered by the test only.
- Regression 37 scripts (hidden, Easy, University, `--frames 5`, score traces) pre-fix vs fix: all scripted outcomes and score traces
  identical; 4 logs differ only in the real-time post-script frames (one tick more / less in FOOT_IK summary; traces are prefixes of
  each other). Exit 1 seen twice from an intermittent VK_ERROR_DEVICE_LOST after SCRIPT_DONE (pre-fix wipeout_bad_landing in the
  harness, fixed push_ollie_kickflip_tre180 in an earlier run that then passed): nvlddmkm event 153 at 17:20 while the user was
  playing It Takes Two; the game was unaffected.
- Worktree setup for a full build: junctions private / research\private / work -> main, a copy of main's src\generated, and
  -DSKATE3_RESEARCH_GESTURE_TESTS=<main>\build-vulkan-debug\Release\skate3_gesture_tests.exe (else 148 / 152 tests).
- Seen in the clip, NOT changed: a dark-caught trick lists three lines ("360 Hardflip", "360 Hardflip Dark Catch", "Dark Late
  Kickflip"); at 0.5 s / 6.0 s trick-list lines briefly overlap during the scroll.
MONGO PUSH CYC1 PHASE / RATE (2026-11-08, Claude side session, branch `push-phase` off `wispp-anim-fixes` a65463b, worktree
`..\skate3-pushphase`, build dir `skate 3 cpp\build-pushphase` (fresh cmake, Release, viewer target); NOT pushed or merged; task from
the wispp-anim session: "Check whether the C++ port's push contact clip phase and playback rate match TU3, and fix them if not").
Full write-up: research/WISPP_ANIM_FIXES.md, "CYC1 contact phase and rate".
- Result: the push path matches TU3, so there is no fix. Held A from a settled stance (`--advance-ticks 600`) gives TU3's eight contact
  targets to the printed digit: 0.0558 0.3893 1.0841 2.1173 3.2017 3.4884 2.7575 7.2996 (Wispp's TU3 numbers: 0.056 0.389 1.084 2.117
  3.202 3.488 2.758 7.300). Strokes end at 4.894 / 8.456 m/s (TU3 4.87 / 8.455).
- Cause of the earlier gap: `--advance-ticks 60` pushes inside the spawn landing (Land.Normal.Straight, ticks 24..73). Crouching
  Begin (82BB8818) then starts the push's crouch from the landing pose (fraction 0.42), giving DISTTOCOG 0.907 at the first contact.
  Every push tree PhaseBlends a standing and a crouched clip on DISTTOCOG (CYC1: 9 vs 13 frames), and a PhaseBlend plays over the
  weighted length, so the contact clip ran about 5% slow. Settled, Crouching Update (82BB7DA0, tail 82BB85E0..86CC) publishes 0.95.
  A Sonnet listing read of 82BB7DA0..86CC found the C++ Crouching update matching term for term.
- Added: the `SKATE3_TRACE_CROUCH=1` diagnostic (riding.cpp execute_crouching; stdout only) and a README note.
- Regression: 37 scripts on build-pushphase vs build-wisppanim, all exit 0, 0 graph diagnostics, 37 / 37 identical (wall-clock
  lines and the post-run CAMERA_CHECK excluded). Not done: re-timing the scripts to a settled start (every script would change).


WISPP ANIMATION FIXES / MONGO PUSH (2026-11-08, Claude side session, branch `wispp-anim-fixes`, worktree `..\skate3-wisppanim`
off main 73e3cff, build dir `build-wisppanim` with run.bat; merged into main 2026-11-08 (user: "Yes, merge"; main.cpp flag line and HANDOFF conflicts resolved by keeping both sides), NOT pushed; follow-up session push-contact-phase works in the same worktree; user: "we need to repull rust build and look at the
animation fixes that wispp has added to the skate 3 physics specifically around animations, the bug was originally discovered
because mongo pushing wasnt "looking" right compared to everything else"). Full write-up: research/WISPP_ANIM_FIXES.md.
- References: `skate 2 rust rewrite` pulled --ff-only 07a42a8 -> c7f9fb2 (0.3.3); `skate 3 recomp` has 28 local modified files
  (left alone), fetched only, origin/main still 2e16697. Wispp's 0.3.3 changelog: "Fixed an animation related issue ... mongo pushes".
- Wispp's animation fixes: (1) VBR block-pair sampling and (2) fetch-time packing were ALREADY in our port (pose_math.cpp
  sample_key_vbr, pose_evaluator.cpp deferred_command_inputs; SkaterAnimation defaults). (3) board forces at the deck's centre of mass
  was MISSING: our ground settings read physicsdeck "default" DeckForceYOffset (0.05); TU3's Skateboard binds the "debug" collection
  (82C0114C..78, key 550740B00AA8D4AC), ApplyForces 82C0373C..78 falls back to 830D0850 = 0.0, stock "debug" has no such field ->
  PORTED (ground_riding.hpp Settings::deck_force_y_offset). Skitching / online contact cap / other 0.3.x features: not animation,
  not ported.
- Effect (Easy, hold A / hold X from rest): deck vertical bounce while pushing 0.19 -> 0.02 m/s, no speed dip after strokes;
  mongo strokes 4.77 / 8.45 m/s (TU3 4.87 / 8.455). Frames: private/wispp-anim/mongo_push_before_after.mp4 and _contact_sheet.png. Diagnostics added: `--host-deck-force-offset` (old behaviour; reproduces main
  37 / 37 scripts) and `SKATE3_TRACE_CLIP=<name part>` (per-tick sampled clip positions and frame pairs).
- Regression 37 scripts: all exit 0, 0 graph diagnostics; 27 same outcome, 10 outcome changes, all path / timing (more speed kept
  -> the University-route bump B_BUMP lands on different scripted ticks); details in the research file.
- CYC1 contact phase: RESOLVED on branch `push-phase` (entry above): the port matches TU3; the 10 fixed-tick scripts could be re-timed.
BRANCH MERGE (2026-11-08, Claude coordinator; user: "get rid of cartwheel thats a joke branche merge everything else into main ,
except wispp animation i gotta check that first"): `cartwheel` deleted (backup ref refs/backup/cartwheel-2026-11-08 = d05ba13;
its worktree, build-cartwheel and private\cartwheel moved to the coordinator's scratchpad; the worktree's private / work /
research\private junctions were unlinked first). `skate3-offboard` (cfcb265, no comply camera) merged clean as 00569df.
`replay-editor` (72084ab) merged as 07aa5cf: main had removed the F8 pad-script replay with the playtest debug keys, so the
branch's `--f8-replay` / `--f8-test-at` / `--replay-test` hooks were dropped (now ignored with a message); the menu-input
actions `replay`, `rpad=` and `quit` remain (`--menu-input`). Not merged: `wispp-anim-fixes` (user reviews it first).
Verified: build-main (Release, viewer / deck viewer / animation / missions ON) clean, ctest 160 / 160; hidden University Easy
run opened Create > Replay Editor via `--menu-input`, 400 REPLAY_FRAME lines, RB changed the play position, SHUTDOWN clean,
0 validation messages. Not pushed; the playtest in build-dist was not rebuilt.

PLAYTEST BUILD 681880 (2026-11-08, Claude side session playtest-binds; user: "Yes, use 3.33%"): the online-speed session found
the real mechanism (research/ONLINE_SPEED.md, f98a4d2: TU3 OnlineNetwork::UpdateInputRate 82746FC0 sets the game timer to 62 Hz
with another player in the session, ticks still 1/60 s), so online_speed_percent defaults to 62 / 60 - 1 = 3.33 (69dfc2c, main
fast-forwarded; was 3.17). Hidden pair: 1245 vs 1206 ticks over 600 frames (1.032). Playtest refreshed in place, NOT zipped: exe
md5 bf528ab60ebe, BUILD_ID 681880, config.ini online speed comment + [dev] online_speed_percent = 3.33 (the user's online_speed
= on and debug_camera = on kept), README "3.3% faster, like the real game online". Previous files in the scratchpad
playtest-before-681880. Smoke via C:\S3PT (save restored): exit 0, CONFIG 3.33 / on / debug on, debug camera spawn placed the
deck, SHUTDOWN clean.

PLAYTEST BUILD 330178 (2026-11-08, Claude side session playtest-binds; user: "Merge + refresh"): playtest-binds (694083f: F2
debug camera, config.ini [dev]) merged into main e648e09; build-dist\Skate3Native-playtest refreshed in place, NOT zipped. exe =
build-playtestux e648e09 (md5 2b5de979e80a, was 29974fabdff5 = 700224). BUILD_ID 330178 in launch.bat / README; README: online
speed now ~3.2% (it was 1.6%). config.ini kept the user's values (online_speed = on) and got the [dev] section appended
(online_speed_percent = 3.17, debug_camera = ON for the user's own test: set it off before zipping if testers should not have
it). Previous files in the session scratchpad playtest-before-330178. Hidden smoke via C:\S3PT run.bat --hidden --frames 420
--debug-camera-test 150,270 (save copied aside and restored): exit 0, console = build line only, CONFIG on / 3.17 / debug on,
debug camera flew 32 m and spawned on board (RESPAWN tick 324 places the deck), SHUTDOWN clean, config.ini unchanged.

PLAYTEST BUILD 700224 (2026-11-08, Claude side session playtest-binds; user: "build the playtest dont zip ill do that cause i
wanna test it first"): build-dist\Skate3Native-playtest refreshed in place, NOT zipped. exe = build-playtestux 0b658c3 (main, =
c37d522 + HANDOFF; md5 29974fabdff5, was cb89e543e13d = 410405). _internal\launch.bat: BUILD_ID 700224, `--config
"%ROOT%\config.ini"` in place of `--f8-replay natepop-example.txt --max-frame-rate 300`; config.ini added next to run.bat
(max_fps = 300, online_speed = off); natepop-example.txt removed; README.txt (build id, config.ini, native render, keyboard =
F1 / F3 / Alt+Enter / typing, no keyboard stand-ins) and README-NATEPOP.txt (F8 section and T / Back line removed) updated.
Previous exe / launch.bat / READMEs / natepop-example.txt in the session scratchpad playtest-before-700224. Hidden smoke via
run.bat --hidden --frames 300 (its own data, save copied aside and restored): exit 0, console = build line (+ the long-path
warning of the dev location), CONFIG read 300 / off, SHUTDOWN clean, config.ini unchanged.

Latest checkpoint for branch `playtest-binds` (2026-11-08, Claude side session, worktree `..\skate3-playtestux`, off main 4310f1b;
user: "get rid of the 720 render completly were gonna native render every time and remove the bind too", "get rid of the F8 pop
macro", then of the listed keybinds "remove em all we dont need em", keeping F3 and Alt+Enter). DONE; merged into main c37d522 (2026-11-08, not pushed).
- Native render only: RenderResolution::Mode::parity_720p removed (renderer render_resolution.hpp / .cpp), default match_output,
  F2 gone, `--render-res parity` gone (skate3_viewer, feature viewer). Hidden runs render at the window size (default 1600x900):
  pass `--window-size 1280,720` for a TU3-sized image.
- Deck viewer keys: DebugViewerOptions::debug_controls = false. Left: F3 (frame cap), Alt+Enter (borderless), typing in the name /
  cheat-code boxes (Enter accepts, Esc cancels; Enter accepts the startup profile / team name). Removed: Esc quit, F1, the F8 replay
  (`--f8-replay` / `--f8-test-at` are accepted and ignored so older launchers still start), Space pause, N step, T / Back reset,
  H overlay, Q = LB, Delete, the Tab / arrows / Enter / Backspace menu stand-ins, the keyboard drive, mission Enter / Backspace, the
  startup screens' keyboard navigation and Esc, the preview 1 / 2 keys, and the DebugViewer keys / LMB pick / free camera / mouse
  look. The world and feature viewers keep their debug keys. tools/deck_viewer/README.md "Controls and automation" lists it.
- Verified (hidden): skate3_rendering_tests PASS 1058; a 40-frame screenshot is 1600x900; five scripts (ride_ollie_kickflip,
  grind_ledge, manual_roll, wallride, offboard_walk_remount) give STATE / SCRIPT_DONE lines identical to the playtest exe 218158.
  Keys were not pressed in a live window.
- Playtest: build-dist launch.bat still passes `--f8-replay natepop-example.txt` (now ignored): drop both when repackaging.
- Then (user): "a toggle console bind on F1", "a config file to set max fps that sits next to the run.bat", "online speed ...
  have online speed as a option in the config file too". F1 hides / shows the launcher's console window (debug_viewer.cpp
  toggle_console_window; an error exit or crash shows it again, main.cpp). `--config FILE` reads config.ini
  (tools/deck_viewer/playtest_config.hpp: max_fps, online_speed; a missing file is written with the defaults). Online speed:
  the user's RPCS3 trainer writes 0x41 -> 0x40 at PS3 0x0194FC96 (their S3Native comp menu writes 41 1A -> 3F 1A there). The
  word at 0x0194FC94 is 0x0000411A = 16666 us = 1e6 / 60 in BSS (past the data segment's file size, 0x01740000 + 0x187EAC), so a 60 Hz
  frame period set at run time; 16410 us makes the game run 1.0156x. The PS3 code that reads it was not found statically (no
  direct TOC entry; the four TOCs 0x1832D68 / 0x1842D50 / 0x1852928 / 0x1862928 checked; base + offset accesses not traced) and
  TU3 has no 16666 / 16410 immediate (it times in timebase ticks), so the port scales the fixed-tick accumulator by 16666 / 16410.
  Packaging: launch.bat should pass `--config "%ROOT%\config.ini"` instead of `--max-frame-rate 300`.
- Then (user, 2026-11-08): a controller "debug camera" where "pressing b or escape will spawn the player at those coords", entered
  with F2 (user's pick), and a "do not touch dev" section in config.ini: `[dev] online_speed_percent = 3.17` (user: "list at
  3.2"; = 16666 / 16154, the S3Native value) and `debug_camera = off`. main.cpp: the debug camera block after the XInput read
  (freezes the game via `held`, neutral pad for the rest of the frame, camera override at the gameplay camera hand-off, spawn =
  the park editor exit's cMsgSpawnPlayerAtPosition respawn reply, on board). Online speed research runs in its own session
  (online-speed): what the real online game changes is not known yet.

Latest checkpoint for branch `pulldowns` (2026-11-07, Claude side session, worktree `..\skate3-pulldowns`, off main 44d7a60;
user: "investigate why pulling down when doing tricks like or 'popping' doesnt gain speed it should", reference = the Skate 2
port's Skate 3 physics). DONE; user "just merge it": main fast-forwarded to `pulldowns` 92614f2 (2026-11-07 18:4x, not pushed),
the shared checkout's uncommitted park work kept on top (6 overlapping files 3-way merged; build-parked viewer + mission test
build and pass). Playtest refreshed in place, no zip (user: "no need to zip were just testing atm"):
build-dist\Skate3Native-playtest\_internal\skate3_deck_viewer.exe = build-pulldowns 92614f2 (md5 2609E47357E1; the 11-05
exe + launch.bat are in the session scratchpad playtest-exe-11-05), launch.bat adds --max-frame-rate 300, README notes F3
and pull-down pops; hidden smoke test from the playtest folder: exit 0, pop push 5.38 m/s, SHUTDOWN clean.
Full evidence: research/PULLDOWNS.md.
- Cause: TU3's pop (Toolkit_CalcGroundJump 82D93618) pushes the board by the jump controls Processed2628 / 2632:
  side x -(c0 x JumpAdjustXFactor 0.2 x pop speed) + forward x (c1 x JumpAdjustZFactor 0.18 x pop speed). The pull-down's
  PrepareJump (82BDB764..B7D8) caches the LEFT stick (cInputMap 64 / 65) in Skeleton16488 / 16492; the ProcessAnimAttributes
  suffix (82BDC5B0..C620) publishes that cache (physics_jump AdjustOnPrepare, stock true) or cInputMap 64 / 68. RECOVERED in
  the TU3 listing; S2 0.3.0 implements it (attribute_finalization.rs). Our port never wrote 2628 / 2632, so pops had no push.
- Fix: `include/skate3/ollie_graph.hpp` (JumpAttributes jump_control_x / z), `tools/deck_viewer/graph_skater.cpp` (cache +
  suffix, AdjustOnPrepare from physics_jump), `tools/deck_viewer/main.cpp` (both 82D93618 call sites write 2628 / 2632).
- Not the cause (S2 = R = ours, checked): pumping 82D8F228 / F470, CalcPumpForce 82D933D0, crouching / auto pump, Crouch
  intent, prepared jump velocity 704, com_to_deck. Transition pumping already matches TU3 (bowl replay of
  tu3-20261031-182128 rows 35880..: bottom speed 10.96 vs TU3 10.99 m/s). Easy's UnintentionalPumpScalar is 1.0.
- Numbers (flat, Easy, 4.83 m/s, pull-down + Ollie, speed after landing): left stick neutral 4.743 before and after; left
  stick forward 4.743 -> 5.351 (+0.608 = 0.18 x 3.38 m/s pop). Scripts: research/pulldowns/.
- Regression: 37 scripts, all exit 0; 36 line-identical; push_ollie_kickflip_tre180 numerically different from tick 374 with
  the same outcome (its 360 flip setup holds the left stick right, which now pushes the pop sideways as in TU3).
- Build `skate 3 cpp\build-pulldowns` (fresh cmake, Release; src/generated copied from skate3-integrate, private / work /
  research/private junctions to the main checkout). Viewer builds clean. ALL_BUILD: 4 authored UI test targets fail on main's
  `windows.h` max macro (startup_fe_sound.hpp, mixmap_format.hpp, mixmap_tables.hpp; not touched here). CTest 135 / 141:
  those 4 not run, anim_graph_parity_replay and anim_motion_host_scaffold failing as on main.
- Test: `skate 3 cpp\build-pulldowns\run.bat` (University, Easy, fresh save copy): hold the left stick forward, pull the right
  stick down and pop.
- Open: the S2 port was not run (no headless runner; building it writes into the read-only reference). The pumping deck angle
  is still HOST 0 (S2 measures deck vs animated board target; compression feedback only). The UI build break above.
- Follow-up (user: "remove some of the console outputs ... really bad lag spikes when nose manualling"): the per-tick
  `GROUND tick` line (main.cpp ground_update, ~400 chars every tick while Balance / Spin is held) now prints only in
  --script-input runs or with the new `--ground-trace`; live play keeps the one-line GROUND_EPISODE summary. The user's
  session replayed through the live path (--f8-replay, hidden): 1744 -> 1342 console lines (402 GROUND lines gone),
  identical state / trick / landing lines; scripted manual_roll.txt logs unchanged.
- Follow-up (user: "add a -max-frame-rate argument and set it to 300 in ours, then have like F3 toggle the cap"):
  `--max-frame-rate N` / `-max-frame-rate N` (DebugViewerOptions::max_frame_rate, DebugViewer::pace_frame: high-res waitable
  timer + 1 ms spin), toggled with F3. User: "just get rid of F3 we dont need it": the keyboard mission sign-up (F3 =
  D-pad up, mission_host input key_up) is gone; D-pad up / scripted "up" still open it. run.bat passes 300.
  Hidden, SKATE3_HIDDEN_UNCAPPED=1: uncapped ~520-550 fps, cap 60 -> 60, 90 -> 90, 300 -> 300 (FRAME_TIMING intervals
  3.33-3.36 ms); F3 posted to the hidden window: 300 -> ~550 -> 300. Default 0 = no cap, so scripted runs are unaffected.

Latest checkpoint (2026-11-07 afternoon, same Claude side session, user: "Port TU3's board drop when grabbing an object next?" ->
"Yes, do it here"; build-parked Release, nothing committed). DONE. Grabbing an object now drops the board as in TU3
(research/OBJECT_DROPPER.md "Pushing::Enter's board drop"):
- TU3 PhysState_OffBoard_Pushing::Enter 82D442D0 inlines a switch on the SkateboardController's 448 (82D44300..82D44364, RECOVERED):
  0 / 1 / 5 -> word444 = 0, LetGoOfSkateboard 82D75440, 448 = 2; 4 (returning) -> word444 = 0, the hide 82D755E0, 448 = 3;
  2 / 3 unchanged. Nothing else in the class touches the controller, so the board stays free after the release until a
  retrieve (LT) or a mount (Y) brings it back.
- Code: `offboard_possession.hpp` `pushing_board::enter` (the switch, over the existing let_go / hide); `offboard_owner.hpp`
  `enter_pushing`; `main.cpp` calls it in the 502 Enter and logs `PUSHING tick N: board drop, controller 448 a -> b`.
- Verified: full build exit 0, no warnings; `ctest -C Release -j 4` 160 / 160 (offboard_pushing_units now 93 checks: 15 new
  for the drop's states, effect order, hand release and the hide).
  Hidden runs:
  - push5 / push6 (notes folder): 448 1 -> 2 at the grab (tick 85, board group 4 -> 7), the board lands on its wheels and rolls
    away slowly (free-board physics), the push itself is unchanged (rail 5.01135 m / -3.35381 deg, the same as the no-drop run);
    after the release the walk is NB_WALK_FWD_CYC (no board).
  - push6: walk back, Y -> 448 2 -> 4 -> 1 in 6 ticks -> BR_WALK_FWD_INTO_MOUNT at 747 -> riding 3.27 m/s after A. Repeated run
    identical (1597 trace lines).
  - push3 (pull back, release): rail 5.01427 m, clean release.
  - All: 0 graph diagnostics, 0 wipeouts, SHUTDOWN clean, `private/parks/University.layout` restored.
  - push5 mounts facing the rail it just pushed: the board lands on the rail and the idle skater enters a boardslide after the
    script ends (tick 871). That is the script, not the drop.
- Still PROVISIONAL: the held-board branch of the skeleton update (2480 bit 15), the Ground Enter the viewer runs on entering 502,
  the host continue test; not ported: the re-grab, the grab hand IK, the extra Fill fields.
- Label fix: vtable 82327364 slot 5 (82D449B8) only clears skeleton flags; the Exit that sends the Freeze message is 82D47108
  (slot 11), as main.cpp already names it.
- This session's files (all uncommitted): `tools/deck_viewer/offboard_possession.hpp`, `offboard_owner.hpp`, `main.cpp`,
  `offboard_pushing_tests.cpp`, HANDOFF.md, research/OBJECT_DROPPER.md, plus the files listed in the
  checkpoint below.

Latest checkpoint (2026-11-06 / 07, same Claude side session, user: "Port the pushing skeleton update (82BDF268) next?" -> "Yes, do it
here", then 2026-11-07 "get going again"; build-parked Release, nothing committed). DONE. In 502 the skater is now moved by TU3's
own skeleton update instead of the Biped walking controller (research/OBJECT_DROPPER.md "the pushing skeleton update"):
- New `tools/deck_viewer/offboard_pushing_skeleton.hpp`, transcribed from TU3:
  - Skeleton::UpdateOffBoardPushing 82BDF268: places the COM frame at the hold point clamped to 0.3 m of the moved COM
    (82BD41B0 / 82BDE310 = `ComLift::update`), sets 2468 bit 19 and the board target root x record board (Processed0), and has an
    unresolved PROVISIONAL target for the held-board branch.
  - UpdateRootTransformsOffBoard 82BE1058, called only from there: world-up correction 82BE0CC0, root x (trajectory x yaw),
    825C5710, and the HookToHips correction (Skeleton16272 > 0.01 m, push fraction 0.2); then world-to-animation.
- `offboard_pushing::State` additions:
  - Update's hold point (+416, 82D4508C..82D45180; seeded at Enter from Skeleton15872);
  - CalculateCollisionResponse (82D44D3C..: offset x 0.95 + Skeleton16304 x 0.5, active above 0.005 m);
  - ConsiderEmergencyExit (|Processed736| > 0.2 m latches the exit).
- main.cpp:
  - The 502 case no longer runs the Ground / Biped controller. It runs the FeetIK update (82D77330), Pushing's grab work (the new
    `pushing_state_update`, moved out of the after-tick hook: Enter, continue decision before the grab branch, spline / IK /
    CSP / MoveObject / hold point / body), then the TU3 skeleton update and GeneralUpdate's drives / targets / root derivative.
  - `pushing_tick` (after the fixed tick) keeps the qualification record, Exit and the Pushing Fill.
  - The 502 publication (offboard_owner.hpp publish) no longer runs the Ground Fill; only the FeetIK bytes 306 / 307 (82D785F8).
  - The continue reach test uses the current hands' grip.
- Verified: full build exit 0, no warnings; `ctest -C Release -j 4` 160 / 160; offboard_pushing_units 78 checks (new: hold point,
  clamp, COM placement, root motion / turn / hook correction / world-up correction, collision response, emergency exit).
  Hidden push runs (push3.txt): 502 at tick 85 or 88, the root follows the rail ~0.73 m behind, the root height settles on the
  ground through CSP's -height term (74.71 -> 74.00), hands midpoint on the grip, rail moved 5.0 m, graph diagnostics 0, SHUTDOWN clean.
- The 2026-11-06 "release wipeout" was NOT a code regression (resolved 2026-11-07):
  - Cause: test-run pollution. Every hidden run saves its pushed rail into the scratch profile's SKATER.P (the open-world props), so
    later runs restored 7 props, among them old rails lying where the pushed rail ends up.
  - The skater's physical following-COM body (record part 25) got stuck against one of them from ~tick 505. Skeleton16304 =
    part 25 - the COM target (skeleton_feedback.hpp PoseErrors extra[1]) grew to ~1.2 m. At release the Ground contact correction
    pushed the skater out at 0.1 m / tick and launched it.
  - The run script now copies the user's private/profile/SKATER.P fresh into the scratch profile before every run (read-only).
  - With that: push3.txt twice and push4.txt release cleanly (502 -> 500, no air, no wipeout), 16304 stays ~0, runs are
    deterministic, graph diagnostics 0.
  - Board drop not needed for this; it was ported afterwards (checkpoint above).
  - Real-play note: pushing a prop into another prop can block the skater's physical body the same way. TU3's own answers are the
    ported CalculateCollisionResponse / emergency exit.
- Verified 2026-11-07: full build exit 0, no warnings; `ctest -C Release -j 4` 160 / 160; final push run clean.
- Run recipe: the side-session notes `moving-object-port.md` (command), `pushing-skeleton.md` (this work, diagnostics) and
  `run-push.ps1` (copy of the run script). The scripts push3.txt / push4.txt are in the notes folder. The run script restores
  `private/parks/University.layout` from a backup: take a fresh backup first. `--offboard-trace` gives per-tick 502 roots.
- This session's files (all uncommitted):
    - `tools/deck_viewer/offboard_pushing.hpp`, `offboard_pushing_skeleton.hpp` (new), `offboard_pushing_tests.cpp` (new);
    - `main.cpp` (502 case, `pushing_state_update`, `pushing_tick`), `graph_skater.{hpp,cpp}`, `offboard_owner.hpp` (502 publish),
      `CMakeLists.txt` (the two pushing tests);
    - `animation/input/{include/skate3/anim/input/intentions.hpp, listener.hpp, src/intentions.cpp, src/listener.cpp,
      tests/input_unit_tests.cpp}`;
    - HANDOFF.md, research/OBJECT_DROPPER.md.
    - Other modified files in the tree belong to other sessions.

PLAYTEST BUILD 410405 (2026-11-08, Claude park editor session) = bc58101: the first in-play test of the real entry (hold LB, tap
B in a skate.Park; the user saw it too: "it does indeed just freeze") found two bugs the --menu-screen test shortcuts never hit:
the park crossbar modes were reset to FreePlay / Career after the "Park" suffix (tools/deck_viewer/main.cpp: the park block ran
before `crossbar_mode=session.active?...`), so the park pause menu had no Save Park and LB + B treated the park as the open world
(world_spawner set: the ObjectDropper movie opened, FE state 53 never entered = a frozen screen); and LB + B replaced the park
catalogue with the HOST DMO catalogue. Fixed; verified hidden: scripted LB + B -> editor -> placed; Start > Create > Save Park ->
saved; Start > Create > Enter skate.Park > My Parks -> loaded 258 + teleporter; University LB + B -> world spawner (flow 122);
ctest 160 / 160; seam regressions identical. NOTE for tests: `--record` holds its script while any menu is open (the run never
reaches its end tick once the editor opens), so recorded editor runs need a timeout. Playtest: exe md5 cb89e543e13d, BUILD_ID
410405 in launch.bat / README, zip build-dist\Skate3Native-playtest-410405.zip (218158's zip is superseded).

PARK EDITOR PUSHED + PLAYTEST BUILD 218158 (2026-11-07 ~20:30, Claude park editor session, user: "push all the stuff weve worked
on and update the playtest"): the user merged comp-trick-bug (b9e202a, the trick pop fix); the whole verified tree committed as
077cf08 and main pushed (origin/main 44d7a60..077cf08). Verified first: ALL_BUILD 0, ctest 160 / 160, seam regressions (a) / (b)
identical, placement 258. Playtest (build-dist\Skate3Native-playtest, zip build-dist\Skate3Native-playtest-218158.zip):
- BUILD ID 218158 (random, the user quotes it with bug reports). `_internal\launch.bat` prints only "Skate 3 Native playtest -
  build 218158" (window title too); the game's output goes to `_internal\last_run.log` (first line = build + game data path),
  errors print the log path. Previous launch.bat / exe (md5 2609e47357e1) / README in the session scratchpad playtest-before-218158.
- exe = build-parked 077cf08 (md5 e98c5546fa3a). README: build id, data included, the park editor (LB + B in a skate.Park,
  Start > Create > Save Park, Start > skate.Park > My Parks); HOW_TO_ADD_GAME_DATA says the data is included.
- Data added for the park editor: private\game-data\big\miscload.big (park templates), content\parkassets.big (pieces),
  worlddmo.big, missions.big + worldDIST_{StartPark,MegaPark,DownTownSkatePark,IndustrialSkatePark,SkateSchool,MaloofMoneyCup,
  BlackBoxPark}.big (park volumes / screenshot viewports); the DLC maps' .irradiance / .triggers / .json; the full installation
  (18042 files, 4.7 GB; it had 2088). tools/make_playtest_zip.py taken from replay-editor 72084ab (bundles installations).
- Smoke from outside the dev tree (junction C:\S3PT -> the playtest; the harness would not remove it afterwards): run.bat console
  = the build line only, exit 0; Starter Full editor: 1 park volume, 4 viewports, placed (258); Save 'PT218158' -> My Parks load
  259 + teleporter + 1 IgnoreFuser (scratch profile); the playtest's own game_data\profile\SKATER.P restored after the run.bat test.

Latest checkpoint for the PARK EDITOR (2026-11-07 night, Claude park editor session, ROUND 14; build-parked Release; committed
in 077cf08). Combined tree verified (scratch r16/): BUILD_EXIT 0, ctest 160 / 160, (a) / (b) identical, place 258, Save 'R16Test' -> load
259 + teleporter + 1 IgnoreFuser, validation 0 in every run, layouts byte-identical; the bush ride is fine (bush_re1) but see the OPEN
device loss below.
- Cold compile fixed (agent, docs/rendering/WORLD_MATERIALS.md "map shader variants", HOST): map.frag is built as `map_world.frag`
  (world programs only) and `map_character.frag` (character programs only) plus `map_world.vert`; world / DMO / ghost / foreground
  pipelines use the world variant, actor / board / hair the character one (`LOADING map shader variants: ... needing the other variant 0`).
  Pipelines compile on parallel workers (hardware threads / 2, max 11; `SKATE3_MAP_PIPELINE_WORKERS=N` overrides). Cache key = map.vert
  hash + the three variant modules. Cold `LOADING gpu phase=pipelines`: 261 s -> 20.4 s (Starter Full), 265 s -> 20.4 s (University);
  warm 0.9-1.0 s. Peak memory of a cold University load 7.9 GB parallel (6.0 GB with one worker). Pixels identical within noise.
- Ribbon labels + TU3's spline vertex program (agent, remaining.md 6.3.2, R except the listed HOST / I): 0x82869488 -> 0x82805B68 ->
  0x82805938 traced: white futuraheavy (the FE's own bmpFont / atlas, base scale 0.028 from db.big fe_fonts), "ID_SKATEPARK_OBJECT_<token>"
  text, 2..70 m with alpha ramps 2..4 m / 60..70 m, size 24 -> 12, raised 0.123 NDC, depth tested + written, off while the catalogue is
  open (T+0x3BA4). The ribbons now run `spline_defaultVS` (renderer/shaders/ribbon_spline.vert) on TU3's InitFromSplineHeader /
  Spline::Update stream, re-centred by mBC (a teleporter arch sits 1.48 m lower than round 13's CPU strips). Gizmo bar length 4.0.
  HOST / I left: the ribbons' fade uses the port's near plane + infinite far (TU3's far plane NOT FOUND); font sampler (APT clamp, I);
  held markers' label order (I); the i_cp random offset and single-strip variant (unused by park indicators).
- WARNING (applies to every earlier IDA note): several `__real_XXXXXXXX` names in the TU3 IDA DB are stale symbols imported from another
  build (`__real_41300000` holds 12.0, `__real_40a14518` holds 4.0, the old 5.04 gizmo / near-ramp value was the name, not the data).
  Read constants from the bytes (`private/menu/tu3-mapped.bin`, base 0x82000000).
- ROUND 15 sweep done (agent + lead check; report `park-editor-round15-real-sweep-report.md` in the side-session notes folder): 43 of
  the 254 `__real@` names in research/private/tu3/symbols/names.tsv do not match their bytes (list + checker:
  research/private/tu3/symbols/stale_real_names.txt, check_real_names.py). Every code / doc citation of those addresses already used the data. One code use of a name value, fixed:
  viewer/examples/dmo_physics.hpp DMO max velocity / omega 1e9 -> FLT_MAX (82AE03D0 lfs 0x8206D108; no behaviour change below 1e9 m/s:
  the kernel compares v^2 > cap^2 = +inf). Docs fixed: remaining.md 3 (0x82887B78 best = FLT_MAX), entry_exit.md (the same DMO caps),
  LIVING_WORLD.md (Actor +0x750 = FLT_MAX). Checked fine: offboard_controller's 0x3DAAAAAB (82D32D38 loads the genuine 1/12 at
  0x822F8BE8). The rotated motion-blur constants of 827F3418 (0x822F9254..64) only feed PostFX +0x4C0 / +0x4D0, and 827F3D20's 4.0 block
  feeds +0x330..+0x350: none of those fields is bound to a program constant by 827EC1C8 or 827EAE88 (I: no reader found).
- OPEN: intermittent `ERROR: Vulkan: vkQueueSubmit2 failed (VkResult -4)` (device lost), new with round 14: r16/bush.log and
  bush_re2.log (bush_re1 fine) and once in agent A's regression (b). Always at the gameplay session's third submit (`SHUTDOWN clean
  presented=2`) right after the long headless scripted ride in the loading session. Ribbons are active while riding (`PARK_EDITOR
  terrain_vi: 10 markers, 9 ribbon splines`). Not yet bisected (parallel compile vs spline storage buffer / labels).
  Evidence: each loss has an `nvlddmkm` System event 153 (a GPU reset: hang or illegal access) at the same second (15:57:06,
  16:12:08, 16:17:15), ~28 s into the run; none in the 7 days before round 14. The location ribbons / labels are editor-only
  (cleared on leave), so they are not drawn in those rides; the translated Xenos programs have no data-dependent loops. Next:
  A / B with `SKATE3_MAP_PIPELINE_WORKERS=1`, or VK_NV_device_diagnostic_checkpoints around the passes (each repro resets the
  GPU: the user's screen blanks, so run it only when the user is not playing). The diagnostic is in: `SKATE3_GPU_CHECKPOINTS=1`
  enables VK_NV_device_diagnostic_checkpoints (renderer/src/vk_renderer.cpp `report_checkpoints`, 21 pass markers in draw()); a
  loss prints `GPU_CHECKPOINT stage ... frame ... pass ...` lines. Repro loop: scratch dl/hunt.sh (bush ride, stops at the first loss).
  Evening reruns (19:27-19:50, the user's game running on the GPU at the same time): 0 losses in 24 rides: 8 current build with
  checkpoints, 8 without, 8 of the exact r16 exe that lost the device twice. So not reproducible under GPU contention. The 15:57 loss
  ran beside agent B's viewer (label14/cat3.log), which exited 0: the reset was confined to our context (a fault in our frames, not a
  whole-GPU TDR). Both r16 losses were rides started right after another ride ended. Queued: 12 checkpoint rides once the GPU is
  idle (scratch dl/hunt_when_free.sh, TAG idle).
- The test video (scratch video/) was stopped by the user after the ride clip; the editor clip was not recorded.

Previous checkpoint for the PARK EDITOR (2026-11-07 evening, Claude park editor session, ROUND 13 = the last round before the user's
own testing; build-parked Release, nothing committed). Combined tree verified (scratch r15/): BUILD_EXIT 0, ctest 160 / 160, (a) / (b)
identical, bush rides through, place 258, Save 'R15Test' -> load 259 + teleporter + 1 IgnoreFuser, validation 0 in every run, layouts
byte-identical.
- Static receivers (agent, SHADOWS.md 10, remaining.md 6.2.7, R): the static world's Update 82791CC0 (WorldPresEntity / Optimesh /
  LooseWorldPresEntity vt+0x10) and the characters' 827823D8 pick `skatepark` while IsSkatePark (82792900 is SkyPresEntity's). Generated
  10 environment + 10 character `*_skateparkPS`: in park worlds the ground receives the pieces' / DMOs' soft far-set shadows. Alpha-tested
  casters use their `shadow` PS (alpha < 0.12 killed; only DownTownSkatePark full has them). The held item has no near shadow (type 0x42,
  R). The GodHand previous camera resets on editor entry (8288DF10 / 82530C68).
- Ribbon spline techniques (agent, remaining.md 6.3.1, R): 0x827AEF08 compares the technique keys (maskstencil -> default/darken
  _maskstencil; foreground_noblur -> 0xA885326F / 0x9802B3D5 + RenderMan+0xE00 outline colour; other -> maskstencil while the catalogue
  mode, else default / darken); the VI render 0x827AFC80 draws pass 0 only, all darken then all default, after the scene view; spline
  programs, stencil 128, clip fade, three crossed strips, origin = the model's bbox centre, 22-ribbon cap; the port's blue debug box
  around marker pieces is removed. Open: labels (no 3D text path), CPU strips (HOST).
- Lead fix: viewer/src/debug_viewer.cpp update_camera: a host-owned gameplay camera is the view even without the skater's body. Before,
  the park editor's view stayed at the entry frame while the GodHand camera moved (trace r15/cam.log vs cam2.log; validation 0, (a) same).
- (Fixed in round 14: 20 s.) PROBLEM for testing: the cold map-pipeline compile is now 261 s for University's slot set (was 31-51 s before round 13): the uber
  map.frag includes 114k generated lines and every map pipeline (opaque / blend / hair / mark / ghost) compiles all of them; the 20 new
  `*_skateparkPS` grew it. Cached per private/vulkan-map-<shader hash>... (warm afterwards: ~1.4 s). Fix idea: character programs in
  their own fragment shader / pipelines (world variant without them).

Previous checkpoint for the PARK EDITOR (2026-11-07 midday, ROUND 11; build-parked Release, nothing committed). Combined tree verified in build-parked: ALL_BUILD exit 0, ctest 160 / 160, regressions (a) 332 / (b) 120 lines
identical, bush rides through, editor smokes (53 place: 258 pieces; 53 / 55 catalogue screenshots), Save Park 'R13Test' -> My Parks
load (259 pieces, teleporter slot, 1 IgnoreFuser piece TerrainPool-only), validation 0 in every run, private/parks layouts byte-identical
(scratch r13/; note: `--screenshot` ends a run at its capture, so the load run must not take one).
- Post-effect set 286 (agent, remaining.md 6.2.4, docs/rendering/SKY_POSTFX.md, R): 0x827F4D28 picks 286 while RenderMan+0x34786 and
  clears 0x10 -> 0x10E in every park world (riding + editor): bloom, effect 0x100 `postfx_visualfxPS`, effect 8 (downsample,
  `tap9dofMotionBlur`, 0x699192F3), the edge pass on the offscreen target, the full `postfx_uberPS` (renderer/shaders/park_postfx.frag;
  characters marked stencil 255 by park_char_mark.frag, 8307DDAC). Defaults while riding: motion blur intensity 100, f_maxCoC 0 (camera
  motion blur, no CoC DOF), colour cube never applied (f_bTint.x = 0 in every set). `SKATE3_FAST_UBER=1` forces the fast uber (A/B).
  HOST: blur per drawn frame (TU3 30 Hz), no camera-cut reset, the port's bloom chain feeds f_bloom_texture.
- Static world-shadow map (agent, SHADOWS.md 8, R): WorldShadowView (RenderMan+0x19940; fit 827FCC60 half extent 28.8 centred on the
  camera, cull 827FCD28, matrix 827FB608, casters 827FD170 depth-only with cullmode 5) into the 512 x 512 D24S8 shadowWorld, drawn only
  while S+0 = 0 -> open worlds only (every park world skips it). Readers: characters, DMO default / ghost (no static-world program).
  Corrected: 82531A38 is CasCamera::AssumeControl; outside CAS S+0 = IsSkatePark, so park worlds use `rendering/csm_park_edit` (not
  ported yet). HOST: casters are <= 256-triangle blocks (the flattened map has no entity / island AABBs).
- ROUND 12 (afternoon; combined tree incl. the anim session's grab board-drop re-verified in build-parked, scratch r14/: BUILD_EXIT 0,
  ctest 160 / 160, (a) / (b) identical, bush rides through, place 258, Save 'R14Test' -> load 259 pieces + teleporter + 1 IgnoreFuser,
  validation 0 in every run, layouts byte-identical):
  - Park-world CSM (agent, SHADOWS.md 9, remaining.md 6.2.6, R): `rendering/csm_park_edit` (far half extents 18 / 50, sigmas 0.9 / 0.4,
    g_CSMExpBias (0.008, 0.008, 88)) + the world collection's heights / shadow colours (StartPark 0 / 10, blue shadow colours); two far
    cascades blurred into the 1024 x 512 exponential atlas (827FBDC8 / 827FC4D0 / 827F82F8 iteration 0); in parks the near cascades get
    characters only (type & 0x2F80), pieces + DMOs cast into the far set. Visible: pieces shadow each other, sun-away faces take the
    world's shadow colour. Samplers (R): shadowAtlasDepth / shadowWorld BORDER white, so DMOs beyond the maps are lit (fixed: an open-world
    DMO at ~84 m was drawn dark). Motion blur previous camera = the camera sim's previous tick lerped with the frame (827E1E30 / 828E1588),
    reset on effect 0x400 / the ghost camera (827F3418). A/B: SKATE3_PARK_CSM_OFF, SKATE3_MOTION_FRAME_PREVIOUS.
  - Open-world DMO distance fade (agent, remaining.md 6.2.5, R): 0x827C1188 in open worlds only; livingworld_models/dynamicobjects
    {opaque 75 m, transparent 90 m}; `ghost` 0xEFCD14BE two-pass (depth pre-pass, then blended `dynamicobject_ghostPS`) ahead of the item
    states. Open-world projected lightmap = TU3's default `missingtexture.Texture` (miscboot.big; grey edge texel caps highlight's light
    at 0.525), not the earlier white HOST slot. A/B: SKATE3_DMO_FADE=0.
  - Open after round 12: whether TU3's static environment switches to `*_skateparkPS` in park worlds (82792900's owner class not found;
    if yes, the park ground receives the pieces' shadows); the held preview's ground shadow (TU3's near rule drops it); alpha-tested
    casters drawn solid; mMatrixPrevious's writer; the GodHand camera's previous (HOST: drawn frame); spline maskstencil variants.

Previous checkpoint for the PARK EDITOR (2026-11-07, Claude park editor session, ROUNDS 9-10 of the same goal; build-parked Release,
nothing committed). Combined tree verified in build-parked: ALL_BUILD exit 0, ctest 160 / 160, regressions (a) 332 / (b) 120 lines
identical, bush test rides through, editor smokes (53 place, 53 / 55 catalogue screenshots), Save Park 'R12Test' -> My Parks load (259
pieces, 3 objects, teleporter slot, bush TerrainPool-only), validation 0 everywhere, private/parks layouts byte-identical (scratch r12/).
- Catalogue text (lead, R, fe.md): GetSubCategories 825B4988 returns Snprintf("%s (%d)", localised category, unlocked count) ("Premade
  Terrain (14)"); item keys by 82881750 (terrain: name[3 .. next '_')) / 82881860 (DMO: after the last '_') -> ID_SKATEPARK_OBJECT_*
  ("Fun Box A", "Construction Barrier"). Before: raw keys / "#model_name" on screen.
- Spawner parity + gizmo (agent, round 9): state 55 bars on G+5965, state 55 masked blur, gizmo in 53 and 55 (round 10 moved it back
  into the scene pass: TU3's "PostFX::End" 0x827EDDB8 actually BEGINS the scene target; gizmo / VI ribbons are drawn before the post
  effects, R).
- Rendering (agent, round 10, remaining.md 6.2.3): one SceneRenderView, multi-pass techniques' pass 0 after the single-pass keys (the
  foreground order, R); RenderMan+0x34786 = IsSkatePark of the loaded world (0x8279EBA0 via message 0x4B6965CE from 0x828A2D28), so park
  worlds use `skatepark` programs when riding too; DMOs everywhere now use `dynamicobject_defaultPS` / alphatest default (generated;
  shadowWorld bound to a white HOST stand-in: the port has no static world-shadow pass); open-world props drawn from the retail models.
- DMO / store (agent, round 10, entry_exit.md 5.17): OnlineBackEnd+708 is online-only (offline unload always despawns spawns); locator
  flag 4 on delete keeps the persistence record with the last transform (the object returns at the next load: ported); 82C07D20 group 11
  / group-12 0x4000000 flags ported (unit-checked; pedestrian capsules reach the board's reports); the camera's flag 4 is the
  VehiclePool (pedestrians are never in a line batch); SkaterPool board-first R; offline store: always (6, 156) -> popup 0x83 in 2 s, R.
- NEXT at the time (done in round 11 above): set 286 and the static world-shadow map. Still open: spline maskstencil variants, the
  open-world DMO distance fade (`ghost`), the open-world projected lightmap for `highlight`.

Previous checkpoint (2026-11-06, Claude park editor session, ROUND 8 of the user goal "implement all of skate 3 park editor ... proper
ida reference ... park collision ... maps save and load ... skate 3s existing UI ... logic flows found in IDA"; build-parked Release,
nothing committed). The open list of research/PARK_EDITOR.md was worked through (lead + three agents; details per item in
research/park_editor/entry_exit.md 5.15 / 5.16, remaining.md 1.7 / 6.2.2, godhand.md 5.1; IDA copies sk83_tu3-pe-{ui8,states8,phys8}.i64):
- Pools (lead, 5.15, R from InitWorld 82764FE8): SkaterGround / DmoGround #1 / PedestrianGround get the GroundPool collection only;
  IgnoreFuser pieces (he_Bush / hc_Hedge / hd_Shrub) live in the TerrainPool alone, so the skater rides THROUGH them in TU3. The port
  had them solid: now out of the collision world (props still meet them via dmo_physics::terrain_pool; flag-8 lines via
  park_session::terrain_only_raycast). The GodHand camera 82886500 (flags 1) ignores props: CollisionWorld::sphere_cast(...,
  include_bodies=false) in the park and in state 55.
- Editor UI (agent, R): catalogue sort 8287FD60 sorts categories by EBF090FD5D04A1C6 (same order as before); the "bar4C sound" is the
  LIVE achievement park_beautification (logged only, no LIVE); camera height ceiling from world field DDCCAD53668817DD (StartPark 35,
  Downtown 25, Industrial 29, MegaPark 45); the axis gizmo is retail (0x8277F838: rotate tori / stepped-move tubes, ported into the
  ribbon pass); G+5965 = the Feng Shui candidates switch; the spawner's fixed eye = flow 122's ring start spot P1+0xBF0; the
  newly-unlocked clear now runs at the world unload; Cm+192's filler 825CD8D0 has no caller (empty in TU3 too).
- Item states (agent): the masked FE blur reads 0x1202B885's stencil (catalogue open: world blurred, preview sharp; blur_masked.frag
  from blur_hBlurMaskedPS); DMOs drawn with their native skatepark / highlight / selectededges / foreground programs (141 materials);
  0x14D5E4F4 = `selectededges` (I); `ghost` is never selected in a TU3 editor flow (not ported, R).
- DMO physics (agent, 5.16): the skater's 50-row buffer FLUSHES (827654A8..B4 allowMultipleContactWrites 1; the earlier "0.0" was the
  next pipeline's): board + skater share one buffer per job now (no trace change); the gameplay camera's batch is flags 7 (sees DMOs,
  already so); catalogue-spawned DMOs get the null asset id and are NEVER saved by TU3 (82C52718 / 82C50950): the port now drops them
  at a restart (USER-VISIBLE CHANGE: open-world props added from the catalogue no longer persist; picked-up world objects keep their
  SKATER.P record); world unload keeps the persistence table (828A2A08 -> 82883D48); DMO ground material {0, 0, 1.0}; 82C07D20 flags.
- Verified on the combined tree (build-parked): ALL_BUILD exit 0, no warnings; ctest 160 / 160; regressions (a) 332 and (b) 120 lines
  identical; bush on the Starter Full ride: rides through (was: stopped at tick 220); Save Park 'R10Test' (259 pieces, 3 objects,
  teleporter pair, a bush) -> My Parks load: 259 pieces, 3 objects, teleporter slot set, bush TerrainPool-only; editor place smoke
  (catalogue -> place: 258 pieces); validation 0, SHUTDOWN clean; scratch profile profile_r10; private/parks layouts byte-identical.
- STILL OPEN (PARK_EDITOR.md "Open / not done"): online-only (branding 2..6, the store's logged-in half, LIVE achievement grant); the
  name of 0x1202B885 and the world-vs-entity draw order; the DOF chain fed by selectededges' alpha; state 55's editor blur and gizmo;
  82C07D20's group-12 0x4000000 / groups 4 / 11; dword_83067080+708; locator flag 4; Presentation+0x2E658's writer. Not run in the
  real game (user declined the recomp): the locked-item soft lock, the 26 four-triangle seam pairings.
- Last agent of the day (R; IDA copy sk83_tu3-pe-ui9.i64, docs PARK_EDITOR.md / remaining.md 1.7, 6.2.2, 6.4 / godhand.md /
  entry_exit.md 5.10): state 55's bars use the G+5965 candidate list (825C7480 writes it, 0x8288F048 reads it); state 55's catalogue gets
  the masked blur (825C7480 -> 0x8288DB00(1)); the gizmo (0x8277F838, gated by mailbox +40, both states) is a dedicated pass after the
  post effects with LESSEQUAL + z write (vk_renderer `gizmo_pipeline`, `depth_resolve_image` under MSAA). Agent's checks in build-parkvalid:
  no warnings, ctest 160 / 160, both regressions identical, validation 0 (also with the layer on, MSAA and --no-aa), screenshots in the
  scratchpad ui9/. NOT YET re-verified in build-parked on the combined tree (another session edited main.cpp / offboard_pushing at the
  same time): first thing tomorrow = rebuild build-parked, ctest, the two regressions, a state-53 and a state-55 editor smoke.
  Still open from it: RenderMan+0x34786's writer (I), open-world DMOs on the diagnostic shading (HOST), SimpleDraw's rasterizer state,
  the VI ribbons drawn after PostFX::End in TU3 (0x82799418; the port draws them in the scene pass).

Previous checkpoint (2026-11-06, same Claude side session, user: "Port pushing's skeleton position and stick node"; build-parked
Release, nothing committed). DONE. Object pushing's remaining PROVISIONAL physics inputs are TU3 ports (research/OBJECT_DROPPER.md
"Update (2026-11-06): pushing's skeleton position, hands and stick are TU3 ports"; listing compares in the side-session notes
pushing-skeleton-tu3-compare.md / pushing-cvars-tu3.md):
- Stick (RECOVERED): there is no anim_moveobjects node (that hash is the MovingObject behaviour's class). TU3's input listener helper
  8259C4B0 (Fill 825999F0 at 8259AAA0) maps the sticks through three inputlistener/default curves to OB_ObjectMvZ / X / Rot; the
  graphs carry them (CreateMGIntentFromAGIntent -> AttachIntent) to ProcessAnimAttributes 82BDBBC4.. -> Processed 2784 / 2788 / 2792,
  which MoveObject reads. Port: `animation/input` produce_object_move (opt-in `ListenerContext::object_move`, emitted inside
  produce_offboard_discrete in Fill order; the Rust reference has none), graph_skater loads the curves and maps the attributes
  (`OffboardAttributes::object_move_*`), main.cpp feeds MoveObject from them instead of the raw stick. Retail's rotation curve is all
  zero: only right stick X turns a pushed object.
- Cvars (RECOVERED): TU3 has none for this group; the release build folded them into .rdata literals, all equal to the Skate 2 values
  (some pre-squared). `offboard_pushing::Cvars` cites each literal and reader; HandsLevelToBeginIKBlend 0.1 is INFERRED.
- `offboard_pushing::State`: ComputeTargetHandIK 82D45D30, UpdateTargetHandIKBlend 82D463D8 (82E0A570 = foot_ik::interpolate_affine),
  StartTargetHandIKBlend 82D46218 (TU3 clears the flag under one frame), the full CalculateSkeletonPosition 82D46610 (raw-hand
  midpoint to the grip, crouch integrator, initial-grab blend from effective * (0, 1.2, 0.7216 + 0.125), hand IK targets, alignment
  angle, movement / max-speed clamp, -height, min-delta blend; TU3 adds no collision offset there), the hand IK blend step, FillPhysOut
  from the BLENDED hands; MoveObject reads the current hands' axes and the blended grip. All pushing curves use TU3's PointGraph
  evaluator 82481E10. The pushing hook runs Update's TU3 order with the graph's raw parts (hips 23, hands 3 / 7) composed with the
  skeleton root, Processed 192 / 2664 and the OffBoard FeetIK +296.
- PROVISIONAL (still host): the skeleton update applies CSP's X / Z delta and the alignment turn to the Biped controller's frames (no
  Y term, no +416 hold-point clamp); collision response / emergency exit, the re-grab of another spline, the grab hand IK and
  FillPhysOut's extra fields are not ported.
- MoveObject re-transcribed from TU3 82D45318 (user: "Yes, do it here"; OBJECT_DROPPER.md "MoveObject re-transcribed from TU3").
  The first pass had the Skate 2 port's structure. TU3 instead:
  - multiplies the speed limits (not the output force) by the mass curve's force scale (+1152);
  - has no correction torque, no idle-force fade and no torque scale (+1156 and +1172 are never read; keys 0xD982.. / 0x4563..
    dropped from `Tuning`);
  - jerk-limits the applied force itself (4 N per tick, +672);
  - fuses the yaw PID's I / D terms in the other order;
  - doubles the target velocity when the grab record's word 272 is set (DMO splines pass 0: 82589130 at 8258946C);
  - raises the velocity along half the collision offset when that response is active (ported; never active in the viewer).
  The vector PID 82D4E118 matches the C++. All pushing angle wraps now use TU3's floor form.
- Verified (after the MoveObject pass): full build-parked Release build exit 0, no warnings; `ctest -C Release -j 4` 160 / 160 (the 158
  plus the two new pushing tests); input unit tests 795 checks (new object_move()); new ctest offboard_pushing_units (63 checks,
  incl. MoveObject: force-scaled limits, 4 N jerk ramp, no fade, unscaled torque, the word-272 doubling, the collision response,
  the tolerance latch) and
  offboard_pushing_stock (5, db.big keys and the zero rotation curve). Hidden push run (side-session note pushing-skeleton.md,
  push3.txt): 500 -> 502 at tick 87; MVOBJ_HANDS_ON -> HANDS_ON_CYC -> PUSH_CYCA / CYCB; crouch 0.24 -> 0 (reach blend) -> 1 by
  0.5 s (at full crouch the hands are still ~0.1 m above this 0.5 m rail, so it saturates; they came down ~0.35 m); hands midpoint on
  the grip within 0.5 s; align -5 degrees at the grab, then ~0.3; MoveObjectRot 0.78 from right stick 0.8. With the TU3 MoveObject
  (run 3): the force ramps 4 N per tick (-4 N on the grab tick), torque +-6 unscaled, the rail moved 5.01 m and turned -3.4 degrees
  (-1.7 with the Skate 2 MoveObject); let go 621; graph diagnostics 0; SHUTDOWN clean. `private/parks/University.layout` restored byte-identical; profile / career sidecar went
  to a scratch copy.

Previous checkpoint (2026-11-06, Claude park editor session, user goal: "implement all of skate 3 park editor ... proper ida reference ...
test park collision ... maps save and load ... skate 3s existing UI ... logic flows found in IDA"; build-parked Release, nothing
committed). The awake-prop HOST rest notice of the checkpoint below is GONE (agent; research/park_editor/entry_exit.md 5.14, IDA copy
sk83_tu3-pe-dmo4.i64, dumps research/private/tu3/symbols/pe-dmo4/run1..12):
- Line queries (R): Island::AcquireLineBatch 82764AB0 tests the DMOPool (flag 2) at each body's CURRENT pose, falling, awake or frozen
  (respawn AdjustSpawnPosition 82598428, NIS 828600C0, grab splines 82D744F8: flags 7; dropper pick 82882BC8: flags 3; via wrapper
  8275E3A8). Port: CollisionWorld::set_dynamic(tris, bodies) keeps each prop's triangles as a range outside the tree, move_dynamic moves
  it in place every step it moved (collision_contracts checks); main.cpp place_triangles keeps open-world props and park objects (their
  ParkState rows + the park collision) at the current pose. OPEN (small): TU3's GodHand camera 82886500 sweeps only flag 1 (GroundPool);
  the port's editor camera still sees props.
- Saves (R): DynamicObjectsBackEnd::SaveData 82510698 runs in every profile save (InitAutosave 0x478AA499 -> 825DE0B8, posted by
  TriggerAutoSave 82855B18 / its Lua binding / skater + career screens; leaving Options 8260D158). Leaving the spawner (825C5EA0) does not
  save; on world unload no save request was found. UpdateTransforms 82C49958 -> UpdateObjectPersistentData 82C50950 refresh each
  object's transform (I: every frame), so an awake prop is saved where it is. Port: ProfileSave::set_before_write writes the SKATER.P
  records at every profile save (no longer on each place / delete; the HOST private/parks/<map>.layout still is); test hook
  `--autosave-at FRAME` stands in for InitAutosave. Park props: Save Park from block B (unchanged).
- HOST: the off-board / respawn world copies are refreshed when a body freezes and leave awake props out (`resting_asset`, ~0.4 s per
  refresh on University).
- Verified: ALL_BUILD exit 0 (no warnings), ctest 158 / 158; 5-pad ride identical to pads_fused.log (332
  lines) and Starter Full ride identical to full_final2.log (120 lines), both exit 0 (scratchpad r8_*.log). Agent's hidden University runs (scratchpad dmo4_*.log):
  the kicker stays awake, a line query hits its own triangle at its current pose (`DMO_LINE`), `--autosave-at 700` saved it awake and
  the next run restored exactly that transform; private/parks/University.layout byte-identical to before.
- User decisions (2026-11-06): no recomp run for the locked-item YES soft lock or the 26 four-triangle seam pairings (the IDA trace and
  the recovered piece order are accepted); MaxDeltaAngle left as it is (already TU3's 2.0 from the MovingObject side session below; not
  touched here).

Previous checkpoint (2026-11-06, Claude agent of the park editor session, task: finish the DMO physics without PROVISIONAL rules;
build-parked Release, nothing committed). DONE (research/park_editor/entry_exit.md 5.14, IDA copy sk83_tu3-pe-dmo3.i64, dumps pe-dmo3/):
- TU3 solves with m_MaxIteration 50 every frame (Step_UpdatePrePhysics1 82763E00, mode 3; Params' 25 is overwritten) per island
  (82DC3820 / 82AE5358 / 82AE30F0). deck_lab.cpp: pool rows of props the skater does not touch are solved in their own loop after the
  lab's (the skater's solve unchanged); a touched prop joins the lab's loop in the kick order (I). BodyPool::contacts returns
  PoolContacts{pool, skater}. dmo_physics: 50 iterations, Contact::IsValid complete (GetOrthogonalError 8277B4D0), DmoGround #2 over the
  World's TerrainPool (8275D4B0, the live park's pieces' own meshes, unreduced: 82763EE0 r8 = 0; host provider in main.cpp
  `dmo_physics::terrain_pool`), rest guard removed (a HOST rest notice keeps the save / line-query solidity; the body stays active).
- The kicker's resting jitter on University is TU3's own 50-row TempContactBuffer reduction (82779D60 / 82779EB0 / 827798F8) on the
  static ground: identical code, so TU3 keeps that hull awake too; on park pieces it sleeps by TU3's counter.
- Verified: 5-pad ride (332 common lines) and Starter Full ride (120 lines) identical; ctest 158 / 158 (a 158th test was added by another
  session). In the live Starter Full park a dropped kicker / barrier sleep by TU3's counter (t 87 / t 133), and ridden into (lip first,
  back first, barrier) they wake and sleep again 8-18 steps later; on University the kicker and a dropped barrier stay awake (host notice).
  Test drops write private/parks/StartPark.layout: the scratch runner park3_run.sh restores it (empty).

Previous checkpoint (2026-11-06, same Claude side session, user: "Port TU3 MovingObject and the MaxDeltaAngle default"; build-parked
Release, nothing committed). DONE. Object pushing's MVOBJ states now run TU3's MovingObject family instead of stubs:
- New `animation/host/{include/skate3/anim/motion/moving_object.hpp, src/motion/moving_object.cpp}` (RECOVERED from the TU3 listings
  named there; the Skate 2 port's skate3 motion_moving_object.rs was the read-only cross-check and matches, incl. a full listing compare
  of Update 82BB6A20): InitMovingObjects::Begin 82BB63D8 resets SkaterAnim's 0x28-byte MovingObjectsCoefficients
  (`MotionHost::moving_object_coefficients`, SkaterAnim +15280, ISkaterAnim vtable 8231E170 vt+88 / vt+92); MovingObject (ctor 82BB64B8:
  direction / BlendOutOverNextCycle; Begin 82BB6860 copies the block, shifts the direction history, SetMirrorNextAnim vt+40 = 82B98788
  -> flags bits 22 / 21 when the side is not FootForward vt+32 = 82B97388; Update: strength / crouch / speed clamps, push <-> pull flip,
  transition directions spread the turn to 0 / pi over the frames left (+ the next cycle), other directions turn at 2 degrees per tick
  towards atan2(-x, z), ClampAngle 82BB79D8 arcs, attributes angle / strength / crouch / Crouch / Speed, publish vt+92). The
  reference's path registry for these nodes (`stock::MovingObjectRegistry`) is gone: TU3 has no path attribute there.
  The strength curve is class 0x97B0272A2A7E54F8 / "default" / field 0xC3A15E5DE438066F, checked to be the layout +0xA0 field Update reads
  (`MotionSettings::moving_object`, loaded last in load_motion_settings).
- AngleAdjustByAnimationEndLessThan: MaxDeltaAngle default 2.0 (factory 82BC6398), evaluates the published block and the current tree's
  length - time (vt+20 / vt+24: INFERRED from the riding.cpp GetLength note). IsMovingObject: TU3's sector test (factory 82BC4D60
  anglestart / angleend degrees -> radians; Activation 82BA6038: |movement| > 0.1 and atan2(-x, z) in the arc) replaces the Skate 3 Rust
  reference's "state == 502" (the reference never reaches MovingObjectNew; parity replays unchanged).
- Input record: `stock::GameplayConditions::moving_object_record` = PhysOut OffBoard +0 / +4 / +8 / +C / +1C (Pushing FillPhysOut
  82D46FD0). Deck viewer: `graph_skater.hpp OffboardPublication::anim_obj_*` filled by the pushing hook (main.cpp) from
  `offboard_pushing::State::anim_object_record()`; the approximate skeleton speed follows CalculateSkeletonPosition (INFERRED, Skate 2
  structure) with PROVISIONAL cvars (ApproxSpeedBlend 0.15, NoSpeedTimeout 0.1 s, Skate 2 initial values), crouch PROVISIONAL 0.5 (its
  terms are not ported) and the current hands frame for the blended one. FIXED host bug: `update_spline` re-swapped the freshly rebuilt
  spline every tick, toggling the grip offset (hands jumped along the rail on alternate ticks; visible as movement X +-1.55 by tick
  parity); it now re-applies the retained reversal. Diagnostic: `PUSHING tree tick N: <tree> | record ...` on each tree change.
- Verified: full build-parked Release build exit 0, no warnings; `ctest -C Release -j 4` 158 / 158 (new anim_motion_family_moving_object:
  math, parsing on the stock graph = 32 AngleAdjust at 2.0 / 26 IsMovingObject / 58 MovingObject, the layout +0xA0 check, Begin mirror
  bits and Update on a stock PUSHLEFT node); graph parity 217 / 217. Hidden push run (University from the recomp installation,
  `--dropper-live-test RailLongFlatLow,3,90`, script in the side-session notes `moving-object-port.md`): 500 -> 502 at tick 88,
  MVOBJ_HANDS_ON -> MVOBJ_HANDS_ON_CYC while still -> MVOBJ_PUSH_CYCA / CYCB while pushing, rail moved 4.57 m, let go at 581,
  graph diagnostics 0, SHUTDOWN clean, validation 0.
- Side effect to know: the first run (without --career-progress-save) re-saved `private/career-progress.s3host` (17 available, 0 completed;
  looks like a load / save round trip, no backup to prove it); the live-test placement rewrites `private/parks/University.layout`
  (restored byte-identical from a backup). Scripted push runs should pass `--profile-dir` and `--career-progress-save` to a scratch folder.
- OPEN: pull / transition directions and the AngleAdjust sub-states were not observed in a live run (they need movement reversing
  against the hands, which the PROVISIONAL body rarely produces); CalculateSkeletonPosition's crouch terms, the blended hands and the
  anim_moveobjects graph node (stick mapping) are still PROVISIONAL (research/OBJECT_DROPPER.md).

Previous checkpoint (2026-11-06, Claude side session started by the park editor session, task: fix the two long-failing anim tests;
build-parked Release, nothing committed). Both pass now; causes (details + TU3 listing: side-session notes `anim-test-fixes.md`):
- anim_motion_host_scaffold: the 2026-11-04 object-pushing work added `AngleAdjustByAnimationEndLessThan` to the MotionCondition
  factory (conditions.cpp), but the scaffold's independent name table lists only what the Skate 3 Rust reference recognizes (it has no
  MovingObject family), so its 32 authored instances failed "factory/unsupported table agree". Fix: the table lists it as a TU3 port
  beyond the reference (factory 0x82BC6398, Activation 0x82BA7598). (The MaxDeltaAngle 2.0 default found here is fixed in the
  latest checkpoint, together with the MovingObject port.)
- anim_graph_parity_replay (215 -> 217 / 217, 55014 / 55014 ticks): a2afa82 "Nate pop" ported TU3's transition-node pool (82D181D0,
  4 nodes / 3 blends; Play 82D186F8 collapses the oldest blend when a blend finds 3 alive) and transitionUnder under the newest node.
  The recordings come from the Rust reference, whose play() has neither, so goofy_holddark_Kickflip_14 / _8 differed on one tick
  (153: the finished DCATCH_OUT2 -> IDLE blend collapsed at the brace Play instead of being pruned a tick later). The earlier bisect
  ("fails from 0128f17") was wrong: 0128f17 changes nothing the replay links. Fix: playback `TransitionNodes { Tu3Pool, Unbounded }`
  (MotionAnimation::transition_nodes, default Tu3Pool = the game, unchanged); the replay's reference mode selects Unbounded like its
  other reference switches; --tu3 keeps the pool (out.cmd differs from the reference on exactly those 2 ticks there).
- Files: animation/playback/{include/skate3/anim/playback.hpp,src/playback.cpp}, animation/host/tests/{graph_parity_replay.cpp,
  motion_host_scaffold.cpp}. Fresh full build of build-parked (Release, exit 0), then
  `ctest -C Release -j 4` in build-parked: 157 / 157 passed (was 155 / 157).

Previous checkpoint (2026-11-06, Claude side session, ROUND 2 DONE (see below), user goal: "implement all of skate 3 park editor ... proper ida
reference ... test park collision as the current park collision gets stuck on seams ... make sure maps save and load ... use skate 3s
existing UI ... do not stray from the logic flows found in IDA"). Build dir `build-parked` (Release, own; deck viewer + memcard tests).
TU3 research (IDA copies sk83_tu3-parked / pe-*.i64, dumps research/private/tu3/symbols/{parked,pe-fe,pe-cursor,pe-ops,pe-save,pe-bake}/)
is written up in the side-session notes folder `park-editor-{cursor,ops,save,fe}.md`, `park-collision-bake.md` (to be folded into
research/PARK_EDITOR.md). Findings so far:
- SEAMS (root cause, RECOVERED): the port merged park pieces as their VISIBLE triangles (no edge codes, two-sided). TU3 instead fuses
  every committed terrain piece's own RX2 ClusteredMesh (+ piece matrix) into ONE runtime ClusteredMesh (SkateParkView 0x827765C0 ->
  0x828728B8 -> rw ClusteredMeshBuilder 0x82AC0380 / build 0x82876188, weld 0.02; pieces with IgnoreFuser keep out), so piece seams
  become matched flat edges. Using each piece's own mesh alone (done: viewer/src/debug_viewer.cpp park_model_collision,
  assets::load_park_model_collision) still stops riders: the next pad's boundary edge byte 0x62 (convex) gives the front wheels a
  56-degree ghost contact (tick 158, noisy 5-pad test). NEXT: port the builder (spec park-collision-bake.md) and fuse at load / edit.
  Test hooks: `--park-layout FILE` (instead of private/parks/<map>.layout), `--host-park-collision` (old visible-triangle path);
  test layouts / ride scripts in the session scratchpad (pads_*.layout, pads_ride.txt, seam_run.sh).
- SAVES: assets/content_save writers added (build_park_block / build_park_body / build_content_header / build_saved_park_info /
  content_file / ContentFolder); the user's 16 Xbox SPARK parks rebuild byte-identically outside the heap tails (memcard_save_tests).
  NEXT: SPARK_SKATER folder in the profile dir replaces private/parks/<map>.layout for Save Park / My Parks / load.
- Editor sim (GodHand 0x8288BAF0, cursor/camera/modes/rotation/picking/validity/commit) and the object operations (terrain manager
  0x828662B8, Feng Shui 0x8288EF58 / 0x8288F1B8, variants, palette, dirty flag P+661) are specified; FE state 53 / quick menu spec
  pending. Nothing committed.
UPDATE (same session, later): DONE and verified hidden (build-parked Release):
- src/park_collision.cpp fuse_park_collision (port of the builder: transform, weld 0.02 lowest-index, degenerate + coincident opposite
  faces between pieces removed, edge matching by welded ids / best m, edge bytes 0x82AC2438, vertex disable 0x82875200); the viewer fuses
  every terrain piece (IgnoreFuser pieces and DMOs keep their own mesh; --park-unfused-collision compares). 5-pad noisy test: speed
  constant over every seam (was -1/3 per seam). Starter Full: 256 pieces -> 57002 triangles, 170524 matched edges. OPEN: the ground-plane /
  underside stages (0x82874248 / 0x82873EA0) are not ported (constants asked of the bake agent): a ramp's bottom edge at y=0 can still
  give a runout (Starter Full long ride, tick 204).
- assets/park.hpp (ParkState, park_rows / park_quaternion, version-aware parse_park_block v2..12), object_dropper load_park_recipes (all
  CAPPartDB columns, newest cumulative recipe across parkassets.big + DLC), viewer/examples/park_session.hpp (current park, templates read
  from big/miscload.big at run time instead of private/parks/templates, SPARK_SKATER in the profile dir, staged My Parks load),
  assets ChoicePopup (popup/sk8popup), Save Park flow (keyboard -> duplicate ALREADY_EXISTS / OVERWRITE popups -> MAX_SLOTS -> capture
  -> JPEG -> write), My Parks from the container (LOAD_PARK_CONFIRM, delete with PROMPT_DELETE / DELETE_DATA_FINISHED). Verified: save
  writes retail-size files that pass memcard_save_tests' container checks; My Parks loads it back onto DIST_StartPark.
- assets/jpeg.{hpp,cpp} (agent; baseline codec, decodes all retail thumbnails / screenshots), assets/park_godhand.{hpp,cpp} (agent; GodHand
  port with tests; snap matcher PROVISIONAL).
- LIVE PARK (park worlds): every recipe model is registered as a park palette before the native world step (materials + shared
  textures, park tint sentinel -1; map.frag takes the piece tint from native_uv2 = DebugViewer::park_tint_uv); pieces are drawn through the
  dynamic props (park_session::append_geometry, not shadow casters: upload_dynamic_props caster count) and collide through the host fuse
  (park_session::rebuild_collision, dynamic tree, also fixes the cached district tree keeping stale piece collision across reloads).
  Load +2 s (palette 1.9 s). Ground / underside fuse stages ported (bake agent's 5.6b constants 0.05 / 0.01 / 0.1 / 0.005).
- EDITOR (park worlds): viewer/examples/park_editor_host.hpp (GodHand + provider callbacks over ParkState: pick = ray vs piece bounds HOST,
  pick-up hides the original, commit / release / remove, Feng Shui counts 200000 tris / 748 pieces / 47-48 DMOs, undo snapshots 6), FE
  state 53 TU3 handlers in pause_submenus.cpp dropper_tu3_input (free cam / catalog / manipulate / group, SetMode 825CC4F8, natives from the
  live state), raw TU3 key codes incl. releases from pause_menu_host (FeInput extended), per-frame OnUpdate timers + GodHand tick + camera +
  ghosts in main.cpp. Verified hidden: X catalog -> A -> A spawn -> stick -> A place: 257 pieces, fuse rebuilt live, retail HUD shown.
- QUICK MENU (state 54): ObjectQuickMenuScreen on objectdropper/objectquickmenu (Back button): options (snap / invert / speed / collision
  -> GodHand), colour (64-colour palette grid, live preview, apply / back / apply-all), branding (off / local), copy / paste, undo /
  redo (6 snapshots). Verified hidden: place -> Y delete -> Back -> Undo restores the piece (256 -> 257 -> 256 -> 257, fuse rebuilt each time).
- Regression: University ride_ollie_kickflip identical to build-integrate (68 POS samples, state sequences). memcard_save_tests pass.
- Docs: research/PARK_EDITOR.md (index, labels, open items) + research/park_editor/*.md (the five TU3 specs); installer_manifest entries.
- (Was OPEN here: snap matcher + piece snap points, terrain socket validity, style / size variants, Feng Shui bar values, editor cursor
  model, park volumes, authored screenshot camera, teleporters. ALL PORTED in rounds 3-7: see research/PARK_EDITOR.md's port table
  rows snapping / TestPlacement / variants / Feng Shui / item states / editor entry / teleporters / park screenshot. The current open
  list is PARK_EDITOR.md "Open / not done" only.) Nothing committed (build-parked only).
ROUND 2 (user: "implement everything ... read from game files is a priority"): in flight = agents for game-data park models
(assets/park_models.*, build-parkmodels), snapping (assets/park_snap.*, build-parksnap), placement validity (assets/park_validity.*,
build-parkvalid), research remaining.md / entry_exit.md. Done here: catalogue from db.big fe_park_categories + newest recipes
(set_park_catalog, no park_catalog.txt), ParkSetup lots / templates from the world collections (records hook, no parks.txt),
AttribDatabase::add_collections + load_attrib_database_with_dlc (DLC vaults: Downtown Night lot), park_session::database, catalogue
natives (GetSize / GetStyle / GetUnlockString / GetColour / sub-category description), CollisionWorld::sphere_cast for the editor camera.
ROUND 2 DONE (same session, later; build-parked Release, nothing committed). All in research/PARK_EDITOR.md (port table + open items)
and research/park_editor/{snapping,validity,remaining,entry_exit}.md; installer_manifest entry added (TOC, missions.big volumes /
viewports, vault classes). Integrated + verified hidden (StartPark Full, scratch profile):
- Models from game data: assets/park_models (ParkModelLibrary), DebugViewerOptions::park_models (park_session::model_library);
  palette "795 read from the game data", 0.6 s; converted .skate only a fallback. The 9 type-1 arenas are the spawner / teleporter markers.
- Picking = 0.35 m / 200 m sphere cast vs each placed item's own mesh (park_session::local_collision). Groups: explicit membership,
  +-70 m, 50 cap, GROUPSELECTFULL popup (GodHand::group_add_hover returns 0..3).
- Snapping (assets/park_snap) as GodHand snap: hidden run snapped set 1 then set 0 and placed (258 pieces). Validity
  (assets/park_validity) in can_place: overlap refused with reason. Feng Shui (assets/park_budget): bars drawn as the
  FungShui / FungShuiDynamic custom controls (apt_renderer + AptHost::feng_shui_bar), warning native, CanPlace replaces within_budget.
- Variants: visual types from the vault, catalogue filter (style 0 / size 1, 478 of 804 shown), X = RefreshSize, quick menu Style
  (verified: held ae_funboxD_university -> ae_funboxD_Industrial).
- Entry: start spot ring (godhand_camera_start), park volumes (park_world_data, StartPark 1), start marker piece at the park start,
  options | 0xC0, skater hidden; exit: marker -> start matrix, removed, 8286E308 view test -> session marker + location teleport
  (verified: respawned under the editor view). Teleporters: block E rebuilt from marker pairs on commit; in game the SignUp HUD
  nearby prompt (mission_host park teleports; NOT exercised: no converted Zen map). Save Park shot from 0x82516598 (picked
  Start viewport 01, thumbnail shows the park corner view); My Parks thumbnails from each .H.
- FIXED my own bug from round 1: AttribDatabase::parse_collection_vault read the base vault's export list, so DLC vaults never
  merged (now 8880 collections with 9 packs).
- Tests (ctest -R park|memcard|jpeg|collision_contracts|asset_loading|career_save): 12 / 12 pass (new: park_snap_tests,
  park_models_tests, park_validity_tests, park_world_data_tests, park_budget_tests). ALL_BUILD: only the four UI test targets fail,
  NOT from this work: viewer/src/startup_fe_sound.hpp + mixmap_*.hpp (another session, 11-05 21:12) use std::min/max under windows.h
  without NOMINMAX in tests/rendering/CMakeLists.txt.
- OPEN: FE state 55 open-world spawner (recovered, not ported), ribbon renderer for item states (outlines instead), TU3's
  post-editor respawn caller (NOT FOUND), branding 2..6 (online). Agents' build dirs: build-parkmodels / -parksnap / -parkvalid /
  -parkworld / -parkbudget (can be deleted).
ROUND 3 (same session; build-parked, nothing committed):
- FE state 55 open-world spawner ported (agent): viewer/examples/world_spawner_host.hpp, pause_submenus.cpp spawner_tu3_input /
  set_spawner_mode 825C7480, flow 122 gate, leash 9 / 7 m, Reset All Objects (ID_DMO_RESET_CONFIRMATION), DynamicObjectsBackEnd v4
  records in SKATER.P; verified hidden in University (place, reload restores, reset clears). Notes: research/park_editor/entry_exit.md 5.10.
- Respawn after the editor RECOVERED (entry_exit.md 3.6): E.OnLeave 825C8278 posts cMsgSpawnPlayerAtPosition 0x04AE9407 at E+624 ->
  AdjustSpawnPosition -> a new skater on board, FootForward 0; ported (main.cpp leave block, through the respawn reply).
- Ribbons: the markers draw their retail ribbon splines (miscload visual_indicators_sk82.rx2, EB0021 flag 2) with
  visual_indicator_blue/green/red; held ghosts tinted selection[0] / [3]; the board is hidden with the skater while editing.
- Size class fixed (third name token); size cycle verified 1 -> 2 -> 3 -> 1 on street items. Teleporters verified end to end
  (`--park-test-piece` test hook, SignUp HUD "Teleport", D-pad Up -> arrives at the end marker). ShowSelection / HideSelection on
  highlight changes; GetCurrentItemSizeInfo formats ID_SKATEPARK_ITEM_SIZE.
- UI test build fixed: tests/rendering/CMakeLists.txt gives the four UI tests NOMINMAX / WIN32_LEAN_AND_MEAN + Xinput winmm (they
  include pause_menu_host.hpp); all four pass. ctest park|memcard|jpeg|collision_contracts|asset_loading|career_save|authored_ui 16 / 16.
- Research flag `skate3_deck_viewer --find-guid <big dir> <GUID>` scans the boot / load / park / missions / DLC archives for a GUID.
- Catalogue preview (825D15C8 / 82888FE8 / 828877A0), L-click reset (82888DA8: rotation to the G.Enter frame) and the locked-item
  popups 0xC0..0xC2 ported for states 53 and 55 (agent; research/park_editor/remaining.md 1.4 Port note). The free-cam legend's '#'
  rows: authored '#' text is now blank like set_text (apt_renderer.cpp, FE literal rule); the legend shows TU3's prompts.
- Park travel (My Parks / ParkSetup) keeps the default mission bundle (main.cpp park arrival) so the park world has its mission host:
  a saved park's teleporters register after the load (verified: 'FinalTest' item 3, prompt at the spawn).
ROUND 4 (same session; build-parked, nothing committed):
- Item-state rendering RECOVERED + ported (agent; remaining.md 6.2.1): techniques are FNV-1 names (default / highlight /
  foreground / ghost + 0x14D5E4F4 / 0x1202B885); held valid / invalid = stencil-128 silhouette + postfx_edgedetectstencilPS edge
  in selection[0] / [3] (verified blue and red on screen); hover / group = `highlight` (+selection[1]); preview = `foreground`
  passes. renderer: park_mask.frag / park_edge.frag, map.frag highlight + foreground; tools/generate_world_shader.py regenerated
  src/generated/world_native.glsl (the 20 old programs byte-identical). Not ported: `ghost` (fade, not an editor state).
- Catalogue filter 82880708 / 8287FEE8 (DLC-owned rows via dlc_mapping, TOC costs, Dr Pepper only for console region 0xFF:
  HOST = the Windows region, `--game-region` overrides), items sorted by model name; newly-unlocked marks = SKATER.P mIsNew
  (GetItemsNewlyUnlocked + the tab icon), cleared by 82511688 when a park world unloads (verified live with the new
  `--grant-unlock 7 NAME` test hook: "1 newly-unlocked marks cleared"; unit test in memcard_save_tests).
- State 55 DMOs: yaw + pitch (options 0x48), committed at the held matrix then a straight fall until their collision touches
  (TU3 lets the DMO body fall: the port has no DMO physics, PROVISIONAL). Controls verified with `--menu-input pad=lt+a/N` in
  both editors (RT rotate, RB stepped move, D-pad elevate / zoom, LT+A place-and-clone (now copies the placed item), LB duplicate).
- Seams: four more layouts (mixed small / large pads with +-2 mm noise, an 82-degree crossing, the Starter Full floor row): constant
  speed and height over every seam (research/PARK_EDITOR.md). ctest: 154 / 157 (anim_graph_parity_replay, anim_motion_host_scaffold
  known; cas_animation_playback flaky under -j 4, passes alone).
- OPEN / HOST: YES on the locked-item popups (TU3's store flow; no store here), the open-world LW ModelMan check, DMO physics.
ROUND 5 (same session; build-parked, nothing committed):
- Locked-item YES (agent; remaining.md 1.6, finished later the same day): TU3 sends flow 95 (CCF0003 ed_prg / od_dlc) -> 82700940 ->
  StateOnlineSignIn: popup 0x26 "Connecting to EA Nation..." (B Cancel -> 0x2A); offline the Blaze connect gives up after 2000 ms ->
  (6, 156) -> popup 0x83 ID_ONLINE_INVALID_GAMERTAG (not 0x55: that is the unreached 30 s timeout's); OK -> no FE pop, so the editor stays
  with E+52 = 1 / E+708 = 0 and no input (825EC0E8), ported as such (no PROVISIONAL resume). Test hook `--park-test-unmounted-dlc-rows`.
- DMO rigid bodies (agent; entry_exit.md 5.12): viewer/examples/dmo_physics.hpp (RX2 0x80001 hull boxes, mass / material from the
  characteristics, gravity -9.8, 25 iterations, MinEnergy 1e-5 freeze, reset below y -50, DeckLab kernels); placed props fall,
  topple and freeze; the frozen transform is what SKATER.P / the park block keep. Open-world LW ModelMan filter (world D076621A896E5BFA
  -> dmo_banks -> Instance_DMO ids): University lists 86 DMOs. PROVISIONAL: rest guard, hull-box contacts only, no skater coupling.
- Seam audit `skate3_deck_viewer --seam-audit <big dir> [unfused]` over all 18 templates: steep coplanar seams (the 0x62 bug)
  3242 -> 0 in Starter Full (34128 -> residual ramp-lip / rail-post / T-junction cases in the big templates); see PARK_EDITOR.md.
- ctest 155 / 157: anim_graph_parity_replay, anim_motion_host_scaffold (`AngleAdjustByAnimationEndLessThan` factory table, animation
  code from 2026-11-05, not this work; both fixed later on 2026-11-06, see the latest checkpoint). 5-pad seam ride identical after every round. Agents' build dirs
  build-parkmodels / -parksnap / -parkvalid / -parkworld / -parkbudget can be deleted.
ROUND 6 (same session; build-parked, nothing committed):
- Props and the skater in ONE simulation (agent; entry_exit.md 5.13, RECOVERED: Island::InitWorld 82764FE8 SkaterPool + DMOPool,
  21x21 group table, prop hull boxes vs world / props, skater + board volumes vs the prop's mesh triangles, wake on any contact row
  via mThawList -> Part::Activate, FreezeIfNecessary keeps frozen props in the pool). deck_lab gained a BodyPool hook (no effect
  without props). PROVISIONAL: contact order in the shared solve, its 50 iterations (TU3 25), the 1 s rest guard
  (SKATE3_DMO_REST_GUARD=0 turns it off). Hidden runs: the skater bounces off and pushes a barrier; a kicker DMO launches the board.
- Locked-item YES offline (agent; remaining.md 1.6): popup 0x26 "Connecting to EA Nation" (B -> 0x2A), the Blaze connect fails after
  2000 ms -> 0x83 "You need to be signed into Xbox LIVE...", and then the editor keeps NO input (E+52 stays 1: R, a retail soft lock;
  ported as is). NO keeps input.
- Seam audit classification: 288 of the 314 steep residual seams are T-junctions / gaps (TU3's id matcher cannot pair them, R); 26
  four-triangle edges depend on the matcher's scan order (piece load order vs TU3's terrain-manager hash order, I).
- The animation tests were fixed by the side session "Fix the two failing animation parity tests" (its own HANDOFF entry).
  ctest 157 / 157; 5-pad and Starter Full rides identical to the verified fix after every round.
ROUND 7 (same session): the terrain manager's piece order RECOVERED (collision_bake.md 2.4: EASTL fixed_hash_map keyed by serial,
  709 buckets, head insertion, walk bucket 0..708) and ported (ParkState::view_order / to_saved / the bake / --seam-audit; unit test
  park_terrain_order). Every shipped template has <= 708 pieces, so its order is the file order: the 26 four-triangle seam edges are
  TU3's own pairing (audit byte-identical). Prop solve per island with 50 iterations offline (82763E00) and the TerrainPool ground
  pipeline ported; the rest guard is gone (see the top checkpoint). Final: ALL_BUILD clean, ctest 158 / 158, both rides identical.

Replay Editor checkpoint (2026-11-06, Claude side session, branch `replay-editor` off main 44d7a60, worktree `..\skate3-replay`,
build `skate3-replay\build-replay`, launcher `build-replay\run.bat`): Create > Replay Editor ported from TU3 (ICELITE take
editor, FE state 12 `replay2/replay_editor2`, the 35 FEReplayMenu natives, help `replay_help`, popups). Evidence, addresses
and R / I / H / M labels: `research/REPLAY_EDITOR.md`. Code: `assets/{include/skate3/assets,src}/replay_editor.*` (take
model with Hermite / Catmull-Rom keys, hard cuts, Setup / EndSetup, follow / tripod / free / game + advanced cameras, lens,
shake, speed, timeline overlay with the retail marker icons), `viewer/examples/replay_host.hpp` (5400-sample recorder stamped
with presentation time, TU3 nlerp / slerp blend, ICE camera -> FreeFlyCamera), wiring in `viewer/examples/pause_menu_host.hpp`
and `tools/deck_viewer/main.cpp` (`--replay-trace`, menu-input `replay` and `rpad=` test hooks). The old placeholder in
pause_submenus.* is gone. Verified by hidden runs (University, Easy, scripted ride via `--f8-replay`): play at a constant
parameter rate with the frame time, no frame over 50 ms, every timeline control, effects menu, Speed 50 % on one clip,
tripod orbit and free move, help, quit popup back to the game; screens from the retail movies (REPLAY_EDITOR.md section 6).
Follow-up the same day (user: "Yes, kill it"): the orphaned CL.exe from this session's first build (PID 29068) that held
main.cpp and pause_menu_host.hpp was stopped. Then: the camera collision is TU3's HandleCollision (two fat-line tests through
`research::fat_line_query`: move test + first-frame line of sight, hold / slide; free camera held 0.13 m above the ground);
shake takes are read from the game's `big/scene.big` (`replay::load_shake_takes`, 13 takes / 1634 frames, equal to the Python
cross-check), so `private/replay/shake.txt` is no longer needed (manifest: scene.big retail-direct); the trace prints the
camera it sets (plus mode, clip camera, speed, shake, heads, popup / help, hips, shake angle) and `SKATE3_REPLAY_SHOTS=DIR|N,..`
saves screenshots at editor frames; `--replay-test "N,F:action,..."` runs menu inputs timed from the end of the F8 ride
(+ `quit`). Second follow-up (user: "Yes, fix it"): TU3's FE text builder 0x82CA14D0 breaks lines at `^` in multiline fields
(bMultiline, traced through AptCIH::EnsureStringAllocated 0x82E59760); `AptInstance::text_lines` does the same now. The help
screen also loads its movie per open (its constructor reads GetHelpMode once) and A sends SetState(0) -> NextHelpPage, so
the title follows the mode and the pages turn (hidden run verified). Open: advanced (keyed) cameras, key re-edit and frame
step not run; living world, particles and audio are not recorded; TU3 wraps on width only in multiline fields while the port
wraps on wordWrap. Committed on `replay-editor` only; not pushed or merged.
Playtest (2026-11-07, user: "Replay Editor only"): main was NOT merged (the main checkout holds 124 uncommitted files of
other sessions, 9 overlapping this branch). `build-replay\Skate3Native-playtest` = the 05-11 playtest's _internal + this
branch's exe (main 44d7a60 + Replay Editor) + `scene.big` in `_internal\private\game-data\big` + the full recomp
installation in game_data (all 30 map files, maps.json, settings, assets) + the DLC maps' .irradiance / .triggers / .json;
README / HOW_TO say the data is included. Zip `build-replay\07-11-2026--13-01.zip` (6.6 GB, 22784 files) by
`tools/make_playtest_zip.py PLAYTEST_DIR ZIP_PATH`, which now bundles game_data\installations (not game_data\profile).
Verified unzipped at C:\S3PT, hidden, launch.bat's arguments: shake takes from the bundled scene.big, help pages, Shake
Medium (max 3.6 deg), quit popup -> FE pop all, SHUTDOWN clean, 0 validation messages.
Heads fix (2026-11-08, user: clip heads "always together instead of each end of the bar"): the port sent kMoveStartMarker /
kMoveEndMarker on open, and the movie places both at the playhead; now only while a head moves (as TU3 OnUpdate 0x82610F18),
and the editor movie is loaded per open. Verified by hidden runs (research/REPLAY_EDITOR.md). The 07-11 zip predates it.

Previous checkpoint (2026-11-05, Claude, user: "pack it all put in the playtest merge and push everything to main ... including
the trick shi"): main = c7cec44 (all worlds + DLC, marker / respawn, back-face culling) + origin/main 29d6cc5 (driifty: retail
scoring base, mission telemetry, audio, HUD, tooling) + `skate3-phys` (Skate 2 port physics: grinds, slides, manuals,
off-board, run mounts; research/SKATE3_PHYS_REPORT.md) + `skate3-scoring` (TU3 ScoreModule 1:1; research/SCORING_1TO1.md),
merged in worktree `..\skate3-integrate` (branch integrate-comp) and fast-forwarded into main, pushed. The shared checkout had
an unfinished merge of 29d6cc5 since 2026-11-04 21:44 (two files resolved, seven not); it was redone in the worktree with
those two resolutions and the stale one aborted. Merge notes: every conflict was a both-sides addition (merge commit
f8e5001 lists them); make_pipeline has dynamic_cull AND additive (the additive ribbon passes dynamic_cull=false); mission
bundles are S3MIS017 (main's teleport block moved from v9 to v17 behind driifty's v9..v16), so
`private/missions/University.s3mission` was regenerated with the merged `prepare_district.py --all-worlds` (535 missions as
before; 270 informational warnings = v16 spline indicators missing outside University; the S3MIS009 originals are in the
session scratchpad missions-before-merge). Build `skate 3 cpp\build-integrate` (Release, all targets, clean after
791c956: windows.h max in MissionHost, the skid probe's filter11 / filter12). CTest 134 / 137: anim_graph_parity_replay (old),
anim_motion_host_scaffold (fails on skate3-scoring's build too: comes with 29d6cc5 / scoring), animation_pose_stock (flaky
under -j 4, passes alone). Checks on the merged exe: the scripted handrail lines and the user's slide recording equal
skate3-phys tick for tick; missions load (CAREER_DLC_START re-applied); scoring banks combos with multipliers. PLAYTEST:
build-dist `_internal\skate3_deck_viewer.exe` = this build (md5 55ef66b4..., was 5789efe0 = the 2026-11-04 build, kept in
the session scratchpad playtest-before-merge with the old missions), `_internal\private\missions` = the S3MIS017 bundle;
zip rebuilt with tools/make_playtest_zip.py; hidden smoke test from build-dist with its own data: exit 0, scoring, missions,
SHUTDOWN clean. NOT PACKED: driifty's audio (FE / board / AEMS / collision / ambience) needs the game's audiofiles.big
(absent from this machine's raw data) and prepared private/game-audio banks (tools/prepare_*audio*.py); the object dropper
needs content/parkassets.big. Both report "unavailable" and the game runs without them.

Previous checkpoint (2026-11-05, branch `skate3-scoring`, worktree `..\skate3-scoring`, Claude side session): trick scoring is
now a port of TU3's ScoreModule (0x82DA14A0..0x82DB0E00), replacing the Score2 engine of 29d6cc5 (driifty's HUD feed,
telemetry, popups and trick groups kept). Every rule, its TU3 address, RECOVERED / INFERRED / HOST label and what changed:
`research/SCORING_1TO1.md`. Tuning is read at TU3's vault layout offsets, base scores per scoring_trick collection name,
the scorable table from `private/menu/tu3-mapped.bin`. Tests: CTest `scoring_rules`, `scoring_retail_vault` (hand-derived
TU3 values) pass in `build-skate3-scoring` (Release). Hidden scripted viewer runs score real lines (University, Easy).
Also fixed in main.cpp: the exit-time null dereference of the wheel-skid audio summary (29d6cc5 merge slip). Known: the shared
`private/missions/University.s3mission` is S3MIS009 in the old layout, which 29d6cc5's mission reader misreads ("Mission count
limit exceeded"); `build-skate3-scoring\run.bat` passes `--mission-bundle private\none.s3mission`. Open inputs (physics-owned):
see SCORING_1TO1.md "Inputs". Committed on `skate3-scoring` only; not pushed or merged.
Follow-up the same day (user playtest: "no cleans, scoring drops when manualing"): manuals-as-connectors now defaults to TRUE
(Skate 2 port's PlayersData.Reset; false ended the combo 8 frames after landing into a manual), and the HUD keeps CLEAN /
SKETCHY until the next trick begins (TU3 TricksBackEnd 82773C00 / 82775328) instead of clearing it when the combo banks.
Most of the user's landings came out SPIN (still rotating at touchdown) in CalcLandingQuality, which earns no x1.1; that
depends on the physics port's air spin, not on scoring. SCORING_1TO1.md has the TU3 addresses and the Skate 2 comparison.

Latest checkpoint (2026-11-04, mission DMO instance extraction): paired each of the 401 mission `*_Sim.xst` indexes with its own sibling `cSim_*.xsf` stream; the initial district-style single-index attempt was invalid for `missions.big`, so it was replaced with group-local ATOC/SFIL pairing. Read-only extraction from the user's `data/content/missions.big` (SHA-256 `b1354c3cfd5c653b338ae6016a91f136913d38456f0387cf68bff9f935c828cd`) decoded 395 Sim assets, 85 `tDMOData` records, 980 placed instances and 88 model IDs with zero parser warnings/errors. 85 model IDs match retail `parkassets.big` RX2 filenames, covering 966 instances; unresolved IDs are `PicnicTable_Wood` (`0x00018C9203E38707`, 8), `woodenPalette` (`0x2C70170700110589`, 4) and `DMO_UN_HurdleTall` (`0x2C701707002201D7`, 2). A filename scan of all 20 `data/content/*.big` archives found no same-ID `*.rx2` for those three. Three `hom_univ_02` dumpster positions sit ~0.042 m below authored min-Y bounds. Race placements: `race_dwtn_02` 5, `race_indu_03` 20, `race_univ_04` 7. Added the complete per-group count/model-ID table and evidence caveats to `research/MISSION_SYSTEM_AUDIT.md`. No code/build/test/commit/push. Attempted Git status/rev-parse but the shell denied access to the G: worktree despite read grant; no index or worktree cleanup attempted. Next: locate the three model assets by alternate registration/ID mapping, trace mission DMO runtime activation/collision/spline behavior and native race gate semantics, then continue family-by-family HUD/results auditing.

Latest checkpoint (2026-11-04, full mission audit continued): resolved Death Race authored gate arrays through `RaceHeats -> Legs -> Gates`; 150 ordered authored entries resolve to 129 distinct trigger-volume IDs across 13 `category=races` records. Corrected the audit table so raw reference-row counts cannot be mistaken for actual effective array entries. `simulation-arenas.json` also shows 556 `tDMOData` records overall and 85 in mission archive arena assets; one each occurs in `race_dwtn_02`, `race_indu_03`, `race_univ_04`. This histogram is record-level only: entry-level model IDs, GUIDs, transforms and runtime ownership remain unparsed. Added the original APT mission HUD inventory (signup, objective/central, distance/timer, end/loss and family-specific result movies) to `research/MISSION_SYSTEM_AUDIT.md`; it records movie presence and partial shared host bindings, not full per-family parity. Still open: native gate traversal/branch behavior, mission DMO joins, exact family HUD state sequences/results and their retail comparisons. No runtime code, builds, tests, commits or pushes in this pass; retained the existing large mixed index/worktree untouched.

Audit-start checkpoint (2026-11-04, full mission-system audit started): read CLAUDE.md, AGENTS.md, PROJECT_MEMORY.md and this handoff before work. Added `research/MISSION_SYSTEM_AUDIT.md` as the scope/provenance ledger covering all mission families, career/signup, starts, objectives/HUD/results, FTL, Death Race gates, glow splines, mission DMOs, and ISO/TU3 build inputs. Initial read-only SQLite query confirmed 198 `challenge_race_gates` records / 150 raw `Gates` refs, 285 `dmo_models` catalog records, and direct Gate/Leg ref counts for all 13 `category=races` entries. The raw reference counts were later resolved into effective arrays in the latest checkpoint above. Native mission execution remains partial; PCU Tour is a partial FTL implementation. Mission-to-DMO placed-instance associations remain unaudited. Audit phase added no runtime code and ran no builds/tests. Git porcelain v2 confirms the large mixed worktree had 166 files staged for the user's requested all-changes commit; private/ignored game data is excluded. Branch `main`, HEAD `16ae49547a267a032f98d7d98e2b09f30f57d67b`, upstream `origin/main` equal. Plain `git status` has an anomalous worktree error; porcelain output works. Stage diff check passed.

Consolidated recent mission + DMO work (2026-11-04; details below and in `research/FTL_LEADER.md`, `research/FTL_MISSIONS_GUIDE.md`, `research/MISSIONS_ISSUES.md`, `research/OBJECT_DROPPER.md`):
- Mission data/export now retains mission-local player/leader spawn slots, FTL endpoint indicators, objective spline indicators (including kind-1 arena grind splines), follow distance/timer fields, signup cameras and auto-signup actions. PCU Tour's authored two spawn slots and leader AI path are wired to the viewer; several PCU Tour HUD/end-screen/continue/retry/auto-signup paths have scratch-run or screenshot evidence. The guide describes PCU Tour as partial, not full campaign or native mission-scheduler parity. Branching FTL routes, other leader mappings/animations, full failure/results behavior, and per-family HUD/stategraph execution remain open.
- The object dropper progressed from retail asset/catalog loading to live world placement, dynamic render+collision, saved/restored private park layouts, DMO rail spline registration, and an off-board push prototype using TU3 MoveObject and retail db.big tuning. Current push proof is a muted/hidden 1.95 m movement log; body mass, input mapping, collision with the world, hand IK and some motion-graph behavior are still PROVISIONAL/unverified visually. Do not confuse freeplay dropper placement with authored mission DMO loading.
- Evidence remains local and retail assets stay private. No commit/push. The full audit must explicitly map these implemented paths and limits against every mission family and the mission DMO/gate data before calling mission support complete.

# >>> MUST READ BEFORE ANY WORK <<<

**Everything must be buildable from the user's own Skate 3 ISO or `default.xex` (+ the TU3 update package).**
This is a hard user requirement (2026-11-03) and applies to every task: physics, audio, rendering, UI, tools.

Before you add or change anything, ask: *can this be produced from the user's ISO/XEX alone?*
- Get data from retail files: read at runtime, or produced by an installer step run from `tools/prepare_game.py`.
- No hand-made, copied, or Rust-pipeline-converted files without a retail-based generator.
- Prefer values from retail data (`db.big`, archives, the TU3 image) over constants typed into code.
- Every new runtime input goes into `tools/installer_manifest.json` with its producer and status;
  anything not yet retail-based is labelled PROVISIONAL there.
- IDA, Rust references and captures are research aids only. The build must never need them.
- Never ship or commit retail assets.

Full rule: `AGENTS.md` "BUILD FROM THE USER'S OWN GAME". Status: `research/RETAIL_BUILD_PIPELINE_AUDIT.md`.

# <<< END MUST READ >>>

Latest checkpoint (2026-11-04, retail object moving, stages 3-6, Claude side session): you can now walk up to a live prop,
hold RB and push it. RB raises GrabWorld, the Ground grab qualifies, OffBoardPushing 502 runs MoveObject with the db.big
tuning, a provisional DMO body moves the prop, and the skater follows; releasing RB freezes the prop and saves it. New
tools/deck_viewer/offboard_pushing.hpp plus the pushing_tick hook in main.cpp.
Blockers fixed:
- Grab registration used descriptor kind 1 with no assembly; it is now kind 2 with an assembly.
- offboard_owner.hpp double-transformed the hips bone, so nothing ever qualified.
- The motion graph stopped on the unported AngleAdjustByAnimationEndLessThan (now in animation/host, coefficients
  PROVISIONAL).
- GraphSkater::checkpoint_stance crashed on a stopped graph.
Verified muted and hidden: the rail was pushed 1.95 m with graph diagnostics 0 and a clean exit; log
work/push-verify/push-final.log. PROVISIONAL: the body mass (RX2 0x80001/0x80002 are collision volumes only), the stick ->
MoveObjectZ/Rot mapping, the Skate 2 cvar defaults, the reduced skeleton follow, no hand IK, and no prop-vs-world collision.
Not checked by eye. Next: port the MovingObject motion behaviour and hand IK. Details: research/OBJECT_DROPPER.md "seventh
pass". Nothing committed.

Latest checkpoint (2026-11-04, retail object moving port, stages 1-2 of 6): the user rejected the HOST RB carry (now off,
`--host-prop-drag`). Retail moves DMOs off-board: grab splines (pegasus tGrab) plus PhysState_OffBoard_Pushing::MoveObject 82D45318
applying PID force/torque to the object's physics body. tGrab is now located (RX2 0x00EB001F, layout RECOVERED, decoded into
DropperObject::grabs) and live props are registered in the off-board grab registry (was always empty). Next: transcribe TU3
OffBoard_Pushing / MoveObject, the anim MoveObject outputs, and a DMO physics body. research/OBJECT_DROPPER.md "port progress".
Nothing committed.

Latest checkpoint (2026-11-04, object dropper gaps): Reset All Props (Back + LB / in the dropper, Delete key), live props
saved to private/parks/<map>.layout dmo: lines and restored live, off-board/respawn BoardWorld rebuilt on change (~440 ms),
props cast shadows, DMO tSplineData rails decoded and added to the grind provider live (+2 primitives for RailLongFlatLow).
NOT verified: an actual grind on a dropped rail. The reference grind_ledge.txt planter grind also fails in this build (its ollie
no longer fires), so investigate grinding separately. research/OBJECT_DROPPER.md "fourth pass". Nothing committed.

Latest checkpoint (2026-11-04, open-world object dropper, live props): LB + B outside parks now runs objectdropper.apt in its
world-spawner mode (IsWorldSpawner true). Placing is live, with no reload: the retail mesh goes through the new
VulkanRenderer::upload_dynamic_props buffer and the retail ClusteredMesh through the new CollisionWorld::set_dynamic triangles.
The held object is previewed at the cursor, and props are lit by the sun/ambient path (they were overbright). Root cause of the
missing collision after the reload: the cached district CollisionWorld dropped merged triangles; all dropper collision is now
dynamic. Verified muted/hidden: menu placement probe 15/25 rays on the prop, and --dropper-live-test KickerRampMedium is
ridden and launched (air, landed). Changed core files: include/skate3/collision.hpp, src/collision_world.cpp, renderer
(vk_renderer, visual_map), skate_map.hpp (host_dynamic_lit), pause_submenus, pause_menu_host, debug_viewer, deck_viewer main.
Details: research/OBJECT_DROPPER.md "third pass". Nothing committed.

Latest checkpoint (2026-11-04, object dropper LB + B menu + brightness fix): LB + B opens the retail objectdropper.apt editor
in the open world, catalogue built at runtime from db.big fe_park_categories + the parkassets.big dynamic recipe (117 items);
placing writes dmo: lines to private/parks/<map>.layout and closing reloads the district with the retail object (render +
retail collision). Fixed the washed-out lighting: object merges ran before the native world frames sidecar check and disabled
native world shading + retail sky; they now run after it. Experimental `--auto-exposure` (retail tuning, off by default).
Details: research/OBJECT_DROPPER.md "Update". Fresh Release build; muted hidden runs clean. Nothing committed.

Latest checkpoint (2026-11-04, object dropper first slice, Claude side session): retail recovery plus a playable load-time
drop. Catalog = `parkassets.big` dynamic recipe XML (119 DMO objects in 7 categories, model/material/diffuse/unlock/FPSCost);
each DMO model carries its own RenderWare ClusteredMesh (`RX2 0x00080006`) that our RWCM reader decodes; UI is
`fedata.big` `objectdropper.apt`; GodHand controls are in `miscboot.big` `input.cfg`. New `assets/src/object_dropper.cpp`
(+ header), `DebugViewerOptions::MapObject::retail`, merge + retail collision in `viewer/src/debug_viewer.cpp`, and
`skate3_deck_viewer --drop-object NAME[,FORWARD[,RIGHT[,YAW]]]` / `--dropper-list` in `tools/deck_viewer/main.cpp`.
Fresh Release build of `work/audio-focus-build` target `skate3_deck_viewer`; muted hidden University runs: kicker drawn
(textured DXT1), ridden up and off at yaw 0, a solid wall at yaw 180, control run flat; validation 0. PROVISIONAL: spawn-frame
placement, footprint centring, ray ground snap, flat normals, no grind splines, no live cursor/UI/save. Manifest entry added
(`retail-direct`). Evidence, labels and next steps: `research/OBJECT_DROPPER.md`; logs/PNGs in ignored `work/dropper-verify/`.
Nothing committed.

Latest checkpoint (2026-11-04, retail name search): exact/variant scan found one unique `Jay Balmer` occurrence in the user's
`data/big/miscload.big`, `data/credits/credits.txt`, at decompressed entry offset `0x3874` under `ID_CREDITS_SPECIAL_THANKS`.
There are no other hits in the searched executable/mapped images, 50 parseable BIG entry paths or 5,994 selected text,
database, UI, script and animation payloads. `audio/music/overlays.big` is a different format and opaque media was not searched.
Evidence/scope: `research/RETAIL_NAME_SEARCH.md`; raw hit: ignored `private/dev-message-scan/jay-balmer-search.json`.

Latest checkpoint (2026-11-03, retail developer-message search): read-only scan of the local `default.xex`, base/TU3 mapped images,
and 4,329 text/script/database payloads from `data/**/*.big` found confirmed authored comments in `data/big/db.big`:
Devan's Film challenge note about changing a requirement from ManualDistance to manual detection (near 0x968AA), an OTL Downtown
comment uncertain whether volume 5 or 6 contains the grind (0x102278), three OTL objectives marked for Maya area-volume fixes,
and a Hall of Meat script reverting to a simpler test because sharedvars could not yet be tested (0x7D8ED). Six online Free
Skate stategraphs retain `#TODO: online results`; HUD tutorial APT carries a literal instruction TODO. Noise from localization,
Scaleform/XDK/EA middleware was excluded. Details/provenance/offsets: `research/RETAIL_DEV_MESSAGES.md`; raw candidate strings
remain private in ignored `private/dev-message-scan/`. Read-only research only; no code changes or commit.

Latest checkpoint (2026-11-03, retail DMO Blender exports): generated and verified 20 private `.blend` files from the user's
`data/content/worlddmo.big`: four Downtown/Industrial/University/Global collection scenes plus 16 individual RX2 model assets.
Blender 5.2.3 reopened all 20 and matched stored mesh/vertex/polygon counts (139 meshes, 40,504 vertices, 30,478 triangles).
Geometry is RECOVERED; Y-up to Blender Z-up conversion is INFERRED. Scene placement from custom Sim `0x00EB001A` records and
material/texture binding remain unresolved/PROVISIONAL, so collection files show separate local-space meshes, not assembled maps.
Outputs: ignored `private/retail-dmo-blends/`; evidence and exact reproduction commands: `research/DMO_BLENDER_EXPORT.md`.

Latest checkpoint (2026-11-03, retail code curiosities first pass): read-only string and archive-index sweep found retail demo/test leads (`freeskate_testdmo`, `testing_dmo_reset`, DMO world/park assets, fonttest/calibration screens, retained physics diagnostics). No reliable prerelease date/build marker or visual prerelease image has been confirmed; decoded debug previews show a controller B glyph and calibration color bars. Evidence and follow-up leads: research/RETAIL_CODE_CURIOSITIES.md.

Latest checkpoint (2026-11-03, Claude re-verify, no code changes): on the current Release exe, muted and headless, with
scratch saves in `work/ftl-claude-verify-20261103/`:
- `fresh/`: the first challenge waited for accept at frame 40, and Continue at frame 3300 opened the photo_univ_08 poster
  without accepting it. The accept at frame 3350 was a separate scripted A press.
- `replay/` (copy with PCU Tour completed, `fired=1`): Continue opens no poster, because the one-shot career action has
  already fired. Whether retail behaves the same on a replay is INFERRED.
- `spawn/` (no diagnostics): `spawn-60.png` shows Reda 9.7 ft ahead of the player, at slots 0 and 1 as recorded below.
- Reda's animations: added `--mission-leader-cam` (HOST close-up of the leader) and a `MISSION_LEADER pop` log.
  Fixed a fold where Reda bent face-down mid-kickflip: airborne line samples now root the body in the skater quaternion,
  not the spinning board one (INFERRED, `living_world_system.hpp`). Pushing and the idle face look correct. Grabs,
  grinds, landing clips and face streams are not reviewed. Details are in `research/FTL_LEADER.md`. The full route still
  completes (`leadercam/face/run.log`).
- User playtest fixes: (1) removed the PROVISIONAL instant loss beyond FTLMaxFollowDistance from `mission_host.hpp`.
  Bails were failing the challenge, and the recovered objectives_shared scripts have no distance fail. Verified: an idle
  player with Reda 274 m away gets no failure (`fix2/run.log`). (2) The distance meter text now refreshes at most every
  0.5 s (PROVISIONAL, `hud_central.cpp`); the retail StartDistanceUpdates interval is not recovered.
  (1b) Later the user said retail does fail out of range, so the loss is back, still PROVISIONAL: the player must be
  beyond FTLMaxFollowDistance for 1 s continuously, and the check pauses during a wipeout. Verified: an idle player
  fails (`range/run.log`).
  (3) The end arrow now shows for the whole challenge (user correction: retail keeps it up; `mission_host.follow_active()`).
  (4) Reda's kickflip "dark catch": the pop clip's board bone leaves the board upside down at touchdown, and the ride
  blend then snapped it over. Now (INFERRED) the leader's board follows the line's recorded board quaternion while
  airborne, using its riding offset to the body, and the air clip is time-fitted to the line's air
  (`living_world_system.hpp` `leader_board`, `living_world.hpp` `Pedestrian::rate`). Evidence: `fix3/sheet.png` (before)
  vs `fix4/sheet.png` (after). `SKATE3_LIST_FLIP_CLIPS=1` lists the bank's flip clips.
  (5) Reda's pushes, grinds, grabs and slides: the leader is now always rooted in the recorded skater quaternion. Its
  board always follows the recorded board quaternion, with a rest offset captured once while riding regular (INFERRED).
  Before this, slides and grinds stood the board on edge or sideways (`anim2/sheet-440.png` vs `anim4/sheet-*.png`).
  Known gap: on banks the body stays upright while the board tilts. Grind and slide leaf clips are still approximations.
  A `MISSION_LEADER trick class ...` log now names each non-pop trick.
  (6) Spawns and the map (user playtest): auto sign-up PCU Tour -> Get Your Trick On is confirmed working on an empty
  profile (`usertest5/run.log`). Missions without a mission-local start slot (photo_univ_08, film_univ_05; checked in
  mission-locators.json) fall back to the sign-up `start` locator, whose +Z faced away from the challenge. That start is
  now turned 180 degrees (INFERRED from the user's retail playtest; `mission_host.hpp` `active_spawn_transform`).
  SUPERSEDED: the 180-degree guess was removed. Root cause: `export.py` only exported EB0009 locators from `ftl_*`
  arenas. Now every missions.big challenge arena is exported (3051 locators, 335 groups); the bundle is regenerated with
  49 mission-local starts, and the player uses StartLocation slot 0 (RECOVERED: objectives_shared
  `AI.RepositionAI(LocalPlayerID, StartLocation)`). Get Your Trick On spawns at (171.39, 64.94, -164.80), heading -75,
  facing the banked ledge (`chain3/g-3650.png`).
  FTL slots are unchanged: PCU -75 deg matches Reda's route. The challenge map now puts completed challenges in the
  Completed listing instead of leaving them in Active. The mission spawn also requests the natural stance
  (`request_checkpoint_stance(1)`; not confirmed to take effect outside the respawn). PCU Tour -> Shingo's Turn needs
  the user's playtest.
  Note: the user's "no auto sign-up" retest ran on a scratch profile whose SKATER.P already had PCU Tour completed (my
  copy), and the one-shot career action does not fire on a replay. Retest on an empty profile; with one, the first
  scripted D-pad Up must come after about 120 frames.

Previous checkpoint (2026-11-03): PCU Tour now consumes the Continue input edge while it opens the auto-sign-up poster.
Verified on the rebuilt Release viewer with a fresh scratch profile/career and muted headless run, scripted inputs
`20:up,40:accept,3400:accept`, 3500 frames: `MISSION_COMPLETE ftl_univ_02`, `MISSION_END_SCREEN choice
ID_COMMON_CONTINUE`, then `MISSION_ENTRY map confirmation photo_univ_08` and `MISSION_ENTRY auto sign-up photo_univ_08`,
with no `MISSION_ENTRY accept photo_univ_08`. Screenshot `work/ftl-parity-followup-continue-20261103/shot-3460.png`
shows the poster waiting for A. `mission_host.hpp` synchronizes held-button state and suppresses actions on the Continue
transition tick.

Retail mission slot matrices now survive export and bundle generation as S3MIS015. PCU Tour player slot 0 is
`(312.697113,74.117058,-441.032776)` and Reda slot 1 is `(310.058167,74.117058,-439.290405)`, 9.487 ft apart;
the viewer uses slot 0 for the player and slot 1 for Reda. The muted 3700-frame scratch run reached completion with
clean Vulkan shutdown; `work/ftl-parity-followup-20261103/run.log`. The spawn matrices come from the owned retail
`content/missions.big` EB0009 locator record. Updated bundle producer notes are in `missions/README.md` and
`tools/installer_manifest.json`.

Reda animation audit: TU3 event 1 starts recorded tricks and event 2 clears active intent. The host plays retail
OnBoard leaf clips for the four named grind trick IDs, timed grab INTO/CYC/OUT clips, FS powerslide, and FS revert;
switch bit 0 flips the effective basis and off-board bit 3 selects the recorded skater quaternion. These remain
INFERRED kinematic bridges: dynamic phase-blend evaluation, intent magnitudes/posture, physical grind state, full
off-board timing and face streams remain unfinished. The living-world actor now also runs the same recovered
`presentation_helpers.hpp` twist/shoulder/upper-leg pass (TU3 `0x82474A80`) on Reda's 20 mapped helper joints. The
Reda-only face binding copies the animated Head skin palette to unanimated facial roots, matching the player's
rigid-ancestor rule; FACE expression streams still are not evaluated. The capture at
`work/ftl-reda-face-early-20261103/shot-70.png` shows Reda near spawn but does not establish full animation parity.
The full route run completed cleanly in `work/ftl-final-route-verify-20261103/`: `MISSION_COMPLETE ftl_univ_02`, Continue,
auto sign-up to `photo_univ_08`, poster waiting for A, then clean 3,500-frame shutdown. Important buildability gap:
`giovanni_reda.s3skater` still has a sibling-recomp dependency in `convert_fingers.py`; its manifest status is now
PROVISIONAL, not installer-ready. Preserve all dirty work. Keep muted scratch saves only; do not touch the user's career
save, commit, push, or RPCS3. Remaining: fix Reda push/finger/face-expression and other animation mismatches, make the
Reda runtime model retail-only reproducible, and finish arrow/result parity. Detailed evidence: `research/FTL_LEADER.md`.
No commit/push.

Distance-loss follow-up (2026-11-03): Release viewer rebuilt successfully after correcting a brace error in the host
failure branch. PCU Tour now enters the existing loss/result path when measured player-to-Reda distance is strictly
greater than retail `FTLMaxFollowDistance` (100.0 m from db.big). This host distance-only loss is PROVISIONAL: the
recovered objectives_shared scripts do not show a distance failure callback. Muted hidden 1,200-frame scratch run
`work/ftl-distance-loss-muted-20261103/run.log` reached `MISSION_FAILED ... PROVISIONAL leader distance exceeded
FTLMaxFollowDistance`, opened `challengefailed_small`, and shut down cleanly with zero nonzero audio blocks. Muted
follow-diagnostic run reached MISSION_COMPLETE without the new guard. Its copied save already had PCU Tour complete, so
that run does not re-prove first-time auto sign-up; the fresh-progression proof immediately above remains the latest
successful one. Spawn starts at authored slot 0 player / slot 1 Reda and uses an INFERRED 0.5 s route join blend. Crash
root cause is still unresolved; the muted 1,200-frame run and the 5,200-frame headless run exited cleanly, which is not a crash fix.
An extra probe with an empty scratch profile directory terminated before gameplay at `Vulkan: vkCreateInstance failed
(VkResult -9)`; this is recorded as a startup failure, not as the user's repeated gameplay crash reproduction.

FTL / sign-up / auto sign-up manifesto (2026-11-03, Claude): research/FTL_SIGNUP_MANIFESTO.md is the full Codex brief (all 7 FTL records, the whole objectives_shared flow, cChallengeSignUpManager incl. RECOVERED SetAutoSignUp 827C4C80 -> 82D52E58 state 13 -> start sign-up 82D52D68, the leader spawn via AI.SpawnAIAtLocation / RepositionAI position index, leader animation parity plan, bugs and parity list). New research tools: tools/mission_data/ftl_dump.py, stategraph_flow.py, autosignup_chain.py; parsed outputs in research/private/ftl/. No commit/push.

User playtest 2026-11-03 (Claude): on a save where PCU Tour was NOT completed, Get Your Trick On did NOT auto sign-up after Continue; Reda must start AHEAD of the player (port starts him beside the player at the chain head); the end arrow is rotated 90 degrees about the vertical axis. Full Codex hand-off prompt with everything known and all open work: research/FTL_CODEX_PROMPT.md. No commit/push.

Auto sign-up chain + sign-up camera (2026-11-03, Claude, IN PROGRESS): RECOVERED that completion scripts call SignUp.SetAutoSignUp(next) (user Xenia captures: PCU Tour -> Get Your Trick On -> This Is How We Do It -> Shingo's Turn). Full chain table from every SetAutoSignUp in the Lua: research/FTL_MISSIONS_GUIDE.md section 7 (Skate School tut chain 01->02->06->03->04 on hudcomplete; University chain ftl_univ_02->photo_univ_08->film_univ_05->ftl_univ_03->film_univ_09->film_skpk_univ_01; conditional resolvers ea49d844 / 032f8d8b not ported). Exporter (prepare_district.py) now keeps SetAutoSignUp and accepts any single terminal ChangeState; CareerProgression records it; viewer teleports to that sign-up and opens the poster after Continue. Sign-up camera RECOVERED by attrib hash (SignupCameraEnabled/Location/Direction/FOV) -> bundle S3MIS013 (56 University cameras) -> viewer holds that camera while the poster is open (screenshot verified for PCU Tour). Endpoint arrow now shown for the whole challenge (user: it is there from the start). Test bundle private/missions/University-auto.s3mission (S3MIS013, from private/mission-data-endpoint); the default University.s3mission is untouched (S3MIS011) - regenerate it with the same command once verified. NOT VERIFIED: the auto sign-up opening after Continue (needs a career save where PCU Tour is not yet completed; a fresh profile runs the start-of-game flow instead). No commit/push.

PCU Tour timer/start/sign-up check (2026-11-03, Claude): the 10 s follow countdown now renders (hud2/hudtimer "0:04.98" screenshot): host keeps the movie root visible; state 4 per whole-second change under 10 s RECOVERED from TimerHUD::UpdateTime. Reda start checked: route head 0.94 m from the authored player start (both retail). Continue after completion returned to free skate in a scripted run; the user-reported auto sign-up of Get Your Trick On (photo_univ_08, activated by ftl_univ_02_complete, sign-up 14 m from the end volume) is not reproduced yet. Sign-up camera not ported; TU3 leads in research/FTL_LEADER.md. Viewer diagnostics added: --mission-complete-shot also captures <name>-timer.png at 5 s left; MISSION_TIMER log with the hudtimer tree. No commit/push.

PCU Tour too-far-behind path (2026-11-03, Claude): RECOVERED that objectives_shared FTL never fails on distance (warning/FailureDistance callbacks are race_shared only; PCU ChallengeBoundary is null). Retail rule (volume handler h_7D651E5976F7947C): when the leader enters FTLEndVolume he is pinned, the distance meter hides and a 10 s HUD countdown starts; expiry = Lose -> CentralMessageHALIDChallengeFailed -> challengefailed_small (A Retry, B Quit, X Change Difficulty). Ported: MissionHost leader_arrived/follow_remaining/failures, original hud2/hudtimer (assets/src/hud_timer.cpp; states and <10 s red/flash from TimerHUD::UpdateTime 82663940), failed central message + loss end screen + Retry. Verified in a no-follower run (MISSION_FAILED, retail "So you lost, big deal." panel screenshot, Retry respawn). PROVISIONAL: leader FTLEndVolume entry = route end; timer text format M:SS.hh INFERRED; timer HUD not yet seen in a screenshot; Change Difficulty only logged. Details: research/FTL_LEADER.md "Too-far-behind path"; guide research/FTL_MISSIONS_GUIDE.md. No commit/push.

PCU Tour end screen + leader tricks (2026-11-03, Claude): the retail end-of-challenge screen now follows "Challenge Complete!": original hudComponents/endchallenge_small runs (assets/src/end_challenge.cpp, PauseMenuHost open_end_challenge / end_challenge_input) with options recovered from the objectives_shared Lua + TU3 (GetNumEndMissionOptions 825BC6A0, GetEndMissionOptionText 825BC700, resolver 825ECF80, ID table 0x8221EB28): A Continue, B Retry ("Stomped!" panel verified by screenshot). Retry = MissionHost::restart; the accept-edge spawn now tracks every accept (mission_spawn_accepts) so Retry re-places the player at the authored start and respawns Reda (verified, no instant re-completion). Reda now pops the exact recorded tricks: 24 line nodes resolved via the TU3 scorable table read at runtime from private/menu/tu3-mapped.bin (prepare_tu3.py; manifest used_by added); all 10 pops exact. Open: grinds/ground grab/powerslide/revert clips, off-board samples, too-far-behind warning/fail path, pausing the game behind the end screen, win speech, challenge_success FE sound record. Reusable knowledge for every follow mission: research/FTL_MISSIONS_GUIDE.md. Evidence: research/FTL_LEADER.md. Build: work/audio-focus-build Release skate3_deck_viewer exit 0; runs used scratch --profile-dir/--career-progress-save. No commit/push.

Playtest feedback: endpoint arrow must wait for Reda, retail result panel absent, and tricks still missing. Viewer gates arrow drawing on leader_finished() (host proxy for native FTLEndVolume entry). The prior interactive log reached MISSION_COMPLETE and generic HUD_CENTRAL only, confirming the result panel is a separate missing path. Reda trick dispatch remains open. Release MSBuild viewer passed using the same work/audio-focus-build command below. Gameplay timing still needs verification.

Endpoint draw Release build passed and the interactive scratch playtest logged the authored 47-segment placement. TU3 location-indicator visibility trace recovered a strict 400 m query range plus enabled group/indicator flags. Next identify the query position and native group teardown. See research/FTL_LEADER.md.

Viewer now submits the authored endpoint spline and world transform through the depth-tested ribbon pass for active FTL missions. Strip style and visibility are PROVISIONAL. See research/FTL_LEADER.md. Requires the regenerated S3MIS012 endpoint data.

S3MIS012 verification: Release MSBuild missions and viewer passed using the same work/audio-focus-build commands below. Scratch startup with --mission-bundle private/missions/University-endpoint.s3mission exited 0 and logged 47 cubics via the authored GUID (endpoint-bundle-check/run.log). Existing default University bundle was kept on S3MIS011. Arrow draw and visibility still open.

S3MIS012 now carries authored FTL endpoint spline GUID and locator matrix. Full retail export had zero errors and University packing reported three endpoints and three starts (scratch private/mission-data-endpoint and private/missions/University-endpoint.s3mission). Viewer inspection uses the bundled GUID. Rendering and native lifetime remain pending.

S3MIS011 adds an optional mission-local challenge start, resolved by authored StartLocation and mission group. Acceptance prefers it while map travel keeps the signup transform and older bundles retain their fallback. University regeneration reported three authored local starts. Release MSBuild for skate3_missions and skate3_deck_viewer exited 0 (/t:Build /p:Configuration=Release /p:Platform=x64 /p:BuildProjectReferences=false /nr:false /v:minimal under work/audio-focus-build). Scratch 150-frame PCU Tour acceptance exited 0 and logged 310.058,75.1171,-439.29, including the provisional +1 m lift. Five existing requested CTest binaries passed. Endpoint rendering remains separate.

Mission-local locator export verified: Catalog.spatial_data now writes mission-locators.json for FTL arenas from owned missions.big. Scratch run exported 18 transforms, including both PCU Tour locators, with zero mission_locators parse errors. Manifest entry added. Next pack the mission-local start separately from the signup transform and bind the endpoint locator to the spline in the viewer.

PCU Tour arrow and start transforms found in owned missions.big, ftl_univ_02/cSim_Global.xsf arena 7A81C86ACAE149E4. Existing location_records decodes both. The bundled signup locator is distinct from the authored mission-local start. See research/FTL_LEADER.md for exact positions and record offsets. Next carry mission-local transforms through the retail exporter and consume them in the viewer.

Endpoint placement producer recovered: the type-0 objective VisualIndicators entry passes +0x18 to the native location lookup (82D4F7C4 -> 82D4F328 -> 82910CE8). The retail vault pointer 0x52109 resolves to ftl_univ_02_vi_01. Exporter now decodes that locator. The current district locator export lacks this specific name. Trace native location registration before adding placement.

Endpoint decoder verification: Release MSBuild exited 0. Five-frame hidden PCU Tour startup with copied profile/career exited 0 and logged MISSION_ENDPOINT decoded 47 retail cubic segments (work/mission-hud-audit-20261103/endpoint-decode/run.log). This verifies archive decoding only.

Added the C++ retail endpoint spline decoder and PCU Tour diagnostic plus a retail-direct manifest entry. It reads RW4 record 0x00EB0021 by GUID and decodes the native cubic coefficient table. Release MSBuild command uses work/audio-focus-build/tools/deck_viewer/skate3_deck_viewer.vcxproj /t:Build /p:Configuration=Release /p:Platform=x64 /p:BuildProjectReferences=false /nr:false /v:minimal. World placement and rendering are still open.

Endpoint geometry decoded: arrow header at RX2 0x15B0, 47 cubic segments, point data at 0x16BB0 after resolving the record-relative pointer. All 46 segment boundaries agree within 1.22e-7. Research has the TU3 loop addresses and layout. Next integrate the owned-data geometry with the native indicator placement and viewer draw path.

Endpoint arrow payload located in decoded miscload.big entry data/content/world/models/visual_indicators_sk82.rx2, GUID at 0x15B8 in RW4 record type 0x00EB0021. Next trace record fixups and decode the arrow geometry through the existing owned BIG reader. Evidence in research/FTL_LEADER.md.

Endpoint spline header trace: TU3 InitFromSplineHeader at 0x827B0490 uses the owned Pegasus record's +0x34 word and caps it at 64. Raw scans of University/misc BIGs did not find the complete asset GUID in either byte order. Next scan decoded stream entry asset directories. See research/FTL_LEADER.md.

PCU arrow asset lookup recovered: the authored objective indicator points through the ribbon_spline collection to world asset GUID 0001AE2203E38707. Next locate that GUID in the retail world streams and decode the Pegasus spline header. Research notes contain the full reference chain. Runtime rendering remains open.

Endpoint arrow audit: the two FollowMeTarget script sites are race-leg split-trigger paths. PCU Tour has its own authored VisualIndicators record. Follow the decoded record into AddVisualIndicator at 0x82D4F720 and resolve its retail collection before implementing the arrow. See research/FTL_LEADER.md.

User confirmed the ending screens, endpoint arrow, and Reda animation parity are required. The retail final-volume script distinguishes the leader entering FTLEndVolume from player objective completion. See the Distance section of research/FTL_LEADER.md. The arrow's actual producer and lifetime, retail result lifecycle, and Reda playback remain open.

TU3 red cutoff recovered: refresh 0x826647E8 divides current distance by maximum and writes the red flag for a strict ratio > 0.6f (0x3F19999A at 0x821EE79C). The existing positive-limit gameplay behavior already matches. Source annotation and research updated. Host invalid-limit guard and distance geometry remain distinct from retail. No build run for this annotation-only update.

TU3 distance HUD trace (2026-11-03): recovered the Follow countdown script call sequence and the native SetupDistanceHUDData binding at 0x82850320. It writes current distance at +0xC and authored maximum at +0x10. Next trace the consumer of that group HUD record to recover the color predicate. Evidence in research/FTL_LEADER.md. This was a research-only change during the interactive playtest.

PCU Tour objective row correction (2026-11-03): the retail close-up shows the label immediately left of the checkbox. The earlier alignment review only established outer card placement. The host now selects the original checkbox timeline for objectives in missions with an authored follow-distance limit. Release MSBuild and five requested CTests passed. Scratch frame 150 in work/mission-hud-audit-20261103/checkbox shows the corrected row. See research/FTL_LEADER.md for evidence.

Latest FTL HUD/reference audit (2026-11-03): compared the user's three Xenia HUD references against fresh 1280x720 viewer captures. The original `hudobjective2` PCU Tour card is at lower right and `huddistance` reads low-center; after compensating for Xenia's ~50 px title bar, both line up with the reference positions. Reference white values 9.5 ft and 47.4 ft correspond to host white samples 37.1 ft, 48.5 ft, 90.5 ft and 109.8 ft; a 264.6 ft probe is red. The movie flag polarity is now correct. Current red cutoff is 60 m / 180 ft (60% of retail `FTLMaxFollowDistance=100m`) but remains INFERRED from Skate 2 only; the references do not show the red transition. Fresh scratch run `work/mission-hud-audit-20261103/final-completion-2/` exited 0 at 5200 frames, logged `MISSION_OBJECTIVE complete`, `MISSION_COMPLETE ftl_univ_02`, and central complete; screenshots 700/1450 show aligned distance/objective and 5000 is after the provisional 3-second message hide. Requested CTests all pass when `TEMP`/`TMP` point at `work/ctest-temp`; default AppContainer temp blocks Windows `MoveFileEx` replacement in the career-save test. Direct VS 2026 MSBuild Release for missions/assets/viewer passed earlier; CMake build stalls at `Checking File Globs`. Still open: exact TU3 distance threshold and trigger-tester base producer, FTL warning/failure/return/retry/teleport HUD flow, complete `endchallenge_small` result, native countdown/team event timing, central hide/sound hooks, and session-marker AI reset target. `research/FTL_LEADER.md` records RECOVERED / INFERRED / PROVISIONAL evidence. Preserve all shared changes; no commit/push.

Active FTL HUD / distance / teleport audit (2026-11-03): read the pasted user goal and required project docs. Extended the
retail-generated mission bundle to S3MIS010 so it carries FTLMaxFollowDistance, countdown/team/OOB/replay timing,
reset flags, central-message IDs and player audio IDs. Added the original huddistance APT adapter and fixed the original
hudobjective2 entry/title/value lifecycle; fresh screenshot shows its bottom-right PCU Tour card and the original
distance movie at low center, aligned with the user's references. Distance APT second value is a WHITE flag (0 selects
red); host polarity is corrected. Exact S3 red threshold is NOT recovered; current 60% of 100 m (60 m / 180 ft) is only
an S2 cross-check and remains INFERRED. Distance roots are HOST proxies for TU3 cTriggerTester base positions.
Recovered stategraph distinction: OutOfBoundsTime=5 belongs to the physical ChallengeBoundary / ReturnToChallengeArea
path, not a proven follow-distance timer. Countdown, failure/result/retry, return/teleport, warning speech, true native
distance bases, and central-message hide timing remain unfinished. `research/FTL_LEADER.md` now has HUD, Distance and
Teleports evidence sections; `tools/mission_data/prepare_district.py` regenerates the University bundle. Direct VS 2026
MSBuild Release build passed for missions/assets/viewer; CMake invocation again stalled at `Checking File Globs`.
Scratch screenshots/logs: `work/mission-hud-audit-20261103/distance-color-recheck/`. Preserve the user's dirty tree; no
commit/push.

Latest PCU Tour screenshot-review checkpoint (2026-11-03): compared against the user's Xenia references. Removed the wrong large central mission-description banner; wired the original `hud2/hudobjective2` APT movie for the compact bottom-right objective. Signup/HUD objective formatting now reads `FTLMaxFollowDistance` (100.0) from the retail `db.big` challenge-local record and applies the screenshot-supported but INFERRED 3.0 ft/game-metre display conversion. The accepted mission still resets at its recovered retail locator (deck lift 1 m). Trail offset was corrected from a mistaken world-up +1 m to zero and gets an INFERRED old-to-new alpha fade; native lifetime/decay and board-root alignment remain open. `hud_central.cpp` compiled in Release. Viewer compile hit MSB6003 sharing violation on `work/audio-focus-build/.../main.obj`; no link or post-edit screenshot verified. User references additionally require failure/respawn and `Done Proper!`/Continue/Retry; current generic `Challenge Complete!` is wrong and the native `endchallenge_small` result/lifecycle adapter is not done. Reda trick playback, face deformation, and push animation remain unresolved; exact evidence and edit status in `research/FTL_LEADER.md`. Preserve the dirty tree and prior verified executable; no commit/push.

FTL follow-trail checkpoint (2026-11-03): fixed the APT descriptor-table lifecycle: preloader uploaded 656 textures, then the trail appended indices 656/657 while same-host reuse skipped upload. Reupload now occurs when trail texture insertion extends the table. Fresh Release `skate3_deck_viewer` build succeeded via direct VS 2026 MSBuild after `cmake --build` stalled at `Checking File Globs`; 2500-frame PCU Tour run completed with 8160 ribbon vertices/2 batches at screenshots 700 and 1450, `MISSION_COMPLETE`, clean shutdown and Vulkan validation 0. Screenshots/log use scratch save copies under `work/mission-trail-check/`; retail textures are loaded directly from `miscboot.big`. Research/provenance and remaining INFERRED geometry / PROVISIONAL animation gaps: `research/FTL_LEADER.md`. No commit/push.

Reda line audit (2026-11-03): RECOVERED 343 nodes across PCU Tour serials 11/2/3/7/8/9/10, 24 exact trick IDs/events and 14 event-2 markers from the retail AI path, mapped via TU3 `scorable` table at 0x820862A8. Current loader retains IDs, but playback dispatches on unset class/variant; recorded grabs/grinds/powerslide/revert are not faithfully animated. Serial 10 also has 31 offboard samples not routed to offboard locomotion. Full timestamped table, event markers and evidence in `research/FTL_LEADER.md`. Interactive test is running in the foreground with scratch saves under `work/mission-trail-user-test/`; the visible window title reports `COMPLETED: PCU Tour`. This window is post-completion; ribbon diagnostic screenshots and completion evidence are in the follow-trail section. No behavior changes, commit or push.

FTL follow-up (2026-11-03, Claude): PCU Tour now shows the original hud2/hudcentral "Challenge Complete!" message on completion (assets/src/hud_central.cpp; API and ScreenManager colours read from the movie bytecode), and Reda uses the retail follow rubber band (db.big ai_skater: 0.125 scale, 5..15 m, wipeout -1; mechanism from the S2 rewrite). The follow-trail ribbon is now drawn; see the latest checkpoint and `research/FTL_LEADER.md`. Still open: leader tricks, branching routes of the other FTL missions, challenge_success FE sound record. NOTE: an early automated test wrote PCU Tour as completed into the real private/ career save. No commit/push.
Follow-the-leader checkpoint (2026-11-03, Claude): PCU Tour (ftl_univ_02) now has its retail leader. tools/deck_viewer/challenge_ai_lines.hpp reads AIPATH_Challenge_ch_<id>.rx2 straight from the user's data/big/miscload.big (retail-direct, manifest entry added) and chains its 7 lines (INFERRED); Reda (private/npcs/leaders/giovanni_reda.s3skater, convert_fingers.py) rides them from accept, resets on bail / session-marker use (PROVISIONAL reset point), and feeds Leader.GetDistanceToSkater / GetDistanceToNearestAISkater. Verified run with --mission-follow-diag 1.5 (HOST teleport stand-in for a follower): MISSION_COMPLETE ftl_univ_02 (career progression applied). The follow-indicator renderer was not yet ported at this checkpoint; see latest checkpoint. Other FTL routes branch (not ported). Details: research/FTL_LEADER.md. No commit/push.
Missions checkpoint (2026-11-03, Claude): work/audio-focus-build now builds with SKATE3_BUILD_MISSIONS=ON. Mission objectives get real gameplay telemetry from the Score2 module (sequence/wipeout/off-board, retail challenge_trick_group membership, Grind/Air/Points/Manual natives) and completion latches -> CareerProgression::complete (INFERRED from S2). PCU Tour signup verified in game; its objective fires on its destination volume (mission_lab trace). Follow-the-leader AI skaters were not ported at this earlier checkpoint; see the later FTL checkpoint above. Details: research/SCORING_INTEGRATION.md 'Missions driven by scoring'. No commit/push.

Scoring checkpoint (2026-11-02, Claude): retail Score2 scoring tuned from db.big drives the original trickdisplay2 HUD in work/audio-focus-build skate3_deck_viewer (tools/deck_viewer/score_feed.hpp; trick_feed only as no-db.big fallback). Second pass wired stance, stairs/grass/drop gaps (HOST ground ray), living-world entity clearance (PROVISIONAL shapes; 0 entities spawn in this data), a handplant collector, big-trick/context popups from the vault thresholds. scoring_rules + scoring_retail_vault CTests pass; 9 scripted runs exit 0 / 0 validation. Sketchy landings now come from Motion.OnBoard.Land.Normal.Sketchy + side speed; body spin uses the reckoning heading; wheel contacts come from physics Processed2556; --score-trace added. Fixed an engine bug (+12/tick phantom manual taps while rolling slowly with Balance set); respawn (702) resets scoring. User: big physics rework in progress, so scoring stays ready (contract in research/SCORING_INTEGRATION.md, re-check kickflip_manual after it). Not done: Offboard collector, HoM, retail-capture comparison. Details: research/SCORING_INTEGRATION.md. No commit/push.
# Shared Codex / Claude handoff

Installer animation step (2026-11-02, Claude). C++ ports of the Rust skater_rig_export / ollie_clip_export / ollie_pose_export in `tools/anim_export/` (root CMake option SKATE3_BUILD_ASSET_EXPORTS with SKATE3_BUILD_ANIMATION=ON; build work/anim-export-build) plus `tools/prepare_animation_assets.py` (installer step `animation`; prepare_game.py default `tu3 code physics animation audio`). From retail miscload.big OnBoard/OffBoard.abin + db.big + phys_tpose.txt: skater-rig.s3rig, skater-parents.s3parents, ollie.s3clips and ollie.s3pose are all byte-identical to the live files; no Rust/cargo needed. Remaining: map package (.s3collision = RWCM wrapper, small; .s3frames producer to locate; the .skate render package is Blender-built and the big port), the S3DECK01 deck seed, and tool-setup automation. Details: research/RETAIL_BUILD_PIPELINE_AUDIT.md, tools/installer_manifest.json. No commit/push.

Installer physics step (2026-11-02, Claude). New `tools/prepare_physics_profiles.py` (installer step `physics`; prepare_game.py default is now `tu3 code physics audio`). PHYS_TPOSE now comes straight from retail miscload.big/data/anim/OnBoard.abin (sha 30aa324d..., offset 11296) instead of the Rust physics-skeletons.json; phys_tpose.txt, skater-drives.s3skel and board-v4.s3deck all regenerate byte-identical. Truly missing: the S3DECK01 deck.s3deck generator (used as a seed). Rig/parents, ollie pose/clips and the map package need the sibling installer's ASSET_ROOT + cargo (not on this machine). Physics tools: `cmake -S . -B work/physics-tools-build -DSKATE3_BUILD_PHYSICS_ATTRIB_TOOLS=ON`. Checklist and audit updated. No commit/push.

Installer generated-code step (2026-11-02, Claude). New `tools/ppc_listing/` (standalone CMake; `skate3_ppc_listing`, built from the rexglue-skate3 fork `thirdparty/disasm` source, output identical to vmx_audit) and `tools/prepare_generated_code.py` (tu3-image.json from the PE header, .pdata / bl-target function extents, regenerates the 12 listings, transcribes the 9 configs via staging). All 9 `src/generated/*.inc` regenerate byte-identical, including from a fresh SDK dump made from default.xex + the TU package. `prepare_game.py` default steps are now `tu3 code audio`. The 34-byte image difference is import thunks in .rdata (corrected in the audit). Build: `cmake -S tools/ppc_listing -B work/ppc-listing-build -DPPC_DISASM_DIR=<rexglue-skate3>/thirdparty/disasm`. No commit/push.

Installer TU3 image creation (2026-11-02, Claude). The user approved downloading the official ReXGlue SDK v0.10.0 win-amd64 (44.8 MB, sha256 ad4485da...; in private/tools/rexglue-sdk). `skate3_xex_dump` builds unchanged in `work/rex-dump-build` (configure -DSKATE3_BUILD_REX_DUMP=ON -Drexglue_DIR=private/tools/rexglue-sdk/win-amd64/lib/cmake/rexglue). `CMakeLists.txt` gained a POST_BUILD DLL copy for it. `tools/prepare_tu3.py` now creates tu3-mapped.bin from the user's default.xex + TU package: identical to the recorded TU3 image from 0x82001000 on (body sha256 2a7153dd...), with 34 loader-header bytes differing in the first page between ReXGlue builds; the check accepts a body match. The live private/menu image was left untouched. Details: research/RETAIL_BUILD_PIPELINE_AUDIT.md. No commit/push.

Installer ISO/TU3 step (2026-11-02, Claude). New `tools/prepare_game.py` (entry point: `--iso` via the pinned extract-xiso or `--game default.xex|folder`, plus `--title-update`; runs tu3 then audio) and `tools/prepare_tu3.py` (identity checks against research/PARITY_STATUS.md; an independent STFS reader extracts default.xexp; stages private/tu3/game; dumps tu3-mapped.bin when skate3_xex_dump is built, else verifies the existing image). Verified on the user's default.xex + TU_12K2276 package: base/TU/xexp/image hashes all match, and the audio group passes; a wrong TU stops cleanly. Unverified: the ISO path (no ISO here; it would download extract-xiso) and image creation (no ReXGlue SDK). Details: research/RETAIL_BUILD_PIPELINE_AUDIT.md; checklist tools/installer_manifest.json. No commit/push.

Retail build pipeline, audio group (2026-11-02, Claude). The user's goal: select the Skate 3 ISO or default.xex and build the whole C++ rewrite from it. Audit: `research/RETAIL_BUILD_PIPELINE_AUDIT.md`; checklist: `tools/installer_manifest.json`. Started with the audio group. New `tools/retail_paths.py` (extractor lookup, game-folder resolution); the seven audio prepare scripts no longer hard-code `build-vulkan-debug`. New `tools/prepare_audio.py` runs all 14 audio steps from default.xex / game folder / data. A fresh run into an empty private folder matched the live `private/game-audio` file-for-file, with identical sampled bytes. Remaining for the full installer: ISO extraction and TU3 selection, an automated tu3-mapped.bin and generated-code step, generators for the 'missing'/'manual' inputs (deck/rig/skeleton/clips/map package), a pinned vgmstream download, and the region JSON source. No commit/push.

Footplant loudness fix (2026-11-02, Claude). The user reported no sound on footplants after an ollie (live run: left-foot FSLeftFoot plants, toe 15). Headless left and right plants (`tools/deck_viewer/scripts/footplant.txt`; `work/footplant-left.txt` uses X) showed the plant bits reaching the shoe route (`FOOTPLANT_AUDIO` diagnostic line in `main.cpp`), but only as the lightest step: peak -32.6 dB, about 25 dB under a board landing. The footstep landing bucket (`PlayerFootstepLandingBucket`; retail PlayerPhysics field labelled mHippyJumpStrength, written by raw offset, writer not located) is forced to 1 unless off-board air happened in the last 20 frames, so a footplant never got a landing step. INFERRED fix: `publication.footplant_448` now counts as that air window, so the bucket comes from the COM vertical speed at contact. Left plant: bucket 4, so retail's landing gain/level-11 step; capture peak -10.4 dB / RMS -31.7 (was -32.6 / -53.9); clean shutdown, validation 0. Retail's selection logic (`OffBoard::CheckForFootSteps` 824E9FD8 -> `sub_82493E60` material layers, `sub_82493690` speed/step-code collision layers) matches the port's splice structure. No commit/push. Note: an earlier taskkill during a rebuild closed the user's live session (`work/audio-grind-live.log`), so that log ends abruptly.

Grind / slide / footplant audio port (2026-11-02, Claude, retail TU3 + db.big only). (1) Grind material: PhysOut Grinds +216 (`audio_surface_216`) is the grind's audio material, which retail maps via `SurfaceMapping::GetGrindMaterial` 82494E18 (Rail update `sub_824C39E0`; 143 = none -> Rail1 = 4; materials > 93 read row 94) to the 14 `eGrindMaterial` rows = AudioSurfaceMap word 4 (`aud_rails` sfx_map +16). The port fed the raw material in as the grind row, so the University planter's concrete (material 3) played grind row 3 = SmoothWood instead of row 0 = RoughConcrete. Fixed: `CollisionAudioTuning::grind_material()` plus a word-4 load; `main.cpp` maps it for `AemsGrindAudio` and the grind on/off contacts, and Untagged posts no loop. The startup log prints the whole map (`COLLISION_AUDIO grind_material:`). (2) Grind entry `SFXObj_Contacts::LandRail` 824BB0E0: with the 0.5 s land buffer clear, board 95 (boardslide/tipslide/darkslide) or truck 96 against the grind audio material (143 -> Metal_Solid_Round_1 = 10) through the collision manager. L1 (tier 0) over [0, split], or L3 (tier 1) over [split, high] from the Class_grind split/high when the slide value exceeds the split. Ported as `CollisionAudioOutput::land_rail`; log `COLLISION_AUDIO land_rail`; summary `land_rail_posts`. INFERRED: PlayerPhysics mWheelSlide is taken as the port's normalised grind speed. Retail enum annotations above material 92 are offset by 2 (IDA "Head" 95 = board, "Torso" 96 = truck); eCollisionLevel L1=0, L3=1. Not headless-verified: the stored grind scripts no longer reach a grind with current riding physics (an ollie-timing sweep 300-360 also missed). User live run `work/audio-levels-live.log` tick 4935 did grind (GRIND_CONTACT 1157/1158, Class_grind PCM). (3) c_board_slide: `CheckForBoardSlide` 824CB3C8 / `UpdateBoardSlide` 824CB4C0 confirm the word layout. Words 4/5 are SkateBoard filter Hz from outputs 25/26 (the port had used levels; fixed in `board_slide_mix_update`). db.big confirms eEQ F2B44F93BD91662E = 7, aud_general/boardslide 9635B780C7472A6E = 15 km/h, level words 662CEE73D2E3FE2F / AB87C3D1EDDDDCBC = 15000 (now RECOVERED, not Rust). (4) Footplants: retail audio record +152 foot-down bits are OffBoard 307 || Air 450 (planted right toe) for foot A and 306 || Air 449 (left toe) for foot B. The port already computed `footplant_out.left_449/right_450/surface_224` but never fed them to the shoe route. Now published (`graph_skater.hpp` publication fields) and ORed into `PlayerFootstepFrame::foot_down`, with the planted foot's material taken from the plant surface (INFERRED). Verified with hidden `tools/deck_viewer/scripts/footplant.txt` (KnownAir -> FootPlant 601 at tick 404): shoe splice starts 1 -> 2; capture footstep track peaks -31.8 dB at the plant moment, decaying over ~0.3 s; clean shutdown, validation 0. Still absent: Clothing body slides (`CheckForBodySlides` 824DC0E8 / `UpdateBodySlides` 824DC578), HandGrabs hand plants / skitch / grabs (`SFXObj_HandGrabs` 824EC488.., Contacts hand grab on/off 824B8310/8448), and grind eEQ bus routing. New read-only tool `tools/deck_viewer/attrib_field_probe.cpp` (target `skate3_attrib_field_probe`, added to `tools/deck_viewer/CMakeLists.txt`). No commit/push.

Rolling level calibration (2026-11-02, Claude). The user asked to "make it sound as close to retail as you think it should be" without a new clip. The retail grain formula and the low-speed chain already match, and in the per-stream capture against the world ambience flips (+16.7 dB vs retail +16..21) and landings (+28.7 vs +26) were in tolerance; only the grain bed was off (+7.6 dB over ambience vs retail at or just below it). So `BoardRollingAudio::render` now multiplies the grain bed by PROVISIONAL `kRollingCalibration` = 0.3548 (-9 dB), documented in `viewer/src/grain_audio_output.hpp`. Rebuilt Release; `SKATE3_AUDIO_CAPTURE` hidden kickflip replay (`work/capture-kickflip2.wav`): ambience -46.7, grain -48.3 (-1.6 dB vs retail ~-1), loudest landing event +26.5 dB over the mixed bed (retail +27); clean shutdown, validation 0. Replace the constant if the retail cause or a matched capture at known speed/surface turns up. No commit/push.

Grain gain trace (2026-11-02, Claude, retail only). TU3 `SFXObj_SkateBoard::ProcessUpdate` 824C6BD8 writes the rolling grain records per truck. Grain A gain = SkateBoard level(1)/32767 x (1 - max(turn intensity, brake slew)), x the manual factor (field 0x7C3CF9D0 of the surface collection) while in a manual, x the pattern-scaling value while `mbIsRolling` is set. Grain B gain = turn intensity x level(2)/32767, with the same pattern factor and a SenseOfSpeed term above its speed gate. Pitch = output 3, position from the surface Bezier. The port's `BoardRollingAudio` formula (gain_a = level_a x (1 - max(turn, brake)), gain_b = turn x level_b) matches this RECOVERED form. The one missing factor is pattern scaling: `CheckForPatternScaling` 824CA448 (gated by the SenseOfSpeed/local flag) reads the back truck's surface-pattern collection (fields 0x17659EF8 / 0x1B826E74 / 0x7B1E3020 / 0x9FF85612). Only when that pattern's scales differ from 1.0 does it run a randomised ducker PathLine (`CalcDuckerValues` 824CA318) between 1.0 and the pattern value. The rest of the voice chain at normal speed is unity: voice-1 Sen0 #1 to the SoS distortion is 0 below 46 km/h, voice-1 Gai0 modulation is 1.0 below 52 km/h, voice-2 carries the Pn21 panner plus the level-13 env send and level-21/22 SoS sends. Conclusion: no retail code stage explains the port's rolling being ~10 dB hot at ~16 km/h on concrete. A Pn21 pan law could account for about 3 dB at most. The remaining difference most likely comes from the retail clip's unknown speed/surface (rolling grains vary strongly with speed) and/or a missing pattern ducker on patterned surfaces. Not changed. Needed: a short retail capture rolling straight at a known speed on a known surface (and ideally the same in the port) to settle the target level; and the surface-pattern collection values for the University concrete tags. No commit/push.

Rolling voice-chain port investigation (2026-11-02, Claude, retail only). The user approved porting the retail rolling-voice stages. TU3 `SFXObj_SkateBoard::CreateSkateBoardVoice` 824C8878 builds, per truck and grain player: voice 1 `Sub0 -> HI20 -> LI20 -> FSS0 -> Sen0 -> Gai0 -> Sen0`; voice 2 (6 ch) `Sub0 -> Sen0 -> Sen0 -> Pn21 -> Sen0`; and only with the SenseOfSpeed flag, voice 3 `Sub0 -> DCl0 -> Gai0 -> HS20 -> Sen0` (FOURCCs read from the plugin-registry lookups). `UpdateVoices` 824C9058 writes HI20/LI20 from SkateBoard outputs 12/11, the FSS0 shift, Pn21 azimuth, the Sen0 env send from output 13, and the conditional outputs 21/22. `UpdateDistortion` 824CAEC0 and `UpdateVolumeModulation` 824CB180 drive the voice-3 send and both Gai0 gains. The new read-only `tools/deck_viewer/attrib_field_probe.cpp` (target `skate3_attrib_field_probe`) read the 19 tuning fields: all are `aud_senseofspeed/default` (the IDA member names in this object are wrong labels). Values: send ramp 46->70 km/h, DCl0 level 0.09, 3, modulation 52->74 km/h, 0.45, HS20 5000 Hz, 0.65, 42->70 km/h, ints 15/30/5/15, 0, 0.3, 0.1, 0.25. Every speed gate is 42-74 km/h, so at normal riding speed (the capture was ~16 km/h) voice 3 receives no send and the Gai0 modulation stays at 1.0. These stages are the high-speed "sense of speed" distortion/duck layer (RECOVERED); porting them cannot explain the port's rolling being ~10 dB hot at normal speed. `UpdateRolling` 824C6198 also builds push-scale / push-frequency PathLines (a push modulation) and the turn-intensity slew; the grain record gain source was not reached in this pass. No audio behaviour changed. Open next steps: (1) decompile `ProcessUpdate` 824C6BD8 / the grain-player record writer to confirm the retail grain gain formula (the port uses SkateBoard level 1 directly); (2) get a matched retail capture at known speed and surface to fix the rolling target level; (3) the MixMap Master output-0 application across routes is unproven. No commit/push.

Audio level audit (2026-11-02, Claude). User instruction: the Rust skate-audio build is "way off"; do not use it as a reference. Use only the retail binary (IDA on a scratch copy of sk83_tu3.i64), retail data and retail captures. The Rust-derived board-slide defaults (eEQ tweak 7, 15 km/h, level 15000) and the Rust-documented c_board_slide word layout in `aems_board_slide.hpp` are therefore UNVERIFIED and need checking against `SFXObj_SkateBoard::CheckForBoardSlide` 824CB3C8 / `UpdateBoardSlide` 824CB4C0. The dark-catch soft tap/scrape/dark-land IDs were read from db.big via TU3 vault keys and stand. New opt-in diagnostic `viewer/src/audio_capture.hpp`: with `SKATE3_AUDIO_CAPTURE=<path.wav>`, every WinMM stream (grain, each AEMS class output, world ambience) and every Splice one-shot is folded (L = FL + .707C + .707BL, mono = (L+R)/2) into one 48 kHz mono timeline. It also writes `<path>.N.wav` per stream and `<path>.tracks.txt` (owning class per track). Measured on the hidden dark-catch -> dark-to-light kickflip replay at --audio-volume 1.0 (`work/capture-kickflip.wav`, rolling ~4.4 m/s on concrete): grain bed -38.9 dB RMS, world ambience -46.7, landing window -18 RMS, flips/cloth peaks -20. Retail clip `D:/vid clip/34 ...mp4` (mono fold, 50 ms windows): ambience while airborne ~-52, rolling after landing ~-53, flick-out/trick bursts -31..-36, landing -26 RMS. Ambience against landing agrees within ~3 dB (port 29 dB apart, retail 26 dB). Rolling does not: retail rolling sits at or below the ambience, while the port's grain bed is 8 dB above it, so the port's rolling is about 10 dB hot relative to everything else. Retail mechanism candidates (not ported) in TU3 `SFXObj_SkateBoard`: `UpdateVoices` 824C9058 drives per-truck voice plugins (filters from outputs 11/12, a distortion stage fed by vault values plus `mCurrentDistortionDuckMultiplier`, a panner, an env send from output 13, and a conditional pair from outputs 21/22); `UpdateVolumeModulation` 824CB180 applies a speed-ramped modulation/ducking scale (vault-driven, with `CalcDuckerValues` 824CA318 randomisation); `UpdateRolling` 824C6198 interpolates vault speed curves. The port's grain path applies only SkateBoard level 1 x MixMap Master x user. Also found: only the grain bed, Contacts one-shots and FE scale by MixMap Master output 0 (0.444); every AEMS route (flips, cloth, footsteps, grind, foot drag, squeaks, skid, slide, rolling classes) does not. Retail game code never reads Master outputs directly: `SFXObj_Master::UpdateParams` 824D5160 only writes its inputs (2 = SFX slider, 1 music, 3 speech, replay/time-scale/pause flags), so the DMix data decides what Master scales. The port's use of Master output 0 rests only on the Rust golden and is unverified. No level changes made in this pass. AEMS rolling classes produced no output on concrete in this run (expected for non-class surfaces). No commit/push.

Dark-catch board/feet audio audit (2026-11-02, Claude). Root cause, RECOVERED by headless IDA on a scratch copy of `sk83_tu3.i64` (named TU3 symbols): Contacts' dark-catch sound depends on IsDark (Processed2484 0x00200000). The port never passed IsDark to the audio code. The retail chain is `PhysicalPlayerHiLOD::Update5_ProcessOutput` 82DB7444..7450 (2484 bit 21 -> PhysOut_State+80, a field the partial symbols leave unnamed) -> `AudioPresentation::FillSkaterData` 827A2A60..2A90 (-> audio record +152 0x20) -> SFXCTL_PlayerPhysics `sub_824B0DA8` 824B17F8 (+769) -> `SFXObj_Contacts::CheckForFootScrapes` 824B9A74 (Contacts +484 latch). Three retail behaviours follow from it and are now ported: (1) `PlayFootCatch` 824B9268 / `sub_824C0B90` pick the soft foot-catch set while the latch is set: 1159-1161 / 1162-1164 / 1165-1167 (vault DB56952676D7122E / 0ACFCB7E532B7A0B / 7EA37827E4228614). Those containers carry samples 418/419 and a louder 530-535 layer (gain 0.445-0.707 against 0.28 on the normal taps). This is the shoe-on-laminate dark-catch squeak. (2) When IsDark clears (the flick-out / dark-to-light frame), `CheckForFootScrapes` plays scrape index 0 once with the latch still set: soft scuff `F2866EE0540CDF05`[0] = sk8_foley 97, with no wheel or speed gate, gain from Contacts level 9 each frame (`UpdateFootCatches` 824BF4A8). This is the flick-out squeak. (3) `LandGround` 824BAC18 with IsDark (or hand plant) starts a dark-landing Contacts voice: aud_contacts default `F262042EAA295711` = 860 when air < `224B06562D9D5E0E` = 0.75 s, otherwise `3A2F1C788E21D92D` = 861 (wheel-occluded 862/863), eEQ field 8B0E030799CBDD00 (bus 1), gain = Contacts level 3 every frame. C++: `collision_audio_assets.hpp` loads these from db.big; `collision_audio_output.hpp` adds `set_dark`, the latch, the soft taps/scuffs, `DARK_END_SCRAPE` and `dark_land`; `main.cpp` feeds `out.attribute_flags_2484 & 0x00200000`. Also ported the retail loose-board slide (rolling.rs `c_board_slide`, `board_scrapes.abk`), held while the rider is on foot or bailing, deck contact (Collision 3475 = Processed2468 0x10000), and deck up < -0.9 (upside down) or |up| < 0.1 (on its side): new `viewer/src/aems_board_slide.hpp`, SkateBoard mix outputs raw0/pitch23/levels 24-27, recovered defaults eEQ 7, 15 km/h, level 15000. Its samples are decoded locally via `tools/prepare_player_trick_audio.py ... board_scrapes.abk` -> `private/game-audio/board-scrapes` (30 slots, not distributed). Verified with Release rebuilt, hidden frame-paced replays at --audio-volume 1.0. Dark-land script `work/audio-darkcatch-darkland.txt` (log `work/audio-dark-darkland-final.log`): soft taps 1162 (peak 10881 vs normal 1115 at ~3000) and 1160; dark_land 861 at level 6590, peak 13497; DARK_END_SCRAPE 97 peak ~10.8k; board slide posted/released once; clean shutdown, validation 0. Kickflip flick-out script (`work/audio-dark-kickflip-final.log`): soft taps during dark, DARK_END_SCRAPE 97 on the dark->light frame immediately before DARKTOLIGHTKICKFLIP posts, normal 1118 tap after; clean, validation 0. A temporary forced hold (removed) proved c_board_slide renders PCM (peak 0.0715). In the natural run the board rolls onto its side and loses deck contact within ~8 frames, so the slide releases before it becomes audible; that follows the recovered rule. PROVISIONAL / open: wheel occlusion for the dark-land ids is not modelled; the loose board's deck material is assumed to be world (<94); the up_dot vector pair is inferred; the eEQ RNG is local. The dark landing is still a runout, not a bail. Publishing IsDark into Processed2484 outside grinds was tried and reverted: the port's runout comes from the recovered `82DB9188` single-reason runout rule, not from the dark selector branch (which also needs 2472 bit 8). Retail bail body-impact/cloth posters remain absent. Needs a user listening test. No commit/push.

Dark-catch listening follow-up (2026-11-02, Claude): User tested the eEQ-bus-1 build live and still hears no flick-out sound, no dark-catch sound and nothing when landing in the dark state. Live log `work/audio-eqbus1-live.log` and headless dark-land replay `work/audio-darkcatch-darkland.txt` -> `work/audio-darkland-trace.log` (exit 0, clean) show the following. (1) Every dark catch posts Class_Flips primary30 slot10 (master 0.134, dry only, event peak ~0.10), cloth A30/B28 and toe taps 1112-1119 with nonzero PCM. Nothing is missing at the event/post level. (2) A temporary per-frame trace (removed) showed Contacts MixMap levels 13 (landing impact 1095) and 12 (ollie 1096) are exactly 0 for 40 frames after every landing and takeoff, while level 3 = 6590/7913 and level 2 = 4496. RECOVERED aems-reference.md says retail's MixMap moves only Contacts input 2 and that the retail landing sound is the per-wheel touchdown voices. The 0 gain on 1095/1096 is therefore consistent with retail, and the held-voice vs pre-rendered difference does not explain the silence. (3) A dark landing has wheels 0 / deck contact 1, so the retail-correct per-wheel touchdowns cannot fire. Only the deck impact (+668) posts, at tier 0, level ~14k. In the live run (tick 926) it did not post at all. In the headless run the first ring sample, 0.074, fired and the larger 0.23 sample one frame later was blocked by the 6-frame cooldown. (4) The C++ physics immediately turns every dark landing into a WIPEOUT runout (100 -> 500 BipedGround the next tick), so the OnGroundDark riding state never persists. Any retail dark-ground board scrape or slide audio (board-slide routes are still absent; see AUDIO_EVENT_COVERAGE) never gets a chance to play. Strongest remaining hypotheses: (a) retail rides OnGroundDark and plays a deck-on-ground slide/scrape; this needs the retail OnGroundDark physics plus the board-slide poster, neither of which is recovered in the Rust audio crate (no "dark" references); (b) Class_Flips level and FX: dry-only master 0.134 against retail, still unmeasured; (c) the deck-impact ring/cooldown timing. Next evidence needed: a retail capture of a dark landing and dark ride, plus a TU3 trace of the Contacts deck poster and any slide poster during OnGroundDark. No new behaviour change in this follow-up. No commit/push.

Audio flick-out squeak / eEQChain bus 1 (2026-11-02): RECOVERED from the retail Skate_Collisions.bnk patch tree: every foot-board tap container (1112-1120) is a ~30 ms click (samples 540-552) plus, for 1115-1120, a second layer; 1115 and 1118 hold the delayed 530-535 group (gain 0.315/0.281, pitch 1.059/1.122, delay 12-18 ms +0-40 ms random, 0.17-0.23 s long, probability 0.8-1.0), and 1118 also has a 0.042 s-delayed 93/96/98/101 layer (gain 0.035, probability 0.8). The existing C++ Splice render already plays those delayed members, so a missing delayed layer is ruled out. RECOVERED (Rust player/contacts.rs + audio-specs/aems-eqchain-buses-spec.md): taps and shoe scuffs route to eEQChain bus 1, which the local player's create-flagged resolve re-rolls on an 11-point grid: PI20#1 150-500 Hz / gain 0.75-1.25 / Q 0.25-1.5, PI20#2 1000-7500 Hz / gain 0.25-2.5 / Q 0.25-1.5, clip 100 (bypass). Retail can therefore boost the 1-7.5 kHz shoe/deck texture by up to +8 dB on one tap and cut it by -12 dB on the next. That is the strongest evidence-backed explanation for the intermittency; it is INFERRED and not proven against the clip. Fix: new `viewer/src/aems_eq_bus.hpp`, a `FrontendSound::filter_last` hook, and the Contacts tap/scuff renders in `viewer/src/collision_audio_output.hpp` now re-roll bus 1 and filter the voice (log line EQ_BUS1). PROVISIONAL: the grid index comes from a local LCG, not the retail title-generator stream; the EQ is fixed per pre-rendered voice instead of live on the shared bus; and the voice still starts at its post-time Contacts8 gain instead of retail's 0 start plus per-frame level-8 updates. Release rebuild passed. Frame-paced hidden `--f8-replay work/audio-darkcatch-flickout-kickflip.txt --f8-test-at 5 --audio-volume 1.0` (log `work/audio-darkcatch-eqbus1-verify.log`) exited 0: KICKFLIP primary0 -> KICKFLIP_DARKCATCH primary30 (taps 1115 and 1113) -> DARKTOLIGHTKICKFLIP primary0, then a both-feet tap 1118 (Contacts8 level13134, gain0.178, bus1 p2 7500 Hz x1.375, nonzero PCM, peak 2201/32768). Scuffs 94/95 posted with rolled EQ; clean shutdown; validation 0. The SFX slider still multiplies the same render path, because the EQ is linear; it was not re-run at a second slider value. Still unproven: the exact cue in the clip (waveform matches remain tentative), retail's hippy-jump tap kind 3 (1176-1178) and the one-live-sound-per-mode guard (both absent in C++), and whether a user listening test now hears the squeak. Do not add an unconditional dark-catch cue. No commit/push.

Audio retail clip checkpoint (2026-11-02): User clarified the laminate-like cue does not occur on every dark catch and supplied `D:/vid clip/34 2026.11.02 - 10.55.38.03.DVR - Trim.mp4` (2.86 s, 60 fps). This is a reference only; do not distribute it. The video shows an existing dark-catch state, then a dark late kickflip around 0.8–1.2 s and landing around 1.4 s. User hears the desired squeak as they flick out, but cannot give a precise timestamp. Retail audio has bursts around 0.75–0.85, 0.95–1.0, 1.15–1.3, and 1.45 s. Simple normalized waveform comparisons against dry bank members give only moderate, ambiguous matches (e.g. Collision sample 535 around 0.99 s at correlation 0.34, flip sample 1 around 0.91 s at 0.25); overlapping effects, pitch, EQ and capture encoding prevent claiming the exact sample from this clip. Do not turn this into an unconditional dark-catch cue. Recovered retail foot scuff predicate uses max(|local toe X|,|local toe Z|), whereas C++ had hypot(X,Z). Corrected in active `tools/deck_viewer/main.cpp`; rebuilt `work/audio-focus-build/tools/deck_viewer/Release/skate3_deck_viewer.exe` and frame-paced headless `work/audio-darkcatch-flickout-retail-gate-verify.log` exited0, 7 tap posts, 14 scuffs, catch primary30 and DarkToLightHeelflip primary1, clean shutdown and validation0. Intermittent squeak timing/texture remains unresolved, goal active.

Matching the retail clip's kickflip branch: low-gain frame-paced `work/audio-darkcatch-flickout-kickflip.txt` produced KICKFLIP primary0 → KICKFLIP_DARKCATCH primary30 → DARKTOLIGHTKICKFLIP primary0, with a Contacts 1118 both-feet tap after the flick (log `work/audio-darkcatch-flickout-kickflip-verify.log`, exit0, validation0). That container includes a short board knock plus a delayed 530–535 sample group; the clip's ambiguous sample535 correlation around 0.99 s makes this route a candidate, not proof that its timing, mix or texture is correct. The updated playtest was relaunched as exec session 71827 after this build; later the session handle was gone and Computer Use found no game window, so it is no longer verified open. Do not treat that launch as a current visible test.

Audio listening follow-up (2026-11-02): User tested the 10:44 active Release build and still hears neither the dark-catch deck squeak nor the flick-out squeak, including after trying SFX at 100% in Sound Settings. This supersedes the earlier "pending listening feedback" sentence: nonzero tap/scuff PCM and correct generic event IDs are not sufficient proof of perceptual parity. Live trace from the visible build shows a real darkcatch primary30 and DarkToLightHeelflip primary1, with toe-return tap events nearby; grounded sk8_foley scuffs cannot fire during the airborne flick. Retail graph has no dedicated dark-catch/flick-out squeak event, and the old forced CATCH 1115 doubled the native tap and was removed in the reference. Retail Contacts taps/scuffs route through eEQChain bus 1; C++ currently plays them dry through FrontendSound. The EQ/bus and the exact audible cue need comparison against a short retail recording before substituting or boosting another sound. The saved/user SFX factor inferred from the current scuff log is 0.2 (e.g. Contacts9 level11334 -> gain0.0307567 at game volume1); user says the cue is still missing after trying 100%, so slider level alone does not resolve this. Goal remains active. No new code changes in this follow-up.

Audio foot-board checkpoint (2026-11-02, supersedes the older tap/scuff absence row): User reports no feet sounds on the board, clarifying setup movement and dark-catch flick-out squeak. Active `work/audio-focus-build` Release `skate3_deck_viewer.exe` rebuilt at 10:33 from this playtest source. `collision_audio_output.hpp` now posts Contacts toe-return taps 1112–1120 after >25 ms outside the deck box using Contacts8, plus sk8_foley 94/95 setup scuffs from board-relative toe horizontal speed >0.35 m/s, >1 wheel grounded and Contacts9. Both use normal game gain and Sound Settings user gain. `main.cpp` supplies native feet-in-deck-box bits and computes toe motion relative to translating/rotating deck; the first world-speed pass wrongly generated rolling scuffs and was corrected. Frame-paced hidden `--f8-replay work/audio-darkcatch-flickout.txt --f8-test-at 5` log `work/audio-darkcatch-flickout-realtime.log`: 7 tap posts, 18 scuff posts; tap samples 1112/1115 rendered nonzero; `DarkToLightHeelflip` at tick191 posts Class_Flips primary1, event PCM peak0.0838372; darkcatch primary30 peak0.104266 and cloth B28 posts; `Class_Squeaks` posts0. Replay ended cleanly, validation0. Retail source gates literal Class_Squeaks on both feet in deck box, >1 wheel and >=15-degree tilt, so do not force it in airborne flick-out; recovered sources show no dedicated flick-out poster. User listening is still needed to identify the missing squeak texture. Push-foot lift, exact foot-relative velocity bridge, tap/scuff dynamic voice updates/eEQ and darkcatch tonal parity remain open. No commit/push.

Darkcatch source follow-up: authored `T_DarkToLightTrickOut.xml` contains PlayAnimation and ScoringTrick, no audio action. Frame-paced trace selected Class_Flips slot10 for catch primary30, slot5 for DarkToLightHeelflip primary1, and a generic Contacts foot-board tap1115 nine ticks after the flick. The raw local samples are `private/game-audio/flip-tricks/{10,5}.wav`; user was asked which resembles the remembered squeak. The actual event samples vary with bank selectors. Do not create a guessed dedicated squeak or force a nonzero Flange Send B: the recovered retail trace also has Flips Send B level0. IDA headless query produced no result, so no fresh xref conclusion is claimed.

Foot velocity correction (2026-11-02 10:44): replaced the first world-velocity approximation with the recovered `FootPhysicalState::update` rule: finite difference of each physical toe's position in the physical board frame, divided by physics dt. Rebuilt active Release executable and replayed the 350-tick darkcatch→DarkToLightHeelflip line frame by frame (`work/audio-darkcatch-flickout-local-verify.log`): 7 board taps, 16 scuffs, darkcatch Class_Flips peak0.10345, flick-out Class_Flips peak0.084745, `Class_Squeaks` posts0; clean shutdown, zero validation. During darkcatch, toe-return taps selected 1115 and 1113; just after the flick-out, 1115 and 1112 selected with nonzero PCM and Contacts8 levels. User says remembered squeak sounds like feet on a laminate deck; this supports testing the newly connected toe taps/scuffs by ear, not relabeling the flip sample. Pending listening feedback; normal build launcher points to this executable.

Audio build mapping (2026-11-02): Active source is this `skate3-cpp-playtest` checkout, not `G:/Skate 3 recomp/skate3-cpp-renderer`. `work/audio-focus-build/CMakeCache.txt` has `CMAKE_HOME_DIRECTORY=G:/Skate 3 recomp/skate3-cpp-playtest`; target `skate3_deck_viewer` comes from `tools/deck_viewer/CMakeLists.txt` and currently outputs `work/audio-focus-build/tools/deck_viewer/Release/skate3_deck_viewer.exe` (built 10:13, newer than the 06:18 `audio_feedback_v4` snapshot). Audio source is in `tools/deck_viewer/main.cpp`, `graph_skater.cpp`, `viewer/src/*audio*.hpp`, and supporting assets/preparation code in this checkout. Playable launch needs `private/board-v4.s3deck`, `private/University.skate`, `--physical-skater`, `--game-data "G:/Skate 3 recomp/data/big"`, and `--audio-volume 1.0`; runtime also reads retail `data/audio/audiofiles.big`, `MixMapSK8.mxb`, and locally prepared `private/game-audio/*`. The older renderer tree has a 6 KB deck-viewer main.cpp versus this checkout's 632 KB main.cpp and lacks the current audio headers. `C:/Users/frdri/Documents/Codex/2026-11-01/rwe/TEST_OLLIE_AUDIO.cmd` now selects the active `skate3_deck_viewer.exe`. Rebuild and verify that target after future audio source edits; do not treat Release as editable source or bundle retail assets.

Verification of that mapping: a hidden launch of the 10:13 executable loaded University and reported BOARD_AUDIO, AEMS_ROLLING, COLLISION_AUDIO and AEMS_TRICKS ready at volume 1.0. It was manually stopped after startup; this was not a completed scripted audio route. A same-target CMake rebuild was attempted but remained in `Checking File Globs` without reaching compilation and was stopped; no new C++ source was changed in this mapping pass.

Latest audio checkpoint (2026-11-02, supersedes older audio notes): User wants all sounds exact, reported all tricks sound like darkcatch and BOTH on-board/pushing and walking feet wrong. Game gain now1.0 per explicit user instruction; user controls Windows loudness. Fixed audio activity to score_packet flags bit24 (not physics DoingTrick), removed whole-air latch; normal Ollie28/kickflip0 vs real darkcatch30 remain distinct, cloth B28 now posts when scoring ends while airborne. Class_Flips bank has zero global reads (tested), so omitted CSI globals are not a tone cause. Restored takeoff roll1111 at Contacts7. Removed unity gain substitutions from Contacts2 pop,6 pushplant,3 touchdown and13 impact; corrected Splice resampler pitch application.

New real shoe audio is integrated: player_footstep_audio.hpp held A/B25-word AEMS plus player_footstep_splice.hpp four surface/step slots per foot, db-selected samples/EQ/gain and OffBoard outputs7/11. Existing walk/jump/apex overlays use OffBoard3/9/10 plus pitch/pan. Main supplies physical velocities/materials, AudibleFootStepStrength, native step/landing conditioners. Push State55 is strength+1 bit25, not every push event; State57 sidebit26 and brake52bit30 resolve correct foot, avoiding lift events as plants. Fresh Release feet_next build passes four full-volume hidden routes: walk/run7 Splice starts peak0.0483335; push+Ollie+kickflip1 start peak0.0114235; darkcatch8 starts peak0.121716; offboardjump13 starts peak0.0481099 with nonzero65/66. All graph diagnostics0, validation0, output_failed0. Owned-data footstep probe passes packet/curve/tail/EQ/all7surface tests, peak0.133105. Research details: research/PLAYER_FOOTSTEP_AUDIO.md. Exact native5.1, environment/shared returns and varying-pitch Splice timing still incomplete; subjective parity not claimed.

Current visible playtest session is exec39874, executable work/audio-focus-build/tools/deck_viewer/Release/skate3_deck_viewer_feet_next.exe, --audio-volume1.0. Prior exec13471 stopped. TEST_OLLIE_AUDIO.cmd in C:/Users/frdri/Documents/Codex/2026-11-01/rwe points to this build. Headless logs work/audio-feet-final-{walk,tricks,darkcatch,jump}.log. No commit/push; preserve all dirty work. Full audio goal remains unfinished; goal tool still reports paused even though user explicitly resumed work in chat.

Latest audio follow-up (2026-11-02): A fresh instrumented Release build and hidden University probes confirm that the dark-catch route posts cloth B ID 28 after the trick and selects a live cloth voice (slot 8); at normal `--audio-volume 0.02`, its dry PCM peak is 9.19e-5. The flip class posts both the kickflip and dark-catch IDs; aggregate event PCM peak is 9.83e-4. Grass headless routing selects AudioSurfaceMap 7 / Class_rolling and emits PCM (peak 9.24e-6), with airborne no-contact now resolving to smooth asphalt instead of forced concrete. These are software-rendered PCM results, not a claim of audible/listening parity. They explain why user listening still matters: the Class_Flips bank's retail Send B route and shared FX return/eEQ are not implemented, and the dark-catch voice is currently dry and quiet. Removed the fake unity fallback from the Ollie Contacts MixMap cue, so the spurious loud Ollie one-shot is gone when Contacts12 is zero. Instrumentation now reports trick MixMap levels, per-voice dry/effect gains, whole-event peaks, and cloth B PCM only after the B post. Separate executable is `work/audio-focus-build/tools/deck_viewer/Release/skate3_deck_viewer.exe`; headless ollie, dark-catch and grass probes exited cleanly with zero Vulkan validation messages. Ready for user listening on that build; keep the sound goal active and continue on the missing B send/return, flip/ollie tone, rolling loudness/texture and full event audit. No commit/push.


Format version: 1
Updated: 2026-11-05
Updated by: Claude (branch skate3-phys: Skate 2 port's Skate 3 physics fixes; earlier Claude / Codex checkpoints preserved below)
Checkpoint: every Skate 3 world incl. the 7 DLC worlds loads and is reachable as in TU3 (Locations, skate.Park, walk-in teleports, challenges); all DLC content catalogued; Edit Skater loads DLC parts and the promo-code items; uncommitted

## Skate 3 physics from the Skate 2 port (Claude, 2026-11-05; branch `skate3-phys`, worktree `..\skate3-phys`, based on c7cec44)

User: the Skate 2 port (0.3.0) has the complete Skate 3 physics, animation and trick scores; assume ours is wrong; check its TU3
addresses; also "offboard to onboard ... is very very buggy". Full write-up: research/SKATE3_PHYS_REPORT.md (every subsystem
checked, what changed and why, what was kept and why, trick-scoring comparison vs driifty's 29d6cc5, regression attribution,
clips); appendix reports research/skate3_phys/*.md. KEY FACT: S2's Skate 3 physics IS the SK8-ENGINE skate-3-rust-engine (our
`skate 3 recomp`, 2e16697, the revision our reference ports came from) plus the friend's fixes, so the work was the S2-vs-R delta
plus our own integration. PORTED (TU3-checked in my IDA copy sk83_tu3-s3phys.i64 unless noted): riding listener NoInput /
ExitGrind / AutoPump intents (825999F0), PlayerInputData Pack/Unpack pad round trip (828E1F98 / 828E2260; replaces the
gesture-only 1/127 FIX 3), foot-IK toe-normal support test (82BEFC80), one-tick trajectory predictor latency (82D68800),
shove channel attributes (INFERRED), off-board marker / location return standing start (S2 host fix; main bailed 500 -> 300 on
the 3rd tick). KEPT OURS: landing quality reset every tick (82DE53F0 resets PhysOut_Animation in Update5_ProcessOutput), the
animation transition pool, the assembly-group world cull (S2's per-part cull made the TU3 run-mount replay bail). RUN MOUNTS:
two TU3 run-mounts after an off-board Go To Marker (tu3-20261031-182128 rows 8434.. / 2300..) now follow TU3's state sequence
within a tick (research/SKATE3_PHYS_REPORT.md section 5; main cannot run them, it bails at the marker return). Trick scoring:
compare-only (parent's instruction), driifty's retail scoring untouched. OPEN: landing-tick reckoning order (N8), respawn
occupants / stance (N1 / N2), Processed880 plane override (N3), OB_* attribute kinds (N4), whether TU3 resets per-part
collision groups at a mount (K5). Build
`skate 3 cpp\build-skate3-phys` (Release, all targets), `run.bat` there. Not merged into main; main's 29d6cc5 merge had not
landed when this branch was built.
UPDATE (later 2026-11-05, user: "when i get to the end of the rail it always stops me"): G7 FIXED. The per-volume world query
box is now TU3 82777E70 (shape + radius swept over the 1/60 step, x1.05; the Skate 2 port's vendor volume_query_bounds; listing
checked) for the board volumes and the skater parts, replacing the HOST box (radius + 0.5 m) whose speculative contacts (points
inside the volume, from triangles up to ~0.6 m away, e.g. a 3 cm piece of a handrail's down-bend) braked every grind 0.3 m before
a handrail's end. Scripted check research/skate3_phys/rail1923_side178.txt (+ spin variants in the report): the old box stalls
or throws the rider off at the end, the new one rides off at ~10 m/s. 37 scripts: 26 same, the rest fewer phantom bumps / a ledge
5-0 that no longer stalls, plus scripted-ollie timing shifts; run mounts and the spread-eagle hand-back unchanged; the nate pop
2 ticks shorter (55, TU3 60): open. New diagnostics: --contact-trace, --grind-manager-trace contact lists, --dump-tris,
--host-volume-box. THEN (user: slides buggy, truck grinds fine) G6 FIXED: the grind reckoning ran a tick late, so a slide
entered with the board across the travel had the air heading on its first tick, the animated board target sat ~90 degrees off
the deck and MaxAngularDeckError (request 3) bailed it; now GrindBoard::apply_reckoning runs it inside the grind Update (first
in 400..405, last in 701, the Skate 2 port's grind/advance.rs); --host-grind-reckoning restores the lag. The user's recording
test-University-20261105-194225: the 1-tick tipslide / boardslide bails now grind 40 / 46 ticks. OPEN: G8 an off-centre 5-0
catches handrail support posts. Scoring 1:1 was split to its own session (branch
skate3-scoring from 29d6cc5, worktree ..\skate3-scoring).

## Marker TV static (Claude, 2026-11-09; branch `marker-static`, worktree `..\skate3-marker-static`, from a6d32ff)

User: "teleport tv static would be cool". The hold on LB + D-pad up drew a blur stand-in; TU3 draws its
`postfx_basictex_fisheye_noisePS` pass (math, constants and SetNoiseParameters 827EDE58 in research/SESSION_MARKER.md, "The noise
pass"). DONE: shader recovered from shaders_final.big (skate3_xenos_translate); ported into the FE blur's last pass
(renderer/shaders/blur.frag, render::ScreenBlur::noise; radius 0 = no blur; scene * (1 - t) + grain * t; PauseMenuHost::marker_noise
= SetNoiseParameters); `.TESTING BUILDS\marker-static.bat` (main checkout, ignored folder). HOST: hash noise in place of the
unidentified `f_noise_texture` (find its name: PostFX init binding tf5), LCG for RandomImpl, fisheye / vignette as identity.
CHECKED (hidden --record run, Easy, University, scratch save copy; script research/private/marker-static/marker_hold.txt: LB + D-pad
down at tick 30, push, LB + D-pad up from 262): MARKER placed tick 31, teleport tick 275 (0.2 s hold); frames 264..272 show the
grain growing over the unblurred scene, 274 / 276 are full static (the teleport tick and the 1.0 ticks after it), 280 is clear at
the marker; the quick menu draws on top. Contact sheet research/private/marker-static/sheet.png (frames 258, 264..276, 280).
Full Release build clean; ctest 162/162 (-j 4). Not merged into main. OPEN: identify `f_noise_texture` (and the mode's fisheye /
vignette constants) to replace the hash stand-in; the hold's own sound, if TU3 has one.
Sounds (left to the `sounds` branch): UpdateSessionMarker 82898FC8 plays only three (GlobalFEPlaySound): place 0xB91C828F,
refused 0xB602918C, teleport 0xD28F7F21. A sound during the hold itself (static hiss) is not in that function (maybe a listener of
cMsgTeleportEffectAmount 0xFAF37902; not traced).

## Marker return / respawn: flashes and the bugged-out skater (Claude, 2026-11-04; uncommitted, commit only when the user asks)

User: "look into spawning in and going back to the marker cause atm its really buggy it like flashes shit on the screen and then
sometimes when teleporting will explode/bug the character out". Research (two Sonnet agents, IDA copies sk83_tu3-respawnfx.i64 /
sk83_tu3-tpreset.i64, dumps research/private/tu3/symbols/respawnfx/ and tpreset/; reports respawn-fx-camera.md and
teleport-tick-reset.md in the side-session notes folder of local_381e03af). Durable write-up: research/SESSION_MARKER.md.
WHAT WAS WRONG (all on the shared teleport route: marker return, bail respawn, Challenge Map Locations, district-travel arrival):
1. Static flicker (HOST bug): the frame loop passed 0 to set_teleport_progress on every frame that ran no physics tick, so at
   uncapped frame rates (most frames run no tick) the blur stand-in flickered on / off while LB + D-pad up was held.
2. Camera sweep (HOST bug): a camera reset updated camera_current but kept camera_previous, so the frames between the teleport
   tick and the next interpolated the camera from the old spot to the new one through the world.
3. One tick of T-pose (port deviation): TU3's TeleportPlayerNow 82DB8998 runs Skeleton::ProcessData on THIS tick's AnimOut and
   UpdateGroundSkateboard 82BDF7C0 with Skeleton+16508 set, so GeneralUpdate 82BDCA38 calls ResetSkeleton 82BE2798 inside the
   teleport input (UpdateHookPositions 82BE1618 returns false while +16508 is set; the graph ran earlier in SimUpdate1 82859E70).
   The port waited for the next tick's graph pose and drew SkaterAssembly::reset's default (arms-out) pose at the new spot for a
   tick, then the presentation interpolated from that pose into the riding pose (the "explode"). RECOVERED, 82DB8D38..8D6C.
4. IsSafeToUseSessionMarker 828977A8 was ported as "not 702" only. TU3 also refuses while State69 (a committed reset) and while
   State59 with PhysOut Skeleton+604 (the Wipeout300 Fill's copy, 82D3EFBC, of wipeoutState+569 = the automatic reset armed by
   ShouldTeleport 82D3E980). RECOVERED.
5. The static stand-in kept half the scene at full strength; TU3 mixes scene and noise by (1 - t, t) (PostFX::SetNoiseParameters
   827EDE58, no smoothing, off on the first tick without a post), so the cut is fully hidden at 1.0. RECOVERED (noise shader
   itself not recovered: postfx_basictex_fisheye_noisePS.fpo INFERRED).
FIX (tools/deck_viewer/main.cpp unless noted): marker_progress persists across tick-less frames; a camera reset sets
camera_previous = camera_current; reset_skater_to_animation (the old deferred block as a lambda) runs in the 702 teleport branch
on this tick's graph output before place_skater (the deferred path stays only for the paused return at startup); marker_step's
safe = !702 && !State69 && !(State59 && Skeleton604) (new wipeout_reset_armed_604 from the 300 Fill); viewer/examples/
pause_menu_host.hpp tint = sqrt(1 - t) (both blur passes multiply by it: scene weight 1 - t). Docs: research/SESSION_MARKER.md,
tools/deck_viewer/session_marker.hpp header, tools/deck_viewer/README.md "Session marker".
NOT CHANGED (follow-ups): the port's teleport input still returns before the physics (TU3 runs that tick's physics in state 100);
the initial spawn is a different TU3 path (cMsgSpawnPlayer -> PlayerUI::ReceiveSpawnMsg 82899670 -> OnCommand case 3 ->
AdjustSpawnPosition 82598428 -> SpawnPlayer 82598748, board root at the ground hit + 0.15 m, state 100, Skeleton::Reload ->
ResetSkeleton; no 702, no +0.1 m, no drop) while the port drops the board from 1 m above the map spawn with the skater in the
bind pose (all 37 scripts start from that drop); the static has no noise pass.
CHECKS: build-vulkan-debug, Release, target skate3_deck_viewer, clean, 0 warnings (the tree includes the other sessions' uncommitted
work). Hidden runs on scratch save copies; "before" = the playtest exe (build-dist, md5 64ce221f, = build-fps 18:25), "after" =
this build. University scripted marker returns (session scratchpad scripts/m*.txt): riding, at an ollie take-off, mid-air
(KnownAir), off board to an off-board mark, riding to an off-board mark, four returns in a row: the skater stays stable (hips
under 4 m/s and within 0.9 m of the deck in the 90 ticks after each). IndustrialSkatePark ride_ollie_kickflip (300 at tick 436):
a return 0.37 s into the bail is allowed and clean in both; a return 4.7 s in (auto reset armed) teleported mid-bail before, and
after it is refused, the auto respawn runs (734) and the return follows on the first safe tick. --record: the marker return
shows no default-pose frame, the scene is fully covered over the cut and the first clear frame has the skater riding at the
mark; the bail respawn cuts from the ragdoll to the posed skater. Live frame loop (SKATE3_HIDDEN_UNCAPPED=1, about 115 fps
hidden, --camera-trace 1): before, 1 presented frame 3 m along the 11 m camera jump; after, none. 37 scripts (--advance-ticks
60), before vs after: all exit 0, 0 graph diagnostics, 36 identical after dropping timing / save lines; surface_water differs
only after its water respawn (the same-tick reset), with the same state sequence and ending. Observation: the stock
wipeout_bad_landing no longer bails on the current tree (200 201 100, no ollie), in the playtest exe too.
NOT RUN: ctest; a visible run with a controller; a TU3 capture of the static. Nothing committed.
PLAYTEST (user: "Package playtest", and to ship the back-face culling with it, 2026-11-04): build-dist _internal exe = this build
(md5 5789efe0..., 21:29; it also carries the uncommitted back-face culling, which has no runtime switch and whose shaders are
compiled in); the previous exe (md5 64ce221f, the 18:25 DLC-fix build) is in this session's scratchpad playtest-before-marker\.
The zip's exe entry replaced with 7-Zip `u` (one entry, md5 checked). Hidden smoke test from build-dist with its own data on scratch
save copies: exit 0, a marker return with the same-tick reset, SHUTDOWN clean, 0 validation messages.
Latest audio checkpoint (2026-11-02): Fixed SFX base-gain × Sound Settings routing; added pause navigation cues and player walk/jump/apex one-shots. The audio audit found broad uncovered systems; the full goal remains active. Added AudioSurfaceMap word 6 parsing for future footstep surface selection (live AEMS footstep class is not yet wired). A bounded hidden OLLIE/Kickflip route exposed a Class_Flips lifecycle mismatch: the graph trick flag cleared before airborne, so the class did not post. C++ now latches primary/secondary trick IDs through air and releases at landing. Fresh Release build work/audio-build/tools/deck_viewer/Release/skate3_deck_viewer_grind_audio.exe passed a 600-tick headless run: AEMS_FLIPS post id 28, 9 Player nodes, selected slot 13, nonzero PCM peak 3.59e-9 at audio-volume 0.0005, clean shutdown and 0 validation messages. User still reports flip sound off and dark-catch flick-out silent. Retail source maps flick-out to cloth B secondary ID 28; current OLLIE test had secondary -1, so darkcatch remains unverified. Updated visible build PID 3192 is open for user listening. Next: verify darkcatch secondary-ID lookup/post/PCM, continue trick DSP calibration and live AEMS footsteps, keep the full audio audit moving. No commit/push.
Latest audio checkpoint (2026-11-01): User-requested main update completed: ff877fb -> fbadc9a (13 commits), all four stash-apply conflicts resolved preserving upstream work and local audio. Safety stash 8c0b2baa594acf5515184e4ff2ac4e52680df8ad retained; all local source edits remain uncommitted/unstaged. Six focused CTests pass. Ambience engine renders native 5-channel PCM into 6-channel device slots with retail loop offsets (Reclaimed _fix intro 321 frames), MixMap gain/pitch/LPF and region/phase transitions. Offline actual-data test passed all 24 beds and four University transitions. Separate merged audio build linked; a hidden gameplay run logged ambience ready and live University region selection plus four FE nav-down sample plays, but ended without output-device shutdown counters, so audible/device playback is not yet confirmed. Visible test build `skate3_deck_viewer_audio_next.exe` is running PID 21172 on University and ready for the user. Optional crossfade bank, shared buses, mode/duck controls and wider gameplay audio remain open.
Updated: 2026-11-01
Updated by: Codex (save files; earlier Claude / Codex checkpoints preserved below)
Checkpoint: every Skate 3 save file reverse engineered and documented; the port reads and writes the real SKATER.P (skater, settings, team, unlocks), every other component typed with a documented hook; committed and pushed in the 2026-11-01 branch merge below

## Uncapped frame rate (Claude, 2026-11-03; pushed at the user's request)

User: "why the game seems to cap its own fps ... only at like 2% on the cpu and 26% gpu" (RTX 4070 Ti SUPER, 2560x1440 at 239 Hz, i7-14700K
28 threads, High performance plan).
CAUSE (code + the user's live playtest process, read only): the deck viewer defaulted to vsync (DebugViewerOptions::vsync = true,
debug_viewer.hpp:75); only `--no-vsync` (main.cpp arg parse) picked MAILBOX / IMMEDIATE (vk_renderer.cpp create_swapchain). The dev launcher
passes `--no-vsync` (Run-Viewer.ps1 "Uncapped render rate in every mode"), the playtest launch.bat does not, so the playtest presented FIFO at
the 239 Hz refresh. Live playtest (build-dist exe, F2 native 2560x1377, paused): title 194-210 fps, process CPU 0.55 cores = 1.95%, main thread
354 ms/s busy (~1.7 ms CPU per frame, idle the rest of the time waiting on vsync), GPU 3D engine 26-27% (perf counter). No sleep, limiter or per-frame
WaitIdle in the gameplay loop; the 60 Hz physics accumulator only decides ticks per frame. Second cost: main.cpp polled XInputGetState on all four
slots every frame. An empty slot costs ~0.2 ms here (scratch bench, both xinput9_1_0 and xinput1_4: 0.54-0.60 ms per frame with one pad,
0.52 ms of it kernel CPU, spikes to 4 ms), about a third of the frame's CPU once uncapped.
FIX: tools/deck_viewer/main.cpp: `options.vsync = false` by default (uncapped; IMMEDIATE since the native A/B below), `--vsync` opts into FIFO, `--no-vsync` still accepted (no-op); empty
XInput slots are re-polled once a second (connected slots every frame, a new pad connects within 1 s). Diagnostics: SKATE3_GPU_TIMING=1 also prints
`FRAME_TIMING` (interval / fps, fence, acquire, present, host ms, present mode; vk_renderer.cpp); SKATE3_HIDDEN_UNCAPPED=1 lifts the hidden-run
33 ms frame cap (debug_viewer.cpp frame()) for measurements. README line updated. Build: build-fps (own dir, SKATE3_* options copied from
build-vulkan-debug), Release, target skate3_deck_viewer, clean.
MEASURED (hidden, University spawn, --window-size 2560,1440, 720p bicubic, --no-controller, SKATE3_HIDDEN_UNCAPPED=1; CPU = process share of
28 threads, GPU = 3D engine perf counter): FIFO 205-226 fps, CPU 5.6-6.4%, GPU 23%, ~1 ms per frame in the frame fence; FIFO_RELAXED the same;
MAILBOX 114-118 fps and IMMEDIATE 115-120 fps, CPU 1.5-1.7%, GPU 14%: vkQueuePresentKHR blocks ~5 ms per frame in both. Host work ~2.0-2.9 ms per
frame in every mode (the CPU ceiling is ~350-450 fps). So in a never-shown window the uncapped modes present at half the 239 Hz refresh, most likely
Windows throttling presents to an invisible window (FIFO is vblank-paced anyway); whether a visible window behaves the same is NOT verified.
37 scripts (exe before the change vs after, same args, fresh scratch profile + career copy per run): all exit 0, 37 SCRIPT_DONE, 0 graph
diagnostics; after dropping timing lines (LOADING / GPU_TIMING / FRAME_TIMING / *_ms) the only difference is CAMERA_CHECK in 36 (wall-clock
presentation phase, as in earlier checks), wallride identical: physics unchanged. Note: SKATE3_GPU_TIMING was set for both sets (prints only).
VISIBLE (the user's own runs via LAUNCH_FPS.cmd, maximised 2560x1377, controller on, MAILBOX; logs private/fps-logs/2026-11-03_*.log):
the hidden-window throttle does not apply (present call ~0.2 ms). 3 images: 356-369 fps average, median 384; F2 native 290-370 fps with the
GPU 3D engine at only 44-53% while the CPU waited 0.4-1.9 ms per frame in the frame fence. Cause: image_available gates the whole command buffer
(present_stage = COLOR_ATTACHMENT_OUTPUT for bicubic, ALL_TRANSFER for the native copy, both used by the scene), so a frame's scene waits for a free
swapchain image while the compositor holds the others. Fix: uncapped modes request minImageCount + 2 images (4 here; FIFO keeps + 1;
SKATE3_SWAPCHAIN_IMAGES=N overrides). 4 images: 720p fence wait 0.37 -> 0.03 ms, 436-467 fps; whole run 362 fps average, median 393; native
283-414 fps, GPU 3D 27-56%, CPU 2.3-2.9% (0.63-0.82 cores), fence still 0.3-1.3 ms at native (stall not fully gone).
LIMIT NOW: one main thread does host work (~1.3-1.8 ms: physics ticks, animation, skinning, UI) + command recording (~0.65 ms) per frame; the GPU's
real work is ~1-1.5 ms at native. Task Manager's CPU % averages 28 logical processors (one busy thread = 3.6%), hence the low figure. Using more of the
GPU needs less main-thread time per frame or work split across threads (render thread / parallel skinning and animation).
TOOLS: LAUNCH_FPS.cmd + scripts/Launch-Fps.ps1 (newest of build-fps / build-vulkan-debug, uncapped, SKATE3_GPU_TIMING, fresh copy of the save under
private/fps-test, log to private/fps-logs) and scripts/Summarize-FrameTiming.ps1 (fps, waits, GPU span, limit; `-Log a.log, b.log` compares).
NATIVE A/B (visible, same spawn, --no-controller, F2 native, 20000 frames each, SKATE3_PRESENT_MODE / SKATE3_SWAPCHAIN_IMAGES): MAILBOX 4 images
332 fps (fence 0.87 ms, GPU 3D 49%), MAILBOX 6 334 (0.86, 48%), IMMEDIATE 4 346 (0.84, 48%), IMMEDIATE 6 333 (0.74, 45%): image count beyond 4 and
the present mode do not remove the remaining native stall. User: keep IMMEDIATE, leave the rest ("well optimize the game to run cross threaded
later"). So the uncapped default is now IMMEDIATE, else MAILBOX (vk_renderer.cpp create_swapchain); hidden check: default prints `mode immediate
images 4`, `--vsync` prints `mode fifo images 3`. Cross-threading the frame is the side session "Cut and spread the deck viewer's per-frame CPU
work" (local_2d0db008, build dir build-mt); paused by the user, notes in its side-session folder (main-thread-threading/HANDOVER.md).
PLAYTEST: another session put build-vulkan-debug's 20:11 exe (uncapped MAILBOX, XInput fix) into build-dist at 20:34 and rebuilt the zip at 20:40;
the build-fps 21:08 exe (same tree + IMMEDIATE + 4 images) replaced it at 21:34 (exe + the zip's exe entry via 7-Zip `u`; zip 4717 entries,
2.42 GB); hidden smoke test from build-dist with its own data on scratch save copies: exit 0, mode immediate images 4, SHUTDOWN clean, 0 graph
diagnostics, 0 validation messages. The previous exe is kept in the session scratchpad (playtest-exe-before-fps).
DONE 2026-11-04 (was the user's backface-culling TODO): see "Back-face culling (Claude, 2026-11-04)" below. Frustum culling is still not done:
the whole district is still drawn every frame.
NOT DONE: the 37-script check predates the image-count and IMMEDIATE changes (both presentation only); no ctest run in build-fps; the 3-vs-4 image
gain is from uncontrolled runs (different scenes).

## Back-face culling (Claude, 2026-11-04; side session of the uncapped-fps work; uncommitted, commit only when the user asks)

User TODO (2026-11-03): add back-face culling as in TU3, nothing visibly disappearing. Evidence in research/CULLING.md (IDA copy
research/private/tu3/symbols/sk83_tu3-cull.i64, dumps and parser in .../symbols/cull/).
- RECOVERED: TU3's cull mode is per effect / technique / pass, never per material. Each effect's generated SetTechnique (87 of them,
  82CAA0F8..82CF4F58; technique key = FNV-1 of the name) points pass+96 at one of five RasterizerStates built in 82CF5A10. The pass apply
  82CA5C60 sets it (Device::SetState 82A7BB98 writes the Xenos PA_SU_SC_MODE_CNTL cull bits). The scene loop 827FAF50 and the CSM caster loop
  827FC8E8 have no override. `default` technique: every environment / decal / glass / water / terrain / sky / incandescent effect culls (raw 5),
  and so do all character effects. tree, treeanimate, vertexanimate, trafficlight, park alpha test and dynamic-object alpha test draw
  two-sided. **environmentsimple.alphatest (fences, grilles, some DLC leaf cards) culls in TU3.** Hair passes: raw 6, 5, 5. `shadow`
  technique: raw 6. Attribulator material -> effect -> cull: research/private/tu3/symbols/cull/material_cull.tsv.
- INFERRED mapping, confirmed on data: raw 5 = VK_CULL_MODE_BACK_BIT, raw 6 = FRONT, under make_pipeline's CCW front face and Y-flipped
  projection. Scratch check over 7 maps: 99.6-100% of the newly culled triangles wind CCW around their normals. The shadow atlas keeps TU3's
  orientation (shadows.hpp negates clip y), so the shadow technique is FRONT.
- CODE:
  - renderer/include/skate3/render/visual_map.hpp: `visual_material_flags::culls_back` (bit 10), `retail_material_culls_back`, `CullRun`,
    `cull_runs`.
  - renderer/src/visual_map.cpp: the flag comes from the Attribulator name for map materials, and from "Retail_<slot>" non-hair names
    for the skater / board. Living-world bundles stay unculled (recipe type -> collection not recovered). The map's opaque triangles are
    grouped culled-first, then two-sided, each in source order (2 draws).
  - renderer/src/vk_renderer.cpp:
    - The opaque map pipeline uses VK_DYNAMIC_STATE_CULL_MODE, and the map, actor and board opaque ranges draw as cull runs.
    - The shadow caster pipeline uses FRONT (it was NONE).
    - The hair passes are unchanged; TU3's third hair pass is not drawn.
  - renderer/shaders/map.frag: the sorted blend draw stays unculled, and back faces of culls_back materials are discarded (the same image).
    This replaces the glass-only rule keyed on the Rust-inferred render flag 4.
  - Test test_tu3_cull_state in tests/rendering/rendering_tests.cpp.
  - Docs: ATTRIBULATOR_MATERIALS.md cull row, COORDINATES.md winding row, GLASS.md, PROJECT_MEMORY.md.
- BUILD: own dir build-cull (build-vulkan-debug's SKATE3_* options, Vulkan SDK 1.4.363.0, VS 17 2022 x64), Release, skate3_deck_viewer +
  skate3_rendering_tests: clean, no warnings; skate3_rendering_tests PASS 1056. Not run: full ctest. Compared exes: before 19:34 (tree as
  found), after 20:16 (= this change). Another session's later tools/deck_viewer/main.cpp / session_marker edits (20:50+) are in neither.
- SCREENSHOTS (hidden, --no-controller, scratch profile/career copies; `--advance-ticks 180 --start-paused --standard-camera --frames 150`,
  which is bit-exact run to run; 150 frames, since 5 still shows the loading screen):
  - Views: University, DownTown, MegaPark (Stadium), Industrial, SanitariumDLC, DLC_DW_MegaCompund, each from the spawn and with
    --spawn-yaw 180.
  - Before vs after differs in 0-0.18% of pixels.
  - Changes: single-pixel silhouette edges, a few small one-sided pieces seen from behind (an Industrial roof overhang, a speck in a
    DW pool), and in SanitariumDLC ~1,250 px of `environmentsimple.alphatest` leaf cards on the 0xD422B0ED19E28129 trees, seen from
    behind.
  - Those cards have no reversed twin triangles in any map, while other materials keep theirs, so TU3's data is single-sided there and
    TU3 hides them from behind too. This is the one visible disappearance.
  - Skater, board and their shadows are pixel-identical in every view, so the shadow FRONT cull changed nothing visible here.
  - Images: private/culling-2026-11-04/ (before/, after/, diff-strips/, crops/).
- GPU TIME (hidden, 720p internal in a 2560x1440 window, paused view, SKATE3_GPU_TIMING=1, SKATE3_SWAPCHAIN_IMAGES=8, before/after interleaved;
  GPU_TIMING frame_ms median, ms):

  | World | Before | After |
  |---|---|---|
  | University | 4.71 / 4.51 | 3.16 / 3.16 |
  | DownTown | 4.65 / 4.58 / 4.79 | 3.76 / 2.95 / 2.92 |
  | SanitariumDLC | 4.22 / 3.45 | 1.82 / 2.40 |
  | MegaPark | 2.40 / 0.66 | 0.50 / 0.42 |

  Caveats:
  - Without SKATE3_SWAPCHAIN_IMAGES=8, hidden frame_ms includes the wait for a swapchain image.
  - GPU clocks drift between hidden runs (MegaPark before: 2.40 vs 0.66 ms), so only adjacent A/B pairs compare. Absolute numbers are
    not visible-window costs.
  - An earlier per-material-run version (1,701 draws in University) cost ~0.05-0.1 ms of CPU recording; grouping the map removed that.
    CPU draw-minus-waits in University is now 0.88 / 0.81 ms after vs 0.89 / 0.83 before.
  - The user's visible check is LAUNCH_FPS.cmd (not run here).
- REGRESSION: 37 scripts (tools/deck_viewer/scripts, hidden, --no-controller, University, fresh scratch profile + career copy per run). Before exe vs
  after exe: all exit 0, 37/37 SCRIPT_DONE, 0 validation messages. All 37 are identical after dropping timing lines and CAMERA_CHECK and
  masking SHUTDOWN's wall-clock `presented=` count. Physics unchanged.
- DECISION (user, 2026-11-04: "Keep TU3 culling"): environmentsimple.alphatest stays culled as in TU3, so its single-sided cards (some
  SanitariumDLC leaves, fences, grilles) are not drawn from behind. Do not add a host two-sided exception.
- FIXES THE COINCIDENT TWIN BUG (dlc-lightmap-half.md in local_58122b89's notes; detector research/private/tu3/symbols/dlclm/twins.py):
  - The bug: closed slabs and cards carry a second, opposite-facing copy of the same triangles with its own dark lightmap bake. With
    culling off, reverse-Z GREATER_OR_EQUAL let the later copy win the coplanar tie. TU3's environment and tree depth states (8307DDA0,
    8307DDA8) are D3DCMP_LESSEQUAL, which is the same tie rule, so culling is what hides the underside (RECOVERED, 82CF5A10).
  - Hawaiian Dream plaza (`--world dlc_dw_megacompound --spawn 66.5,6,44 --spawn-ground --spawn-yaw 0`, materials 604 decal_tileable and
    625 environment.default, both culled): the big black area around the mosaic disc is now lit sandstone with soft planter shadows,
    like the RPCS3 reference (f3853dc8 session images\3.webp).
  - MegaPark: the hanging jersey banners (materials 82 / 33 / 22, environment.default) showed their dark backs and now show the lit
    "00" / "40" / "13" fronts.
  - AGPark's dark twins (materials 332 / 326) are tree.default, which TU3 draws two-sided, so culling rightly leaves them. Which copy wins
    there depends on TU3's sort-key draw order, which the port does not reproduce: open.
  - DownTownSkateParkNightDLC (168, glass) and Zen (1): my framings changed only 1-2 px, so I can't confirm or rule out a fix there.
  - Images: private/culling-2026-11-04/twins/ (before/, after/, strips/); script spots.ps1 in the session scratchpad.
- OPEN:
  - AGPark's tree.default twins (see above).
  - The living-world bundles' cull states.
  - model_default (no collection; unculled).
  - TU3's third hair pass.
  - Frustum culling.
  - The playtest in build-dist has this since 2026-11-04 21:29: it shipped with the marker / respawn fixes at the user's request
    (see "Marker return / respawn" above).

## DLC world bugs (user report 2026-11-03, worked 2026-11-04; Claude; uncommitted, commit only when the user asks)

User's list (2026-11-03): night sky missing, park assets clip (note only: the full park editor is planned), water, a big shadow on Danny Way's
Hawaiian Dream, foliage missing lighting, "the text literally saying teleport isnt there sometimes" (Maloof NYC 2010 immune). Research by four
Sonnet agents (reports in the side-session notes folder of local_58122b89: dlc-sky.md, dlc-foliage-water.md, dlc-hawaiian-shadow.md,
dlc-teleports.md; IDA copies sk83_tu3-dlc{sky,mat,shadow,tele}.i64, dumps research/private/tu3/symbols/dlc{sky,mat,shadow,tele}/). Build: build-fps.
- NIGHT SKY (fixed, data): the three missing render locations are missing in retail too (TU3 falls back to `default`, as the port does); the
  night is the world record's own sky model (After Dark DIST_skyboxnightdlc, Downtown Night DIST_skyboxnightcreate; Back Lot the day DIST_skybox).
  New private/retail-sky/{SanitariumDLC,DownTownSkateParkNightDLC,BackLotParkDLC}.s3skater from new tools/prepare_dlc_skies.py (the batch
  sky export with TU3's fallback) + tools/prepare_retail_sky.py. research/WORLDS.md section 1. Not fixed: the skater is lit as by day there
  (TU3 lights dynamic objects from baked world probes, INFERRED; the port reads no `*.irradiance`).
- FOLIAGE (fixed, code): g_ViewDotLight had y / z swapped (port (x, 0.4, 0.02), TU3 writer 828012D0 stores (x, 0.02, 0.4, 0) at +0xF0,
  828018B8..C8 RECOVERED); tree_defaultPS floors lightmap^2 at c0.y, so trees in baked shade were flat (After Dark's whole canopy). Only the two
  tree programs read it; every world's trees in shade get darker, lit ones unchanged. viewer/src/retail_world.{hpp,cpp} (view_y / view_z),
  debug_viewer.cpp, docs/rendering/SKY_POSTFX.md.
- WATER (fixed, code + generated): `water.alpha` / `flowingalpha` (effects wateralpha / flowingwateralpha) had no native program -> flat
  diagnostic fill (Hawaiian Dream pools, DownTown's 35). Added both programs (tools/generate_world_shader.py; src/generated/world_native.*
  regenerated from the park bundle + the two verified programs: 0 lines removed, 20 exact roundtrips; old pair in the session scratchpad
  generated-backup\), selected like water (retail_world.cpp), alpha_mode 2 (blend, INFERRED). DW 925 -> 939 native materials, DownTown
  13058 -> 13093. Pools now animated but dark (dark pool interior); not checked against a TU3 capture. docs/rendering/WORLD_MATERIALS.md.
- TELEPORT TEXT (fixed, code): the Locations details pane's "Teleport" option needs `can_travel`; WorldDirectory searched only the current map's
  folder + private/maps, so from inside a DLC world every base-world row had none (Maloof NYC's row is a DLC map: always found). main.cpp now
  keeps every map folder the run loaded from (FreePlaySession::map_dirs) and the installed maps beside --anim-assets. Hidden test (Zen, the
  user's playtest save copy, Locations > Downtown > Aletown): before no "Teleport", after "Teleport" + A Select.
- DLC CHALLENGES ON A SAVE (fixed, code; found with the above): restoring a saved career replaced the career start, so DLC challenges (Danny Way's
  4 walk-in teleports included) never appeared with the user's save. MissionHost::restore_career re-applies the DLC part (TU3 re-activates unfired
  persistent actions at load, 827CEA60; INFERRED mapping): user save 7 -> 17 available (log CAREER_DLC_START); the 5 dwgh ones belong to the
  unloadable Greatest Hits world. Side effect: that career change writes the profile once (save icon), as any career change does.
- HAWAIIAN DREAM SHADOW (FIXED by back-face culling, "Back-face culling" section above, session local_2d120a6c, build-cull; verified
  2026-11-04 on its before/after strip private/culling-2026-11-04/twins/strips/DW-plaza-wide-0_0.png: the black area is lit sandstone; also
  fixes MegaPark's banners; AGPark's twins are tree.default, two-sided in TU3, still open; not in the playtest yet): the user's RPCS3 shot shows the plaza floor around the mosaic disc lit; the port draws it black. Material 604
  (`decalenvironment_tileable`) holds 84 downward-facing triangles exactly coincident with 84 of its upward ones: the slab's underside, with
  its own legitimately dark lightmap chart (the right half of the lens island on page 0x351b97b1a26729a3). They come later in the index buffer,
  so with VK_CULL_MODE_NONE and reverse-Z GREATER_OR_EQUAL the underside wins the coplanar tie (RECOVERED from the data; the texture, its decode
  and the material binding are correct). Winding agrees with the vertex normals on all 390 triangles. The same coincident pairs show in AGPark
  (~480 m2), DownTownSkateParkNightDLC, MegaPark, Zen (detector research/private/tu3/symbols/dlclm/twins.py; report dlc-lightmap-half.md in the
  local_58122b89 notes folder). Repro: `--world dlc_dw_megacompound --spawn 66.5,6,44 --spawn-ground --spawn-yaw 0`.
- New diagnostic: `--map-view lit|albedo|lightmap|material|decal` (deck viewer README).
- CHECKS (build-fps Release, target skate3_deck_viewer, clean; hidden runs, scratch save copies): all 7 DLC worlds load and shut down clean
  (before / after screenshots in the session scratchpad shots-before\, shots-sky\, trees\, dwdisc\, dwpool\, downtown\); 37 scripts, last
  night's playtest exe (21:08) vs this build: all exit 0, 37 SCRIPT_DONE, 0 graph diagnostics; after dropping timing / save lines 35 differ
  only in CAMERA_CHECK and 2 are identical: physics unchanged. Not run: ctest; a visible check.
- PLAYTEST (updated at the user's request): build-dist _internal exe = this build (18:25, hash 824661B8D69C; the previous 21:08 exe is in
  the session scratchpad playtest-before-dlcfix\) + the three night skies in _internal/private/retail-sky; the zip's exe entry replaced and
  the three skies added with 7-Zip `u` (4717 -> 4720 entries). Hidden smoke tests from build-dist with its own data on scratch copies of
  game_data/profile: University start and After Dark exit 0, clean shutdown, CAREER_DLC_START 10, night sky on.

## All Skate 3 worlds + DLC, DLC content, Edit Skater DLC (Claude, 2026-11-03; uncommitted, commit only when the user asks)

User (2026-11-02): "add all of the skate 3 maps now so we can go anywhere in the game include dlc too"; then "make all dlc content at least
decoded and make edit skater stuff get loaded", and the Dr Pepper can / two glasses ("winwakers") / robot glasses "should always be loaded
and not require a code". Durable spec: research/WORLDS.md (worlds + travel), research/DLC_CONTENT.md (every DLC file), research/PARK_TEMPLATES.md
(.park layouts), research/CREATE_A_SKATER.md (CAS DLC + code-gated items). Agent reports with decompiles / tables: side-session notes folder
`C:\Users\manni\AppData\Local\Claude-Data\claude_pzs8sxrjxfjjc\side-session-notes\local_381e03af-10c3-4dc7-b4ea-e5e64eddfb39\`
(maps-world-inventory.md, maps-pipeline.md, maps-tu3-travel.md incl. "Follow-ups 2026-11-03", dlc-frames.md, dlc-content.md,
dlc-cas-inventory.md, cas-dlc.md, park-templates.md). IDA copies kept: research/private/tu3/symbols/sk83_tu3-worlds.i64, sk83_tu3-casdlc.i64.

WORLDS (17; RECOVERED from the `world` collections of db.big + each DLC pack's db): base University, DownTown, Industrial, SkateSchool,
MaloofMoneyCup, BlackBoxPark, StartPark, MegaPark, DownTownSkatePark, IndustrialSkatePark; DLC MaloofMoneyCupDLC, AGPark, Zen, SanitariumDLC,
BackLotParkDLC, DownTownSkateParkNightDLC, DLC_DW_MegaCompund. Base maps = the recomp install's maps/; DLC maps = private/maps/<World>.skate
(reference converter convert_map, read only, each DLC .big hard-linked as world<Stream>.big; script in the session scratchpad
dlcconv/convert_dlc_maps.py; see WORLDS.md section 3). Unloadable: dist_dannywaydlc, dist_test_dmo, dlc_rob_fantasy_plaza (no stream).
TRAVEL (RECOVERED in TU3, maps-tu3-travel.md; port in tools/deck_viewer/main.cpp "==== worlds ====", viewer/examples/mission_host.hpp,
viewer/examples/world_directory.hpp):
- Challenge Map > Locations: 11 groups in retail order (Downtown, Industrial, University, skate.School, skate.Park, Maloof, Black Box, Maloof NYC,
  Danny Way, Sanatorium, Art Gallery); skate.Park = the retail filter IsSkatePark && AllowInSkateParksTab (8 rows incl. Zen / Back Lot / DT Night
  Full) at each park's start locator; a park entered as a variant (park:<world>, --world) loads its .park template layout. Cross-world rows
  reload the destination; on arrival (and for same-world rows) the session marker's Actor::Teleport route runs: AdjustSpawnPosition ray,
  profile stance, Teleporting 702 with onboard 0 -> the skater arrives standing off the board, facing the locator (TU3 FillPhysOut State8 500).
- Walk-in teleports (`teleports` challenges, 20 incl. Danny Way's 4): the TeleporterTrigger volume shows the original sign-up HUD, D-pad Up
  travels to TeleportExitLocation (cross-world reload grounded at the exit locator, on board; same world in place). The Lua yes/no popup is
  not ported (D-pad Up travels at once). Career-gated as in TU3 (a fresh career has only the skate.School ones).
- Challenge rows in any world ("Go there" travels); the bundle has every world's challenges incl. 95 DLC ones (535 total, 25 Own the Spots).
- Render location from the world (missing collection -> default, as TU3 sub_827950A8); park crossbar mode from IsSkatePark; a park loaded
  without a destination starts on the ground at its start locator, a DLC world at its own Locations entry.
DATA (all ignored private/; regeneration in tools/mission_data/README.md "Every world and the DLC packs"):
- private/missions/University.s3mission = `prepare_district.py --all-worlds` (S3MIS009: + teleport exits; DLC rows, DLC starting graphs
  (INFERRED: entered on mount), ChallengeType 9 = Own the Spot) and private/missions/worlds.tsv (the world table). Old S3MIS008 copy in the
  session scratchpad old-bundle/.
- private/mission-data/dlc/<package>/ (tools/mission_data/export_dlc.py + tools/dlc/export_dlc_missions.py); private/dlc/ (tools/dlc/catalog_dlc.py:
  4939 DLC files catalogued, 3752 decoded, STFS = Xenia byte-identical).
- Skies private/retail-sky/ for 14 worlds (base from the install's native-skies, 4 DLC from `skate 3 map file/work/authored_skies`); frames
  private/<World>.s3frames for all 17 (skate3_world_frames, DLC through the new WorldArchive(WorldStreamLocation) / --archive --stream);
  living world: DownTown + Industrial complete, AI skater lines for AGPark / DLC_DW_MegaCompund / MaloofMoneyCupDLC / SanitariumDLC
  (arena_streams.load_sim_assets(stream=), aipath_data.py --archive --stream; base output byte-identical). No other world has living-world data.
- private/parks/templates/*.layout from tools/park/export_park_templates.py (research/PARK_TEMPLATES.md).
EDIT SKATER (agent; cas-dlc.md): TU3 loads the newest cas_db*.recipe across base + DLC bigs (sub_8257F9B8; packs ship cumulative _010/_012/
_015) and hides parts whose DlcID has no installed db (GetParts 0x825368A8). The port does the same (assets/src/cas_sources.cpp; DLC packs
from game_data/dlc, the Xenia folder, --dlc-dir or SKATE3_DLC_DIR): DLC parts list, preview, rebuild the recipe and load from a save.
PORT POLICY (assets/include/skate3/assets/cas_unlock_policy.hpp): the four CAS `code_unlocks` count as granted: Dr Pepper Cans hat + Dr Pepper
tees (cac_promo_drpepper1), Window Shades (= "winwakers", glasses_kanye) + Robot shades + 12 EA fitted caps + Kensington socks + Planet Earth
deck (cac_promo_ps3_invite), the Emerica / etnies promo shoes. Not retail behaviour (retail needs the online code flows).
CHECKS (build-vulkan-debug, Release, full build of every target, 2026-11-03):
- ctest 137/139 (full suite, -j 6): only the pre-existing anim_input_rust_parity / anim_graph_parity_replay fail. mission_map_catalog now
  takes its group / spot counts from the catalog (11 Locations groups, 24 spots, DLC openings allowed beside ftl_univ_02 + tut_sksc_01).
- Hidden runs (scratch save copies, --career-progress-save scratch): every world loaded directly with ride_ollie_kickflip.txt: 17/17 load with
  their world record, frames sidecar and (14) sky; all ride / ollie / land (IndustrialSkatePark's script ends in a wipeout into an obstacle
  from its start spot). Locations travel University -> Downtown, Industrial, skate.School, Maloof, Black Box, Maloof NYC, DW, Sanatorium, Art
  Gallery, Back Lot / DT Night / Stadium (skate.Park), screenshots inspected; walk-in teleport University -> Stadium (copy of the user's avcid
  save, 229 completed) loads dist_megapark_full with its 450-object template and the "Leave Stadium skate.Park" sign-up; skate.School
  "Back to the top" in place.
- 37 scripts (--hidden, install University.skate): baseline exe (2026-11-02 20:30) + old S3MIS008 bundle vs this build + the all-worlds
  bundle: 37/37 identical apart from new log lines (CAS_SOURCES / CAS_PARTS / NATIVE_PARK / the mission status text), 0 graph diagnostics.
  Final combined exe (with the park shading and the fps-cap session's uncapped default): 36/37 identical, ride_ollie_kickflip's SCRIPT_DONE
  identical and only its FOOT_IK footer counts one more presented tick (535 vs 534: the uncapped last frame).
SKATE.PARK PIECES (agents; park-templates.md, park-tint.md, research/PARK_TEMPLATES.md): .park = the SPARK park block (sub_82512C00);
pieces carry a quaternion (park_piece_rotation) and an RGB tint (i_tint_colour, tag 1 = white); they run environmentpark{decal,diffuse,
alphatest}_defaultPS with TheProjectedLightMapManager's per-park lightmap (sub_8280FDC0) and the CSM term; ported in retail_world.cpp /
map.frag / generate_world_shader.py (bank 64 -> 96 words; University unchanged). Merged objects no longer invalidate the .s3frames sidecar
(SkateMap::unmerged_geometry). merge_skate_object drops zero-area triangles (Zen Full crashed). 143 DLC park objects converted
(convert_park_objects.py --archive). Not ported: the black-tint palette substitution, DMO / water park pieces, the `_night` material swap.
PLAYTEST (2026-11-03): build-dist/Skate3Native-playtest rebuilt (exe = build-vulkan-debug 20:34; _internal/private: maps/ (7 DLC), retail-sky/,
*.s3frames, livingworld DownTown/Industrial/DLC aipaths, missions v9 + worlds.tsv, parks/templates + objects, game-data/dlc (the 9 DLC packs,
for Edit Skater; cas_sources.cpp also looks there)); README / HOW_TO_ADD_GAME_DATA updated (testers now need every maps/*.skate of their
recomp install). Zip via tools/make_playtest_zip.py: about 2.4 GB. Smoke test from C:\s3pt (outside M:, game_data\installations
junctioned to the recomp data): DLC packs found, 501 DLC parts, Locations -> Maloof NYC with the off-board arrival, 0 validation messages;
the junction was removed and the folder moved to the scratchpad. The previous playtest exe is in the scratchpad playtest-backup/. The
dev copy's game_data now also holds the other 9 base maps (copied from the recomp install, not zipped).
GAPS: three DLC render locations (sanitarium, backlotpark, downtownpark_night) are defined in no database -> default lighting (TU3 does the
same per sub_827950A8, but those parks were evidently meant to look different); no authored sky for SanitariumDLC / BackLotParkDLC /
DownTownSkateParkNightDLC; DLC world map icons; the teleport yes/no popup and the teleport HUD's own text (the signup HUD says "Sign up");
DLC CAS unlock gates other than the policy (the port's Locked filter shows everything); a public build still needs the derived maps.

## Six minor bugs (Claude, 2026-11-02; uncommitted; playtest + zip rebuilt)

Research by Sonnet subagents in IDA copies (dumps in research/private/tu3/symbols/{cas-board,switchcam,mapicon,autopush}/).
- EDIT SKATER BOARD: replace_character (viewer/src/debug_viewer.cpp) now attaches the build's Retail_SkateBoard / Truck /
  Wheel banks to the board copy (they went to the skater only, so the board kept its load-time banks). The clean / worn
  twins were already right (CorrectSkateboard 0x82540E20: GetDisplayOnlyPart / GetInGamePart; trucks have one version).
  Not checked in a scripted run (scripting Edit Skater from a cold start was not worked out); a failed attach keeps the board.
- FACE PRESETS wrap both ways (ReceiveInput 0x825FD3BC..5E0). NOSE: a mesh target takes the weight of its blend channel
  (cac_morph_params +4 Hash_0D38: CASMorphParams::Init 0x8253CA60, Morph_VMX 0x82794218); sliders keep the zone (+8).
  Only nose length / height differ (crossed), so profile_text emits morphs.<target> = record[channel].
- SWITCH CAMERA: CameraMan::PreUpdate 82DFEC10 mirrored = Subject+669 (SkaterAnim bit 30 = packet.mirrored) !=
  Subject+661 (IsRidingFakie); the rig already had the trackers, main.cpp fed a constant. CameraSubject now has
  mirrored_stance / riding_fakie; --camera-goofy is the no-graph fallback (natural stance).
- EASY AUTO PUSH: Ground Fill 82D3A50C..548 byte 58 = physics_mode AutoPushEnabled (Easy 1) && Processed2652 < physics_push
  +0 (8 m/s) -> PhysicalPublication::auto_push_58 -> PushPreferences (the intentions.cpp trigger: stick > 0.8 within 0.6 rad
  of forward, foot from the mirrored stance). Hidden test: holding the stick forward pushes to ~8.5 m/s and repeats.
- MAP ICONS: the challenge map has no player icon; it draws each row's icon at its locator (sub_8264A2A0) and the cursor ring
  at the highlighted row (RefreshMapIcons 82649CD8, SetState 110). World -> map: sub_8268DB68 with the world's tMapInfo and
  Vector2 (private/mission-data/world-mapinfo.tsv, now in the team pack list). MapRenderComponent hook in apt_renderer.cpp,
  ChallengeMapScreen::map_icons / refresh_map_cursor, MissionHost::map_offset. Challenge rows get the cursor only.
- CHECKS: 37 scripts vs the previous exe under the same profile: 36 identical; offboard_air_mount pushes after landing
  (auto push, stick held). ctest: anim_graph_parity_replay (wipeout brace, animation-only) and anim_input_rust_parity fail
  without touching their code (pre-existing); the anim_input_research_gesture tests need build-vulkan-debug (moved out).
- SIDE EFFECT: a first Edit Skater test without --profile-dir rewrote the dev private/profile/SKATER.P and private/cas/record.txt
  from the save (no prior copy kept); later runs used scratch copies.

## Branch merge and cleanup (Claude, 2026-11-01; pushed)

User: "pull down all branches merge all and push ... so we only have 1 branch", then clean the builds (keep only build-dist)
and private/. GIT: origin has one branch, `main` (857e3c3). Merged into it: the working tree's uncommitted 2026-11-01 work
(d97c9d4, on top of the Edit Skater snapshot aff10aa), driifty's origin/main ff877fb (new-career first-boot flow, career-progress
sidecar), playtest/current-build-2026-10-28 (recorded with `-s ours`: an earlier state of driifty's menus / missions / district
travel that main carries in later form; its other changes were line endings only), hippy-tu3 (the WIP feet-in-deck-box port
82BF22A0; --host-feet-deck turns it off). Deleted afterwards: origin playtest/current-build-2026-10-28, playtest/edit-skater-2026-10-31,
playtest/pause-menu-plus-main and local hippy-tu3. Local safety refs (not pushed): refs/backup/worktree-2026-11-01 (the working
tree before the merge) and refs/backup/main-before-merge-2026-11-01.
CAREER SAVES after the merge: the SKATER.P career wins; driifty's private/career-progress.s3host sidecar is the fallback (857e3c3).
Note: any viewer run writes that sidecar when it is missing.
CHECKS: full build of every target clean (build-marker, Release); 37 scripts --hidden with the merged exe vs the same exe with
--host-feet-deck: 35 identical, hippy_jump ends at 4.33 vs 4.21 m/s (same states / launches / landings), air_body_spin differed only
in the sidecar log line; all 74 exit 0, 0 graph diagnostics.
CLEANUP (moved, not deleted, to the Claude scratchpad `C:\Users\manni\AppData\Local\Temp\claude\M--Skate-3-Modding-and-saves-Native-build\f3541cb2-70ce-4cdc-a764-a9de815986c2\scratchpad\cleanup-2026-11-01\`):
builds/ = every build-* folder except build-dist (the next build needs a fresh cmake configure; build-dist is untouched) + the
root build-cas-*.log files. private/ (6.3 GB -> 1.7 GB) = sharing/ (old team-setup zips), npcs/pros/ (superseded by pros_f),
npcs/pros_f/{work,library} and livingworld/aiskaters/{work,library} (converter caches), customisation/ (old Python CAS cache),
vbr-all-banks/, videos/, cas/preview/, shader-setup/, tools/ (vgmstream), gesture-test-assets/ (its 28 junctions removed first
with cmd /c rmdir; the recomp install is untouched), board-reference-2026-10-25/, dated backups (CreateSkater.before-decals,
retail-board before-* , retail-sky University-repro) and the 302 loose top-level files no code, script, test or playtest uses
(screenshots, experiment .bin corpora, logs, one-off scripts, dated model variants). Kept: everything the viewer, tests, tools
or playtest read, profile/, cas profile/team/custom, mission-data, hud-data, livingworld inputs, cas/test-reference, stock,
startup-audio, third-party/lua, the vulkan caches and the two user-supplied rpcs3-* images. Two hidden script runs from the
repo after the cleanup play identically to before it. Regenerating npcs work/library or customisation needs the old recomp
pipeline (package-venv python + setup-source).

## Widescreen / any-aspect fix (Claude, 2026-11-01; uncommitted, commit only when the user asks)

User: "adds like a widescreen fix ... when its not a 16/9 res it doesnt squish UI items". Before: parity rendered 1280x720
pillarboxed; native mode filled the window but every APT movie was stretched to the image (the squish).
- TU3 evidence (RECOVERED, partial-symbol DB copy; raw dumps in ignored research/private/tu3/symbols/widescreen/):
  - Camera FOV `sqrt(deg^2/(aspect+1))` is in Iris::CameraMan 82DFEE80; aspect (+0x378) is a hard 16/9 written only by
    CameraMan::Reset 82DFDFA0. Projection SetPerspectiveMatrixRadians 82802B98: vertical FOV, x scale fixed 16/9. The step
    from CameraMan +0x34C into CameraFrame +0xC0 was not traced.
  - XBox2GraphicsMan::Init 8280A200: fIsWideScreen selects 1280x720, else 960x720 (TU3's only other mode). In 4:3:
    - the Apt camera (AptRenderingIntegration 825D3D00) shows stage x 160..1120 at the same scale;
    - main.apt gets SetScreenEdgeOffset("136") (825D95E0), which 48 movies add to / subtract from their edge clips;
    - the post pass crops the scene to the centre (u*0.75+0.125, 827F0EF0);
    - 16:9 video is letterboxed to 960x540 (8263C498).
  - No safe-area code, Stage.align or scaleMode. main.apt k_SafeFrameLeft 96 / Top 54 (7.5%).
- Now (default `--aspect fill`):
  - Render size (render_resolution.hpp `RenderResolution::Aspect`): 720 lines at the window's aspect, even width
    (2560x1080 -> 1706x720, 3440x1440 -> 1720x720, 1920x1200 -> 1152x720, 1024x768 -> 960x720); within 2 px of 16:9 stays
    exactly 1280x720. Presentation fills the window (bars under one source pixel are not drawn). `--aspect pillarbox` =
    old behaviour.
  - 3D: no projection change. Vertical FOV + the image's aspect is Hor+, and narrower than 16:9 crops the sides, as TU3 4:3.
  - UI (apt_renderer `set_apt_screen`, set by DebugViewer each frame and by main.cpp before the first menu host is built):
    each stage keeps the 720-line scale, centred (`render::frame_x_scale`). Untextured full-stage shapes (dimmers) are widened.
    The emitter now draws the root's matrix once a script moves it (HUD movies shift mScreen = their root).
  - Screen_EdgeOffset (was a hard 0 in every host): `apt_hud_edge_offset` = TU3's rule extended,
    (1280 - V)/2 - (96 - 0.075 V) for V = 720*aspect.
    - 0 at 16:9 and 136 at 4:3 (both RECOVERED); -181 on 21:9 (INFERRED).
    - Gameplay HUD hosts use it (trick display, phone list, mission overlay), so those items reach the screen edges.
    - Menus use `apt_screen_edge_offset` = max(0, that): TU3's value below 16:9 and a centred 16:9 layout on wider screens.
      Reason: createskater moves mRotateSkater by -2*offset (its parent is not moved), so a negative offset puts it off-screen.
  - FE blur horizontal UV step and the world cube mip-bias width keep the 720-line scale (unchanged at 16:9).
  - The startup preview's 16:9 FMV is fitted (`render::reference_frame`).
- VERIFIED (build-widescreen Release, skate3_deck_viewer + skate3_rendering_tests):
  - 1047 rendering checks pass (render size, frame scale, fit snap, edge offsets 0 / 136 / -181).
  - 16:9 against the pre-change exe (build-widescreen/baseline, built from the same tree just before) is byte-identical:
    pause menu at 1280x720 and 1920x1080 windows, team screen, Edit Skater, and 182/190 frames of a --record kickflip run.
    The other 8 are loading-screen animation, which also differs between two runs of the baseline.
  - 37 scripts (--hidden, University.s3collision), baseline vs new: identical apart from presented= counts and CAMERA_CHECK,
    which also drift between two baseline runs.
  - Hidden screenshots at 2560x1080, 3440x1440, 1920x1200 and 1024x768 (HUD trick display, pause, Edit Skater; team at 21:9)
    were inspected. The 21:9 HUD sits at the left edge; Edit Skater at 4:3 matches TU3's own script (panel in by 136, rotate
    hint in by 272).
- OPEN:
  - Resizing mid-session re-lays-out the stage scale at once, but movies keep the edge offset they were built with until the
    next load.
  - No borderless-fullscreen toggle exists (a maximised window works).
  - The 32:9 HUD margin (7.5% of the width) is an extrapolation.
  - Textured full-stage backdrops stay 16:9 on wider screens.
- PACKAGED (user: "Package it", 2026-11-01 19:53):
  - build-dist/Skate3Native-playtest/_internal/skate3_deck_viewer.exe = the build-widescreen 19:45 exe (whole working tree
    as of ~19:43, same CMake options as build-upscale). It includes the upscale and CAS work that was in the tree then.
  - tools/deck_viewer/main.cpp changed again at 19:46 (another session); that edit is NOT in this exe.
  - _internal/README.txt has a screen-shape paragraph (`run.bat --aspect pillarbox`).
  - Zip rebuilt with tools/make_playtest_zip.py: 4478 files, 1015 MB.
  - The previous 18:27 exe and 18:41 zip are in this session's scratchpad (playtest-backup/).
  - Smoke test: zip extracted to C:\s3pt (outside M:), game_data\installations junctioned to the recomp data,
    run.bat --hidden at 2560x1080 with the pause menu open. Game data found, the 21:9 pause menu laid out right, clean
    shutdown, 0 validation messages. The junction was then removed and the folder moved to the scratchpad.

## Smooth 720p upscale (Claude, 2026-11-01; uncommitted, commit only when the user asks)

User: the 720p render looks pixely in a bigger or fullscreen window; smooth it. Cause: presentation blitted the 1280x720
internal image into the window with NEAREST whenever the window was larger, which gave uneven 1.25x / 1.5x pixel doubling at the
default 1600x900 window and on the user's 2560x1440 monitor. `Options::smooth_upscale` existed but nothing set it. MSAA was not the issue.
- Now (presentation only, renders still 1280x720, captures unchanged): `VulkanRenderer::Options::upscale` /
  `set_upscale` (`UpscaleFilter` nearest | linear | bicubic, default bicubic). The bicubic path is a Catmull-Rom pass
  `renderer/shaders/present.frag`: nine bilinear taps, clamped to the 2x2 source neighbourhood (no halos), drawn into the
  swapchain image (colour-attachment views, the black bars are a load-op clear). It shares `blur_set_layout` / `blur_layout` (a third
  set from blur_pool); `make_fullscreen_pipeline` is now shared with the FE blur. The pipeline follows the swapchain format and
  falls back to a linear blit when the surface has no colour-attachment usage. Shrinking (fixed mode) stays linear and equal sizes stay a copy.
- Deck viewer: `--upscale nearest|linear|bicubic` (nearest = the old look and the true internal pixels), `--window-size W,H`,
  `--screenshot-window` (saves the presented window image via `Capture::window`, a transfer-source swapchain and BGRA swizzle);
  `SKATE3_GPU_TIMING=1` prints GPU frame / present ms every 120 frames. Documented in tools/deck_viewer/README.md (Controls).
  startup_preview.cpp dropped its `smooth_upscale=true` (the default now applies).
- VERIFIED in a separate build dir `build-upscale` (Release, deck viewer + startup viewer clean; the other sessions' build dirs untouched,
  so their exes still have the old blit until they rebuild): hidden University runs at 2560x1440, 1920x1080, 1600x900, letterboxed
  1920x1200 (bars correct) and 1280x720 (copy path). I checked the crops myself: bicubic is crisper than linear with no stair-steps.
  GPU present cost at 2560x1440 is 0.073 ms (bicubic) vs 0.020 ms (blit), and 0.055 vs 0.013 ms at 1080p, on a 2.0-2.5 ms frame
  (RTX 4070 Ti SUPER). --validation shows 0 messages. Sync validation shows the same single PRESENT_AFTER_WRITE "vkCmdEndRenderPass"
  hazard in both nearest and bicubic. The renderer has no render passes, so it is probably an installed overlay layer. It is pre-existing and not investigated.
  Images: side-session-notes folder `upscale/`.
- PACKAGED (user: "Package it", 2026-11-01 18:41): build-dist/Skate3Native-playtest/_internal/skate3_deck_viewer.exe = the
  build-upscale 18:27 exe (whole working tree as of ~18:20, same CMake options as build-cas); zip rebuilt with
  tools/make_playtest_zip.py (4478 files, 1015 MB). Previous 18:06 exe + 18:07 zip are backed up in this session's scratchpad
  (playtest-backup/). Smoke test: zip extracted to C:\s3pt (short path, outside M:), game_data\installations junctioned to the
  recomp data, launch.bat --hidden at 2560x1440: game data found, bicubic upscale shown, clean shutdown, 0 validation messages.
  The junction link was then removed and the test folder moved to the scratchpad.

## Save files (Claude, 2026-11-01; uncommitted, commit only when the user asks)

User goal (/goal): reverse engineer exactly how all the save files work; make skaters and everything save; for systems the port
lacks, document the format and add empty functions that take the parsed data, documented for the next person.
- Overview + code map + how to continue: `research/SAVE_FORMAT.md`. Specs: `SAVE_PROFILE_AND_CONTAINER.md`,
  `SAVE_SKATER_TEAM_GRAPHICS.md`, `SAVE_CAREER.md`, `SAVE_PHOTOS_REPLAYS_PARKS.md` (RMCDEL answered there), `SAVE_RECIPE_REGEN.md`.
- Code (assets/): `memcard_save` (container, both CRCs: wrapper words without the zero remap, payload word 0 with it),
  `stfs_package`, `profile_save` (skeleton in registry order; `ensure_component` inserts in loader order; the game's loader is
  lock step), `save_components` (21-leaf table + typed codecs for every profile / stats / world / challenge / career leaf, Lua
  SharedVars reader), `save_cac` (5 skater records, lossless) + `cac::record_from_save` / `record_to_save` in create_skater,
  `content_save` (parks / replays / photos read only), `save_hooks` (one documented `on_*` per component, `collect_settings`,
  `read_team` / `collect_team`).
- Wired: Edit Skater reads CAC slot 0 of SKATER.P and Finish writes it (`CasSession::profile`, `save_record`; record.txt stays a
  mirror); at launch `main.cpp launch_player_skater` plays the saved skater (reuses private/cas/custom.s3skater when
  private/cas/profile.txt matches the record, else builds it; `--character` / `--default-skater` opt out, `--hidden` runs keep
  the default skater unless `--saved-skater`); settings applied from
  the save and written when the pause menu closes after a change (difficulty = the physics mode in use); team name / logo / player
  name through TeamData / ProfileData (`TeamManagementScreen::profile`); `apply_content_saves` lists parks / replays / photos.
  NOTE for the new-career/profile setup task below: the profile name, team name and logo now live in SKATER.P
  (`save_hooks::read_team` / `collect_team`, `SaveSettings::difficulty` / `camera_height`); write them there.
- VERIFIED: ctest memcard_save_tests over the user's 345 sample profiles + content folders (byte-exact container and every codec,
  1705 skaters mapped and back unchanged, CasSession Finish round trips, 16 parks / 6 replays / 3 photos); hidden run with a copy
  of the user's avcid Xbox save: every SAVE_HOOK fires, the skater from the save is built and rendered in gameplay
  (scratchpad xbox_skater.png), the save is not rewritten when nothing changed. Side effect: that run wrote avcid's build to
  the dev tree's private/cas/custom.s3skater / custom.native.s3matx / custom.materials.s3matx (the earlier contents are gone;
  the dev tree has no record.txt, so gameplay still uses the default skater and the next Edit Skater Finish overwrites them);
  private/cas/profile.txt (the default-skater seed) was restored from a backup.
- Recipe: Finish rebuilds the CAC recipe (what the game renders) from the parts (`save_cac_recipe.hpp`, ported from the
  SAVE_RECIPE_REGEN.md prototype; 732/732 PS3 sample recipes byte-identical in C++); `CasSession::recipe_db` comes from the live
  skater's cas_db (main.cpp). DLC parts (not in the base createacharacter.big) keep the old recipe.
- Save icon (user request): every profile write shows the game's orange lightning-bolt save icon for >= 2 s (`save_indicator.hpp`,
  the autosave control's save tag; PauseMenuHost::update_save_indicator / render_save_indicator, carried across reloads in
  adopt_loading). Matched to the user's RexGlue capture: centred (autosave root timeline label "central"; SetSavingVisible alone
  plays "corner") and the blue loading wheel hidden while it is up. Playtest zip rebuilt with it (18:07).
- In-app check (hidden, copy of avcid): Team screen -> Edit Skater -> Back Alley Pete's -> Skin -> right, A, B, B, Yes
  (`--menu-input "150:select|100:select,140:down,160:select,200:right,400:select,450:back,490:back,550:select|"`): SKATER.P written
  with the recipe rebuilt, only slot 0 of the CAC leaf changed (recipe, colour ids, Customizations), the other 20 leaves identical,
  the Python prototype regenerates the written recipes identically, SAVE_ICON shown on the exit. (Colour screens take A, not B.)
- Career: the port's missions::CareerProgression (available / completed / pending / fired) now loads from and saves to SKATER.P
  (viewer/examples/career_save.hpp; main.cpp loads it at profile open and writes on change). Verified: avcid's career loads
  (229 completed, 46 available) and is not rewritten; a fresh profile gets the starting career and reloads it; ctest
  career_save_tests (completion -> tier 0, DLC ids kept).
- STARTUP (for whoever builds the first-run flow, NEW_CAREER_PROFILE_SETUP.md / welcome_setup.hpp): use
  `save_hooks::read_startup_profile` / `write_startup_profile` (assets/save_hooks.hpp) for new-profile flag, difficulty, camera
  height, player name, team name and logo, then `PauseMenuHost::profile_save().write()`. Difficulty: main.cpp writes the running
  physics mode on every settings change, so switch the physics mode too.
- PLAYTEST rebuilt 2026-11-01 (build-dist/Skate3Native-playtest.zip, 1015 MB): new exe; _internal/private/mission-data now
  ships missions.csv + progression.json (career names); launch.bat passes --profile-dir "%ROOT%\game_data\profile" (the save
  survives replacing the build); HOW_TO_ADD_GAME_DATA.txt explains the save; make_playtest_zip.py also leaves out
  private/cas/team.txt and _internal/private/profile. Smoke-tested from the package folder: avcid's skater + career load, a
  fresh profile folder is created with the save icon. Previous playtest exe kept in the session scratchpad.
- OPEN: stats / rewards / Lua flags / team photos / world objects / content saves are read and kept, hooks empty by design (no port
  system).
Also updated by: Codex (2026-11-01 centered name entry, same-window playtest and career-save audit)
Current checkpoint (2026-11-01): VIEW_STARTUP.cmd selects skate3_startup_viewer_namefix8.exe, keeps 2% gain and the conditional Topaz FFmpeg path. Only the player/team-name popup text is centered; both typed strings and their titles use measured APT label widths, and the added blue rectangle is removed. All other menu placement and artwork stay authored. Hidden full route confirms Welcome → intro → Coach Frank/Skate 101 → team name/logo → first member/profile name → Play Skate 3; the final playtest now embeds as a child of the existing startup HWND, with a runtime parent/ancestor check, so the setup window stays open. Both team and profile popup captures are centered and clean. Focused career-save CTest passed 1/1; full Release CTest passed 109/109 after building three missing test targets. Fresh route, restored route and career sidecar reload passed with zero Vulkan validation messages; forced termination left the test sidecar hash unchanged. No skate3 test process remains running. Interactive visible focus/resize still needs user playtesting; native profile/container parity, board-sales recovery, a production career-completion caller and full retail gameplay remain open. No commit/push; HEAD and origin/main were at 0b5e024 before these local changes.

## Local audio continuation after main update

Updated by: Codex (2026-11-01 native ambience assets and phase controller)
Current checkpoint (2026-11-01): The active goal remains full C++ game audio. Existing paths include startup/movie/menu audio, rolling grains, pop/ollie, landing impact, touchdown, material pairs, and push-foot plant. The graph resolves `OLLIE` to ID 28 and `KICKFLIP` to ID 0; pop selectors for IDs 33/34 match the reference. Vertical pause-menu option movement uses verified FE cues; horizontal section movement is silent pending a verified retail cue. `Class_Flips` now has a native evaluator and live game-frame wiring, plus the 33 retail samples decoded under ignored `private/game-audio/flip-tricks`. The Release viewer compiles, but this playback path has not been auditioned; mixer DSP and effect routing remain provisional. Other player posters/lifetimes, cloth/lift foley, music, ambience transitions and world audio remain open. Evidence and next steps: `research/SOUND_SYSTEM_CONTINUATION.md`. No audio commit/push. Git worktree access works with the scoped elevated command; main updated to fbadc9a on user request.

## Active goal: complete Skate 3 audio (2026-11-01)

The user has made project-wide sound support the active goal. Implement and verify sound across the C++ game: MixMap/AEMS, player board/feet/trick/contact/collision, menus, music, ambience, and world traffic/pedestrian/NPC/voice paths as their producers become available. Confirmed coverage includes startup movie audio, startup FE one-shots (`sk8_menu.bnk`), the press-start ambience bed, gameplay rolling grains, FE navigation/select cues, per-wheel touchdown voices, general landing impacts and material-gated collision pairs. Both startup and pause-menu FE one-shots use the evaluated retail MixMap Master output. The updated 600-tick University ride produced 451 non-silent rolling blocks, 4 touchdown posts with nonzero Contacts output-3 gains, 3 nonzero general landing impacts, 7 nonzero collision voices total, and clean audio/Vulkan shutdown. Material pairs correctly stayed silent on concrete; a focused metal landing probe produced a general impact and two pair voices from decoded retail samples. Contacts output 13 remains zero during live landings, so the general impact uses a documented provisional Master-gain fallback; output 3 is active in the full runtime despite a zero result in the incomplete standalone golden probe. Collision tuning reads narrow VLT boolean fields correctly. Turn cap/slew and touchdown voice tuning still use provisional/default values because the C++ loaders lack complete per-surface Contact and wheel-tier data. A current archive census found 20 Splice `.bnk` banks; extracted collision sources include Skate_Collisions (1,101), Skate_Metal (430), and HOM_Set_1 (57) mono 48 kHz samples. Other gameplay posters, AEMS, music, ambience transitions, and world audio remain incomplete. Retail sources are in `G:\Skate 3 recomp\data\audio`; detailed behavior references are in the sibling Rust repo. Keep evidence labels and uncertainty explicit. Do not commit/push or touch RPCS3. Current audit and next steps: `research/SOUND_SYSTEM_CONTINUATION.md`.
Audio integration checkpoint (2026-11-01): `viewer/examples/pause_menu_host.hpp` loads the `FrontendSound` bank/player and drains named `FE_SOUND_*` cues from the crossbar and Challenge Map queues. Retail core-menu bytecode specifies `FE_SOUND_CORE_NAV_UP/DOWN` for successful navigation changes and `FE_SOUND_CORE_A_BUTTON` for selection; `assets/src/crossbar_menu.cpp` and `assets/src/challenge_map.cpp` now queue those cues from the native pause-menu paths. Hidden Release runs verified all three records: down used sample 203 (43,520 frames; 13,045 nonzero samples; peak 161), up used sample 202 (42,496 frames; 12,896 nonzero samples; peak 183), and select used sample 206 (12,544 frames; 4,489 nonzero samples; peak 143). Each was submitted through `waveOutWrite`; processes exited 0 with zero Vulkan validation messages. The new `viewer/src/mixmap_format.hpp` parses the retail MixMap file; its CTest verified all 14 sections and record families, including rejection of a truncated header. `viewer/src/mixmap_tables.hpp` provides the reference fixed-point tables. `viewer/src/mixmap_runtime.hpp` now builds and evaluates the graph: the retail graph census and selected free-skate emitter/ambience outputs match reference values; synthetic envelope, held-input, and disabled-block tests pass. The graph now drives FE one-shot gain from Master output 14568; other gameplay state writers and shared AEMS audio mixing remain absent. Deck viewer options include `--fe-audio DIR`, `--audio-volume 0..1` (default 0.02), and `--mute-audio`; `tools/deck_viewer/CMakeLists.txt` links WinMM. The startup viewer now uses the same evaluated MixMap Master output for FE one-shots; a hidden two-frame Press Start run loaded master 14568 and exited with zero validation messages. Back/tab and native hash-form cues (`FE sound 0x...`) are still unresolved. Menu one-shots and gameplay rolling use separate output paths; other player effects, music and world audio remain unimplemented. Full sound goal remains active. No commit/push.
Rolling-grain checkpoint (2026-11-01): `tools/prepare_game_audio.py` extracts all 14 retail `.grain` members, validates the EA-XMA headers, strips the wrapper and decodes the embedded SNR+SNS streams with the pinned vgmstream r2117 in ignored `private/tools`. All mono PCM16 WAVs match the declared native rates and frame counts; provenance hashes are in ignored `private/game-audio/grains/manifest.json`. The decoder zip SHA-256 `6c4a8a3813864fefed081bbd337dbc0ad93bf88e0b92f5db98d7ab258b22dc6c` matches the project pin.

`viewer/src/grain_player.hpp` ports the GrainPlayer core: six-word generator, two voice slots, recent-window scheduler, initial silent block, 16.16 linear resampling, attack/release faders and send ramp. Release build passed; `grain_player_runtime` CTest 1/1 passed, and the test executable loaded the actual decoded `asphalt_rough_hard.wav` at 44.1 kHz / 860080 frames. `viewer/src/grain_audio_assets.hpp` loads the retail 95×18 AudioSurfaceMap and per-grain speed/curve/A/B params from `db.big`. Release asset verification found 13 shipped rolling members; `wood_ply_soft` remains unresolved because `grains.big` has no matching member. `viewer/src/grain_audio_output.hpp` connects rolling to WinMM and the Deck graph tick using solved wheel tags/contacts, actual skater COM/board positions, and processed steering/brake state. Each truck owns two GrainPlayers. A hidden University 360-tick push/turn run produced 496 non-silent blocks (peak 0.00764154), with peak turn intensity `0.6`, peak B gain `0.422564`, fallback off, and clean device/Vulkan shutdown. A separate push/brake run reached brake intensity 1 and produced 434 non-silent blocks. Per-surface turn cap/slew and slope/wheel tuning, other player state writers, and primary-truck handoff remain open. Details are in `research/SOUND_SYSTEM_CONTINUATION.md`.

Retail landing collision checkpoint (2026-11-01): `tools/prepare_collision_audio.py` extracts and decodes `Skate_Collisions.bnk` (1,101 samples), `Skate_Metal.bnk` (430) and `HOM_Set_1.bnk` (57); all decoded samples are mono PCM16 at 48 kHz. `viewer/src/collision_material_table.hpp` ports the exact 143-entry TU3 material/key table. `viewer/src/collision_audio_assets.hpp` loads collision IDs, category/gain/pitch, window/band tuning, AudioSurfaceMap collision-class/eEQ rows and landing thresholds from `db.big`. The VLT helper now accepts 1–4 byte scalar values, preserving narrow boolean landing flags, and checks RefSpec payload shape before decoding optional links. `viewer/src/startup_fe_sound.hpp` supports arbitrary SPLC bank members and explicit gain, pitch and pan. `viewer/src/collision_audio_output.hpp` posts general landing impact (ID 1095), optional `land_pair` material/tier events, and the basic retail per-wheel touchdown voice selection/count logic. A targeted Release probe on tag 10 → material 9 produced the general impact plus two non-silent pair voices (samples 877 and 938; pair levels 16900 and 23000; collision MixMap level 9202). Updated hidden Release University route `ride_ollie_kickflip.txt`, 600 ticks, recorded 3 air-to-ground edges and 4 touchdown posts using samples 1051/1057/1052. Contacts output 3 levels were nonzero (3107, 3135, 3128, 306), while output 13 remained zero and ID 1095 retained the documented `PROVISIONAL_Master_fallback`. Concrete tags 4/3 correctly posted 0 material pairs. Rolling produced 451 non-silent blocks; collision summary was 7 voices / 7 nonzero; `device_failed=0`, clean shutdown and 0 Vulkan validation messages. Release build of `skate3_deck_viewer` passed. The synthetic Rust golden probe's zero output 3 did not include the full live host inputs; do not use it to claim a C++ MixMap defect. The general landing output-13 gain is still unresolved. Native collision manager voice lifetime/submix/eEQ behavior, exact touchdown wheel tier/hollow data, manual landing, deck impacts, grind/rail impacts, foot taps and body-region contacts remain incomplete.

## Active task: retail new-career/profile setup (2026-10-31)

User requests the full first startup: new profile/skater, team name/logo, welcome difficulty/camera, save/load, and initial career gameplay. Preserve the merged Free Play work and all pre-existing edits; do not commit/push, launch retail Skate 3, or touch RPCS3. The native intro movie and Coach Frank APT already run. The startup viewer accepts a 16-character ASCII team name, loads original `team_management` in `State_NewCareerLogos`, supplies 42 IDs from `challenge_team_logos/predefined`, dispatches retail `UpdateInput` keycodes, and loads `team_management_boot` / `State_FirstTeamMember` after selection. All 42 matching `logo_object_team_logo_<name>_mat.rx2` images load at 128x128; this supersedes the earlier, incorrect sponsor-brand mapping. Native helper `827CAEE8` confirms five optional roster slots; a new team has zero members, and `GetTeamData` returns its three fixed fields `[0, teamName, logoId]`. FE state `0x43` owns the first-member selection: `OnMenuSelect 82650EC0` opens the original profile-name keyboard. The viewer captures that selection, accepts up to 16 ASCII characters, returns native `#` / `#<name>`, and atomically saves the lossless ProfileData v5 component at `private/startup-profile-data.chunk` (override with `--profile-save`). This component sidecar preserves its opaque fields and is not a complete profile/container. The host presents WelcomeFlow before `intro_movie`; native boot-flow code pushes FE state 9 with the difficulty/camera handlers, then starts `intro_movie` after FE9 exits. The exact screen-template lifecycle mapping is still under study. Settings v13 difficulty/camera are saved to `private/startup-profile-settings.chunk` (override with `--settings-save`). Since this viewer has no skater preview scene producer, it explicitly releases both preview slots and logs them as unattached; this is a host-only lifecycle adapter, not retail preview parity. The first-team choice now captures and saves profile name; Play Skate 3 also plays the confirmed `coach_frank_intro` VP6 and stops at the user-supplied editor handoff before native FE state `0x0B`. FE state `0x44` handles a separate confirmation popup. Full profile-container/memcard admission, CAS integration, career-progress/board-sales persistence, and entry into first gameplay remain open. The `skate3_startup_viewer` Release target compiles and the headless full route to the editor handoff has passed with zero Vulkan validation messages. Detailed evidence and next work are in `research/NEW_CAREER_PROFILE_SETUP.md`.
## Current startup runtime checkpoint (2026-11-01)

Fixed the press-start stall in `viewer/src/startup_preview.cpp`: after `SetState(2)` runs the child spotlight fade, the host starts the root APT `outro` label at 1400 ms, then the authored `ScreenManager.OutroComplete` advances the flow. Welcome and Coach Frank description fields retain authored word wrapping; Welcome, Coach Frank, logo and first-team navigation are throttled. Coach Frank selection reads `mMenuPicker.GetValue()`, starts the authored root `outro` after `SetState(2)`, and the tested No route reaches team-name entry. The Yes route reaches Skate 101; Continue is modeled from the native FE pop trace below. Original `screens/main/fmv_popup` APT overlays movies at each `fe_movie.interrupt` threshold with bottom-right `A Skip / B Cancel`; A/Enter/Start skips and B/Backspace dismisses the hint. The latest hidden full-flow check reached Play Skate 3, skipped Coach Frank's intro and launched the existing Deck/Skater playtest with zero Vulkan validation messages. The startup viewer now closes instead of holding the last cutscene frame. `VIEW_STARTUP.cmd` defaults to 2% gain, supplies the local FFmpeg path when installed, and launches the new side-by-side startup binary. The playtest target uses the current physical-skater deck viewer, University map and board profile; it is a C++ playtest, not full retail gameplay. Customize/Presets still await the friend-owned editor. Real controller hardware and visual name-popup composition remain untested. This is host-path evidence, not full retail/gameplay parity.

Startup-to-playtest handoff (2026-11-01): after the player chooses Play Skate 3, accepts the profile name and finishes or A-skips the Coach Frank intro, `startup_preview.cpp` starts `skate3_deck_viewer.exe --physical-skater` with `private/board-v4.s3deck` and `private/University.skate`, then closes the setup window. Hidden end-to-end setup reached `PLAYTEST_LAUNCHED` and shut down with 0 validation messages; the playtest itself also completed a 2-frame hidden smoke run with 0 validation messages. `VIEW_STARTUP.cmd` adds `C:\Program Files\Topaz Labs LLC\Topaz Video` to PATH when its FFmpeg binary exists, fixing movie decode in this shell context. Direct MSVC `/W4 /WX /O2 /std:c++20` compile/link against existing Release libraries passed; no full dependency rebuild was performed. Installed launcher SHA256: `069FCEBD4A2AF7EBA1FEF13E48333BF23D1EAFA35EB74E6B5FB6BEFFCA6B816B`.

Name-entry visual correction (2026-11-01): `startup_preview.cpp` centers the original `sk8popup` text rows using their full parent transform and stage width. Fresh side-by-side Release build `build-vulkan-debug\viewer\Release\skate3_startup_viewer_namefix6.exe` passes a 120-frame hidden capture with zero Vulkan validation messages; `work/team_name_entry_verified.png` shows the entered value and a clearly visible blue field below it. `VIEW_STARTUP.cmd` selects this executable, preserves 2% gain, and adds Topaz FFmpeg when installed. Full hidden fresh-profile flow passed in `work/startup-route-namefix5-fresh.log`: Welcome settings saved, team/profile names entered, five logo moves plus selection logged (logo ID 3206343135445057543), Play Skate 3 launched the DeckSkater child in headless-smoke mode, shutdown at 4825 frames with 0 validation messages. The reload diagnostic now accepts any ID in the native predefined logo list; rerun passed restoring Parity Skater, Parity Team, logo ID 3206343135445057543, difficulty 1 and camera 0, and skipped WelcomeFlow as expected (2000 frames, 0 validation messages). Visible full route also completed and launched the interactive DeckSkater playtest. Full profile-container/career save and retail gameplay are still incomplete.

Read-only disassembly of the mapped TU3 image found FE vtable `0x823030E8` handler `0x8260A218` checks object field `+0x3C == 10` and menu index 2 before its tutorial-sound/message path. The field's meaning is unresolved, so this does not establish a third choice in CoachFrank or resolve Yes. Detailed evidence and uncertainty are in `research/NEW_CAREER_PROFILE_SETUP.md` under “Challenge101 FE selection-handler trace.”

Coach Frank “Yes” reaches the original `tutorials/skate101` APT in authored state 36. The host implements `_global.Mission.GetChallenge101DescriptionString` using English entry `0x2353962A`; the callback is invoked by the screen’s `OnLoaded`, and the resulting description wraps within the authored body panel (see `work/skate101-onloaded-current.png`). The callback-to-string association remains a strong inference from the exact text. At an earlier checkpoint Continue's destination was not traced; see the later “Native Skate 101 Continue route” update below, which adds the FE `0x0A` pop and the boot-flow transition to team-name entry. This still does not claim that gameplay or full profile-container persistence works. Build also gained `--test-skip-all-movies` strictly for hidden diagnostics; ordinary cutscene controls are unchanged.

Decoded the 63 original front-end samples plus ambience bed 23 with the owned game data and local `vgmstream-cli`; output is under `C:\Users\frdri\Documents\Codex\private\startup-audio`. The current viewer was launched with `--fe-audio C:\Users\frdri\Documents\Codex\private\startup-audio\sk8_menu`. Audio files remain outside the repository. No automated tests were run. Continue with user-owned input at Welcome Setup; do not send UI input while the user is testing. Do not touch RPCS3, commit, or publish.

Native ProfileData progress: chunk name hash resolved as `0x900625F7` from the retail name-hash routine, cross-checked against the existing unlock and challenge-status tags. Added standalone v5 codec at `assets/include/skate3/assets/native_profile_data_save.hpp` and `assets/src/native_profile_data_save.cpp`; it retains both fixed buffers, all four unknown integers, the opaque eight bytes, and reserved header. Stored size is 137; traversal footprint is 156. The focused Release asset-test build and `asset_loading` CTest passed 1/1. This is not a complete profile loader/container or career save. No startup integration, commit, upload, or game launch was performed in this checkpoint.

Settings trace advanced: retail `LoadSettings 824FFD10` / `SaveSettings 825004B0` use chunk `ProfileBackEnd::Settings`, version 13, and serialize difficulty `+0xB4` and camera height `+0xBC` as 32-bit integers. These are the same backend offsets written by the welcome callbacks. The team/progression record stores its name at `+0x358` as 17 fixed bytes and logo at `+0x370` as a 64-bit value; the team-name callback is recovered; `SetData` receives `0x10` in `r10` and stores it at keyboard object `+0x644`; `OnEnter 82639710` forwards it unchanged as the final keyboard API argument, while byte-versus-character units remain open. Additional field types/offsets are recorded in research/NEW_CAREER_PROFILE_SETUP.md; settings meanings/defaults and career/board-sales persistence remain open.

Earlier retail first-run checkpoint: `StateBootFlow::Splash2State 82704C30` writes movie key `0xD4EF69CF08E1307B`, then pushes FE state `0x18`; the retail `fe_movie` row resolves it to `intro_movie`. It then pushes FE state `0x0A`, whose class is `FrontEndState_Challenge101`. That checkpoint recorded the WelcomeFlow route as open; the later native Welcome-before-movie trace above supersedes that uncertainty. Team-name handler `82704DD8` opens keyboard state `0x2E`; accepted names update the 17-byte team field at `+0x358` and set `83083BF1`. After dismissal, `82704F30` pushes FE state `0x3F`; `TeamManagement.SelectLogo 825C3C48` dispatches through that slot to the native logo-selection method, directly confirming it as the new-career logo owner. The original logo IDs remain 64-bit values. `82704FD8` proceeds through `0x43` into player setup (`827051A0`/`827052C0`); exact screen linkage is still open. `SetData` receives `0x10` in `r10`, stored at keyboard object `+0x644`; `OnEnter 82639710` forwards it unchanged as the final keyboard API argument, while exact units remain unverified. `StateMemcard::DoMemcardFlow 8270DC48` dispatches separate save-check and boot paths; connection to new-profile creation and first gameplay remains unresolved. A temporary read-only probe queried only owned retail data; no game was launched.

Settings codec milestone: added lossless standalone ProfileBackEnd::Settings v13 component codec (assets/include/skate3/assets/native_profile_settings_save.hpp, assets/src/native_profile_settings_save.cpp). It preserves opaque fields and raw float/byte values while exposing only difficulty +0xB4 and camera height +0xBC. Native chunk length is 205 bytes with 224-byte aligned traversal footprint. Focused fixture cases were added. In build-vulkan-debug Release, target skate3_asset_tests compiled and asset_loading CTest passed 1/1. The first compile exposed a bracket typo in the new decoder; it was corrected before the passing rebuild. At the time of the Settings codec milestone it was not wired into startup; current status is recorded in the 2026-11-01 startup integration checkpoint above.
## Local Free Play merge into latest main (2026-10-31)

User stopped NPC goal and requested latest main, then restored Free Play while keeping everything else. Base is origin/main 6c61aa3. Original local commits preserved on backup/local-main-20261031-before-update; all unfinished edits retained in stash named Local unfinished work preserved before latest main update 2026-10-31. No commit/push. Applied cd32895 without commit, retaining newer main physics/camera/retail hand code; restored selected saved Free Play session/roster/unlock/settings/loading fixes and their dependencies. Unfinished population pipeline remains stashed and goal paused.

IMPORTANT format collision resolved: keep main S3SKTR06 retail character skin and S3SKTR07 rigid native-frame board; local weighted pro boards now S3SKTR09, local native-frame rigid boards S3SKTR10. Private local board payloads retagged only, original bytes backed up as .before-freeplay-merge. Exporters updated. Main's newer skin/hand and nearest-ancestor pose changes must remain. Fresh dependencies and game Release builds PASS (freeplay-main-merge-build-retry.log / freeplay-main-merge-game-build.log). First build failed from stray scene_actor include; removed without restoring NPC code. Focused CTest6/6 PASS (rendering_scene, asset_loading, mission_map_catalog, freeskate_options_authored_ui, cas_animation_playback, cas_animation_owned_edit_idle). Hidden90-frame player and Terry picker renders PASS, zero validation messages; original pro personal board selected, skin colour correct in inspected screenshot, shoe/board minima above floor. Latest main physics/retail hands/helpers and map teleport reset preserved; standalone native profile components restored, full career save remains incomplete. No full parity claim. User subsequently cleared NPC goal.

## Edit Skater (Create-A-Skater) 1:1 checkpoint (Claude, 2026-10-31; uncommitted working-tree changes, commit only when the user asks)

2026-11-01, round 2: the skater is assembled in C++ and swapped in place. Nothing is committed.
The user reported, with video 10-45-49:
- the UI flash was still there;
- hovering a part did not preview it;
- selecting a part reloaded and froze the whole skater.
They asked for real TU3 behaviour and for reading Skate 3's model data directly, with no glTF.

- ROOT CAUSES: every change ran the old Python worker (glTF, then glb_to_skater, about 2 s) and then reloaded the set with a
  new menu host. That reload was the freeze and it made the previews late and out of order. `open_cas` toggled the crossbar on
  and then `open_screen` made it play its leave over the createskater intro: the "test menu" flash (frames 2074..2084 of the
  video).
- NOW:
  - `assets/cas_parts.hpp` reads the cas_db XML, part RX2s and texture RX2s straight from `data/content/createacharacter.big`:
    - `cas_db.cpp` is the lead's;
    - `cas_part_geometry.cpp` was written by an agent and checked against old-pipeline references: max position error
      1.2e-7, composing a skater takes about 0.2 ms;
    - `cas_part_material.cpp` is the materials agent's.
  - `tools/deck_viewer/cas_live_skater.hpp` caches parts, textures and banks and assembles on a worker thread.
  - `DebugViewer::replace_character` / `set_character_positions` swap the skater in place, or move the morphs live.
  - `PauseFrontEnd::open_screen_alone` opens Edit Skater with no crossbar.
  - TU3 rules (side-session notes cas-part-swap.md):
    - a commit locks input until the swap shows (`CasSession::swap_revision` / `shown_revision`; HOST 10 s safety release);
    - a preview fire is dropped while a swap is pending;
    - Finish pops back to the pause menu's Edit Skaters (`MapTravelRequest::open_screen`).
  - The Python build remains the fallback.
- VERIFIED (hidden runs, build-cas):
  - hover previews are built in C++ (cold 40..50 ms, warm about 16 ms) and swapped in place; two quick moves give one preview
    (TU3 timer);
  - A on a part commits it and goes to Edit Clothing;
  - a held Body Shape stick visibly fattens the body live;
  - Gender A -> Yes reloads the set with a female skater built in C++ (hand on board, menus resumed);
  - Finish writes custom.s3skater from the C++ assembly (same size as the Python one) and lands on the pause menu's Edit
    Skaters screen.
  - The materials agent's banks and textures are bit-exact with the old pipeline (6 profiles plus the default skater); the
    geometry agent's output is within 1.2e-7 (13 skaters).
  - At runtime it reads only raw game data: createacharacter.big, db.big, shaders_final.big. Plus
    private/character-native-programs.json as a list of translated programs (copied into the playtest _internal/private).
  - Colour steps reassemble in place in about 8 ms each.
  - The saved .native.s3matx also banks the board slots (the board draws with them in gameplay); .materials.s3matx is written
    empty (kinds 1..3 only feed the approximate path).
  - ctest 132 / 134 (cas_geometry_tests and cas_material_tests pass; the same 2 anim failures).
  - The playtest _internal has the new exe and private/character-native-programs.json. It finds createacharacter.big in the
    parent "skate 3 data/game/data". A smoke run (Team Management -> Edit Skater -> hover -> Finish -> gameplay) was clean,
    and the playtest's own record / custom files were restored afterwards.
- NOT VERIFIED: stamps in the live set; the team-management portrait after Finish was blank at frame 400.
- Round 3 (user video 11-53-55 + an RPCS3 neck shot):
  - Thumbnails were blank on every visit after the first. image_renderer Init renames `this.mRenderComponent` to its image
    index each time; the port lost the clip after the first rename. AptInstance::child now falls back to the clip's placement
    name (`placed_name_`, I from retail behaviour). The reloads used to hide this.
  - Hard, jagged neck shadow. The CAS cameras' shadow collections are now used (cas-set-rendering.md, R): load_retail_shadow_data
    reads the csm_cas_* / csm_freeskate collections for location "cas":
    - a fixed depth range shifted -200 for the packed set;
    - per-shot cascade size and centre mask;
    - g_CSMSelfBiasNIS as the self bias (HOST: the port runs *_defaultPS, retail *_nisPS).
    main.cpp sets the active cac_camera's collection (Hash_241CC15BA939C1BA) through DebugViewer::set_shadow_collection.
  - Checked: the body camera's neck is evenly lit; the head camera keeps a soft jaw shade plus a soft nose shadow (no retail
    close-up to compare against).
  - PACKAGE (user: "Works, make package"; they chose to bundle createacharacter.big): build-dist/Skate3Native-playtest.zip, 1014 MB,
    built by tools/make_playtest_zip.py. It ships:
    - _internal/private/game-data/{big/shaders_final.big, content/createacharacter.big} beside the db.big / miscboot.big copies;
    - the default skater's profile (profile.before-cas.txt as private/cas/profile.txt).
    It leaves out this machine's skater (record / profile / custom.* / preview), the .before-cas backups and the vulkan-*.cache
    files. main.cpp finds createacharacter.big beside --game-data, in ../game_data[/content], or up the tree. Windows'
    260-character path limit: the files read sit up to about 170 characters below the folder, so launch.bat warns when the
    folder path is over 60 characters and HOW_TO_ADD_GAME_DATA.txt says to use a short folder (from a 161-character folder the
    thumbnails and the anim graphs failed to load). Verified from a short folder outside M:, with game_data junctioned to the
    recomp data: default skater built from the bundled big, correct pose, every thumbnail, wall shadow.
    private/parks (401 MB zipped) is in the package from earlier work.
  - Follow-up (the user saw no shadows at all): the centre mask is per world axis and the set is turned 90 degrees, so CAS x / z
    are swapped in retail_shadows.cpp. Unswapped, cascade 0 sat 11 m behind the camera. Wall and floor shadows are back,
    matching the user's rexglue shot.
  - ctest 132 / 134; the playtest exe was refreshed and a smoke run was clean.
- NEXT: on the user's OK, build a new game data set / package for their friends (the user's request). It must tell them to
  supply createacharacter.big (raw game data/content); the exe finds it next to --game-data's parent or in a parent folder's
  "skate 3 data/game/data".

2026-11-01 playtest bug pass. The user compared retail and port side by side with the same inputs. Fixes are in the working
tree and not committed. Evidence: research/CREATE_A_SKATER.md "Input timing, navigation, the exit popup" and side-session
notes cas-input-timing.md.
1. Edit Style row arrows were missing. APT resolves instance names without case: the movie places `mArrowRight` and its script
   drives `mArrowright`. Fix: AptInstance::child falls back to a case-insensitive match (assets/src/apt_renderer.cpp).
2. Set backdrop decals and the dark ledge. The stale private/cas/CreateSkater.skate had decal_uv == uv. It was repacked
   (backup CreateSkater.before-decals.skate, CreateSkater.source.json).
3. Hard band across the face from the hat. Retail_Hat triangles now go after the actor's shadow casters and cast none
   (visual_map actor_*_caster_count, vk_renderer record_shadow_passes). Not ported: TU3's per-camera csm_cas_* shadow settings.
4. A "test menu" flashed on clicks. Drifty's host reuse had left Team Management open under CAS. Fix: main.cpp never reuses the
   host for a CAS scene swap or entry. cas_banks_current() falls back to the stock model when custom.native.s3matx has stale
   banks (word16 == 0); this replaces the "lacks scene bindings" crash.
5. Exit popup:
   - It is not cancellable: "A Select" only, and B does nothing (ConfirmPopup::cancelable).
   - The body text wraps onto two lines at 500 px, as retail does. APT changes behind this:
     - script `wordWrap` is an instance flag (AptInstance::word_wrap); apt_script ignored it before;
     - TextFormat `align` is honoured;
     - a wrapped autoSize field keeps its width (textWidth = widest line);
     - maxscroll counts lines against the created height, so sk8popup's `maxscroll * 24` spaces two lines.
     Only sk8popup and credits use TextFormat align; the credits roll renders pixel-identical before and after.
   - The intro (the dim ramp) runs to IntroComplete within the first update, so the popup appears whole, fully dimmed, on the
     frame retail does. Retail darkens to about 7 against our 14; the dim level was not traced.
6. Left-stick navigation everywhere: PauseMenuHost::fe_directions applies TU3's pad-record repeat (press, +24, then every 12
   polls, 3-poll lockout) to the D-pad and the dead-zoned left stick, polled at 60 Hz. D-pad holds now repeat too.
7. Analog speed was too fast. CAS OnUpdate runs once per 60 Hz tick (main.cpp cas_tick accumulator), the turn uses cac_body
   0.1 rad per tick, and the sticks use TU3's radial dead zone (PauseMenuHost::fe_stick). The `--menu-input lstick=x/y` hook
   now also drives FE navigation and the CAS sticks. The part preview fires on tick 32.
Verified in hidden runs:
- a 1 s stick-down hold moves 4 rows (press, +24, +12, +12);
- a 50-tick hold moves Body Shape Size from 0.5 to 1.0;
- popup layout and B behaviour as above.
Build: build-cas, 130 / 132 ctest; the same 2 anim failures (item 6 of the START HERE list below). The local playtest
(_internal) has the new exe (10:38) and the repacked CreateSkater.skate; a smoke run via MyCareerTeam into the exit popup is
clean. The user's own private/cas record and custom skater files were left as they were. Not verified by script: LT / RT turn
speed (no trigger test hook).

START HERE (saved 2026-10-31 night; user: "finish up where your at and safe it so we can start up tommorow"; the
"implement all of edit skater 1-1" goal was cleared by the user):
- STATE: all code is on origin playtest/edit-skater-2026-10-31 (aff10aa, a snapshot of this whole working tree incl. the
  other sessions' work; parents 0128f17 + Drifty's 0b5e024). Local main is still 0128f17 with everything uncommitted; the
  only change since the push is this HANDOFF. Build: build-cas Release (cmake / ctest from VS BuildTools, MSBuild from
  PowerShell); 130 / 132 ctest, the 2 failures from other sessions' commits (below). Local playtest
  build-dist/Skate3Native-playtest runs the latest exe (swapped 21:51).
- USER TESTED in the playtest: hand on board OK; reported Hunched pulling the hand off (fixed: posture = loop swap) and the
  camera easing between tabs (fixed: cut). Await their next report on the new exe.
- NEXT, in order:
  1. CAS gesture preview: TU3 full-body replacement or masked over CAS_STAND? The gesture clips park SKATEBOARD_ROOT 1 m under
     the floor, so the port hides the held deck during a preview. Trace the CASAnimationManager update (LoadBaseAnims
     0x82532E58; gesture load path PlayGestureAnimation 0x82604AD0 -> sub_8253AD38 -> ProcessRequestedGesture 0x82532F60 ->
     0x82533278 (name) -> LoadGesture 0x82533380) for how the clip is combined (mask / part set / weights, blend times) and how
     the CAS board is attached. A Sonnet trace was started and stopped unfinished (no notes written).
  2. Live "Default" style: after Create-A-Skater exits TU3 runs ApplyPlayerAttributes -> sub_825947C0 -> sub_82B987A0 on the
     existing Actor, which passes the literal "Default" for style 0; the port reloads the map and spawns (Initialize path: no
     style call). Check what "Default" selects in the stock data vs the constructor default; add a name setter if it differs.
  3. Runtime part assembly in C++ (TU3 swaps parts in place): today each change rebuilds through tools/cas/cas_build.py and
     the old recomp project's package-venv, so rebuilds only work on this machine (public-build blocker). Its own task.
  4. Pedestrian scatter for the D-pad Down gesture (side-session notes cas-gameplay-gestures.md section 5: published down
     flag -> 180 s Living World timer -> ShouldScatter -> Scatter AI state): Living World session's code.
  5. New-record stance: TU3 resets to 0 (goofy) and nothing else writes it; the port's CAS now shows Goofy for a new skater.
     Trace the new-career flow if the user expects Regular.
  6. Tell the owners: anim_input_rust_parity fails from a2afa82 "Nate pop"; anim_graph_parity_replay from 0128f17 "Speed
     glitch" (worktree builds of each commit).
- Notes for the above: research/CREATE_A_SKATER.md; side-session notes cas-equipment-feed.md, cas-gameplay-gestures.md,
  cas-stamps-spec.md, cas-assembler-spec.md.

User goal: "implement all of edit skater 1-1". Evidence: research/CREATE_A_SKATER.md (+ private notes research/private/cas/,
the assembler spec in the side-session notes folder `cas-assembler-spec.md`). Replaces the old homemade CAS tree (CasModel,
cas_menu.txt) with a port of TU3's FrontEndState_CaC (FE state 15).
- DONE: data export `tools/cas/cas_export.py` -> private/menu/cas/ (parts.txt 4595 parts from the authored cas_db XML in TU3
  field order, attrib.txt cac_* / sponsor collections, thumbs/ 2099 fe/cas RX2, gestures/ 90 clips). New
  `assets/{include/skate3/assets,src}/create_skater.{hpp,cpp}`: PartDb / AttribDb / Record / CasSession / CreateSkaterScreen /
  ConfirmPopup; option table (115) + menu records (37) generated from the image; filters, GetParts, PruneWearStyles,
  SortPartList, wear-style alternates, all CAC_* natives, ReceiveInput value rows, OnUpdate morph sliders, OnMenuSelect,
  OnThumbnailSelect, popups (gender switch, exit) on popup/sk8popup, CASAssembler::Correct (hair / head / torso+arms / necklace
  / wrist / legs from pants / socks / feet+deck+wheel display or in-game twins / removals), RemovePart defaults. Old CasModel /
  CreateSkaterScreen removed from pause_submenus.*. Host (viewer/examples/pause_menu_host.hpp): CasSession (process lifetime),
  Edit Skaters > Edit Skater -> take_cas_enter, lazy thumbnail slots, swatch slots, popup movie, Start disabled in CAS.
  apt_renderer.cpp: SwatchRenderComponent drawn like ImageRenderComponent. main.cpp: `--cas` / `--cas-resume` (with
  --scene-picker), travel to private/cas/CreateSkater.skate with the skater at the retail cac_body spot (`--spawn
  -0.05,0,-2.5`), retail cac_camera per menu (position + look-at, set packed at (-3.5,200,-7) turned 90 deg), LT / RT turn,
  async rebuild (tools/cas/cas_build.py, now female-capable) + reload that resumes the screen (CasSession::FeState), Finish
  -> final build private/cas/custom.s3skater -> back to the saved map. cas_build.py: male / colour lines, female parts.
- DONE 2026-10-31 (later): CAS colours (research/CREATE_A_SKATER.md "Colours"): Record colours are 13 COLOURIZED_SLOTs (was 12, the
  pants slot overflowed); CasSession::set_colour (eye / board colours swap parts as SetColourForZone does), CorrectColours apply-to
  parts -> profile `tint` lines; tools/cas/cas_build.py builds a NATIVE profile for every selected part (RX2 shader -> VLT
  material_character -> effect / m_params -> make_bank; bit-exact against the shipped default banks) with i_modulateColor1/2 =
  base / highlight, and tints the GLB factor for the approximate path. src/generated/character_native.glsl regenerated as a strict
  superset (12 programs; old 6 byte-identical; previous copy in the session scratchpad) with
  `generate_character_shader.py --extra-programs cac_alpha,cac_cloth_ropa,cacstamp_cloth,cac_hair_ropa,character_skin,cacstamp_cloth_ropa
  --programs-meta private/character-native-programs.json` (bundle: C:/Users/manni/AppData/Local/Temp/skate3-cpp/shader-math-20261026-verified).
  Brand filters (menu 32: leaf sponsors by key; unreachable in retail). Tattoo categories from cac_tattoo_category_order. Gesture
  playback in the set (tools/cas/bake_gestures.py -> private/menu/cas/gestures/*.clip; PlayGestureAnimation requests play once over
  the CAS_Stand loop; 3 table clip names fixed). main.cpp: `--menu-input` parts split by "|" run one per scene (CAS entry, each
  rebuild, exit) and the reload log prints the menu stack.
- DONE 2026-10-31 (evening): STAMPS (research/CREATE_A_SKATER.md "Stamps"; full spec with addresses in the side-session notes
  `cas-stamps-spec.md`): Record now holds TU3's Customizations (stamps by key, locations / placements by zone slot, isTopless;
  record.txt lines stamp / location / placement / topless), stamp lists (11 / 13 / 14), tattoo regions + change confirmation,
  shirt-off / retro-shorts preview, Edit Clothing add / remove graphic, shirt location, adjust screens (A / B / Y reset / X
  clothing; LB-RB, L-stick Y, right stick with the fit test), Correct's logoable tail. Render: the i_customGraphic mapping was
  recovered by running 0x82C2E3A8 concretely (research/private/tu3/vmx_run.py + the rw swizzle initializer 0x82F83480);
  cas_build.py bakes the stamp's decal through it into the part's i_decal (HOST: rebuild per edit). Also: presets per TU3
  (clamped numbers, 0 restores, colours applied), female heads build (fixed second material loop, undriven ethnicity morphs),
  female CAS_STAND pose / loop, posture poses, sponsor logos in the info panel (GetSponsorLogoFileName by brand name).
  tools/retail_board_export.py now writes the deck's second UV (the stamp chart) into the vertex's secondary-UV slot;
  private/retail-board/board.s3skater regenerated (only vertex fields 8-9 differ; old copy board-before-uv2.s3skater) so the
  held deck shows board graphics. cac_body turn applied in the set (tattoo / graphic locations turn the skater).
  main.cpp test hook: `--menu-input` action `stick=ly;rx;ry;lb-rb;frames` holds adjust-screen input.
- VERIFIED hidden (build-cas Release, `--no-controller`): main menu, Hats grid + preview rebuild/reload resume, Skin / Hair / Eyes
  / Edit Style / Decks / exit popup; skin + hair + Customizable Tee colours through the native shaders; Edit Clothing colour
  row; crossbar round trip on BlackBoxPark; gestures; female switch (female head / hair / clothes / stand loop); adidas logo
  on the Customizable Tee front at the table default, then moved / scaled / rotated with the `stick=` hook (fit test stopped
  it at the tee's front region); upper tattoo on the bare chest and on the left arm (skater turned by cac_body); lower tattoo
  on the left calf with the retro shorts; adidas on the hat front and along the deck underside; adidas sponsor logo in the
  T-Shirts info panel. Screenshots only in the scratchpad.
  CAVEAT: the viewer polls XInput even hidden; the user's pad fed stray presses into tests - pass `--no-controller`.
- DONE 2026-10-31 (night): LIVE GRAPHIC ADJUST: a stamped part's bank holds the stamp sheet as i_decal, its zone (word 12) and
  its build-time i_customGraphic (words 20..25); map.frag maps the second UV into o0.zw (where all four cacstamp programs
  sample i_decal) with the frame's live per-zone map (FrameParams::cas_graphics, DebugViewer::set_cas_graphics, filled
  from the record each frame in the set) or the bank's outside it. set_placement no longer bumps the revision. Verified:
  adidas on the tee moved / shrunk / rotated by the stick= hook inside one build (revision 3), and the Free Play picker
  shows the build-time placement. GAMEPLAY FEED (TU3 trace in side-session notes cas-equipment-feed.md): at spawn the
  record's truck / wheel feed Processed2760 (GraphSkater::set_truck_tightness) / 2764 unchanged, and a custom skater's
  stance / style go to SkaterAnimation (GraphSkater::set_customisation, style 0 = no call); Record defaults = a fresh TU3
  record (truck = wheel = 0.7, style 3). Verified: carve.txt ends at deck z -423.01 / -422.04 / -421.76 for truck = wheel
  0 / 0.7 / 1 (temporary record, removed). The feed applies only once a record is saved (private/cas/record.txt): scripted
  runs without one keep the old defaults (a record with style 3 changes 4 of the 37 scripts' outcomes; logs in the session
  scratchpad style/). Record defaults = a fresh TU3 record: goofy (reset sub_82DDE700 stores 0, label 0x82600118 0 = GOOFY,
  no other writer), style 3, 0.7 / 0.7. Posture: the gameplay pose sub_82B984C8 is gated on SkaterAnim +15004, which nothing
  sets (store scan), so it never applies in TU3 gameplay - nothing to port. NOTE (not CAS): TU3's SkaterAnim::Initialize
  always applies a stance (handedness bits); the port's default skater never calls set_natural_stance, and calling it
  changes carve.txt's end position. Gesture clips park SKATEBOARD_ROOT 1 m under the floor (the deck leaves view
  during a gesture: authored). TESTS (worktree builds of each commit): anim_input_rust_parity passes at 6c61aa3 and fails
  from a2afa82 "Nate pop" (1647 of 235836 lines: its TU3-measured 1/127 gesture input steps vs the Rust reference);
  anim_graph_parity_replay passes at 6c61aa3 and a2afa82 (217 / 217) and fails from 0128f17 "Speed glitch" (215 / 217, a
  wipeout-brace key) - both from those sessions' commits, unchanged by this work; freeskate_options_authored_ui passes once private/npcs/pros_f/{cuz,seb,shingo}.s3skater exist
  (tools/cas/convert_fingers.py --only cuz,seb,shingo, done here) with private/menu/freeplay-roster.txt
  (export_freeplay_roster.py) and private/mission-data/character-unlocks.tsv (export_challenge_rewards.py).
  POST-MERGE CHECKS (hidden, --no-controller): tee sleeves clean at clip times 0 / 3 / 6.5 / 10 / 13.5 s (SKATE3_CAS_TIME, both
  shoulders in view) and mid-gesture (checktime); cac_camera shots main / Hair / Face Modification / Facial Hair / left-arm
  tattoo (turned, shirt off) frame head + shoulders or the region; full ctest 130 / 132 (the two pre-existing anim failures).
- DONE 2026-10-31 (late): D-PAD GESTURES in gameplay fed from the record (GraphSkater::set_gesture_selections; the port's
  CharacterGesture node already matched TU3; force_brake_bypass true) - verified: a record with Up = CHECKTIME plays it while
  riding. POSTURE is a whole loop swap (cac_edit CAS_STAND_STIFF / _SLOUCH / _BUFF, baked to private/cas/cas_edit_<g>_<v>.clip);
  the old additive poses pulled the hand off the board (user report, Hunched). CAMERA cuts between menus (user report: it
  eased). Thumbnails went blank after a rebuild reload because Drifty's menu-host reuse kept the old host: a CAS rebuild now
  reloads the host (main.cpp reuse branches skip scene_swap + cas). PLAYTEST (build-dist/Skate3Native-playtest, local):
  new exe + private/menu/cas, cas_edit clips, upgraded banks, uv2 / native-frame boards, starter NPCs, roster, unlock gates;
  launch.bat passes --game-data private\game-data\big; .before-cas backups kept. Rebuilds there use the repo's tools and the
  recomp package-venv (works on this machine, not in a zip for others).
- PUSHED 2026-10-31 (user: "Yes, push it"): snapshot commit aff10aa = this working tree (Edit Skater + the merged Free Play
  update + the other sessions' uncommitted work) as origin playtest/edit-skater-2026-10-31, parents 0128f17 and 0b5e024 (so
  Drifty's update is a recorded merge there). Built off a temporary index: local main, the index and the working tree were
  not touched (main is still 0128f17, uncommitted). Build logs at the root and __pycache__ left out.
- OPEN: push-back sign bookkeeping of 0x82C2E698 INFERRED; the pedestrian scatter for the Down gesture (Living World); the human player's backend index taken as 0 (I); unlock policy HOST; menus 31 / 32
  (filters) unreachable in retail but ported; no retail CAS screenshots on this machine to compare framing against (the
  shots follow cac_camera through the recovered projection).
- MERGED 2026-10-31 (user: "freeplay has a update, if you wanna pull that down it fixes the hands bug"): origin/main 0b5e024
  (Drifty, Free Play / CAS hands / pro boards) applied to the WORKING TREE by a per-file 3-way merge against 6c61aa3 (no
  git merge: the shared checkout is dirty and stash is off-limits; HEAD is still the local main, so a later
  `git merge origin/main` sees identical changes). 59 files taken, 11 auto-merged, 9 resolved by hand (main.cpp CAS scene:
  his cac_edit clip / authored root / grounding / board-from-SKATEBOARD_ROOT + my cas_turned, gestures on the scene clock,
  posture, helpers, per-menu cac_camera; challenge_map ResumeCareer = his request flag; freeskate options = his native
  normalized model, living-world sliders read displayed_bars; generate_character_shader both arg sets). Pre-merge copies:
  session scratchpad premerge-0b5e024/. Private data made here: private/cas/cas_edit_{male,female}.clip (bake_cas_clip.py
  --bank-path <game>/data/anim/cac_edit_<g>.abin, package-venv python), private/character-native.s3matx upgraded with
  upgrade_scene_bindings.py (old: character-native.before-scene-bindings.s3matx), private/retail-board/board-nativeframes
  .s3skater (restore_board_frames.py; keeps the uv2 stamp chart), src/generated/character_native.glsl regenerated (only the
  12 exposure lines changed). CAS builds made before this lack the scene-binding words and are refused by his scene
  lighting: rebuild them. HANDS FIXED: the set plays cac_edit_<gender> CAS_STAND (82532E58), its right hand grips the deck.
  CAMERA FIXED: cac_camera FOV through his recovered projection, 2 atan(fov / 90) (hair close-up frames head + shoulders).
  Verified hidden (build-cas Release, --no-controller): main menu grip at frames 120 / 400, gestures + posture, Hair close-up,
  Skin rebuild, female switch (cac_edit_female, grip).
- FIXED: the Customizable Tee sleeve flap. The CAS pose now runs the TU3 helper / twist joint pass (82474A80) like gameplay
  (main.cpp CAS pose branch, HelperRig parent_name); frames 300 / 500 / 700 / 900 clean.

## Claude off-board physics checkpoint (2026-10-28)

User request: off-board physics bugs, from TU3 code (xex listing), Rust reference only if unavoidable; Easy physics mode; viewer runs `--hidden`.
FIXED on main checkout, committed locally, NOT pushed: (1) ollie + Y bailed: Processed2488 bit 22 (CollideNormally 82DB8F60) published every tick, so the
BipedAir requery 82D6E798 no longer erases the launch (commit ebb5e8b; `scripts/ollie_kickout.txt`). (2) remount wheel clipping: leaving 500 / 501 for
PhysicsAir / PhysicsGround now runs the skeleton root update on the exit tick (TU3 PhysicsAir::Update 82D346C0 -> 82BDDA10 -> UpdateRootTransforms 82BE0318);
before, the released board was hooked to the stale pre-dismount animation_to_board and snapped 24-47 deg, landing tail-first (commit 24e4c95). Details: tools/deck_viewer/README.md
"Remount release". Verified: all 37 scripts run `--hidden`, only the off-board mount scripts change, all end riding.
USER PLAY TEST (2026-10-28 evening): ollie-to-get-off works; after getting back on, ollies bailed and manuals sped you up.
(3) FIXED 2026-10-29, uncommitted: the board stayed "released" (group 7, SkateboardFriction on all volumes) after a remount. PhysicsGround Enter 82D37538 runs
SetStandard 82C03AF8 first, unconditionally; the viewer's ground Enter only ran its angular drag. Now the full standard board (README "Riding board after
a remount"). Repro scripts (scratchpad only): remount then ollie launches and lands (was wipeout request 20); remount then manual slows 6.52 -> 6.19 m/s
(was 6.36 -> 8.62, then Bumped). All 37 scripts clean; only the off-board scripts change, every remount now ends Idle.Default (was Switch.NoPush).
NOT verified by the user in play yet. Not checked against TU3: the ~2 m/s the walk-into-mount carries onto the board.
TRICK PARITY GOAL (user /goal 2026-10-29 "parity of all tricks with skate 3"): audit in research/TRICK_PARITY.md, runners and case
files in tools/deck_viewer/trick_matrix/. All 30 flip tricks, switch flips, late flips, grabs, fingerflips/varials, superman, body flips,
dark catch, underflip, coffin, ground grabs, manuals and bank grinds reach their authored nodes. (4) FIXED, uncommitted: KnownAir Exit's
RestoreVelocity 82D35998 now runs (known_air.hpp restore_velocity; all scripts change slightly, none break). (5) FIXED, uncommitted:
PhysicsGround Enter's LandingOnDeck 503 force (hippy landing; AddSkateboardForce type 19, physics_feet +280/+284). (6) also uncommitted:
UpdatePredictedSkateboardPos 82D38630 prediction step, the air dismount revert (AnimOut 10932 bit 28 / 10800 into the KnownAir and
503 roots), the KnownAir apex latch 82D36590, the --grind-edges R and --action-trace diagnostics; 90/N90 slide flip-outs exercised
(planter FS_BLUNT, tools/deck_viewer/trick_matrix/slide_flipout_cases.txt). (7) DONE, uncommitted (2026-10-29): the KnownAir grind air
assist from the TU3 listing, new tools/deck_viewer/grind_air_adjust.hpp (GrindAirAdjust 82D34FE8 / 82D712E0 and callees 82D718F8..82D72B40,
Skeleton::UpdateGrindAirAdjust 82BDCFB0, UpdateSkateboardOffsetTransform 82BDD630, SkeletonIK::AddOffsetTransform 82BF1C68) wired in main.cpp
(KnownAir Enter / Update / Exit, ProcessData before the root update, drive frame 0 `drive_part_0`, IK targets; `--host-grind-air`,
`--grind-air-trace`); known_air.hpp reports the 82D35D28 activation. Build build-vulkan-debug Release skate3_deck_viewer clean (/W4 /WX);
CTest grind_vs_rust, known_air_vs_rust, state_selector_vs_rust pass. 37 scripts --hidden: all exit 0, 0 diagnostics, only boneless changes
(rolls away from its planter 5-0 instead of bailing); --host-grind-air reproduces the old logs. Trick matrix: new FS_5_O / FS_FEEBLE /
FS_NOSEGRIND (bank), BS_SALAD / BF_BS_* (ledge 1504, was 18/18 bails). Reviewed by Claude against the listing (82D71BB0 spot-checked) and
re-run: same 37-script and grind results. (8) DONE, uncommitted: ProcessData's DangerZone 82BD8CB0..8D2C (|drive frame 0 X.y| > 0.71 sets
Processed2472 bit 15; main.cpp before the grind air block, `--host-danger-zone`); flips and grind cases unchanged, six off-board scripts shift
slightly via the wipeout ground filter, all end riding. (9) BS_TAILSLIDE reached (GrindTipslide 402, `Grinding.BS_TAILSLIDE.Cycle`):
tools/deck_viewer/trick_matrix/tipslide_cases.txt, ledge 1504 from spawn x 265.7 with a quarter turn (left stick 19..22 ticks), 6/6, lands
riding. No noseslide yet (needs a fakie / other-side approach). Demo video (ignored): private/videos/trick_parity_demo_2026-10-29.mp4.
(10) USER ASKED "is the ollie too high?" (2026-10-29): checked against the listing, it matches TU3 (82D93618 target COM height, Processed2648
-9.8 from ProcessedPhysIn::Reset, Processed592 = physical COM via CalculateCentreOfMass 82BEC1E8, KnownAir root 82BDE7B8 pins the
animation COM). Easy's JumpMin = JumpMax = 1.71 m, so every Easy ollie gets the full pop; Normal quick pops are far lower. Numbers in
research/OLLIE_PATH.md "Height check". No code change beyond the pop print (now also animation COM and deck height). Noseslide work
paused, then resumed (below).
(11) Grind families all reached (2026-10-29, uncommitted case files in tools/deck_viewer/trick_matrix/): bank_spin_cases (FS_TAILSLIDE at speed,
Grinding.DroppingIn.Nose, FS_LIP, overcrooks, BF_FS_SMITH, BS_FEEBLE), darkslide_cases (dark catch onto the coping -> GrindDarkslide 405
BS_DARKSLIDE_B), tipslide_cases (+ nollie BS_BLUNT.Backslash). CORRECTION: the ledge-1504 BS_TAILSLIDE is an ollie from standstill beside the
ledge end with a ~170 deg turn, sliding ~0.3 m/s, not a riding quarter turn. Still not reached: noseslide / noseblunt. Tip contact 82C20130
checked against the listing (matches); the nose never lands because a spin moves the board centre towards the nose (INFERRED cause: air-pose
COM towards the tail). Fakie approaches tried, none reach an edge (speed loss, veer, no fakie pop). New `--pos-trace N` diagnostic.
(12) FS_NOSESLIDE (4/4) and FS_NOSEBLUNT reached in Hardcore (tools/deck_viewer/trick_matrix/nose_cases_hardcore.txt, --physics-mode hardcore).
Easy never reaches them: physics_mode GrindLockDist 1.35 m (Normal 0.9, Hardcore 0.15) makes the selector pick a launch whose COM lands over
the edge, and the animation COM sits 0.11..0.15 m towards the tail (measured with --pos-trace), so nose-towards-edge = boardslide. TU3 data/code
as ported; not verified against the real game. New startup line TRAJECTORY (radius 0.2, displacement 0.85, lock distance). Skeleton+10960 writer found: SkeletonState::UpdateAnimRecord
82BEBF88 (animation COM = pose parts x record mass fractions), matching the port; 36 stronger-turn Easy cases give FS_LIP / FS_BOARD, no noseslide.
(13) USER REQUEST 2026-10-29: the "Nate pop" (a consistent TU3 bug-pop; crail pop and seatbelt pop already work in the port, Nate pop does
not, user suspects a Rust-copied physics interaction). Video https://youtu.be/GxzZrdWfoiE?t=204, pop at 3:26. YouTube blocks playback and
yt-dlp without sign-in cookies (not used); waiting on the user for the clip file or the inputs before briefing an agent. yt-dlp + Deno
installed via winget (user approved). A read-only Invidious fetch of the description was denied by the permission classifier as bot-check
circumvention; do not route around it. UPDATE: the user supplied the clip locally; investigation and status in item (15).
Open items in research/TRICK_PARITY.md.
Open: the air-mount landing (`offboard_air_mount`) still bounces PhysicsGround <-> PhysicsAir once before riding (was twice; not investigated).
Hands: DONE on branch codex/hand-curl-wip (worktree M:\Skate 3 Modding and saves\Native build\cpp-wt-hand-curl, commit 0210feb on Codex's 83a031f / 9349a20):
TU3 blend-pose finger animation (DispatchHandsFaceAnim 82593318, SkaterLeft/RightHand.abin POSES + RIG_TPOSE, corrected RAW decode QuatDecompress 8258AD20);
113/113 ctest serially, 36 scripts x 3 setups identical physics. NOT merged, awaiting the user. Dry-run merge into main: only HANDOFF.md conflicts. After a merge,
regenerate private/skater-skinned.s3skater as S3SKTR06 in the main checkout (worktree README "Hands"), else RETAIL_HANDS unavailable (bind-pose fingers).
BUTT FIX DONE (commit 42bae47 on codex/hand-curl-wip): TU3 presentation helper/twist joints 82474A80 (from 8278CBA0; twist 82475080 x8, shoulder 82475298,
up-leg 824756E0; SkaterPresentationDB RIG_TPOSE; Attribulator animation/twistbones arm -0.55, forearm -0.5, forearm1 -0.3, up-leg -0.9). Side / back crouch
captures match S3SKTR05; 114/114 ctest; 36 scripts x 3 configs identical physics. Branch READY, NOT merged: awaiting the user (only HANDOFF.md conflicts).
(14) BOARD OFFSET OWNERS (Claude subagent, 2026-10-29, uncommitted, from the TU3 listing, no Rust): new tools/deck_viewer/board_offset_owners.hpp ports
UpdateOffboardAdjust 82BD8F10 (+ GetIKHandToAnimHandMapping 82BF1A78), UpdateLandingOnSkateboardAdjust 82BDCC28 (Processed2476 bit 8 AND bit 16 clear;
translation y negated by VECFLOAT_NEG_ONE as in TU3) and UpdateLandingAdjust 82BD9028 (state Skeleton16512..16544, physics_animation LandingAdjust*,
Processed2524 = PhysOut_Filtered+0), wired in main.cpp's ProcessData block in TU3 order (82BD8D40..8D88); TickOutput gained com_weights for Skeleton10960
(82BEBF88, post-offset). Also: the skeleton root now reads drive frame 0 after the offset (Skeleton11728 copy 82BD8DEC -> UpdateRootTransforms 82BE0318)
and so does the wipeout deck-error board target (Processed+0 82BDDB5C -> 82D909B0); without the latter all darkslides wiped out. Flags: --host-offset-owners
(old behaviour; reproduces 37/37 baseline logs), singly --host-offboard-adjust / --host-landing-on-board-adjust / --host-landing-adjust / --host-root-board;
--board-offset-trace. Build build-vulkan-debug Release clean; CTest known_air|grind|state_selector 6/6. 37 scripts --hidden: all exit 0, 0 diagnostics, 22 change
(hippy_jump 3.76 vs 4.18 m/s, walk/throw remounts one extra hop, ride_ollie_kickflip 0.86 vs 1.15). Matrix: flips / tipslides unchanged, 7 grind cases change
(BS_FEEBLE no longer reached in b_240_0_L18). README "Board offset owners", TRICK_PARITY "Port bugs fixed". Still HOST: Skitching 82D4A0C0, Processed2768 /
2468 bits 11..12 from the post-offset copy, the hook-body half of 82D38630. NOT verified in play.
(15) NATE POP (Claude subagent, 2026-10-29, uncommitted): NOT REPRODUCED. User supplied the tutorial (local mp4); inputs decoded from its 60 fps
overlay: late heelflip flicked late (L_F_Heelflip) landing into a nose manual (right stick ~0.7 up), the manual revert SlideFs180 at the landing,
RB held, N_360Hardflip out of the manual; in the video the manual board pitches to ~80 deg and stands vertical at the pop (~0.77 s air).
Narration (rough local dictation): "a delayed flip into a manual ... barely land ... if you jump the board tweaks out". Port: one tick
separates "late flip done 2 ticks before the landing -> normal manual" from "animated board still rolled > 45 deg at contact -> run-out"
(82D90AB8 trick thresholds); the rest (NoseManualRevert -> RevertGround -> GroundAnimation pop 3.75 m/s -> 0.82 s KnownAir -> DarkCatch) runs,
but the manual pitch stays ~6 deg. Open: what holds the board near vertical in TU3's manual (not found). Scratch cases / overlay table /
transcript are in the session scratchpad (natepop/), not in the repo. Ported on the way, from the TU3 listing (README "Ground riding" ->
"Collision response", "State selection and KnownAir"): (a) ProcessData 82BD8E54..8E88 publishes Processed2472 bit 17 (SkeletonCollision+4070) and
Processed736 (Skeleton16272 while +4077) from the wipeout owner's post-physics observation; (b) 82D944E8 collision response
(ground_riding.hpp collision_response, physics_collision settings) in PhysicsGround / GroundAnimation / SlideGround / PhysicsAir (tag 15);
(c) PhysicsAir 82D349A4..34A48: 82BDE600 placement on the COM trajectory, UpdateSkateboard 82D34AB0 (CalcVelFromJump -> 82C04168 for
Processed2576 < 12 off the COM trajectory). Flags --host-skeleton-collision / --host-physics-air-board (both: 37/37 identical to
ob/all_owners), --collision-response-trace. Build build-vulkan-debug Release clean; CTest ground_riding|slide_revert|wallride|wipeout|
state_selector|air_trajectory|known_air|grind 17/17 (ground_riding_stock_settings now checks 82D944E8 cases). 37 scripts: all exit 0,
0 diagnostics, 24 change: a foot / leg against a wall face pushes the board away at 1 m/s (most share one toe contact on the default ride
line, ending several runs Bumped), six off-board exits use the COM placement, trick_tour's pop shuvit gets one CalcVelFromJump tick,
surface_water only prints bit 17. Matrix (TRICK_PARITY "Port bugs fixed"): flips 30/30 land; ledge1504 18/18 and the tipslide setups now
lose their grinds because their spawns rest the foot on the ledge side (re-author the spawns); slide_flipout reaches the planter
differently. The skater-world contact fidelity (collision modes 82D911A8: PhysicsGround Enter requests 6 -> EnterState 5 ->
SetUpNormalCollision 82BE70D8, i.e. normal collision while riding) is INFERRED equal to the port's fixed setup. NOT verified in play.
(16) Claude, after verifying (14) and (15): rebuilt, 37 scripts both ways (host flags reproduce ob/all_owners exactly; 24 change with the new
default). The ride_ollie_kickflip "Bumped" is a real toe contact (part 19) with the low planter beside the default ride line (x ~294.5-294.75,
tick 337), not a phantom. Re-authored: tipslide_cases (spawn 265.88 / 265.9, BS_TAILSLIDE in both modes) and ledge1504_cases (spawn 265.9,
grinds again with the response on). slide_flipout_cases now say to run with --host-skeleton-collision --host-physics-air-board; they still
reach FS_BLUNT and At90 / AtN90, but run out on the drop since the root reads the post-offset board (--host-root-board lands them).
USER PLAYTEST 2026-10-29 evening (build-play snapshot): the collision response (82D944E8) "feels correct" -> stays ON by default. Remount
session played (test 3), feedback pending. Still pending: commit approval.
(19) NATE POP LEAD (Claude, listing only, 2026-10-29 evening; not yet tested): TU3 KnownAir landing order is the same as the port's
(82D90358 runs from KnownAir/PhysicsAir UpdatePostPhysics 82D3662C / 82D34E74, and CalcSuggestedState's KnownAir branch lands a DangerZone
board into GroundAnimation 103 unless a run-out request comes first), so the gap is the board's closing speed at a mid-flip contact
(port: 2.9 m/s at flick 188, 4.2 at 189 -> run-out). TU3 Skateboard::ApplyBoardAnimation 82C041C0 (43 insns) = the 82C01878 blend THEN
Part::SetTransform 82BD4318 (453 insns) on the board part, before TargetPositionWithVelocity 82C04270 (checked: matches the port's
target_velocity). The port's blend_board (main.cpp, REF from board_animation.rs) skips SetTransform entirely. If SetTransform places the
board body at the target, TU3's KnownAir board velocity at contact is ~0 and the run-out would not fire: the "barely land". Next: decompile
82BD4318, port it into blend_board's callers (KnownAir 82BDE600, animated 82BDDA10), re-run the Nate pop sweep. Listing check: 82BD4318 loads the part's body (part+76, the same body whose +32 velocity 82C04270
writes) and stores through it and through the part transform (82BD4A00..4A18); its only calls are OrthoNormalize3x3 82AE0A40. Still to
settle: whether 82C04270's position read (skateboard..+652 -> +16) is the moved body or a stored previous pose. Agent a43addd stopped at the
user's request (PC lag while play-testing); its phase-4 batches (mx4_*, p4?) were interrupted, results incomplete.
(17) NATE POP PHASE 3 (Claude subagent, 2026-10-29, uncommitted): audited the manual / ground-riding chain against the TU3 listing
(own IDA copy sk83_tu3-natepop.i64): CalcManualEffect 82C047F0 (+ Normalize 8258DB98, AngleBetween 8296EC98, reset 82C04EEC), Enter slice
82D376F4..7750, RemoveVelIntoGroundForManual 82D37960, anti-flip 82D94190 (settings +1816 / +1896 = physics_feet AntiFlipTorqueX / Z, copied at
82D95364 / 82D95380), nudge 82D39338, apply 82C075B8, the PhysicsGround tail 82D390B4..9330 and the reckoning frame 752 / 784 (82D8D884: ground
normal 1216 + heading Processed96 at all ground callers). All match; one input fixed: the manual noise time is Processed2664 (82DB46A4, before
SetPhysicsState) instead of Player+1344 (main.cpp, both manual call sites; --host-manual-noise-time restores it; only the state-entry tick
differs and its error is clamped, so 37 scripts are identical to ob/all_np both ways). ground_riding_tests --stock also prints the anti-flip
curves. Finding: TU3's manual cannot stand the board up (ground-relative target <= 24 deg / 30 braking; D -0.8 accumulates into the
correction); port nose manuals reach -5 deg in 18 ticks, ~-17 deg after ~40. Barely-land window unchanged (188 lands, 189+ runs out). A late
LT + BackFlip before the landing becomes a tail grab in the port (no body flip), so the reckoning-tilt idea could not be exercised, and the
manual frame does not use the reckoning up anyway. Next: TU3 at the delayed landing itself (rolled board at contact, bit 15, 82D90AB8).
(20) USER PLAY TEST BUGS (Claude subagent, 2026-10-29, uncommitted, TU3 listing only): (A) a darkslide flip-out crashed the viewer
(Nonfinite board body, exit 1): the selector's PhysicsAirSecondary 202 was unsupported and the grind kept. 202 is PHYSICS_STATE_GRIND_TRICK
(inline object at Player+1716, vtable 82327174, GetId 82D33160): new tools/deck_viewer/grind_trick.hpp + main.cpp ports Enter 82D335F8,
Update 82D336F8 / UpdateSkateboard 82D33928, UpdatePostPhysics 82D33A70 (82D8F918 scale 0.5 / 2.0, deck velocity steered to 1.26 x the
motion-trajectory velocity) and Exit 82D33678; graph_skater PhysicalPhase::grind_trick = GroundAnimation's reckoning with the heading
turned by Skeleton12048 (HOST: one tick late); FilteredState 82DE5BA0 maps 202 to Air (was: prior category, so the flip-out ended back in
the darkslide cycle). `--host-grind-trick`, `--grind-trick-trace`. (B) switch / fakie dismounts (and remounts after them) exploded: the
viewer never published Processed2476 bit 2 (ProcessInput 82DB4524..4530 <- AnimOut 10370, mirrored stance), so BipedGround's root
(82BDE060) was not re-mirrored while its Enter frame (Processed192, 82BE3650) was: the first 500 root turned 180 deg, pose error
0.97 -> request 18. Now published; `--host-mirror-2476`. Repros tools/deck_viewer/trick_matrix/fix_cases.txt: a_dslide_out_330 / _345
crash -> 405 -> 202 (19 updates, board up.y -0.96 -> +0.86) -> 200 -> 201 -> 100 B_LAND_NICE, ride away; b_switch_dismount / b_fakie_dismount
wipeout (pose 0.966 / 0.985) -> stand (first-tick pose 0.0006, max 0.021); b_switch_remount rides away. Build build-vulkan-debug Release
clean (/W4 /WX). 37 scripts --hidden sequential: all exit 0, 0 diagnostics, identical to this session's pre-fix baseline both with the new
defaults and with both host flags (no script reaches 202 or a mirrored dismount); vs ob/all_np only the 3 known print-only 2472 bit 14
lines (the earlier danger latch). Matrix PAR=1 darkslide / bank_spin / tipslide / misc / switch: identical with and without the host
flags. README "Grind tricks (GrindTrick 202)", "Mirrored stance (Processed2476 bit 2)", flags; TRICK_PARITY "Port bugs fixed". NOT verified
in play; the FS darkslide on the bowl coping of the play test was not re-created (the cases are BS, same code); the "mount while riding up a
slope" report was not reproduced separately (both play-test mount wipeouts followed a mirrored dismount).

## Current UI / Reda / HUD checkpoint (2026-10-28)

User tested loading and now reports sample board-sales values, blurry/poorly aligned PCU Tour signup text, missing Reda; requests HUD work. User clarified the text concern is PCU Tour / Sign up, not pause-menu text. New supplied Xenia screenshots show compact sharp PCU Tour/Sign up + D-pad icon, and a blue world arrow above Reda outside signup range. Preserve prior loading fixes and no new uploads.

FIXED/TESTED: AptInstance::goto_frame skipped actions when seeking the current frame. core_menu explicitly gotoAndPlay(welcome=0) expects original Stop at frame0; skipping it ran into progress frame10 and authored sample sales 307850 / Goal4/7. Now queues destination actions even on same-frame goto. Original core_menu bytecode dictionary at49076 and constructor49350 verified gotoAndPlay; panel char39 frames0/10/20 each have Stop. Crossbar regression checks finish uses supplied -5220 then new-career welcome stays at frame0. Fresh career has zero sales; no fabricated milestone/progression added.

PCU prompt root causes RECOVERED: TU3 825D6BE8..6C24 compares APT Futura Shadow (8220BD44), pairs native futuraheavy (8220BD54), stores +1/0 offsets. 82CA2064..2108 first draws black shadow coverage, then sharp foreground +1 text X. C++ previously drew only tinted blurry shadow atlas. Renderer now draws both original atlases. Raw scalar disassembly saved private/menu/shadow-font-native.txt and shadow-font-draw.txt; VMX operands not trusted. Original actionoverlay2 also explicitly sets autoSize=center; C++ only supported left. Implemented center/right anchor-preserving autosize; original SetSymbol now positions D-pad next to text using -4-width/2 (byte FC is signed -4). Added original prompt geometry/anchor/font-pair regression checks (need latest rebuild after overlay_player accessor). First font-pair/center fix screenshot private/menu/prompt-font-fixed.png visually checked: sharp text + correctly adjacent icon, no Vulkan validation messages. Camera in this finite shot differs from user's capture; no claim pixel-identical.

Native font scale recovered from owned fe_fonts class FECFBCAF356518C4: ScaleX/ScaleY .028 (bold), .022 (overprint), offsets0; AptName via hash340832CCFD9FDEB4; FileName determines bitmap bank. PauseMenuHost now reads native VLT font aliases/scales from private/game-data/big/db.big rather than inferring from Family/point size. FuturaOuterGlow correctly aliases futurashadow WITHOUT shadow/heavy pairing (pair only Futura Shadow). AptFontBinding optional native layout; generic bitmap-only tests retain historical inferred em fallback. Final ALL_BUILD Release PASS (private/hud-data/build-current.log), all77 configured CTests PASS (private/hud-data/ctest-current.log). Latest prompt/center/shadow tests passed. One test initially used unsigned252 for AS2 byteFC; corrected to signed-4; implementation already decoded it correctly. An intermediate build linked tests against an old asset library after adding overlay_player mid-build; full rebuild resolved. Fresh native font prompt and welcome screenshots have zero Vulkan validation messages and were visually inspected. See research/FRONTEND_TEXT_AND_NPC_PARITY.md.

HUD: NEW assets/trick_display.hpp/.cpp runs original trickdisplay2 movie/scripts, original typed bindings and event edges. No host-drawn imitation. Included in PauseMenuHost behind other UI, paused/suppressed during FE/loading; stays hidden when scoring provider unavailable. Fixture UI test PASSED: visible Kickflip, sequence1,234, line12,345, original geometry; hidden authored samples excluded; no missing host calls. Live scoring backend is STILL NOT CONNECTED, so this is not a working gameplay score HUD yet. Need publish existing native motion.score_packet with true collector/session/timers/tuning, not gesture guesses. Original movie tests added to CTest (77 total). 77/77 passed after first font/center patch, before latest VLT-scale/accessor changes. Full campaign/live completion still absent.

Reda: owned marquee.big recipe giovanni_reda successfully extracted using read-only Rust native_roster.py (only reda), source VLT class/key checked. Original global spawn field555C505A36C3353A is Sk8::Challenge::tGlobalSpawnCharacterInfo stride40, references livingworld_entity class60D703C77CAB1631/key436B0C8B457D30B7 (giovanni_reda), locator ftl_univ_02_challengelocator_01 at294.6410217,74.1170578,-432.6013184. Original skin/geometry/materials converted to private/npcs/reda.s3skater (8530vertices,14677triangles,9materials,9textures); library GLB/recipe/manifest/provenance under private/npcs/library and source/work there. Native-frame conversion initially failed wrong rx2 parser dir; corrected to reference tools/vendor/skate3_anim. Waiting motion evidence: motiongraph_marquee.xml Idle -> PlayRemappedAnimation(IdleBasicCyc), first two authored remaps IP_WNDR_STND_IDLE1_0_CYC / IDLE2. AI marquee.xml locks to position and has ProTrackSkater / ProWaitingForSkater; these native actor behaviours are not ported. Model extraction is NOT spawned/animated yet. Actor needs original lifecycle and waiting motion; do not place fake T-pose/borrow player mesh. livingworld_entity_animation marquee key66F08967879F825C references state/livingworldentities/marquee/motiongraph_marquee.xml and IdleBasicCyc records. Signup indicator chain follow -> ribbon_spline followarrow, private/npcs/follow-indicator.json + followarrow.json. Blue arrow is a world ribbon, not an arbitrary APT icon. Still needs geometry, visibility/range and NPC head attachment.

## Latest Codex checkpoint - loading / HUD (2026-10-28)

User corrected fork to NEW BRANCH. Publication is COMPLETE: [playtest/current-build-2026-10-28](https://github.com/l-S4M-l/skate3-cpp/tree/playtest/current-build-2026-10-28), commit 118da5002300ab785fdab0cc5c84747f795c8ad8. Exact audited source snapshot; main untouched; private assets/generated code/binaries excluded. All subsequent fixes below are LOCAL and are not authorized for automatic upload. This paragraph supersedes historical no-publication/pending-fork notes below.

Current user priority after publication: teleport loading stutters and duration, then original trick-display HUD. User tested and confirms loading is better and no longer freezes, but still visibly stutters when the map loads and takes too long. Do NOT resume the older physics priority list below. Preserve other contributor changes.

LOCAL loading changes: retain Vulkan renderer/window across district reloads; keep original loader alive during GPU uploads and graph setup; pure CPU work offloaded; 16 MiB transfer batches with UI presentation only after submission completes; independent map pipeline creation on worker (queue/command pool remain render thread); move district/character textures rather than deep copy; selected environment textures uploaded without copying; preserve original movie animation phase/outro. Added shared localization ownership to AptMovieContext because the moved loading player otherwise outlives its old host/localizer. Physics algorithms unchanged.

VERIFIED loading milestone (2026-10-28): root causes measured. Old district GPU texture destruction took ~448 ms without presentation; now yields every ~8 ms after detaching map descriptors. CPU texture/mesh cleanup and collision fingerprint run on workers. Map shader compilation cost ~5.95 seconds per district. Dedicated Vulkan pipeline cache retained across districts and persisted at ignored private/vulkan-pipeline.cache; length/hash and device/vendor/cache UUID checked; corrupt/stale cache starts empty; optional writes use atomic replacement. Queue/command-pool work remains on render thread; shaders/rendering unchanged. Reference: https://docs.vulkan.org/refpages/latest/refpages/source/vkCreatePipelineCache.html

Final warm-cache University -> Downtown Aletown smoke: viewer load 3.774 / 5.242 seconds; loader max gaps 38.10 / 45.54 ms; first 60 gameplay frames max 4.03 / 21.85 ms. Compared with earlier uncached viewer loads 9.25 / 10.49 seconds and intermediate 532 ms district gap. Zero Vulkan validation messages in both worlds/loader, clean shutdown, graph diagnostics zero. private/loading-final-travel.png visually checked: Downtown/skater/board rendered. First encounter still compiles (~6 seconds); warm compile stage ~0.25-0.38 seconds. Not hitch-free or hardware parity; other districts not yet verified. Cold cache run overlapped build, not a clean benchmark; final warm run did not overlap builds/tests.

Fresh ALL_BUILD Release x64 /m:1 PASS, zero warnings/errors (private/loading-final-build.log). Configured CTest Release 76/76 PASS (private/loading-final-ctest.log); existing optional input-dependent skips retained. Corrupt cache payload test rejected bytes (pipeline_cache bytes=0), recompiled and completed 60-frame validation smoke with zero messages (private/loading-cache-corrupt.log). Valid two-district cache restored afterwards from private/vulkan-pipeline.valid-backup. Initial profiling build failed for missing iostream include; fixed; final checks passed. No loading fixes uploaded. HUD remains outstanding.


HUD research: original trickdisplay2.apt (+ geo/const/rx2/imports) exists under work/retail-ui/authored/source/screens/hud2; 87 characters, 16 ms ticks. Original script/native binding reports at private/hud-data; docs/systems/HUD_SYSTEM.md and research/HUD_DATA.md. No live C++ scoring backend or HUD implementation yet. Existing GraphSkater motion.score_packet carries authored descriptor/grab names/flags; publish that typed packet rather than awarding points from gestures. Rust hud_runtime.rs/scoring_runtime and skate-core scoring are read-only references, require game/XEX checks. Verified original script expects GetGeneralInfo array [score, formatted score, sketchy, clean, timer, line score, formatted line score]; ScreenShow, UpdateMultiplier/UpdateTrickScoring/UpdateStance/RefreshTrickName/CurrentTrickModified/CloseTrickDisplay; event11 UpdateLineDisplay. Never repeatedly seek line timer at same truncated second. No fabricated points, sample HUD, or raw clip names. Base-XEX/TU3 identity warning remains. Headless IDA currently exits before scripts; local Capstone scalar decode available (not reliable generic VMX128).

## 0. Claude session summary (2026-10-28, newest first; details are the dated bullets further down)

HEAD 1021b2b on playtest/pause-menu-plus-main plus UNCOMMITTED work from this session (no push; backup of the pre-merge tree: branch backup/pre-467622b-merge).
Done and checked (ctest 76/76, scripted screenshots): merge of origin/main 467622b; Locations tab with all seven retail groups, retail order and counts; cross-district
teleports (Downtown, Industrial, SkateSchool) with the window kept open; per-district sky and sun/fog (render_locations follows the map); original loading screen (tiploader +
autosave wheel, stats panel) animated during loads, faded out, shown at first launch; bold FE text widths (em 36 px, INFERRED) and exact helper-text wrap; retail camera:
sweep, drop predictor, wall avoidance, shake (all differential-tested against the Rust camera).
Known gaps (each is explained in its dated bullet): the last 2-3 s of a district load are a still frame (GPU upload and skater setup run on the render thread); stats rows are
zero placeholders; skate.Park rows are not travelable and have no description; Maloof/Black Box have no converted maps; the 36 px em is not derived from the native routine;
camera states manual/grind/wipeout/offboard and the look stick are not ported; the camera and these menus have not been confirmed by the user in play.
User priority order (do not reorder without asking): 1) skater/board/foot IK and the ollie animation (floaty ollie, jiggle, clipping, turning lean from ankles), 2) friction/endless
roll and phantom acceleration, 3) fakie/switch, skitching, manuals, 4) remaining camera states. Rules: parity build (menus exactly like the game, from game data), no
commit/push without approval, Rust recomp read-only, do not touch RPCS3, report verified / inferred / incomplete / untested separately.
Launch: build-vulkan-debug\tools\deck_viewer\Release\skate3_deck_viewer.exe private\board-v4.s3deck private\University.skate --physical-skater --mission-inspect ftl_univ_02 --menu-open 0 --no-vsync
(VIEW_SKATER.cmd exits immediately here: its PowerShell script launch was not diagnosed). Scripted menu runs: --mission-entry-input "FRAME:pause,...select,tab_next,down" with --frames N --screenshot PNG.

FREE PLAY WORK SUMMARY (Claude, 2026-10-28; details in the dated bullets below and in research/FREEPLAY_SYSTEMS_CATALOG.md): DONE and pushed on playtest/pause-menu-plus-main (ctest 101/101): Free Play options screen (original freeskate_options movie, sliders store values only), Career `SoloFreeskate` row -> skater picker (original cas/spawnskater movie, 38-name roster list with retail headers/spellings/colours/icons) -> X Settings -> options; picker opens inside the retail character-creator set (DIST_CreateSakter packed to private/cas/CreateSkater.skate) with the skater in the retail CAS_STAND pose from cac_viewer_male.abin (deltas over the CAC bind pose), board held upright at the right hand, per-row model swap by scene reload (32 pros converted, with fingers in pros_f), Go Skate! restarts the map as the chosen skater; fingers driven by the CAS_STAND finger tracks for pros. KNOWN GAPS: sliders drive nothing (no pedestrian/traffic runtime: population data located, see 'LIVING WORLD' bullets), The Legend has no finger joints, board-grip hand pose not identified, each skater swap is a ~1 s reload, camera/lighting approximate, pose frame 125 only (no idle loop), skater roster beyond the first 11 names is inferred. USER RULE: document everything in the handoff + research catalogue.
STANDING USER INSTRUCTION (2026-10-28): everything we work on must be parsed and catalogued, with how it works, in this handoff and in research/. The Free Play pieces are catalogued in [research/FREEPLAY_SYSTEMS_CATALOG.md](research/FREEPLAY_SYSTEMS_CATALOG.md); keep that file and the dated bullets below current whenever one of them changes, and add a catalogue entry for every new system (data format, native service contract, host port, evidence label, gaps).

## 0b. Free Play options / skater picker / trick feed (Claude, 2026-10-28, newest first)
- FREE PLAY OPTIONS SCREEN (user: 'start on freeplay mechanics, cars and pedestrian amount sliders and a skater picker'): NEW assets/freeskate_options.hpp/.cpp (`FreeSkateOptionsScreen`, `FreeSkateOptionsModel`) runs the ORIGINAL source/screens/main/freeskate_options movie and its imported panel/highlight_selector/highlight_slider controls; native `_global.FreeSkateOption.{GetTrafficSetting,GetPedestrianSetting,GetAISkatersSetting,GetSelection}` come from the model; up/down move the row (SetState(999) = UpdateSelection), left/right change the value (SetState(0/1/2) = Refresh*). PauseMenuHost owns it (`freeskate_options_screen()`, `freeskate_options_model()`, pad routed to it while open). Debug entry: `--freeskate-options`. Verified: test `freeskate_options_authored_ui` (text Free Play / Traffic / Pedestrians / A.I. Skaters / Back, 'Medium traffic' -> 'High traffic', value changes) and a screenshot (private/freeskate-options.png) with the original art. HOST/INFERRED: defaults (5/5/on), the 0..10 slider range (movie SetNumBars 10), no audio. CAREER PAUSE MENU ROUTE (user request: 'tie the freeplay into the pause menu freeplay button'): the Career crossbar row `SoloFreeskate` (Career > Main, tab 0, after SkateFeed) now also pushes this screen (test walks the Career crossbar to it, selects, pops with B). INFERRED: the native row may also switch the game mode / pick a location; that is not traced. CROSSBAR ROUTE (INFERRED): in FreePlay mode the `SoloFreeskateOptions` crossbar row (TU3 row table 0x206c44) now pushes the screen (PauseFrontEnd::State::free_skate_options, A on the row; B pops back to the crossbar); test freeskate_options_authored_ui walks the real FreePlay crossbar to the row, selects and pops. Only the row name is the evidence: the TU3 `sub_826004A8` case for it is NOT traced, and the Career `SoloFreeskate` row (game-mode switch) is not routed. The settings drive nothing: there are no cars, pedestrians or AI skaters in the viewer, so a traffic/pedestrian/AI spawner has to be built and read `freeskate_options_model()`.
- TRAFFIC / PEDESTRIAN / AI SKATER SPAWNER (scoped 2026-10-28, NOT started): no data path exists yet. What is known: FreeSkateOption natives `GetTrafficSetting/GetPedestrianSetting/GetAISkatersSetting` (TU3 825AD680 family, research/PARTIAL_DEBUG_SYMBOLS.md); living world entity classes (livingworld_entity, state/livingworldentities/*/motiongraph_*.xml, LivingWorld::AnimMan 826B61E0 for pedestrians/vehicles/hands/faces, research/ANIMATION_GRAPH.md:383); character recipes come from content/marquee.big (the Reda extraction in research/FRONTEND_TEXT_AND_NPC_PARITY.md). What is missing: a living-world actor runtime (the Reda model is a static mesh, no NPC behaviour/navigation), pedestrian/vehicle recipe tables and spawn/nav data per district, vehicle models and physics. Suggested order: (1) extract pedestrian + vehicle recipe lists and the per-level spawn/path data from the attribute database (db.big) and the level files; (2) NPC actor with the stock motion graph (Idle/Walk) driven by the existing GraphSkater/anim stack; (3) a spawner that scales counts by freeskate_options_model() traffic/pedestrians (0..10) and ai_skaters; (4) vehicles last.
- LIVING WORLD DATA INVENTORY (Claude, 2026-10-28; step 1 of the spawner plan, read-only; full game data at G:/Skate 3 recomp/data; reader: the old recomp project's tools/owned_game/big.py BigArchive, under G:/Skate 3 recomp/skate 3 recomp/target/release-packages/20261024-200354-6868/setup-source): content/livingworld.big (27 MB, 715 files) = 196 pedestrian model files under livingworld/model (female_adult_1..3, female_business_*, granny, skater, teenager, tourist; male_adult/bum/business/jock/securityguard/skater/teenager/worker, ambassadors, big_black_lw ...), 217 textures, recipes data/content/recipe/livingworld/*.recipe+.xml (95 incl. zprop_* props) and data/content/recipe/vehicle/*.recipe (suv_01/02, sedan_4door_02/03, older_sedan_01, pickup_truck_01/02, muscle_car_01, sports_car_01/02, fourdoor_sedan_01, taxi_sedan_01 ...) with 112 vehicle rx2 (models/textures). big/miscload.big holds the AI/behaviour data: data/state/livingworldentities/pedestrian/{Pedestrian.stategraph, MotionGraph_Pedestrian.stategraph (153 KB), aigraph/pedestrian_*.xml (wander, wanderonroad, wanderfollow, usecrosswalk, scatter/flee, chase, alert, greet, observe ...), motiongraph/motiongraph_{idle,walk,strafe,sit,atm,vend,waterfountain,newspaperbox,converse,avoid,collision ...}.xml, plugin/*.xml}, data/livingworld/PluginDescriptor/*.xml (gatheringplace_01..04, sit, useatm, usevendingmachine, usetrashbin, usenewspaperbox, usewaterfountain, lookat, conversation, spectate), data/state/livingworldentities/vehicle/Vehicle.{xml,stategraph}, anim banks data/anim/Pedestrian{SkeletonPres,SkeletonSim,FaceRegular,FaceFull,LeftHandRegular}.abin and VehiclesDB.abin; scene.big has CROWD_*_CLAPPING anims. NOT FOUND YET: where the per-district placement lives (pedestrian spawn points, waypoints/crosswalks, gathering places, road/traffic paths, population counts): not in db.big (only challenge_local_data/stategraph/progression/skater collections; freeskate_* local data are 36-byte stubs), not visible in the worldDIST_* .xsf stream names, and content/global_locators only has BAM/PARK .rx2 (+DLC .loc). Next: search the .xsf streams / rx2 locator files for waypoint/gathering/spawner records, and the TU3 image for the LivingWorld spawner (AnimMan 826B61E0) and the FreeSkateOption setters (825AD680 family). The pedestrian stategraphs use the same format as the skater's, so the existing anim stategraph/MotionGraph engine is the intended runtime.
- LIVING WORLD PLACEMENT FOUND (Claude, 2026-10-28, step 1b, read-only): the per-district population lives in the district `cSim_*.xsf` streams as WORLD-PAINTER REGION LAYERS (RW4 arenas, ATOC processor 0xAB329A6A, record types 0x00EB000F layer / 0x00EB0010 quadtree / 0x00EB0011 key table): layers `livingworld_npc_census`, `livingworld_vehicle_census`, `livingworld_security_guard_areas`, `livingworld_dmo_safety`, plus districts, district_locations, services, audio_*. Each tile holds a quadtree of axis-aligned (x,z) boxes whose leaves index u64 vault keys. Reader (already written, Python, in the OLD recomp project, read-only reference): setup-source/tools/asset_pipeline/audio_formats.py `region_layers` / `region_key`, stream reading via tools/vendor/university/tools/vanilla_map_extraction/tools/skate3_streams.py (`read_atoc` on the `_Sim.xst` index + `read_sfil` per cSim_*.xsf) as used by audio_export.py `regions()`. Result for DIST_University: npc census 131 tile layers with 2 distinct keys (445CE02DD9797B7B, BDBD9B6F39FCBA81), vehicle census 74 tile layers with 1 key (CF4DF7676CDC60DE), security guard areas 15 layers with no key (empty). The key BDBD9B6F39FCBA81 ('university') resolves in db.big skatercollections (converted with the old project's tools/asset_pipeline/vlt.py `convert`, names from names.txt) to three records: class D4DD1D82B9981BC5 `tLWGroupEntry` (-> the group), class 1B7BA2772F011BCD `tLWCensusEntry` {group ref D4DD..., key BDBD..., count word 0x0000000F = 15 (INFERRED population cap)} and class ADCB4D6BD3B4F85E = a 23-entry RefSpec array of `livingworld_entity` (class 60D703C77CAB1631) keys = the pedestrian types for that census. The livingworld_entity class has `pedestrians` and `vehicles` default records in skatercollections (Pedestrian.xml, Vehicle.xml behaviour files, tLWRefspecProbabilityPair etc.). STILL MISSING: the 23 pedestrian entity records themselves (keys like 798CB224ED7FBFEE, 05F662F7109BDEDE ... are NOT in the shipped db.big skatercollections, which is a stripped 6849-row vault; one key 53C695D266193035 matches hash64('female_granny_1'), so entity keys are recipe-name hashes and the other 22 are different names/hashes still to be brute-forced against the livingworld.big recipe/model names and the TU3 string tables), CF4DF7676CDC60DE (vehicle census) and 445CE02DD9797B7B were not in db.big at all (maybe defined by DLC/world vaults), and the Sim.xss/Pres.xss/Tex.xss sidecars were not read. Pedestrian recipes use LOD 0 and 2 models with `pedestrian_high_stamp` materials (the same recipe/CAS pipeline as the skater: tools/asset_pipeline character_glb.py). To continue: (a) port region_layers/region_key + the stream reader into this repo as a converter (e.g. tools/livingworld/extract_regions.py writing private/livingworld/<district>.json), (b) brute-force the entity key names, (c) convert pedestrian recipes to .s3skater via the existing CAS path (private/npcs/reda.s3skater was made this way), (d) run MotionGraph_Pedestrian.stategraph with the anim engine.
- LIVING WORLD NAMES + EXTRACTOR (Claude, 2026-10-28): NEW tools/livingworld/extract_regions.py (read-only; `--setup-source <old recomp setup-source> --game-root "G:/Skate 3 recomp/data" --district University|DownTown|Industrial|... --out private/livingworld/<d>.regions.json`) dumps every region layer of a district. Run for University/DownTown/Industrial (outputs in private/livingworld, not committed): npc census 131/132/135 tile layers, vehicle census 74/73/64. Census keys resolve in db.big skatercollections to records whose parent is the district ('university', 'downtown', 'industrial'; vehicle census records have parent 'sk83'); some keys do not resolve (University 445CE02DD9797B7B and vehicle CF4DF7676CDC60DE, DownTown 48700C9F676B9006/5B6A0051DD6A295C/89161112121BE2AA, Industrial 5B6A0051DD6A295C/647C0AA898F5BFDF; 5B6A0051DD6A295C is shared and also appears in the default `pedestrians` record, probably an empty/default census). ENTITY KEY NAMES SOLVED by brute force against hash64 (same hash as vlt.py): the University group's livingworld_entity keys are NOT recipe names but `<kind>_<gender>NN`: skater_male01..03, skater_female01..03, tourist_male01..03, tourist_female01, tourist_female_02 (sic), jock01..03, bum03, male_ambassador_big, female_granny_1 (this one equals the recipe name). 6 of 23 are still unnamed (15945E1B6DB9452D, 29EADB807F46EDF6, 3457C13FE6D128F1, 7DB714D7E9275D53, 81518F0EDAFE70A6, 9552F72295129362); the entity records themselves (model/recipe link, Pedestrian.xml graph, probability) are not in the shipped skatercollections, so the entity-name -> livingworld.big recipe mapping (e.g. tourist_male01 -> male_tourist_1) is INFERRED by name until a record is found. Census cap 15 for University is the tLWCensusEntry word (INFERRED meaning). Next: convert pedestrian recipes to .s3skater through the CAS path, run MotionGraph_Pedestrian.stategraph, then the spawner.
- PEDESTRIAN MODEL PARSE CHECK (Claude, 2026-10-28): livingworld.big model data/content/livingworld/model/male_bum_1/Rostral/0x000013e503e38811.rx2 (LOD0, 87 KB) parses with the old project's tools/asset_pipeline/retail_character.RX2.parse_rx2: 1 mesh, 2192 vertices, 3400 triangles, positions/uvs/normals (derived)/tangents/binormals, 35 used bones with 4-bone skin indices/weights; LOD2 is 0x000013e603e38811.rx2. Recipe XML gives the material (pedestrian_high_stamp: diffuse + normal rx2 textures from livingworld/texture/<id>.rx2). Conversion path to a viewer bundle is NOT written: glb_to_skater.py needs a GLB (the old pipeline's character_glb.convert builds it from the recipe + a skeleton) and S3SKTR04 carries joints + 4 weights per vertex for posing; the pedestrian skeleton is data/anim/PedestrianSkeletonPres.abin (miscload.big) with sim skeleton PedestrianSkeletonSim.abin. Next: write tools/livingworld/convert_pedestrian.py (RX2 mesh + PedestrianSkeletonPres joints -> S3SKTR04), load one in the viewer in the bind pose, then drive it with the Pedestrian motion graph.
- SKATER PICKER = cas/spawnskater (Claude, 2026-10-28; user: 'in between the screen for picking the amount of peds and cars and the pause menu there is a skater picking menu'): NEW assets/spawn_skater.hpp/.cpp (`SpawnSkaterScreen`, `SpawnSkaterModel`) runs the ORIGINAL source/screens/cas/spawnskater movie (menu_picker, panel, scrollbar). Movie contract (from its script): `_global.SkaterSpawner.GetScreenMode` (spawnskater.eScreenMode_SkateWith=100, eScreenMode_Freeskate=200, eScreenMode_DemoPublic=300), `GetSkatersData` = [count, names[], isHeader[], isSpawned[]], `GetLastMenuHighlightIndex`; Freeskate mode header ID_FREEPLAY_HEADER ('Free Play'), button help B Back / A 'Go Skate!' (ID_FREEPLAY_ACTION) / X 'Settings' (ID_FREESKATEOPTION_SETTING_TITLE) - so the options (traffic/pedestrians/AI skaters) screen is entered with X from the picker, A starts free skate; SkateWith mode adds X 'Dismiss skater' and a gamercard line; up to 14 rows (kMaxVisibleMenuItems) with a scrollbar. Wiring (PauseFrontEnd): Career `SoloFreeskate` row -> picker; X -> options (picker closes, B returns to picker); A = Go Skate! closes the pause menu (selection stored in `SpawnSkaterModel::chosen`, NOT applied: the viewer cannot swap the skater yet); B -> crossbar; Free Play mode row `SoloFreeskateOptions` -> options directly. Verified: test freeskate_options_authored_ui walks Career crossbar -> picker -> X -> options -> B -> picker -> B -> crossbar, and the picker lists 38 names with the original art (private/spawn-picker3.png). ROSTER (INFERRED): rows come from private/menu/skater-roster.txt written by tools/skater_roster.py (every named person recipe in marquee.big: 38 pros/specials, e.g. Eric Koston, Chris Cole, Danny Way, Rob Dyrdek ...; names are title-cased recipe names, not the localized FE names, and the native selection/order/unlocks come from pro_skaters vault records that are not in the shipped db.big). marquee.big also has ai_skater_01..09 recipes = the A.I. Skaters setting's actors. PRO SWAP (user: 'in the screenshot i sent it has pros u can pick from'): picking a row and pressing Go Skate! now reloads the map with that skater's skinned model. NEW tools/convert_pros.py (old recomp project pipeline native_roster.prepare for recipe -> character.glb, then tools/glb_to_skater.py --skinned-character --native-frames with --rx2-model-root private/npcs/pros/work/<recipe>/models) wrote private/npcs/pros/<recipe>.s3skater for all 32 roster pros (not committed; run `python tools/convert_pros.py --setup-source <old setup-source> --game-root "G:/Skate 3 recomp"`, ~3 min). deck_viewer main.cpp: `MapTravelRequest::character`; on `SpawnSkaterModel::chosen` the viewer carries window/renderer/menu, restarts with `--character <model>` on the same map ('The Legend' = private/skater-skinned.s3skater), dropping any scripted menu input; the skater respawns at the map spawn (HOST). Verified: scripted menu run Career > Free Play > 13 downs > A reloads with Eric Koston (8364 vertices, 35 joints, physical skater and board work; screenshot private/pro-swap.png). Pros share the player's skeleton (same 35 joints). KNOWN: Koston's shirt renders very bright/white (possibly authored, material/exposure not checked); other pros not eyeballed; animation style / pro-specific stance and the 'You' skater's custom look are not applied; no persistence of the chosen skater between launches; a pick that has no converted model prints SKATER_PICKER hint and does nothing.
WAITING LOOPS RIPPED AND PLAYING (Claude, 2026-10-28; user: 'rip the createaskater and freeplay waiting animations and make it work with the hands and fingers'): NEW tools/cas/bake_cas_clip.py bakes the whole 501-frame loops (30 fps, bones 0..65 = body, board and BOTH hands' fingers, deltas over the file's bind pose, trajectory zeroed) from big/miscload.big: `cac_viewer_male.abin` CAS_STAND -> private/cas/cas_stand_male.clip (the create-a-skater waiting loop), `cac_viewer_female.abin` CAS_STAND -> cas_stand_female.clip, `marquee_viewer.abin` MARQUEE_STAND -> private/cas/marquee_stand.clip (the marquee/pro waiting loop, the pro viewer used by the retail Free Play picker: INFERRED which of these the retail picker plays per skater). `sk83_marquee_viewer.abin` also has MARQUEE_STAND but only 49 decoded bones (hierarchy 131) and CAS_SINGLE_POSE_1..8: not used. Binary format 'CASC' u32 version=1, u32 bones=66, u32 frames, f32 fps, f32 bind[66][10], f32 frames[frames][66][10] (t3 q4 s3). Viewer (main.cpp, scene_picker): picks cas_stand_male.clip for The Legend and marquee_stand.clip for pros (path contains /pros; SKATE3_CAS_CLIP overrides), `update_cas_pose` is called every presented frame: time since scene start * fps, wrapped, frames blended with anim::blend_sample, then anim::add(delta, bind) -> cas_locals; the joint block and the upright-board placement (hand bone 12) both read cas_locals, so fingers, arms, head and the board in the hand follow the loop. The presentation root is frozen after 90 presented frames (`scene_root_frozen`): without it the waiting loop followed the physical skater rolling on his board and he drifted toward the camera. VERIFIED: contact sheet private/scene-loop-sheet.png (frames after 120/700/1500/2600 presented frames: stable position, breathing/weight shift/arm and finger changes). CAVEATS: the clips are authored for a hand that does not hold a board, so the board is only attached to the hand bone (no grip contact); the idle contains small hip translations (HIPS bone 1) which move the figure slightly; The Legend still has no finger joints (his hands stay rigid but the arms/body animate); female clip baked but unused (no female skater in the roster); the loop restarts at each scene reload (every highlight swap) instead of continuing.
FINGERS WORK FOR THE PROS (Claude, 2026-10-28, private/scene-fingers.png / scene-fingers-zoom.png): the plan below is implemented for the pro bundles. CORRECTIONS to the plan: the old pipeline's own `ABIN.BONE_NAMES` (131 names, character_glb.cg.ABIN) already is the game's index space: 0..31 body + board bones, 32..65 FINGERS in the CAC hierarchy order (per hand: Thumb1-3, Index1-3, Middle1-3, InHandRing + Ring1-3, InHandPinky + Pinky1-3; left 32..48, right 49..65), 66..69 the *_REPARENTED helpers (OnBoard.abin keeps those at 32..35). No invented names or order were needed. NEW tools/cas/convert_fingers.py rebuilds the bundles with all 69 joints: it re-execs character_glb.py with the REPARENTED override moved from 32..35 to 66..69 and an extended AnimSource (parents: OnBoard[:32] + CAC hierarchy[32..65] + OnBoard[32..36]; bind: OnBoard rest for 0..31, the CAC_MALE bind pose for the fingers; NOTE the module's own imports reset AnimSource when exec'd, so it is re-bound after the exec). Output private/npcs/pros_f/<recipe>.s3skater for all 32 roster pros (~4 min); main.cpp prefers pros_f over pros. tools/cas/bake_cas_pose.py now bakes bones 0..65 with a `names` line (ABIN.BONE_NAMES) and takes --right-hand-frame / --left-hand-frame to replace the finger tracks with a frame of the game's hand pose library (tools/cas/bake_hand_poses.py dumps SkaterRightHand/LeftHand.abin POSES: 62 frames = 62 hand poses on the 17-bone hand rig, same chain order as the CAC fingers: thumb, index, middle, ring, pinky). main.cpp (scene_picker): `cas_locals/cas_parents/cas_names/cas_bind_inverse` for 66 bones; every character joint is matched BY NAME to a CAC bone (`cas_joint_bone`; joints with no CAC bone fall back to the physical part) and driven as a2w * G[k] * inverse(T * CAC bind global[k]). VERIFIED: Eric Koston's fingers are articulated by the CAS_STAND finger tracks (relaxed curl, both hands: scene-fingers-zoom.png) and 65 of 69 joints are driven from the clip. Hand pose library test (private/cas/shots2/sheet.png, frames 0/8/16/24/32/40/48/56/61 of POSES applied as ACS-add deltas on the right hand): every frame produces a distinct hand shape (open, pointing, curled...), so the library applies, but WHICH frame is the board grip is unknown (not named in the data; the stategraph hand-pose attribute that selects the index is not traced). STILL OPEN: (1) 'The Legend' (private/skater-skinned.s3skater, 35 joints, no fingers) has not been rebuilt with fingers (it comes from the default-skater CAS recipe pipeline, not native_roster); (2) choose/justify the grip pose frame and place the board nose between thumb and fingers (retail: fingers wrap the nose edge); (3) gameplay (non-scene) still drives only the body joints, fingers follow the hand rigidly there (finger joints fall back to the hand part).
HOW THE GAME'S HANDS WORK (Claude, 2026-10-28, from the RX2 skeletons, the abin banks and the TU3 symbols; user: 'figure out exactly how the hands work and make it work'): (1) the character MESH is skinned to finger bones: the Arm slot's RX2 skeleton (54 bones) has per hand: Hand, Index1-3, Middle1-3, InHandPinky + Pinky1-3, InHandRing + Ring1-3, Thumb1-3 (17 joints), the Arm mesh uses 44 of them. (2) the animation rig that drives them is the 148-bone hierarchy of cac_viewer_*.abin / the player rig: bones 0..31 = body (TRAJECTORY..SKATEBOARD_ROOT 25, trucks/wheels 26..31), then LEFT-hand fingers 32..48 (parent 16 = LEFTHAND): chains of 3,3,3,4,4 joints (32-34, 35-37, 38-40, 41-44, 45-48), RIGHT-hand fingers 49..65 (parent 12 = RIGHTHAND): chains 49-51, 52-54, 55-57, 58-61, 62-65 (finger names per chain are INFERRED from the chain lengths: Index, Middle, Thumb, Pinky(+InHand), Ring(+InHand)). The CAS_STAND clip DOES carry these finger tracks (decoded bones 32..65 hold curled rotations) - that is the retail grip on the board. (3) in gameplay the hands are separate presentation rigs: data/anim/SkaterRightHand.abin and SkaterLeftHand.abin (17 bones: root + 5 chains, parents [-1,0,1,-1,3,4,-1,6,7,-1,9,10,11,-1,13,14,15], one clip `POSES` of 62 frames @ 60 fps = a library of 62 hand poses, frame index = pose id) and the *Pres variants (SkaterRightHandPres.abin / SkaterLeftHandPres.abin: only the RIG_TPOSE bind); Sk8::Actor::DispatchHandsFaceAnim (82593318) feeds them each frame; faces likewise (SkaterFacePres.abin 49 bones, 102 poses incl. AI_SKATER_01..09; SkaterFaceSimPres), pedestrians use PedestrianLeftHandRegular / PedestrianFace*, and Sk8::cLivingWorldPresPedestrianHandFaceManager (827BDEC8 InitHandAnimSys / 827BE0D0 UpdateHands / 827BE6D8 UpdateFaces / 827BEC80 EvalBlendPose). (4) WHY OUR HANDS ARE OPEN: the viewer's skinned bundles (S3SKTR04, tools/glb_to_skater.py fed by the old project's character_glb.convert) only carry the 36 OnBoard rig joints; every finger influence is folded onto the nearest mapped ancestor (retail_character.SkeletonSet.renderable_meshes resolve()), so the whole hand is one rigid joint and no finger pose can be applied. FIX PLAN: (a) rebuild the character bundles with an extended joint list (36 body joints + the 33 finger joints placed after them, finger parents = LEFTHAND 16 / RIGHTHAND 12, bind from the CAC_MALE bind pose bones 32..65; character_glb.convert needs ABIN.BONE_NAMES extended and its AnimSource replaced by parents/ref_pose of the extended rig; the hard-coded 32..35 *_REPARENTED overrides must be skipped), (b) bake bones 0..65 (delta + bind + parents) in bake_cas_pose.py, (c) in the scene viewer drive the finger joints from the CAS_STAND delta/bind with the same a2w * G * inverse(bind) formula, (d) for gameplay use the SkaterRightHand `POSES` library (needs the attribute that selects the pose index, found via the stategraph hand-pose attributes). STATUS: documented; implementation of (a)-(c) in progress.
POSE CANDIDATES (user: 'only copy the pose from the screenshot, not the clothing or anything'): tools/cas/bake_cas_pose.py now takes `--frame N`, `--clip-file`, `--clip`, `--bind-prefix` and the viewer reads `SKATE3_CAS_POSE=<file>` (default private/cas/cas_stand.sqt). Baked candidates in private/cas/cand/: stand_0/125/250/375 (CAS_STAND frames) and single1..8 (sk83_marquee_viewer.abin CAS_SINGLE_POSE_1..8, bind prefix SK83_; contact sheet private/cas/shots/sheet.png, row 1 = stand 0/125/250/375, row 2 = single1..4, row 3 = single5..8). The single poses are the game's showcase poses: 3/4 are arms-folded or hand-in-pocket style, 5 and 8 hold the board at the nose with a relaxed other arm; stand frames 125-375 are the relaxed hold closest to the user's capture. DEFAULT NOW: CAS_STAND frame 125 (cas_stand.sqt = cand/stand_125.sqt). The retail picker probably plays the 501-frame CAS_STAND idle (breathing/weight shifts) and one of the single poses per skater: NOT confirmed; the user should name the nearest candidate from the contact sheet. TODO: play the idle loop (bake every frame or decode in the viewer).
HAND ON THE NOSE (Claude, 2026-10-28, private/scene-nose4.png; user: 'the hand is not on the nose of the board correctly'): the board offset from the RIGHTHAND bone (12) is now (0.03, -0.45, -0.05) with the same upright orientation (defaults in main.cpp; SKATE3_SCENE_BOARD overrides): nose at the wrist/palm, board 5 cm behind the hand so the hand is in front of it, 3 cm towards his body. LIMIT: the skinned character has only 35 joints (no finger bones) so the hand mesh stays open; the retail hand curls its fingers over the nose edge (the CAC rig has finger bones 36+ and SkaterRightHand*.abin hand banks exist: `data/anim/SkaterRightHand.abin`, `SkaterRightHandPres.abin`, not used). To get the exact grip: drive the hand mesh with the CAS_STAND finger tracks (bones >= 36) or pose the hand from SkaterRightHandPres. The retail board is also held slightly rotated about the vertical axis; compare with the capture.
HIGHLIGHT SHOWS THE PRO (Claude, 2026-10-28; user: 'I can't pick any of the characters and the pose is completely wrong still'): the picker used to move only a cursor while the scene kept showing the player's skater. Now (tools/deck_viewer/main.cpp, `scene_picker`): when the highlighted row has rested 30 frames and differs from `--scene-row`, the scene viewer reloads itself with that skater's converted model (`MapTravelRequest::scene_swap`, `--character private/npcs/pros/<recipe>.s3skater` or private/skater-skinned.s3skater for The Legend, `--scene-row N` keeps the highlight; the picker opens on that row; saved arguments of the map you came from are untouched); A inside the scene returns to the saved map with that skater (`chosen` row, `scene_picker` keeps the model even when it is the one on show); B returns with the crossbar open. SpawnSkaterScreen now syncs `model.highlight` from the movie's own menu_picker `GetValue()` after every UpdateInput (the control skips headers itself). Each swap costs about one second of reload with a frozen frame (no loading screen); a true hot-swap (re-upload the character's textures into the live visual map) is the proper fix and NOT done. Test hooks: `SKATE3_SCENE_INPUT="frame:input,..."` (up/down/select/back/option) drives the picker inside the scene (frames restart after every reload); direct launch: `skate3_deck_viewer board-v4.s3deck private/cas/CreateSkater.skate --scene-picker --scene-row N --physical-skater --character <model> --mission-bundle private/none.s3mission --menu-open 0`. Verified: scripted down presses reload colin_mckay, jerry_hsu, michael_burnette, terry_kennedy, coach_frank in turn; Benny/Atiba row screenshots show the pro models in the CAS_STAND pose with the right row highlighted; selecting a row returned to University with that skater. CAVEAT for testing: a real controller connected to the PC feeds the viewer too, so scripted runs can be interrupted by the user's own button presses. THE POSE the user calls 'completely wrong': unconfirmed which part differs from the retail capture; candidates: (1) the character's own look (retail shows The Legend in an orange tee, cap and grey jeans: the picker's 'The Legend' here is the default skater), (2) arms/stance read from frame 0 of CAS_STAND instead of the clip's idle loop and the retail head/eye look-at, (3) board in the wrong hand/angle, (4) lighting. Ask the user to point at the exact part, and compare against `MARQUEE_STAND` / `CAS_SINGLE_POSE_n` of sk83_marquee_viewer.abin which are probably what the retail picker plays for pros.
RETAIL CAS_STAND POSE EXTRACTED FROM THE GAME DATA (Claude, 2026-10-28, private/scene-cas5.png; user: 'just pull the animation and poses from the game using the game files, IDA, the symbols'): SOURCE CHAIN (all recovered from the supplied TU3 symbols + mapped image): `Character::CASAnimationManager` (string table at 0x8223A8D4..) loads `%sanim/%s.abin` with the names `CAS_Stand` (cac_edit_male / cac_edit_female presentation) and gestures `%sanim/gesture/%s.abin` (data/anim/gesture/cac_male_*.abin, cac_female_*.abin); `Character::CASPresManager` (8253AD38 Update, 8253B3A8 ReceivePresCASCharacterDisplay, 8253B668 camera update), `Character::CASCharacterAnimator` (0x8223A960), posture poses POSTURE_STIFF_POSE / SLOUCH / BUFF, `Sk8::Scene::SceneCharacter*` / `CharacterPoseSaver`. The animation file is big/miscload.big `data/anim/cac_viewer_male.abin` (509,744 bytes; female twin cac_viewer_female.abin): hierarchy of 148 bones (bones 0..35 are the skater rig in ABIN.BONE_NAMES order: TRAJECTORY, HIPS, SPINE..HEAD, shoulders/arms/hands, legs/feet/toes, SKATEBOARD_ROOT = 25, trucks/wheels; the CAC hierarchy's parents differ from OnBoard.abin: hips (1) and trajectory (0) are both roots and SKATEBOARD_ROOT hangs off the hips), 1 clip `CAS_STAND` (501 frames @ 30 fps, VBR) and 1 pose `CAC_MALE` (RAW 'RD' codec, equal to the OnBoard.abin reference pose: hips (0.45,0.545,0.45,0.545) at y 0.921). The clip stores per-bone DELTAS over that bind pose (near-identity rotations, zero translations where the bind translation applies): applied with the game's ACS AddSQT (`anim::add(delta, bind, true)`, 828CCC08) - using the clip values as absolute locals lays the skater flat on the floor (first attempt). Pros use `marquee_viewer.abin` (clips MARQUEE_STAND 501 frames, MARQUEE_CALISTHENICS) and `sk83_marquee_viewer.abin` (CAS_SINGLE_POSE_1..8 = 10-frame single presentation poses, MARQUEE_STAND, CALASTENICS_NEW, SHOW_HELPER_BONES) on a 17-bone hierarchy: NOT used yet. TOOL: tools/cas/bake_cas_pose.py (old project abin_importer) -> private/cas/cas_stand.sqt (a `parents` line + 36 bone lines: delta SQT then bind SQT, frame 0, trajectory zeroed). VIEWER: tools/deck_viewer/main.cpp (`scene_picker`): loads the file after the render pose (`cas_locals`, `cas_parents`), builds joint matrices as a2w * G_cas[b] * render_bind_inverse[b] (a2w from the physical roots, lowered 0.09 m so he stands on the floor instead of on the board) and places the board upright from the pose's RIGHTHAND bone (12): deck at the hand + (0,-0.40,0) (>= 0.40 above the floor), orientation (-0.7071,0,0,0.7071) (SKATE3_SCENE_BOARD tunes). The clip's own SKATEBOARD_ROOT track (bone 25: translation 0.72 -1.07 -0.05, rotation -90 deg about X, i.e. exactly my upright-board orientation) does NOT land at the hand with the bind+delta reading (it comes out 1.2 m in front of the hips), so bone 25's translation convention is still unresolved: the board position is derived from the hand instead. The off-board dismount script (hold_board.txt) is no longer used. RESULT: the skater stands relaxed facing the camera with the right hand on the upright board, matching the retail capture's layout. STILL DIFFERENT: the board's face is turned slightly (retail shows the full bottom face), idle breathing frames (501 frames) are not played (frame 0 only), pros/others use MARQUEE_STAND poses but all still use the player's pose and model, lighting is the district sun.
RIGHT HAND (Claude, 2026-10-28, private/scene-hold3.png): the override now uses the RightHand part, so the upright board is on screen-LEFT of the skater like the retail capture (his right hand beside the nose; the stock hold stays in the left hand physically, no visible problem). Matches the capture's layout: skater centred right of the panel, board upright beside him, tail near the floor. KNOWN: a single run crashed once at scene start with `ERROR: invalid vector subscript` (presented=0) and could not be reproduced in three later runs; suspect the first-use static initialisation of the hand/tuning lookup or the carried loader; if it recurs, run with SKATE3_SCENE_BOARD unset and --anim-trace and look at graph_skater/offboard state arrays. Still open: head looks down (retail: at camera), displayed skater does not follow the highlighted row, lighting.
UPRIGHT BOARD (Claude, 2026-10-28, private/scene-hold2.png, user feedback 'he's still not holding the board like in the screenshot'): in the picker scene (`scene_picker`) while the skater is off-board, tools/deck_viewer/main.cpp (block before `viewer.publish(snapshot)`) moves the whole board rigidly in the presented snapshot: the 7 board part bodies keep their offsets from the deck and the deck is placed at (LeftHand body position + (0,-0.40,0), y >= 0.40 so the tail stays on the floor) with orientation quaternion (-0.7071,0,0,0.7071) xyzw (deck local z up, bottom side towards the camera). Result: the board stands upright on its tail with his hand on the nose, very close to the capture. `SKATE3_SCENE_BOARD="dx,dy,dz,qx,qy,qz,qw"` tunes it. REMAINING DIFFERENCES: (a) the stock off-board possession holds the board in the profile's LEFT hand (the board appears on screen-right when he faces the camera); the retail capture has it on screen-LEFT of him (his right hand): the held hand comes from `selected_hand_424 = ((~flags_2476) >> 2) & 1` in offboard_possession.hpp, so either flip that for the presentation or use the right-hand part for the override and the hand animation; (b) he looks down at the board, retail looks at the camera; (c) only the physics board is moved, the physical hand drive still believes the board is in the hand (no visible issue in the capture); (d) the displayed skater is always the current skater, not the highlighted row; (e) lighting/camera as above. NOTE: this session's taskkill closed the user's open viewer window once while testing.
HELD-BOARD POSE FIRST VERSION (Claude, 2026-10-28, private/scene-picker-hold.png): SkaterPresentationDB.abin turned out to be a vault-style database (header 7296 bytes, hashed keys), NOT an animation clip bank, so it is not the pose source. Instead the scene now uses the real off-board system already ported by the teammate (README 'Off-board'): the scene viewer starts with `--script-input private/cas/hold_board.txt` (written by main() if missing: `90 hold Y 6`, `600 end`), which pre-simulates 600 ticks: the skater settles, Y = ToggleOffBoardState -> Dismount.Ground.UserDismount -> BipedGround 500, the SkateboardController holds the board, and the stock graph ends in `Motion.OffBoard.OBGround.Locomotion.Stand`; the live viewer then keeps simulating on a neutral pad, so he stands on the floor facing the camera holding the board in his hand (verified by screenshot). DIFFERENCES from the retail capture still open: retail holds the board VERTICAL beside the left foot (tail on the ground, hand near the nose) with a relaxed face-to-camera look, ours carries it tilted at the hip with the head looking down (the stock off-board Stand idle with the hand drive 82D74FD8); retail shows the picked pro, ours always shows the current/player skater; camera/lighting as listed below. Possible next steps: a presentation-specific hand target for the board (vertical, on the floor) in the hook drive, or a dedicated presentation clip (search the other abin banks for a standing idle with board), look-at-camera head track, and swapping the displayed skater on highlight (pre-load/convert each pro on demand).
REQUIRED POSE (user, 2026-10-28, second capture - same screenshot as the first: 'take note of the character not being on his board and in this pose; they ALL need to be like this'): every skater in the Free Play picker (The Legend and every pro) must stand upright on the floor in front of the wall, facing the camera, feet shoulder-width apart, right arm relaxed at his side, LEFT hand holding the board upright at his left side (board vertical on its tail, grip tape facing away, trucks toward the camera, standing on the ground beside his left foot), relaxed head/eyes to camera; skater and board are drawn as separate objects. The retail model in the capture wears his own CAS clothes (orange tee, jeans, shoes), so The Legend must use the player's own look and each pro his own recipe model (already swapped on Go Skate!, but the picker must also SHOW the highlighted pro, not only the player: change the displayed skater as the highlight moves). LEAD for the animation: `data/anim/SkaterPresentationDB.abin` in big/miscload.big (7,312 bytes, names hashed, no readable strings) is the likely presentation/pose database (the hits for pose/stand/CAS in scene.big are NPC/tower clips; `data/scene/anim/Coach_Frank_Poses1.abin` is a Coach Frank cut-scene pose bank). NOT DONE: nothing in the viewer shows this pose yet; the scene skater is the physical skater standing on the board in idle (HOST). To do: (1) decode SkaterPresentationDB.abin with the old project's abin_importer (clip list, frame count, bone tracks) and find the held-board clip + the board's separate transform track, (2) drive the existing skinned skater with it through the anim engine (pose-only, no physics), (3) pose the board mesh upright at the left hand, (4) swap the displayed model as the picker highlight moves (needs all 32 pro bundles loaded or loaded on demand, 1 at a time), (5) use the CAS lighting for the shadow on the wall.
PICKER MATCH STATUS vs THE USER'S RETAIL CAPTURE (Claude, 2026-10-28, newest): DONE and verified by screenshot (private/scene-picker-final.png): (1) row/header colours and the glowing selected row: the root cause of the grey rows was that menu_picker asks `_global.Game.OnMenuGetItemEnabled(menuID, index)` (and calls Game.OnMenuHilight/OnMenuSelect) and the host exposed no `Game` object, so every row was treated as disabled; `SpawnSkaterScreen::global` now returns Game and the callback returns true. (2) X/A/B footer icons: both new screens now implement `image_texture` through the host's `fe_images` table (`SpawnSkaterScreen::textures`, `FreeSkateOptionsScreen::textures`), set in pause_menu_host.hpp. (3) The set is turned 90 degrees (tools/cas/pack_createskater.py: (x,y,z) -> (z,y,-x) after moving it to the origin) so the tall concrete wall with its ledge is at -z behind a skater who faces +z, and the scene viewer uses a fixed HOST camera (tools/deck_viewer/main.cpp, `SKATE3_SCENE_CAM="px,py,pz,tx,ty,tz,fov_deg"` overrides; default 0.45,1.15,3.2 -> -0.35,0.9,0, fov 40) with the physics still running on a neutral pad so the skater settles on the floor (`held` is false while `scene_picker`). (4) Render-only collision is now an explicit opt-in (`SkateLoadOptions::render_only_collision`, set only for the CreateSkater map) so the strict loader test still passes; ctest 101/101. STILL DIFFERENT from the retail capture, in priority order: a) the skater stands ON the board in the physical idle stance; retail has him standing beside an upright board held in his hand (needs the off-board state with board possession: HoldSkateboard 82D75370 / OffBoard animations from the existing off-board port, or a CAS idle clip), b) retail camera is lower and wider with the skater right of centre and his feet near the bottom edge; ours is approximate (tune SKATE3_SCENE_CAM against the capture), c) retail lighting is the CAS lighting (old project customiser_lighting.py) with a hard sun shadow on the wall; ours uses the district lighting/sun, d) the glow behind the selected row is blue here and purple in retail (probably the animated selected-state frame), e) header rows ('You', 'Pro Skaters:') are dimmer than retail, f) the picker draws no scrollbar thumb animation, g) the 12th+ rows scroll only after more input (not checked in the capture). PICKER BACKDROP NOW RENDERS (Claude, 2026-10-28): NEW tools/cas/pack_createskater.py (old recomp project pipeline: mdl_parser + map_writer.write render_only, same path as backdrop.py but all 7 meshes kept) packs data/content/world/models/DIST_CreateSakter(+_Textures).rx2 into private/cas/CreateSkater.skate (3.3 MB; shaders environment.decal / environment.default / environmentsimple.alphatest with the retail concrete textures; the set is moved from (x -3.5, y 200, z -7) to the origin because render-only maps spawn at 0,0,0). Viewer: a render-only skate has no RWCM, so assets/src/skate_map.cpp and viewer/src/debug_viewer.cpp use the visible triangles as stand-in collision (HOST). Flow (tools/deck_viewer/main.cpp): when the Career Free Play row pushes the picker, the viewer carries window/renderer/menu to the CreateSkater map with `--scene-picker --mission-bundle private/none.s3mission --menu-open 0` (arguments saved in `saved_arguments`), the picker opens directly there (`PauseFrontEnd::open_spawn_picker`); B returns to the saved map with the crossbar open (`--menu-open 1`); Go Skate! returns to the saved map (with `--character <pro model>` if a different skater was chosen); X Settings opens the options screen inside the scene. Verified by screenshot (private/scene-picker.png): picker panel over the concrete walls/floor with the player's skater standing. NOT DONE / DIFFERENCES from the retail capture: the skater stands in the physical bind pose ON the board instead of standing beside it holding the board; camera framing (retail: wall behind, skater right-of-centre, taller shot) and CAS lighting not matched; the sky is still visible at the right edge (retail set is closed/lit differently); no row highlight; the scene viewer is a normal viewer (physics running, free camera behaviour). The old static-model flag --mission-bundle none is a workaround for the mission host needing a bundle district.
PICKER BACKDROP FOUND (user: 'make sure the background is there too, I want full parity'): the character-creator set is `data/content/world/models/DIST_CreateSakter.rx2` (19,920 bytes, sic 'Sakter') with its textures `DIST_CreateSakter_Textures.rx2` (2.5 MB) inside big/miscload.big (read with the old project's BigArchive; RX2.parse_rx2 reads it: 7 meshes, ~170 vertices / ~100 triangles total, placed at y = 200 (x -7.4..0.37, z -14.9..0.3, i.e. wall + ledge + floor planes). It is a world model with its own textures like DIST_Water / DIST_skybox_*, loaded as a stand-alone 'district'. NOT DONE: nothing renders it yet. Plan: (1) decode the model + textures with the same native world path used for districts (viewer/src/retail_world.cpp load_retail_world_materials / rx2_world.cpp) or pack a tiny .skate (tools/mission_data/prepare_district.py style); (2) while the spawnskater screen is open, present that scene with a fixed camera (the retail framing: wall behind, the player on the right third, the panel on the left) instead of the world + pause blur, using the district-reload/window-carry mechanism so the loading screen covers the switch; (3) pose the current skater standing with the board held at his side (idle-with-board pose from the CAS/idle animation) in the middle of that set, lit by the cas lighting (old project tools/asset_pipeline/customiser_lighting.py, not the district sun). Also: the retail panel is drawn bigger (the screenshot is the full-screen CAS UI, not blurred).
RETAIL CAPTURE (user screenshot 2026-10-28, 2560x1440): rows are header 'You', 'The Legend' (the player's skater, highlighted with a purple glow), header 'Pro Skaters:', then Andrew Reynolds, Atiba Jefferson, Benny Fairfax, Braydon Szafranski, Chris Cole, Chris Haslam, Coach Frank, Colin McKay, Dan Drehobl, Danny Way, Darren Navarrette ... (no Alex Chalmers, no specials); X/A/B button icons in the footer; the BACKGROUND is the character-creator (cas) backdrop (grey concrete wall) with the player's skater standing holding a board on the right, and no world blur. Done from it: headers + The Legend + the pro order/spellings (tools/skater_roster.py SPELLING/SKIP, INFERRED beyond the 11 visible names), highlight skips headers. NOT done: the highlight/selected row colour (rows draw grey 'unselected' instead of the retail blue with a purple glow on the current row; OnMenuGetItemEnabled=true did not change it), the X/A/B button icons, and the cas backdrop + player skater (needs the createaskater background scene and a posed skater with a board in hand, no world blur while the picker is open). KNOWN GAPS: the picker does NOT show a highlighted row yet (menu_picker highlight state not driven: the model's highlight index moves, UpdateInput is sent, Enable(true) tried; investigate menu_picker.apt SetValue/Update/mHighlightEnabled and how ChallengeMap gets its highlight); localized names; real skater swap on Go Skate!; SkateWith/DemoPublic modes; gamercard line.
 TeamSkater_Selection/team_management.apt and main/import_skater.apt exist; team_management needs `Game` callbacks GetTeamData, GetSelectedTeammateData, GetEditSkaterOptions, GetNumTeamLogos, GetLogoAssetID (see PAUSE_MENU_SUBMENUS.md audit) and a skater roster (data/skater models) that the viewer does not have; the viewer currently has one skater model. Next: find the roster/skater switching data (marquee.big natives, `native_roster.py` per the Reda note), then a host model and screen like FreeSkateOptionsScreen.
- TRICK FEED: tools/deck_viewer/trick_feed.hpp matches the graph skater's published ScoringTrick names (GraphSkater TickOutput::score_trick/score_grab/score_handplant/score_flags) against the 314 trick records (private/hud-data/tricks.csv) and publishes name + base points to the trick display. User confirmed the display works in play. PROVISIONAL: sequence accumulation, the 2 s idle close, line score = sequence, multiplier 1, no repetition/DuplicateTrickPenalty.
- Git: branch playtest/pause-menu-plus-main merged with origin/main 7d3b970 and pushed; main fast-forwarded to fa5f707 at the user's request. Local merged feature branches removed.

## 1. Active task and user instructions

### Latest authorization: separate branch snapshot (2026-10-28)

The user corrected the destination: publish the complete current source/build project to a NEW BRANCH of l-S4M-l/skate3-cpp, not a fork. This supersedes the earlier fork request and no-upload instruction only for that separate branch. Do not update main or any existing branch. Include the newer other-session S3MIS008 district and loading-screen work below. Original game assets, executable images, symbols, generated native transcriptions, private runtime inputs and credentials stay out of Git history.

Prepared source-only snapshot: private/fork-publish/source-repo (isolated index/object tree; original worktree HEAD/index untouched), source-audit.json, upload-plan.json and skate3-cpp-playtest-source-2026-10-28.zip.802 source/test/documentation files;85 changes against inherited upstream467622b. No flagged credentials/game payloads. The234-byte invented synthetic.pat test fixture is intentionally included. Fresh ALL_BUILD Release and configured CTest76/76 passed (private/fork-publish/build-snapshot.log and ctest-snapshot.log); optional data-gated tests retain existing skips. Github connector Git blob/tree/commit operations will publish the exact audited tree without the unpublished local backup ancestry. Verify tree and new branch commit before reporting success. This preparation checkpoint is superseded by PUBLICATION COMPLETE below.

PUBLICATION COMPLETE (2026-10-28): user corrected fork to separate branch. Created ONLY playtest/current-build-2026-10-28 in l-S4M-l/skate3-cpp at commit118da5002300ab785fdab0cc5c84747f795c8ad8. URL: https://github.com/l-S4M-l/skate3-cpp/tree/playtest/current-build-2026-10-28 . Remote Git tree b93473d41623fc1795fab1751bec1c77d7442052 matched the audited local snapshot exactly (802files,85changes against467622b;83unique uploaded blobs). Verified new branch and commit through the connector. Main and all pre-existing remote branches were untouched; original local HEAD1021b2b and branch/index left intact. No PR or fork created. Private/generated/game payloads and credentials excluded. Freeze this uploaded snapshot: subsequent loading/HUD work remains LOCAL unless the user requests another upload. Prior pending-fork notes are superseded by this result.

After upload, prioritize the remaining main-thread loading gaps documented in the latest LOADING SCREEN ANIMATES entry (renderer creation/GPU uploads/skater setup), then the original trick-display HUD. Preserve newer work; the older v7 checkpoint below is historical where superseded by the v8/loading entries.

Latest user: normal play must follow retail career progression (PCU Tour first), not show every mission; A/B/Y footer looks wrong; University teleports must be inside University District and in the correct order. Explicit reminder: parity build, identical to the game. No commits/uploads/pushes authorized. Preserve other-chat graph physics/animation. HEAD1021b2b, branch playtest/pause-menu-plus-main; do not reset. Prior request all16 spots means retain definitions, NOT unlock all16 at new career startup.

Handoff refreshed at the user's request after the latest test launch (2026-10-28). The changes listed below are local, uncommitted working-tree changes; HEAD remains1021b2b. The current user request is to maintain this checkpoint, not to publish anything. Preserve the upstream checkpoint and all other contributors' work.

Resume priorities:
1. Continue genuine PCU Tour follow/AI and completion ownership; wire authoritative completion into the tested progression kernel, preserving the original automatic signup sequence. The kernel alone does not make the campaign playable.
2. Decode the original distance/profile text formatter; PCU's objective still displays a raw distance placeholder. Do not choose units or text by guesswork.
3. Confirm the University location ordering against native logic or a retail capture. Its submenu is implemented; English alphabetical order remains an inference.
4. Validate the full map fade, font metrics and rendering against retail footage. Existing tests verify authored keyframes and layout relations, not Xbox hardware parity.

Latest launch command (from this repository; test process may have since been closed by the user):
```powershell
.\build-vulkan-debug\tools\deck_viewer\Release\skate3_deck_viewer.exe private/board-v4.s3deck private/University.skate --physical-skater --mission-inspect ftl_univ_02 --menu-open 0 --no-vsync
```
Startup reached the renderer (RTX3070, load17.167s), loaded the skinned character, and produced live frontend events. Check the actual process before relaunching; an old session ID is not proof it is still running. Do not omit --physical-skater.

Current implementation:
- S3MIS007, reader accepts1-7.157 selected definitions,475 original predicates,887 volumes (883 supported/4guarded),153 start locators,10 University FE teleports. SHA2569703550969ca09433a175e0dc7a265b615b47003b3d5e5f4ea89684e14105b7b. Raw payloads/private rules remain ignored.
- Packer reads original starting_stategraph/initial bytecode literals, retaining native activation/action order. Catalog includes startup operations and11 supported completion actions (single raw Observatory kind2 trigger, terminal unbranched initial handler, supported callback surface). Generic literal-call scanner factored into tools/mission_data/lua_literals.py. Static branch analysis is not a decompiler.
- Normal MissionHost now gates category rows AND world/map signup via startup state. In packed data, initial visible missions are PCU Tour (ftl_univ_02) and Riding On4Wheels (tut_sksc_01). Legacy --mission-inspect film_univ_05 no longer bypasses that admission/spawn: initial resolves to unlocked PCU. Explicit internal content_browser=true used only by catalog validation tests to check all16 spot definitions, not a normal launch option.
- CareerProgression kernel tests verified PCU completion activates Get Your Trick On (photo_univ_08), then its completion activates This Is How We Do It (film_univ_05), with action admission, locked-completion rejection and one-shot events. **LIVE COMPLETION NOT CONNECTED**: objective booleans/signup acceptance do not call complete(). No AI mission owner/save/discovery/full Observatory scheduler. Kernel currently retains activation/deactivation/action calls; original auto-signup side effects and other graph states still need porting. No claim of a working whole campaign or saved career. Completed tab still empty. Do not add a fake success button or infer completion from entering volumes.
- Challenges/Completed/Locations roots and source-driven nested challenge filters retained. Pros/GettingStarted tag exclusions still tested. All16 career spots remain in catalog but are gated at new career start.
- Locations -> University District (original localized category label) -> ten actual fe_locations. Children sort by English display title, replacing database row order. **INFERRED ORDER**: alphabetical collation needs native/retail confirmation; do not claim multi-language/exact native order parity. Exact locators preserved. Visible children CampusEntrance,ChanCenter,ClockTower,DalyEstates,HartleyStadium,PCULibrary,PetersonPavilion,SuperUltraMegaPark,TheCarvatron,TheObservatory.
- Footer root cause fixed: original AS2 sets text to '#' before measuring/centering. Native APT sees nonempty raw literal and FE layout reports a font line after stripping marker; host had stripped it early and returned0. Added literal_blank_line measurement; original AS2 now puts labels next to original button glyphs. UI regression checks native centering relation, '#' metric and genuinely empty metric. Original20px FuturaHeavy and48-unit glyph reference retained. Fresh screenshot visually confirms baseline correction, NOT complete hardware font parity.
- Wrapped text previously escaped helper panel into footer. TextField scroll getter/setter now implemented and rendering advances first visible line; wrapped glyphs clip vertically to original field bounds with matching UVs. Fresh location screenshot confirms no footer overlap. Native full text layout still needs broader comparison.
- Original authored intro visible during fade; per16ms alpha-keyframe regression retained. Full timing/compositing/blur still needs retail video; do not claim100% accuracy.
- Earlier cross-district HOST teardown/reload and all3converted packages retained. Current fresh-career map doesn't unlock foreign-city spots. Prior DownTown PlanterMadness signup smoke passed before gating; Industrial/SkateSchool travel smoke remains. Physical-skater flag is REQUIRED; one prior launch accidentally omitted it, then was corrected. Current testing launch must use --physical-skater.

Evidence and corrections: research/CHALLENGE_TYPES_AND_PROGRESSION.md updated. Private AVAILABILITY index still covers493 definitions/285 static links; not current unlocked state. Native ActivateChallenge registration82311624 ->827D0960 readsarg1, passesforce0 to82C1D7D0 (scriptsecondbool ignored by this binding). Status query82C1D988 searches completed-status lists, returns2 absent; Observatory82C1CA48 kind2 evaluates status!=2 at82C1CC18. Footer textHeight table83045210 ->82E56B98; callback825D392C ->825D6B68 ->82CA14D0, literalstrip82CA15A4, lineheight82CA1A7C/output82CA1F18. **Old map VA correction**: currently mapped TU3 binds GetStuffMenuItems via8264A8A8 to8264AF28; label formatter8264ACF8. Older comments8262DE10/etc are historical other-layout annotations; don't reuse unverified. Base-XEX/TU3 identity/signature warning remains. HeadlessIDA still exits before scripts; LLVM lacksPPC backend; localCapstone extracted in ignoredprivate/third-party/python, scalar only (VMX128 generic decode not trusted).

Validation:
- Fresh MSBuild build-vulkan-debug/ALL_BUILD.vcxproj /m:1 /p:Configuration=Release /p:Platform=x64 passed after cmake -S . -B build-vulkan-debug regenerated cached source list. First attempt before reconfigure failed link (new progression.cpp absent); a premature focused run could not find map test exe. Both resolved, not final failures.
- Full Release CTest76/76 after gating/footer AND again after scrolling/clipping: private/missions/map-research/ctest-career-text.log. Optional stock/rust-generated animation tests skipped for missing configured source/stage paths; see configure-career.log. Do not present76 as all optional data-gated parity tests.
- v7original source regression7scenarios/12checks + truncated rejection;16spots75edgeassertions +5expectedgeometry-block +32scorefield checks passed. The Kink shape guard unchanged.
- Fresh physical-skater200/260/270frame smokes clean, validation0: career-opening.png/log; university-submenu-clipped.png/log; pcu-details.png/log. Open map has Training1/GettingStarted1. Footerlabels align; University children nested and helper doesn't overlap footer.
- Known visible gap from PCU detail screenshot: objective hint still contains original '{0:distance.1}' placeholder. Local FTLMaxFollowDistance=100.0 recovered, but native unit/profile formatter is not ported. Do NOT guessfeet/meters or replace with freehand text. Native Localizer FormatStringExplicit8290CBD8 / objectives ChangeObjectiveText82C61010 are research leads.

Interactive restart: exec session27829, --physical-skater --mission-inspect ftl_univ_02 --menu-open0 --no-vsync. Original skinned model loaded (7130 vertices/35joints); normal career startup active.

Next: port genuine PCU follow/AI/completion + original auto-signup and save progression, then remaining action/counter/profile/discovery admission. Preserve kernel boundary; don't unlock remaining missions wholesale. Verify University ordering against native/retail and native dynamic objective formatting. Handoff contains no claim of full campaign parity. No uploads, staging or commits.

- MERGE 2026-10-28 (user-approved): origin/main 467622b (Drifty's graph-driven skater animation + game air/ground physics, 229 files) merged into playtest/pause-menu-plus-main as 66b1a67; the pre-merge tree is saved as commit c51a342 / branch `backup/pre-467622b-merge`. Nothing pushed. Bundle `skate3-build-inputs-467622b` imported with `--replace` (backup in `private/pre-467622b-backup/`); my `private/camera.s3cam` was kept (the bundle's copy is `private/camera-from-467622b-bundle.s3cam`). Conflicts: HANDOFF/PROJECT_MEMORY keep both checkpoints, `tools/deck_viewer/CMakeLists.txt` keeps both target sets, `tools/deck_viewer/main.cpp` keeps the mission host and drops the old `ollie` state and `forward_arrow` that upstream removed (teleport now resets graph trackers). Verified: Release deck viewer builds and runs 30 s with the graph skater, retail camera and shake; ctest 41/41 in build-research (was 52 before; upstream removed some old physics tests - not re-checked which). Untested by the user. Old camera/ollie notes above about the previous host ollie model may be stale.

- LOCATIONS TAB BLANK REPORT (Claude, 2026-10-28 04:10): user screenshot showed Challenge Map > Locations with an empty list (no University District row, no map pins, no Select footer) in a 1056x638 window. Findings: the running viewer (pid 23508) was launched by the other (Codex) session at 03:56:50 with exe built 03:51, i.e. right when `private/missions/University.s3mission` was being repacked (mtime 03:56). The bundle on disk is S3MIS007 and DOES contain the 10 fe_locations. Fresh launches of the same exe do NOT reproduce it (scripted `--mission-entry-input 100:pause,130:select,170:tab_next,190:tab_next,220:select,250:down` shows University District (10) and all ten locations at 1280x720; also fine after resizing the window to 1074x677). Not reproduced after a teleport + reopen (scripted second pause was not accepted, so that path is UNTESTED). Hypotheses, unverified: stale process loaded the bundle mid-repack; or a state change after using the map once. Next: ask the user for the exact steps, relaunch fresh, and if it returns add a startup log of catalog location/filter counts.

- LOCATIONS D-PAD FIX (Claude, 2026-10-28): `ChallengeMapScreen::input` up/down always sent state 55 (show helper box) after `UpdateInput`; on a row with no helper text (the Locations category header) the AS showed an empty box and shrank the list. Now up/down uses the same rule as open/refresh: state 55 only if the selected row has helper text, else 52 (hide). File: assets/src/challenge_map.cpp. Verified by scripted screenshot (`--mission-entry-input 100:pause,130:select,170:tab_next,190:tab_next,230:down`, private/loc-down.png before, loc-down2.png after): panel unchanged. Challenges tab rows with helper text untested after the change. Footer A/B/Y placement: movie data places mButtons at (16,539.5) inside the stuff panel, matching the render; user says it is wrong, no retail reference available, NOT changed. Need a retail screenshot or a description.

- LOCATIONS DISTRICT DESCRIPTION (Claude, 2026-10-28): the user supplied a RETAIL screenshot (RPCS3, Skate 3) of Challenge Map > Locations: district rows (Downtown 14, Industrial 12, University 10, skate.School 1, skate.Park 8, Maloof Money Cup 2, Black Box Park 1, WETDOCKS 1, Skate1 San Vanelona 19, Snow Freeskate 1, Maloof Money Cup 2010 NYC 1) all have a helper box; University reads "Port Carverton's finest Institution of Higher learning! Plazas, rails, backyard pools, and Megapark gnarliness." Source recovered: map_filter `university` field Hash_5FBB2C3F59FC6F1A = ID_MAP_HELPER_LOCATION_UNIVERSITY (private/mission-data/map-listings.json). Bundle format bumped to S3MIS008 (packer `prepare_district.py`, reader `missions/src/catalog.cpp`, `Catalog::location_category_helper`, `mission_host.hpp` sets the district row helper). Old bundle backed up in private/pre-v8-backup/. Repacked, full Release build and ctest 76/76. Scripted screenshot private/loc-down3.png shows the box under the list. Differences vs retail screenshot still visible: line wrap (retail breaks after "Institution of", ours after "Institution"), and the retail list shows ALL districts (only University is packed here; other districts need their packages). Footer A/B/Y in retail sits just under the helper box, left-aligned with the panel - ours looks consistent but not pixel-compared. NOTE: other session (Codex) edits the same mission files; re-run `python -B tools/mission_data/prepare_district.py` after any packer change.

- PARITY MEASUREMENT vs user's retail Locations screenshot (Claude, 2026-10-28; retail image 1062x632 incl. 31 px title bar, scale 0.8297 to 1280x720): tab labels y 72 vs ours 72; panel left x 231 vs 231; list bottom 492 vs 490; helper box 507-613 vs 505-615; footer text y 643 vs 639, A icon x 253 vs 254: all within ~4 px (MEASURED from screenshots, not pixel-diffed). Open differences: (1) helper text wraps after "Institution of" in retail but before "of" in ours (field width or text metric ~4 px short; Codex's APT text layout); (2) retail list shows ALL districts in this order: Downtown District (14), Industrial District (12), University District (10), skate.School (1), skate.Park (8), Maloof Money Cup (2), Black Box Park (1), WETDOCKS (1), Skate1 San Vanelona (19), Snow Freeskate (1), Maloof Money Cup 2010 NYC (1); ours only University (other districts need packed data); (3) a thin vertical accent bar left of the retail list and the retail background darkness not compared; selection glow colour in the screenshot is the user's purple theme, not parity. Rule: parity build, menus exactly as game (memory: parity-build-menus).

- LOCATIONS DISTRICTS PACKED (Claude, 2026-10-28): bundle S3MIS008 now carries the Locations tab districts in the RETAIL listing order, taken from the `progression_locations_*` map_listings (order field Hash_982BD1EAE2334504: Downtown 0, Industrial 1, University 2, skate.School 3, skate.Park 4, Maloof 5, Black Box 6) and each district's map_filter (label HalID, helper Hash_5FBB2C3F59FC6F1A, members from its Lua `IsLocationInWorld(item,"dist_x")`). Counts match the user's retail screenshot: Downtown 14, Industrial 12, University 10, skate.School 1, Maloof 2, Black Box 1 (tests assert these). Rows in other districts are listed but NOT travelable yet (`can_travel` only for the active district; cross-district travel for fe: locations is not wired; city-map packages exist for DownTown/Industrial/SkateSchool). NOT packed: skate.Park (8) - that listing's filter is class `world` (IsSkatePark && AllowInSkateParksTab, Unlock-gated), and the DLC groups seen in the retail screenshot (WETDOCKS 1, Skate1 San Vanelona 19, Snow Freeskate 1, Maloof Money Cup 2010 NYC 1) which are not in the base database exports. Within-district child order is still the inferred English alphabetical sort. Screenshot private/loc-districts.png. ctest 76/76.

- CROSS-DISTRICT LOCATION TRAVEL (Claude, 2026-10-28): Locations rows in Downtown/Industrial/SkateSchool are now travelable through the existing district reload (`MissionHost::destination_district` resolves `fe:` ids through `catalog.map_districts`; `teleport_to` finds them in the arrived district; `can_travel` = active district or a converted city package exists). Maloof and Black Box rows stay listed but not travelable (no converted package). A location arrival uses any mission of the district as the placeholder definition (no mission there is unlocked at career start). Verified by scripted run: University map > Locations > Downtown > Aletown > Teleport reloads DIST_DownTown and places the skater at locator Z_DT_Aletown (private/cross-district.png); ctest 76/76. Untested: Industrial and SkateSchool arrivals, returning to University via the map, the signup flow after a location arrival.

- SKATE.PARK GROUP PACKED (Claude, 2026-10-28): the Locations tab now has all seven retail groups: Downtown 14, Industrial 12, University 10, skate.School 1, skate.Park 8, Maloof 2, Black Box 1 (test asserts them). The skate.Park listing (`progression_locations_skate_parks` -> filter `skatepark`, class `world`, Lua: IsSkatePark and AllowInSkateParksTab, NO Unlock check) lists world records. **INFERRED**: the export has these flags only as hashes; the 8 worlds with Hash_FC96AC5110FA08F6 true are exactly Stadium/PCU Training/Downtown/Team HQ x Empty/Full, matching the retail count of 8; names of the hashes are not resolved. Rows have no description box (park world description field not identified) and are not travelable (no converted park packages; ids `park:<world>`). Retail helper text shown for the group: "Check out some skateparks that you can fully tweak and customize." (Screenshot private/loc-parks.png.) Because this listing has no Unlock check, no progression gating is needed for the tab; if parks should later open, travel needs park map packages. ctest 76/76.

- TEXT WIDTH / WRAP FIX (Claude, 2026-10-28): the helper text now wraps exactly like the user's retail Locations screenshot ("...Institution of / Higher learning! Plazas, rails, / backyard pools, and Megapark / gnarliness."). Cause: `assets/src/apt_renderer.cpp` measured bold bmpFont text with an em of 37.33 px plus a +1 unit per glyph (an earlier INFERRED fudge). Retail measurements (4 helper lines + 5 district rows, ink widths at 1280x720) fit a plain sum of stored glyph advances x height/36 with NO per-glyph addition (consistent with TU3 `cFont::TextExtent` 82807658/828076D0 and `CharAdvance` 82806408, which only sum glyph advance x scale; no kerning). Now `em_pixels` = (Size-1) pt x 96/72 = 36 px for weight >= 700 fonts (INFERRED constant: the header gives Size 28, Ascent 37, Descent -6, Leading 7, none of which is obviously 36) and `glyph_advance` has no +1. Residual error vs retail: 0.6-1.5% (2-3 px on 290 px lines, within screenshot blur). Affects ALL bold FE text (pause menu, Challenge Map); weight 400 fonts (futuraoverprint) unchanged. Not re-verified against the pause-menu reference screenshot (how the menu should look.png); do that next. The native AptCharacterTextInst wrap routine itself (word-wrap bit is bit 1 of (inst+4)->+0x40, renderable at +0x30) was not located; the unnamed layout code is the remaining ground truth if the 36 needs deriving. ctest 76/76. Screenshot private/loc-fit.png.

- DISTRICT SKYBOXES (Claude, 2026-10-28): `viewer/src/retail_world.cpp` already loads `private/retail-sky/<map name>.s3skater`; only University existed, so other districts showed a flat gradient. Packed DownTown, Industrial and SkateSchool from the installed Rust assets (`G:\skate3rust-windows-x64\data\installations\<id>\assets\private\native-skies\<Name>.json`, `python -B tools/prepare_retail_sky.py <json> private/retail-sky/<Name>.s3skater`; hashes bf1eef64..., e6376ae2..., 6788d74c... for DownTown, Industrial, SkateSchool). Database: DownTown uses DIST_skybox_downtown, Industrial DIST_skybox_industrial, University and SkateSchool the default DIST_skybox (world records dist_*; field hashes Hash_C7A0A84F018E87BA/Hash_2A0BF629355AFB15). Verified: a Downtown arrival shows the textured sky with clouds (private/cross-sky.png). Exports also exist for BlackBoxPark, MaloofMoneyCup and the park variants, but there are no converted maps for them yet. NOT done: the three new sky files are not in `tools/private_build_bundle.py`'s export list, so teammates must regenerate them with the command above; SkateSchool's exported sky vs the database default was not compared; fog/sun per district not re-verified.

- OPEN-ITEM SWEEP (Claude, 2026-10-28, Maloof/Black Box excluded by the user): (1) FIXED a real bug: sun, fog, colour grade and lighting always came from `render_locations/university` (`DebugViewerOptions::shadow_location` default); `tools/deck_viewer/main.cpp` now sets it from the map name (university/downtown/industrial/skateschool; `--render-location` still wins). Verified in logs: sun(downtown)=-0.8,1.23,0.8, sun(industrial) same, sun(skateschool)=-0.95,1.15,0.5 (same as University in the database). (2) Sky: SkateSchool's export is byte-identical to University's (geometry+panorama), which matches the database (both use default DIST_skybox); DownTown and Industrial differ (own skybox models) as the database says. (3) `tools/private_build_bundle.py` now exports the three extra sky files as OPTIONAL (older bundles still import). (4) Arrivals verified by scripted runs: Downtown, Industrial and SkateSchool arrive at their locators with their sky (private/arr-downtown.png, arr-industrial.png, arr-school.png); returning Downtown map > Locations > University District > Campus Entrance reloads University (verified in log). UNTESTED: signup after a location arrival (in the other districts every Challenges row is career-locked at start, so there is nothing to sign up for; the reload loop also drops scripted inputs, so multi-step scripts must start inside the target district). (5) Pause menu vs reference (`how the menu should look.png`, 2000 px display scaled to 1280): Challenge Map 152.3 vs ours 152; Edit Skaters 96 vs 96; skate.Profile: Career 167 vs 166; Party Play 85.1 vs 85: the text-scale change did not disturb the crossbar (private/pause-now.png). STILL OPEN: park rows have no description (park description field not identified); within-district child order is inferred alphabetical; the native wrap routine is unlocated so the 36 px em is still an inferred constant; Industrial arrival shows the skater mid-landing (physics, unrelated).

- WINDOW KEEPS OPEN + LOADING SCREEN (Claude, 2026-10-28): a cross-district teleport used to destroy the DebugViewer (and its window) and start a new one, so the game window closed and reopened. Now `DebugViewerOptions::reuse_window` / `DebugViewer::share_window()` (opaque shared_ptr to the Win32Window) hand the same window to the next viewer (`tools/deck_viewer/main.cpp` carries it through `run_viewer`; the swapchain/renderer is still rebuilt per district). Verified: a scripted Downtown teleport shows exactly one window handle for the whole run. NEW `assets::LoadingScreen` (assets/include/skate3/assets/loading_screen.hpp, assets/src/loading_screen.cpp) plays the ORIGINAL loading movie `screens/main/tiploader.apt` through the AptPlayer (background, 'Loading...' label, spotlight, intro/outro timelines, SetState(1)); `PauseMenuHost::show_loading()` presents it for >= 24 frames and until the intro completes right before the viewer is torn down, so it is the picture the window keeps while the next district loads (screenshots private/transition-0.png). NOT done: the native TipsLoader (Coach Frank tip, stats, hint, leaderboard, feed, skate.reel) is not ported, so all tip modules stay disabled (retail would show one of them; the selection logic is native); the screen is a still frame during the load (the new viewer blocks the thread while it loads; no animation, no message pumping, Windows may mark the window 'Not responding' on slow loads); no outro/fade into the new district; the loading screen is also not shown on the first launch. Textures for the movie are loaded at startup with the pause menu (`load_movie("source/screens/main/tiploader")`).

- LOADING SCREEN MATCHES THE USER'S RETAIL CAPTURE (Claude, 2026-10-28): retail shows 'Loading...' top-left, the stats panel 'From the PCU Department of Statistics:' with five rows (Groin Hits, Total Invert Time, Distance Travelled, Total Bail Distance, Total Spread Eagle Time), the spotlight settled bottom-right and the blue loading wheel at about (1142,625) of 1280x720. Done: `LoadingScreen` now enables the movie's stats module (`TipsLoader.IsStatsEnabled`/`GetStats`, 5 rows), plays `controls/autosave.apt` on top for the wheel (the control publishes `Load_EnableTag` as a _global function; the host calls the instance method it forwards to, `SetLoadingVisible(true)`, because calling the _global function through the AptPlayer left the wheel hidden - cause not investigated), and runs 72 frames so the 58-frame spotlight intro settles. Panel and wheel positions match the capture within ~4 px (private/loadscr9.png vs the user's screenshot). PLACEHOLDERS: the stat rows use the capture's five stat names/formats with zero values (no player profile exists here; retail picks the stats and values natively from the profile, selection logic unknown), and the 'tips' modules other than stats stay off. Still: still frame during the actual load (no animation, thread blocked), no outro, not shown on first launch.
- LOAD TAIL FREEZE, MEASURED, NOT FIXED YET (Claude, 2026-10-28; user: 'the loading screen near the end still has a massive freese when the skater loads in'). The loading screen now animates through the CPU stages (placeholder viewer + `offload()` async + `loading_tick`) and fades out, but the end of a load is still an unanimated still frame of about 1.5-1.9 s warm (longer cold). Warm first-launch timeline (seconds): placeholder viewer 0-0.29; real viewer CPU stages animated until ~2.5; renderer created 2.69; shadows/LUTs 2.74; visual upload start 2.89, done 3.51 (`VulkanRenderer::upload_visual_map`: vkDeviceWaitIdle, textures, buffers, samplers, descriptor layouts, ~0.6 s); `DebugViewer::load` end 3.69; `DebugViewer` constructed in main 3.69-4.01; menu texture upload +0.13; skater attach ~0; GraphSkater::load +0.23 (4.32); first frame 4.44, smooth after. PLAN: (a) after the real viewer exists keep calling `menu->tick_loading(viewer)` and run `gs::GraphSkater::load` (tools/deck_viewer/main.cpp ~428, needs only the skater profile) on std::async, or preload it before viewer creation; (b) upload UI textures early in `DebugViewer::load` and call a host tick callback with the real viewer; (c) add a per-texture progress callback inside `upload_visual_map` so it can tick between uploads (it holds vkDeviceWaitIdle, so tick only between whole texture batches). The timing instrumentation (`skate3_load_time`, tag TMPDBG) was removed; re-add by hand if needed. The earlier magenta-skater regression (visual map built before the native-world block mutated SkateMap) is fixed by hoisting that block first.

- LOADING SCREEN ANIMATES DURING LOADS, FADES OUT, SHOWS AT FIRST LAUNCH (Claude, 2026-10-28): (1) `DebugViewerOptions::placeholder_world` makes a viewer that only owns the window+renderer (one-triangle world); `run_viewer` now starts such a PRELOADER viewer first (first launch: after the pause menu loads; reload: the previous district's PauseMenuHost is carried through `carried_loader` and keeps the loading screen alive while the new menu loads on a worker thread) and ticks `PauseMenuHost::tick_loading` on it. (2) `DebugViewer::Impl::offload()` runs the pure-CPU load steps (`load_skate_map`, `decode_rwcmset`/`load_collision_asset`, `CollisionWorld`, `build_collision_mesh`, `load_retail_world_materials`, `build_visual_map`) on a worker thread while `options.loading_tick` keeps drawing; `options.before_renderer` destroys the preloader right before the real renderer is created and hands over the window. These steps were reordered: the native-world block (it mutates the SkateMap: sky + materials) and `build_visual_map` now run BEFORE the renderer exists (hoisting build_visual_map alone made the skater magenta because the sky/materials were not in the map yet). (3) After the real viewer exists, `PauseMenuHost::begin_loading_outro()` settles the loading screen and plays its own outro timeline over the first frames (the movie's outro is only ~0.16 s, so the fade is short). Verified: contact sheet of window captures (private/rl-contact.png): animated loading screen on first launch and on a teleport (wheel rotates, spotlight moves), one window handle for the whole run, skater renders correctly. STILL UNANIMATED (~2-3 s, GPU/host work that cannot run off the render thread): renderer creation, retail shadow/colour tables, `upload_visual_map` (~1.3 s), menu texture upload, physical skater/graph skater setup (~0.8 s); the last loading frame stays on screen then. Window is blank white for ~1 s at first launch before the first loading frame (window exists before the renderer). Stats rows are still zero placeholders. If Windows reports the window as not responding during those GPU/setup stages, they would need ticks inside `upload_visual_map` or a second thread-safe path.

---
Upstream checkpoint merged from origin/main 467622b (kept verbatim; the section above is the local pause-menu/camera checkpoint):

Updated by: Codex (2026-11-01 camera preview and live keyboard checkpoint)
Current checkpoint (2026-11-01): VIEW_STARTUP.cmd selects skate3_startup_viewer_namefix8.exe, keeps 2% gain and the conditional Topaz FFmpeg path. Only the player/team-name popup text is centered; both typed strings and their titles use measured APT label widths, and the added blue rectangle is removed. All other menu placement and artwork stay authored. Hidden full route confirms Welcome → intro → Coach Frank/Skate 101 → team name/logo → first member/profile name → Play Skate 3; the final playtest now embeds as a child of the existing startup HWND, with a runtime parent/ancestor check, so the setup window stays open. Both team and profile popup captures are centered and clean. Focused career-save CTest passed 1/1; full Release CTest passed 109/109 after building three missing test targets. Fresh route, restored route and career sidecar reload passed with zero Vulkan validation messages; forced termination left the test sidecar hash unchanged. No skate3 test process remains running. Interactive visible focus/resize still needs user playtesting; native profile/container parity, board-sales recovery, a production career-completion caller and full retail gameplay remain open. No commit/push; HEAD and origin/main were at 0b5e024 before these local changes.


### 1. (upstream, Drifty/Claude at origin 467622b) Active task and user instructions

2026-10-28 (Claude subagent, branch `hippy-fix` from d188dfc, worktree
`../cpp-wt-hippy`, build `../hippy-build` (Release, build-vulkan-debug's options),
not merged; junctions removed): the user reported that in the hippy jump "your
feet come off the board before you actually go up". Measured with the new
`--hippy-trace` (heights above the deck): the last 100 tick 185 has the feet at
0.044 and the hips at 0.636; from the first 503 tick the whole crouched skater rises
with the trajectory (feet 0.095 / 0.145 / 0.187 at ticks 186..188) while the legs
extend only 0.5..3 cm per tick. The reference does the same: the 503 skeleton
(82BE0858) puts the animated COM on InitTraj's ballistic trajectory, which starts
at the physical COM with the full launch velocity; Enter's clear_ik keeps the feet
off until time_to_land < 0.2; the graph's Into state raises HippyJumping at its
first tick and blends B_HIPPYJUMP_INTO in over 0.1 s from the crouch. A new private
harness research/private/hippy-ref-stage (copied to the main checkout) replays the
viewer's dumped takeoffs through read-only skate-core: identical positions / roots
at every 503 tick, so the takeoff itself was not changed. One real deviation on
this path was found and ported: the ProcessAnimAttributes 82BDA0D0 suffix's
HippyJumping strength (jump_strength = TrickHeight; the viewer launched every
hippy at strength 0 = the MINI height). Now `research::process_jump_attributes`
(src/ollie_graph.cpp, graph_skater; off with `--host-offboard`): strength 0.4615,
launch 3.55 -> 3.91 m/s, COM apex 1.35 -> 1.49 m above the deck, hippy_jump.txt
503 185 -> 229 (was 224) and 345 -> 389 (was 383). CTest `hippy_jump_vs_rust`
(20,004 jump passes, 2 entries, 88 updates, 0 mismatches); root CTest 116/116 in
`../hippy-build` Release; all 34 scripts 0 graph diagnostics and unchanged state
sequences, only hippy_jump's log changes (`--host-offboard` identical). README
"Off-board" paragraph "Hippy takeoff" has the per-tick numbers. If the real game
keeps the feet down longer, the cause is outside the recovered path (none of the
HOST items runs at the takeoff); a hardware / IDA check of 82BE0858's COM input
and the Into blend would be the next step.
2026-10-28 (Claude subagent, branch `surfaces-port` from d188dfc, worktree
`../cpp-wt-surfaces`, build `../surfaces-build`; not merged, junctions removed):
TU3 SURFACE TYPES in the deck viewer, replacing the HOST "always smooth". New
`tools/deck_viewer/surfaces.hpp`: the wheel surface vote 82C08818 -> Collision+16
(FillPhysOut 82C02FE0) -> the next ProcessInput's state variant override
(82DB4484..4514) and SurfacePhysics 82D86018 -> Processed2540 / 2544 / 2552, which
select the ground profile (PhysicsGround / GroundAnimation / Revert / Slide settings
and wheel material, Slide's power-slide surface); the special-surface writer
82DB8120 (surface 6 -> State69 teleport, 9 / 12 -> State65 wipeout, water ->
Collision 3481 / 28 -> Processed2488 bit 30 / 2924 for WipeoutGround's water path);
the FilteredState stairs counter; LandingOnDeck's 2540. RECOVERED from the TU3
listing (the Rust reference never writes its `surface_default_mode`, so it always
selects smooth): Processed2540's input is PhysOut+24 (collision record) +16, see
README "Surfaces". main.cpp / graph_skater.* / CMakeLists edits are in `==== surfaces
====` blocks; `--host-surfaces` reproduces the previous logs on all 34 older scripts;
`--surfaces-trace`. CTest `surfaces_vs_rust` (private research/private/surfaces-ref-stage,
copied to the main checkout's research/private: 132,416 records, 1,076,520 words, 0
mismatches), `surfaces_rust_tests`, `surfaces_stock_settings`; root CTest 118/118 in
`../surfaces-build` Release. With surfaces the 34 older scripts keep their state
sequences and 0 graph diagnostics (the planter rims north of the spawn are rough;
only carve_after_PopShuvit's speeds move by <0.03 m/s); no re-timing. New scripts
(HOST placements): `surface_water.txt` (drops onto the water channel: 100 -> 300 by
State65, the water path, teleport, then 201 -> 300 by KnownAir's water probe) and
`surface_grass.txt` (the veryslow lawn: one push peaks at 3.6 m/s and the board
stops on the slope; smooth rolls to 9.7 m/s into the wall). Open: the respawn ground
category (the parallel respawn port can use `surfaces::choose_surface`), GrindTrick
202, audio.
2026-10-28 (Claude subagent, branch `respawn-camera-port` from d188dfc, worktree
`../cpp-wt-respawn`, build `../respawn-build` Release; not merged, its junctions are
removed): the TU3 respawn checkpoint history and the camera subject off the board.
New `tools/deck_viewer/respawn.hpp` (skate-core player/respawn.rs History; skate-game
respawn.rs Scene / settings / heading, offboard/contact_queries.rs, input_teleport.rs
horizontal_spawn) and `include/skate3/camera_compass.hpp` (compass headings 6 / 7 / 8
exact, the subject transform selection, the effective skeleton root). main.cpp
`==== respawn ====`: observe every tick, Teleporting 702's request takes
History::automatic, the reply carries Processed1536 / 1600, the teleport places the
deck at horizontal_spawn(checkpoint) and resets the physical skater to the animation
pose; State77 (Processed2496 = 500) for an off-board checkpoint. `==== camera ====`:
the TU3 camera subject in category 500 and in HandPlant 600, the Low graph's OffBoard
branch and OnBoard HandPlant state in `camera_rig.cpp`. Flags `--host-respawn`,
`--host-offboard-camera`. CTest `respawn_camera_vs_rust` (private harness
research/private/respawn-camera-ref-stage, copied to the main checkout's
research/private): 90,548 records, 2,433,682 words, 0 mismatches; root CTest 116/116
in `../respawn-build` Release (serial; one parallel run had animation_pose_stock fail
and pass on rerun). All 34 scripts: 0 graph diagnostics; 33 log identically up to
SCRIPT_DONE with and without the two flags; the on-board camera trace is unchanged
(trick_tour 1,260 / grind_ledge 700 frames identical). Cross-check: with the flags 33
scripts also match the main checkout's build-vulkan-debug exe; hippy_jump differs from
that exe (landings 229 / 389) but matches the README's d188dfc values (224 / 383), so
that exe predates the final off-board merge (rebuild it). Result:
`wipeout_bad_landing` now respawns at the bail spot on the stairs (surface 8 =
off-board checkpoint), SpawnDismounts, and (OPEN, see README "Wipeouts") the Biped
entry starts at ~13.8 m/s and wipes out again (ids ... 300 702 100 500 501 300); on
foot the camera follows the skater (offboard_ground); the hand plant uses
handplant_fs. Details, HOST lists and script results: README "Wipeouts", "Off-board"
(Camera off the board), "Plants" (Hand plant camera).

2026-10-28 (Claude subagent, branch `retime-scripts` from 9b3612a, worktree
`../cpp-wt-retime`, not merged; only `tools/deck_viewer/scripts/*.txt` and the
README / HANDOFF text changed, its junctions are removed): the deck viewer test
scripts were re-timed after 87e34e4 (BoardGround contact flags, so the game's
ground speed model runs). Checked against the main checkout's build-vulkan-debug
viewer; `--host-board-contacts` shows the old behaviour. Ticks below: file ticks
for the script edits, log (lab) ticks = file ticks + 60 for the results.
Re-timed (selected ids new, was): `revert_after_180` first stick point 272 ->
260 and `lflick` 284 -> 272 (the fakie roll goes Turning.Switch.NoPush at tick
343, which has no Revert transition): 200 201 100 103 201 100 102 100 (was no
102), Revert.Fs 334, 100 -> 102 at 337, 23 updates, 3.13 -> 1.85 m/s, -> 100 at
360. `wallride` kick turn 13 -> 9 ticks (13 now turns ~16 deg, was ~8), crouch /
pop 568 / 598 -> 545 / 575: 200 201 100 103 201 100 200 201 100 201 100 (was ...
103 201 100 300: past the wall, a wipeout on the ground), PhysicsGround on the
wall at 673, 12 contact ticks, wall jump 686, landing 703. `wipeout_bad_landing`
turn 41 -> 37 ticks: 200 201 100 103 201 300 702 100 200 201 100 (was it rode
away), WipeoutGround 441 from KnownAir (reason 0, regional force; the old header
/ README said reason 6, which does not fire on this line), Teleporting 727,
riding again. `grind_ledge` both crouches and ollies 11 ticks earlier (279 / 309
/ 384 / 414): 200 201 100 103 201 401 403 701 200 201 100 (was 401 403 701 403
701 200 103 200 201 100: the 5-0 ended at tick 472, before the ollie), 401 at
421, 403 at 452, Takeoff.FromGrind 475, grind pop 479, landing 516. `footplant`
6 ticks later (296 / 326 / 344 / 352): 200 201 100 103 201 601 201 100 (was ...
601 201 401 701 200 100: the release landed back on the ledge as a 50-50).
Rechecked and left alone (same state sequences or cleaner, 0 graph diagnostics,
the header still holds): `pop_strength` (pops of strength 0.2 and 1, 200 201 100
103 201 100 103 201 100; the old-flag run bounced on the ledge and grinded),
`ride_ollie_kickflip` (ollie, kickflip, clean landings, no ledge grind),
grind_rolloff, carve_after_Ollie / PopShuvit (both still end up in the planter
grinds, as before), shuvit_push (the second push is interrupted by a Bumped
against the planter at tick 388, then pushes on), trick_tour (nine tricks, one
200 hop), boneless, handplant, powerslide, push_ollie_kickflip_tre180 (kickflip
pop strength 0.89), carve, manual_roll, pivot_left, steer_left, spin180_*,
air_*, kickflip_camera, fakie_roll. The windows are narrow (wallride 22..24
ticks, wipeout turn 37 only of 34..38, grind_ledge 10..12, footplant 4..8), so a
further physics change will drift them again; README "Wall rides", "Wipeouts",
"Grinds", "Slides and reverts" carry the new ticks.

2026-10-28 (Claude subagent, branch `wallride-port` from 2d6dd41, worktree
`../cpp-wt-wallride`, not merged; its junctions are removed, build dir
`../wallride-build` can be deleted after the merge): the TU3 WALL RIDE feed is
ported into the deck viewer. New `tools/deck_viewer/wallride.hpp` (wall line
82C01F10 + the sixth StartBoard query, contact response 82D93DF0, the wall-jump
launch packet and Ground Exit restore, BoardToolkit filtered normal 82C013F0 ->
Processed576 for the pop, board_reports collect, RidingOutputs = BoardGround
82C07D20 with the wheel lines and the wheel angular drag 82C08634), wired in
`main.cpp` / `graph_skater.*` (delimited `==== wallride ====`; also
`TrajectoryWorld::ThinLineHit` gained `position`). An ollie at a wall: the
selector scores it (Air 444), KnownAir lands the board on it, PhysicsGround rides
it on the BoardGround wheel normal with the anti-gravity force, the auto jump
(82D38800 animated branch, Ground316 -> FilteredState Air and PostInput's
state-frame reset) launches KnownAir. The HOST wheel normal / overall normal
stand-ins (Processed464, Ground80 for push_brake.ground_axis_y and
riding_conditions.surface_up_y, Collision+32) and Processed576 = up are replaced;
`--host-wallride` keeps the old behaviour (all 21 older scripts' logs equal the
previous binary). CTest `wallride_vs_rust` (private research/private/wallride-ref-stage,
copied to the main checkout's research/private: 145,001 records, 2,119,740 words,
0 mismatches), `wallride_rust_tests`, `wallride_stock_settings`; root CTest
106/106 in `../wallride-build` Release. New script `wallride.txt` (curved wall
NNW of the spawn: 100->103->201->100->200->201, PhysicsGround on the wall at
tick 694, 11 wall contact ticks, the wall jump at 707 -> 201 -> landing 724). With the feed 16 of 21 older scripts keep their sequences; five
that cross the planter ledge or the stairs change (carve_after_Ollie,
carve_after_PopShuvit, grind_ledge, pop_strength, wipeout_bad_landing; details
and the measured causes in README "Wall rides"; the wipeout and grinds still
happen). README 141 REF / 39 HOST.

2026-10-28 (Claude subagent, branch `slide-revert-port` from 2d6dd41, worktree
`../cpp-wt-slide`, build `../slide-build`; not merged, junctions removed):
SlideGround 101 (power slide) and RevertGround 102 owners ported into the deck
viewer. New `tools/deck_viewer/slide_revert.hpp` (revert_state.rs: Enter 82D43488,
capture / correction 82D43800 / duration, revert pumping 82D435FC..36A0;
slide_state: Enter 82D3A700 / Exit 82D3A828, angular correction 82D3AB14..AE4C,
sliding force 82D925E0, the UpdateSkateboard 82D3A900 composition; stock settings
from db.big), `graph_skater.*` (Slide / Revert / RevertDir attributes -> Processed
2732 / 2744 / 2472 bit 21; phases slide / revert: ground reckoning, the Slide
steering pair, no revert steering, revert pumping) and `main.cpp` (Enter / Update /
Exit, State66 -> bit 21, State84, Ground wipeout Post; all in `==== slide/revert
====` blocks; `--host-slide-revert`). `script_input.hpp` gains `lflick`. Collision
3475 / 3472 (2468 bits 16 / 17) are REF from the wipeout owner's BoardGround only
while the completed tick ran 102: the viewer's lab-narrowphase stand-in lists the
unloaded deck contacts and ended every revert after one tick. OPEN FINDING (not
changed): the same stand-in keeps the PhysicsGround speed model 82C04F68 off during
ordinary riding (its 2468 & 0x62010000 gate); the global BoardGround flags change
7 of 21 scripts' sequences and every speed (README "Slides and reverts"). CTest
`slide_revert_vs_rust` (private research/private/slide-revert-ref-stage, copied to
the main checkout's research/private: 101,001 records, 5,499,924 words, 0 mismatches),
`slide_revert_rust_tests`, `slide_revert_stock_settings`; root CTest 106/106 in
`../slide-build` Release (serial). Scripts: the 21 older ones log identically with
and without the owner; new `powerslide.txt` (100 -> 101 -> 100, SL_FS_INTO / CYC /
OUT, deck turns 127 deg, 3.48 -> 1.87 m/s) and `revert_after_180.txt` (SlideFs180
after a 180, B_FS_REVERT, 100 -> 102 -> 100, 171 deg in 23 ticks). README 138 REF /
42 HOST unchanged (selector inputs, not observation rows).
2026-10-28 (Claude subagent, branch `plants-port` from 2d6dd41, worktree
`../cpp-wt-plants`, build `../plants-build`; not merged): the TU3 plant states
are ported into the deck viewer. New `tools/deck_viewer/plants.hpp` (Boneless
602 82D4C900 / 82D4C9B8 / launch 82D4CB18; FootPlantManager 82D6FD60 /
82D6F5F0 / 82D6F910 / 82D70070 / Start 82D704B0 / 82D70E40 / Fill 82D71040 and
the KnownAir gate 82D36728; HandPlantManager 82D38430 / 82D37F38 / 82D63D40 /
Launch 82D613B0 / 82D66318 / 82D625C0 / IK 82D633B0; update_plant_roots
82BDEEB8; the ledge filter 82C1F310), wired in `main.cpp` / `graph_skater.*`
(delimited `==== plants ====`: Enter / Update / Exit, the plant skeleton on the
hook, the SkeletonCollision disable counts, Air 446 / 447 / 448, the committed
and State74 bits, the graphs' Air 324 / 320 / 448 / 212 / 208, the plant
attribute flags of every non-contact kind, FilteredState 600 / 601 -> Air, the
handplant's plant reckoning 82D8E1C0) plus `DeckLab::hook_enable_linear_and_angular_soft`
and a script `0 spawn X Y Z` / `--spawn` HOST test placement. `--host-plants`
keeps the old behaviour, `--plants-trace` traces the queries. CTest
`plants_vs_rust` (private research/private/plants-ref-stage, copied to the main
checkout's research/private): 30,097 records, 3,201,254 words, 0 mismatches;
root CTest 104/104 in `../plants-build`. New scripts boneless.txt (100 -> 103
-> 602 -> 201 -> 100), footplant.txt (201 -> 601 on the round planter -> 201 ->
100), handplant.txt (skatepark quarter pipe: 100 -> 600 -> 100); the other 21
scripts keep their state sequences and 0 diagnostics (`--host-plants`
comparison). README 143 REF / 37 HOST, section "Plants" (HOST list: the next
state's driven collision request, the HOST wheel normal in the hand plant gate,
the one-tick-late plant reckoning frame, special surfaces, scoring).
2026-10-28 (Claude subagent, branch `offboard-port` from 2d6dd41, worktree
`../cpp-wt-offboard`, build `../offboard-build`, not merged): the TU3 off-board
owner in the deck viewer, milestones 1 and 2. Getting off (Y), standing,
walking / running / sprinting on foot with the stock biped graph (Biped
controller, cadence, contact toolkit, Ground geometry queries, Ground FeetIK,
the Biped skeleton update and reckoning call), carrying, dropping (LT),
throwing (RT), hiding past MaxDistance and retrieving (LT / the mount) the board
(SkateboardController with its two hand drives in the shared solve), and
getting back on (Mount.Ground -> 200 / 201 -> 100). New files
`tools/deck_viewer/offboard_{types,controller,contacts,possession,air,owner}.hpp`,
`offboard_contacts.cpp`, five CTests `offboard_*_vs_rust` (private harness
`research/private/offboard-ref-stage`, a cargo workspace; 0 mismatches, NaN-payload
pairs counted separately) and scripts `offboard_walk_remount`,
`offboard_drop_pickup`, `offboard_throw_mount`; main.cpp / graph_skater.* /
CMakeLists edits are in `==== offboard ====` blocks; DeckLab / SkaterAssembly
gained volume flags, hook linear disable, hand drives and per-part pair groups.
`--host-offboard` keeps the old behaviour; the 21 older scripts keep their logs.
README "Off-board" (170 REF / 10 HOST). Milestone 3 (same branch): BipedAir 501
(jumping on foot from the Ground launch through the one persistent AirSelector,
consumed at the top of each fixed step; the air mount 501 -> 200), LandingOnDeck
503 and the hippy jump from riding (A + X: 100 -> 503 -> 100 on the landing
manager's trajectory), State63; scripts `offboard_jump`, `offboard_air_mount`,
`hippy_jump`. An off-board Enter now restores the pre-ProcessInput roots before
SetPhysicsState (no script changed). Reference behaviour: a 201 -> 501 kickout's
Enter launch is clobbered by the same tick's requery (README "Off-board").
Milestone 4: the runouts IsRunout leads to need no further owner code (the
stock graph's runout publishes OB_Traj / OB_Air into 500 / 501); verified with
`offboard_grind_runout` (Y on a ledge: 401 -> 500, board let go, remount).

2026-10-28 (Claude subagent, branch `wipeout-port` from 1415864, worktree
`../cpp-wt-wipeout`; fast-forwarded into main, the worktree's junctions are
removed and `../wipeout-build` can be deleted): the TU3 wipeout owner is ported into the deck
viewer. New `tools/deck_viewer/wipeout.hpp` (requests / IsWipeout / IsRunout,
the Ground / GroundAnimation / Air / bad-landing / plant / grind Post / KnownAir
upside-down checks, WipeoutGround 300 and its ragdoll drives, responses and
recovery), `skeleton_feedback.hpp` (SkeletonCollision 82BD4A30 via the contact
spy, pose errors, BoardGround 82C07D20) and `wipeout_owner.hpp` (stock settings,
ragdoll collision modes 7..10 / SetUpNormal, Teleporting 702), wired in
`main.cpp` and `graph_skater.*` (delimited `==== wipeout ====`); DeckLab /
SkaterAssembly gained collision groups, material overrides and the solved
contact rows. Bad landings, grind requests and collisions now reach
WipeoutGround (stock MG WipeOut animations) and the recovery teleports through
702 (MG Motion.Teleport) back onto the board; `--host-wipeout` keeps the old
behaviour. CTest `wipeout_vs_rust` (private research/private/wipeout-ref-stage:
10,606,944 words, 0 mismatches), `wipeout_rust_tests`, `wipeout_stock_settings`;
root CTest 103/103 in `../wipeout-build`. New script `wipeout_bad_landing.txt`
(stairs, reason 6 at 5.30 m/s); `push_ollie_kickflip_tre180` ended in a
reason-3 wipeout with its old timing (its 360 flip landed on the planter's
sloped edge, deck error 1.109 > 1.1 rad and rising), so the demo's kickflip and
360 flip were moved 10 / 20 ticks earlier and land on the flat; every other
script keeps its sequence. README: 138 REF / 42
HOST, section "Wipeouts" (HOST list: checkpoint history, MoveBoard / Wipeout16,
water, external / living-world impulses, LandingOnDeck, off-board runouts).
2026-10-28 (Claude, user away: "continue with grinds also add to the agenda get
manuals, pivots/skitching ... make pop height correct ... relook into the
animations, they are really close but something feels off"):
- Render pose: the viewer skins the character like TU3's physical pose worker
  82DB95E8 (render_pose.rs / skeleton_output): evaluated animation for every
  bone, the 24 solved parts on their mapped bones, mapped locals against the
  nearest physical ancestor, hierarchy recomposed (detached root 0). All 35
  skin joints map to hierarchy bones; bind = RIG_TPOSE through the rig-part
  transform (rig parts match within 1.2e-7). --host-skinning keeps the old
  rigid part skinning. Visible change: neck/head follow the animation.
- Physics mode: Normal by default (TU3 reset 82590028 requests mode 1);
  --physics-mode easy|normal|hardcore. Supersedes "the viewer runs Easy" below.
- Pop height FIXED: 82D93618 measures current height as (COM - Processed480) .
  Processed544; the viewer passed the deck centre and world up. Now the ground
  history's previous ground position (PlayerInput1200) and Reckoning96, so a
  full flat pop is ~3.4-3.5 m/s (was ~3.9), quick flick ~2.4 (was ~3.0), air
  ~46 ticks. Surface speed 2656 is the ground-plane deck speed. HOST still:
  Processed576 (BoardToolkit filtered normal192) = world up (only matters on
  slopes); the --host-air-owner pop site keeps the old stand-ins.
- Deck wobble (82BF2E48/2F18/2FB8, tools/deck_viewer/deck_wobble.hpp, CTest
  deck_wobble_rust_tests): landing from an air category rolls/squishes the
  drawn deck for MaxTime 1 s and tilts the trucks (DebugViewer::set_board_wobble).
- Skeleton error correction (82BD83E0 / 82BEC2C0, correction.rs): the drawn
  skater's parts 1..23 move by the deck prediction error (up to ~3 cm at
  landings); render only.
- Known issue (pre-existing, seen in scripts/pop_strength.txt second pop): a
  full pop with the tail still down (boardZ.y 0.69) goes 201 -> 100 after 3
  ticks, then re-pops 448 -> 451 and flies normally. Not chased yet.
- Foot IK merged (branch foot-ik a227dff, tools/deck_viewer/foot_ik.hpp; see
  the agent's paragraph below). Post-physics order now follows render_pose.rs:
  correction into record parts 1..23, deck wobble into record part 0 (and the
  IK board while it samples), then the IK passes; the drawn correction skips
  parts the IK rewrote.
  Merged scripts: trick_tour sequences/landing ticks unchanged, pops within
  0.006 m/s. pop_strength's last landing now touches one wheel 4 ticks early
  (482), bounces 5 ticks, lands 488 (was a clean 486): the IK-posed feet change
  the deck attitude; the landing IK adjustment (landing_on_deck
  calculate_accurate_ik_offset) is still HOST.
2026-10-28 (Claude subagent, branch `foot-ik` from 558a393, worktree
`../cpp-wt-footik`, not merged): skeleton IK / foot IK ported. New
`tools/deck_viewer/foot_ik.hpp` (skate-core animation/foot_ik: GeneralUpdate
82BDCA38's six stages, two-bone 8296F8C0, PostWipeoutCheck IK 82BF0680 /
82BF0C28 / 82BEDC10; skate-game physics/foot_ik.rs + foot_ik_queries.rs),
wired in `main.cpp` (IK drive frames into `update_animation`, post-physics
leg re-solve after `lab.tick`, toe line tests) and `graph_skater.*`
(pose_globals, Processed2560 contact bone, contact-event 2468 / 2472 bits,
DisableFeetTargetIK, REF support failure + toe positions). `--host-foot-ik`
reproduces the previous binary's logs exactly. CTest `foot_ik_vs_rust`
(private Rust trace research/private/foot-ik-ref-stage, 2,794,000 words, 0
mismatches), `foot_ik_rust_tests`, `foot_ik_stock_settings`; root CTest 96/96 in
`build-footik` Release. Scripts: state sequences unchanged, pops within
0.005 m/s, ride_ollie_kickflip 2nd landing 2 ticks earlier, shuvit_push 2nd
push ends 4.95 m/s (was 5.59: the push leg's ground contacts change). HOST and
evidence: tools/deck_viewer/README.md "Skeleton IK (foot IK)". Merge note:
main's later deck wobble (32a799b) should become the post-physics board when
sampled, and render_pose.rs runs the skeleton correction before the IK pass.
2026-10-28 (Claude, branch ground-port, for the coordinator to merge): PhysicsGround
ordinary riding ported into the deck viewer: manuals and kick turns / pivots now
behave on the physics. New tools/deck_viewer/ground_riding.hpp (skate-core
physics/manual CalcManualEffect 82C047F0 + manual entry 82D376F4 / 82D37960,
heading torque 82D92CF8, SpeedWobble 82C0DBE8, foot forces 82D931E8, speed model
82C04F68, slide friction 82D92970, pump force 82D933D0, straighten 82D92B60,
anti-flip 82D94190, braking / linear drag / push 82D94AE0 / 82D94A20 / 82D948B8,
propulsion, the 82D39338..82D39A18 corrections, PhysicsGroundState, FillPhysOut
82D3A388, the UpdateSkateboard 82D38800 composition, Enter / Exit motion) and
DeckLab ground services (force queue 82C03EF0 / 82C03718 with DeckForceYOffset,
82C07000, 82C075B8, the 82D389DC ground torque, SetLinearDrag 82D9CD60, mass sum
82C06F58, part velocities, truck bases, wheel material). main.cpp runs Ground
Enter / Update / Exit and GroundAnimation's non-jump forces / Exit 82D33DB8 in
game_owner_tick; the graph skater runs the steering prefix with the wobble and
publishes the ground attributes (Spin, Brake, RawTurn, ManualBrake, NoInput,
brake_contact ...) and Animation168 (manual_exit REF). The push is now the
tag-3 force (no lab.add_velocity with the ground owner). CTest
ground_riding_vs_rust (private research/private/ground-riding-ref-stage):
281,000 cases, 14.6M words, 0 mismatches; root build Release 95/95. Scripts
manual_roll.txt (TailManual, deck 16.9 deg on the back wheels) and
pivot_left.txt (KickTurn Left / Right, +130 / -124 deg heading); pushes from
rest 3.54 -> 4.84 m/s; the slow left carve now pivots. README: 118 REF / 62
HOST, section "Ground riding, manuals and pivots" (HOST left: wheel normal,
surface smooth, no wall-contact / skeleton-collision (2472 bit 17) / grind-edge
producers, PredictFutureDeck displacement, contact-state tracking).
2026-10-28 (Claude, branch grind-port, worktree under skate 3 recomp/.claude/
worktrees/agent-ae5e6c181c9910d03/cpp, for the coordinator to merge): TU3 GRINDS
in the deck viewer from the game's selection. New tools/deck_viewer modules
(Rust reference read only): grind_world (static provider of the .skate rails +
WMET: spline blob 82C1E568/82C1F098, loose octrees 82AD6830/82476158, query
82C1EAD8; University 27,008 primitives), grind_core (skate-core grind_contact /
grind_surface / trajectory grind / grind_forces leaves), grind_game (grind line
batches 82C20728/82E0AAD0, the trajectory selector's real GrindEvaluator,
GrindManager pre 82D8A828 / post 82D8AB08), grind_state (states 400..405 and
Nonspecific 701: Enter/Update/Exit, contact + release bodies, pops, Fill
82D40EA0, chromosome + 384 names, camera conditioner), grind_owner.hpp (frame
order glue). Physics APIs added (unused paths unchanged): DeckLab
add_deck_world_force (AddWorldForce 82C03F98), set_angular_drag,
set_grind_materials, update_frequency, total_body_mass;
SkaterAssembly::collision_disabled; DebugViewer::map_rails /
map_grind_extensions. Graph skater: PhysicalPhase::grind runs UpdateGrindStates
82D8E3E0; FilteredState grind, grind_physical / grind_conditions / grind_contact
/ dropping_in published (README 124 REF / 56 HOST, was 117 / 63). CTest
grind_vs_rust (private harness research/private/grind-ref-stage, in the branch
worktree's research/private: copy it to the main checkout's research/private
for the test to run there): 167,195 records, 19,323,664 words, 0 mismatches.
scripts/grind_ledge.txt: 100->103->201->401->403->701->200->201->100 on the
round planter north of the University spawn (Grinding.FS_50_50.Cycle /
FS_5_O.Cycle, Ollie.Takeoff.FromGrind); grind_rolloff.txt 100->103->201->401->
701->100; seven older scripts unchanged. Still HOST: KnownAir grind air assist,
grind Post wipeout checks and all wipeout requests (reported only), collision
response 82D944E8 in grinds, Nonspecific anti-flip, grind head tracking, grind
trick 202. README "Grinds". Root CTest (fresh Release build in the external
build dir Native build/grind-build: the nested worktree path is too long for
MSBuild's tracker logs) 94/94 = the 93 base tests + grind_vs_rust.

DONE, committed (Claude, user /goal): "all trick animations with graph
smoothing and game parity". Plan/status/evidence: research/ANIMATION_GRAPH.md.
New tree `animation/` (data, graph, playback, input, host; independent of
skate3_core physics) is a C++ port of the Rust reference's TU3-anchored stack:
stock banks + VBR, stategraph runtime, playback trees/transitions (TU3
smoothstep 82B963D8), ActionGraph + MotionGraph hosts (every family), input,
stock settings from db.big, and the SkaterAnimation actor. Root option
SKATE3_BUILD_ANIMATION (on with the deck viewer) adds it to the root build;
VIEW_SKATER / VIEW_DECK now drive the skater with the stock graphs
(tools/deck_viewer/graph_skater.cpp; HOST clip sequencer + OllieRunner removed;
README observation table 99 REF / 81 HOST / 0 absent after porting the
reckoning, turn conditioner, pumping, bump, COM-filter and deck-angle producers
into tools/deck_viewer/riding_reference.hpp; A/X push now comes from the graph's
push_contact event via the 82D948B8 speed change and lab.add_velocity;
physics untouched).
Evidence: every layer matches the Rust reference; the actor replays 357 / 357
recorded reference scenarios bit for bit in Reference mode (217 production-
frame + 144 actor-level scripted; 86,399 / 86,401 ticks, the other 2 the
documented missing-clip TU3 deviation), covering 576 of 576 OnBoard.Trick
states (3 NoComply/PlantingFoot states via an injected MG intent that nothing
in TU3 publishes). TU3 runs the skater graphs as GENERATED controllers
(found with the user's partial debug symbols, `s3 debug symbols/`): compiled
graphs equal the data, controller semantics differ; `Tu3Generated` mode (the
actor's default) reproduces all 5,460 stock expression evaluation trees, and the
TU3 configuration runs all 86,399 recorded ticks without diagnostics. TU3's own
pose code (tools/listing_interpreter anim_pose_tu3, ctest
anim_pose_tu3_interpreter) matches the C++ VbrBlockBoundary path on all 86,399
ticks: local/global matrices exact, pose words exact except the unread SQT scale
lane 3 (TU3 copies lane 0). TU3 builds the skater's ACS in DEFERRED mode
(82858A30, inferred for the physics skater), which quantises clip times and
Blend/ChannelBlend weights before the arithmetic; ported as
CommandEncoding::Deferred (pose_evaluator, SkaterAnimation default, viewer uses
it) and compared with TU3's deferred pipeline in the harness's deferred task
(results and formulas: ANIMATION_GRAPH.md "TU3 interpreter check of the pose
path"). Reference-mode replays use Immediate. Drifty's 571bc6f (retail camera) was
pulled 2026-10-27 by checking out its files and a 3-way merge of CMakeLists.txt
and tools/deck_viewer/main.cpp (backup patches in the session scratchpad); the
viewer feeds the camera a player frame (effective deck transform on the ground,
held from takeoff to landing), pushes/steers in that frame, and the forward
arrow is gone. private/camera.s3cam + camera-names.txt + stock/data/camera/*.shk
generated locally. Root build-vulkan-debug Release (SKATE3_BUILD_PHYSICS_ATTRIB_TOOLS
now ON): CTest 86/86. Standalone: build-anim-all 39/39.
Recordings: research/private/anim-graph-parity (run.py, FORMAT.md); audit:
research/private/tu3/symbols/audit/REPORT.md. Pop height NOT a bug: the jump
is the transcribed 82D93618 and the stock physics_mode data makes Easy ignore
jump strength (JumpMinHeight = JumpMaxHeight = 1.71 m; Normal 1.33-1.71,
Hardcore 1.21-1.71; Hash_BE3F74F978D777E5 alt minimum 1.53 / 1.33 / 1.33);
the viewer runs Easy (scripts: strength 0.2 and 1.0 both pop 3.9 m/s). Flips
losing speed FIXED: the viewer passed the current deck velocity as Processed704;
now the REF prepared jump velocity (PrepareJump snapshot of the ground velocity,
slope gravity after) - kickflip keeps 4.70 m/s through the air (was 4.2).
Open: lean/pump/bump, push forces, grinds/manual/wipeout/
off-board observations in the viewer are HOST stand-ins or absent owners.
PHYSICS RULE CHANGED (user, 2026-10-27): "drifty hasnt done any physics work
ingore that well do our own shit its my repo" - physics edits are allowed now;
the old "Drifty owns physics: no physics edits" lines below are superseded.
Viewer skater placement (2026-10-27): SkeletonRootFrames 82BE0318 ported from
skeleton_root.rs into tools/deck_viewer/skeleton_root.hpp; the physical skater
is placed at animation_to_world x part (ground and air), the air hook target is
its animated board target (82BDDA5C), and the graph's riding skeleton X/Z, fakie
board axis and off-board analog Z read the previous tick's effective root
(viewer README: 103 REF / 77 HOST). Flips no longer turn the skater (360 flip
hips 55 -> 25 deg = the clip's own motion; `--skater-on-deck` restores the old
carrier); the camera's reckoning up / ground normal are held from takeoff.
Air reckoning (82D8DBD8, BodySpin 82D8BF58, BodyFlip update 82D8EC70) ported
into tools/deck_viewer/air_reckoning.hpp and run in the graph skater's air phase
(CTest air_reckoning_vs_rust: 364,604 words exact; held left-stick spin turns
the heading 96 deg; README 106 REF / 74 HOST). In progress (background agents,
2026-10-27): air trajectory selector / KnownAir time-to-land
(tools/deck_viewer/air_trajectory.hpp, hook: GraphSkater::tick
air_suggested_normal) and the PhysicalPlayer state selector 82D8ADE8
(tools/deck_viewer/state_selector.hpp, header-only, integration pending). Then
grinds, wipeouts, off-board. BeginBodyFlip/ResetBodyFlip belong to KnownAir.
Rust is read-only (private staged copy
under research/private/graph-ref-stage). cmake is in the VS BuildTools CMake
bin (not on PATH).

2026-10-27 (Claude, uncommitted): state selection + KnownAir INTEGRATED into the
deck viewer; the physics state now comes from the game's logic, not the HOST
Air owner. main.cpp `game_owner_tick` runs in frame.rs order: ForcePhysics
latch (Skeleton16420), ProcessInput flags / contacts / ground position
82C02840 + history, PostInput 82DB5588 + latches 82DB5CF8 (new
tools/deck_viewer/physical_player.hpp), CalcSuggestedState 82D8ADE8
(state_selector.hpp), SetPhysicsState Enter/Exit (hook via lab.enter_air /
enter_ground), the GroundAnimation pop + trajectory launch, the PhysicsAir
trajectory owner and the KnownAir clock (air_trajectory.cpp added to
skate3_deck_viewer); State16 / Air 184 / 437 / 144 / 32 reach the graphs
through GraphSkater::tick's new PhysicalPublication (graph_skater.*:
FilteredState 103/201, force_mode, attribute flags, collections()). Every
scripted trick runs 100 -> 103 -> 201 -> 100 (pop shuvits add 201 -> 200 ->
201 on a tail contact under the DangerZone latch); all seven viewer scripts
keep launches = landings with 0 diagnostics; `--host-air-owner` restores the
old owner (logs equal the previous binary tick for tick). Published KnownAir
time-to-land vs the actual landing: mean |error| 0.052 s (old ballistic
stand-in 0.034 s; the prediction lands 2-6 ticks late on flat ground). README
(tools/deck_viewer/README.md "State selection and KnownAir"): 117 REF / 63
HOST. Air spins (coordinator: "much weaker than retail"): KnownAir now runs its
own Reckoning call (new tools/deck_viewer/known_air.hpp: InitTrajectoryInfo,
CalculateBodySpinSpeed 82D360B0 / BodyFlipSpeed 82D35F40, alignment weight,
Enter/Exit, Reset/BeginBodyFlip in graph_skater.cpp), so held spins use
BodySpin's proportional path instead of PhysicsAir's 2 rad/s auto clamp:
air_body_spin peak 7.97 rad/s, heading turn 301 deg (old PhysicsAir path 4.6
rad/s, 96 deg). CTest known_air_vs_rust (new private Rust harness
research/private/known-air-ref-stage, skate-core air/known through a recording
runtime): 20,000 cases, 2,880,000 words, 0 mismatches. HOST left: wheel-line
distance 856 = 0 (no natural air, PROVISIONAL), grind / external path / slide
/ revert / wipeout / off-board inputs neutral, KnownAir's COM-following
skeleton, foot plants and RestoreVelocity not run, request_teleport ->
T-style reset, unsupported selections kept at the current state. Root
build-vulkan-debug Release, CTest 92/92.

Previous task (Codex) kept below: original startup/boot/press-to-play, now
committed with FE audio as 34e6a6d.
Renderer fixes were pushed to main as9fd563a. Current task: original Skate3
startup/boot/press-to-play. User asked for VIEW_STARTUP.cmd to inspect it. User
explicitly prohibits approximating it: recover original states/assets/transitions
from code before wiring them. References are leads; verify against Skate3 TU3.
(Superseded 2026-10-27: physics edits now allowed.) Preserve prior renderer changes.
Rust is read-only; no RPCS3 access; original game inputs stay private.

## 2. Repository and working tree

Active checkout: `G:\Skate 3 recomp\skate3-cpp-playtest`, branch `playtest/pause-menu-plus-main`, HEAD `571bc6f2c86f589ba817026a9ddf3fc8aeee4d84`. GitHub main was freshly queried through the connected GitHub account and has the same SHA; local origin/main matches. Shell `git fetch origin main` failed because the Git credential helper's MSYS process could not initialize (NtCreateDirectoryObject access denied). The connector provided the authenticated remote-state check; `git merge --ff-only origin/main` returned Already up to date. No new upstream commits were available. Branch name was retained because main belongs to another linked checkout.

Verified complete dirty-file backup: `private/physics-cleanup/20261027-193408/before-cleanup.zip` with SHA256 manifest and tracked.patch. All79 pre-cleanup modified/untracked files were backed up and verified before changes. `cleanup.json` lists11 restored tracked paths,45 archived untracked files and23 preserved files. Archived originals also live below its removed/ folder. Earlier backups/stashes were not applied/dropped.

Remaining local changes: menu registry model/extractor/logging, VS generator compatibility scripts, HANDOFF, docs/systems guides, HUD/mission/menu reports and HUD/mission exporters. Original private exports/assets/generated inputs remain. Published camera code remains in571bc6f. Archived physics modules/tests/tools/reports remain removed. Physics algorithms match the cleanup baseline; root/viewer CMake and deck viewer now have new opt-in mission runtime integration hooks.

A fresh Release/x64 build-vulkan-debug ALL_BUILD now succeeded with SKATE3_BUILD_MISSIONS=ON (MSBuild /m:1, VS18). New opt-in mission library uses local unmodified Lua5.1.5 at private/third-party/lua-5.1.5/src, downloadable/verifiable with tools/mission_data/setup_lua51.py. Root CTest49/49 passed at the entry milestone; final reward cleanup passed both focused entry tests. Original-source regressions passed. Renderer poster/lifecycle smoke exited cleanly, Vulkan validation0. Build/test/smoke logs: private/missions/. Latest correction relaunched the interactive deck viewer at film_univ_05 with --menu-open1 for user testing (exec session17333); the older session65018 was closed cleanly before rebuilding. Finite smoke runs exited cleanly. Earlier unrelated runtime statements below are historical, not instructions to restore physics. Retail data: G:\Skate 3 recomp\data. The supplied/earlier mapped code/data identity comparison is documented in research/PARTIAL_DEBUG_SYMBOLS.md; annotation provenance caveats remain.

## 3. Implemented state and evidence

LATEST CORRECTION: Challenge Map integration + text placement. Original APT
challenge_info5F4F..68 uses maxscroll*26+10 for description spacing. Interpreter
maxscroll was constant1; shared wrapped-line measurement now drives renderer,
textHeight and maxscroll. Original scripts position objectives without manual
coordinate changes. Native/host Array instances also lacked Array.prototype
methods: AddItem.push silently failed, so lists could not navigate. Per-player
Array prototype fallback fixes it. Tests cover wrapped-description overlap and
original map list navigation/details/objectives/Back/selected Teleport ID.
ChallengeMap open completes deferred OnLoaded after player construction.

MissionHost populates source-backed entries; PauseMenuHost shares original map
model/resources; map SetState20/mcChallengeInfo.SetMode3 displays original CIC.
Teleport ID is consumed once and uses existing HOST locator reset; no physics
algorithm changes. Mission-enabled deck viewer autoloads existing local bundle,
while --mission-inspect only additionally selects initial spawn. Standard Start/
Tab > Challenge Map works. Deterministic --mission-entry-input also accepts
pause/select/down/back for smoke navigation. Native marker projection, listing
hierarchy/order, save gating and full mission progression still pending.
Fresh root Release/x64 ALL_BUILD and CTest49/49 pass; map details190frames and
travel310frames clean, validation0. Details screenshot inspected. Private logs,
actions and screenshots: private/missions/map-research/. Earlier statements
below that map admission/listing is unchanged describe the previous milestone;
latest report is research/MISSION_ENTRIES.md. No upload/commit/push.


UNIVERSITY MISSION RUNTIME (2026-10-27): new missions/ C++ library and lab,
tools/mission_data/{setup_lua51,prepare_district,university_regression}.py,
viewer/examples/mission_host.hpp. Root option SKATE3_BUILD_MISSIONS defaultsOFF;
locallyON. Lua5.1.5 public source SHA256 verified and original license retained
under ignored private/third-party. Runtime uses stock host-double Lua source,
not original float-number bytecode; no numeric/Xbox ABI parity claim.

private/missions/University.s3mission selects exact world_stream DIST_University,
not ID substring:125 definitions incl templates/debug/online/freeskate records,
125start locators,348original predicate sources byte-matched to exported payloads,
684triggers.681unrounded composed boxes support HOST point queries;3 original
shape/AABB warnings remain disabled and listed in University.json. Bundle hash
bdb14228823720316a74d0060f7be414762ede2f191a390d08a6305ca1b44cdb.
No source predicate is rewritten per mission.64-bit trigger GUID + district/name
must match; native skater overlap/admission remains unverified. InitVars nil-only
scalar helper and initial-entry convention are explicitly HOST/provisional.

Runtime preserves successful scalar vars transactionally, missing APIs/telemetry
report errors and do not commit partial vars. Limits reject runaway scripts,
invalid coordinates, nonboolean results and unsupported nested vars. Frame API
has optional sequence/completion/offboard/wipeout/session-marker and trick-group
values; never derive success from input buttons. All348original sources compile;
empty-frame audit reports196unported-API/reference gaps, fully logged. It is not
a support percentage. Predicate true does not latch status or award progression.
Initial Owned membership retained; no native scheduler/Owned/Killed-It/failure
flow, race AI, scoring pipeline, mission admission/cinematics/rewards/save yet.

First mission film_univ_05:2original predicates,6matching volumes. Seven synthetic
semantic-event scenarios/12checks cover positive requirements and reset/entry/
missing-telemetry negatives; truncated bundle rejected. See private/missions/
regression/. These are HOST synthetic traces,not native gameplay captures.
47/47root CTest pass; final focused mission tests and original-source regression
pass. New mission library also builds/W4/WX/permissive-. One incorrect attempt
to build missions/ALL_BUILD.vcxproj failed (no such project); root ALL_BUILD
then completed correctly. No required generated/optional registered test omitted.

Deck viewer --mission-inspect ID now drives original entry presentation. Its
initial ID selects original locator translation + existing1m diagnostic drop;
roaming source-backed entries use original extents and HOST nearest point tests.
No native locator orientation/intro yet. Original actionoverlay2 HUD state1,
challenge_signup poster state20, animations, glyphs, real exported strings and
Owned objective rows execute through existing AptPlayer. Optional unsupported
reward displays (including per-objective 1234 sample) are hidden. Acceptance
begins existing position-only probe; missing semantic APIs remain explicit. No
mission completion or progression fabricated. Native world ribbons absent.

New files: missions/{include/skate3/missions/entry.hpp,src/entry.cpp,
tests/entry_tests.cpp}; assets/{include/skate3/assets/mission_entry.hpp,
src/mission_entry.cpp}; tests/rendering/mission_entry_tests.cpp. Catalog/packer
S3MIS002 adds authored signup extent; loader also accepts legacyv1 with extent0.
New generic lifecycle and optional owned-frontend UI tests cover nearest/bounds,
confirmation selection, accept/decline/reopen/outro and no sample reward content.
UI resources share existing PauseMenuHost texture slots; lifetime order keeps
resource providers alive through entry-player destruction.

RECOVERED scalar evidence: ReevaluateActivityPrereqs82D53F70 at82D54110..44
reads8022BA64CB8E431D; annotated GenerateLocationActivityBBox82BD2858 uses
supplied extent, fallback40 for nonpositive. Cube half-extent is INFERRED;
VMX128 vector bounds remain partly undecoded by generic Capstone. Native
signup tester/priority/prereq/11-state admission remain unported. Private
scalar listings and original APT export are in private/missions/entry-research
and entry-ui. Research/MISSION_ENTRIES.md has addresses and policy boundaries.

Validation: root Release/x64 ALL_BUILD succeeded (VS18 MSBuild/m:1);
49/49 root CTest passed after entry implementation, original-source7scenario/
12assertion regression and truncated-bundle rejection pass with v2. UI test
initially failed to compile due missing viewer include; linked the existing
viewer target. UI test caught sample rewards in nested Owned rows; suppressed
unprovided sections and retested. Final reward label/icon cleanup passed both focused entry tests. Renderer
poster65frames and lifecycle190frames (open/decline/reopen/accept) exited
cleanly with Vulkan validation_messages0; final poster screenshot inspected.
The accepted probe reports2missing gameplay API paths as expected. Logs and
screenshots live in private/missions/entry-research/. --no-menu now keeps pause
toggling disabled while entry presentation can still load. Missing original
frontend resources produce an explicit mission startup error. git diff --check
passed; the existing crossbar CRLF conversion warning remains informational.

Next: native priority/prerequisite/gating and world-ribbon presentation, connect
Challenge Map admission; then verified Frame producers and objective scheduling/
results, cinematics/rewards/save. Neither source compilation nor a signup poster
means full missions are playable. The earlier interactive process was closed
cleanly to rebuild; finite smoke runs exit automatically. No game left running. Nearby HUD65frame --no-menu smoke also clean/validation0, screenshot inspected; original prompt legibility/placement still needs a retail capture comparison.


PARTIAL DEBUG SYMBOLS (2026-10-27): supplied sk83_tu3.i64 has59309 named
addresses (22789 MSVC-mangled),38883 function/tail records,48795 type records
and35976 TIL symbol records. Versus base:24418 added named addresses,324 renames.
Both IDBs store exact supplied-XEX SHA256 c6a17c7f...a1c61e; independently checked
container bounds/CRC and all original file hashes unchanged. Newly unpacked
and prior mapped images are18546688bytes, differ only34bytes belowoffset1000;
every byte at/above1000 matches. Corrects old stale18022400byte handoff statement.
17,695,367 defined IDB byte values checked;1589 differences confined to imported
stub range82F9C7D4–82F9D9A9, same in both databases (loader reconstruction inferred).
IDA9.5 idalib still exits2 at init; offline pyidbutil/python-idb readers worked.
Read-only reference unpacker executable used; no original/reference saves.

1351 distinct VLT field hashes resolved from type-member spellings (1583 schema
matches,zero ambiguous spelling matches). HUD catalog v2 corrects flags to
substitute_trick_group, variant to fakie_variant, completion_delay to
min_trick_time. Original names SubstituteTrickGroup/FakieVariant/MinTrickTime
hash exactly; BaseScore/ScorableID/localization field names also checked.
Curve hints corrected to DuplicateTrickPenalty/PointRateScalarVsBaseScore.
Source values unchanged; full HUD verification passes208sources/478textures/
101native checks/300enum joins,SQLite integrity/counts. Mission export unchanged;
field crosswalk is a separate augmentation. Guides link full evidence report.

Native bridge leads: TrickDisplayCmdTranslator Initialize825C23B0 and callbacks
825C2700/825C27C0/825C2888; HUDComponents Initialize8265B870; ChallengeMap
translator Initialize8264A8A8; FreeSkate traffic getter825AD680.567 APT literal
call sites link to symbol candidates across21distinct names; receiver/registration
and argument contracts still unverified. Selected2879functions include HUD432,
frontend886,missions808,reference-only physics927 (overlapping topic counts).

Critical correction: old crossbar-dispatch lead826004A8 is withdrawn. It is
inside825FFE08–8260052C, annotated CaC::GetStringValue; original .pdata confirms
start825FFE08 and next82600530,not826004A8. Recover actual crossbar dispatcher.
At820862A8 singleton data label conflicts with proven332-entry trick table;
do not trust that annotation. EScorableID type covers269matching retail entries,
NUM269 omits63later entries.331selected enums/3056members;3051ordinary values
match separate TIL symbols. Five-member objective-status bitfield decoder gap:
export explicitly uses original unique TIL symbol values,not decoded deltas.
Types retain names/raw blobs; reader does not compute ABI offsets/sizeof.
Annotation compiler/PDB provenance and signature validity remain unestablished.
No runtime build required/performed; archived physics remains removed.


PHYSICS CLEANUP (2026-10-27): restored root CMake, skater_assembly header/source,
ANIMATION_DECODER/PHYSICS_RETURN tracked reports, deck viewer main/CMake,
listing interpreter/CMake and physics attribute dump/CMake to origin/main.
Untracked animation/root/orientation/pose modules and tests, alternate viewer,
physics comparison/export tools, differential sources, physics research and
root build logs are archived under the backup above. Camera remains published.
All23 unrelated dirty files matched their backup hashes before handoff update.
HUD export verification still passes. No source build/test run for this cleanup;
old build outputs must not be treated as current. Historical checkpoints below
are retained for context only and must not override this removal request.


SYSTEM KNOWLEDGE GUIDES (2026-10-27): docs/systems/README.md links three new
explanatory guides: HUD_SYSTEM.md, MENU_SYSTEM.md, MISSION_SYSTEM.md. These
explain relationships and runtime boundaries rather than only extraction counts.
Cross-system links cover Challenge Map listings, career/profile values and
trick event/scoring/display separation. Canonical133-entry registry versus prior
132-entry menu extraction checkpoint is explicitly distinguished; no runtime
fix claimed. Missing movies, callback/dispatch gaps,192 unresolved mission refs,
16 spatial warnings and XEX/TU3 identity warning remain visible. Local Markdown
links and whitespace checked. No runtime source/build changes or publication.


HUD/TRICK DATA CHECKPOINT (2026-10-27): user requested parsing all HUD and trick
 display data. Complete available-source export is private/hud-data/README.md,
tricks.csv/json, movies/geometry/fonts/actions, hud-states/scoring-tuning,
native tables, original raw payloads and hud-data.sqlite. See research/HUD_DATA.md
and tools/hud_data/README.md for evidence, reproduction and explicit gaps.
36 root movies,48 including dependencies,89 HUD states,633 scoring/HUD records.
332 native trick enum slots;314 VLT trick records =300 matched enums +14 templates;
299 localized labels.151 text fields,9846 placements,486 labels,719 action streams,
794 functions,1588 literal call sites,5 fonts,478/478 decoded mip0 PNGs.
208 source SHA256/size checks passed;101 independent C++ asset checks have zero
 differences; all478 texture pixel checks passed. SQLite integrity/counts OK.
Exporter returned zero errors. Standalone Release native helper built under
private/hud-data/native-build, linking the existing C++ assets reader library.
Missing supplied imports: controls/results_lb.apt and controls/game_icons.apt.
Mixed-format online_chyron native atlas rejection is resolved by checked fallback
for all10 textures and explicitly annotated. GetURL dynamic loads parsed; GEO
line records correctly use2 vertices (filled/textured3). Full raw data retained.
Native tables recovered directly at820862A8 (tricks) and8302F1A8 (screen registry).
Scoring field role hints remain reference-derived; callback contracts and live
runtime behavior are not proven. Original XEX/TU3 identity warning remains.
No HUD gameplay/renderer wiring done. No Rust/RPCS3 edits or commits/uploads.
Prior mission catalog and dirty menu/physics/camera work preserved. Next task is
user-directed; runtime HUD integration requires executing authored scripts and
recovering callback/score/trick-composition contracts, not drawing replacement UI.


MISSION DATA CHECKPOINT (2026-10-27): user requested parsing all mission data and
put menus aside. Complete export: private/mission-data/README.md, missions.csv,
missions.json, per-definition detail JSON, objectives/progression/stategraphs,
all collections/schema, references, original Lua source + decoded bytecode,
spatial records and searchable mission-data.sqlite. See research/MISSIONS.md.
All508 collection banks parsed (14319 records,329 classes) with zero errors.
493 challenge definitions include templates/debug/online records; not a count
of playable career missions.2533 objective/group/failure records,1369 progression
records,445 localized titles,420 start-locator matches.3133 logic references,
2723 unique payloads,965 unique parsed Lua5.1 bytecode chunks.2549 mission +11
world trigger volumes,1039 locators,5001 arenas.598 script/config files and50 EB
archive indexes retained; one non-EB music overlay explicitly inventoried only.
192 unresolved refs and16 shape/AABB consistency warnings remain flagged with
original values intact. No guessed replacements; no mission execution claim.

Independent existing C++ BIG/VLT reader matches11682 collections and107235 own
scalar/array fields across the three main banks exactly. SQLite integrity ok.
New offline tool: tools/mission_data/export.py and audit.cpp; reference source
is read-only. Initial seven-bank failures were valid empty eight-byte array
headers; handled by the exporter, not a shared physics/runtime reader change.
Preserve all prior local physics/menu work and the running user viewer. Nothing
was committed/pushed for this task;571bc6f is still the camera-only publication.
Next: use the exported mission data as requested by the user; menus remain set
aside. Native mission scheduling/objective evaluation/save execution has not
been wired into the C++ runtime. Do not infer that parsing makes missions playable.


HISTORICAL PAUSE MENU CHECKPOINT (2026-10-27): see [PAUSE_MENU_SUBMENUS.md](research/PAUSE_MENU_SUBMENUS.md). User has switched this task back to pause menus; their friend is handling physics. Existing pause crossbar and Challenge Map routes are in place. Career Main A currently routes only Challenge Map; all other rows log a `state not ported` event, and CoreMenu.InitializeSubOption remains a stub. Authored user-owned movie assets for profile/team management/Free Play are present under ignored `work/retail-ui/authored`; exact TU3 screen/FE dispatch mapping and required callbacks must be recovered before routing. Next: trace every Career row through TU3 `sub_826004A8`, use the extracted screen registry to wire verified original movies, then build reusable FE push/pop and menu_picker behavior. No GitHub upload, commit, or push. Physics findings remain historical in FOOT_IK.md; do not modify Rust or RPCS3. One source-level mismatch in the C++ viewer was fixed: during retail ollie, board-hook targeting and the physical skater root reconstructed different animation carriers. Both now consume the same RootFrames-derived world board frame. Fresh Release viewer build succeeded; scripted 60-tick ollie trace reached POSE_OLLIE, with logged root/deck basis-position error about 3e-4 units before pop. This shows carrier agreement in that trace only; it does not prove feet are planted, coupling is physically correct, or user-visible jitter is fixed. Retail db.big was queried directly for named foot-IK scalar values; Rust source only guided field names and TU3 leads. Current checkout has no native-parity foot-IK stage. A provisional HOST post-physics toe/foot target remains available only behind `--host-foot-ik`; it uses recovered target/bounds and is limited to ground/takeoff. It does not solve the two-bone leg or reproduce native blends. It is disabled by default after user reported float and landing shake. No commit or upload.

FOLLOW-UP (2026-10-27): user reports feet intersecting the deck, floaty motion, and missing low easy-mode ollies. A 12-tick crouch diagnostic reached TRICKHEIGHT 0.130549, but easy-mode jump finalization selected MIN_JUMP strength 0.2; the resulting 60-tick scripted trace rose 0.363556 m. This confirms a low-height input path exists while the current physical jump clamps it to the authored minimum; this is not a visual parity result. During an active ollie, the renderer evaluates the retail TRICKHEIGHT phase-blend tree but RootFrames previously used one cached low/high leaf pose for the board. The viewer now derives board part 0 from the same tree blend and normalized phase before RootFrames. MSVC ClCompile and direct generated-project Release link succeeded after CMake reconfiguration. Fresh low (12 crouch ticks) and mid (24 ticks) traces against the rebuilt executable reached POSE_OLLIE and shut down cleanly. Low: trick height 0.130549, MIN_JUMP strength 0.2, pop 3.84543 m/s, rise 0.363319 m. Mid: trick height 0.846165, strength 0.846165, pop 3.81888 m/s, rise 0.81044 m. Retail easy physics_mode data has +68 JumpMin = +72 JumpMax = 1.71 m, so pop height is not expected to track trick height in this mode; visual ollie height is a separate animation blend. The blend-driven board-root edit runs, but low trace rise differs from the prior cached-leaf run by only 0.000237 m, so no meaningful correction is demonstrated yet. `tools/physics_attrib_dump/dump.cpp` now prints raw field bytes as well as the first scalar, and was rebuilt locally; no game data was modified. Retail `physics_skeletonik/default` vector words are now fully captured in `research/FOOT_IK.md` from raw db.big field bytes: PostIKPadding=(0.02,0.1,0.03); IKOnPadding=(0.0075,0.1,0.03); IKOffPadding=(0.045,0.1,0.045); IKBoneOnDeckBBox=(0.2,0.07,0.45); FootOnDeckPadding=(0.05,0.06,0.05). The live interactive run has now shown XInput ollies at tick 133 (gesture/trick height 0.716981), tick 368 (0), tick 496 (1), tick 627 (0.339623 gesture but trick height 0), and tick 725 (0.150943 gesture but trick height 0). Their observed pop velocities stayed about 3.82-3.86 m/s, consistent with easy JumpMin=JumpMax. The interactive viewer remains open for the user. Next: continue the foot/deck work below; confirm the host target visually during ground/takeoff and replace its direct body translations with the native two-bone physical solve and blend/state gates. Updated viewer is currently running interactively for user testing; XInput slot 0 connected at launch. No upload/commit.



HISTORICAL TEAM SETUP: user requested sharing generated shaders/all inputs and
accepted a build workflow instead. docs/TEAM_SETUP.md covers both routes.
SETUP_NATIVE_SHADERS.cmd regenerates GPU includes and paired character bank;
explicit owned-data/Rust/export roots, cached-bundle route tested byte-identical.
private_build_bundle.py exports/imports1259 inputs with SHA256 verification and
conflict refusal. Five synthetic tests pass. Ready local ignored bundle:
private/sharing/skate3-build-inputs.zip (about317MB; renderer inputs284ec31).
Portable runtime paths: private/game-data/big, private/menu/tu3-mapped.bin,
private/joystick and private/University.skate. No generated game data/code is
published. Independent source-only test under sibling Rust .local/team-check,
build log TEMP/s3-team-clean-build.log. Source-only build passed. Fresh tests
passed41/41, then the two installation-path stock tests passed after importing
deck.s3deck and pointing CMake at private/joystick (43 total). Build-Viewer now
sets that local joystick path automatically. Fresh physical-skater/menu runtime
used only imported inputs, private joystick and local BIGs; validation0.
Historical renderer note; it does not override the current instruction: no GitHub upload/push or commit unless explicitly requested. Physics work is now active; latest status is above.


LATEST: docs/rendering/SKY_POSTFX.md. User requested sky, exposure/saturation
and subtle bloom from matched RPCS3 comparison. Original sky dome230vertices/
380tris, panorama and sun gradient are now packed by tools/prepare_retail_sky.py
into ignored private/retail-sky/University.s3skater (byte-reproducible hash in doc).
Original sky_defaultPS runs; camera-relative anchor from owned data, HOST far
placement. Original tree_defaultPS/treeanimate_defaultPS now run with actual
S3 rendering/default view/light fields; CPU producer follows S2 reference,
camera convention INFERRED. Frozen noise UV at explicit animation time0;
wind/displacement not implemented. World generator now12 programs; material
count7289/8547 inclsky. Input flags128sky/256trees, bank word39noise.

Recovered missing final output multiplier from Xbox postfx_fast_uberPS:
c254.x bits3FB47AE1 =1.41. Final scene*1.41+bloom occurs before FE blur/UI.
Bloom extraction/combine follows original S3 math; Gaussian/graph reuses S2
reference, quarter/sixteenth two visible levels, owned post_fx/bloom values
.4 threshold/0 saturation/.1 medium/.5 fine. Full native pass-state/sampling
phase not verified. Four small images + six descriptors; resize and MSAA tested.
World exposure separate from character baseline: fixed authored maximum2.5,
matching Rust startup; NOT native live auto-exposure. --legacy-exposure selects
prior default1, --no-bloom retains final1.41, --no-grade skips LUT.

Colour selection unresolved: database requests absent cc_financial.rgb. Default
logs COLOUR_GRADE off; do not silently replace it. --shipped-colour-cube opts
into unique shipped miscboot/data/colourcubes/cc_petes.rgb candidate. Its
selection is INFERRED and it warms the scene. Decoder verifies complete32^3
address permutation; flattened1024x32 implements trilinear3D lookup. Exact
native selection/channel/tiling upload still needs verification.

Final default capture private/sky-post-default.png: clean5frames validation0.
15-frame4xMSAA/retail-menu capture private/sky-post-menu-msaa.png: validation0.
Resize/minimise/restore:76frames,5recreations, validation0. Full MSVC Release
build-vulkan-debug passed, CTest43/43, rendering991 checks. Twelve original PS
roundtrips exact; world-only sky vertex/fragment compile + spirv-val passed.
Public sky packer regenerates byte-identically. No unresolved build/test error.
Last small rebuild added CLI help and excluded collision-only debug from postFX.
No physics edits. User authorized this main publication; main launchers use rebuilt binaries.

World foundation: docs/rendering/WORLD_MATERIALS.md. Original translated Xbox world
PS programs now execute with exact reverse resource substitutions. Original
material effect selects PS; owned db.big m_params/envattributes and original
texture roles supply inputs. University7289/8547 materials bind, including
normal/detail/specular, macrooverlay, decals and real reflection cubes. Other
1258 retain diagnostic shading. Runtime source viewer/src/retail_world.cpp;
generator tools/generate_world_shader.py; generated source/proof are ignored
src/generated/world_native.glsl/json. Regenerate before building elsewhere.

HOST input bank: one256-wide RGBA8 texture,48 words per map material. See doc
for layout. World flag64/reserved[1] bank stays separate from actor banks.
Converted map frame stores B, not T; VS reconstructs proper T/N/B. Original UVs
are restored for native ALU and stored2D fetch wrappers undo texture-row flips;
runtime CSM atlas/cube fetches have separate wrappers. DecalVS o5=decalUV,
o6=fog (earlier colored-terrain fault fixed). Fog disabled explicitly until
native frame writer. Authored default exposure1; real live exposure unresolved.

Foliage: converted package inferred cutoff0.5 caused sparse pines. Existing
Skate2 simple_materials.wgsl foliage cutoff30/255 restores canopy in matched
captures. This is PROVISIONAL REFERENCE state, NOT recovered Skate3 raster
state. --legacy-foliage restores package cutoff. Native tree pixel lighting is now wired as described above; wind/original mips,
S3 ViewDotLight writer verification and native alpha/blend/MSAA state remain open.
Original S3 tree VS is passthrough, PS returns diffuse alpha without kill.
Skate1 has different alpha refs80/48; do not treat either reference as S3 truth.

Prior fixes: docs/rendering/CHARACTER_FRAMES.md. Original full-float RX2 T/B for
7130 character vertices replaces reconstructed/quantized frame. Active private
skater-skinned.s3skater is V5, original geometry/UV/texture/skin bytes unchanged;
V4 backup skater-skinned-before-authored-frame.s3skater retained. Bright arm/
shirt streaks clear without specular/exposure tuning. Incomplete native skin/
morph frame pipeline remains. World banks are excluded from character VS fog
strip reads. Six original character PS, native dye/UV2/two-pass hair preserved.
See NATIVE_CHARACTER.md, CHARACTER_INPUTS.md, HAIR_UVS.md, HAIR_COVERAGE.md.

Shadows: research/SHADOWS.md. Claude native fitter/caster/alias/blur/deckAO
preserved. Gameplay Low camera evaluated independently of inspection camera;
freecam no longer degrades cascades. Blurred world receiver now bilinear rather
than nearest, smoothing texel steps (sampler INFERRED). Raw depth/blur taps point.
J deckAO, K dynamic shadows. Static world-shadow pass remains absent.
L cycles Low/follow/free; smooth camera and pose interpolation preserved.
Menu Start/Tab and4xMSAA from Drifty integrated; UI/blur1x, --no-aa opts out.

Physics checkpoint: research/PHYSICS_RETURN.md. Physical COM, skinned rendering,
stock ride/crouch/ollie/landing and VBR verification exist. Native interpolation
82D1DE08, SkeletonRootFrames82BE0318, graph/crossfades/IK were next. This checkpoint is historical; the user has returned the active task to pause-menu submenus, and their friend is handling physics. Preserve all physics changes and do not continue that task here. HOST carrier/
sequencer and5.74mm native bind anchor issue remain documented.

### Historical foot-IK follow-up (paused by user on 2026-10-27)

The original cause is now directly connected to the runtime gap: `DeckLab::tick`
filters group4/5 board-skater pairs before narrowphase (comment says posture/IK
owns the relation), but no native IK stage runs in the viewer. Added a HOST
post-tick target candidate in `deck_viewer_main.cpp`, using Skate 3 authored
`FeetRelativeHeightOnDeck=.06`, `physicsdeck` half-width=.12 / flat half-length=.295 /
total half-length=.425 / 13-degree end slope, and `PostIKPadding=(.02,.1,.03)`.
The selection also mirrors the Rust Skate 3 lead's foot/midpoint XZ bounds, .3 m
vertical window and toe-up dot gate. It shifts only the physical toe and adjacent
foot body positions along deck-up; it does not run the two-bone solve, update
limb blend state, or reproduce native target XZ selection. The Skate 2 Bevy
reference independently confirms a post-wipeout foot path with the same 15/16
and 19/20 toe/foot pairs and a two-bone solve, but is a different title/build.

Added `--foot-trace` and `--no-host-foot-ik` for review/A-B. Grounded idle trace
showed uncorrected toe Y=.02-.045 m and corrected Y=.06 m. The low-ollie trace
showed baseline part15 at -0.0143 m and part19 at -0.00175 m during the crouch /
takeoff window; the host stage brought them to about .06-.071 m. During flight,
the ungated experiment attempted up to .213 m lift, so the current code now
gates the provisional stage to `Air::ground` and `Air::takeoff`, not `Air::air`.
The low ollie still reports rise=.363319 m, state=air, and easy min strength=.2;
this foot stage is not a jump-height fix. Ground/capture and low-ollie runs both
shut down cleanly with zero Vulkan validation messages. Still image A/B shows
only a small difference and does not validate motion or leg deformation.

Latest direct Release build command: `MSBuild build-vulkan-debug\tools\deck_viewer\skate3_deck_viewer.vcxproj /t:Build /p:Configuration=Release /p:Platform=x64 /p:BuildProjectReferences=false /m:1 /v:minimal`; success. Logs/captures are ignored in `private\feet-*`. No tests were added or run. Source changes are uncommitted and remain local. Current `build-vulkan-debug\tools\deck_viewer\Release\skate3_deck_viewer.exe` was launched interactively after the final ground/takeoff gate; it loaded University, stock skater/ollie clips, and XInput/UI without an immediate crash. User can inspect this build now. A/B switch for the next scripted launch is `--no-host-foot-ik`. This is historical, paused physics work. Do not continue it unless the user redirects back to physics. See [FOOT_IK.md](research/FOOT_IK.md).

## 4. Validation and reproduction

Fresh full MSVC Release build-vulkan-debug passes. CTest43/43 pass;
rendering991 checks including world/actor bank isolation and reflection-cube
namespace/deduplication. Twelve actual original world equation roundtrips exact.
World-only and character-only fallback map.frag compile with glslc Vulkan1.3
-O -Werror, then pass spirv-val. Generated game source/proof/captures verified
ignored. git diff --check passes. No unresolved build/test failure.

Matched pine cutoff and native/legacy ground captures: clean3-frame shutdown,
zero Vulkan validation messages. Final combined physical-skater capture after
UV/resource correction: clean5frames, zero validation messages,
private/world-native-final-deck.png. See WORLD_MATERIALS.md for other captures.
No exact RPCS3 camera match or moving/controller playtest performed this session.

Launch VIEW_MAP.cmd or VIEW_SKATER.cmd (both rebuilt). Owned BIG directory
is auto-detected at sibling skate3data game/data/big; --game-data overrides.
--render-location KEY selects authored location (default university).
--legacy-world and --legacy-foliage provide comparisons (map/deck CLI).
Private shader bundle: C:/Users/manni/AppData/Local/Temp/skate3-cpp/shader-math-20261026-verified.
Python is sibling Rust target/package-venv/Scripts/python.exe, always -B.
Regenerate: python -B tools/generate_world_shader.py BUNDLE src/generated/world_native.glsl.

Pine camera: --camera 294.641,75.2,-432.601,-2.95,0.4 --frames 3.
Ground camera: --camera 294.641,75.0,-432.601,2.055,-0.65 --frames 3.
Map: ../recomp build/data/installations/eca3010fa39e4723a617c970ef0e0190/maps/University.skate.
Deck capture: private/board-v4.s3deck MAP --physical-skater --advance-ticks 180
--start-paused --standard-camera --frames 5 --validation --screenshot private/NAME.png.

## 5. Open problems and failed checks

Native world shader equations are recovered, full input/render pipeline is not. Sky and native foliage pixel math are now present; older open-item wording below is superseded by SKY_POSTFX.md for that slice.
Raw RX2 precision/vertex fetches, live exposure/probes/fog, original mips,
sampler sign/swizzle/exponent state and cube orientation need verification.
Unsupported effects, water, static world shadows, sky sampler state and foliage wind/state
still remain. Authored defaults look darker than old approximation; do not
invent exposure/highlight constants to hide missing frame inputs.
Character tangent morph deltas, exact skin math, SH/recipe CPU upload mapping,
target gamma and original hair render state remain open. See linked docs.

Resolved this session: initial unknown VS scalar input aborted whole world
attachment; now material admission retains unsupported records on old path.
Wrong decal/fog interpolator slots caused colored terrain; corrected. GLSL
sampler helper functions rejected constructors; builtin-call macros fixed it.
Private bad/intermediate captures retained as history; use final-deck image.

Base media1488D4E4 versus update5C087C2C and post-loader signature warning
remain. Nothing is hardware-verified Xbox parity. Historical renderer permission note. The active physics checkpoint's local write and direct MSBuild build succeeded.

## 6. Next actions, in order`r`n`r`n1. Continue menu work in [PAUSE_MENU_SUBMENUS.md](research/PAUSE_MENU_SUBMENUS.md). Recover exact TU3 Career row→FE state/screen routes and authored asset/dependency pairs before implementing each route.`r`n2. Build reusable FE push/pop and menu_picker option providers from original APT controls and recovered XEX/data; preserve existing Challenge Map flow.`r`n3. Route and verify every Career Main action with original movie art and controller behavior; clearly handle rows whose data/service is unavailable in this renderer.`r`n4. Keep updating HANDOFF.md and focused research notes. Preserve teammate physics edits; do not alter Rust references/RPCS3. No GitHub upload, commit, or push without explicit user request.`r`n`r`n## 7. Handoff update protocol

Keep seven v1 headings. Read AGENTS.md,PROJECT_MEMORY.md,HANDOFF.md and actual
Git/files first. Replace stale state; detailed evidence belongs in research/docs.
Never publish generated game code/data. No commit/push without user request.

FOLLOW-UP (2026-10-27, foot target investigation): The previous HOST toe/adjacent-body-center correction is now disabled by default (`--host-foot-ik` explicitly enables the diagnostic; `--no-host-foot-ik` remains accepted). This prevents the unblended +0.06 m center correction from being applied during ordinary riding, which likely explains the user-reported hover and landing shake. Retail post-physics uses the animation-derived reparented target when it is within `IKBoneOnDeckBBox`; the .06 m `FeetRelativeHeightOnDeck` is only a fallback when the target lies outside that box and there is no external target. It then calls the authored physical two-bone solve and sets both toe and adjacent foot frames. This distinction is supported by the read-only Rust stage and exact recovered db.big fields, but native XEX disassembly remains unavailable.

The C++ SQT export now records the complete stock animation bone-name table (`BONENAMES`), and `SqtLibrary` parses it. `poses_to_globals` exposes the full hierarchy before mapping down to 24 physics parts. The stock OnBoard ABIN confirms the actual target names are `LEFTTOEBASE_REPARENTED` (bone 33) and `RIGHTTOEBASE_REPARENTED` (bone 32); those are distinct from `LEFTTOEBASE`/`RIGHTTOEBASE`. The corresponding target frame must include the physical toe part’s `PHYSFRAME`, as Rust AnimatedSkeleton does. A temporary one-bank export was used only to verify the names; it was not used as the runtime clip library. The full existing stock clip library plus the verified bone-name line was used in the runtime smoke capture.

The C++ core and viewer Release targets both rebuilt successfully. `private/feet-no-clamp.png` ran for 3 frames with zero Vulkan validation messages. This verifies load/build stability only, not that the feet or landing motion now match retail. Next: wire reparented target frames into the per-tick IK state, compute toe/adjacent contact points from inverse physics frames rather than body centers, and port the two-bone solver plus record updates/blends before enabling it by default. Keep `--host-foot-ik` as A/B only until those stages exist. No upload, commit, or push.
Updated interactive viewer was started again for user playtest (PID 26104), using private/clips-footik.s3sqt and the default-off host clamp.

FOLLOW-UP (2026-10-27, pivot and landing trace): Added `SkaterAssembly::physical_toe_positions()` using the game integration's formula (live toe-part record pose times inverse adjacent-foot PHYSFRAME translation), and `--foot-trace` now prints those pivots, animation reparented target positions in animation-board coordinates, the four nearby body centers, and host air/landing state. `ClipBlender::globals()` and `pose_bone_to_part()` expose current blended full skeleton globals and compose the target bone with the corresponding toe PHYSFRAME. The Release core and alternate viewer output `private/feet-build/skate3_deck_viewer.exe` build successfully.

A fresh 120-tick low-ollie run (`--crouch-test-ticks 12 --ollie-test-ticks 120`) now reproduces the reported landing shake without the old correction: tick72 is `air=2 land=0`; tick73 changes to `air=0 land=1`. Between those ticks the measured physical toe pivot heights drop from 0.0585/0.0637 m to 0.0191/0.0163 m (roughly 4.4/4.7 cm), then rebound by tick75 to 0.0505/0.0561 m. The reparented animation targets remain within the recovered contact box through this transition (around 0.05/0.045 m target height and within board X/Z bounds). This is a direct trace correlation, not proof of native caller order. It shows the remaining landing discontinuity occurs with host toe correction OFF; simply reinstating the 0.06 m clamp is not a valid fix. Run log/capture: ignored `private/feet-landing-phase.log/png`; preceding full measurements: `private/feet-landing-trace.log` and `private/feet-ollie-target-trace.log`.

Next implementation: mirror the landing-on-deck IK lifecycle and gradual board blend, with target selection gated by the actual reparented bone/contact-box data. Port the physical two-bone solve using inverse authored PHYSFRAME offsets and write both body transforms and the physical record consistently. Keep the crude clamp off by default. The latest diagnostic-capable viewer is running for user playtest (PID 26104), with the default-off clamp.
A/B TEST (2026-10-27): Ran the same 12-crouch/120-ollie trace on the latest alternate viewer with `--host-foot-ik` OFF and ON. OFF reproduces the Air->landing transition drop/rebound listed above. ON applies lifts 0.0685/0.0603 m on landing tick73 and 0.0617/0.0622 m on tick74; measured toe pivots rise to about .0795/.0848 m at tick73 and remain about .0797/.0843 m at tick74 while target frames are near .051/.045 m. Tick75 still applies .0262/.0279 m because the per-tick contact gate shifts. So the host correction is both a sizeable overshoot and a gate discontinuity; it is decisively not a production fix. Both runs shut down cleanly with zero Vulkan validation messages. Logs/capture are ignored `private/feet-host-clamp-ab.log/png`. The correct follow-up remains target-state/board blend plus physical two-bone solve and record synchronization.
User-test viewer currently alive (PID 26104); process log private/feet-interactive.stdout.log confirms it loaded the candidate clip library, the low-camera profile and controller input, with the clamp explicitly disabled. User has the window for live riding/ollie feedback.

USER PLAYTEST (2026-10-27): Reopened the diagnostic viewer from `private/feet-build/skate3_deck_viewer.exe` with board-v4, University, `clips-footik.s3sqt`, `--physical-skater --no-host-foot-ik --no-vsync`. Current process PID 20304 is alive and the window title identifies the seven-body board candidate. Its startup log confirms the clip library, retail air/landing pose trees and ollie trees loaded. The first launch attempt used unquoted PowerShell Start-Process arguments; paths containing spaces were split and the app reported `Bad deck profile header`. Relaunching with correctly quoted arguments succeeded. `private/feet-user-test.stdout.log` and `.stderr.log` are ignored runtime logs. This opens the existing candidate for hands-on feedback; it does not complete the native foot IK solve or verify parity. User can test XInput movement/ollies now. No GitHub upload, commit or push.

## 2026-10-27 user feedback: feet improved, but still clip and jitter

The user reports smoother foot motion on the board, with intermittent clipping and
jitter on landing. This is historical physics context; the user has returned the active task to menus and their friend is handling physics. Preserve those changes and do not continue physics here. The user has explicitly prohibited GitHub uploads, and has not
authorized commits or pushes.

Removed the rejected C++ `apply_foot_ik_targets` physical two-bone experiment
from `include/skate3/skater_assembly.hpp` and `src/skater_assembly.cpp`, plus its
viewer wiring and `--host-foot-ik` option. A/B trace showed that this approximate
solver could destabilize the shared body solver with large corrections. The
crude host center clamp remains absent; do not restore either experiment as a
fix. Retained `--foot-trace` and the animation carrier diagnostic.

Tested a temporary change that kept the last ollie world-board carrier through
the landing pose. It did not resolve the failure: on the matched University /
board-v4 / low-ollie run, tick 249 was `air=2 land=0`, with toe pivots at about
.026/.028 m; tick 250 entered landing and pivots fell to -.019/-.012 m. Carrier
Y relative to deck was about -.009 m at tick 249 and -.051 m at tick 250. This
was worse than the prior baseline measurement of .019/.016 m at landing tick73,
and the retention change was reverted. Do not infer carrier continuity alone
is the complete cause. The exact rerun log is ignored at
`private/feet-carrier-fixed.stdout.log`; it shut down with zero Vulkan validation
messages. The final source after reverting the experiment rebuilt successfully
with MSBuild Release for `skate3_deck_viewer.vcxproj` (core Release had built
successfully immediately before it).

Current evidence: the reparented toe target transforms still stay near .05 m
above the board through landing, while physical toe pivots can fall below the
deck plane. Thus animation targets are being extracted, but no actual IK stage
is driving the physical leg/toe pivots toward them. The quick body-position
correction and rough physical IK attempt are both rejected. Next work should
trace the Skate 3 Rust `post_physics` and `post_contact` algorithms alongside
profile `PHYSFRAME`/inverse frames, especially blend-state initialization and
update ordering; then build a solver that preserves joint/record consistency.
Do not claim parity from Rust alone. Retest the corrected implementation with
the same scripted trace and user playtest. Keep Rust read-only.

The source still has other pre-existing local modifications. Do not clean or
reset them. No GitHub upload, commit, or push.


MENU PROGRESS (2026-10-27): Retail TU3 screen registry extraction is implemented
in assets/src/crossbar_menu.cpp and the runtime reports 132 templates. Career
submenu inventory and APT callback audit are in research/PAUSE_MENU_SUBMENUS.md.
The native screen templates for FreeSkateOption, OfflineProfile, TeamManagement
and PartyPlay are recovered, and the first three movies are present in the owned
APT package. Their screen-specific callbacks/data are extensive (traffic/ped/AI
settings, profile statistics/progression, and live team/skater/logo data). The
Career row-to-template dispatch is still unverified; PartyPlay's APT is missing
from the inspected archives, and SkateFeed has no verified target. No submenu
route beyond Challenge Map has been implemented yet. Next work: recover TU3 row
action branches and FE state IDs, then build/test a shared native screen host and
route only screens with real providers. Do not fabricate empty callback success.
All changes stay local; no commit or GitHub upload/push.


## Camera-only publication and main build (2026-10-27)

User explicitly requested: push camera changes only, then pull main and build.
Published main commit `571bc6f2c86f589ba817026a9ddf3fc8aeee4d84` contains exactly
21 camera-related files (rig, sweep, renderer/API support, viewer integration,
profile tools, comparisons and CAMERA.md). No menu or physics implementation,
HANDOFF, generated game code, private profiles/assets or logs were uploaded.
The previous remote main `34e6a6d` includes renderer/water fixes and original
startup presentation; see docs/rendering/STARTUP.md and WORLD_FIXES_WATER.md.
Upstream handoff retained at private/camera-publish/upstream-HANDOFF.md.

Native Git credential helper could not access credentials in the sandbox. Used
the authorized GitHub connector; imported SHA-verified Git trees/blobs/commits
for the pull. Remote tree exactly matched local staged tree
ba67c79c8567091e0db0ac88ec069ab264d810d8. Remote main updated without force and
with expected-head check; this checkout fast-forwarded to the same commit.
Branch remains playtest/pause-menu-plus-main (local main is checked out in
another worktree); HEAD and origin/main are571bc6f at this checkpoint.

Camera's PointGraph evaluator is camera-owned so its commit has no dependency
on the unpublished physics ground-orientation module. The published viewer uses
physical deck-up as its explicit HOST fallback; the local alternate viewer
continues consuming the local reckoning publisher. Do not treat comparison
agreement or successful compilation as native game parity.

Fresh full build of published main: build-vulkan-debug Release, MSBuild
ALL_BUILD.vcxproj /t:Build /p:Configuration=Release /p:Platform=x64 /m:1 /v:minimal.
Succeeded, including skate3_deck_viewer and skate3_startup_viewer. CTest46/46
passed, including three camera checks. Regenerated all15 world shaders from
owned shaders_final.big with tools/shader_math.py and generate_world_shader.py;
translation/validation errors0. Generated sources stayed ignored. Logs are in
private/camera-publish/build-published-main.log and ctest-main-camera.log.
Parallel /m:4 MSBuild stalled in this sandbox and was interrupted; /m:1 worked.

All prior menu/physics work was restored after the clean main build. Thus the
Release executable is published main plus camera; restored local source changes
have NOT been rebuilt on top. Preserve them. Full original byte backup and
manifest: private/camera-publish/local-before.zip and local-before.json.
Original stash retained:408780a828ab555dd4190692d6ccc5cc1f83273f. Four restore
conflicts were resolved without publishing the restored files. No further
commits/pushes authorized. Resume the pause-menu/submenu task, preserving the
friend's physics work.
(21) USER PLAYTEST BUGS (2026-10-29 evening), queued after the fix agent (crash + switch explosions):
- CANNONBALL SPEED GLITCH (user footage M:/videos/Videos/2026-10-29 18-04-46.mp4, real game, input display; attempts 1-2 work, 3-4 the
  user's deliberate fails; frames in scratchpad/cannonball): on foot, run away from the board with A (board left on the ground behind),
  X to jump, Y in mid-air -> the board ends up under the feet and the skater lands crouched (cannonball) and rides off. Stick gestures only
  make it faster. The D-pad-up "Go To Marker" + static is the user's reset, not the glitch. LEAD (listing): the board is brought in by
  SkateboardController::UpdateSkateboardRetrieval 82D75D58 -> Skateboard::TargetPositionWithVelocity 82C04270 (velocity = (target - pos) /
  dt). The port's retrieval (offboard_possession.hpp, "ported one to one from the Rust") TELEPORTS the board to Mounted/ReturnDistance
  before pulling (e.position at ~line 444), which caps the per-tick velocity; if TU3 does not, a long-distance air mount flings the board
  (speed glitch). Audit the retrieve / UpdateSkateboardRetrieval chain against the listing.
- AIR MOUNT TOO LATE FOR A LATE FLIP (scratchpad/play_test3.log ~3300-3320): jump, BS-grab air mount, KnownAir starts with the board already
  in contact (tick 736), late kickflip at 739 -> run-out -> wipeout reason 31. TU3 lets a late flip start as soon as the feet touch the
  board. Same mount / retrieval code as above.
- 5-0 MID-GRIND BAIL (scratchpad/play_test4.log ~406): reason 3 (deck >1.1 rad off its animation) with pose error 1.37 mid-grind.
- RUN-OUTS TURNING INTO WIPEOUTS: reason 31 (offboard_air.hpp post_physics: run-out sideways > 4 m/s / backwards) 4 ticks after a run-out;
  verify against TU3.
- NATE POP: more user footage C:/Users/manni/Downloads/2026-10-28 18-39-30 - Trim.mp4 (input display; Front Foot 180 -> Nollie 360
  Hardflip Dark Catch -> big pop at ~3.75-4.5 s); frames in scratchpad/natepop2.
(22) Claude verified (20) (listing check 82DB4524..4530: AnimOut 10370 -> Processed2476 bit 2; fix_cases 5/5 fixed) and fixed manual pops
being too high (user report "popping"): the 82D93618 input now carries Processed2484 (TrickFromManual 0x800 -> physics_mode +64, Easy
1.53 m) and 2488; nose-manual pops 3.20..3.30 m/s (were 3.58..3.67). 37 scripts unchanged. --host-manual-pop. build-play refreshed
18:56 with all of this. Board lighting fix (worktree .claude/worktrees/agent-a940231cda2c86f40, format renamed S3SKTR07 to avoid the
hands branch's S3SKTR06) is uncommitted and NOT merged. Next: cannonball speed glitch + late air mount (item 21).
(24) HANDS BRANCH MERGED WITH MAIN (2026-10-29, branch codex/hand-curl-wip, worktree ../cpp-wt-hand-curl): main 2cdc11f merged in for a
user test before merging back. Hands: the retail path is ported and verified in the viewer (research/HAND_ANIMATION.md): TU3 blend-pose finger
animation (DispatchHandsFaceAnim 82593318, SkaterLeft/RightHand.abin POSES + RIG_TPOSE, RAW decode QuatDecompress 8258AD20) and the helper /
twist joints (82474A80; fixes the butt poking out with the S3SKTR06 skin). Open: the RAW extractor 82D1E658's vectorised arithmetic (host
sin / cos / sqrt; last bits only), the face stream (evaluated, not drawn), TU3's presentation-side hand composition (the viewer uses the
simulation SQTs; rest poses agree within 0.17 mm), the face joints (rigid on the head), driver locals read back from render matrices (HOST).
The S3SKTR06 skin changes body binds to the RX2 ones (within 2 cm of RIG_TPOSE). AFTER MERGING INTO MAIN: regenerate
private/skater-skinned.s3skater as S3SKTR06 in the main checkout (tools/deck_viewer/README.md "Hands"), keeping the S3SKTR05 file as
skater-skinned-v5.s3skater; until then the main viewer prints RETAIL_HANDS unavailable (bind-pose fingers). Format tags: S3SKTR06 = hands
skin, S3SKTR07 = board with authored frames (lighting fix).
(23) 2026-10-29 19:25: user asked to pull/merge/push. origin/main had nothing new; committed 102904f (board lighting, S3SKTR07) and
2cdc11f (trick parity + playtest fixes) and pushed to origin/main (l-S4M-l/skate3-cpp). build-play refreshed with both. Still uncommitted /
in progress: the cannonball + air mount agent (item 21). Hands branch codex/hand-curl-wip and hippy-tu3 are still unmerged.
(25) 2026-10-29 19:55: playtest package build-dist/Skate3Native-playtest (+ .zip, 44 MB; git-ignored). It holds the build-play exe
(2cdc11f + lighting), app-local VC143 runtime DLLs, play.bat, README.txt and the generated private/ inputs the viewer needs
(board-v4.s3deck, skater/board/sky/water/camera bundles, University.s3frames, stock camera .shk, db.big + miscboot.big under
private/game-data/big, work/retail-ui for the pause menu). The tester moves their recomp data/ folder in; play.bat finds
data/installations/*/maps/University.skate and passes --anim-assets. Verified hidden: log matches build-play line for line. Paths past
MAX_PATH (deep unzip folders) make the stategraph check fail, hence the README's short-path note. User report: the hands test build
(build-play-hands, ec7aef2) deforms the face (nose/eyes pulled forward; clip M:/videos/Videos/2026-10-29 19-39-31.mp4), so the
hands merge is on hold until that is fixed.
(26) 2026-10-29 20:05: hands face fix, made in the hands worktree (cpp-wt-hand-curl, main.cpp + README + research/HAND_ANIMATION.md,
uncommitted on top of ec7aef2). The S3SKTR06 face joints (33, under Head) have no animation bone, so they fell back to the physics head
part while Head used the render pose, and the face slid off. Every unmatched skin joint now takes its nearest posed ancestor's palette.
Before/after front close-ups (scratchpad face/front_pair.jpg) confirm it. build-play-hands refreshed; the merge waits for the user's OK.
The playtest dist now also carries the minimal recomp data (University.skate/.irradiance/.triggers + assets/private/stock, 441 MB) in
its folder for reference; the zip still has no data. A PUBLIC build must read the raw game data folder only (user, 2026-10-29), not the
recomp install or bundled private/ files.
(27) (requested as item 23; 23..26 were taken) CANNONBALL + LATE FLIP AFTER AIR MOUNT (Claude subagent, 2026-10-29, uncommitted, TU3
listing): README "Off-board" -> "Air mount hand-back". Board retrieval matches TU3: InitSkateboardRetrieval 82D75720 does the same
DistanceForMountedReturn / DistanceForBoardReturn clamp + Skateboard::SetPosition (64-bit keys checked by hash), with duration
min(RetrievalTimeVsDist, MinTimeToRetrieveBoardWhileMounting). UpdateSkateboardRetrieval 82D75D58 -> Part::SetTransform + 82C04270,
then UpdateState 82D75F00 (SetVelocity 0 + Hold), LetGo 82D75440, FillPhysOut 82D76D20. So the teleport lead is TU3 behaviour.
MapButtonPressToChangeVel 82BAD658 is only used by the push behaviours. FIXED: (a) BoardGround 82C07D20 skips contacts with a body of
the board's own entity (82C07F38..7F4C, Body+32 = Entity*). The viewer counted the rider's feet on the released board as Collision
3472 / 3475, so KnownAir "landed" in mid-air after every air mount and late flips ran out (the play_test3 736..744 sequence).
`--host-board-own-contacts`. (b) PhysicsAir Enter Request(7)+(6) and KnownAir Enter Request(7) (82D343A0..C0, 82D352F4..FC) end the
Biped collision policy at the mount. `--host-air-collision-request`. Build build-vulkan-debug Release clean (/W4 /WX). 37 scripts
--hidden: all exit 0, 0 diagnostics. 34 are identical to ob/all_mp; offboard_air_mount / throw_mount / walk_remount land once (the
air-mount bounce open item is gone). With both host flags all 37 are identical. Matrix PAR=1 (scratchpad fix2/mx_new, mx_host): misc /
darkslide / bank_spin summaries are identical; new fix_cases c_cannonball_early / _late / _too_late, d_airmount_lateflip (late
kickflip lands after an air mount; host: lost to a mid-air landing) and d_airmount_lateflip_short. NOT FOUND: the cannonball's speed
gain. The late-Y mount works when Y comes >= 14 ticks before the Biped landing (the BSGrab clip; later Y wipes out through the graph,
as in TU3) and rolls away at about 4.9 m/s from a 7 m/s jump. The user's pad shows X, then Y about 0.5 s after the jump, in every attempt.
--offboard-trace gained a POSSESSION line. IDA: sk83_tu3-natepop.i64 now fails to open (internal error 1228) after two good runs (last save 19:11);
its stale unpacked files were moved to scratchpad fix2/ida_crash_leftovers*. Analysis then continued from the listing.
(28) 2026-10-29 20:25: user OK'd the face ("Face is fixed, merge"). Face fix committed on the hands branch as 9bc2a31; main
fast-forwarded 2cdc11f -> 9bc2a31 (hands, helpers, face fix; not pushed). The item (27) air-mount work was set aside in a tagged
stash, reapplied on top (identical diff, stash dropped) and is still UNCOMMITTED. private/skater-skinned.s3skater in main is now
S3SKTR06 (hands skin); the old S3SKTR05 is kept as private/skater-skinned-v5.s3skater (and -v6 copied for reference). Playtest
dist gained play-observatory.bat (--spawn -553,222.58,-831.14, University teleport Z_UN_observatory; the teleport list is
recomp assets/private/teleports.json). Verification of the merged build (37 scripts vs fix2/s_new) is in progress.
PICKER POSE TRACE, STATE 2026-10-28 (Claude; user: 'dont recreate the skater, track down exactly how that animation works in the retail game'): FINDINGS: (1) The TU3 exe has NO 'SINGLE_POSE'/'MARQUEE_STAND' string: the only clip name the CAS presenter requests is `CAS_Stand` (string table 0x8223A8D4..0x8223AFC0: CASAnimationManager, CASCharacterAnimator, POSTURE_STIFF/SLOUCH/BUFF poses, `data\cassettings.xml` with fields camera/character/animation/position/tilt/orientation/anim/gender/bindpose at 0x8223B084..0x8223B118). (2) `data\cassettings.xml` is NOT in any shipped .big (searched all of data/big and data/content) - it is loose/title-update data, so the camera, character placement and pose choice cannot be read from the disc files; the db `cas_profile` record only has (0,1.5,0), (0,0.8,-0.3), colour and ints 0x140/0xA0. (3) marquee recipes (data/content/recipe/marquee/*.recipe) hold appearance only, no pose. (4) In CAS_STAND the SKATEBOARD_ROOT bone (25) sits ~1.38 m in front of the hips with the hands hanging, so the clip does not itself carry the board to the hand: the board-in-hand must be attached at runtime (hand grip) - still UNTRACED. (5) private/cas/shots/sheet.png: cells 1-8 = CAS_SINGLE_POSE_1..8, 9-12 = CAS_STAND frames 0/125/250/375 (board placed from the hand bone by HOST offsets). NEXT: need the retail picker screenshot on disk (not saved anywhere) to diff each candidate; continue disassembling CASPresManager Update 8253AD38 / camera update 8253B668 for the attach and camera transforms.
PICKER VS RETAIL CAPTURE (Claude, 2026-10-28, user saved 'G:\Skate 3 recomp\freeplay skater pose.png'; private/scene-trace2.png is ours): FIXED: (a) the scene now uses render_locations/cas for lighting and the sun is turned 90 deg with the rotated set (SKATE3_SCENE_SUN_YAW overrides; the shadow now falls back-right across the wall like retail); (b) board defaults SKATE3_SCENE_BOARD = -0.04,-0.43,0.18 + yaw so the board faces the camera in front-left of the leg like retail. BUILD GOTCHA: CMake vcxprojs link libs from build-vulkan-debug\...\Release, not from /p:OutDir, so library edits (viewer/src/*) need the lib project built WITHOUT OutDir first, then the exe with /p:BuildProjectReferences=false /p:OutDir=<alt>. STILL WRONG vs retail: retail's right arm reaches out and the hand grips the board's top end (bent arm, board held ~0.25 m out front-left, slight lean); our CAS_STAND pose has the arm hanging so the hand does not touch the board. CAS_STAND is therefore NOT the retail pose for this screen (or the game adds a grip IK on top). SKATE3_CAS_POSE=private/cas/cand/singleN.sqt did not load (17-bone sk83 hierarchy vs the 66-bone loader) - the candidate poses from sk83_marquee_viewer need a loader path.
PICKER POSE = CAS_SINGLE_POSE_5 (Claude, 2026-10-28, private/scene-trace3.png vs the user's 'freeplay skater pose.png'): the 8 single presentation poses of data/anim/sk83_marquee_viewer.abin were rendered side by side; single 5 is the one where the right arm reaches out and the hand grips the board top, other arm relaxed - matches the retail capture structure. Default pose file is now private/cas/pick_pose.sqt (= private/cas/cand/single5_full.sqt: 36 body bones from single5 + fingers/names from cas_stand.sqt; build the file again with the python snippet in this thread if lost: head lines `parents`/`names` + rows<36 of single5 + rows>=36 of cas_stand). The waiting loops (CAS_STAND/MARQUEE_STAND clips) are now opt-in via SKATE3_CAS_CLIP because they hang the arm. Board offset default 0.08,-0.30,0.18 + yaw quaternion. UNVERIFIED: that retail uses exactly single 5 (the selection code/cassettings.xml is not on disc), and whether retail animates it.
CAS_STAND IS THE RIGHT POSE (Claude, 2026-10-29, private/scene-trace4.png; user's Xenia capture of the Edit Skater screen shows the identical pose with the hand gripping the board top): correction of the previous bullet. The retail clip CAS_STAND already reaches (hand ~0.31 m out and 0.1-0.25 m ahead of the hips in every frame); it only looked 'hanging' because the board was not attached at the hand. The board is NOT carried by the clip (bone 25 sits 1.25 m ahead of the hips in all 501 frames), so the retail game attaches it to the hand at runtime; we place it from the RIGHTHAND bone: default SKATE3_SCENE_BOARD = 0.02,-0.30,0.18 + quaternion -0.6356,0.3099,0.171,0.6861 (face-on to the camera, leaning ~12 deg with the tail out like the capture). Default pose/loop restored to cas_stand.sqt + cas_stand_male.clip / marquee_stand.clip. The single-pose experiment (CAS_SINGLE_POSE_5, private/cas/pick_pose.sqt) is kept as a candidate only.
FINGER STORAGE CHECK (Claude, 2026-10-29; user: 'i have heard the fingers have a weird way of being stored as a group of bytes'): the CAS_STAND / MARQUEE_STAND clips (cac_viewer_*.abin, marquee_viewer.abin) are split into 16 / 10 'parts' (one per rig group, matched POSITIONALLY to the hierarchy parts since VBR parts carry id 0). The two finger parts are table index 7 (bones 32..48, left hand, header 0x2040E) and 8 (bones 49..65, right hand, header 0x20410), 17 channels each and 0x21450 bytes each, ordinary VBR streams; the SkaterRight/LeftHand banks are a single 17-channel part (header 0x20400, 0x1078 bytes, 62 poses). Parts with csize 0 (table 6 and 9..15 in CAS_STAND; 6..9 in marquee) carry NO stream: their bones keep the bind/pose values (the 'bytes' are inline in the 0x30-byte part record, not decoded by our importer). Decoded CAS_STAND finger deltas are small (7-43 deg per joint, no match to any of the 62 library poses, mean 70 deg), so the grip is subtle; wrapping fingers around the board is not visible yet. Board offset default now 0.02,-0.45,0.12 (tail on the floor, hand at the top end) - private/t_d*.png.
SESSION HANDOFF 2026-10-29 (Claude; Free Play picker pose work; branch playtest/pause-menu-plus-main, last pushed 08b77ea + the crash fix below):
STATE: the picker scene (private/cas/CreateSkater.skate, flags --scene-picker --physical-skater --character <.s3skater> --mission-bundle private/none.s3mission --menu-open 0) shows the retail CAS_Stand loop (private/cas/cas_stand.sqt + cas_stand_male.clip / marquee_stand.clip for pros), retail 'cas' render location lighting with the sun turned 90 deg (SKATE3_SCENE_SUN_YAW), board held at the right hand: SKATE3_SCENE_BOARD default 0.02,-0.45,0.12 + quaternion -0.6356,0.3099,0.171,0.6861 (tail on the floor, hand at the top end, ~12 deg lean). Retail references: 'G:\Skate 3 recomp\freeplay skater pose.png' (picker) and the Xenia Edit Skater capture (same pose, hand gripping the board top).
VERIFIED: pose = CAS_Stand (user's Edit Skater capture); sun/shadow direction; board placement by eye against both captures. INFERRED: board is attached to the hand at runtime in retail (clip bone 25 sits ~1.25 m ahead of the hips in all 501 frames); fingers come from the two finger parts (table 7 left 32..48, 8 right 49..65) and only curl 7-43 deg. NOT FOUND: data\cassettings.xml (camera/character/animation per CAS screen) is not in any shipped .big; the exe code that attaches the board (CASPresManager 8253AD38 Update / 8253B668 camera, callees 82532098 / 8253C650 / 82531E58 untraced); the empty VBR parts (csize 0: tables 6, 9..15) keep bind values.
CRASH (user's test run 2026-10-29): launching the scene directly and then leaving it (A / B) ended with 'ERROR: invalid vector subscript' after SHUTDOWN clean: leave_scene with empty saved_arguments (nothing to return to) fell into the map-travel code path. FIXED in main(): return 0 when leave_scene && saved_arguments.empty(). Normal pause-menu Free Play flow saves the arguments and was never affected. UNBUILT/UNTESTED until the next build.
BUILD GOTCHA: viewer/src library edits must be built with the library project WITHOUT /p:OutDir (CMake links build-vulkan-debug\...\Release libs), then the exe with /p:BuildProjectReferences=false /p:OutDir=<alt> if the user's exe is running. Screenshot helper: --hidden --screenshot out.png --frames N with the scene flags above.
NEXT: (1) rebuild + verify the crash fix; (2) trace the runtime board attach and camera in CASPresManager; (3) finger wrap around the board (compare finger deltas against the Edit Skater capture); (4) The Legend's retail outfit comes from the user's save (not on disc); (5) skater swap still reloads the scene (~1 s); (6) pedestrian/traffic spawner is not built (sliders store values only).
(29) 2026-10-29 20:45: merged Drifty's origin/playtest/pause-menu-plus-main (Free Play options screen, pro skater picker scene,
pro model / finger converters, living world inventory; 35 commits) into main. One code conflict (tools/deck_viewer/main.cpp: his
--scene-picker CAS_STAND pose block kept, our hands RENDER_POSE line kept) and this file (both kept). His older snapshot branch
origin/playtest/current-build-2026-10-28 was NOT merged: it is a whole-tree snapshot 71 commits back, and his later commit caf11f4
(already in main) carries its menus, missions, travel and loading screens.
(30) 2026-10-29 21:00: pushed main 2e76600 (hands + face fix, air-mount fixes, Drifty's Free Play merge). Branch cleanup: 14 merged
local branches deleted; worktrees cpp-wt-hand-curl, cpp-wt-hippy2, .claude/worktrees/agent-a940..., and the two skate 3 recomp agent
worktrees recycled (the grind one had 35 junctions into main's private / research/private / src/generated / work/retail-ui; removed
with rmdir first, targets verified). hippy-tu3 kept: commit cf2eaae saves its uncommitted, unverified FillPhysOut_FeetDeckInteraction
82BF22A0 port. Feature data generated here (Sonnet agent, Drifty's tools via skate 3 recomp/target/package-venv python): missions
University.s3mission (S3MIS008), menu/skater-roster.txt, menu/tu3-mapped.bin (copy of research/private/tu3), hud-data/tricks.csv
(export.py stops at its native helper afterwards), npcs/pros + pros_f (32 each, now S3SKTR06 / 103 joints because glb_to_skater
writes the hands skin), cas/CreateSkater.skate, cas_stand.sqt, cas_stand_male.clip, marquee_stand.clip (the two clips are byte-identical
although their banks differ; not investigated). Picker fix: with 103-joint pros the --scene-picker path left 45 joints without a CAC
bone on the physics parts (face smeared, lower legs gone); they now ride on their nearest posed ancestor like the render pose.
Missions / district travel need SKATE3_BUILD_MISSIONS=ON, which needs Lua 5.1.5 source (none on this machine; download not done).
(31) 2026-10-29 21:30: missions ON. Lua 5.1.5 fetched with tools/mission_data/setup_lua51.py (user OK'd the download; SHA256
checked) into ignored private/third-party; build-vulkan-debug reconfigured -DSKATE3_BUILD_MISSIONS=ON. Release all targets clean,
CTest 130/130, university_regression PASS (7 scenarios, 12 checks), 37 scripts identical apart from the menu / mission / trick-score
lines. Mission data is University only, so Challenge Map > Locations teleports within University (cross-district travel for
locations is not wired). FIX: the map teleport only dropped the deck; the physical skater stayed behind and wiped out (pose error
~395 = the distance). It now runs the T reset (teleport_player_state, enter_ground, prediction, board_animation.reset). Verified
hidden: --mission-entry-input "60:pause,90:select,150:tab_next,170:tab_next,220:down,235:down,255:select,290:select,330:select"
teleports to Campus Entrance and lands at tick 29. OPEN: --mission-inspect fe:dist_university_observatory --frames 200 --hidden never
exited (stopped after 5 min); the location resolved; not diagnosed (developer flag only).
(32) 2026-10-30: NATE POP LEAD (19) DISPROVED from the TU3 listing. ApplyBoardAnimation 82C041C0 = copy *(Board+304) -> if Board288 blend
82C01878 -> Part::SetTransform 82BD4318 on *(*(*(Board+12)+996)+8). Skateboard+996 is the HOOK physics object: created on its own at
82C0D4F0 (82E0AC58 from the description at +1000, then SetTransform to place it), and BoardRuntime::set_transform 82C0B2C8 SetTransforms the
7 board parts (82C0B41C..B538) and then *(+996)+8 with the original request (82C0B53C..B548), i.e. the port's board_pose
set_board_transform hook step. So ApplyBoardAnimation's SetTransform = the hook to the blended target = the port's lab.set_hook_target in
every animated caller (hook_from_animation, KnownAir 2939..2943). 82BD4318 itself writes body pose +16, rotation rows +64/+80/+96,
quaternion +0, world inertia +112/+128 only when body+92 is set, and the part matrix (part+0..48); no velocities. 82C04270 reads the deck
(skateboard part 6 body +16) and writes every board body's +32 velocity = (target - deck) / dt, as the port's target_velocity. Nothing to
port here. Nate pop still open: what holds the board near vertical in TU3 before the pop (items 15 / 17).
(33) 2026-10-30 NATE POP, new angle (Claude). Late-flip window unchanged by the own-entity fix (lf_186..188 land into Manual.Nose,
189+ run out). Cause: 82D90358 air check limits, verified against the listing: DangerZone (2472 bit 15) && Processed2576 > +340
(FramesAtStartOfAirToIgnoreDangerZone) -> xz +224 / y +216 = Wipeout_AirXZTrick 0.1 / AirYTrick 0.6 m/s (else wheel contact: ground
pair; else air +228 / +220 = 3.1 / 60; body flip +268 / +368; light DMO +92). So TU3 also runs out any mid-rotation touchdown; the port's
188 flick completes ~14 ticks before landing, matching the clip 1 overlay (flick L-24, done L-14). Air+442 writers: GroundAnimation
82D341A0, grind 82D40FDC, Nonspecific fill 82D430A0 (vtable 0x82328640), reset 82DE2FD8; the late flip does not restart the grace
counter. 82D93618 also reads Processed2628 / 2632 (pop lean, x JumpAdjustXFactor 0.2 / JumpAdjustZFactor 0.18): the port leaves them
0 (lab.jump_inputs) - affects pop direction only; not ported yet. Clip 2 (30 fps; sheet labels are 1/100 s): Front Foot 180 (hold A in
the air = ollie_onefoot_front), ~2 s of normal riding with the board flat, then Nollie 360 Hardflip Dark Catch: pop ~3.85 s, lands
CLEAN ~4.72 s (~0.87 s air, full backflip, well above the ledge). Port (scratchpad natepop/ff2): front foot + nollie crouch +
N_360Hardflip + RB: pop 3.56 m/s (strength 0.78), 0.77 s air, dark catch lands as darkslide B_DS_IDLE_N_N_CYC then runs out
(closing 3.69); no backflip / late heelflip-out scripted. Without the front foot the same nollie crouch reads AnticTail after the
ollie landing ("Bumped"), so the nollie never fires - worth checking separately. Open: decode clip 2's controller overlay.
(34) 2026-10-30 LIVING WORLD (user goal: "implement living world, so like peds cars other ai skaters"), in progress, uncommitted.
VIEWER: DebugViewer extra actors (ViewerOptions::extra_actor_models, one skinned bundle path per instance; bundles merged once,
instances' vertices appended after the character; CPU-skinned into the existing board/actor stream each frame; unposed instances
collapse to a point at y -1e4; own <bundle>.s3matx sidecar attached when present). API: extra_actor_count / joint names / parents /
inverse binds / set_extra_actor_poses. --actor-test N renders N posed copies of the character (verified: lit, shadows).
ANIMATION: tools/deck_viewer/living_world.hpp: ClipBank (PedestrianSkeletonPres.abin: 50-bone hierarchy with TRAJECTORY, 10
parts; all 462 clips are VBR with 6 parts = positional prefix, no fingers / face / twist -> NEW anim::PartCoverage::prefix in
animation_frames (opt-in; ClipFrames::animated mask; strict stays the default, 49 anim ctests pass); clips are deltas over the
bind Pose record PEDESTRIAN_RIG_TPOSE (add(sample, bind, true) as the evaluator's AddBindPose 82B98118); select_frames + VBR keys
like PoseEvaluator::sample_bone; trajectory detached; root motion = FetchSys trajectory_delta 82D178D8 with the clip loop
transform on wrap). Binding: bundle joints -> bank bones by name, unbound joints rigid on the nearest bound ancestor, alignment
fitted on Hips from the bind Pose (peds: 39/39 bound, error 0.013 = identity). Vehicle: VehiclesDB rig (8 joints, wheels spin by
distance / bind centre height). Archetype clips: <BUM|FEM|NPC|SG|PHOT|IP|ZOMBIE>_WNDR_WLK_N_0_CYC / WLKBRSK / STND_IDLEn etc.
TEST FLAGS (HOST placement, no spawner yet): --living-world, --lw-test-walk N, --lw-test-peds a,b (private/livingworld/peds),
--lw-test-cars a,b (private/livingworld/vehicles); HOST ground placement by debug_raycast. Verified hidden: 6 retail peds walking
their archetype cycles; 3 cars driving with wheels; screenshots scratchpad lw/peds.jpg, cars.jpg.
MODELS (Sonnet agent): tools/livingworld/{convert_peds,convert_vehicles,convert_aiskaters,validate_bundles,contact_sheet,lw_common}.py
-> private/livingworld/{peds (51 + lod2), vehicles (18), aiskaters (9)}, all S3SKTR06; research/LIVING_WORLD.md "Models".
Civilian clothes / car paint are tint masks (red / blue); the tint source (livingworld_entity records) is not in the shipped vault.
OPEN: population data (agent), TU3 runtime rules (agent), spawner, paths / lanes, AI skaters, Free Play sliders, tint colours.
(35) 2026-10-30 LIVING WORLD, continued. AI SKATERS: University has 1411 recorded skater lines (record 0x00EB0014, data agent:
private/livingworld/University.aipaths.json; nodes at 60 fps with position, velocity, board / skater quaternions, events, flags;
recorded 2009 = TU3's AI skater lines). tools/livingworld/pack_aipaths.py -> <District>.s3aipath (10 MB); living_world.hpp AiPaths /
sample_path; an AI skater's animation root = the line's board frame, body = OnBoard.abin clip (RIG_TPOSE bind, 24/103 skin joints on
bank bones, alignment 0.020), retail board (rigid extra actor; viewer extra actors now accept rigid bundles) on SKATEBOARD_ROOT.
Verified hidden (scratchpad lw/ailine_pair.jpg): rides its line across the plaza to the stair rail. Clip is R_IDLE_RIDE_N_0_CYC only
(no air / trick / push selection yet). SYSTEM: tools/deck_viewer/living_world_system.hpp lw::System: fixed pools (viewer merges all
extra actors at load) of pedestrians (every LOD0 bundle cycled) and AI skaters (+ board), filled around the player at the Free Play
sliders' density (menu->freeskate_options_model(): pedestrians 0..10 share of the pool; AI skaters on / off); pedestrians wander
(walk <A>_WNDR_WLK_N_0_CYC, idle <A>_WNDR_STND_IDLE1_0_CYC, turn), turn back at ledges; AI skaters take a random free line starting
within 60 m and are replaced when it ends. All numbers in lw::Policy are HOST until the TU3 spawner is ported. Flags: --living-world
(the system), --lw-peds N / --lw-ai N (pool sizes, default 16 / 4), --lw-camera-ai (capture framing), --print-fps (now also
actor_skin_ms). PERF: skinning the extra actors is parallel (std::execution::par, one slice per instance): 24 pedestrian + 4 AI
slots 182 fps uncapped (2.0 ms skin) vs 647 without; serial was 75. MegaPark check (user report): hidden runs at the MegaPark spawn
640-800 fps live / paused, facing toward vs away within 3%; the port has no world streaming (whole district drawn, no culling / LOD);
not reproduced, needs the user's fps numbers / window size.
(36) 2026-10-30 LIVING WORLD on TU3 data and rules (uncommitted). Agents finished: research/LIVING_WORLD.md "Data" (census
campus 15 / observatory 6 pedestrians, univ 10 vehicles, all entities resolved; RAIN road network 26 roads / 605 Hermite
segments; recorded AI lines; waypoints), "Models", "Runtime" (CensusMan rules, vehicles, AI skaters, update order), and my
"Port (deck viewer)". NEW tools/livingworld/pack_population.py -> <District>.s3census / .s3rain; living_world.hpp Census / Roads
loaders (Hermite + arc tables, pin connectivity); living_world_system.hpp rewritten on the recovered rules (census centre ahead of
the player, speed-blended rings, rotation 2 tries / 1 spawn, initial fill, int(count x slider/10) caps, weighted pick, 8 m
neighbour test, pools 40 / 24, vehicles on RAIN with braking + random exits, ambient AI <= 3 on the 60..90 m ring, unspawn 120 m).
HOST items listed in that section (pedestrian targets, AI intents / clip choice, lights, contact with the player, tints). Verified
hidden: default spawn 7 pedestrians + 1 AI; Daly Estates 7 pedestrians + 5 vehicles (car in lane on the road: scratchpad
lw/car_follow.jpg). ~210 fps. The CensusMan scale constructor constant is 1.0 (0x8231A844); Free Skate copies the sliders / 10.
Also: README "Living world"; MegaPark drops not reproduced (item 35); 37-script check with --living-world off pending.
(37) 2026-10-30 LIVING WORLD REACTIONS + AI CLIPS (Claude side session, uncommitted). From the TU3 IDB copy and the decoded
skatercollections (research/LIVING_WORLD.md R5 "Skater avoidance and knockdown" and "Port"): pedestrians step / jump aside from
the skater (82E2E538 / 82E2E738 / 82E2E890: 10 m + 1 m/s gate, closest point on the velocity ray, jump vs step, F/B/L/R sectors,
livingworld_entity_animation clip lists, right = left clip mirrored, mirror trajectory mode 1) and are knocked down on contact
(NPC_HRH_STND -> GRND cycle -> GETUP, PedestrianColliding 8269DA00); vehicles use UpdateAcceleration 82C3FA08 (ramp 0.2/frame to a
per-car 2..5 m/s^2, brake inside speed + 0.5 x length, stop inside it) for the car ahead and the skater in the vision quad, and now
drive their one-way roads (origin -> destination pin, lane centre; before they drove both ways half a lane off-centre); AI skaters
push (8246FA30 rule), pop / flip (RandomSwap over the bank's flips, LOW / HIGH by air time, <T>_G then <T>_A), grab, with 0.15 s
crossfades, body on the skater frame in the air. pack_aipaths.py writes S3AIPTH2 (trick class + nollie / grab byte; repacked).
HOST values: avoid prediction 2 s / radii 2 and 1 m / big speed 8 m/s / 45 deg, contact 0.6 m, 2 s down, vision 1.3 m.
Files: living_world.hpp, living_world_system.hpp, pack_aipaths.py, LIVING_WORLD.md, deck viewer README (--lw-list-clips and the
SKATE3_LW_DIAG capture diagnostics: follow / ped_ahead / stand_in / freeze). Verified hidden with screenshots (session notes
folder living-world-screens/): AI push, ollie, nollie inward heelflip; pedestrian dodges both sides (mirrored right moves right),
jump, knockdown / ground / get-up (stand-in skater: the graph skater can't be driven in a hidden run); a car stopping behind the
parked player on its lane. Live (the real player pushing, --record playing the script one tick per frame): a pedestrian 10 m
ahead dodges every pass, one 2.5 m ahead at 8.5 m/s is knocked over (live_player_*.png). 37 scripts with --living-world off: 37
compared, 0 differing. PACKAGED 09:31: build-dist exe = build-vulkan-debug Release 09:26 (main.cpp 09:17 with the session marker
+ these headers; --marker-test placed a marker), new University.s3aipath (S3AIPTH2, needs this exe), README living-world and
markers bullets; zip rebuilt 132 MB, 0 data entries (package_playtest.ps1 in the side-session notes repeats it). Not tested by a
person yet; nothing committed.
(38) 2026-10-30 SESSION MARKER + LB QUICK MENU (Claude, uncommitted), user request "implement the marker system so we can place and
return to marker, make sure you add the ui for it too". From the TU3 symbol IDB copy (research/private/tu3/symbols/sk83_tu3-marker.i64)
and the retail data, write-up research/SESSION_MARKER.md: input.cfg (miscboot.big) SessionMarkerSet = LBumper.held && DPadD.pressed
(cInput 42), SessionMarkerUse = LBumper.held && DPadU.held (43), TopLeftShoulderHeld (29) opens the quick menu; PlayerUI::
UpdateSessionMarker 82898FC8 (use needs > 0.5 m, hold 0.2 s to 100 m, d x 0.000888889 + 0.111111 to 1000 m, 1 s beyond, one
return per hold, cMsgTeleport progress = the static); PhonelistHUD (open sub_82668A40 / close sub_82668998 / refresh 50) driving the
retail hud2/hudphonelist movie. Files: tools/deck_viewer/session_marker.hpp, assets/phone_list.{hpp,cpp} (+ assets/CMakeLists.txt),
viewer/examples/pause_menu_host.hpp (movie, button glyphs, HOST blur for the static), main.cpp (LB / D-pad and keyboard Q + Up/Down,
return = T reset + drop_at at the marked deck transform, the quick menu takes D-pad up from a nearby sign-up while LB is held,
--marker-test A,B), deck viewer README "Session marker", playtest README bullet. HOST: no FE sounds, blur instead of the TV static,
VerifyPosition / safety checks pass (only Teleporting blocks), no foot-forward / off-board restore, menu B / Y / music rows inert.
Verified hidden (build-marker, Release, a second build tree so the living-world session kept build-vulkan-debug): --marker-test
60,600 places once and returns to the marked spot riding; screenshots show the retail quick menu (Go To Marker / Place Marker with
D-pad glyphs, Object Dropper greyed) and the blur mid-hold. 37 scripts on the final tree: 37 compared, 0 differing (filter adds the
"Crossbar: ... movies=25 textures=334" load line, from the new movie). The same final build reproduces the living-world reactions
(stand-in dodges 18 / jumps 10 / knockdowns 3, 19 car stops at the Daly Estates spawn). The 09:31 playtest exe contains it. Earlier
in this session a text-mode Python edit turned a raw CR char literal in pause_menu_host.hpp into a line break; the byte is back to the committed original (a raw CR inside the quotes, same as HEAD).
Not tested by a person yet; nothing committed.
(39) 2026-10-30 LIVING WORLD PERFORMANCE (Claude, uncommitted; user "Yes, cut it"). Shipped exe before: ~574 fps without / ~159
with the living world (hidden, University spawn, vsync off). Fixes: main.cpp poses the population only when a physics tick has
passed (lw_posed); viewer/src/debug_viewer.cpp keeps the extra actors' slices of posed_board between frames and re-skins only
instances whose poses changed (set_extra_actor_poses marks them dirty; empty -> empty is no change); the retail shadow caster bounds
stop at the player's character (player_vertex_end) instead of walking all 155k actor vertices incl. the hidden ones at y = -1e4
(that also stretched the cascade fit: dynamic shadows were missing with the living world on, now back); AI skaters sample their
pose once for body + board (Pedestrian::palettes). After: ~386 fps with the living world (2.6 ms), skin pass 0.8 ms. Verified
hidden: AI flip, pedestrian knockdown and car stop captures render as before (scratchpad perf/*.png), 37 scripts 37 compared /
0 differing, playtest folder + zip exe replaced (zip entries otherwise unchanged, 1450). Still uploads the whole 8.7 MB stream
every frame (renderer memcpy); dirty-range uploads would be the next step. Nothing committed; user playtests before any push.
(40) 2026-10-30 PAUSE SUBMENUS (Claude, uncommitted; /goal "implement all submenus that do not require networking ... not
freeplay or challenge map"). Write-up: research/PAUSE_SUBMENUS.md (rows, TU3 addresses, HOST list, test flags). Each row runs its
retail movie through assets RetailScreen (retail_screen.{hpp,cpp}); screens in assets pause_submenus.{hpp,cpp}: Trick Guide (217
tricks, gestures + buttons), Extras (cheat entry on the PC keyboard, codes 0x83025F00) + Credits (retail credits.txt), Profile:
Career (progression with real challenge totals, 47 stats, 35 bests; values 0, no career save), Music Player (45 songs, volume,
modes, on/off; names not decoded: ipod.mpf), Game Settings (TU3 tables 0x83026EC8/FE8/E90, all value rows; Play Mode reloads the
district in place with --physics-mode when the menu closes; HUD toggle hides the trick display in free skate) + Video
Calibration, Learn > On Screen Help (crossbar sub-options: native port of core_menu's mSubColumn menu_picker subset; toggles
+0x9F/+0xA1 and closes the pause stack; Trick Analyzer and Manual Meter HUD movies fed per tick). Settings are carried across
reloads (PauseMenuOptions::settings), not saved to disk. Shared Apt runtime fixes: opcode 114 PushZeroSetVar, script-created clips
above timeline depths (FE captures byte-identical except 296 edge px of the Call Skater panel fill), autoSize re-anchor on
setTextFormat, AptPlayer::global_member. Gesture mirroring follows the player's stance (regular default, --camera-goofy).
New data export tools/menus/export_menu_data.py -> private/menu/{trickguide,analyzer,progression,music,profile,credits}.txt;
the packaged playtest needs that folder. Test flags: --menu-screen ROW, --menu-input "frame:action,...", --menu-trace,
--on-screen-help analyzer|meter. Later in the session: Replay Editor (host recorder of the presentation at 30 fps, 5400 frames; replay_editor2 timeline, play /
scrub, Pro Edit Menu, Follow / Tripod / Game cameras) and Edit Skaters (team_management with the player card and the Edit
Skater menu). Not ported (own subsystems, documented): skate.Park editor (sub-options listed; ParkSetup's lot/template
attribute class is not in mission-data.sqlite), Create-A-Skater, Party Play (movies absent). Viewer: set_text_input suspends
its own keys while a cheat code is typed (Esc would close the window). 37 scripts: identical up to SCRIPT_DONE (load lines
filtered). PACKAGED: build-dist exe = build-marker Release (all of the above), private/menu/*.txt (6 files) added,
README bullet; zip 1456 entries, exe hash matches; the packaged exe opens the Trick Guide from its own folder.
Then (stop-hook follow-up) skate.Park New Park -> ParkSetupScreen (lots / templates / titles / thumbnails from `world` collections,
private/menu/parks.txt; A travels to the park map, crossbar CareerPark / FreePlayPark there; see PAUSE_SUBMENUS.md "skate.Park").
Object dropper and Create-A-Skater still to do (no DMO / CAS pipelines yet).
PARK EDITOR PLAN (in progress; the stop hook requires it): (1) tools/park/convert_park_objects.py: game content/parkassets.big
(1280 RX2: static models rails/street/vert/plaza/hubbas/premade/..., dynamic dmo_*; textures in data/content/{static,dynamic}/texture)
-> private/parks/objects/<asset>.skate (render_only, like tools/cas/pack_createskater.py; old pipeline at
"skate 3 recomp/target/release-packages/20261024-200354-6868/setup-source", mdl_parser / rx2_parser / map_writer.write);
(2) catalogue fe_park_categories + dmo_models -> private/menu/park_catalog.txt; (3) C++ merge of object .skate files into the
park SkateMap at load (viewer option, geometry + collision + rails); (4) layout file private/parks/<lot>.layout, Save Park
writes it; (5) objectdropper movie on LB+B (Edit Park) with catalogue natives, place / delete -> reload in place.
CAS after that (createacharacter.big holds the CAS parts).
PARK EDITOR DONE (steps 1-5): 652 objects converted (private/parks/objects, ~390 MB, regenerate with the package-venv python),
catalogue private/menu/park_catalog.txt, ObjectDropperScreen + host cursor / preview / layout / reload, map_objects merge in the
viewer. Verified hidden: catalogue tabs and items, held preview, place -> reload with the object merged. Details:
research/PAUSE_SUBMENUS.md "skate.Park editor".
CREATE-A-SKATER DONE: tools/cas/cas_setup.py (old customiser catalogue + menu_index -> private/menu/cas_menu.txt, default
profile private/cas/profile.txt), CreateSkaterScreen (cas/createskater, CAC_* natives from the tree), tools/cas/cas_build.py
(customisation_worker.build + glb_to_skater -> private/cas/custom.s3skater) run by main.cpp when the menu closes with changes,
then a --character reload (scripted menu args dropped). Verified hidden: Merchandise > Hats pick -> rebuilt skater wears the
cap. PARTY PLAY IS DLC (user, 2026-10-30): its movies are in the user's extracted DLC at "skate 3 map
file/work/skate3_dlc_agpark/raw/data/fe/source/screens/partyplay/" (copied into work/retail-ui/authored/source/screens/partyplay,
ignored). partyplay.apt: SetState modes 1 SelectPlayers, 2 RefreshSelectPlayers, 3 PlayerSelectCharacter, 4 RefreshSelectCharacter,
5 RefreshSelectCharacterIndex, 6 SetupPartyPlayChallenge, 7 RefreshPartyPlayChallenge, 8 SetupSelectLocation, 9
RefreshSelectLocation, 10 RefreshImage; events 0 Spot Battle, 1 S.K.A.T.E., 2 Hall of Meat; natives FEPartyPlay.GetPlayerCount /
GetPlayerIndex / GetPlayerName(i) / GetPartyPlayChallenge / GetPartyPlayLocation / GetPartyPlayLargeImage; partyplay_start.apt:
GetRoundText / GetPlayerReadyText. DLC challenge vaults db/challenge_local_data/dlc_play_* (s_k_a_t_e, own_the_spots_battles ...),
image fe/source/images/map/map_partypack.rx2. TU3: PartyPlayCmdTranslator 825BA9A8, PartyPlayBackEnd vtable 822FDD1C.
PARTY PLAY DONE (menus): PartyPlayScreen (assets/pause_submenus) on the DLC movie, FE state 31 (vtable 0x82303710,
OnEnter 0x8260EAB8, ReceiveInput 0x8260F0B8, natives 0x825BA9A8); DLC strings via AptLocalization::set_fallback
(tools/menus/prepare_party_play.py copies movies + english-dlc_play*.bin into work/retail-ui); private/menu/partyplay.txt (33
marquee pros, 72 locations: types 53 / 4 / 33 / 32 from ChallengeAIManager 0x82565B28 with start locators). A on a location
reloads that district at the challenge start (HOST: no GM_PartyPlay round runtime; --mission-inspect fe:party_play skips the
career teleport). Verified hidden: every page, 4 players, B paths, crossbar route, University + DownTown starts. research/PAUSE_SUBMENUS.md "Party Play".
CAS FROM THE PLAYTEST: main.cpp finds the old venv and tools/cas/cas_build.py by walking up from the working folder (absolute
profile / model paths); verified from build-dist/Skate3Native-playtest (cap applied; its default profile restored).
PLACED RAILS GRIND: tools/park/convert_park_objects.py keeps each model's tSplineData (3146 rails, objects re-converted);
merge_skate_object places them ("object:<n>:<asset>/..."); grind_world.cpp from_map groups them per object after the WMET rails.
Verified: grind_ledge inputs onto a placed rail in IndustrialSkatePark -> 401 GrindFiftyFifty. EDITOR CURSOR: left stick moves
it, right stick turns the camera, camera follows (HOST rig; TU3 0x8288C310 speeds from `objectdropper` free_cam noted).
Regression 37/37 identical after the grind change (ob/rails_off).
MY PARKS + TUTORIAL DONE: MyParksScreen on browser/browser (CommonBrowser natives 0x825B75C0, state 59 vtable 0x82304260):
parks with a non-empty private/parks/<park>.layout, A travels there. Tutorial (0x8261E68C) = teleport to
tut_park_01_challengelocator_01 in StartPark (parks.txt `tutorial` record; park travel honours --spawn). Verified hidden: My
Parks lists Team HQ, A loads it with its object; crossbar Create > skate.Park > Tutorial lands in StartPark. Not committed.
EDIT SKATERS DONE: team state 63 (0x82305898): X team name / Change Name = keyboard state 46 (PC keyboard typed in place),
Y logo grid (49 logos from fedynamic.big, private/menu/teamlogos*), Import Skater = state 68 / import_skater.swf (empty: no
other profiles' saves) nested in the team screen; saved in private/cas/team.txt. Verified hidden (name, logo, rename, import,
back). research/PAUSE_SUBMENUS.md "Edit Skaters".
FULL ROW SWEEP (research/PAUSE_SUBMENUS.md "Sweep"): --menu-trace dumps every TU3 crossbar mode; the last offline rows were
Save Park (TextEntryPopup on popup/sk8popup, private/parks/<park>.name) and skate.Reel My Replays / My Photos (the
CommonBrowserScreen, renamed from MyParksScreen, with photo / video content: empty lists). skate.Feed is online (0x825DF898).
TEAM PORTRAIT (HOST): a captured frame 1.5 s after load fills the player card slot (DebugViewer::request_capture /
update_ui_texture, main.cpp "team portrait"). HIDDEN TRAVEL FIX: the loading-screen placeholder viewer now copies --hidden
(travel tests popped a focused window; verified: a Party Play -> DownTown run shows no visible window). Left (not menus):
party rounds, the park tutorial challenge, saved screenshots.
(35) 2026-10-30 NATE POP TEST BUILD (user: "give me a build specifically to test nate pops ... add extra detailed input recording"):
--pad-record BASE (main.cpp PadRecorder; script_input.hpp gained `TICK pad BUTTONS_HEX LT RT LX LY RX RY [COUNT]`): the pad
each tick's graph read as a replayable script + a per-tick trace TSV (states, trick, deck pose / velocity / angles). Round trip
verified (grind_ledge recorded, replay identical). build-dist/Skate3Native-natepop.zip = the playtest folder (no data/, no pipeline
cache) + play-natepop.bat (--pad-record recordings\natepop) + README-NATEPOP.txt. When recordings come back: replay a .script.txt
with --script-input (same physics mode), and read the .trace.tsv around the tester's pops (board pitch before the pop = the open
question of items 15 / 17 / 33).
(41) 2026-10-30 NATE POP RECORDING ANALYSIS (Claude, uncommitted). Tester recording (a player who lands ~80% of Nate pops in retail;
user: "only able to do 1"): C:/Users/manni/Downloads/recordings/natepop-University-20261030-183951.{script.txt,trace.tsv}, 5844 ticks,
Easy. TECHNIQUE (21 attempts, very consistent, = the tutorial of item 15): late heelflip / kickflip done 11-15 ticks before the landing
-> nose manual (right stick +0.1..+0.66) -> FS / BS revert 0-5 ticks after contact -> RB -> right stick sweep up -> N_360Hardflip flick
13-21 ticks after contact, out of RevertGround 102. PORT: every one pops the same ~1.5 m deck rise (scripted 82D93618 jump, 103 ->
201) because the board is 0-23 deg in the manual / revert (retail clip: 35 -> 80 deg). THE ONE BIG POP (row 547, 2.44 m, 1.35 s air)
was a different line: dark catch -> darktolight heelflip -> tail grab -> landed in B_TAIL_MANUAL pitched ~18 deg -> ollie 3 ticks later
(Ollie.Takeoff.FromManual). Mechanism: GroundAnimation 103 lifted the wheels off at tick 550 BEFORE the animation's jump attribute (551),
so the selector took 103 -> 200 PhysicsAir and the skater kept the animation-driven deck velocity (~6 m/s) instead of the ~3 m/s
scripted pop. Replay (segment 1 = rows 0..978 before the first T reset; identical pads / states / positions; scratchpad
natepop/replay + natepop/win): grab timing -2..+8 ticks irrelevant (2.43-2.58 m; no grab 1.99 m); ollie flick -2 / -1 / 0 / +2 ticks
-> PhysicsAir big pop (2.30 / 2.37 / 2.44 / 2.12 m), +1 / +3 -> scripted pop first (1.09 / 0.98 m, wipeout), -3 / +5 no ollie.
The tester's three repeats with the board at 0-17 deg got ~1 m. So in the port the big pop is a tick race (wheels-off vs jump
attribute) that only a pitched board wins. LEAD (not verified): retail's ~80 deg board would make the wheels leave at once on every
N_360Hardflip -> PhysicsAir every time, i.e. the 80% reliability; the open question is still what stands the board up in TU3's
manual / RevertGround (items 15 / 17 / 33). Ground-truth route: Skate3Recomp-Windows is the ReXGlue recomp of TU3 3.0.3.0
(skate3.exe + rexruntime.dll; XInput1_4.dll proxy modloader loads Mods/<mod>/... DLLs, SCE patch runtime) -> a trace / replay mod there
would give the real board pitch for these exact inputs. RECORDER FIX (main.cpp PadRecorder; build-marker rebuilt 2026-10-30 after the
camera session finished; verified: a replay with a wipeout respawn records ticks 0..870 without restarting, "# tick 748: ... reset /
respawned" and "871 end"; PACKAGED: build-dist playtest exe = this build (camera + recorder), playtest folder updated (the natepop zip was later removed by the user)): ticks are now a monotonic count (lab.ticks() restarts at T resets AND wipeout respawns, which
broke the first recording's script after row 979), each restart is a "# tick N" comment; README: replay without --advance-ticks. Verified hidden with screenshots (session notes sub2/sub3/sub4/depth). Not tested by a person; nothing committed.
(43) 2026-10-30 TU3 RECOMP TRACE MOD (Claude, uncommitted; user: "Do this task here: TU3 recomp trace mod for Nate pop ground truth").
tools/recomp_trace_mod (standalone CMake -> build-recomp-mod/Release/tu3_trace.dll; README there), installed as
Skate3Recomp-Windows/Mods/TU3Trace (+ replay.txt = the tester's line, port rows 3060..3229). Mechanism (all checked in the binaries):
the XInput1_4.dll proxy LoadLibrary's every DLL under Mods; rexruntime exports rex::Runtime::instance() / virtual_membase(); the
function table sits at guest 0x831B0000 (Memory::InitializeFunctionTable rexruntime 0x18036C840: image base + size, code size x 2 +
0x20000), [0x831B0000 + (addr - 0x82380000) * 2] = host fn, and skate3.exe's indirect calls load it (0x14013217D..218F), so swapping an
entry hooks every vtable / bctr call; PPCContext.r3 at +0 (82D33160 li r3,202 = mov qword [rcx],0CAh); r4 measured at start. Hooks:
Player (Sk8::Physics::PhysicalPlayerHiLOD, vtable 82328688) slot 16 82DB6CB0 "Post 5-Jobs" = last per-tick call (RunPhysicsJobs
8275F1E8 -> thunk 829CC608), filtered to vtable + Actor index 0; cXenonPadDevice::SampleButtons 8296D3D0 (24 floats per poll, user 0);
the proxy XInputGetState slot for F8 replay (may not see the pad: input goes through embedded SDL). Verified TU3 facts (subagent +
my spot checks): state object Player+1796 (SetPhysicsState 82DB8540), Processed = Player+1804: +2500 / +2508 new id, +2504 previous,
+2528 physics mode (from AnimOut+10928), +2604 timestep; state table Player+1692..+1792 by id; state vtable +28 GetId; deck body =
*(*(*(*(*(Player+1880)+12)+24)+8)+652): +0 quat, +16 pos, +32 vel, +64/+80/+96 rows. Input: 4 XamInputGetState per 60 Hz timer tick
on the timer thread (Sk8AppMan::TimerCallback). CORRECTIONS to older notes: KnownAir UpdatePostPhysics starts 82D36590 (82D3662C is
inside it), PhysicsAir's 82D34DD8 (82D34E74 inside), Nonspecific vtable is 8232861C (82328640 = its slot 9), 82BD8E54 is Skeleton
code. Subagent notes: scratchpad recomp_mod/NOTES.txt. PACKAGED (user: "pack it all into the playtest build"): build-dist/Skate3Native-playtest/recomp-mod (TU3Trace folder + README-TU3TRACE.txt), README-NATEPOP.txt points to it; the user removed the zips (make_natepop.py --zip rebuilds one). USER RUN 19:51 / 19:53: CRASHED at startup right after "self test passed": the r4 probe called the recompiled mr r3,r4 with every context slot set to markers (r1 +0x10 and LR +0x100 included). FIXED: r4 = +0x20 read from skate3.exe code (82D33178: lis r4 -> [rdi+20h]), probe removed, guest >= 0xE0000000 = base + a + 0x1000, recording in __try (/EHa, stops after 3 faults); DLL replaced in Mods/TU3Trace and the playtest recomp-mod. USER RUN 20:01-20:03 (fixed build): no crash; XInput proxy sees the pad (~60 reads/s = sampler polls), F8 replay delivered the script on all 510 replayed ticks. BUT the game slowed to 35-51 ticks/s (dt stays 1/60, so per-tick physics is unaffected): VirtualQuery in every guest read (~25 per tick) walks the huge committed guest region (~0.5 ms each). FIXED (not yet re-run): readability cached per 64 KB granule, all hot-path reads inside __try, per-hook-call cost logged every 10 s, ms column; phys column now maps the current state vtable (Player+1796 -> +0) to its id (26 GetIds read from the image; Processed+2500 is only set on the entry tick); installed ini moved to scratchpad recomp_mod/tu3_trace.ini.old-run1 so the new default is written. RESULT (recording Mods/TU3Trace/recordings/tu3-20261030-200202, 3 F8 replays of the tester line, port rows 3060..3229): TU3 does what the port does: manual / revert board |pitch| 5.5-15.7 deg (port 4.6-14.5), N_360Hardflip pop rise 1.47 m from a slow start (port 1.57; 0.73 m when started at 4 m/s), same state sequence 100 -> 103 -> 201 -> 100 -> 102 -> 100 -> 103 -> 201 -> 300 wipeout. The 85 deg TU3 maximum is mid tail grab in the air (port -64 there). Pitch sign is opposite to the port's (TU3 rows likely transposed vs the port body array), magnitudes match. So with these inputs the real game does NOT stand the board up or pop big either: the port is not missing a mechanism for this line. Next: record real Nate pops done live in the recomp (the mod is in the playtest recomp-mod for the tester). USER RUN 20:09 of the cached build: F8 did nothing - the startup wait used the cached check, cached "not mapped" for the function table and never finished; FIXED (startup uses an uncached guest_committed, cache cleared after startup). USER RUN 20:12-20:14 (startup fix): works at full speed, mod cost ~9 us avg per hook call (first-touch spikes of a few ms). RECORDING C:/Users/manni/Downloads/recordings/tu3-20261030-203226.{trace.tsv,script.txt} (3945 rows, 70 s, University, live play, not from the run in the user log; F7 at 2439 2867 2935 2953 3064, all while idle after the pop): the marked pop is row 2247 = the same trick as the tester's one big port pop (port row 547): tail grab landing into a tail manual (board 14-16 deg), ollie 4 ticks later, FS grab; TU3 goes 103 x4 -> 200 PhysicsAir at 2251 -> 201 (wheels off before the jump attribute, as in the port): 1.07 s air, 1.72 m deck rise. Port 547: same path, 1.33 s air, 2.44 m. Normal ollies in TU3 here 0.83-0.87 s / 0.59 m; the N_360Hardflip revert lines (rows 1371 / 1912 / 2187) 0.93-0.95 s / 1.46-1.50 m, like the port. So TU3 has the mechanic and the port's version is stronger, not weaker; reliability not judged (one TU3 success). NEXT (user, 2026-10-30 night: "we'll get started on this tomorrow"): replay the TU3 script in the port from the TU3 placement (row 522: 299.19, 74.25, -434.68, standing, TU3 yaw -64.8 deg with the transposed-row convention) - the port's --spawn / script spawn only faces +Z, so a spawn heading is needed; then compare tick by tick and measure both timing windows (more TU3 attempts incl. misses from the tester help). Pitch sign TU3 vs port is opposite (rows transposed). Latest DLL in Mods/TU3Trace and the playtest recomp-mod is this working build (window), play in Easy free
skate, F8 on flat ground. The recomp's settings.toml runs uncapped (frame limiter 240, vsync off): check the tick rate / dt column.
(44) 2026-10-31 NATE POP: PORT vs TU3 ON IDENTICAL INPUTS (Claude, /goal "make nate pops work", uncommitted, in progress). New
--spawn-yaw DEG (main.cpp; drop_at with a yaw matrix before the respawn history) + --animated-board-trace (per tick Skeleton12656
Z.y, mode 16420, animated / deck Z). Replay: TU3 recording tu3-20261030-203226 rows 1736..2329 (after the mate's LB+Dpad-up
reset to 299.189,74.249,-434.678 yaw -64.81) -> scratchpad natepop/tu3rep/tu3_1736.txt, run with --spawn 299.189,73.249,-434.678
--spawn-yaw -64.81. RESULT: the port tracks TU3 tick for tick through ~450 ticks (pushes, powerslide, reverts, two 360 hardflips,
nollie 360 hardflip dark catch -> darktolight heelflip -> tail grab -> landing; pitch curves within ~1 deg). Port STATE->103 tick
== TU3 trace row (the port trace phys column lags its own STATE log by one). Two divergences, both knife edges:
 (a) GESTURE at k=449: right stick right->up (quarter circle 438..444), 2 neutral ticks, down-right flick (449/450), RB held;
     TU3 did N_360Hardflip (board curves identical to its earlier N_360 line), the port fires N_Hardflip: skater.pat pattern
     [34] (line 208, tol 0.45, last point 0.394,0.783) completes on the 449 sample (0.3187,0.3433) at d2 0.1989 <= 0.2025, its
     refractory then wipes N_360Hardflip [38] (last point 0.371,0.760, would complete at 450 and win on n^4). TU3's own
     pad_floats give the same sample, so the port's matcher on the 8296D5F8 floats != TU3's recogniser input/logic. Checked and
     ruled out: duplicate patterns (82696F40 allocates every `pattern`, TU3 keeps all 78), the input map (82590438 / 8255E010 ->
     8296C350 for GP_RStickX/Y = indices 67/68 = RStickR-RStickL / RStickU-RStickD, same as the port). Without [34]
     (scratch assets private/gesture-test-assets, junctions + a skater.pat copy) the port follows TU3 to the tail-manual landing.
 (b) THE POP: tail-manual landing (both k=507), ollie flick 511: TU3 enters 103 at 511 and goes 200 PhysicsAir at 515 (wheels off
     before the jump attribute; 60 ticks air, the big pop). Port: GESTURE Ollie 511, Ollie.Takeoff.FromManual B_OLLIE_G (JumpInto
     manualInto HIT begin 0.1333 of 0.2 s), but the 0.05 s smoothstep blend (82B963D8, verified) from the tail-manual pose lands the
     animated board at Z.y +0.009 on that tick (< MaxDeckZAxisYForAnimatedDeck 0.02, 82BDC6C8 |Z.y| test, mode 0) -> 103 only at 512,
     scripted pop 3.4 m/s at 515 -> 201, 49 ticks (normal). Cause: in this tail manual (TailManual.Cycle.RollingBackwards after
     the tail grab, board reversed) the ANIMATED board Z.y (-0.25) has the OPPOSITE sign to the physical deck (+0.20; TU3 physical
     agrees with the port), while every nose manual / revert in the run has the same sign; the ollie pose is +0.3..+0.57, so the
     blend crosses flat exactly on the first take-off tick. Experiments: holding the manual one more tick: still +0.002; no blend
     into B_OLLIE_G (SKATE3_NOBLEND_ANIM=B_OLLIE_G, TEMPORARY env hook in playback.cpp): 103 at 511 like TU3, but the board then rises
     7.9/9.2/7.1/4.4 deg per tick to ~46 deg vs TU3 10.4/11.0/10.9/6.6 to 58 deg -> still the scripted pop. Other ollies in the run
     (99, 374, the 360 hardflips) match TU3 tick for tick, so only the ollie out of this reversed tail manual is off.
RULED OUT since: the AnimOut stance / board_flipped flag (orientation bit31 != mirrored, animboardbackward events; now in --animated-board-trace as "flipped") stays 0 through the whole tail manual and take-off (505..514); it toggles only at the dark catches (106 -> 1, 181 -> 0, 381 -> 1, 456 -> 0). The first line's nose manual ran with flipped 1 and animated / physical agreed. The playback transition weight (smoothstep, 82B963D8) is listing-verified. Default behaviour unchanged: 37/37 scripts identical to ob/perf_off (scratchpad ob/natepop_goal). CHECKED AGAINST THE LISTING (all identical to the port, so the take-off difference is in the animation state going into the manual, not in these rules): gesture recogniser 82697168 per-sample (passes newest / previous / delta, node tick uses only the newest), node tick 826974A8 (activation cursor count-2, hold exemption count-cursor==2, elapsed+misses together, reset at misses > byte+33), selection 826972B8 (n^4/(mean*elapsed), strict >, strength ramp), PAT loader 82696B18 (82696F40 allocates every pattern; tolerance_dist squared into pattern+28; 82696198 re-runs the node builder 82696A90 after loading, so node+12 = final tolerance), input map 82590438 / 8255E010 -> 8296C350 (operand fetch 8296C180: <64 regs, 64..95 context, >=96 pad records slot/6 field) = RStickR-RStickL; per-tick order SkaterManager::UpdateAnimation1/2/3 -> Actor::UpdatePhase1 82592FD8 (AG then MG controller Update(dt) via +28 vtable+8) / UpdatePhase2 82593128 (animation advance) / 82593230 (pose), same as the port; SetManualAngle update 82BA8C60 (balance curve 82481E10, velocity / acceleration clamps +1800 / +1804) = core::manual; MaxDeckZAxisYForAnimatedDeck 0.02 at physics_animation default layout 0x320 (only "default" exists); PlayAnimation ctor 82BB4B38 transType default kind 2 (play 1, sequence 4, channelblend 3) = port. Also identical: the board physics-to-animation blend 82C01878 (= board_animation.hpp apply: error angle -> PhysToAnimSlow/Fast curve, done at 0.95, else nlerp / slerp the error toward identity by the fraction) and the root heading 82BE0318 (AngleBetweenVectors 8296EC98 + XMVectorSinCos 82473A08 -> yaw-only, = skeleton_root.hpp). Experiments on the take-off (TEMPORARY env hooks, off by default): SKATE3_NOERROR_TAKEOFF (main.cpp GroundAnimation enter: drop the captured ground error) alone: no change (103 at 512, scripted pop); with SKATE3_NOBLEND_ANIM=B_OLLIE_G: 103 at 511 like TU3 but still the scripted pop at 515 (board ~46-48 deg vs TU3 58 deg). So no rule on this path differs; the port's animated board target during the ollie out of this tail manual is simply flatter than TU3's effective one (port anim Z.y peaks ~0.57). The animated tail-manual pose is tilted against the physical deck (anim -0.25 vs deck +0.20, flipped 0) while TU3's deck agrees with the port's: TU3's animated value (skel_board_zy) decides it. The flick: most likely TU3 input timing (60 Hz timer-thread polls vs sim ticks; the gesture driver reads the latest poll at tick start, so a mid-flick poll can be skipped: skipping (0.319,0.343) makes N_360Hardflip and N_Hardflip complete together at 450 and N_360 win) - happens in TU3 too. NEEDS TU3 DATA (user "can't right now" 2026-10-31): Mods/TU3Trace now has context_hook=826D78B0 (GameModule::Update via vtables
8230C764 / 823451B8 -> chain start "gm") and watches gesture_rx/ry (gm +4 * +8 * +B8 * +4 * * +24 * +10 *: the recogniser's newest
right-stick sample, ring push 82699738), skel_mode / skel_board_zy (Player+1884 Skeleton +16420 / +12660) - installed, NOT RUN.
replay.txt = the mate's line (reset presses removed): user stands still on flat ground, F8, x3. That gives TU3's recogniser input at
449 and TU3's animated board Z.y through the tail manual and the take-off. Also identical: UpdateRidingFakie 82BB2330 (filtered categories 1/2 or 6+grind 503, doing-trick veto, speed thresholds settings +28/+32/+36; velocity = PhysOut+4 SkateboardMotion+80 on the ground else PhysOut+36 SystemReckoning+0; axis = PhysOut+20 PhysOut_Skeleton+0, written by the skeleton fill 82BE1AE8 at 82BE20E0..20F8 from GetEffectiveRoot 82BE3650 column 32 = the effective root Z, as graph_skater root_z); PhysOut layout from its ctor 82DE4940: +0 SkateboardReckoning +4 SkateboardMotion +8 Air +12 Physics +16 Grinds +20 Skeleton +24 Collision +28 State +32 Ground +36 SystemReckoning +40 Audio +44 Camera +48 Trick. Port stance timeline in this replay (SKATE3_STANCE_TRACE, TEMPORARY in animation/host/src/skater_animation.cpp): animboardbackward at each dark catch (bit31 on 107, off 182, on 382, off 457); fakie bit29 toggles 479 (darktolight) / 498 (tail grab) / 508 (tail-manual landing); no animboardbackward in the darktolight. Mod now also logs proc_2468 / 2472 / 2476 (TU3 Processed flags; 2468 bit20 = board flipped) for the same run; reader: scratchpad natepop/tu3rep/read_tu3_run.py. TEMPORARY code to remove when done: animation/host/src/skater_animation.cpp STANCE_EVENT / STANCE_BITS (SKATE3_STANCE_TRACE), tools/deck_viewer/main.cpp NOERROR_TAKEOFF (SKATE3_NOERROR_TAKEOFF), playback.cpp
JUMP_INTO trace (SKATE3_JUMPINTO_TRACE) and NOBLEND experiment (SKATE3_NOBLEND_ANIM), env-gated, no effect otherwise.
2026-10-31 later (user cleared the /goal: "work more gradually"). FIX 1 (default behaviour, animation/playback): the animation service's
transition-node pool. SkaterAnim init 82B97E38 calls the service init 82D181D0 with r9 = 4 nodes (service+14160) / r10 = 3 blends
(service+14236); blend nodes are inline (service+14240, 36 bytes, 3 slots). Blend 82D186F8 (wrappers 82D18A78 sequence r6=0 /
82D18AB8 blend r6=1 / 82D18AF8 channel blend r6=2), before allocating: blend kinds with 3 live blends (list service+14420, count
+14428) collapse the OLDEST blend; then 3 live nodes of any kind (list +14164, count +14172) collapse the oldest node. Collapse
82D18658 = the node is replaced by its target (+12; +16 = source is freed). Lists are push_back (82C43DA0), head = oldest.
transitionUnder nests under the NEWEST node's target (*(+14168)+8), not the top-level one. Advance 825310F0 collapses complete nodes
first (Blend +72 82B963B8 elapsed > seconds, Sequence 82B95D78 byte +20) = the port's prune. Port: PlaybackTransition::serial,
MotionAnimation::next_serial_, collect_transitions / collapse_transition / oldest_transition in playback.cpp, play() applies both caps
and the newest-node rule. EFFECT in the mate's replay: the port had 3 blends alive at the ollie (B_TAIL_MANUAL 507, B_TAIL_MANUAL_LOW
508, BTREE_RIDING 510): old port Z.y +0.009 -> 103 at 512; with the pool the oldest (tail grab -> tail manual) collapses, Z.y +0.31,
103 at 511 = TU3, but the take-off is still the scripted pop (201 at 516; TU3 200 at 515). TIMING NOTE: the port trace row k+1 equals
TU3 row k for every take-off in this replay (deck values, not only phys), i.e. the port logs one tick later; compare with that offset.
EXPERIMENTS (TEMPORARY SKATE3_SKIP_ANIM=<clip> [+ SKATE3_SKIP_NTH=n] in playback.cpp drops a graph Play): dropping the 508
B_TAIL_MANUAL_LOW (2 blends at 511, the tail-grab pose survives) reproduces TU3: Z.y -0.038, 103 at 511, 200 PhysicsAir at 515,
201 at 516, pitch 515..529 within ~1 deg of TU3 (59.0 vs 58.3 ...), 74 ticks air (TU3 60). Dropping the 510 BTREE_RIDING instead
(manual held): Z.y +0.002, 103 at 512, scripted pop. BUT the graph should play B_TAIL_MANUAL_LOW in TU3 too: TailManual.xml
RollingBackwards = PhysicsSpeedCompare alongSkateZ less -0.5 (SkateboardMotion +168 = deck body velocity (+32, 82C02A80) dot the
effective board Z 82C01BF8, X/Z negated under Processed2468 bit 20 = the port's forward_speed); TU3's own deck after 507 rolls
FORWARD +0.32 m/s along Z (velocity checked against its position deltas), after 506 -1.74, so TU3 switches at 508 like the port
unless bit 20 was set (the first line's flipped=1 nose manual had stick up + nose up; here stick down + nose up says flipped 0).
The interruptable="Cycle" re-selection (82C14248) is listing-matched. So the 66 deg TU3 yaw swing in 103 (-89 -> -23) is NOT
explained yet: either TU3 had 2 blends (tree differs) or its 103 target heading differs (port pool run: target yaw -122..-129,
deck chases it, reckoning yaw ~deck yaw at landing; align (heading frozen at 511) -0.8 deg). NEW TRACE-MOD WATCHES (rebuilt,
installed in Skate3Recomp-Windows/Mods/TU3Trace and build-dist recomp-mod; no ini there, so the new default is written):
anim_nodes / anim_blends (this +8 * +70C * -314 / -214: Actor+1804 = service+14960 per Actor::UpdatePhase2 82593128) and target_zx /
zy / zz (Processed+0x20..0x28, the animated board target stored by 82BDDB5C). Reader updated (read_tu3_run.py prints flipped, nodes,
blends, target yaw). NEXT: the user's F8 x3 run -> anim_blends at 510/511 (2 or 3), flipped at 506..510, target yaw at 511..515.
REGRESSION (build-marker, 37 scripts vs ob/perf_off, scratchpad ob/pool3): 36 identical, push_ollie_kickflip_tre180 differs from
tick 342 only numerically (same tricks / states / landing ticks; final speed 4.50756 -> 4.50819): at 330 the under-Play nests under
the newest node and at 332 B_ANTIC_CYC finds 3 blends (the 0.8 s channel blend + two 0.3 s) and collapses the channel blend.
TU3 RUN (user, 2026-10-31 10:15 / 10:17, recomp + TU3Trace, replay.txt = the mate's line, 3 replays: recordings
tu3-20261031-101555 row 1165, tu3-20261031-101712 rows 3281 / 14462): all three nate-pop identically (511: 103 x4 -> 200, 60 ticks
air; user: "the second one works every time"). TU3 internals: flipped 0 throughout; anim_nodes / blends 507 1/1, 508 2/2, 510 3/3,
511 3/3 (the pool collapse happens in TU3 too); skel_board_zy 507..516 = -0.252 -0.245 -0.208 -0.153 0.310565 0.376966 0.493 0.55336
0.57009 0.583557 = the pool build to the digit. The difference left was the 103 target: TU3 aims it +60.3 deg off the deck on 511
(target yaw 75.0, deck 14.7 at 510); the port aimed it at the deck. (Processed+0..63 on ground ticks is the tick-start board, not
the target.) FIX 2 (tools/deck_viewer/main.cpp, after set_state): the root update belongs to the SELECTED state. 82BE0318 has two
callers only: 82BDF530 (ground skeleton update; sets the re-derivation byte Skeleton+16417 at 82BDF550 unconditionally) and
82BDDA10 (animated board update; keeps it); player vtable 82328688 runs slot 9 82DB5FA8 (CalcSuggestedState 82D8ADE8 +
SetPhysicsState 82DB8540) BEFORE slot 11 82DB6120 (state +8 Update: GroundAnimation 82D33DB8 -> 82BDDA10, PhysicsAir 82D346C0) and
slot 12 82DB62F8 (state +12: PhysicsGround 82D37F38 -> 82BDF530). State vtable slots: +8 Update, +12 skeleton, +16 Enter, +20 Exit
(so "GroundAnimation Exit 82D33DB8" in older comments is its Update; its Exit is 82D33C70). The port ran the update before the
selection keyed on the previous state; now a tick that selects a non-ground state after a ground one redoes the update without the
re-derivation (roots_before_update / roots_ground at main.cpp ~2843). RESULT in the mate's replay: 103 at 511, 200 PhysicsAir at
515, 201 at 516, 57 ticks air (TU3 60); deck pitch / roll / height / vy within ~1 deg / mm of TU3 from 511 (pitch 28.4 38.6 49.7
57.0 59.4 vs 26.8 37.8 48.7 55.3 58.3), yaw swing +66 deg like TU3. All five take-offs vs TU3 (mean |diff|, yaw as swing from the
pre-take-off tick): 99 yaw 2.2 -> 3.4, 176 13.2 -> 4.3, 374 2.1 -> 3.3, 451 14.3 -> 5.9, 511 66 -> 1.8 deg (pitch 9.4 -> 0.7).
OPEN (landing half): by the same code a LANDING re-derives on its own tick; doing that bails the first line's tail-grab landing at
150 (pose error 1.32) that TU3 lands. Cause: the port computes the reckoning frame in the graph tick BEFORE the selection, so on the
landing tick it is still the air reckoning (yaw -163 vs deck -39 at 150; the air alignment 1.7 + anim yaw 119 compensates, root
continuous: -161 in the air, -164 re-derived on the next ground tick); re-deriving against it puts the root ~120 deg off. TU3 runs the
ground reckoning in PhysicsGround Update (+8, 82D4E250 / GroundOrientation 82D8C8F0) before the +12 skeleton update. So landings keep
the old order (re-derive the tick after) until the reckoning moves after the selection too; the kept air root on a landing tick is
within a few degrees of the re-derived one (wallride 659 -> 660: kept 0.88 deg vs re-derived 3.01 deg; a flat ollie 643: 0.6 deg).
UPDATE 2026-11-07 (branch comp-trick-bug): the stored HEADING half is now TU3's. Not after a body spin: a ~250 deg spin landed into
NoseManual and popped N_Laserflip on the next tick, which kept the spun air heading (103 target ~130 deg off the deck, deck yaw 77
deg in one tick). 82BE0318's re-derivation reads only Skeleton11760 (RECOVERED, decompiled on sk83_tu3-comptrick.i64), so the landing
tick now re-derives heading_alignment (SkeletonRootFrames::rederive_heading) after the selection while its root keeps the old order.
research/TRICK_PARITY.md "Pop on the first ground tick after a spun landing"; repro trick_matrix/pop_after_spin_cases.txt.
REGRESSION FIX 1 + 2 (scratchpad ob/root1 vs ob/perf_off): 11 identical; 26 differ numerically from their first take-off (speed in
the 4th decimal at the first 103 tick); OUTCOMES (tricks / state sequences / landings / bails / grinds) identical in 33 of 37:
boneless grind entry points move ~1 mm; kickflip_camera / ride_ollie_kickflip end in RidingIdle.Bumped vs Riding...Idle.Default
(swapped); wallride now bails at 688 (KnownAir landing 686 -> PhysicsAir bounce 687 -> WipeoutGround, regions max 5.19) where it
used to bounce and land sketchy at 697 (marginal landing next to the wall; its 660 re-take-off heading moved 2.1 deg). Tester recordings (port-made, no TU3 truth):
seg1's tail-grab line now bails at its landing (543, landing angle 1.27) because earlier take-offs moved; seg2 gains a nate pop
(597 landing -> 103 600 -> 200 604).
PACKAGED (user: "Yes, refresh it", 2026-10-31): build-dist/Skate3Native-playtest/skate3_deck_viewer.exe = build-marker 10:30 build
(md5 c2ef365544b76fd257320a455a2ff8c6; only this item's sources changed since the previous package: the env / trace-gated TEMPORARY
diagnostics ride along, off by default). README-NATEPOP.txt says what is new. Packaged exe run hidden from its own folder with
play.bat's arguments on the mate's line: with the gesture-test assets it nate-pops exactly like the dev build (103 511 -> 200 515
-> 201 516, lands 572); with the packaged assets the k=449 flick fires N_Hardflip (divergence (a), TU3 input timing) and the line
ends in a wipeout at 506, as before. No zip (make_natepop.py --zip builds one).
FIX 3 (divergence (a) SOLVED, MEASURED not yet located in code; animation/input/src/gesture.cpp GestureInput::publish): the TU3
recogniser's own samples (watch gesture_rx / ry, all 3 user replays) equal the mapped stick value truncated toward zero to 1/127
steps (0.3187 -> 40/127, -0.3433 -> -43/127, 0.5479 -> 69/127, 0.99997 -> 126/127; 13 ticks x 3 replays, all exact), then the
0.1 component dead zone. At 449 that sample (0.314961, 0.338583) misses N_Hardflip [34] (d2 0.2037 > 0.2025) where the port's
plain float hit (0.1990), so TU3 did N_360Hardflip: it was never input timing (the recogniser sees the 449 poll). Searched and
ruled out as the site: 8296D5F8 (radial dead zone 0.25 x 1.42857, plain floats = the trace's pad_floats), pad record update
82966F30, history 8296D0D0 / 82699230 / 8296D1F0, ring push 82699738, per-stick manager 826962D8 (dead zone only), operand fetch
8296C180 (field 0 = record float +8); the constants 127.0 (822F90E0) and -1/127 / 1/127 (822F90DC / 822F8EF4, next to
8296D5F8's 1.42857) exist but their loads were not traced; the gesture driver 82696030 reads device +432 input maps through
82590438 / 8255E010 / 825903C8 / 82590358 -> 8296C350 (a 32-op expression VM, not fully read). The port applies the step in
GestureInput::publish (gesture axes only, what was measured; other actions unchanged). Result: the mate's line with the STOCK
assets now follows TU3 through 449 (N_360Hardflip at 450) to the nate pop (103 511 -> 200 515 -> 201 516, lands 572) = the
gesture-test-assets result; private/gesture-test-assets is no longer needed for it.
F8 REPLAY (tools/deck_viewer/main.cpp, user: "add in the nate pop playtest, that pressing F8 runs the same example that runs on
the rexglue"): --f8-replay FILE (script-input format) - F8 (VK_F8, menu closed) loads it and plays one script tick per simulated
tick in place of the controller from the current tick (tick_pads slot 0, like the --record path; live pads restored after);
F8 again restarts, T / Back cancels; PAD_RECORD comments "# tick N: F8 replay start (file, n ticks)" / "done" / "cancelled";
--f8-test-at FRAME presses it at a presented frame and quits 120 ticks after the end (hidden tests). Hidden test from the default
University spawn with the recomp's replay.txt: F8 at tick 112 -> both lines (360 hardflip / nollie 360 hardflip dark catches) ->
103 623 -> 200 PhysicsAir 627 (= script tick 515) -> lands 683 (56 ticks air), recording markers at 112 / 706.
PLAYTEST: exe = build-marker 79135d885961bbc608615cbdf1d2b3b6 (F8 + FIX 1..3); natepop-example.txt (= the recomp replay.txt with a
player header); play-natepop.bat passes --f8-replay "%~dp0natepop-example.txt"; recomp-mod/TU3Trace/replay.txt = the mate's line
(the old tester line kept as tester_line_3060.txt); README-NATEPOP.txt "F8: the real-game example", README-TU3TRACE.txt F8 line.
REGRESSION FIX 3 (scratchpad ob/q127 vs ob/root1): 37 of 37 logs byte-identical up to SCRIPT_DONE (no scripted gesture sits near a
tolerance edge). Packaged exe from its own folder with play-natepop.bat's arguments (+ --no-menu --f8-test-at 300, recording to the
scratchpad): F8 at 76 -> 200 PhysicsAir 591 (script tick 515) -> lands 647, done 670. USER (play): "right nate pops work now".
CLEANUP + COMMIT (user "Commit it", 2026-10-31): the TEMPORARY hooks are removed (playback.cpp NOBLEND / SKIP_ANIM / PLAY_TRACE /
JUMP_INTO and describe_transitions, skater_animation.cpp STANCE traces restored to HEAD, main.cpp NOERROR_TAKEOFF); HOOK_TARGET stays
as part of --animated-board-trace. The mate's line after the cleanup: states / tricks / gestures identical to before. Committed on
main with ONLY the nate pop work: animation/playback (pool), animation/input/src/gesture.cpp (1/127), main.cpp's pad recorder /
--spawn-yaw / --animated-board-trace / take-off root order / F8 replay hunks (staged as HEAD + those hunks), script_input.hpp `pad`
command, trick_feed.hpp current(), tools/recomp_trace_mod, the README "Pad recording" / "F8 replay" / "Comparison aids" paragraphs,
TRICK_PARITY's Nate pop row and this handoff's Nate pop items (32, 33, 35 test build, 41, 43, 44). Everything else in the tree
(living world, session marker, pause submenus, skate.Park, camera look stick, replay editor, assets / viewer / CAS changes and their
HANDOFF items) stays uncommitted as it was. private/gesture-test-assets (junctions) is no longer needed: remove with cmd /c rmdir.
PLAYTEST LAYOUT (user, 2026-10-31: "so its just got a folder called game_data in it and a run.bat and a run_with_living_world then
everything else is hidden away"): build-dist/Skate3Native-playtest now holds only game_data\ (the recomp data folder's contents:
installations\<id>\...; also accepts game_data\data\installations\... and the flat maps\ layouts; HOW_TO_ADD_GAME_DATA.txt inside),
run.bat, run_with_living_world.bat (--living-world) and _internal\ (exe, VC runtime DLLs, private\, work\, recomp-mod\, recordings\,
README.txt / README-NATEPOP.txt, natepop-example.txt, launch.bat, run_natepop_recording.bat (--pad-record into _internal\recordings),
run_observatory.bat). launch.bat cds into _internal (the exe reads private\ / work\ relative to the working folder; the CAS rebuild's
find_up still reaches the dev checkout), passes the game data as absolute paths and --f8-replay natepop-example.txt, and sets the
hidden flag on _internal (a zip does not keep it). The old play*.bat are in the scratchpad (playtest_old_launchers). _internal exe =
build-marker fbc8b4acde8258017024c171fca1ae78 (the post-cleanup build). Verified hidden, launched from another folder: run.bat finds
game_data, F8 at 153 -> PhysicsAir 668 (script tick 515); run_with_living_world.bat brings up pedestrians / AI skaters from
game_data's banks; with an empty game_data run.bat prints the setup message; startup log lines identical to the old layout (the
COLOUR_GRADE miscload.big line is pre-existing). Zip: python tools/make_playtest_zip.py (new, uncommitted; leaves out game_data
except the how-to, _internal\recordings and the pipeline cache) -> build-dist/Skate3Native-playtest.zip; not built (user removed the
zips); the scratchpad make_natepop.py is obsolete (it reads the old play.bat).
More TEMPORARY code: playback.cpp SKATE3_PLAY_TRACE (PLAY lines + describe_transitions), SKATE3_SKIP_ANIM / SKIP_NTH; main.cpp
HOOK_TARGET line and align / reckoning fields in --animated-board-trace.
(45) 2026-10-31 SPEED GLITCH (CANNONBALL / AIR-MOUNT HAND-BACK) vs TU3 (Claude side session; user: "it works", "Commit it").
COMMITTED on main: FIX A / C / D (main.cpp hunks staged as HEAD + those hunks, compile-checked against a clean HEAD export with
build-marker's cl command), skeleton_root.hpp, the trace-mod watches, the README paragraph and this item. NOT COMMITTED: FIX B
(the marker return), because it sits on the uncommitted session-marker feature (session_marker.hpp, research/SESSION_MARKER.md,
main.cpp's marker block and --marker-test / --marker-preset); it stays in the working tree with that feature.
User: the marker return matters only for the backwards-facing variant (it needs the spawn immunity); the real port bug is the
wheels clipping through the world after the hand-back ("a snowboard almost") instead of rolling on.
TU3 RECORDINGS (recomp + TU3Trace): tu3-20261031-122303 (removed from Mods/TU3Trace/recordings by the user after analysis) and
tu3-20261031-131529 (copy in the side session's scratchpad speed/). F7 attempts land 15.9 / 25.7 / 43.5 m/s from a walk. The user's
technique: Go To Marker (placed off board) -> 702 x1 -> 100 x2 -> 500 standing -> walk -> X jump (501) -> RB -> Y in the air ->
retrieval 82D75D58 pulls the board in (6 ticks, up to 72 m/s) -> hold -> hand-back 501 -> 200. The first PhysicsAir tick is on the
COM trajectory (Enter from 501) and TargetPositionWithVelocity 82C04270 gives the deck the one-step velocity to the COM-trajectory
board target: that IS the glitch speed (47 m/s in the 43 m/s attempt) -> 200 x5 -> 100 riding at 43 m/s.
TRACE MOD: new default-ini watches (tools/recomp_trace_mod/tu3_trace.cpp): wipeout requests (current state +12: reason bytes +20..,
value 6 +80, cooldown +192, contact frames +196, count +200, mode +208), Processed+400 deck velocity, +592 / +608 COM position /
velocity, +2736 landing angle, 2480 / 2484, PhysOut State +65 IsWipeout / +78 IsRunout. DLL md5 9718310e705b6fb13531878e157ee14e in
Mods/TU3Trace and build-dist/Skate3Native-playtest/_internal/recomp-mod/TU3Trace (old inis moved to the scratchpad). Mods/TU3Trace
replay.txt = the 43 m/s attempt from the marker press (122303 rows 2642..2965); the user's F8 run (131529 rows 4437..4761)
reproduced it (47.04 m/s hand-back, 43.2 riding).
FINDING 1 (spawn immunity, RECOVERED + measured): the bad-landing check 82D90D08 is the same in port and TU3 and fires in both
without a marker (131529 row 7776, Y dismount: requests 5 + 6, value 22.568 = speed into ground, IsWipeout 1 -> 300; port 5 + 6,
22.67). After an off-board marker return TU3 skips it: TeleportPlayerNow 82DB8998 sets the wipeout cooldown 0.4 s (82DB8DB4); only
check_ground 82D8FA34 / check_air 82D9040C consume it, so it stays 0.3667 through 500 / 501 and the hand-back tick still has 0.35 s.
FIX A (main.cpp, RECOVERED): Processed2468 bit 14 = Collision3477 (ProcessInput 82DB4C74..4C80; FillPhysOut 82C03438..3468 = wheel
count > 0 || trucks 3472 || deck 3475) was never published. PhysicsAir Update 82D348F8..3490C leaves the COM trajectory once it is
set (state timer > 0): without it every PhysicsAir tick after a mount re-aimed the board at the slow skater COM trajectory
(likely the user's "wheels clip through" in the playtest build). --host-any-contact restores the old word.
FIX B (main.cpp marker_step + research/SESSION_MARKER.md, RECOVERED by a research subagent, findings in the side session's
scratchpad speed/marker_teleport_findings.md, key addresses re-checked): the session marker stores 82591E30 (off board / State59:
effective skeleton root; on board: effective deck + 0.2 m re-headed along the velocity), the stance 82592B68 and isOnBoard; the
return runs AdjustSpawnPosition 82598428 (ray from +0.75 m, 500 m down, hit + 0.15 m), SpawnFootForwardStance and Actor::Teleport
825926F8 through the respawn reply route (respawn->reply / teleport_reply_pending -> 2468 bit 1 -> 702 -> 100 / 500). Scripted
replays drive the marker from the script's LB / D-pad; --marker-preset X,Y,Z,YAW places an off-board mark (HOST test placement).
VERIFIED: replay of the user's F8 run (TU3 rows 4438..4830, --spawn 308.462,73.087,-438.244 --spawn-yaw -167.46 --marker-preset
315.36,74.5,-410.27,-164.02): 702 at k 13 (TU3 14), 100 x2, 500 at 16 (17), jump 501 at 244 (244), hand-back 200 at 291 (291);
retrieval / hold within ~0.2-0.6 m and a few degrees of TU3; hand-back 59.0 m/s (TU3 47.0).
THE HAND-BACK (port vs TU3 after it; diagnosed with a TEMPORARY contact trace, since removed): the released board (LetGo
82D75440 at SetPhysicsState(200) 82DB85EC -> StopController 82D75EA0: group 7, SkateboardFriction; TU3 does the same and only
PhysicsGround Enter 82D37560 restores SetStandard) hit its own standing rider's legs (skater group 5, 192 kg summed animated
mass; native table row 7 0x279f1 lets 7 and 5 collide), lost ~45 m/s and flipped; TU3's rider is carried with the board
(Processed592 / 608, the physical COM publication: 0.53 m with the deck's 0.76 m on k 292, then -43 m/s; the deck loses ~1.4 m/s
per tick). Research subagent findings (side session scratchpad speed/handback_findings.md; IDA copy in scratchpad hb/):
FIX C (skeleton_root.hpp finish_known_air, RECOVERED): TU3 runs PreState 82DB6050 every tick after the selection and before the
state update (world update 8275EB10 stage order); it writes the current state's +24 board frame (82D2D860, or 82D34DA8 = the
same for 103 / 104 / 105 / 200 / 201 / 202 / 701 / 702) = deck position + deck velocity x Processed2604 into Skeleton16112 and
sets +16416 (82DB60A4..60C0), so UpdateRootTransforms 82BE0318 always roots the skater at the deck's predicted position.
finish_known_air's stored board (82BDE790..7A4) only feeds that tick's post-physics error (82BD80D8 / 82BD8194). The port
carried it into the next tick's root update: on the tick after a COM-trajectory tick (the hand-back, also every KnownAir exit)
the skater's drive targets sat ~1 m behind a 58 m/s board. --host-prestate restores the carry.
FIX D (main.cpp PhysicsAir Enter + the 501 exit root update, RECOVERED): PhysicsAir Enter sets Skeleton16417 (heading
re-initialisation) at 82D34560 only on its general branch (previous state not 100 / 103 / 201, not after a grind / 701:
82D34468..34488, r30); the first Update then runs only UpdateKnownAir 82BDE600, whose 82BDE7B8 takes the heading from the
Biped root x inverse reckoning (82BDE7C4..8F0). The port ran update_roots (82BE0318, animation-board heading) first when
leaving 501 and never set the flag at Enter. --host-mount-heading restores the old order.
RESULT (replay of the user's F8 run, TU3 131529 rows 4438..4830, --spawn 308.462,73.087,-438.244 --spawn-yaw -167.46
--marker-preset 315.36,74.5,-410.27,-164.02; scratchpad speed/f8z-*): states 100x13 702 100x2 500x228 501x47 200x5 100 = TU3's
(702 one tick early); hand-back speed k 292 47.0 m/s (TU3 45.6), k 296 46.0 (43.2), k 304 43.3 (41.6), k 330 41.6 (41.0), yaw
50 / 23 / -20 / -4 deg (TU3 47 / 25 / -11 / -2). The port's path is ~1.5-2 m to the side from the walk / hold (hold z ~0.6 m
off), so it rides past the obstacle TU3 hits at k 347. Remaining small differences: that walk / hold offset, the board's resting
spot after the off-board return (TU3's knock onto its edge at 500 entry is untraced), and the 82D91660 UpdateAirCollision
re-requests (both group 5, minor).
TEMPORARY hooks (SKATE3_COOLDOWN_AT, SKATE3_CONTACT_TRACE, SKATE3_STANDARD_AT_MOUNT) are removed; the replay trace is
byte-identical before / after the removal.
REGRESSION (build-marker, all four fixes, frozen copy scratchpad speed/viewer_reg2.exe; 37 scripts --advance-ticks 60 --hidden;
reg2_host = --host-any-contact --host-prestate --host-mount-heading, reg2_new = default; comparators speed/cmp37.py and
speed/outcomes37.py): all 74 runs exit 0 with 0 graph diagnostics. The host flags reproduce the pre-change logs byte for byte
(37 / 37 vs the first FIX A run's baseline). Default vs host: 11 logs identical up to SCRIPT_DONE, 26 differ numerically after
their first COM-trajectory / KnownAir tick (PreState); OUTCOMES (state transitions, sequences, landings, wipeouts, grinds,
SCRIPT_DONE phase) identical in 34 of 37: surface_water's water-wipeout teleport ends at 275 (was 272), trick_tour one transition
1 tick earlier (702 -> 701), and wallride no longer bails at 688 (item 44's side effect): its 673 re-take-off is now 200 -> 201 ->
lands 694 and the script ends riding (RidingIdle.Bumped). Not packaged by this session (another session repackaged the playtest
exe at 15:48, after these changes were in the tree; the user reported "it works").
2026-11-01 OPEN, SPREAD EAGLE VARIANT (user: "all of the speedglitches work par the one that spread eagle ... tighter timing"):
Spread Eagle = hold the right stick down in the off-board air (OffboardBodyTweakBlend, channel AirBodyTweak). TU3 attempts
(sprint: A + RB, X + RB jump, RS down ~+11..+30, Y at +33, D-pad with Y): 131529 rows 6418 / 6645 / 6867 -> 31.5 / 33.1 / 34.3
m/s, 182128 eight more (16-31). Replay of 6645 (scratchpad speed/se_6563.txt; --spawn 297.074,73.088,-471.477 --spawn-yaw
-157.53 --marker-preset 315.36,74.5,-410.27,-164.02; TU3 base row 6563): same states / ticks to the hand-back (501 at k 82, 200
at k 129), retrieval identical, but hand-back 13.5 m/s (TU3 33.1) and riding 8.5 (34.4). Y shifted -3..+3 ticks: 6-12 m/s
(never TU3's), so not a knife edge. RULED OUT: the body tweak itself (research subagent, scratchpad
speed/bodytweak_findings.md: Begin 82BBACC0 / Update 82BBACE0 / End 82BBB418, gates, filter, channel settings and
EndChannelPrematurely 82D1D720 all match the port; NaN-only differences); zeroing the right stick barely changes the port's hold.
FOUND SO FAR: the walk matches TU3 within 0.03-0.09 m to the sprint release (A up at k 72, RB held); the port's skater then
surges (animation-COM horizontal 11.4-12.1 m/s vs TU3 COM 9.7-9.8 for ~6 ticks, +0.2 m), the air drifts to 0.38 m off, and
during the hold the board sits ~0.2 m further along -z relative to the COM, so the hand-back placement jump is 0.22 m (TU3
0.53 m). The non-spread sprint attempt 7081 (RS up) also runs low in the port (hand-back 17.7 vs 22.0, riding 14.8 vs 21.2),
so the sprint family as a whole is weak; the standing / backwards family matches. NEXT: the off-board sprint -> run (A released,
RB held) -> jump-from-run locomotion against TU3 (Biped controller clip speeds / cadence / the FromRun launch), compared on the
PHYSICAL COM (TU3 recordings from 2026-10-31 14:34 on carry pcom / root / board_8384; the port's POS trace prints the root-placed
animation COM, not the physical one). The 182128 replay (attempt 39100) diverges on the walk (the port jumps 20 ticks early and
bails), so use 131529 or new runs from the same marker.
2026-11-01 later (same side session, user: "Do this task here"). New diagnostics (kept, behind existing flags): --pos-trace now
also prints the PHYSICAL COM and its velocity (the publication Processed592 / 608 maps to); --animated-board-trace prints
COM_PLACEMENT (the PhysicsAir COM-path board target Z / yaw / position, the trajectory point and the root yaw). Findings, 6645
replay (port POS log tick = k - 14; the port's deck column runs one tick ahead of TU3's): (1) the physical skater matches TU3
(walk, jump launch 7.95 / 4.11 vs 7.89 / 3.95 m/s, air) apart from a constant ~0.37 m offset picked up at k 43-46 (a 3-tick
stall) and k 70-80 (TU3 accelerates at k 69-72, the port surges later and harder, to 12.2 m/s at k 77); (2) the hand-back target
heading matches (port 41.9 / -162.1 / -171.0 deg vs TU3 Processed+0x20 target Z 39.8 / -164.0 / -175.7 for F8 / 6645 / 7081)
and so does the target relative to the COM-path point; (3) the hold starts identical (board - physical COM within 0.04 m on
k 120-123) but from k 124 the port's held board drifts up to 0.21 m less far along +z relative to the body (k 126-127) — only with
the spread eagle (7081's hold matches within 0.05-0.08 m); (4) on the hand-back tick the released board (group 7) flying from the
hand to under the feet collides with skater bodies 23-25 (parts 16-18, one leg) and loses half its velocity (24.6 -> 13.0 m/s;
7081 22 -> 17.7); the F8 backwards hand-back has no skater contact (48 m/s kept). TU3 also releases the board and the native
table lets group 7 hit the legs (row 7 0x279f1), and TU3 disables leg collision in the air only in KnownAir 82D35D60..35E10
(parts 15-17 / 19-21, count 2, already ported) besides plants / Boneless / grinds / 502 Update 82D44A10; SetUpNormalCollision
82BE70D8 enables parts whose counters (Skeleton+8132+4i) are 0. So TU3's legs are simply not in the board's path: the root cause
is the spread-eagle hold drift (the hand pose during the BSGrab mount while the AirBodyTweak channel fades). The body tweak
code is TU3-exact (subagent, scratchpad speed/bodytweak_findings.md); unverified leads there: ChannelBlend::Eval 82B965D8
requires the base Eval result before pushing the channel blend (the port pushes on the channel's own result), and the frozen
channel's clip attributes overriding the mount's for 0.3 s. Y-timing sweep -3..+3: port 6-12 m/s. NEXT: compare the hand /
arm pose during k 121-128 — needs TU3 part positions (e.g. a TU3Trace watch on the held hand part or the hand-drive target) or a
full read of 82B965D8 and the attribute merge; separately the k 70-80 sprint-release surge in the Biped controller.
2026-11-01 evening (same side session; two new TU3 runs of the 6645 replay as F8 from standing at the user's marker, 313.11 /
74.0 / -410.15: recordings tu3-20261101-181313 (starts 1847 / 2197 / 2554 / 3162 / 3510 / 3857) and -184704 (1450 / 2105 / 2554);
port: se_6563.txt with --marker-preset 313.11,74.54,-410.14,-161.1, other args as above; port script tick = POS tick + 14 =
update-time tick (ANIMATED_BOARD / COM_PLACEMENT / AIR_BOARD / ANIM) + 15). (1) TU3 IS NOT DETERMINISTIC HERE: identical F8
input gives group A (22.6 at the hand-back, the board then hits the skater and rides at 9.2) or group B (30.0 kept); physical
skater / board identical to 5 mm until the Y press, only the animation differs (sprint release k 64-80, skel_board_zy), and the
group follows what ran before the attempt (after the user's manual 27.9 m/s attempt every replay was B). The port's animation
timing matches TU3 tick for tick (Run_Flat 57, Sprint 73, air / mount clip changes); its pose values sit between A and B.
(2) CORRECTIONS: TU3 com_x/y/z (Processed592) of row t+1 = end of tick t (as comcmp.py) - pairing it with row t fakes a
one-tick COM lead; TU3 pcom (Skeleton16144) is a different point ~0.08 m below Processed592 in every state; the port's
"physical COM" is the Processed592 publication. With the right pairing the port's root - COM matches TU3 B within ~1 cm through
the run, air and mount, and the hand-back target matches (board - COM in the skater frame 0.37 vs 0.38 forward). (3) THE GAP IS
THE HELD BOARD DURING THE MOUNT (script 122-128, BR_AIR_INTO_MOUNT_BSGRAB, hook target = root x the animated board part, no
fast-blend error, board trails the hook target by 0.25-0.7 m in both): new TU3Trace watches target_px/py/pz (Processed+48..56,
the animated board target position) show TU3's TARGET swinging further back / right and dipping more (skater frame, run
184704 vs port: t124 forward -0.31 vs -0.17, right -0.38 vs -0.49; target Z.y -0.56 vs -0.46, yaw +5 deg), so TU3's board is
0.02 m behind the COM on the last 501 tick (port 0.19 m ahead) and the hand-back jump is 0.39 m (30 m/s) vs 0.17 m (17.2 m/s,
then 22 riding). Y-timing sweep at this spot: shift 0 = 22 riding, -3..-1 / +1..+3 = 2-9 riding (TU3 manual attempts 15-47).
(4) THE PORT'S AirBodyTweak CHANNEL (SKATE3_CHANNEL_TRACE): the jump starts the tweak centred (OB_DoAirBodyTweak = RB held,
intentions.cpp held(28)||held(30)); RB is released at script 91 and the stick only reads at 92, so the one inactive tick
EndChannelPrematurely's the into channel (0.3 s, hold); the stick-down cannot revive it (StartTransition refuses a blending-out
channel), it expires ~108, then the cycle (NB_CYC) is created at 0.5 s blend-in, frozen at time 0.065 by the release at 114
and fades (weight 0.43 / 0.39 / 0.28 / 0.17 at 122 / 124 / 126 / 128, min(fade-in, fade-out)). TU3's TimeLeftInChannel 82D1D5F8
returns 0.0 for a missing channel like the port, and ChannelBlend::Eval 82B965D8 = base Eval, channel Eval (enabled && weight >
0), push 828CC210 only when both produced a pose - same as the port bar the base check. Experiments: stick from 91 (no gap) ->
full-weight channel, pull-in ends 1 m lower than TU3 (so TU3 also drops the into channel); no cycle re-creation
(SKATE3_TWEAK_NO_RECREATE) -> mount target 0.4-0.5 m higher than TU3 (so TU3 has a cycle contribution of that size); no stick
(se_nors.txt) likewise. So the mechanism is present in both; the port's mount board bone dips less than either TU3 group
(Z.y t124 -0.46 vs A -0.52 / B -0.56). NEXT: the frozen NB_CYC pose (blend-space axes bodytweakx/y at the freeze, clip time,
the cycle's creation tick) and the mount clip's board bone under a fading channel - a TU3Trace watch on the AirBodyTweak
channel (ChannelAnimatable = context +28, channel map +24, 82D1D5F8 walks it) would settle the creation tick / weight / time.
TU3 body positions: the 160-byte array at physical skeleton +28 -> +0 is NOT positions (constants); watches removed.
TEMPORARY (env-gated, remove when done): animation/playback/src/playback.cpp SKATE3_CHANNEL_TRACE (MotionChannels::advance),
animation/host/src/motion/offboard.cpp SKATE3_TWEAK_NO_RECREATE. Kept diagnostics behind existing flags (tools/deck_viewer/
main.cpp): --pos-trace prints the root position / yaw; --animated-board-trace prints AIR_BOARD (BipedAir hook target /
effective / Z) and COM_PLACEMENT's root position and board part. Scratchpad (session 1c81fb59) speed/: se_runs.py,
se_diverge.py, se_rel.py, se_root.py, se_target.py, sweep_y.sh, n_*.log.
2026-11-01 later still: GESTURES. User video (retail vs port, standing D-pad gestures): the port's arms "flail". TU3Trace now
logs the 24 physical parts the game renders (render pose job 82DB95E8 param+640 <- 82DB6AB4..6AC0 = Player vtable slot 31
82DB1670 (Skeleton, Player+1884) +8016, 64 B per part, position row +48 -> watches partNN_x/y/z = Skeleton +8064 +64*i; part 0
board, 1 head, 2 neck, 3-6 / 7-10 arms (3 / 7 hands), 11-14 spine, 15-18 / 19-22 legs, 23 pelvis). Gesture session recording
tu3-20261101-192030 (rows 1132.. replayed tick for tick by the port: ges_1132.txt, --spawn 308.685,73.247,-438.955 --spawn-yaw
-64.35; port POS tick = row - 1131; SKATE3_PARTS_TRACE prints the port's physical record / live parts). CAUSE: the port had no
Create-A-Skater record, so CharacterGesture used GestureSet::Reset's {0,1,2,3} (AIRGUITAR / AIRPLANE / BOXING / BRUCE_LEE);
the user's TU3 skater (record +8220..+8232) is {18,7,12,10} = up HIGHPUMP, down DUNNO, left FONZ_EH, right BICEPFLEX. With
those (TEMPORARY env SKATE3_GESTURES=18,7,12,10 in tools/deck_viewer/main.cpp) the hands track TU3 (hand height mean |d| 0.08
m, best at 0 / +1 tick; peaks 1.04 both); left: TU3 sometimes changes pose within one tick where the port blends 0.2 s
(e.g. t643, t677). CharacterGesture Update 82BAA320 checked instruction by instruction against gesture.cpp (subagent): start /
fallback / stage machine identical. SPREAD EAGLE with the gestures: the mount target now matches TU3 within 1-5 cm (t122-128)
and the hand-back target too (0.405 vs 0.394 forward), but the held board turns forward earlier (t128 +0.136 vs TU3 -0.019,
hook + hand drives 300 / 18000 both present) and the hand-back step hits something (needed 23.3 m/s, got 14.3; again at t133;
rides at 8.2). NEXT: a TU3 F8 run with the part watches (hands / legs during the mount and the hand-back) - the mod in both
folders has them; then the held-board dynamics and the leg contact.
TU3 F8 run with parts: tu3-20261101-193629 (attempts 1408 / 1646 / ... from riding, marker (315.419, 74.245, -413.343)
yaw -160.27; port: --spawn 291.687,73.088,-472.599 --spawn-yaw -157.44 --marker-preset 315.419,74.545,-413.343,-160.27,
SKATE3_GESTURES=18,7,12,10; compare speed/se_parts.py, TU3 parts same row). Hands match TU3 within 2-7 cm to t125; from t126
the port's hand 7 swings forward (0.38-0.44 m ahead of the COM vs TU3 0.07-0.15) and drags the board. Port cause: DUNNO (D-pad
down at t121) starts on BOTH hands with OffBoard311 = 0, the catch's HoldSkateboard sets Controller448 = 1 that tick, so on
t+1 select_hands 82BAB258 returns 2 (off-board rule: filtered 6/7 && !*(P+32)+321 -> *(P+72)+311 ? LEFT : BOTH) and the
hand mismatch ends the gesture; D-pad left at t126 then starts FONZ_EH on LEFT. TU3's arms look as if DUNNO stays on both hands
(hand 7 held back). Subagent (listing): select_hands reads the LIVE PhysOut P = *(Player+1800) blocks (311 at *(P+72)+311,
FillPhysOut 82D76D20 via Update5_ProcessOutput 82DB6EC0; the gate byte 321 is *(P+32)+321 = Processed2480 bit 12
HippyJumping, NOT OffBoard321), filtered state *(*(P+64)), busy hands MG iface +3160 / +3164; frame order SimUpdate1
82859E70: 82763E00 x2, UpdateAnimation1 (gesture), UpdateAnimation2, physics 82763EE0 x2, UpdateAnimation3. TU3's trace has
2480 bit 15 (311) set from row 122 and bit 12 clear, so by the listing TU3 should flip too - unresolved. Experiments: no
D-pad in the mount -> far worse (hand 3 stays 0.4 m high); D-pad one tick later -> worse. Mod now also logs gesture_id /
gesture_on / gesture_down (MG iface +3300 / +3304 / +3305, 8258FB30) and busy_hand0/1 - NOT RUN.
STOPPED 2026-11-01 (user: dropping this; a friend's Skate 3 physics work will be integrated instead, it reportedly gets the
spread eagle right and fixes other bugs). All TEMPORARY env hooks from this item were removed (playback.cpp
SKATE3_CHANNEL_TRACE, offboard.cpp SKATE3_TWEAK_NO_RECREATE, gesture.cpp GESTURE_HANDS, main.cpp SKATE3_GESTURES /
SKATE3_PARTS_TRACE); kept: --pos-trace root, --animated-board-trace AIR_BOARD and COM_PLACEMENT root / board part, the
TU3Trace watches (target_p*, part00..23, gesture_*, busy_hand*). Player-facing finding worth keeping: the port's D-pad
gestures only match TU3 with the skater's own gesture set (Create-A-Skater gesture slots); without a saved record the port
uses {0,1,2,3} and the arms "flail". TU3Trace's replay.txt is still the spread-eagle attempt.
(42) 2026-10-30 OFF-BOARD RIGHT-STICK CAMERA (Claude side session, uncommitted; user "when off board make it so i can move my camera like
i can in retail ... use game references ... no mistakes"). From the TU3 listing + IDA copy research/private/tu3/symbols/sk83_tu3-camera.i64
+ retail data only (no Rust for anything new); full chain with addresses in research/CAMERA.md "Look stick", viewer README Off-board
"Look stick off the board". Pad dead zone 0.25 (8296D5F8) -> OB_LookAtX / Y intents (8259C260) -> graph attributes -> Processed2704 /
2708 -> PhysOutSkeleton 552 / 556 (82DB75CC) -> Subject+576 (82DF76DC..773C, invert X / Y = profile bytes 193 / 192, both 0 in a new
profile at 824FFB64 / 68). Readers: orbit compass 82DF4100 (heading 6; dead zone 0.3, full stick 180 deg/s, smoothing 0.9 / 0.95;
the existing port already matched instruction for instruction, SinCos vs Sin/Cos bit-identical in its range), FreeCamManager 82E084A0
(NEW: camera/freecam ElevationOffset 30 / ElevationSpeed 2; pitch added to Rig+360 at 82DFF73C; yaw never read), blend types 17..19
(no retail shot uses them). offboard_ground has OptionUseFreeCamStick + compass 6, bl_chase neither (orbit resets, pitch eases out).
Code: include/skate3/camera_compass.hpp (update_free_cam, orbit comments), include/skate3/camera_rig.hpp (CameraSubject::look,
free-cam settings), src/camera_rig.cpp (profile read, FreeCam step, elevation offset, blend 17..19, describe fields),
tools/deck_viewer/main.cpp (camera_look from out.offboard, s.look, --camera-invert-x / -y), tests/camera_rig_tests.cpp (TU3 values).
Build build-marker Release skate3_deck_viewer clean (/W4 /WX); CTest camera_rig_retail_profile + respawn_camera_vs_rust pass.
Scripted hidden run (`0 hold Y 6`, `120 right 1 0 60`, `240 right 0 1 60`, `390 right -0.5 0 60`, --camera-trace 1): every value
matches the hand-worked TU3 numbers (delta -0.005236 first tick, pitch 1.000 / 1.967 deg, 26.08 deg after 1 s, stick up = camera
rises and looks down). Hidden screenshots (--frames 240; 5 frames only shows the loading screen): stick right turns the view right,
stick up raises the camera and it eases back level after release. Remount with the stick held: the graph drops OB_LookAt at the mount,
the orbit coasts, bl_chase resets it, the pitch eases out (4.75 deg at the bl_chase switch, 0.08 deg 2 s later). 37 scripts (baseline
= the pre-change build-marker exe, 18:02 build): 37 identical, 0 differing. The new exe also contains item (41)'s PadRecorder edit.
Not checked in play. PACKAGED (user: "Package it"): the build-dist playtest exe is already this build (item 41's session copied the
19:02 build-marker exe at 19:44; md5 identical, no viewer source is newer); playtest README.txt gained a right-stick bullet; no zip (the
user removed the zips). Do NOT rerun package_playtest.ps1 as written: it copies build-vulkan-debug's exe, which is older (12:08) and
would drop this camera + item 41. Packaged exe run hidden from its own folder (look_right script, --camera-trace 1, 299 ticks): camera,
deck and body trace identical to the build-marker run; screenshot at tick 299 shows the raised camera.
(45) 2026-10-31 LIVING WORLD BUGS: COLOURS, POP-IN / POP-OUT (Claude side session, uncommitted; user went through bugs:
"red and blue ... completly wrong" with an RPCS3 screenshot, "same on the cars", "cars kinda just pop in and out same with peds").
Found in TU3 (research/LIVING_WORLD.md Runtime "Port" > "Colours and fade" and the AI line-end bullet): (1) the clothing /
paint colours are per-spawn draws from the livingworld_models colour lists (Num_Colors1 / 2, Pedestrian::InitModels 82E34EB8,
Vehicle::InitModels 82C3CB30) fed to livingworld_stamp_defaultPS / vehicle_defaultPS i_colorize_red / blue, which replace a
texel with G^2 < 0.001225 by R^2 red + B^2 blue (translated shader bundle ucode); (2) living-world models fade by camera
distance (cLivingWorldPresEntity::Update 827C1188, tLWOpacityDistance: pedestrians 45 -> 55 m, vehicles 65 -> 75 m); (3) AI
skaters join another line within 4 m at a line's end (AdvanceAndBranch 8246D3C0 -> FindNewPath 8246C7F8, ai_skater
...0DA11691 = 4 m) instead of vanishing; (4) the Free Play sliders default to 1.0 = 10 bars (sub_824FAB90; the port started
at 5 = half the population). Car dead ends were not the cause: 0 of 26 University roads end in a one-way dead end.
Files: tools/livingworld/extract_living_world.py (model colours / opacity / category per entity) + pack_population.py
(S3CENSUS2 `model` lines; private/livingworld/University.json and .s3census regenerated, census keys byte-identical; an exe
from before today rejects S3CENSUS2, the new loader reads both), living_world.hpp (ModelLook, Census::look), living_world_system.hpp
(Look per slot, dress() at spawn, opacity in pose(), join_line(), Settings 10/10), main.cpp living-world trace line (+ line
joins, at a line end), viewer debug_viewer.{hpp,cpp} (look slot per bundle, set_extra_actor_look, FrameParams::actor_looks),
renderer vk_renderer.{hpp,cpp} (ShadowUniform + 128 look slots, stride 512 -> 8192), visual_map.hpp (flags colorize bit 9,
slot bits 16..23), map.frag (colourise + HOST 4x4 dither for opacity), assets freeskate_options.hpp (defaults 10) and
tests/rendering/freeskate_options_tests.cpp (now checks the defaults and steps down / up from 10).
HOST: the colour / line choice random stream, the fade distance to the root + 1 m (TU3 GetBoundsCenter), dither instead of
the transparent technique (opacity 0 hides the instance; a partly faded one casts a full shadow), PickBestPath (nearest
aligned free line with >= 2 s left, not ending at the same place; 0.5 s pose ease), holding the last node when no line is near.
Built build-vulkan-debug Release (/W4 /WX clean, 12:44). Verified hidden (session scratchpad lw/shots): a tourist in a dark
green patterned shirt and grey-blue shorts (was red / blue), a minivan painted orange-tan with pedestrians in ordinary colours
at Daly Estates, a far pedestrian dithered at about half opacity; 14 pedestrians at tick 1 (sliders 10; was 7); a 2000-tick
run: 3 AI line joins, 0 skaters stuck at a line end, AI 3 -> 2 -> 3 only by the 120 m unspawn. From the line data: 1376 of
1411 line ends have a line to join, median gap 0.58 m, heading change 4 deg. Playtest folder NOT updated (its exe and census
must change together). Nothing committed.
(45, continued) AUDIT of the living world against the TU3 notes (same session, after the fixes above; code changed after the
12:44 build, rebuild pending): FIXED (a) the pedestrian census rings / centre shift were blended by clamp(km/h / 80), TU3 blends
between the circles' own speeds clamp((km/h - 45) / 35) (826B7D60); (b) vehicles used the pedestrian centre (up to 20 m ahead),
their circles have shift 0 (centre = the skater); (c) ambient AI unspawn is 3D (8245D520) and node 0 within 5 m of the player is
rejected (8245C018); (d) AI skaters fade in over 1 s at spawn (Actor ctor 82590DC0 +0x74C = 0, UpdateSkaterOpacity 82594488;
body only, the shared board bundle stays opaque, HOST). OPEN, not changed: whether Vehicle::UpdateAcceleration's 0.2 step is per
call (vehicles update in 30 / 10 / 3 Hz execution groups) or per 60 Hz frame as ported (decompile unclear); vehicle spawn
sampling (TU3: a point in the annulus with a road within 10 m and 15 m from the SuperRoad ends; port: a uniform road, no end
margin); the AI path skater_mask filter (ambient profiles may use 249 of 508 University paths, INFERRED link, not packed);
how the stored colours reach i_colorize_* (only their storage is traced: +1168 / +1184, unchanged).
(45, checks) 37 scripts --hidden, living world off, the 12:44 exe against the 11:13 build-marker exe (copied to the session
scratchpad first; the same md5 as the playtest exe): all 74 runs exit 0, 37 compared, 0 differing (ignoring timing lines and the
SHUTDOWN presented= frame count). Rebuilt build-vulkan-debug Release 12:57 with the audit fixes (/W4 /WX clean; only
living_world_system.hpp changed since 12:44, inactive without --living-world): a 1800-tick University run keeps 3 AI skaters with
3 line joins and 0 at a line end; Daly Estates 10 vehicles at tick 1, 6 at tick 603 (driven past 110 m), palette paint. CTest
freeskate_options_authored_ui passes. Not played by a person; playtest folder untouched; nothing committed.
(45, packaged; user "Update playtest") build-dist/Skate3Native-playtest/_internal: skate3_deck_viewer.exe = build-vulkan-debug Release
12:57 (md5 8d755315...; the previous exe was build-marker 11:13 fbc8b4ac..., and no other viewer source changed between them), private/
livingworld/University.s3census = S3CENSUS2 (dd8fd248...; s3aipath / s3rain already current), README.txt living-world bullet (game
colours, distance fade, AI carry on, sliders start full). Old exe / census / README backed up in this session's scratchpad
(lw/playtest-backup). The 850 MB 31-10-2026--11-48.zip in the playtest folder was NOT rebuilt or touched: it holds the old exe.
Verified: the packaged exe run hidden from _internal with the launch.bat arguments + --living-world at Daly Estates (1200 frames):
exit 0, 13 pedestrians / 10 vehicles / 1 AI at tick 1, a green muscle car in palette paint; traffic thins to 4 vehicles by tick 601
as cars drive past 110 m while the player stands still (the vehicle spawn sampling item above).
(46) 2026-10-31 LIVING WORLD PATHING + POPS (Claude, same side session, uncommitted; user: "your living world pathing is sooo broken
... people pop in and out ... look deeply for the gamedata ... the map actually has like pathing data for the peds and cars ... when
they just like dissapear random especially the skaters"). Research (Sonnet helper on an IDB copy; key rules re-checked in the
decompiles) in the session notes lw-pathing-research.md / -ped-rules.md / -passages.md; summary in research/LIVING_WORLD.md
"Pops and jumps traced", "Pedestrian navmesh" and the Data table rows (corrected: the 2026-10-30 "no navmesh" was wrong).
FOUND + FIXED: (1) cars jumped 100-127 m at road joins (Roads::exits offered roads pinned at the far end of the next road);
(2) cars skipped the 13-17 m intersection crossings: the 4 University passages (curve p0 = in-road end, p1 = out-road start,
words[0] / [2] = in / out pin) are packed (S3RAIN2 `passage`, max speed = `value`) and driven, with TU3's unlit-intersection stop
(approval speed 0.1 m/s; HOST constant-deceleration profile); (3) University ships a NavPower navmesh (arena 0x00EB0027, 105 tiles,
18,147 polygons, class = A* cost 1/10/15): tools/livingworld/navmesh_data.py (decoder) -> pack_population.py -> <map>.s3navmesh
(S3NAVM01); tools/deck_viewer/living_world_nav.hpp (point location, mesh raycast, A*, funnel); pedestrians spawn snapped to it and
walk NoRoadWander targets exactly (40 m / 90 deg x5, 10 m / 270 deg x9, 3 m; snap 0.65 m, clear mesh raycast, class <= 1, arrival
2 m), HOST steering / idles / U-turn; the RAIN sidewalk code is dead in TU3 for census peds; (4) AI skaters only leave by the 120 m
unspawn (TU3 has no skater draw-distance cull: UpdateEntityLOD 827E1D60), now measured from the camera like TU3. Diagnostics
SKATE3_LW_DIAG drive=1 / follow=drive / events=1 (visible pops, vehicle jumps, steps off the mesh, pedestrian tracks).
Files: living_world.hpp (Roads: S3RAIN2 passages, exits fix), living_world_nav.hpp (new), living_world_system.hpp (nav walking,
passages, stop, AI origin, diagnostics, set_ray_probe / set_navmesh), main.cpp living-world block (loads <map>.s3navmesh, sets the
navmesh + collision ray, trace text), tools/livingworld/navmesh_data.py (new), pack_population.py, private/livingworld/
University.{s3rain (S3RAIN2), navmesh.json, s3navmesh}, research/LIVING_WORLD.md, deck viewer README.
Verified hidden (scratchpad lw/shots): 0 vehicle jumps over 42-46 road changes (campus and SW roundabout spawns); pedestrians over
3600-4800 ticks: 43-52 paths, 0-1 failures, 0 steps off the mesh, tracks plotted over the mesh stay on walkable polygons and round
obstacles (bugs found on the way: wrong portal at polygon corners, clamping onto corners, 44 inside-out tiny polygons from float
sums). Build build-vulkan-debug Release clean (/W4 /WX). NOT DONE: the playtest is not updated (an exe built now also carries
another session's in-progress skeleton_root.hpp / main.cpp change from 15:06; the new exe needs the new s3rain + s3navmesh, the
old exe rejects S3RAIN2); the 37-script run was not repeated (only living-world code changed since the 12:44 run, plus the other
session's change); fps not measured cleanly (other sessions were building); not played by a person. Nothing committed.
(46, packaged; user "Package it", told it carries another session's 15:06 skeleton_root.hpp / main.cpp change) build-dist/
Skate3Native-playtest/_internal: skate3_deck_viewer.exe = build-vulkan-debug Release 15:15 (md5 8837077f...; no source newer),
private/livingworld/University.s3rain (S3RAIN2), University.s3navmesh (new, md5 77336870...), census / aipath unchanged; README
living-world bullet (game walking paths, junctions). Previous exe / s3rain / census / README in this session's scratchpad
lw/playtest-backup-2. The 31-10-2026--11-48.zip is untouched (old exe). Verified: the packaged exe run hidden from _internal with
the launch.bat arguments + --living-world (6000 frames): navmesh 18147 polygons loaded, 15 pedestrians, 28 paths, 0 failures,
0 steps off the mesh, AI line joins, clean shutdown. Seen in the capture: two pedestrians walking through each other (no
pedestrian-pedestrian avoidance in the port; TU3 avoids; deterministic targets can stack walkers on one path) - next item.
(47) 2026-10-31 PEDESTRIANS GIVE WAY TO EACH OTHER (Claude, same side session, uncommitted; user "Yes, do it" after seeing two
pedestrians walk through each other). TU3: Pedestrian::EvaluateNavModifiers 82E37518 -> GeneralNavModifier (82E2D3F8 ResolveSituation
82E2D4E0, ResolveRulesOfTheRoad 82E2D7B8, HandleBurdened_Avoid 82E2DDB8, HandleBurdened_Oncoming 82E2DFB8) over the pedestrians
within 4 m: crossing predicted paths -> one stops; head-on / near miss -> re-target 3 m at 51 deg. Port in living_world_system.hpp
give_way / turn_aside / separate (+ HOST following gap, walking round standers, separation); research/LIVING_WORLD.md "Pedestrians
giving way to each other" lists what is RECOVERED / INFERRED / HOST. Diagnostic no_give_way=1. Built build-vulkan-debug Release
clean. Verified hidden (University spawn, events=1): overlapping pedestrian pairs 6,981 pair-updates without -> 0 with; 0 path
failures; capture shows the two formerly overlapping walkers 2 m apart. Playtest NOT updated with this (it has the 15:15 build).
Nothing committed.
(47, packaged; user "Package it") build-dist/Skate3Native-playtest/_internal/skate3_deck_viewer.exe = build-vulkan-debug Release 15:44
(md5 e0426eb3...; the only source change since the 15:15 packaged build is living_world_system.hpp), README bullet (pedestrians give
way to each other); the living-world data files were already current. Previous exe / README in this session's scratchpad
lw/playtest-backup-3. Verified: the packaged exe run hidden from _internal with the launch.bat arguments + --living-world (8000
frames): navmesh loaded, 15 pedestrians, 30 paths, 0 failures, 0 overlapping pairs, 0 steps off the mesh, clean shutdown. The
31-10-2026--11-48.zip is still the old exe.
(48) 2026-10-31 BAILS vs TU3 (Claude side session, uncommitted; user: bails "look to be using skate 2 bails" and "the camera [is]
wrong when bailing"; asked, the user named the body while falling, lying / getting up and when it bails, not the reset; code
only, no TU3 recordings). Research with addresses: research/BAILS.md (three research subagents on own IDA copies under
research/private/tu3/symbols/bails/; their notes in the session scratchpad bails/*_findings.md). FINDINGS: TU3 has two bail
states only, WipeoutGround 300 (vtable 82327280) and Teleporting 702; 300 always ends in 702 -> TeleportPlayerNow (no physical
get-up, no ragdoll -> animation blend); no animated trick bail (EnableAnimTrickWipeOuts 82BC3F68 returns 0); the runout is the
only animated bail (Dismount.Ground.Runout -> 500s). Compared line by line and MATCHING the port: the requests (82D8F9E0,
82D8F918, 82D90358, 82D8FEE8, 82D90D08, 82D90AB8, 82D909B0, 82D907B0; layout offsets checked against the db.big schema,
e.g. [62] 5 m/s stairs / [63] 11.2 ground), IsWipeout 82DB9100 / IsRunout 82DB9188, Update 82D3B9C8 order, profiles 82D3C3F8,
drive weights ([87] 0.0075 / [88] 0.1, TimeToRemoveDrives 1.5), collision modes 82D3EC08 / 82D911A8, Fill 82D3EEE8 (hips
angles incl. +pi, 82D3F128), ManageRecovery 82D3EAE0 / 82D3E980 (A / X ends a bail once settled or after 1.6 s; auto 3.5 s +
2.5 s settled + 0.5 s), 702, runouts (a current-build runout case stays on foot). A --wipeout-trace of a 9 m drop shows the
TU3 weight schedule (contact at once, collision weight 1 in 9 ticks, over at 1.2 s). FIXED (marked `==== bails ====`):
(1) CAMERA: src/camera_rig.cpp choose() now runs the Low graph's first state WipeOut (IsWipingOut = State59): Freefall ->
`wipeout` (in 0.1), body tweaks -> wipeout_cannonball / judokick / swandive / torpedo, SlowMo -> wipeout_slowmo (HOST false:
no HoM bone scorer); main.cpp camera_tick publishes it in every REF category with the effective skeleton root as the subject
while State59 (82DF80D8), the latched tweak (Animation148), Air452 / the predicted impact during 300 (new CameraSubject
fixed_in_air / compass_look_target, fed to update_follow), and the HOST >2 m camera reset skips the deck <-> wipeout-root
switch tick. Result: a bail pulls the camera to 3.4 m / 35 deg on the COM instead of the 1.8 m board chase on the flying
deck. `--host-wipeout-camera`. (2) LEFT STICK: State+83 (Wipeout300 Fill 82D3EF84, FootPlant Fill 626 || 627 82D7112C;
graph_skater.hpp publication, plants.hpp Publication::state_83) gates the PlayerUI remap (82898B80..8BE0) in
graph_skater.cpp, so WipeoutControlX / Y are camera-relative in a bail (and the stick in a foot plant). `--host-state83`.
VERIFIED: build-marker Release skate3_deck_viewer clean (other sessions' tree edits included; frozen copies: scratchpad
bails/base/viewer_base.exe = md5 e0426eb3 the packaged exe, bails/new/viewer_new.exe); CTest camera_rig_retail_profile,
respawn_camera_vs_rust, wipeout_rust_tests / stock_settings / vs_rust, plants_vs_rust 6/6; 37 scripts --hidden: new
defaults, host flags and the baseline all exit 0 with 0 diagnostics and are identical up to SCRIPT_DONE (no script uses the
left stick in a bail; camera lines print only with --camera-trace); hidden --camera-trace / --record runs of a 9 m drop
(WipeOut.Freefall from the bail tick, 2.0 -> 3.4 m, 5 -> 35 deg, bl_chase after the teleport) and of the manual bail chord
(LT+RT+LS+RS) in the air with the left stick held (hips paths differ with / without --host-state83); A during a settled
bail resets 3 ticks later (tick 203 vs the automatic 331). PACKAGED (user asked, 2026-10-31 ~17:55):
build-dist/Skate3Native-playtest/_internal/skate3_deck_viewer.exe = bails/new/viewer_new.exe (md5 5ce6b205; build-marker,
tree as of ~16:55, so it also carries the 16:40 pause-submenu edits); the previous exe (md5 e0426eb3) is in the session
scratchpad bails/playtest-backup/; _internal/README.txt has a bails bullet. Smoke test: the packaged exe run hidden from
_internal with the launcher arguments + --living-world on the 9 m drop: WipeOut.Freefall, teleport, 0 diagnostics, clean
shutdown. No zip rebuilt. NOT verified in play. OPEN (BAILS.md section 7): if the falling / lying body still looks "Skate 2", the
cause is below the matching 300 logic (soft-drive rows, joint enforcement, ragdoll masses / limits: checked only against
Rust); broken-bone slow-mo gate 8275F558; Subject+689 shake 1; runout-time off-board launch pre-submit; air-frames > 300 /
T reset bypass 702; ProcessAnimAttributes 82BDA0D0 bit table for the wipeout attributes. Scratch bail scripts (drop,
air_request, runout1) are in the session scratchpad bails/, not the repo.
(49) 2026-10-31 THE SKATER HITS PEDESTRIANS (Claude, living-world side session, uncommitted; user: "i cant collide with peds bro").
TU3 (IDB copy): each pedestrian has a group 11 skater collision assembly (cLWPedestrianCollision::InitCollisionBodies 82E268C8,
built 82E26640): main body capsule r 0.2 / length 1.15 / 10 kg + two arm capsules r 0.08 / 0.4 / 20 kg (livingworld_models
"pedestrians" tLWCollisionCapsuleParams, LWPedestrianModel::Create 82E26430), velocity-driven to the pose every frame (82E0DE60);
the native group table pairs 11 with the board and skater groups, and the skater's response is the ordinary skeleton feedback
(Wipeout_GroundSkeletonMaxContact 8.5, air 3.5, displacement 0.4; below that the graph's Bumped / B_BUMP). PORT (marked
`==== living world ====` / `==== skater contact ====`): DeckLab::set_external_capsules + SolvedContacts external_* + external_touches
(include/skate3/deck_lab.hpp, src/deck_lab.cpp: dynamic bodies of their mass in the board / skater pair solve, after the world id);
wipeout_owner.hpp observe_contacts reports them as group 11 with their velocity and mass; living_world_system.hpp skater_collision()
(Hips aimed at Neck, Arm -> ForeArm: INFERRED), touched() (knockdown, replaces the 0.6 m test when a skater assembly exists), a HOST
walk-round for a stopped skater, diagnostics no_avoid=1 / ped_toward=D; main.cpp passes the capsules within 5 m each frame and the
touches back; data: extract_living_world.py skater_collision_main / _arm, pack_population.py S3CENSUS3 `collision` lines
(private/livingworld/University.json + .s3census regenerated: only the new fields / lines differ). research/LIVING_WORLD.md "The
skater hitting pedestrians" has RECOVERED / INFERRED / HOST. VERIFIED: build-vulkan-debug Release clean; 37 scripts --hidden, living
world off, against the 17:49 playtest exe (bails build; only CAS / menu files changed since besides these): identical apart from the
presented-frame count, 74 runs exit 0; hidden `--script-input push_straight --record` (scratchpad lw/push_straight.txt) with
ped_ahead=4;no_avoid=1;events=1: 4.7 m/s board hit -> she falls, skater slowed to 2.9 m/s and deflected; 8.1 m/s body hit -> she falls,
skater plays RidingIdle.Bumped (under 8.5, no bail); rolling into her lying on the ground tips the board (wipeout 16). ped_toward=6:
walkers pass a stopped skater at 1.5..1.9 m, no bail. Frames: scratchpad lw/shots/hit2-keep. NOT played by a person; NOT packaged
(the user was running the playtest); no AI skater / vehicle collision yet (vehicles: group 8 -> wipeout reason 7, not in the solve).
(49, packaged 2026-11-01; user "pack it into the playtest now ... note weve changed some stuff for the create a character") The
13:11 playtest exe (build-cas, md5 71ccf560, the CAS bug pass) already contained item 49's code but the playtest still had the
S3CENSUS2 census, so its pedestrians had no capsules AND the 0.6 m fallback knockdown was off. Fixed: react() keeps the 0.6 m test for
a pedestrian whose model has no capsules. Rebuilt in build-cas (same configuration as the playtest exe: SKATE3_GAME_DATA_DIR set),
current tree with the CAS changes: build-dist/Skate3Native-playtest/_internal/skate3_deck_viewer.exe = build-cas Release 13:46
(md5 e0ae7d11); _internal/private/livingworld/University.s3census = the S3CENSUS3 file (29 collision lines); README.txt living-world
bullet (solid pedestrians, bump / bail, cars and AI skaters still pass through). Previous exe / README / census in this session's
scratchpad lw/playtest-backup-4. Verified from _internal with the launcher arguments + --living-world, hidden: the push_straight
--record test with ped_ahead=4;no_avoid=1 (board contact at 4.7 m/s, knockdown by capsule contact, skater rode on) and a plain
3000-frame run, both clean shutdowns. No zip rebuilt; nothing committed.


Startup presentation increment (2026-10-31): `viewer/src/startup_preview.cpp` now follows the verified retail post-press path through `intro_movie` (FE state `0x18`, `movies/intro_movie_english_ntsc.vp6`) and `CoachFrank` (FE state `0x0A`, authored state `9`). It waits for the press-start APT outro callback, honors each movie record's interrupt time, and waits for Coach Frank's authored outro before reporting the next native stage. Release target `skate3_startup_viewer` builds successfully in `build-vulkan-debug`. The app deliberately stops at the team-name keyboard boundary; it does not fabricate a profile, team, logo, save or gameplay transition.

## Board-sales/save trace checkpoint (2026-10-31)

A read-only scan of literal references in the supplied TU3 mapped image found `totalBoardSales` at `0x821CB1A4`, `BoardSales` at `0x821CC804`, `TotalBoardSales` at `0x821CC8C4`, `GetBoardSalesReward` at `0x82221374`, and `boardSales` at `0x8230CA08`. Routine `0x8273D398` looks up the `BoardSales` key from a data record and converts its value to an integer. This is consistent with a per-challenge reward/input field, but does not identify the running career total. `totalBoardSales` is referenced by a field-building helper at `0x827352A0`, called from `0x825F2608` and `0x826EEF80`; this is frontend-facing evidence only. The `boardSales` reference is in another frontend routine. This trace establishes neither a cumulative-total mutation nor its save field; the literal-address scan found no reference to `TotalBoardSales`.

The partial IDB labels `0x825528C8` as `Sk8::Challenge::Sk8ChallengeSystem::SaveData`; its body uses challenge serialization and a dynamic-hull restore buffer, then delegates data from a member at `+0x1A4` through helper `0x8255C6A0`. The IDB labels `0x82552650` as `GameLoad`; its body appears to be the matching challenge-system lifecycle path. Neither recovered body connects the board-sales field to persistent career progress. Keep this parsed field, frontend total display and actual career total separate until a mutation-to-serializer path is traced. Native traces are in ignored `private/finger-research/`.

Next: trace the cumulative sales mutation and its owning progression/profile object into the actual save/load serializer; then verify initialization and earned rewards. Do not treat UI strings or challenge `BoardSales` rewards as the persisted total. Function labels come from the supplied partial IDB and are not independently authenticated; see `research/PARTIAL_DEBUG_SYMBOLS.md`. Interpret these as raw-body traces with provisional symbol names.
## Progression runtime boundary (2026-10-31)

`CareerProgression::complete` is defined in `missions/src/progression.cpp`, but source search found no production caller. The deck viewer constructs `MissionHost` at `tools/deck_viewer/main.cpp:549`, restores `Session::career_progress` at line 551, and copies a snapshot back through the local `CareerCheckpoint` destructor at lines 553-555. This preserves the snapshot across in-process viewer rebuilds only. Persisting the current snapshot would save the catalog startup activations, not earned challenge progress, because no live completion event currently calls `complete`. Wire an authoritative completion owner first; then persist the resulting host snapshot. Board-sales remains a separate unresolved field and is not part of this snapshot.
## Exact team-name keyboard handoff (2026-10-31)

The raw handler at `0x82704DD8` supplies the missing team-name keyboard setup: prompt strings are resolved, `FrontEndState_Keyboard::SetData` at `0x826397D8` receives accept callback `0x82705470`, cancel callback `0x82705528`, mask `1`, and maximum length `0x10`; FE state `0x2E` is then pushed. On the next event, the handler waits until keyboard state `0x2E` is absent and completion flag `0x83083BF1` is set before transitioning to handler `0x82704F30`. That handler pushes FE state `0x3F`; after it leaves the stack, `0x82704FD8` advances into FE state `0x43` and player setup. This confirms the event/callback order and gives the PC adapter a 16-unit native limit, while byte-versus-character counting and exact authored state indices remain unresolved. The partial IDB symbol names are provisional; see `research/PARTIAL_DEBUG_SYMBOLS.md`.
## Authored logo state token (2026-10-31)

The fresh owned-asset decode of `TeamSkater_Selection/team_management` exposes the authored `team_management::SetState()` stream. Its ActionScript constants include `mScreenMode`, `State_NewCareerLogos`, `ShowTeamLogos`, and `UpdateVisibleTeamLogos`. This confirms that `State_NewCareerLogos` is an authored string state token, distinct from native FE stack state `0x3F`; do not pass `0x3F` as an APT screen-state integer. The exact call argument/control flow still needs extraction before wiring, and logo list callbacks/assets remain required for a functional selection screen.
## Correction: logo mode is an input mode (2026-10-31)

Correction from the complete nested AS2 decode: `SetState()` handles the authored string `State_NewCareerLogos`, while native state `0x3F` tracks the surrounding FE stack. The viewer should call the original movie with the string token. The `challenge_team_logos/brands` data collection supplies nine exact 64-bit logo IDs; callbacks and image bindings remain the next integration work.
## Native logo callback data contract (2026-10-31)

The partial IDB labels `0x825C3C48` as the TeamManagement `SelectLogo` binding. Its body reads the APT logo index and boolean argument, then calls helper `0x826524B8`. That helper resolves the selected 64-bit logo ID from the team-logo list and writes it to the team/progression record through `0x827CAF48`; the true/new-career branch also calls `0x827CB598` and pops the FE state. This provides the native selection/persistence contract once the original logo IDs and `mScreenMode` entry value are wired. Function names remain provisional under the partial-IDB warning.

Play Skate 3 route trace (2026-11-01): first-team callback `826513E8` sends StateMessage `0x8F`. A native filter at `82704A40` handles it by setting `this+0x25`; it does not itself enter gameplay. The owning class and flag consumer remain unresolved. Skater editor/CAS implementation is deferred for the user’s friend to plug in.

The flag consumer is boot-flow handler `82704FD8`: on event 1 it transitions to `827051A0`. That handler initializes progression state and pushes FE state `0x18`; the route beyond that state is still unverified.

Audio feedback 2026-11-02: User reports Ollie/flip landing distorted and dark-catch flick-out inaudible. Priority is now Ollie landing first. Removed unity substitution for Contacts13 impact and Contacts3 touchdowns; zero owner gain must stay zero. User explicitly wants NORMAL game gain 1.0 from now on and will control loudness in Windows. PauseMenuOptions/host defaults and VIEW_STARTUP.cmd now use 1.0; all subsequent playtests must pass --audio-volume 1.0. Dark-catch remains unresolved; do not claim cloth B PCM proves the flick-out cue audible.

Ollie takeoff pitch follow-up (2026-11-02): User says pop is high-pitched/quieter and wants exact retail audio. Found FrontendSound::render updated the Splice elapsed clock but never refreshed v.step after the initial begin, so record.pitch_base/random and owner pitch were ignored by the resampler for the whole voice. Corrected sustained steps to member pitch * record/owner factor, and immediate start to member * owner pitch. Reference: skate-audio/src/splice/mod.rs begin/step, TU3 82976360. Normal game volume 1.0 remains required. Broader parity remains open: takeoff roll layer 1111 and owner eEQ/environment routing still need implementation; do not describe the entire Ollie sound as exact yet.

Pitch correction built as work/audio-focus-build/tools/deck_viewer/Release/skate3_deck_viewer_olliepitch.exe. Full-volume hidden Ollie route passed: pop sample1099 owner pitch0.980957 now affects resampling, nonzero65566/peak2654 (prior peak2858); wheel peaks<=3891; muted Contacts13 remains zero; graph diagnostics0, validation0. No listen claim. Source/default master gain1.0 compiled into this build.

Dark-catch catch voice guard (2026-11-02): RECOVERED retail IDA confirms `PlayFootCatch` owns one active contact voice per mode and returns while that slot is live. C++ `CollisionAudioOutput::update_foot_taps` now mirrors this with a per-mode remaining-duration guard, preventing deck-box contact chatter from layering repeated catch taps. Retail `UpdateParams` calls `CheckForFootCatches` before `CheckForFootScrapes`; existing dark-latch update order is therefore correct and intentionally unchanged. Soft catch selector IDs/count mapping were verified against retail; no sample variants or gains were altered. Release `skate3_deck_viewer` rebuilt successfully and is open from `work/audio-focus-build/tools/deck_viewer/Release` for user listening. User validation pending; headless IDA evidence from Sol specialist is in `C:/Users/frdri/Documents/Codex/2026-11-01/rwe/work/sol-darkcatch-ida/`. No commit/push.

### Catch rustle event-isolation update (2026-11-02)
User located the unwanted rustle at the catch transition. Retail IDA confirms Contacts `PlayFootCatch` owns three live Splice slots (Contacts `+0x64..+0x6C`), initialized silent then updated per frame: output 8 controls dry gain, output 1 pitch, output 0 azimuth, and output 21 controls the global environment send. The native Contacts path currently renders the whole event as a static one-shot, so it cannot reproduce those live controls. Keep event 1165's authored layers intact until an isolated capture identifies the audible source.

Added labeled one-shot diagnostic stems to `viewer/src/audio_capture.hpp`; `CollisionAudioOutput::render_contacts_voice` now labels capture tracks as `<event>/<id>` (e.g. `foot_board_tap/1165`). This only changes opt-in capture output (`SKATE3_AUDIO_CAPTURE`), not playback. Built candidate at `work/audio-focus-build/tools/deck_viewer/Release/capture-test/skate3_deck_viewer.exe` using a separate intermediate folder because the standard Release object was locked. Next: capture a reproducible dark catch and compare `foot_board_tap/1165`, `darkcatch/30`, and cloth-A stems; then implement the recovered live Contact voice/send route or correct the responsible voice based on evidence.

Catch-rustle cross-trick follow-up (2026-11-02): User clarifies the rustle is most audible when catching the board upside down in a dark catch, but is also present on other flip tricks. This elevates the shared Contacts foot-board tap texture as the leading source: normal taps 1115/1118 and dark soft variants contain delayed sample group 530-535 (RECOVERED in the prior retail bank audit); the dark and normal catch routes therefore share audible material. A fresh frame-paced kickflip → darkcatch → dark-to-light replay was captured with diagnostic-only splits. `work/audio-focus-build/tools/deck_viewer/Release/catch-rustle-separated.wav.tracks.txt` identifies `aems_flip_primary`, `aems_cloth`, and individual `foot_board_tap/<id>` stems; log `catch-rustle-separated.log` confirms normal 1115 before catch, dark 1160 at catch, and normal 1118 after flick. Replay exited 0, clean shutdown, validation 0. These splits are evidence for the event route only; the subjective rustle is not yet conclusively attributed. Do not remove sample group 530-535 or lower gains by guess. Highest-confidence remaining parity gap is that retail catch Splice slots update gain/pitch/azimuth/environment-send live per frame, while the native Contacts tap is a fixed rendered one-shot; see `catch-owner-retail.txt` in the shared Sol analysis directory. Next: compare the isolated contact stems against retail recording and implement the recovered live update path once the exact culprit is confirmed.

Correction to the preceding cross-trick note: in the captured dark-catch frame the selected tap is 1160 (not 1165), while 1162 is rejected as a busy mode-0 catch slot. Retail 1160 has no 530-535 layer; that group is confirmed on ordinary 1115 and post-flick 1118. Thus 530-535 cannot by itself explain the rustle heard at the dark-catch frame. Keep 1160's other layers, AEMS primary30 and clothA30 as distinct candidates until the stems are compared to the recording. The line in the prior note calling a shared 530-535 path the leading source is downgraded to provisional/incorrect for the reproduced dark-catch frame.

Raw member-selection follow-up (2026-11-02): Added `SPLC_MEMBERS` diagnostic logging and reran the same hidden replay (`catch-rustle-selected.log`, clean exit, validation 0). The exact selected members were: normal tap 1115 = 552 + 535; dark-catch tap 1160 = 547 + 101 + 517; post-flick tap 1118 = 552 + 535 + 101. This proves the dark catch's audible event can contain short 547/517 transients, while ordinary trick taps can contain the longer 535 friction member. It does not prove which matches the user's perceived rustle. Retail tap groups choose one member each with authored gains, delays and chances; preserve those records. AEMS clothA30 and Class_Flips30 also post at the dark-catch state transition. New attribution target: compare the isolated 535, 547 and 517 components plus cloth/flip voices to the supplied retail recording; correct the live Contacts Splice controls once attribution is established. Remember AEMS stem WAV timestamps are not yet reliably aligned to the one-shot timeline (audio worker block capture omits underrun gaps); don't use their apparent waveform timing as evidence.

Live catch playback fix (2026-11-02): Refactored `FrontendSound` to expose persistent `SplicePlayback`; existing fixed one-shot `render()` now uses the same playback state machine. Foot-board taps now select bank members once at post, start at zero gain, receive Contacts output 8 gain / output 1 pitch / output 0 azimuth updates each owner frame, and render progressively through a continuous 5.1 Contacts stream. The per-mode busy guard now checks `SplicePlayback::alive()`. Bus 1 taps share streaming IIR history and keep filtering across audio blocks; tap/scuff updates are serialized with the audio worker. Contacts output 21 is read and carried in playback params/logging, but there is still no native global environment-send network, so its audible wet return is not implemented. This is a targeted parity correction, not a claim that the catch route is fully exact. Built Release `work/audio-focus-build/tools/deck_viewer/Release/skate3_deck_viewer.exe`; headless `work/audio-darkcatch-flickout-kickflip.txt --f8-test-at 5 --audio-volume 1.0` log `catch-live-final.log` exited 0, dark catch posted1160, normal taps1115/1118 posted, contacts_foot_catch capture peak2662 with no PCM rail samples, clean shutdown and Vulkan validation0. Latest candidate is open with the replay configured for user listening. Environment send and AEMS cloth/flip voices remain pending parity review.

Audio descent-rustle timing correction (2026-11-02): The live Contacts tap path started new Splice voices after that frame's owner-update pass. Newly posted tap voices stayed at zero gain for one physics frame (~16.7 ms), suppressing their short onset click while delayed friction members (notably sample 535 in 1115/1118) arrived after gain rose. Added the retail-order same-frame `voice.update(owner_params, frame_dt)` immediately after starting each tap; retained the zero-gain initial post and authored layers. Built a separate `Release/capture-test2/skate3_deck_viewer.exe` so the open standard Release build was not overwritten. Headless frame-paced replay `work/audio-darkcatch-flickout-kickflip.txt --f8-test-at 5 --audio-volume 1.0` exited 0 with validation_messages=0 and clean shutdown; verified 1115 selected 552+535, dark 1160 selected 547+101+517, post-flick 1118 selected 552+535+101; Contacts capture has separate `contacts_foot_catch` stem. Started this candidate visibly for the user's listen test (F8 starts the replay). The fix targets the fall rustle by restoring the tap onset; it does not close the separate retail shared eEQ bus routing/environment-send gaps, and the user must confirm by ear.

Cloth rustle correction IN PROGRESS (2026-11-02): user still hears cloth during flips after same-frame tap fix. Retail TU3 CheckForTricks824CC590/CheckForTricksDone824CC680 confirm cloth A while primary valid and B secondary28 at primary-invalid transition, so event suppression/moving B to landing is unsupported. RECOVERED shared EQ0 resolve codes0/10 and collection42DDFA3F5011BAB4 in work/sol-darkcatch-ida evidence. Working source now executes retiring AEMS class programs until authored destructor completion instead of immediately killing all players; fixes cloth B bail-release and stale secondary-ID cache. Shared bus0 integration is being added across cloth and verified Contacts users. These edits have NOT been built or tested yet; currently open capture-test2 executable remains the earlier same-frame-tap build. No parity claim, commit or push.

Cloth rustle implementation/test checkpoint (2026-11-02, supersedes IN PROGRESS above): Implemented `shared_eq_bus0.hpp`: one persistent six-channel output sums cloth A/B and verified Contacts pop, wheel-touchdown and EQ0 grind-contact PCM before DCl0/PI20/PI20. Loads collection42DDFA3F5011BAB4 and full retail fields from user's db.big; code0 resolves existing preset, create-enabled Contacts/code10 reroll at most once per recovered alternating-half clear. main.cpp calls begin_audio_frame(lab.timestep()) once before event posting. Cloth is no longer also summed into the old stereo output; current stereo panner is mapped to FL/FR on the shared bus. AEMS retiring class memories now execute authored destructor programs until completion; cloth B releases on bail and caches secondary IDs including -1. No blanket cloth suppression. Build: Visual Studio18 MSBuild skate3_deck_viewer.vcxproj /p:Configuration=Release /p:Platform=x64 /p:BuildProjectReferences=false /p:OutDir=[audio-focus-build/tools/deck_viewer/Release/capture-test2/] /p:IntDir=skate3_deck_viewer.dir/AudioCapture4/ /p:TargetName=skate3_deck_viewer_cloth, exit0 (existing shared-intermediate warnings). Executable: `work/audio-focus-build/tools/deck_viewer/Release/capture-test2/skate3_deck_viewer_cloth.exe`. Replayed board-v4 + University with --physical-skater --no-vsync --audio-volume1.0 --f8-test-at5: darkcatch-flickout-kickflip and darkcatch-darkland both exit0, clean shutdown, validation_messages0. First log cloth-eq.log verifies shared bus enabled1, pop/wheel preset resolves, taps1160 and1118, clothB28. Separate EQ bus capture peak15955/32768, zero rail samples. Darkland log verifies dark_land_posts1 and dark_end_scrapes1. Candidate visibly open, exec session65064; F8 plays the kickflip replay. User listening still REQUIRED: event/capture checks do not prove the perceived rustle is corrected. PROVISIONAL: local RNG rather than title-wide RandomImpl; PI20 numerical equivalence not hardware verified; existing stereo cloth panner, environment sends, other unimplemented EQ routes remain. Git status/branch/HEAD commands denied by filesystem sandbox in this turn; no commit/push.
