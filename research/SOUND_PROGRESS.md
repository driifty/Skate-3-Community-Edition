# Sound: running progress log (branch `sounds`)

Multi-day task (user, 2026-11-09: "start a agent thats full implementing sounds"): the game's sound,
complete and the way TU3 does it. This file is the running log: what is done, what works, how it was
checked, what is next. Newest entry first under "Log". Detailed older evidence stays in
`SOUND_SYSTEM_CONTINUATION.md`, `AUDIO_EVENT_COVERAGE.md` and `PLAYER_FOOTSTEP_AUDIO.md`.

Setup: worktree `..\skate3-sounds` (junctions `private`, `work`, `research\private`, `src\generated` to
the main checkout); build `skate 3 cpp\.TESTING BUILDS\builds\sounds` (VS 2022 generator, Release,
`--parallel 4`, idle priority). IDA: copy `research\private\tu3\symbols\sk83_tu3-sounds.i64`, script
`sounds_dump.py` (same env interface as `cheats_dump.py`), outputs in `symbols\sounds\<run>\`.

## Rules for this work (from the brief)

- TU3 code and data only; record RECOVERED / INFERRED / PROVISIONAL. The Rust `skate-audio` crate is
  NOT an audio reference (user 2026-11-02, PROJECT_MEMORY).
- Never play sound on the user's speakers in tests: `--audio-out null` or `--audio-out wav:<file>`.
- Hidden viewer runs: `--hidden --no-controller`, scratch `--profile-dir` / `--career-progress-save`
  copies, Easy, one at a time, idle priority. Builds `--parallel 4`, `ctest -j 4`, idle priority.
- Decoded audio and banks stay in ignored `private/`. Commit only on `sounds`; never merge or push.

## Findings (2026-11-09)

### Backend

- TU3 (names in the partial-symbol IDB, `symbols\sounds\names1\log.txt`): EA RenderWare Audio Core
  (`rw::audio::core`: `System`, `Dac`, `SndPlayer1`, `GenericPlayer`, `EaXmaDec`, `Layer3Dec` /
  `EALayer3Core`, `ReverbModel1`, `Fir64`, `TimeStretch`) under the game layer `Sk8::Audio`
  (`AudioSystem`, `AudioCore`, `AudioAssetManager`, `MusicSystem` / `MusicCore`, `SpeechSystem`,
  `EmitterSystem` / `Sk8EmitterSystem`, `GlobalEffects`, `NFSMixMap`, and the `SFXObj_*` owners:
  SkateBoard, Contacts, Wheels, Tricks, Clothing, OffBoard, Collision, HandGrabs, Cracks, Whoosh,
  SenseOfSpeed, Ambience, Crowd, Reverb, Emitter, Speaker, Dynamic, Moving, PedestrianSFX /
  PedestrianSpeech, TrafficEngine, Bloom, NIS; controllers SFXCTL_PlayerPhysics / SFXCTL_3DObjPos).
  Music: `Path::PathTrackRWAudioCore*` (EA PathFinder: the `.mpf` project + `.mus` EALayer3 streams)
  driven by `Sk8::Audio::MusicSystem`; Music Player FE is `Sk8::FE::MusicPlayerCmdTranslator`.
  Replay Editor audio channels: `ICELITEUserChannelAudio{Music,Effect,Post,Speech}`.
- C++ port: no shared mixer. Each feature renders its own PCM and opens its own WinMM `waveOut`
  device (`grain_audio_output.hpp` BoardRollingAudio + AEMS class mixer, `aems_flip_audio.hpp`,
  `contacts_audio_stream.hpp`, `world_ambience_output.hpp`, `startup_fe_sound.hpp` FE one-shots (one
  device per one-shot) and press-start bed, `startup_movie.hpp`). MixMap (`mixmap_*.hpp`) is a full
  port of the retail `.mxb` graph; AEMS / Splice evaluators exist per class. All are created in
  `tools/deck_viewer/main.cpp` (~2040-2160) and ticked ~6580-6770; FE in `pause_menu_host.hpp`.

### What decodes

- `tools/prepare_audio.py GAME` runs 14 steps with the pinned vgmstream r2117 (zip SHA-256
  `6c4a8a38...dc6c`) and `skate3_big_extract`: grains (14), collision banks (Skate_Collisions,
  Skate_Metal, HOM_Set_1), sk8_foley, flip-tricks, cloth-tricks, grinds, foot-drag, squeaks,
  wheel-skid, footsteps, board-scrapes, board-rolling (4 Class_rolling banks), ambience (24 beds),
  startup (sk8_menu 63 + press-start bed). `tools/prepare_audio_regions.py` packs the ambience region
  trees from `private/livingworld/<district>.regions.json`.
- Not decoded / no reader at all: music (`audio/music/{Game,World,Ipod}_Stream.mus` + `game.mpf`,
  `world.mpf`, `ipod.mpf`, `overlays.big`), localized speech (`audio/<lang>/`), `post.big`,
  `wheels.big`, the other ~360 AEMS banks (HOM sets 2-5, traffic, peds, emitters, treatments...).

### Which events fire (C++ today; per `AUDIO_EVENT_COVERAGE.md`, last real work 2026-11-02)

- Wired: FE nav up/down + A select (sk8_menu); continuous rolling grains; Class_rolling texture;
  takeoff pop / ollie; landing impact, per-wheel touchdown, surface-pair; push-foot plant; foot-board
  taps / scuffs; dark-catch foot catch; Class_Flips + cloth A/B; grind loop + on/off; foot drag;
  wheel squeaks; wheel skid; c_board_slide; off-board footsteps (shoe AEMS) + jump / apex; region
  ambience beds (University, DownTown, Industrial).
- Absent: seams, sense-of-speed wind / rattles, body slide, cloth falls / flaps, Treatment / long air,
  body / deck / bail collisions, hand grabs, whoosh, cracks, map emitters / crowd / speakers, peds,
  NPC skaters, traffic, speech / announcer, music, Music Player playback, FE back / tab / most of
  the 237 FE records, marker (cellphone) cues, Replay Editor audio, shared buses / reverb / eEQ.

### Why the playtest is silent ("Audio is off in this setup, same as the current playtest")

- No mute flag is involved (`launch.bat` passes no `--mute-audio`). Every gameplay output is created
  only when its decoded folder `private/game-audio/<x>` exists and `<game-data>/../audio/audiofiles.big`
  exists; otherwise it prints `... unavailable` and the game runs silent.
- On this machine `private/game-audio` did not exist (the earlier decode lived on the old G: drive),
  and `private/tools/vgmstream` was gone too. The playtest ships neither `game-audio` nor
  `audio/audiofiles.big` (`--game-data private\game-data\big` has only big/), so it is silent too.
- FE menu sounds: the default decoded folder was `%USERPROFILE%\Documents\Codex\private\startup-audio\
  sk8_menu` (does not exist here); `private/startup-audio/sk8_menu` (which exists) was never tried.

### Why the Music Player plays nothing

- `MusicPlayerScreen` (`assets/src/pause_submenus.cpp` ~355-420) is a UI shell over the settings
  (playlist flags, music volume); song names are placeholders because `ipod.mpf` is not decoded.
  There is no `.mpf` / `.mus` reader, no EALayer3 decoder use and no music stream player in the tree.

## Plan (order from the brief)

1. Audio on end to end in normal play: decoded data present, FE path fixed, one switch for test
   output (`--audio-out`), check every output starts and renders in a hidden run.
2. Skating: wheels by surface/speed, push, pop, landings, grinds/slides, bails, board hits.
3. FE / UI: menus, popups, Replay Editor.
4. Music: PathFinder `.mpf` + EALayer3 `.mus` streams, MusicSystem, Music Player.
5. Ambient / world / living world.
6. Marker-teleport TV static. Ids (marker-static session via the coordinator, 2026-11-09; not yet
   re-checked here): TU3 `UpdateSessionMarker` 82898FC8 calls `GlobalFEPlaySound` with 0xB91C828F
   (marker placed), 0xB602918C (placing refused), 0xD28F7F21 (teleport). That function plays nothing
   for the hold itself (the static hiss); if TU3 has one, look at the listeners of
   `cMsgTeleportEffectAmount` 0xFAF37902 (untraced; cf. the Treatment teleport-amount crackle in
   AUDIO_EVENT_COVERAGE.md). Visual: branch `marker-static` 80b0372, `research/SESSION_MARKER.md`
   "The noise pass" on that branch.
7. `.TESTING BUILDS\sounds.bat` once something is audible (sound ON, save copy, no --hidden).

## Log

### 2026-11-09 — setup, findings, data, test output

- Done: worktree / junctions / build dir reused; full Release build of the untouched branch: OK.
- Done: pinned vgmstream copied from `recomp build\data\tools\vgmstream-win64.zip` (hash matches the
  pin) to `private\tools\vgmstream`; `python -B tools\prepare_audio.py "..\skate 3 data\game"` with
  `SKATE3_BIG_EXTRACT=build-main\...\skate3_big_extract.exe`: 14/14 steps OK. Region packs for
  University / DownTown / Industrial written with `prepare_audio_regions.py` (151 / 123 / 267 tiles).
- Done (WIP commit, builds, NOT yet run-verified): `viewer/src/audio_device.hpp` adds
  `--audio-out device|null|wav:<path>` (also env `SKATE3_AUDIO_OUT`). All six WinMM outputs now call
  `s3_waveOut*` (same signatures): `device` forwards to WinMM unchanged; `null` / `wav:` emulate the
  WinMM buffers and one wall-clock mixer pulls every stream into a 48 kHz 5.1 PCM16 WAV (FL FR FC LFE
  BL BR) and prints `AUDIO_OUT mode=... streams_opened= frames= seconds= nonzero_frames= peak= rms=`
  at exit. FE default sample folder now tries `private/startup-audio/sk8_menu` first.
  `tools/audio_wav_report.py FILE.wav` prints length, per-channel peak / RMS and a timeline.
  Deck viewer rebuilt (Release, exit 0). ctest not run yet on this change.
- Hidden run `run1` (University, `--advance-ticks 60 --script-input
  tools\deck_viewer\scripts\ride_ollie_kickflip.txt --script-ticks 600 --audio-out wav:...`; runner
  `scratchpad\run_hidden.ps1`: idle priority, save copy, 400 s self-kill; scratchpad is per-session,
  so rewrite it). WORKS: every output started (FE_AUDIO from `private/startup-audio/sk8_menu`,
  FE_MIXMAP master 14568, BOARD_AUDIO (unresolved wood_ply_soft, as before), AEMS_ROLLING, EQ_BUS0,
  COLLISION_AUDIO, AEMS_TRICKS, AEMS_SHOES, AEMS_GRIND, AEMS_FOOT_DRAG, AEMS_SQUEAKS,
  AEMS_WHEEL_SKID, AEMS_BOARD_SLIDE, WORLD_AMBIENCE); `SCRIPT_DONE launches=2 landings=3`,
  `SHUTDOWN clean ... validation_messages=0`. WAV: 6 ch 48 kHz, sound from 2 s on, peaks FR / FC
  -18 dBFS, RMS about -48 dBFS, LFE silent (as designed).
- BUG (first thing tomorrow): with `--audio-out wav:` the process did NOT exit after `SHUTDOWN clean`
  (the mixer kept writing: WAV reached 353 s; the runner killed its own PID at 400 s, so no
  `AUDIO_OUT` summary line). Something in teardown waits on a virtual stream: look for a destructor
  that loops until `WHDR_DONE` / a `close` that returns `WAVERR_STILLPLAYING` in the emulation
  (FE one-shots `FrontendSound::close`, movie, AmbienceBed, BoardRollingAudio release). Attach a
  debugger or add a teardown trace; also try `--audio-out null` and the default device path for
  comparison (device path is unchanged code, so it should still exit).

### Next (pick up here)

0. Fix the exit hang above, rerun `run1`, read the `AUDIO_OUT` line.
1. Run the hidden ride with `--audio-out wav:` and check: every `*_AUDIO ready` / `AEMS_* ready` /
   `WORLD_AMBIENCE ready` / `FE_AUDIO ready` line, the per-event logs (pop, landing, touchdown,
   AEMS_ROLLING, Class_Flips), the `AUDIO_OUT` summary, then `audio_wav_report.py` on the WAV.
   Fix whatever does not start. Then a menu run (`--menu-input`) for FE cues.
2. ctest -j 4 in the build dir (expect 162; rerun `animation_pose_stock` alone if it flakes).
3. Commit, then `.TESTING BUILDS\sounds.bat` (modelled on `cheat-codes.bat` / playtest
   `_internal\launch.bat`; sound ON, save copy in `builds\sounds\test-data`, no `--hidden`).
4. Then list item 2 (skating sounds) against TU3: `Sk8::Audio::SFXObj_*` in the IDB copy.
