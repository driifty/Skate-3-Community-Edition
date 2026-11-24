# Demo files: does replaying inputs reproduce a run? (measured 2026-11-24)

The user wants demo files like the Source games': a recording that plays back exactly and can be re-run to check a clip for
cheating. This note is the test of the first question: given the same inputs, does the port's simulation do the same thing
again? The demo system built on the answer is described under "What was built"; docs/DEMOS.md is the players' page.

## Recommendation the test was for

One file holding both: the pad per game tick is the proof, a state track is the playback.

- Header: build number, map and its hash, physics mode, every setting that changes physics, skater stats, start position.
- Inputs, one row per tick: the authoritative part.
- States per tick (skater, board, moved objects) and a checksum.
- Playback re-runs the inputs and compares its checksum with the recorded one every tick: equal = verified; not equal = the
  clip still plays from the states but is marked unverified, with the first tick that differs.
- A re-run catches edited physics, speed, position, stats, scores, a tampered file, the wrong map or build. It does not catch
  tool-assisted input (slow motion, frame advance, macros): those inputs are legal.

## How it was measured

- `--state-hash` (tools/deck_viewer/main.cpp, new): one `HASH tick N <fnv64>` line per game tick over the raw words of every
  board body and every skater part. Two runs that differ in any bit of that state differ on that line.
- Inputs: `--script-input` scripts (script_input.hpp). research/demo/clip_long.txt (40 s from the University spawn: pushes,
  turns, ollies, five flip tricks, a manual, braking, off the board and walking, back on) visits PhysicsGround,
  GroundAnimation, PhysicsAir, KnownAir, both grinds it runs into (50-50, 5-0), WipeoutGround, BipedGround; 38 state
  changes. research/demo/clip_ride.txt is the same without the off-board part. research/skate3_phys/grind_182128_32156.txt
  is a real recording of the user's pad (analog sticks, 645 ticks).
- Three pacings: the script's ticks before the frame loop (default), one tick per rendered frame (`--script-live`), ticks
  on the real clock with frames in between as they come (`--script-realtime`, how the game runs when played).
- Hidden, muted, default skater, Easy, this PC only, one build.

## Results

| Test | Runs | Result |
| --- | --- | --- |
| clip_long, ticks before the frame loop | 3 | identical, all 2525 ticks |
| clip_long, one tick per frame | 2 | identical, all 2400; identical to the run above |
| clip_long, real clock | 2 | run 1 identical to the runs above; run 2 differs from tick 1261, in BipedGround |
| clip_ride (on the board only), real clock | 3 | identical, all 2521 |
| the real pad recording, real clock | 3 | identical, all 766 |
| clip_ride with pedestrians and traffic on, real clock | 2 | differ from tick 2131 |

So the skater and board simulation is exactly repeatable: same inputs, same bits, whatever the frame pacing. Two things
outside it are not:

1. **Off the board the left stick is camera-relative**, and the camera moves per rendered frame.
   `graph->set_camera_basis(camera_rig->basis())` (main.cpp, "the completed presentation frame for PlayerUI's off-board stick
   remap 82898D20") hands the control code a value that depends on frame timing. At tick 1261 the two runs' deck velocities
   differ in the third digit; by the end the skater is 70 m away. A bail has the same remap (State+83).
   Fix for a demo: the camera basis the tick read is part of that tick's input row.
2. **The living world is not repeatable between runs.** In one run the ambient skater pat_duffy rode into the player at
   tick 2131 (`LIVING_WORLD AI skater bump ... the player bails`); in the other he was not there. Until that tick the runs
   with and without the living world are identical, so it only matters when something of it touches the player.
   Fix for a demo: either make it tick-driven with a recorded seed, or record its actors' transforms and replay them as
   given (then a clip's verification covers the player, not whether the pedestrian was really there).

## Not tested

- **Another PC.** One CPU here. Maths library routines can pick different code by CPU and differ in the last bit; this is
  the main risk for checking someone else's clip and needs a second machine.
- Another build: any physics change breaks old input replays (the state track is what keeps them watchable).
- Props knocked around, vehicles hitting the player, online players, custom maps, the park editor, challenges and scoring,
  runs of several minutes, Normal / Hardcore, a saved skater with other stats.
- The checksum covers the board's bodies and the skater's parts only (not props, not the living world, not animation state).

## What was built (2026-11-24)

User: "Yes, build it", then: "with the rendering i want to able to say like `skate 3.exe -demo-play --render 2160x1440 -fps 240
-o "some/output/folder/video.mp4" clip.s3demo` and it render it at those settings, so even people with shit pcs it just renders
the frame rate ... the render will just "run the game" slower so they can hit that fps and reder target for the clip".

For players: docs/DEMOS.md. HOST feature; nothing here is from TU3.

### The file (tools/deck_viewer/demo_file.hpp, ctest demo_file_tests)

Text. Header: the build, the map, the play mode, living world on / off, the start spot and heading as the text `--spawn` /
`--spawn-yaw` took, `set <key> <value>` lines (the set-up the recording applied: see below), the skater's profile text (his
look). One `t` row per tick: the pad the tick read (buttons, triggers,
sticks, the subtype-7 bit), push / steer / brake, the camera basis in effect before the tick (nine hex floats, `-` none, `=`
unchanged) and an FNV-1a 64 checksum of every board body and skater part after it. `e <tick> teleport ...` rows for teleports
asked for from outside a tick. `end <ticks>`. About 8 KB a second. Only the inputs: no state track yet (see "Not done").

### Recording and the clean start

- `lab` is built once; `lab.reset()` restarts `lab.ticks()` at 0. `drop()` / `drop_at(deck)` place the skater; later resets go
  through the retail teleport route (`respawn->reply = Candidate{...}; teleport_reply_pending = true`, consumed in `fixed_tick`).
- **A teleport in the middle of a session is not a clean start.** research/demo/start_fresh.txt against start_midsession.txt
  (the same marker teleport, the same inputs after it): the checksums are equal on the first tick after the teleport and
  differ from the second. The deck is identical; the animation pose is not (`animation COM in deck frame` differs in the 5th
  digit): the animation graph's state survives a reset.
- **A reload of the map inside the process is not a clean start either.** F9 as an in-process `MapTravelRequest` reload
  recorded clips that did not verify (first difference at tick 199 with the reload at frame 400, at tick 949 with it at frame
  30). Cause: street props (world DMOs). (1) The pool upkeep and the census (`dropper_live::physics_tick`,
  `world_dmo_census`) ran once per rendered frame in live play and once per tick in the verify loop, so a prop joined or left
  the physics a tick apart between runs (census at tick 239 against 242; the cull at 950 was the 949 divergence), and the
  skater had hit a bin. (2) `dropper_live::drops[stem]` and the `dmo_physics` pool are process globals that survive the
  reload. (3) A fresh process restores moved props from SKATER.P (`world_spawner::restore`), so the start depended on the
  profile.
- So: **F9 starts a new process** at the skater's spot and heading (`--demo-restart-game|dev PID` as the first argument, then
  the viewer's own arguments, `--spawn`, `--spawn-yaw`, `--demo-record FILE`). The new process waits for the asking one to
  exit (its files, pad and log are free); in a `--hidden` run the asking process waits for the new one instead and passes
  its exit code on. F9 again closes the file (`<game>\demos\<map>-<stamp>.s3demo`; the dev viewer: `local/demos`).
- In a demo run (record or play), `dropper_live::demo_mode`: the props are the map's own layout (nothing restored from the
  profile, no prop records written), and their upkeep runs once after every tick. No living world at all (not the called
  pros or a mission's leader either): one bump from it ends the match, and it is not replayed yet. No startup sequence.
- Ticks of one frame share one pad; the session marker is evaluated once per frame from the raw pad, outside `tick_pads`.
  Teleports asked for from outside a tick are therefore events with their tick; playback injects them and ignores the live
  marker. The camera basis the off-board stick remap reads is set by `camera_tick` after each tick; the recorder stores the
  basis in effect before each tick and playback sets it before each tick.
- **The skater's record is an input too.** A demo recorded with a saved skater (`--saved-skater`, a copy of a real save)
  did not verify: from tick 130 on a PC with an empty profile, from tick 726 on a copy of the same save. Truck tightness,
  wheel hardness, stance, style, posture and the four gesture selections come from the Create-A-Skater record
  (`ApplyPlayerAttributes`), and the playback read them from the local profile; the 726 case was the record itself coming
  from another source in the playback process (no `--saved-skater` there, so not SKATER.P's slot), equal in every value
  the log prints (which field differed was not isolated; the gesture selections are the ones the log leaves out). Now `SkaterSetup` (main.cpp) is filled in one place, written into the header as `set` lines (`record`,
  `truck`, `wheel`, `custom`, `stance`, `style`, `animation_style`, `posture`, `gestures`, and the host settings that change
  physics: `v10_bounce_pop`, `speed_wobble_strength`, `speed_wobble_start`), and a playback applies the header's and nothing
  of its own profile or config.ini. F5 (the 1.0 bounce pop) does nothing during a demo run.
- **The off-board world copy came in by the clock.** With a copy of the user's real profile (goofy, his own set-up) the
  same script recorded twice gave two different demos (checksums equal to tick 1289, the pads equal throughout), and neither
  verified. The skater was running off the board through a row of newspaper boxes. Cause: the BoardWorld the off-board
  skater and a respawn read is a copy that is rebuilt on a worker ~250 ms after a prop moves or comes to rest and swapped
  in when ready ("DROPPER worlds synced": 13 times in that recording, 0 in the offline verify, 7 in a frame-loop
  playback). In a running demo the copy is now started right after the tick that asked for it and swapped in exactly 30
  ticks later (`demo_copy_delay`; the worker is waited for if it is not done): `demo_hold` ends a frame's ticks at those two
  points so the frame's own code does both. The grab registry's rebuild after a census change is held the same way.
  `--demo-verify` no longer has its own loop before the frame loop (nothing of the frame's code ran there): it is the
  ordinary playback with up to 600 ticks a frame.
- `SKATE3_DEMO_DUMP_TICK=N` prints every body's words after demo ticks N and N + 1 (`DEMO_DUMP` lines), in a recording
  and in a playback: two logs to compare when a demo stops matching. `--state-hash --pos-trace 1 --parts-trace
  --anim-trace` on both sides narrows it first (scratch `tick_diff.py`).

### Playing and verifying

`--demo-play FILE` (or the file's name alone): `demo_launch` sets the map, play mode, spawn and heading from the header,
`launch_player_skater` builds the header's skater into `local/cache/skaters/demo-<fnv16>.s3skater`; the rows feed the ticks
at game speed and the checksum is compared every tick ("DEMO VERIFIED" or "DEMO NOT VERIFIED ... from tick N").
`--demo-verify FILE` is the same playback with as many ticks a frame as there are: exit 0 or 2. A played demo freezes the profile (`ProfileSave::set_frozen`):
nothing of that process is written to the player's save.

Checked (hidden runs, this PC, the dev viewer; scratch `ce_demo_suite.ps1`; every verify in a new process, on an empty
profile unless said):

| Case | Result |
| --- | --- |
| clip_long recorded from a fresh start (walking, a bail, props hit), verified | all 2521 ticks |
| the same file with the left stick pushed over for half a second from tick 700 | "differs from tick 700", exit 2 |
| (one right-stick value changed in one tick: the state after it is the same, so the file still verifies) | |
| a session-marker place + use while recording | the teleport is an event; all 2721 ticks verify |
| recorded with a saved skater (a copy of a save) | all 2521 ticks |
| recorded with a copy of the user's playtest profile (goofy, trucks / wheels 0.3, slouch, gestures 18 7 12 10) | all 2521 ticks |
| the same script and profile recorded again, while a full build ran | the same demo, tick for tick |
| playing a demo on a copy of a real save | SKATER.P unchanged, no profile write |
| F9 at frame 400, new-process start | all 2522 ticks |
| rendered playback (1280x720 at 60, with and without the HUD) | verifies while it renders |

### Rendering (tools/deck_viewer/video_writer.*, DebugViewer::set_offline_render)

`--render WxH --fps N --output FILE` with `--demo-play` (+ `--quality`, `--bitrate`, `--encoder`, `--no-hud`). main()
(`demo_friendly_arguments`) takes the player's spelling: one dash or two, `-o`, the `.s3demo` anywhere on the line or alone
(a file dropped on the exe), and makes the file names absolute before the game changes to its working folder.

- The size is `RenderResolution::Mode::fixed`: every pass renders at W x H whatever the window and the monitor are.
- `set_offline_render(1 / fps, sink)`: the viewer's frame time is 1 / fps whatever the clock says (no frame cap, no
  hidden-run cap), `raw_frame_seconds` in the game loop the same, so the 60 Hz ticks, the pose interpolation between them,
  the HUD clock, auto exposure and every effect advance by video time. A slow PC takes longer; the video is the same.
- Each presented frame's internal image goes to the sink (the scene with the HUD; `--no-hud` without). The world's
  textures are waited for while cells are owed, instead of arriving over the next frames.
- The frame drawn at the top of a loop pass shows the pass before: `render_take` marks whether it belongs to the demo
  (not while the game is held); the pass after the rows end finishes the file and ends the run. No sound, no live pad.
- Frame read-back: the renderer's read-back buffer was host-visible memory without `HOST_CACHED` (write-combined on
  NVIDIA): copying a 2160x1440 frame out of it took ~40 ms, the whole render ran at 24 frames a second. With cached memory
  and one reused frame buffer: 173 frames a second (a 42 s demo at 2160x1440 and 240 frames a second in 59 s).
- Before that, at 1280x720: 64 frames a second, because the texture wait slept 1 ms (a 15.6 ms timer tick) every frame;
  it now only waits while cells are owed.

Encoders (Media Foundation's sink writer; NV12 made here, BT.709 limited range, tagged; a decoded frame matches the source
picture within 2 levels, top row first). On this PC (RTX, Windows 11):

| | takes | refuses (`MF_E_INVALIDMEDIATYPE`) |
| --- | --- | --- |
| H.264, NVIDIA MFT | 2560x1440 at 144, 1920x1080 at 240 | 2160x1440 at 240 |
| H.264, Windows' software encoder | 2560x1440 at 120, 3840x2160 at 60 | 1920x1080 at 240, 2160x1440 at 240 |
| H.265, NVIDIA MFT | 2160x1440 at 240, 3840x2160 at 240, 5120x2880 at 120 | |
| H.265 in software | not in Windows 11 here (no mfh265enc.dll) | |
| ffmpeg (libx264) | everything tried | |

So "auto" is H.264 on the graphics card, H.264 in software, H.265, then an ffmpeg.exe if the player has one.

How good the video is, measured: the same 42 s demo rendered through libx264 at a very high rate (600 Mbit/s at
2160x1440 and 240, 300 Mbit/s at 1920x1080 and 60: near-lossless, so the figures are a little low) as the reference, then
`ffmpeg -lavfi psnr / ssim` of each encode against it (luma; 8 s of fast riding for the first table, the whole clip for
the second).

| 2160x1440 at 240, H.265 on the graphics card | file | rate | PSNR | SSIM |
| --- | --- | --- | --- | --- |
| a fixed 56 Mbit/s (the first default: 0.12 bits a pixel, half weight above 60 frames a second) | 281 MB | 56 Mbit/s | 32.9 dB | 0.887 |
| quality 60 (the default) | 1000 MB | 199 Mbit/s | 38.0 dB | 0.954 |
| quality 75 | 1692 MB | 337 Mbit/s | 40.4 dB | 0.973 |
| quality 90 | 2762 MB | 551 Mbit/s | 42.6 dB | |

| 1920x1080 at 60, H.264 | file | rate | PSNR | SSIM |
| --- | --- | --- | --- | --- |
| graphics card, quality 60 | 230 MB | 46 Mbit/s | 35.9 dB | 0.941 |
| Windows' software encoder, quality 60 | 304 MB | 61 Mbit/s | 35.6 dB | 0.936 |
| graphics card, quality 75 | 376 MB | 75 Mbit/s | 37.9 dB | 0.967 |
| Windows' software encoder, quality 75 | 480 MB | 96 Mbit/s | 37.7 dB | 0.964 |

The game's picture is hard on an encoder (ground texture with grain all over the frame, moving fast): a rate that suits
film leaves it soft, which is why the default is a quality (`CODECAPI_AVEncCommonRateControlMode` Quality +
`CODECAPI_AVEncCommonQuality`, handed to the sink writer as encoding parameters; the three Windows encoders here take it
and give about the same picture for the same number) and `--bitrate` is the choice for a small file. An encoder that
refuses the quality settings is opened again with a rate of 0.15 bits a pixel. Quality 60 was chosen by eye too: beside
the reference at full size the ground is a little smoother, nothing else differs.

Speed on this PC: 2160x1440 at about 170 frames a second, 1920x1080 at about 165 (so something other than the picture's
size sets the pace now; not profiled further).

### Not done

- Sound in a video. The mixer and every source run on the wall clock (viewer/src/audio_device.hpp: "one mixer thread pulls
  every open stream at 48 kHz by the wall clock"); an offline render needs them on the game's clock, or a second real-time
  pass that records the sound (`--audio-out wav:`) and is muxed in.
- A state track (the skater's and the props' transforms per tick), so that a demo of another build, or one that no longer
  verifies, can still be watched; and the living world, online players, challenges and their scoring in a demo.
- Props the player dropped or moved before recording are not carried into a demo.
- A page for demos in the launcher.
- Not tested: another PC (a different CPU), runs of several minutes, Normal / Hardcore, custom maps, the park editor.

## To repeat

```
skate3_deck_viewer retail University.skate --physical-skater --hidden --mute-audio --no-controller --physics-mode easy
    --script-input research/demo/clip_long.txt --state-hash --pos-trace 1 [--script-live | --script-realtime] [--living-world]
```

Run it twice and compare the `HASH tick` lines.
