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

## 16:9 HUD Area (2026-12-09)

User: "the widescreen fix breaks with the ui placement where its supposed to be 16:9 which it is when it loads in firstly its fine
however when going into a challenge n shi, can we make it so the area for rendering UI elements can be forced to 16:9 in the hud
location UI".

- Cause: the widescreen fix gives the gameplay HUD movies `_global.Screen_EdgeOffset` = `apt_hud_edge_offset()` (negative on a
  screen wider than 16:9: their edge clips go out to the screen edges), and the movies read it when they are built and shown. The
  first scene's HUD is laid out for the configured window (main.cpp: `set_apt_screen` before the viewer exists; default 1600x900,
  16:9: offset 0). A window that then changes shape (maximised on a 2560x1440 monitor: about 2560x1369 inside, offset -28; dragged
  wider; Alt+Enter on an ultrawide) gives a HUD shown later (a challenge's leaderboard, timer, score to beat) the new offset, so it
  sits further out than the free skate HUD. Not reproduced on the user's PC (no log asked for); the arithmetic is in
  rendering_tests.
- The switch: Movable HUD's page, **16:9 HUD Area** (after Snap to Edges), **on by default**, storage `area_16_9`.
  `assets::set_apt_hud_16_9` (apt_renderer): on, `apt_hud_edge_offset()` follows the menus' rule (`apt_screen_edge_offset`: 0 on a
  wider screen, so the HUD stays in the centred 16:9 frame; TU3's own positive offset below 16:9, e.g. 136 at 4:3). The mod off: the
  switch is off (the widescreen fix as before).
- `assets::hud_area()` (hud_layout): the HUD's area {left, width}: the centred 16:9 frame on a wider screen with the switch on, else
  the whole screen. The game's own drawing at a screen edge (FPS counter, controller cam: side -2 / +2) is moved to the area's edge in
  `place_hud_vertices` (before its box is noted: that is its retail place now); `hud_retail_box` puts them there too. The save icon
  follows the offset already.
- Edit Layout: snap lines (edges, 7.5 %, middle) and the 24 units kept on screen are the area's; the editor dims the sides outside it
  and draws its edges (`HudEditorView::area`).
- `PauseMenuHost::update_hud_edge` (each frame, as `update_hud_style`): the switch flipped where it changes the offset: the HUD screens
  (`build_hud_screens`) are built again, so the change shows at once. A window changing shape alone does not rebuild them (with the
  switch off the old mismatch is still possible).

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
