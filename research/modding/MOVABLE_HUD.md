# Movable HUD (`movable-hud`)

User, 2026-12-07: "movable ui elements / you should have a everthing that shows up when a normal gameplay so score could display
trick anylyser basically anything thats on screen when in normal gameplay in any gamemode / ask me with photos if you want it to".

## What the user picked (photo board, 2026-12-07)

The board (numbered photos from hidden runs: free skate with On Screen Help, Party Play 1-Up and S.K.A.T.E.; the session notes
folder `ce-new-mods\hud_elements.png`) and the user's answers:

- Movable: everything in the photos: 1-3 the trick display (trick names, score + multiplier ring, the SWITCH / FAKIE tag) **as one
  block**, 4 the trick analyser, 5 the manual meter, 6 the timer, 7 the score to beat, 8 the leaderboard, 9 the 3-2-1, 10 the centre
  messages, 11 the S.K.A.T.E. trick column; also 15 Hall of Meat's bail score, 18 the online event log and voting, 20 the FPS counter,
  the save icon and the controller cam.
- Not movable: 14 the KILLED IT / OWNED crests, 16 the photo challenge viewfinder, 17 the Spot Battle intro banner (the bar along the
  bottom in the fly-through, `challenge/spotfound`; shown to the user as a photo first).
- Left out ("isnt in comumity edition"): 12 the challenge objective card, 13 the distance meter.
- Added later the same day (user: "erm you missed the music display for movability"): 19 the now-playing popup (main/chyron, the
  card a new song or a Media Controls track brings up), the element "Music Display".
- Editing with controller + mouse; resize, snap to edges and presets (not hiding).

## How it works

- `assets/hud_layout.hpp/.cpp`: the 16 elements (key, name, 16:9 box measured on the photos, how it sits on other aspects), the
  layout the mod sets (`HudPlacement` x, y, scale per element), `place_hud_vertices` and the editor's view.
- An element is moved **after it is drawn**: `place_hud_vertices(element, vertices, first)` moves the vertices it made in UI units (a
  720-line screen as wide as the image) about the centre of its retail box: p' = c + scale (p - c) + (x, y). The movies keep their own
  layout (edge offsets, scripted slides, the DPO bar stacking on the leaderboard's height), only the result moves.
  - Retail HUD movies: `AptPlayer::render` looks the movie up by its .apt path (`hud_element_for_movie`: trickdisplay2, trickanalyser,
    manualmeter, hudtimer, dpo, leaderboardhud, hudcountdown, hudcentral, hudabd, homscoring, hud_online_eventlog2,
    hudonlinevoting; main/chyron, the music display). `AptPlayer::hud_layout = false` keeps a copy out: `HudTimerScreen::place` sets
    it (the demo recording marker's two hudtimer copies).
  - The music display is drawn over the menus too (pause_menu_host.hpp, after the menus), so a moved card stays moved in the pause
    menu; its slide in and out (the movie's intro / outro) happens at the moved place.
  - The game's own drawing: `pause_menu_host.hpp` wraps the FPS counter, the save icon (the corner one, not the centred one over Edit
    Skater) and the controller cam.
  - It also notes the box each element drew (alpha above 2 %, not a whole-screen shape) for the editor; `hud_layout_frame()` (the
    host, before the HUD) starts a frame of them.
- `modding/src/builtin_mods.cpp` `MovableHud`: Layout (Retail, Minimal, Streamer, Custom 1-3), Edit Layout, Snap to Edges, Reset
  Layout; storage `layout`, `snap`, `custom1..3` (`key=x,y,scale;...`, only elements off their place).
- Edit Layout: the mod publishes `HudEditorView` (a box per element, as placed: for a measured element its retail box and what it
  drew together, so the trick display showing only its stance tag keeps its whole box (the first video's editor showed a tiny box
  there); for an INFERRED one what it drew, else its retail box; the card's text; the snap guide). `main.cpp`: the open editor closes the pause stack once, holds the game like the debug camera (`held`; not in an
  online game), takes the pad from the skater and the menu (`hud_editor_has_pad`: open, or closed under 12 frames ago, so the A / B
  that closed it does nothing else), gives the mod pad the mouse and the Lamp Editor's keys (+ - / + for the triggers), and keeps the
  arrow keys from the exposure. `pause_menu_host.hpp render_hud_layout_editor` draws it.
- Snapping only while the element moves (stick, D-pad, drag, size): its left / centre / right edge (top / middle / bottom) to 0, 7.5 %
  (the retail safe frame, main.apt k_SafeFrameLeft 96 of 1280), the middle, 92.5 % and 100 % of the screen within 10 units. The stick
  / mouse position is kept apart from the snapped one so a move goes on past a line; the snapped place is kept when the move ends.
  An element always keeps 24 units on screen.

## Checks

- ctest `mods_builtin` (tests/rendering/mods_check.cpp, "Movable HUD"): the page, the layouts, the vertex move, Edit Layout's stick /
  D-pad / trigger / mouse / snap / Y / A / B, off and on again; the music display (`PauseMenuHost::now_playing_frame_for_test`): a
  new song's card, once its intro is over, is what the editor sees, moved 150 right / 300 up it is drawn there at its own size, and
  it still goes away on its own.

## Video

2026-12-07 (user: "make a test folder also record a video showing it"): SKATE3_CAPTURE_VIDEO + SKATE3_CAPTURE_REALTIME=1 hidden runs
(30 frames a second, real time) of the dev build: free skate at University (a line with the retail HUD; pause > Options > Mods >
Movable HUD > Edit Layout via --menu-input; RT on the trick display, a mouse drag (lamp-pointer) that snaps it into the top-left
safe corner, RB + the stick + LT on the trick analyser, a drag of the leaderboard's box to the top right; A; the line again), then a
Party Play 1-Up with that Custom 1. --menu-input frames are presented frames; the script's ticks stop while the menu / editor hold
the game.

## Open

- An element that has not been on screen this session shows its photo-measured box (the Hall of Meat score, the online log and vote,
  the save icon and the controller cam were not captured: INFERRED boxes; the music display's is its resting card drawn headless,
  82, 523, 382 x 128) until it is drawn once.
- The editor shows what is on screen when it opens; it does not bring up an element of another mode to place it. The music display
  shows only for a few seconds after a new song: until one has played this session the editor shows its box from the headless
  drawing.
