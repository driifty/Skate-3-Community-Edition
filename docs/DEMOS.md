# Demo files: record a run, play it back, render it to video

A demo (`.s3demo`) is a recording of what you did, not of what was on screen: the pad of every 60 Hz tick. Playing it
re-runs the game from the same start with those inputs, so the playback is the run itself, and it can be drawn again at
any size and frame rate. Each tick also carries a checksum of the board and the skater's body, so the game can tell
whether a demo plays back exactly as it was recorded (a clip that was edited, or made with changed physics, does not).

The measurements and the design are in `research/DEMO_FILES.md`.

## Record

Press **F9** while skating. The game starts again at the spot where you stand, facing the same way, and records from
there; the centre of the screen says "Recording demo". Press **F9** again to finish: "Demo saved" and its length.

- The file is `demos\<map>-<date>-<time>.s3demo` beside `skate 3.exe` (the dev viewer: `local\demos` in its working
  folder).
- The restart is the price of an exact playback: a demo has to begin the way a freshly started game begins.
- Pedestrians, traffic and the skaters riding around stay as you have them, and they play back with the demo (the game
  runs them in step with its ticks). Players you called with Call Skater and a mission's leader are not in a demo yet.
  Street props (bins, cones, bike racks) are there, each where the map has it, and can be knocked around; whether the
  map's street props are on at all (`world_dmos` in config.ini) is kept in the demo.
- The session marker works and is recorded.
- Not in an online game or Party Play: there F9 only says "Demos record in Free Skate" (the restart would leave the
  session).

## Play

```
skate 3.exe clip.s3demo
```

or drop the file on `skate 3.exe`. The game loads the demo's map, play mode, spot and skater (his look and stats are in
the file) and plays it. At the end the screen says "Demo ended: verified" (every tick matched the recording) or "not
verified", and you are skating from where it stopped. Nothing done in a game that played a demo is saved: it is the
demo's skater and run, not yours. Start the game normally to play your own.

To check a clip without watching it (for a leaderboard or a contest):

```
skate 3.exe -demo-verify clip.s3demo
```

Nothing to watch: it runs as fast as the PC can, says what it found, and ends with exit code 0 (the run reproduces the
recording bit for bit) or 2 (it does not; the first tick that differs is in the message and in `gamedata\last_run.log`).
With `--hidden` it shows nothing at all, for scripts.

## Render to video

```
skate 3.exe -demo-play --render 2160x1440 -fps 240 -o "some/output/folder/video.mp4" clip.s3demo
```

The game draws every frame of the video at that size, however long each takes. A PC that plays the game at 720p and 60
frames a second still makes a 2160x1440 video at 240: it just takes longer than the clip lasts. The window shows the
frames as they are drawn and its title the progress; a box says when the video is written.

The video has the game's sound, in step with the picture however slowly the frames are drawn: the sound is mixed by
the video's clock, not the real one, and nothing plays through the speakers while it renders. It is the sound as your
own sound settings have it (music and effects volumes).

| Option | Meaning | Default |
| --- | --- | --- |
| `--render WIDTHxHEIGHT` | the video's size (every pass renders at it; nothing is upscaled) | `1920x1080` |
| `-fps N` | frames a second | `60` |
| `-o FILE` | the video | the demo's name with `.mp4`, beside the demo |
| `--quality N` | 1 to 100: how close each frame is to the game's picture; the file is as large as that takes | `60` |
| `--bitrate MBIT` | a fixed rate in megabits a second instead of a quality | off |
| `--encoder NAME` | `auto`, `h264`, `software`, `hevc` or `ffmpeg` | `auto` |
| `--no-hud` | the scene alone, without the game's HUD | off |
| `--no-sound` | the picture alone | off |

One dash or two both work, and the `.s3demo` may stand anywhere on the line.

**File size.** By quality, a video is as large as its picture needs, and a fast game picture full of ground texture needs
a lot: a 42 second demo is about 230 MB at 1920x1080 and 60 frames a second, and about 1 GB at 2160x1440 and 240. That
is footage to edit. For a small file to post, give a rate instead: `--bitrate 12`.

**Encoders.** `auto` uses what Windows has: H.264 on the graphics card, H.264 in software, then H.265. H.264 stops at
about 2560x1440 at 144 or 1920x1080 at 240 frames a second; above that the video is written as H.265, which needs a
graphics card with an H.265 encoder (most cards from about 2016 on; Windows 11 has no software one). An H.265 `.mp4` plays
in VLC and imports into video editors; Windows' own player wants the "HEVC Video Extensions" from the Store. With
`ffmpeg.exe` beside `skate 3.exe` or on PATH, `--encoder ffmpeg` writes H.264 (libx264) at any size and rate, into
whatever container the file's name ends in; with neither Windows encoder able to take a size and rate, `auto` uses it too.

The colours are BT.709, limited range, tagged in the file. The sound is AAC, 48 kHz stereo, 192 kbit/s (with
`--encoder ffmpeg`, ffmpeg's AAC is added when the picture is finished).

## What a demo holds

A text file: a header (the game's build, the map, the play mode, the start spot and heading, the skater's look, and his
set-up: truck tightness, wheel hardness, stance, style, posture, gestures, plus the game settings that change physics)
and a line per tick (the pad, the camera's facing for walking, the checksum), plus the teleports that were asked for
from outside the simulation (session marker, menu). About 8 KB a second. A playback uses the file's skater and set-up,
never the ones of the PC it plays on.

## Limits

- A demo plays back exactly only on the build that recorded it: any change to the physics changes the run. The header
  names the build.
- Other PCs: the same exe should give the same run, but that is not yet tested across different processors.
- The career's sign-up characters stand in the world where your career progress puts them, and pedestrians react to
  them: for now a demo with the living world plays back exactly only on a save with the same career progress.
- Not recorded yet: called skaters; online play; challenges and their scoring; props you dropped
  or moved before recording.
- The camera is the game's own, run again during playback with the camera options of the PC that plays the demo.
