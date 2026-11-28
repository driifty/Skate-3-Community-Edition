# Community Edition session notes

Working notes of the session that owns the Community Edition clone. Newest state first; the older sections below are kept
as the record.

## Handover (2026-11-24, from the work session that built demo files)

For the session that takes this clone over. Read `AGENTS.md`, `PROJECT_MEMORY.md`, `HANDOFF.md` first, as CLAUDE.md says.

- **State.** One branch, `main`. The fork's GitHub `main` is at 63a1d85f (pushed 2026-11-24 by the Community Edition main
  session): it holds cae6024 (determinism test), 8b346519 (demo files: record, play, verify, render) and this handover.
  Pushing needs the user's word, per batch; before a push check the outgoing commits for the online key's contents, the user's e-mail and profile paths
  (counts only; the key is never in the repo: the build points `-DSKATE3_ONLINE_KEY_DIR` at `skate 3 cpp\private\online`).
- **The test folder** `.TESTING BUILDS\Skate 3 Community Edition` holds build 812428 = 8b346519's game (refresh with
  `python tools\make_test_folder.py --skip-launcher-build`, only while its game and the launcher are closed). ctest 220 / 220.
- **Demo files: what the user asked for and has.** F9 records (new process), `skate 3.exe clip.s3demo` plays,
  `-demo-verify` checks, `-demo-play --render WxH -fps N -o FILE clip.s3demo` renders. docs/DEMOS.md, research/DEMO_FILES.md.
  The user has not played with it by hand yet: everything was checked in hidden runs (the checkpoint below lists them).
- **Open, in the order I would take them:**
  1. (Done 2026-11-24 evening: sound in a rendered video, see the checkpoint below.)
  2. A demo cannot hold pedestrians, traffic, called pros, online players or challenges yet: the streets are empty while
     one records. A state track would also let a demo of another build be watched.
  3. Another PC: the same exe on a different CPU has not been tried, and "verified" across PCs is the point of the feature.
  4. A demos page in the launcher (`launcher/`), file association for `.s3demo`.
  5. Older: the user's "clean up driftys workflow" was never explained (ask what he means before touching anything);
     the old C++ `tools/controller_config` is still in the tree though the launcher has the controllers page.
- **Rules the user set here** (also in "Rules that apply here" at the end of this file): do not retune the night look of
  the skater unasked ("looks pretty good leave it at that"); judge and show a look at the map's normal spawn with the game's
  camera and his own skater; no playtest zips; never convert retail data; read-only on `..\skate 3 cpp`; hidden runs
  `--hidden --mute-audio` on scratch copies of saves, one at a time; never edit sources while a build runs; subagents on
  Sonnet; keep going without asking unless something is really his call.
- **Test scripts.** The scratchpad of this session goes away with it. Copies are in the shared notes folder,
  `side-session-notes\local_381e03af-...\community-edition-demo-scripts\` (README there: what each does and which paths to
  point at a new scratch folder). Nothing below needs them.

### How to build and test (everything needed is here)

Build (PowerShell; cmake is not on PATH: `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\
CommonExtensions\Microsoft\CMake\CMake\bin`; the tree is already configured, with `-DSKATE3_ONLINE_KEY_DIR` pointing at
`..\skate 3 cpp\private\online`):

```
cmake --build --preset game [--target skate3_deck_viewer]     # the dev viewer: build\game\tools\deck_viewer\Release\skate3_deck_viewer.exe
ctest --preset game [-R name]                                 # 220 tests
python tools\make_test_folder.py --skip-launcher-build        # the players' exe (preset playtest) into .TESTING BUILDS\Skate 3 Community Edition
```

- `tools/deck_viewer/main.cpp` is one 19 000-line file and takes about 10 minutes to compile; a header of `assets/` or
  `viewer/` rebuilds much more. Run builds in the background and never edit a source while one runs (mixed layouts crashed
  the exe once). `/W4 /WX`: a local that hides another (C4456) is an error.
- ctest `long_paths_runtime_opens` rejects plain `std::filesystem` / Win32 file calls in runtime sources: use `skate3::io`.
- Edit scripts: Bash heredocs mangle backslashes here; write a Python script with the Write tool and run it. Most sources
  are CRLF, `main.cpp`, `debug_viewer.cpp` and the newer docs are LF: match the file's own line ends.

A hidden run of the dev viewer (never a window, never sound, never the user's pad or save; one at a time):

```
skate3_deck_viewer.exe retail University.skate --physical-skater --hidden --mute-audio --no-controller --physics-mode easy
    --profile-dir <scratch>\profile --career-progress-save <scratch>\career.s3host
    [--frames N] [--screenshot <scratch>\shot.png] [--saved-skater] [--script-input FILE [--script-realtime | --script-live]]
```

- Working folder: the repository root (its `local\` is git-ignored) or a scratch folder. A hidden run is capped at 30 frames
  a second (`SKATE3_HIDDEN_UNCAPPED=1` lifts it).
- `<scratch>\profile`: empty for the default skater, or a COPY of a save for `--saved-skater`: the user's Community Edition
  save is `.TESTING BUILDS\Skate 3 Community Edition\gamedata\profile`; his own skater (goofy, trucks / wheels 0.3, slouch,
  gestures 18 7 12 10) is in `..\skate 3 cpp\build-dist\Skate3-playtest\gamedata\profile`. Never the originals. Test with
  his own: the default skater passed where his did not.
- The players' exe the same way: `"skate 3.exe" --hidden --mute-audio --no-controller --menu-open 0 --profile-dir ...
  --career-progress-save ... --config <a scratch copy of config.ini> ...` from the test folder; its output goes to the
  redirected stdout (else `gamedata\last_run.log`).
- Maps: `University.skate` at its own spawn is the standing test place. Custom maps: `maps\ExamplePlaza\ExamplePlaza.blend`
  (in the repo: every challenge type); the user's own 911 map is `.TESTING BUILDS\Skate 3 Community Edition\maps\911\911.blend`
  (read only). Input scripts: `research/demo/clip_long.txt` (pushes, flips, a manual, off the board through props, a bail),
  `clip_ride.txt` (on the board only), `start_midsession.txt` (session marker place + use).
- Looks (Graphics Overhaul, the skater at night): stills at the map's spawn with the game's camera, `--saved-skater` on a copy
  of his save, `--skater-bare-torso` for skin; research/modding/SUBSURFACE_SKIN.md has the settings used.

Demo files, by hand (docs/DEMOS.md has the players' spelling; these are the viewer's own arguments):

```
... --script-input research\demo\clip_long.txt --script-realtime --demo-record <F>.s3demo     # record a scripted run
... --script-input research\demo\clip_long.txt --script-realtime --frames 12000 --demo-start-at 400   # the F9 key at frame 400: new process, local\demos\
... --demo-verify <F>.s3demo                                   # exit 0 verified, 2 not ("DEMO differs from tick N")
... --demo-play <F>.s3demo --render 1280x720 --fps 60 --output <F>.mp4 [--quality N | --bitrate MBIT] [--encoder NAME] [--no-hud]
```

When a demo stops verifying: record the same script twice and compare the `t` rows' last field (two recordings that differ
with equal pads = something outside the tick runs on the clock); `--state-hash --pos-trace 1 --parts-trace --anim-trace` on
the recording and on the verify, then compare the lines of the ticks around the first difference; `SKATE3_DEMO_DUMP_TICK=N`
for the bodies' words. `skate3_video_writer_tests WxH FPS FRAMES OUT [ENCODER] [MBIT] [QUALITY]` tries an encoder alone;
`ffprobe` / `ffmpeg -lavfi psnr` (ffmpeg is installed on this PC) check a video.

### What the user decided (standing)

- Demo files record inputs and are re-run, with a per-tick checksum: "i want perfect playback ... inputs we can look
  "rerun" the clip and see if they were cheating"; he left the choice to me and said "Yes, build it". The render line he
  asked for, word for word: `skate 3.exe -demo-play --render 2160x1440 -fps 240 -o "some/output/folder/video.mp4" clip.s3demo`,
  "the render will just "run the game" slower". Mine, not his: F9 as the key, the new-process start, empty streets in a demo,
  quality 60 as the default, H.265 where H.264 refuses, no sound in the first version.
- "dont put the online key in the repo btw". Push only when he says so, each time.
- Graphics Overhaul: Subsurface Skin stays a toggle (on by default); the night look is approved as it is.
- Custom maps come straight from `.blend` files (no export step); mods are C++ in the exe with `config.ini` `[mods]`
  switches; the game reads the retail ISO / TU3 / DLC at run time and packs no converted files.
- Drifty's branches (`origin/mount-assist`, `origin/codex/mods-2026-11-22`) stay unmerged.

## Checkpoint 2026-11-24 (evening): demo files version 2 (work session for the main session)

Brief from the Community Edition main session (the user's answers): 1 sound in rendered videos; 2 every clip verifiable,
recorded instantly mid-session (no restart; "cheat checks need to happen on tricklining too"); 3 F9 start / stop, F10
the last 2 minutes (replay buffer), red dot + timer through the game's HUD movies, a notice when a buffer clip is saved
(rebinding F9 / F10 in the launcher: later); 5 the replay editor's code in a folder of its own (wait for the user's
answer); 4 the Replay Editor as the demo player (trim, export settings through TextEntryPopup, in-process render behind
a black screen, cancel). Commit each step locally on main, never push; refresh the test folder when a step is ready.

- Step 1, sound in videos: DONE (research/DEMO_FILES.md "Version 2"). Paced mixing in `AudioOut`, AAC in the video
  writer, the frame's sound mixed after the audio engine's frame update. In step within a tick at 60 and 240 frames a
  second; the demo still verifies while it renders.
- Step 2: census done (four Sonnet surveys, in the main session's notes folder `demo-v2-census\`). A whole-game snapshot
  saved into the file is weeks (no serializers, non-copyable owners, Lua states cannot be saved) and verifies less (the
  start comes from the file). Asked the main session (one question): re-run from the map's load + a presentation track
  for watching, instead. Re-run speed measured: ~340 ticks a second (5.7x real time), a good share of it the off-board
  world copy rebuilt (1.1 M triangles) whenever a prop moves. Common to both designs, started meanwhile: every live
  system running by ticks (props, the world copy, the living world, the marker), so the live game is reproducible.
- Done meanwhile (commits on main, not pushed): 2f28f991 the live game runs its world by ticks (props, the world copy, the
  living world: two live recordings with pedestrians on are identical, and verify on the same profile; the career progress
  is the open input: sign-up characters), `world_dmos` pinned in a demo; 47857b76 the recording marker (red dot + running
  time on the retail hudtimer movie, top right); 2c794ad2 `video::Writer::abandon` (a cancelled render leaves no file) and
  the device-path wrappers in `AudioOut` (an in-game render can take the game's sound off the speakers; ctest
  `audio_out_tests` with a stand-in for WinMM; NOT heard in a real game). ctest 221 / 221. The test folder holds fda74c81
  (sound in videos) as build 664744.
- Later the same evening: c462b86c the career's sign-up characters travel with a demo (`set lw_signups`: a demo recorded
  with the living world on the user's profile copy verifies on an EMPTY profile); a5b878ab the Render Video export settings
  (Game Settings movie host rows gain `activate` and `typed`; the file name through the text entry popup; ctest
  `demo_render_settings_tests`; driven once in a hidden run; its home, the Replay Editor's menu, is step 4). ctest 222 / 222.
  The test folder was refreshed with all of it (see the HANDOFF entry for the build id).
- Waiting on the main session's answer (snapshot vs re-run from the map's load); F9 / F10 depend on it. Step 5 (code
  layout) waits for the user's answer too. ce-bugs (another session) works in its own worktree `..\skate3-ce-bugs` and
  reaches this clone's main by a merge the main session runs: commit in small steps, keep the tree clean between them.
- Night: the main session relayed the user's answers: "Yes, switch" (re-run from the map's load + a presentation track,
  compact history, measure sizes and verify time; every map load a new history) and step 5 is a folder in the code ("the
  replay editor is gonna be basically overhauled ... you cant even keyframe properly"). Done: 2df0bc31 the history + instant
  F9 / F10 + `S3DEMO 2` (binary + LZMS), a3b94274 map travel verifies (`start_inspect`), 286d3e9e the sign-up-only living
  world. Measurements in research/DEMO_FILES.md ("History measured"). Test folder: build 300062 = 286d3e9e. Next: step 5,
  then step 4 (the presentation track goes with step 4: the editor is what plays it).
- Later that night: step 5 committed as 0480360a (the `replay/` folder, four libraries; ctest 222 / 222; a recording, F9 /
  F10 clips and the Replay Editor checked in hidden runs), step 4 as 8aed1e98 (the editor on a played demo, Render Video,
  the in-game render with trim / cameras / cover / cancel; checks in research/DEMO_FILES.md). Test hooks for hidden runs:
  `SKATE3_TEST_DEMO_RENDER=WxH,FPS,FROM,TO` (opens the settings at the editor and renders the FROM..TO part of the clip),
  `SKATE3_TEST_DEMO_RENDER_TRIPOD=1`, `SKATE3_TEST_RENDER_CANCEL_AT=N`. The test folder was NOT refreshed (its game and
  launcher were running): still 300062.
- Test scripts (this session's scratchpad `scripts\`): ce_demo.ps1 (now -Sound: no --mute-audio), ce_render.ps1,
  av_sync.py (VIDEO LOG: sound onsets against the landings' ticks, with SKATE3_DEMO_FRAME_TRACE lines for the picture).
  Hidden renders need `--audio-out null` for sound (a hidden run is muted otherwise).

## Checkpoint 2026-11-24 (later): demo files (.s3demo)

User: "you know demo files from source games how they can play them back and render them?" (wants perfect playback, and a
clip that can be re-run to see whether it was cheated), "Yes, test it", "Yes, build it", then the render command line
(`skate 3.exe -demo-play --render 2160x1440 -fps 240 -o "some/output/folder/video.mp4" clip.s3demo`: a slow PC just takes
longer).

- Everything is in research/DEMO_FILES.md (what was measured, what was built, what broke on the way, what is not done) and
  docs/DEMOS.md (for players). HANDOFF.md has the entry.
- LESSONS: (1) neither a teleport nor an in-process map reload is a clean start for a deterministic recording: only a new
  process is (animation state; the props' globals; the profile's saved props). (2) Anything that touches the physics must
  run per tick, not per rendered frame (the street props' census did not). (3) A frame read back from the GPU every frame
  wants `HOST_CACHED` memory (24 -> 173 frames a second at 2160x1440). (4) A fixed bitrate is the wrong default for a game
  picture: measure against a near-lossless copy (PSNR / SSIM by ffmpeg), use the encoders' quality mode. (5) Test with
  the user's REAL profile (a scratch copy of `skate 3 cpp\build-dist\Skate3-playtest\gamedata\profile`): the default skater
  and the test save both verified while his own did not (the skater record is an input; the off-board world copy came in
  by the clock). (6) "Two recordings of one script differ" with equal pads = something outside the tick is on the wall
  clock: look for workers / futures polled per frame. (7) The repo's own ctest `long_paths_runtime_opens` rejects plain
  std::filesystem / Win32 file calls in runtime sources: use skate3::io.
- Test scripts (scratchpad): `ce_demo.ps1` (-Record / -Script / -StartAt / -Verify / -Play / -Saved), `ce_render.ps1`
  (-Demo -Size -Fps -Extra; prints ffprobe's facts), `video_quality.sh TEST REF`, `first_log_difference.py`.
  `skate3_video_writer_tests WxH FPS FRAMES OUT [ENCODER] [MBIT] [QUALITY]` probes what an encoder takes.
- Pushed to the fork with 63a1d85f (2026-11-24).

## Checkpoint 2026-11-24: 911 map glass, Subsurface Skin (user away: "work for yourself")

User: "my 911 map ive set the transparency of the glass in the shader and its not doing in the game" and "look into a proper
skin shader for driftys graphics overhaul so the skater doesnt get rendered so weirdly add approx sub surface scattering ...
the cheap version that looks close add the subsurf as a toggle in driftys graphic options".

- Glass. The 911 map (`.TESTING BUILDS\Skate 3 Community Edition\maps\911\911.blend`, the user's file: read only) has `glass`
  = Principled, an image on Base Color, Alpha 0.127 unlinked, Render Method Blended. The exporter already wrote blend + the alpha
  in the material colour, but a blended surface's opacity is the albedo texel's alpha (map.frag) and the image was opaque: the
  value was dropped whenever a material had an image. Fix in `custom_map::visual_map`: a copy of the image with the material's
  Alpha folded into its alpha (shared per image + opacity); Alpha 0 materials (`TRANS COL`, collision helpers) are not drawn.
  Exporter: an image's alpha + Render Method Blended = blend (the skyline cards), Transmission Weight = see-through. Add-on
  0.3.1. New test `custom_map_material_tests`. Checked on the 911 map itself (hidden run at its spawn): the windows and the
  shards on the floor are see-through.
- Skin. research/modding/SUBSURFACE_SKIN.md has all of it. Graphics Overhaul 1.10.0: Renderer Settings > Subsurface Skin (on by
  default, key `subsurface_skin`), plus two fixes that are not behind the switch: the character programs' g_vLightDir follows
  the HDRI's sun (Dynamic Lighting + a sky with a sun), and lamp light on dynamic pixels is measured against the light that
  side really had (the skater was a silhouette under lamps). Before / after stills were taken with the user's own night
  settings on a scratch copy.
- Found on the way: two of the user's three `.exr` skies are PIZ compressed, which the reader did not support (retail sky
  shown, said so in the log). User: "Yes, add PIZ". Done the same day: assets/src/exr_piz.cpp, large `.exr` files shrunk while
  read (the 12k one), ctest `host_graphics_sky_files`, `skate3_sky_dump`; both real files match Blender's decode to float
  rounding and show in the game. research/modding/SKY_FILES.md.
- User after trying the first build: "the skater at night time still looks flat man, in good lighting its fine but at night
  it looks off". Second pass: `host_lamp_dynamic` (normal-map detail, lamp shadows on the skater himself, ground bounce, a
  highlight). research/modding/SUBSURFACE_SKIN.md "Night". Test near a lamp, not in the middle of the plaza: the University
  spawn's nearest lamp is 22 m away (`ce_skin.ps1 -Sx 292.5 -Sy 74.2 -Sz -410.5` is 4 m from one).
- User on those photos: "stop putting him good lighting, he should be where he normally spawns thats what looks off" and
  "take his shirt off i need to see his arms". Third pass (SUBSURFACE_SKIN.md "Night at a spawn point"): the night goes in
  before the tone curve on dynamic pixels, far lamps no longer wash the body, 2.5 x the night sky's light on characters.
  Test hook `--skater-bare-torso`. LESSON: judge the look where the player stands (the map's spawn, the game's camera, the
  user's own skater), not at a spot picked to look good; `ce_spawn_set.ps1` / `ce_photo.ps1` do that.
- Test scripts (scratchpad): `ce_skin.ps1` (-Variant retail|day|night -View front|back|side|face -Sss 0|1 -Rotation -Sky
  -Sx -Sy -Sz), `crop.py`, `sky_compare.py` (Blender side of the sky check), `make_piz_samples.py`.

## Checkpoint 2026-11-23 (night 6): living world from the ISO (user: "Yes, living world")

Done in code and checked: living_world_data.cpp (district files, local/cache/livingworld; skate3_living_world_data_check vs skate 3
cpp's private/livingworld: University / DownTown / Industrial exact through the loaders, the DLC worlds' AI paths exact),
peds / vehicles / --lw-test-ai built at run time (living_world_model, livingworld_recipe_model(category)), float16 RX2 positions,
typed material names + glass blend, ped parent fixups. tools/playtest_files.txt now lists NO files: the game folder's exe packs
no converted game data at all. ctest green (the check program first used std::filesystem::exists: long_paths_runtime_opens
caught it). User asked mid-way "how close are u to done i wanna test this shit": told them the folder (651737) was testable then.
The plan as written before the work:

Plan (two Sonnet surveys, reports summarised here):
- Peds (46) / vehicles (18): livingworld.big holds them in the marquee layout (recipe/livingworld/<name>.xml, recipe/vehicle/
  <name>.xml; content roots livingworld/ and vehicle/). Build with marquee_skater_cached(..., "livingworld" / "vehicle") into
  private/cas/marquee. Gaps: vehicle positions are float16 (RX2 format 0x001A2360) -> cas_part_geometry.cpp; material names
  must carry the recipe type ("Retail_<Slot>:<type>") for debug_viewer's colourise test (:pedestrian_high_stamp,
  vehicle_chassis); vehicle_glass alpha mode 2; ped parent fixups (Eyelids/HeadEnd/Eyebrow/Mouth -> Head, thumbs -> hand);
  cutscene peds need pose PEDESTRIAN_RIG_TPOSE (main.cpp ~4118). AI skaters: only --lw-test-ai reads the converted ones.
- District files, built by the game into local/cache/livingworld in the SAME formats the loaders read (loaders unchanged),
  from the Sim stream of worldDIST_<D>.big (DLC worlds: the pack's data/content/world/stream/<stream>/):
  .s3aipath (0x00EB0014; parser exists in challenge_ai_lines.hpp, width = width_a only; scorables from the TU3 image),
  .s3rain + .s3roads (0x00EB0013 tRAINData: roads 160 B, segments 224 B, intersections 608 B, passages 112 B),
  .s3navmesh (0x00EB0027 NavPower tiles + the derived cross-tile stitch of navmesh_data.py),
  .s3census (WorldPainter 0x00EB000F/10/11 quadtrees of livingworld_npc_census / livingworld_vehicle_census + db.big
  livingworld_census -> categorygroups -> entitycategories -> entities -> models chain; extract_living_world.py).

## Checkpoint 2026-11-23 (night 5): rest of the medium rows

User: "Rest of medium", then "why arnt you using the iso reading code from the skate 3 cpp??". Answer: we are: CE's game
folder mounts gamedata\skate 3.iso with cpp's game_volume reader (last_run.log: db.big, audio, worlds all read from inside
the ISO); this work only replaces the remaining CONVERTED files the exe packed, with readers on top of that, reusing cpp's
code (the CAS builder, marquee_board_model, the Progression reward decoder, the world list, the challenge catalogue's
global locators). Done (not committed yet when written): default skater from miscload SavedRecipeFallbackMale.bin (CAS
builder), default board from the same recipe + db.big physics_skeleton truck values, native shading from each skater's own
banks (no character-native / skater-materials / programs.json), freeplay roster in local/cache/retail (retail-cache 2),
skate.Park Tutorial from the global locators, world map info from db.big world rows, character unlocks from
Progression::first_completion_unlocks. Pack 118 -> 107 files (only living world + the controller exe left); built caches go to
local/cache/skaters (default.s3skater, default.board.s3skater). Checked: ctest 216 / 216; test folder build 651737, hidden
runs from the folder: fresh profile (default skater + board built from the ISO, native shading, clean shutdown) and a copy of
the user's save (their skater, clean shutdown); stills in the scratchpad runs folder-fresh / folder-usersave. Gotcha: a background playtest build
that runs while headers change links objects with different struct layouts (the test exe crashed at 0x351557 in both runs);
never edit sources while make_test_folder / ce_build runs.

## Checkpoint 2026-11-23 (night 4): retail-direct medium rows

User: "Yes, medium rows"; then "skate 3 cpp build already does this for its workflow why are you just following that":
checked, CE already has skate 3 cpp's whole ISO-playtest workflow (same make_playtest.py / 144-line pack list; cpp's own
playtest exe is 101 MB with the converted files packed); skate 3 cpp has nothing newer on any branch for this. This pass:
pack 1406 -> 118 files (63 -> 50 MB packed): work/retail-ui (sponsor logos now from fedynamic.big), 12 menu / mission-data
files (analyzer and music now from db.big; music: ipod_playlist entries 1..N, entry 0 is not a player song). Also the sky
and converted-map-folder fallbacks are gone. A Sonnet audit (14 entries) found the rest: freeplay-roster, parks.txt
(Tutorial row), character-unlocks, world-mapinfo, the default skater recipe (miscload SavedRecipeFallbackMale.bin) /
model / materials / board / character-native sidecar, then living world (Large).

## Checkpoint 2026-11-23 (night 3): retail-direct small rows

User: "Yes, small rows" (the ISO / TU / DLC only workflow). Pack 1421 -> 1406 files (72 -> 63 MB packed): 14 entries dropped
(research/RETAIL_DIRECT.md "Pass 2026-11-23"); missions now switch on from the retail catalogue (main.cpp), worlds.tsv and
.s3frames fallbacks removed. Checked in the refreshed folder (build 354570, copy of the user's save, ollie script): 47 worlds,
retail missions + career, water, frames, camera shake, "Ollie " named from db.big (the old csv said "Ollie": the game's
string has a trailing space), none of the dropped files left in gamedata\cache\files; ctest 216 / 216. Left of the small
rows: park object fallbacks (tangled with the user's own park layouts), private/maps/*.skate, retail-sky (check 3 DLC worlds).
Next tiers: Medium rows (FE work/retail-ui, menu txts, mission-data, default skater / board / materials), Large (living world,
audio, missions bundle format).

## Checkpoint 2026-11-23 (night 2): render fixed, launcher Game Settings + Controllers pages, example map in the folder

User: the testing folder's skaters glowed and their hair looked wrong. Cause: the clean clone has no src/generated, so the
character shader compiled without the native character equations. Fix 9056a20: the build makes character_native.glsl from
shaders_final.big (byte-identical to skate 3 cpp's hand-made copy). The tomahawk pop fix was already in (skate 3 cpp main
d46853d8 = merge base; nothing on cpp/main is missing; only bugfix-nov20b / career-story branches are newer). Then the
user's "the launcher doesnt have the toggles" -> Settings > Game from config.ini; "put back the 1 test blender map" ->
make_test_folder copies maps/ExamplePlaza. Controllers page now runs (offscreen shot: found the XInput pad); the game's F8
still opens the old C++ window (switch + delete the C++ app = next, see IN PROGRESS below). Open questions for the user:
what "clean up driftys workflow" means; the ISO-only plan (research/RETAIL_DIRECT.md rows).

## IN PROGRESS 2026-11-23: controller settings into the launcher, in Python

User: "build the controller config Shi directly into the launcher instead of it being a different program, attempt to write
that in the pyqt too so it's clean all 1 language for the launcher". The old program = tools/controller_config/main.cpp
(Win32 window, RPCS3 Gamepad Settings clone) over src/input (pad_editor, pad_config, yaml_lite, pad_mapping, ps_pads,
hid_win32, pad_manager). The game keeps its C++ reader (it reloads gamedata\input_configs when files change). Plan:
launcher/backend/controllers/ = Python ports (DONE + tested, launcher/tests/test_controllers.py 14 / 14 on the C++ fixtures:
yaml_lite.py, pad_config.py, ps_pads.py, pad_mapping.py, devices.py (ctypes; SetupAPI checked, no Sony pad plugged in here),
editor.py), then
launcher/gui/controllers_page.py + ui/controllers.ui (WRITTEN, NOT RUN YET: page class + Designer skeleton compiled;
main.ui's placeholder controllersPage emptied to a host layout; gui/main_window.py wired: controllersButton shown, nav
list self.nav, CONTROLLERS_PAGE = 4, refresh() sets the folder = <exe dir>\gamedata\input_configs, show_controllers(dir),
closeEvent asks to save). STOPPED HERE 2026-11-23 (user: "stop here take notes quickly we gotta fix the render").
NEXT when resumed: main.py `--controllers [--input-configs DIR]` + the single-instance message ("controllers\nDIR" instead
of "show") -> window.show_controllers; QSS for the page (QPushButton#bindingButton[state="live"/"capture"], compact
padding, #saveControllersButton accent) in assets/styles/main.qss; run the GUI (offscreen screenshot) and fix; then the game: F8 /
`-controller` start the launcher on its controller page (main.cpp open_controller_settings), make_playtest stops packing
skate3_controller_config.exe, the C++ app and its CMake target go; tests launcher/tests/test_controllers_*.py from
tests/pad_input_tests.cpp.

## Checkpoint 2026-11-23 (late night): launcher in the repo, MAKE_TEST_FOLDER.cmd

Swap Skater pushed (c24cf17). Then the user's launcher repo came in as `launcher/` (6784d02, its .venv left out) and was
changed to accept this game's builds by a build stamp instead of only the recomp exe's hash; MAKE_TEST_FOLDER.cmd makes
`.TESTING BUILDS\Skate 3 Community Edition` (game + launcher + stamp). HANDOFF.md has the details. Decisions taken unasked:
import without history (one "init commit" upstream, and its history carries the 5350-file .venv); keep the recomp pin; no
XInput proxy in a CE folder; converted files from the `cpp` remote's checkout. Open: wiring the launcher's preview pages
(Display, Graphics, Audio, Controller) and its mod list to the game's config.ini.

## Checkpoint 2026-11-23 (night): Skate 2 map challenges online fixed (4fc0598, pushed); Swap Skater (skater setups)

User: "in the edit skater menu before you actually enter edit skater have like a swap skater thing so u can save multiple skater
setups have it show up in the the same menu for free play characters but when you swap it just swaps out that character in your
main skater". Built as research/SKATER_SETUPS.md says: a fourth row on the Edit Skaters card menu, the Free Play picker's movie
over the character-creator set listing the saved setups, setups as files beside SKATER.P. Tested hidden on a scratch profile copy
(screens, swap, save with a typed name, delete). Decisions: a swap keeps the outgoing skater as a setup when none holds him
(nothing lost); the panel is relabelled "Swap Skater" / A Select / B Back; the 4-row menu moved one movie step up to fit.
Scratch: scratchpad `swapcwd` (a copy of skate 3 cpp's private/retail-board) and `runs/swap1`, `runs/swapmenu` profiles.

## Checkpoint 2026-11-23 (evening): one branch, online merged in, online deleted in skate 3 cpp

User: "merge all shit into 1 branch, clean up, then pull the online workflow weve been working on in the main codebase into this
and merge into main, delete the branch over there then dont merge it into main on skate cpp just delete it ok"; then "dont put
the online key in the repo btw". Done: d8c631d (button prompts), main = the one branch (custom-maps deleted here and on the fork),
29da793 (merge of online 4111fd1), 3502be3 (Skate 3 skies). skate 3 cpp: branch `online` and its two worktrees deleted, its main
untouched. HANDOFF.md has the details. Decisions: Drifty's two branches stay unmerged (his work, not ours); GitHub's skate3-cpp
`online` branch is left (deleting it there, and pushing this main, wait for the user's word: until this main is pushed that
GitHub branch is the only copy of the online work off this PC). The user then said "Push and delete both": main pushed to the
fork (01228d0), GitHub skate3-cpp's `online` deleted after checking this main holds its 4111fd1.

## Checkpoint 2026-11-23 (later): button prompts by the pad in use, PlayStation pictures from the PS3 copy

User, right after the main push: "controller input detector to change the on screen button types ps/xb / pull the ps3
controller buttons from my skate 3 files, you can read the psgs from the game files psgs are literally just dds wrapped
with a weird header". Everything about it is in `research/BUTTON_PROMPTS.md`.

Found (two Sonnet agents; their notes are in the shared notes folder: `ce-ps3-button-glyphs.md`, `ce-button-glyph-trace.md`):

- The Xbox glyphs are loaded once (`PauseMenuHost::build`, `fe_images["button_<name>.Texture"]`) and every screen looks
  them up by name, the `<B:name>` text tags too. So one in-place rewrite of those bindings switches everything.
- The PS3 game has the same 66 names in `fedynamic.big` `data/fe/source/images/buttons/ps3/buttons.rps3` (a PS3 RW4
  arena, plain DXT5). Stock copy on this PC: `...\ps3 modding\skate 3\custom other textures\new start\BACKUP`. The live
  RPCS3 installs hold a modded file with Xbox-style art.

Decisions (nobody to ask):

- The PlayStation pictures are read from the player's PS3 copy at run time (config `ps3_files`), never copied into the
  repo or the build: the retail-direct rule. Without a PS3 copy the Xbox pictures stay. Nothing is drawn by hand as a
  stand-in.
- "Detector" = the pad that last gave an input, from the pad manager's handler per slot (new `slot_handler`); override
  `button_prompts = auto / xbox / playstation`.
- The movies' platform globals stay Xbox; only the glyph table switches.
- Not pushed: the user's "just push" covered what existed then. This work is committed locally and waits for their word.

Written: `button_style.hpp` + tests in `pad_input_tests`, `ps3_buttons.{hpp,cpp}` + `ps3_buttons_tests` (made-up arenas;
reads the real backup copy's 66 glyphs when given its folder), the config keys + tests, the host's two glyph sets, the
wiring in main.cpp.

Hidden muted runs (scratch folder; `--virtual-pad dualsense --virtual-pad-input 999999-999999:cross` = a DualSense that
presses nothing, `--ps3-files <BACKUP>`), each against the same run without the pad:

- Challenge Map: the tab buttons LT / RT become L2 / R2, the legend's A Select / B Back / Y Legend become Cross / Circle /
  Triangle, same places and sizes. Log: "66 of the game's 66 button pictures have a PlayStation one".
- `--button-prompts xbox` with the DualSense: Xbox pictures. `--button-prompts playstation` with no pad: PlayStation
  (needed a fix: the switch only ran when a pad manager existed).
- No PS3 copy: the Xbox pictures and the line "no PS3 copy of the game found"; `--ps3-files` at the Xbox game's data:
  the line says that `fedynamic.big` "has no data/fe/source/images/buttons/ps3/buttons.rps3 (is it the Xbox 360 game's?)".
- Found on the way: the loading screen's tips (`tiploader`, "Press <B:...> to exit grinds smoothly") had no glyph lookup at
  all, so they drew a gap where the button goes, on Xbox too. `LoadingScreen::textures` now uses the host's table. Not
  seen in a picture: hidden runs do not capture the loading screen.

## Checkpoint 2026-11-23 (afternoon): Locations list, restriction toggles, curves, the auto-spliner (branch `custom-maps`)

PUSHED: the user answered "Push it" to "Push custom-maps to the fork?". `git push -u origin custom-maps` (a new branch
on the fork, no force; first push b0c4e37). Checked before it: origin/main has nothing the branch lacks, no tracked file
under private/, local/ or work/, nothing over 2 MB, the commits carry the GitHub noreply identity. The fork's `main` on
GitHub was NOT pushed (the question was about the branch): f281ba1 and 796754e are on GitHub only inside `custom-maps`.

MAIN PUSHED: asked "open a pull request into the fork's main, or leave it as a branch?", the user said "just push we have
access bro". Local `main` fast-forwarded to `custom-maps` without a checkout (`git fetch . custom-maps:main`), then
`git push origin main`: 9635f1a -> 8041a8b, a fast-forward on GitHub (origin/main had nothing new), no force. Both
branches are the same commit; work goes on on `custom-maps` or `main`, whichever the next task says.

Two requests from the user after the brief was finished:

1. "make the custom maps load from the location thing like how dlc maps show up". Done, commit cd52069: every map
   under `maps\` is a district of the Challenge Map's Locations tab, one row per spawn point; a row travels to the map
   onto that spawn, and teleports inside it. Hidden runs: the list (maps after the DLC worlds), menu travel, the test
   hook `SKATE3_TEST_TELEPORT`.
2. "how hard would a autospliner be so that grinds work too, also allow manual splining where any curve is assumed to be
   a spline / also need a way to make a a item as not collidable but rendered and vise versa ... / if in the blender
   plugin have it as a restriction toggle only if thats possible dont go changing blenders SC". Done in the exporter
   and the add-on (no game code changed: the found lines are ordinary rails in the exported file).

Decisions (nobody to ask; the reasons):

- **Restriction toggles.** An add-on cannot add a column to the Outliner's restriction toggles (they are fixed in
  Blender's source, which the user said not to change), so two of the existing ones are given a meaning in the game:
  camera (`hide_render`) off = not drawn, still solid; arrow (`hide_select`) off = not solid, still drawn; both off,
  the monitor off or an unticked collection = left out. Collections pass their toggles down. The camera is the
  natural one for "not rendered"; the arrow is the only other spare one (the eye is used all day for hiding things
  while working, so it means nothing here). Cost: an object with the arrow off cannot be clicked in the 3D view, and
  both toggles have an everyday use (an unselectable floor, a helper kept out of renders). So: `s3_role` = `visual` /
  `collision` still says it outright (the panel's Role), and Check My Map lists what the toggles switch off.
- **Every curve is a rail**, as asked. Kept out: a curve whose `s3_role` is `both` (scenery), challenge routes and
  parts (they have their own role), and a curve that is only another curve's bevel or taper shape (it would be a
  mystery 8 cm rail at the origin). A bevelled curve is its tube as well (drawn and solid by the same toggles) with the
  rail lifted to the tube's top; before, an explicit `s3_role = grind` on a bevelled curve meant "rail only": dropped,
  because the panel's dropdown shows "Grind Rail" for both cases and they must not behave differently.
- **The auto-spliner lives in the exporter**, not the game: Blender has the mesh's real topology (which edges share
  faces), the add-on can draw exactly what the game will get (`preview_rails` is the same code), and the game needs no
  new path. Rules and numbers are in `research/CUSTOM_MAPS.md` "The auto-spliner". It is on by default; a mesh with
  hand-marked edges keeps only those unless set to Always; a found line along an authored rail is dropped.
- The example's ledge is no longer marked by hand: the map shows both ways (the manual pad is marked, the ledge,
  platform and bank are found).

Checked: the add-on's 15 tests on Blender 4.2.23 and 5.2.0 (toggles on objects and collections, curves bare / bevelled
/ profile / scenery, the auto-spliner on the example and on a round bar and a post, the overlay's lines equal to the
export's). Hidden muted runs (results in `research/CUSTOM_MAPS.md` "Measured"): the ledge grind on found edges is tick
for tick the hand-marked one; a bar with no curve grinds; a wall with the arrow off is drawn and rolled through; the
same wall untouched stops the skater; a box with the camera off holds the skater and is not drawn.

A viewer of another build (`skate 3 cpp\.TESTING BUILDS\builds\bugfix-nov20b`) was running during the checks: someone
else's, left alone; the run helper's one-at-a-time guard now counts only this build's viewer.

## Checkpoint 2026-11-23 (later), every challenge type (branch `custom-maps`)

Committed: 4ae63d1 (Blender side), 55a0dae (game side: loader, collision, lighting, rails, Own the Spot). In the working
tree at the time of this note: the other ten challenge types, the map picture, the load-failure fixes.

Done since the last checkpoint:

- Load failures run in hidden runs: no Blender (the game's popup, University instead), a damaged .blend (popup: "Blender
  could not open the file ..."), both shown through `show_park_popup`. Reload on save runs: the map is exported again and
  the skater stays at his spot and heading (the first try failed: the travel request had no map path).
- The example map has one box of every type (`tools/blender/make_example_map.py`); the add-on's table follows what the
  game reads (`challenges.py`); the add-on's 11 tests pass on Blender 4.2.23 and 5.2.0.
- The export holds the map's picture (chunk `PREV`: Blender's Workbench, straight from above, 512 x 512); New Park's
  picture box shows it for a custom map.
- Three Sonnet agents wrote a recipe per type from the retail records and the headless harness (shared notes folder:
  `ce-challenge-recipes-score.md`, `-objectives.md`, `-routes.md`). From them: `viewer/examples/custom_challenges.hpp`
  builds every type, `assets::ChallengeDb` got `override_array_keep / override_bytes / override_zero` and 16-bit numbers,
  `challenge_lines_hook` hands the leader's route and the racers' lines to the game, `ObjectiveHOM.GetScore` (the bail
  HUD's score) is a native of the objective runtime, `ChallengeBridge::contest_rates` gives a contest its score to beat.
- Headless (`skate3_challenge_bridge_check ... --custom-map`), each ends as expected with no script error: Own the Spot,
  Hall of Meat (owned and killed), Own the Lot (the lot starts its activity), 1-Up, Street and Tranny contest (won, and
  lost with low scores), Photo, Film, Follow the Leader, Death Race (killed under the kill time, owned over it).

In-game hidden runs (the scratch folder, a pro as the player, the test variant of the example map):

- Follow the Leader: sign-up, poster, accept, countdown; the physical leader (Reda) rides the drawn route (125 m in
  17 s, never more than about 1 m off the line), enters the end box (`MISSION_FOLLOW leader in FTLEndVolume`); the
  standing player then fails on the 10 s timer, as in the retail game.
- Death Race: the three racers (the template's pros) stand on the grid, the gate ribbons are drawn at the map's gate
  boxes, the racers ride their lines and finish after about 29 s; the standing player fails at the time limit.
- Hall of Meat, Film, Photo: forced objectives end "Owned It" with the retail end dialog; the photo scene plays at
  the camera part. Own the Lot: the lot starts its activity, HUD "Accumulation Target 0 / 3,000 pts". 1-Up: turns
  run against the pro's score model. Street contest: a 20 s round against one model contestant, then the results.
- Hall of Meat with a real bail (a live pad script: get on the board, push, `launch 14` into the platform's wall inside the
  box): WipeoutGround, the bail HUD shows 3850, "Owned It" when the bail is over. A wall hit at push speed only stops
  the skater; `boost` does nothing in a live script, `launch` does. So the add-on's default scores (2000 / 6000) are of
  the size a hard bail gives.
- S.K.A.T.E. from the menu (University, `career/120:screen=PartyPlay`, 13 x right on the location row): Party Play's
  S.K.A.T.E. list ends with the custom maps' boxes; A travels to the map and the game starts on the box.
- Baked lighting: the first comparison showed no difference at all (the shader used the lightmap only under a
  threshold); now 32,596 pixels change against the unbaked map from the same camera.
- The player's pro looks blown out (white clothes glow) in these runs, on University too; white on any pro does at this
  exposure (Chris Cole's red trousers and skin are right). Not from this work; left alone.
- Trap: a fresh clone has no board model (`private/retail-board/board.s3skater`, a converted private file). Without
  it the game shows no skater and starts no AI skaters, so no leader and no racers. The test runs use a copy of that
  folder from the main repo in the scratch folder (never in this repo) and `--character private/npcs/pros_f/<pro>.s3skater`
  (a pro built from marquee.big at run time).

Decisions taken without asking (the brief left them open):

- Hall of Meat scores by the bail's Hall of Meat score (the number the bail HUD shows) inside the box. The retail single
  player Hall of Meat objectives ask for bones, props hit or body tweaks, which the port's objective runtime does not
  answer; a score target is what the add-on's "own score / kill score" means.
- Own the Lot is a lot with ONE activity (score the points in the lot in time). A lot of several activities would need
  several boxes per lot in the add-on; not built.
- A contest is one round on the game's one-round contest record. With an own score the player has to beat a contestant
  who scores exactly that (the port's contest score model, no skater on screen); with 0, taking part wins. Contests
  cannot be killed (the retail script has no Kill It for them).
- Photo: the template's photo scene, placed at the box's camera part; the trick setting may list several groups (any
  of them). Film: two clips (the template's two objectives).
- Follow the Leader: the leader rides at `s3_speed` (default 7 m/s); the template's own failure test (100 m in its
  script text) is dropped so the box's max distance decides. Death Race: up to 3 AI racers at `s3_ai_speed`, each 5 %
  slower than the one before; the last gate is the finish; a line that does not end in the finish is extended to it.
- 1-Up: the pro is the port's score model (as in the retail pro 1-Ups, no recorded line for a custom place); the
  template's competitor is kept because the retail script ends at once without one. Turn length default 25 s.
- S.K.A.T.E. is Party Play only (as in the retail game): the box is listed in Party Play's S.K.A.T.E. list once its map
  has been loaded; it runs on the first retail S.K.A.T.E. game's records with the box as its area.

## Checkpoint 2026-11-23, custom maps (branch `custom-maps`)

Committed so far on the branch: 4ae63d1 (the Blender side: exporter, add-on, example map). In the working tree, built and
measured but not yet committed at the time of this note: the game side.

What works (hidden runs, Easy):

- `skate3_deck_viewer retail maps/ExamplePlaza/ExamplePlaza.blend`: Blender 5.2 exports in the background (2.5 s), the
  cache is reused on the next start, the map draws through the retail world shader with the University sky / sun /
  exposure, the skater spawns at the map's spawn marker facing its way.
- Collision through TU3's builder (`bake_world_collision`): seams, a ramp resting on the floor, grinds on marked ledge
  edges and on a curve rail, a quarter pipe, out-of-bounds respawn. Numbers in `research/CUSTOM_MAPS.md` "Measured".
- The example map's Own the Spot box runs the retail script (template `ots_dwtn_01`): sign-up, poster, accept, HUD
  target 500, "Owned It", complete; the result goes to `local/custom-maps/ExamplePlaza.results`; the career save is
  untouched. Headless: `skate3_challenge_bridge_check <data> cm_exampleplaza_ownthespot_ledge --custom-map <s3cm> ExamplePlaza`.
- `--dump-tricks FILE` writes the game's 87 trick groups / 301 tricks for the add-on's picker.

Decisions taken without asking:

- Custom materials draw with the game's `environmentsimple.diffuse` / `.alphatest` programs and are lit live (sun, sky,
  world-shadow map) because a custom map has no retail lightmaps; a lightmap baked in Blender is occlusion on top.
- Textures stay RGBA8 with GPU mips (the repo has no BC compressor); noted as not done in the report.
- Collision is one-sided like the retail terrain (faces must point outward); a HOST "resting edge" stage matches open
  edges that lie in another triangle's face, so ramps and walls need not share vertices with the floor.
- A challenge box borrows a retail challenge of its type as its template (same volume ids, same locator names, the
  box's shapes and start); only name, title, targets, intro and indicators are overridden while it runs.
- A completed custom challenge keeps its walk-in sign-up (a custom map has no Challenge Map row to replay it from).
- Custom maps are listed in skate.Park > New Park as the lot "Custom Maps" (every `.blend` under the `maps` folder).
- The map reloads in place when its `.blend` is saved again.

Still to do: the top-down map image / thumbnail, a failing export shown in the popup (code is in, not run), a baked
lightmap run, the other challenge types, the final report.

Traps met: the shell collapses a doubled backslash to a single one in heredocs (use a script file written with the Write tool for code with
escapes); a scripted `launch` dies on the first landing in every world (push with `hold A` instead); a `--hidden` run
that ends a custom challenge writes `local/custom-maps/<map>.results` into the working folder (delete it between runs).

## Checkpoint 2026-11-23, jobs 1 and 2 done

- Job 1 committed: f281ba1 "Merge l-S4M-l/skate3-cpp main (d46853d8) into Community Edition main". ctest 194 / 194 on the
  clean clone (upstream's 223 counts tests that need the private Tier 3 files), one hidden start-up run of University
  clean (600 frames, 0 validation messages). Extra fixes the merged tree needed: the duplicate camera function, the Lua
  mod manager's number conversions against upstream's float Lua, plain file opens in two of the fork's files.
- Job 2 committed (see git log: "The mods are built into the game"): Lua loader and `mods/` removed, the three mods in
  `modding/src/builtin_mods.cpp`, lamp lists compiled in, `[mods]` keys in config.ini + `--mod` / `--mods`, the in-game
  Enabled row writes the key back. ctest 195 / 195 (new `mods_builtin`). Proof runs from an empty folder: mods on,
  `--mods off`, `config.ini graphics_overhaul = off`, `--mod hud-colours=off`; contact sheet of the four stills in the
  shared notes folder (`community-edition-mods-on-off.jpg`).
- Found and fixed on the way: on the fork's main the street lamp scan ran before the collision world existed, so the
  lamp lists never loaded (398 heads found / 462 lights from the list now). The fix is the fork's own, from its branch
  `codex/mods-2026-11-22`.
- Job 3 (custom maps from Blender) started on branch `custom-maps`: contract in `research/CUSTOM_MAPS.md`.

## Checkpoint 2026-11-23 morning (unattended run)

The user, 2026-11-23: "get back to it, remember im not at home so keep working dont ask me shi". The main session relayed
the order of work: (1) finish the merge, build, ctest, smoke, commit; (2) native C++ mods with config on / off keys, Lua
mod loader and `mods/` removed (keep `third_party/lua-5.1.5`), proof on and off, commit; (3) the whole Blender brief
(`..\community-edition-blender-brief.md`) on its own branch off `main`. No questions, no pushes. `origin/mount-assist`
stays unmerged (listed in the report).

Decisions taken without asking (so the user can overrule them):

- "The launcher" = the `.bat` launcher + the `config.ini` it passes: keys `graphics_overhaul`, `hud_colours`,
  `custom_logos` (on / off) under a `[mods]` heading, plus `--mod <id>=on|off`. The in-game Enabled row writes the key
  back to that config. A key that is not in the file leaves the saved choice (`local/mods.txt`) in charge.
- Mods stay ON by default (as the fork had them whenever `mods/` was present).
- The duplicate `CameraRig::set_positioner_collision` from the auto-merge is removed (one declaration, one definition).
- The private -> local copy of old mod files in the manager is kept as it was.

Done so far today: duplicate fixed; `SETUP.cmd` build of the merged tree running; native mod code written but not yet in
the build: `modding/src/builtin_mods.cpp`, `modding/src/lamp_lists.hpp`, `modding/cmake/embed_lamps.cmake` (tested: it
turns the three lamp lists into one C++ source). Drafts waiting for the baseline build to end (so the running build is
not disturbed): the new `mod_manager.hpp` and `tests/rendering/mods_check.cpp`.

Blender task: four Sonnet agents are tracing the map / collision + grinds / challenge / rendering paths; their notes go to
the shared notes folder as `ce-blender-*.md`.

## State at the stop on 2026-11-22 night

## Where things are

- Clone: `M:\Skate 3 Modding and saves\Native build\skate 3 community edition` (origin = driifty/Skate-3-Community-Edition,
  branch `main`, HEAD `9635f1a` = origin/main).
- Remote `cpp` = the local `..\skate 3 cpp` repo, fetch only (its push URL is set to a dummy on purpose). `cpp/main` = `d46853d8`.
- Other fork branches, not merged, not touched: `origin/codex/mods-2026-11-22` (d3dbac5, one commit past main: Nate pop
  parity work, replay capture change, lighting fix; no files under `mods/`) and `origin/mount-assist` (cb8e4af: an optional
  "regular-board-catch" Lua drop-in mod plus off-board air changes).

## Job 1: merge `cpp/main` into the fork's `main` (IN PROGRESS, NOT COMMITTED)

`git merge --no-ff --no-commit cpp/main` was run. `.git/MERGE_HEAD` = d46853d8. Do not abort it: the resolutions are staged.

What each side had: the fork has 2 commits we lack (bd99b53 "Mod system and Graphics Overhaul", 9635f1a his merge of our
main at c72362a); our main has 226 commits the fork lacks. Merge base c72362a.

Conflicts (4 files), all resolved keeping both sides and staged:

- `tools/deck_viewer/surfaces_tests.cpp`: Drifty's `survey_lamps` / `survey_objects` kept (our side had nothing there).
- `viewer/examples/replay_host.hpp`, `viewer/examples/pause_menu_host.hpp`, `tools/deck_viewer/main.cpp`: both sides had
  added "living world in replays" in different ways. Ours records every shown extra actor as drawn (`ReplayActors`,
  `record_actors` / `apply_actors`); Drifty's records the population's own state (`ReplayExtra`, `lw::System::replay_record`
  / `pose_replay`, blended between frames, LOD 0). Both are kept: a sample holds both, `capture` takes
  `actors_from` and `extra`, and the editor applies ours first and Drifty's after it (his re-poses pedestrians and
  cars; it clears each pedestrian's LOD 2 instance, so nothing is drawn twice). Drifty's guard that skips the live
  `lw_system->pose` while the editor is open is kept around our `pose` / `pose_between` pair.

Known build error from a clean AUTO-merge (not yet fixed): `CameraRig::set_positioner_collision` is now declared twice
(`include/skate3/camera_rig.hpp` 199 and 206) and defined twice (`src/camera_rig.cpp` 1768 and 1771). Both sides carried
Drifty's water / camera change (his fork commit, and his 6de388fb that our main merged). Fix: delete one of each. Expect
more of this kind where bd99b53 and 6de388fb overlap (`camera_sweep`, `world_contacts`, `research/WATER.md`): read the
build log, do not assume the auto-merge is right.

Build state: `SETUP.cmd` (env `SKATE3_SETUP_NO_PAUSE=1`, `SKATE3_FILES` already set on this PC, cmake from VS BuildTools
on PATH) was started and STOPPED part way at the user's word. `build\game` holds a partial build. No ctest yet, no smoke
run yet, nothing committed. Log of the stopped run: `%TEMP%\ce_setup.log`.

Next: fix the duplicate, finish the build, ctest (our main passes 223 / 223), one `--hidden --mute-audio` start-up smoke
run on a scratch profile, then commit the merge.

## Job 2 (CHANGED by the user, 2026-11-22)

The user's words: "get rid of driftys lua system rework the mods directly into the codebase and have the still togglable
in the launcer". So: no packing of Lua files into the exe. Remove the Lua mod system, make the three mods native C++,
keep each one switchable from the launcher. Nothing of this is written yet.

What the Lua system is today (fork main):

- `modding/` = `ModManager` (`modding/src/mod_manager.cpp`, 1289 lines): finds `mods/<id>/mod.json` + `main.lua` under the
  working directory, one sandboxed Lua 5.1 state per mod, the `game` API, zip install by drag and drop, Game Settings > Mods.
  The player's files: `local/mods.txt` (`off <id>` lines), `local/mod-data/<id>/storage.txt` (`key<TAB>n:5` / `b:1` / `s:text`).
- The three mods are thin glue over engine code that is already C++:
  - `hud-colours` (44 lines): 21 swatches, storage keys `text`, `glow`, `glow_strength`; `assets::set_apt_hud_palette`.
  - `custom-logos` (33 lines): `assets::set_local_cas_graphics_enabled(true)`, Control Settings > Mouse Lock (storage
    `mouse_lock`, default on), PNG / JPEG / MP4 drops go to `ModHost::cas_import_logo` while Edit Skater is open. The lock
    (tools/deck_viewer/mouse_lock.hpp) is for gameplay only (user, 2026-11-28: "only disable the mouse when in actual
    gameplay cause i plan to make the entire game mouse traversable"): while a menu is up (the pause / front-end stack, the
    Free Skate options, Edit Skater, the Replay Editor, a text entry, the scene picker, a mission's confirmation or objectives
    view: main.cpp MouseLock::set_menu) the cursor is shown and free and clicks do not lock; a lock that was on comes back on
    the first gameplay frame (also after a scene change).
  - `graphics-overhaul` (337 lines): `assets::HostGraphics` switches (storage keys `dynamic_lighting`, `dynamic_shadows`,
    `sky`, `sky_lighting`, `sky_rotation`, `sky_brightness`, `debug_camera`, `street_lamps`, `lamp_brightness`,
    `live_reflections`, `lamp_size`, `fog`, `bloom_level`), four settings screens (Renderer Settings, Sky & Fog, Night
    Lights, Lamp Editor), Control Settings > Debug Camera, `.hdr` / `.exr` drops copied to `mod-data/graphics-overhaul/skies`,
    both stick clicks toggle the debug camera, per-district lamp lists (`mods/graphics-overhaul/lamps/<District>.txt`,
    the player's edits in `mod-data/graphics-overhaul/lamps/`), and the Lamp Editor (A add, X remove, Y spotlight in two
    steps, LB size, Back + X clear), via `render::set_host_lamp_override` / `set_host_lamp_cursor`.
- `third_party/lua-5.1.5` must STAY: the missions / career story runtime runs the retail Lua chunks with it.
- "The launcher" in this codebase is the `.bat` launcher plus the `config.ini` it passes with `--config`
  (`tools/deck_viewer/playtest_config.hpp`; keys are flat, `[section]` lines are headings only;
  `save_exposure_ev` shows how the game writes one key back). There is no GUI launcher in the repo.

Plan agreed with myself, to check against the user tomorrow if anything is unclear:

1. `modding/`: same `ModManager` face for `main.cpp` (`set_host`, `load_all`, `mods`, `set_enabled`, `frame`,
   `file_drop`, `take_log`), no Lua, no `mods/` folder, no zip install. Three built-in mods with the same ids, names,
   versions, menus and the same storage files, so a player's saved settings carry over.
2. Lamp lists move to `modding/data/lamps/*.txt` and are compiled into the exe (CMake writes a source file of line
   literals at configure time); the player's edited list still wins.
3. Launcher switches: `config.ini` `[mods]` keys `graphics_overhaul`, `hud_colours`, `custom_logos` = on / off (written
   into the default file), plus `--mod <id>=on|off`. Game Settings > Mods > Enabled keeps working and writes the key
   back to `config.ini` when a config is in use (else `local/mods.txt` as now).
4. Rewrite `tests/rendering/mods_check.cpp` for the native mods; update `docs/MODDING.md`,
   `research/modding/MOD_SYSTEM.md`, `tools/installer_manifest.json`; delete `mods/` and the Lua bindings.
5. Prove it: build, run the exe from a folder with no `mods/`, show MOD log lines and stills with a mod on and off.

Open question for the user: whether the `regular-board-catch` mod on `origin/mount-assist` should come along too.

## Rules that apply here

Read-only on `..\skate 3 cpp`. Never touch the user's playtest, a running `skate 3.exe`, `skate2-pc.exe`, RPCS3,
`.TESTING BUILDS\config.ini`. Test runs `--hidden --mute-audio`, one at a time, scratch profile. No push without the
user's word (ask once at the end: "Push to the fork?"). Subagents on Sonnet. No playtest zips.
