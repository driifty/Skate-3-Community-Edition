# Media Controls (built-in mod): the game's music controls drive Windows' media session

Status (2026-11-26, branch `media-controls`): built clean (/W4 /WX), ctest `--preset game` 225 / 225 in the worktree's
build/game (Release; `online_play_pose` is not registered there: no stock SkaterPresentationDB.abin). Hidden smoke run
(University, `--mod media-controls=on`, a virtual pad holding LB with A / D-pad taps): `MEDIA connected to Windows media
sessions (read only: a hidden test run)`, `QUICK_MENU play/pause (Windows media, LB + A)`, `MEDIA play/pause: nothing is
playing in Windows (no media session)` (nothing played on the PC, so the D-pad rows stayed hidden).

Fake-session run (2026-11-26, see "Test runs"): with `skate3_fake_media_session` as the only media session and
`--media-send`, the game read `Fake Track One - Test Artist A` (popup and music rows on at load), and LB + A paused and
resumed it (popup again on the resume), D-pad Right / Left skipped forward and back (popup per track); the fake logged each
Pause / Play / Next / Previous. That run found a 7-frame D-pad tap skipping two tracks (the rows' 12-tick repeat pulse at
the hidden run's frame rate): the Windows music now takes one track a press, no repeat (a 60-frame hold: one skip). A run
without `--media-send` logged both commands as "not sent (a hidden test run)" and the fake got none; when the fake quit,
`MEDIA no media session in Windows` and `QUICK_MENU music rows off`. ctest `--preset game` 226 / 226.

User hand test (2026-11-26, build 274672, YouTube Music): "works prefectly"; asked for the A button in the quick menu's list
("the button doesnt actually show up in that list") and the album cover in the popup ("pretty sure windows give you acess to
the album cover so render it there too"). Both added (below). Read-only hidden run with the user's YouTube Music playing
(the fake refuses to start beside a real session; nothing was sent): `QUICK_MENU play/pause row on`, `MEDIA album cover for
Under Pressure`, `CHYRON display (state 1) with the album cover`; the screenshot shows six rows ending in "(A) Pause Music"
and the Under Pressure cover upright in the card's left square. ctest 226 / 226; test folder refreshed to build 962793
(`media_controls = on` kept).

Note: this checkout and the CE test folders have no decoded soundtrack (`MUSIC unavailable: needs private/game-audio/music`),
so the game's own music does not play there at all; Game Music (the mute) could not be heard or measured.

User, 2026-11-26: "yk the windows playing protocol that lets you have multimedia keys, have it pull from that and let
skate 3s music controls control windows multi media add LB + A to to pause".

Everything here is HOST (Community Edition). Nothing of it is in TU3; the game's own quick menu, its sounds and its
now-playing popup are reused unchanged.

## What Windows offers

The "playing protocol" is the System Media Transport Controls (SMTC): an app that plays media registers a session, and
Windows shows it in the volume flyout and routes the keyboard's media keys to it. Another process reads and drives those
sessions through WinRT `Windows.Media.Control` (Windows 10 1809+):

- `GlobalSystemMediaTransportControlsSessionManager::RequestAsync()`, then `GetCurrentSession()`: the session Windows
  considers current (the one the media keys reach).
- `session.TryGetMediaPropertiesAsync()`: `Title`, `Artist`, `AlbumTitle` (and a thumbnail, not used).
- `session.GetPlaybackInfo()`: `PlaybackStatus` (Playing / Paused / Stopped ...) and `Controls` (which commands the app
  takes).
- `TryTogglePlayPauseAsync`, `TrySkipNextAsync`, `TrySkipPreviousAsync`.

The calls are asynchronous and answered by the other app's process, so they can take a while or not come back.

## How it is built

- `modding/src/windows_media.cpp` (`modding/include/skate3/modding/windows_media.hpp`): a worker thread in the
  multi-threaded apartment owns the session manager. Twice a second (150 ms after a command) it reads the current
  session into a copy the main thread takes under a mutex (`windows_media::now()`); commands are queued
  (`windows_media::send`). Every waiting call has a bound (`wait_for`: 3 s for the manager, 2 s for properties and
  commands) so closing joins quickly. The manager is asked again every 5 s until Windows gives one. C++/WinRT from the
  Windows SDK (header-only), linked through `runtimeobject.lib`. `track` counts title / artist changes (a new track to
  announce).
- The mod (`MediaControls` in `builtin_mods.cpp`, id `media-controls`, key `media_controls`, off by default) owns only
  the switch and its rows, and publishes `modding::media_controls()` (`on`, `game_music` 0 Muted / 1 When Paused / 2 On,
  `popup`). Saved keys in `local/mod-data/media-controls/storage.txt`: `game_music` (1-based), `popup`.
- `tools/deck_viewer/main.cpp`:
  - each frame: opens the connection while `media_controls().on`, closes it otherwise, prints its `MEDIA ...` lines;
  - the pad read: with LB held and no menu, Free Skate menu, chat, challenge modal, Lamp Editor or debug camera, A is
    recorded as `media_lb_a` and taken out of the frame's pads (the skater does not push on it);
  - the LB quick menu: the music rows show while Windows has a session; D-pad Left = previous track, D-pad Right = next
    track (the rows' own sounds; one command a press, not the rows' 12-tick repeat), LB + A edge = play / pause (fe select
    sound 0xEA167A71);
  - the music block: the game's soundtrack level is multiplied by 0 (Muted), by 0 while Windows plays (When Paused, a
    half-second fade either way) or 1. The game's own Music Player popup is skipped while its music is silenced;
  - the now-playing popup (`PauseMenuHost::show_now_playing`, the retail chyron) for a new Windows track or a resume,
    held back while a menu or the Replay Editor is up.
- The A row (`assets/src/phone_list.cpp`, `PhoneListModel::play_pause` / `music_playing`). hud2/hudphonelist has six rows
  in every layout (`mcQuickMenu.mQuickOpen.text0..5` / `mButton0..5`; unused ones at alpha 0) and UpdateMainMenu picks its
  layout `gotoAndPlay(String(n))` from n = 3 + 2 (GetPhoneListCanShowMusicOption) + 1 (GetPhoneListCanResetAllObjectsOption):
  "5" in the open world. With the A row the host answers the reset question true, so the movie lays out "6" (row 3 = Y
  Reset All Props, rows 4 / 5 = the music rows); right after, rows 3..5 are relabelled through the movie's own fields and
  glyphs: text3 = `ID_SESSIONMARKER_PREVTRACK` + `DPad_Left_hud`, text4 = `ID_SESSIONMARKER_NEXTTRACK` + `DPad_Right_hud`,
  text5 = `#Pause Music` / `#Play Music` + `A_hud` (`mButtonN.SetButtonType`). A change of the playing state only relabels
  (`PhoneListScreen::relabel`, no SetState). In a skate park world the reset row is real and all six rows are used: no A row
  there (LB + A still works). Layout read from a one-off dump of the instance tree (2026-11-26).
- The album cover. The worker reads the session's `Thumbnail` with the title and decodes it with
  `Windows.Graphics.Imaging.BitmapDecoder` (Fant scaling so the short side is 256, the middle 256 x 256 cut out, RGBA8 top
  down; `NowPlaying::cover` / `cover_serial`); it looks again 1.5 s and 3 s later and on every look while there is none (3 s),
  since an app may set the picture after the title. main.cpp puts a new picture in `PauseMenuHost::album_art_slot()` (a
  reserved 256 x 256 UI texture, `update_ui_texture`) and `show_now_playing(..., cover)` tells the chyron. The chyron
  (main/chyron; dump: mcChyron at 82, 523 on the 1280 x 720 stage; the inner panel's left dark box 7..95 x 24..104; the EA
  logo a sprite at 49, 64 holding one shape, a single quad of a 64 x 32 texture) draws the cover in the logo's place through
  `AptHost::shape_override` (new: the Apt renderer asks the host before drawing a shape, with the same `place` mapping and
  alpha a custom control gets): a 72 x 72 square at the box's centre in the logo shape's own units, so it slides with the
  card. Without a cover (or for the game's own songs) the EA logo shows.

## Test runs

A `--hidden` run opens the connection read only (`windows_media::open(false)`): commands are logged as "not sent (a
hidden test run)", so an automated run never pauses or skips the music of whoever is at the PC. `mods_builtin` never
opens the connection (the mod does not; it checks that). Hidden runs read no real pad either, so LB + A comes only from
scripted input.

To test the commands, play our own silent session and let the hidden run send:

- `skate3_fake_media_session` (`tools/media_session_fake/fake_media_session.cpp`, not built by default:
  `cmake --build <dir> --config Release --target skate3_fake_media_session`): a hidden window's SMTC session, no audio,
  "Fake Track One / Two / Three" by "Test Artist A / B / C" with made-up 96 x 64 covers (red / green / blue, a white
  diagonal, a yellow mark at the top left of the middle square: crop and orientation), answering Play / Pause / Next / Previous and printing
  `FAKE ...` lines. It lists the sessions Windows already has first and exits (code 2) if there is any, so it only runs
  when nothing else is playing; start it, wait a second or two, then the game.
- `--media-send` (deck viewer): the mod sends its commands even in a `--hidden` run. Only with the fake session running.
- The 2026-11-26 run: `retail University.skate --physical-skater --hidden --mute-audio --physics-mode easy --profile-dir
  <scratch> --career-progress-save <scratch> --mod media-controls=on --media-send --virtual-pad ds4 --virtual-pad-input
  600-2400:l1,900-906:l1+cross,1150-1156:l1+cross,1400-1406:l1+right,1700-1706:l1+left --frames 2600`.

## Not done / open

- Not seen yet: a cover that arrives after its popup (put on the card already up), the fake's covers with next / previous
  (the fake refuses to run while the user's own player is open), the A row's absence in a skate park world.
- The Music Player screen (pause menu) still edits the game's own playlist; it does not show the Windows track.
- "Previous" is the app's: most apps restart the song when it is a few seconds in. A real "restart" would be
  `TryChangePlaybackPositionAsync(0)`, which few apps support.
- Not seen by hand yet: Spotify, a browser tab, two apps playing at once (Windows picks the current session).
