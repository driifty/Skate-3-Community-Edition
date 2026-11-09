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
6. Marker-teleport TV static (event ids from branch `marker-static`'s HANDOFF entry).
7. `.TESTING BUILDS\sounds.bat` once something is audible (sound ON, save copy, no --hidden).

## Log

### 2026-11-09 — setup, findings, data, test output

- Done: worktree / junctions / build dir reused; full Release build of the untouched branch: OK.
- Done: pinned vgmstream copied from `recomp build\data\tools\vgmstream-win64.zip` (hash matches the
  pin) to `private\tools\vgmstream`; `python -B tools\prepare_audio.py "..\skate 3 data\game"` with
  `SKATE3_BIG_EXTRACT=build-main\...\skate3_big_extract.exe`: 14/14 steps OK. Region packs for
  University / DownTown / Industrial written with `prepare_audio_regions.py` (151 / 123 / 267 tiles).
- In progress: `viewer/src/audio_device.hpp` (`--audio-out device|null|wav:<path>`,
  `SKATE3_AUDIO_OUT`), all six WinMM outputs routed through it; FE default folder fix;
  `tools/audio_wav_report.py` (levels / timeline of a dumped WAV).
