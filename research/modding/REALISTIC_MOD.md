# Realistic Mod: design, hooks and measurements (2026-12-03, branch `realistic-mod`)

User, 2026-12-03 (through the CE main session): "make a full skatexl mod style physics sliders including manual catch, grind
maginitisation animation speed controller with the ability to set it so that the speed of the flick effects, have all this packed into a
new mod called realistic mod", "add anything else as a toggle or slider you think could make the game more realistic towards a sxl style
game but keep the flickit system no 2 analog stick bullshit". Players' page: docs/MODDING.md "Realistic Mod". Everything here is HOST.

## Shape

- `include/skate3/realistic_tuning.hpp`: `RealisticTuning`, every default the stock game, `on` false = stock whatever the fields say.
  Its text form (`to_text` / `from_text`): `off`, or `on` plus the fields that differ from stock as `key=<8 hex digits of the float>`.
- `modding/src/realistic_mod.cpp` + `builtin_mods.cpp` `RealisticMod`: the page (Game Settings > Mods > Realistic Mod: Physics, Tricks &
  Catch, Grinds, Assists, Camera, Presets), the saved values (`local/mod-data/realistic-mod/storage.txt`), the request
  (`modding::realistic_request()`). Off by default (`realistic_mod = off` in config.ini).
- `tools/deck_viewer/main.cpp` `realistic_sync` (before every tick, at the top of `control_tick`) decides the tuning the tick runs with
  (`realistic_now`) and `realistic_apply` puts it into the player's objects, each value from a stock copy:
  - live play: the mod's request (or the `--realistic` test switch); **online (signed in or in a game): always stock**. Each client
    simulates only its own skater and sends poses (research/ONLINE.md), and the protocol is the Rust port's: no settings handshake
    can be added without the server, so a tuned skater is never allowed online.
  - a played demo / TAS run: the file's `set realistic <text>` (no line = stock: an old demo or one made without the mod) and its
    `set realistic_changes <tick>=<text>|...`, each change before its tick. The PC's own mod is never read in a playback.
  - a change in live play (a row moved in the pause menu) is applied before the next tick and added to the history's header
    (`History::set_setting`), so every clip (F9 / F10, the Replay Editor's Validate / Render) that crosses it plays back with it. Nothing
    is marked unverifiable for it.
  - a new TAS run pins the tuning it starts with (`set realistic`, no changes): the sealed core stores the start text as it is.
- Reda, the Party Play ghosts, the living world and the `*_vs_rust` tests never see it: the hooks are setters on the player's
  `DeckLab`, `GraphSkater`, `CameraRig`, `PhysicsAirTrajectory` and copies of settings main.cpp owns; no shared kernel changed its maths.

## Hooks (stock = the stock value / arithmetic, untouched)

| Setting | Where | What it scales |
| --- | --- | --- |
| Gravity | `DeckLab::set_realistic` (simulation words 36..38 for the board and skater bodies; external bodies keep the stock words), `PhysicsAirTrajectory::set_gravity_scale` (the COM trajectory's 822F8B40), main.cpp Processed2648 (`realistic_gravity_y`) and the profile gravity the foot plant / wipeout predictions read | the world's pull on the player. The pop kernel (82D93618) computes its speed from g and its target height, so heavier gravity keeps the pop height and shortens the air time |
| Pop Height | `DeckLab::launch_jump`: the jump velocity's component along the filtered ground normal (Processed576) x sqrt(pop), before main.cpp reads the jump (the selector's launch uses it) | the rise an ollie / nollie adds (x pop). A first version scaled v_jump - v_deck: the ollie animation already lifts the deck at ~2.25 m/s when the jump event fires, so pop x2 gave only x1.2 |
| Push Strength | ground settings `propulsion.mode_speed_changes` (MaxPushDVStart / End) | a push's speed gain per tick |
| Top Speed | `propulsion.maximum_pushable_speed` (MaxPushableSpeed) | the speed pushes stop adding to |
| Rolling Friction | `speed.surface_friction` (FrictionVsSpeedNew) and `no_input_friction` curves (y x) | how fast the board slows while rolling |
| Carve Response | GraphSkater steering `general_scalar` (both copies) | the truck tilt for a stick angle |
| Air Spin Speed | the graph's `AirReckoningSettings::host_spin_scale`: x Reckoning1572 (the spin speed the air states turn the heading by, after BodySpin's dynamics) | how fast the body (and the board with it) spins in the air. A first version scaled MaxSpinSpeed: no effect on a left-stick spin, which BodySpin drives from the processed stick (`physical_body_spin`) |
| Board Weight | trick clip rate / weight | heavier board, slower flips |
| Landing Tolerance | the player's wipeout `bad_landing_scale` per mode (below 100 %: the bad-landing check runs in every mode) and `max_deck_error` | the landing angle / impact / deck error a landing may have |
| Powerslide Friction | SlideStock `materials` (the surface's WheelStaticFriction / WheelDynamicFriction that SlideGround puts on the four wheels, 82D3A900) and `speed_to_force` (Powerslide_SpeedToForce), every surface | how hard a powerslide brakes. A first version scaled only Powerslide_SpeedToForce: no change in the slide's speed loss (the wheels' contact friction does the braking) |
| Manual Wobble | the player's ground settings `manual_.procedural_noise_scale` and `animation_noise_scale` (physics_manual ProceduralNoiseScalar / AnimationNoiseScalar) | the manual's own wobble around the stick's target angle (the PID still drives to it) |
| Trick Speed | `SkaterAnimation::host_trick_rate`: the clip clock x rate while IsDoingTrick, set only in the air (PhysicsAir / KnownAir / grind trick 202) so the pop clip's jump event keeps TU3's timing | the flip / trick animation, the board's flip with it (the hook drive follows the animated board) |
| Flick Sets Trick Speed | GraphSkater: the right-stick gesture's GestureSpeed (Flick-It's strength, 82696B18: ticks per pattern point, 1 at 1.75 or less, 0 at 4.4 or more; Hardcore 1.5 / 3.0), kept from the flick that started the trick; rate x clamp(1 + sensitivity (0.75 strength - 0.6), 0.25, 2) | a full-speed flick x1.15, half x0.78, the slowest x0.4 (sensitivity 100 %). A first version timed the stick from the centre; a fast down-then-up flick can skip the centre between two 60 Hz samples, so it read slow |
| Manual Catch | `MotionHost::host_manual_catch` (motion conditions.cpp TimeToLand) | see below |
| Grind Magnetism | `grind_lock_distance` (GrindLockDist), GrindAirAdjust reach (MaxDist*, AngleYAssist*, MaxOffset*, MaxAngleDelta) | how far the trajectory locks onto a grind and how far the air assist pulls the board onto it |
| Auto Revert (off) | ground settings `straighten_.strength` = 0 | the board is no longer turned back to the travel direction by itself |
| Air Auto-Align (off) | KnownAir `host_auto_heading` = false | no automatic spin of the body to line up with the landing |
| Grind Air Assist (off) | GrindAirAdjust reach 0 | no in-air steering onto the grind the trajectory found |
| Auto Push (off) | `auto_push_enabled` = false | Easy's automatic push |
| Camera Height / Distance / FOV | `CameraRig::set_host_framing` (elevation angle and look-at height, PositionDistance), the FOV as scaled_fov does | the follow camera |

## Presets (2026-12-03, user: "Does the mod support preset files, if not it should add that then just based off your knowledge aim to make a realistic base setting and have a preset that's skate 3s default both built in")

- Built in: **Realistic** (the mod's base: `RealisticMod::start` falls back to it for every value the player has not saved) and
  **Skate 3 Default** (every value stock, the mod on). The earlier Skater XL / Realistic Lite / Heavy / Floaty presets were dropped for
  these two.
- The Realistic values and why (real skating against the measured Skate 3 numbers above): pop 75 % + gravity 110 % (an ollie of
  ~0.72 m over ~0.6 s instead of 0.96 m over 0.73 s), push 80 %, top speed 85 % (~7.2 m/s pushed), rolling friction 70 %, carve 115 %,
  air spin 80 %, landing tolerance 80 %, powerslide 90 %, manual wobble 130 %, Flick Sets Trick Speed and Manual Catch on, grind
  magnetism 60 % (air assist kept), auto revert and auto push off, air auto-align kept on (Skate 3's left-stick spin is coarse: off,
  most spin landings bailed), camera height 80 %, distance 90 %, FOV 110 %. Measured: see "Realistic base" below.
- Preset files: `<mod data>/presets/<name>.txt` (`realistic_preset_text` / `realistic_preset_parse`, modding/src/realistic_mod.cpp):
  `format 1`, `name`, every float as a percentage of stock, every switch on / off; `key = value` or tabs; a key left out = stock; an
  unknown key is reported (a newer build's). The page: Save New Preset (the game's text entry popup, as Graphics Overhaul's), Saved
  Preset, Load Preset; the folder is read at the mod's start and after a save. ctest mods_builtin drives all three through the Mods
  movie (a file dropped in the folder, Load, Save) and round-trips the text.

## The settings window (2026-12-03, user: "For that I think a custom UI popup would be better like the advanced replay editor or tas tool, rework it, add a save and load button too")

- tools/deck_viewer/realistic_screen.{hpp,cpp}: a panel on the right of the screen drawn with the Advanced Editor's kit (replay/studio
  ui.hpp: Canvas + mouse Input, the front end's Futura font, the TAS tools' colours). The game keeps running under it (the pad skates,
  the mouse sets values: a change is felt at once). Header On / Off (ModManager::set_enabled) and close box; tabs Physics / Tricks /
  Grinds / Assists / Camera (the page's values, ranges and steps); sliders (drag; the wheel a step; right click or double click = 100 %,
  the mark on the track; orange when not stock), switches; Presets: built-ins + saved files (the matching one "current"), a name box
  (assets::TextEdit, the window's text queue while typing), Load / Save (named, or over the picked saved preset; "exists" turns the
  button into Replace) / Delete (asked first) / Folder; the footer shows the hovered row's hint or a message.
- It reaches the mod through modding::realistic_control() (realistic_mod.hpp), filled by RealisticMod::offer_control() in start() and
  emptied in stop(): settings, set(tuning, save) (a drag applies every frame and saves when let go), saved_presets, save_preset(name,
  replace), load_preset, delete_preset, presets_folder, open_requested.
- main.cpp: F12 toggles it (F1 / F3 / F8 were taken); the mod page's Open Settings Window sets open_requested and the game closes the
  pause menu (PauseMenuHost::toggle once, guarded by holds_game(): a second toggle during the outro would reopen the crossbar) and opens
  it. Hidden while a menu, the Replay Editor or the TAS editor is up; the cursor is shown and free while it is open (MouseLock
  menu_mouse); drawn after the TAS screen through PauseMenuHost::host_overlay. Keys read: Esc, Enter, Ctrl+S; typing takes the text queue.
- The page: Open Settings Window, Pad Settings (the list pages for a pad without a mouse), notes.
- Test hook `--realistic-window "F:open;F:tap=tab:1;F:move=x,y;F:tap=name;F:type=TEXT;F:key=RETURN;..."` (frames from the window's first);
  `tap=` clicks a named place (test_rect). ctest realistic_screen (22 checks: drag saved on release, wheel, right click, a switch, tabs,
  Load, Save / Replace / Delete, Off / Switch On, Esc, the close box); mods_builtin drives the page (Open Settings Window sets
  open_requested; Pad Settings > Physics / Presets as before).

## Manual Catch: why this input

TU3's own kickflip graph (`MotionGraphIncludes/Tricks/T_Kickflip.xml`, read from the player's game) already keeps the board flipping
while the flick is held: Cyc1 -> Cyc2 (double) -> Cyc3 (triple) -> Quad, and the catch states OutN are entered when the hold intent
(`KickflipHold`, published while the stick stays at the flick's end) is gone OR `TimeToLand` is under 0.525 s (0.8 s from a double) OR
the body flips. The TimeToLand part is an automatic catch near the ground. Manual Catch removes only it: while the hold intent is set,
TimeToLand is false. So the catch is the stick going back to the centre (one stick, Flick-It), a held flick keeps the board spinning
(more flips, scored as doubles / triples by TU3's own states), and a board still flipping at touchdown is a landing on a flipping
board (the wipeout's deck-error check bails it). The other flips (varial, hardflip, 360 flip, shove-its) have no hold states in TU3's
graph: they catch as authored.

## Test switches (hidden runs)

- `--realistic "gravity=1.5,manual_catch=1"` (decimal values; `stock` = the mod on with every value stock): the request for this run.
- `--realistic-later TICK "..."`: the request changes before that tick (a change mid-run, for the demo test).
- `--realistic-trace`: an `RT` line a tick (deck position, velocity, up / forward axes, angular velocity, state, trick rate, the last
  flick's ticks, the MotionGraph tree) and an `RTC` line a frame (camera distance / height over the deck, FOV in degrees).
- Scripts and the batch runner: the session's notes folder `ce-realistic-tools\` (rm_run.ps1, rm_batch.ps1, rm_analyze.py, identity.ps1,
  pads\).

## Measurements

Hidden, muted runs of the worktree's `build\game` Release exe (University, default spawn, Easy unless said, `--advance-ticks 60`,
640 x 360 window, `--mods off`, `--no-aa`, scripted pads; `--realistic` sets the tuning; `RT` lines measured by rm_analyze.py). The
scripts are in the notes folder's `ce-realistic-tools\pads` and `tools/deck_viewer/scripts`.

**Mod off = unchanged.** The same pads through the stock exe (the TAS worktree's build of eddee1b7, the same physics as CE main
ed071251) and this one, every tick's `--state-hash` compared: the TU3 real-run pad `tu3-20261123-174137.script.txt` (619 ticks) and
`ride_ollie_kickflip.txt` (660 ticks) give identical hashes with the mod off and with the mod on at every stock value. (A log line
from another thread can land inside a HASH line: compare the hash values, not the lines.)

| Setting | Script | Stock | Tuned |
| --- | --- | --- | --- |
| Gravity | pop.txt (an ollie onto a ledge) | 37 air ticks, rise 0.945 m | 70 %: 45 ticks, 0.965 m; 150 %: 30 ticks, 0.948 m (the pop keeps its height, the air time changes) |
| Pop Height (free board, board_ollie_tests --smoke on the game's board-v4 profile) | the kernel's launch | rise 1.662 m, 70 ticks | gravity 150 % + pop 200 %: 3.337 m (x2.007), 81 ticks |
| Pop Height (in the game) | pop_flat.txt (one push, an ollie on open ground) | launch 3.38 m/s up, deck rise 0.96 m, 44 air ticks | 60 %: 2.62 m/s, 0.73 m, 34; 150 %: 4.14, 1.27 m, 53; 200 %: 4.78, 1.57 m, 60 (all land) |
| Gravity (in the game) | pop_flat.txt | 44 air ticks, rise 0.96 m | 70 %: 52 ticks, 0.98 m; 150 %: 36 ticks, 0.95 m |
| Landing Tolerance | spin_4.txt (an ollie with a short left-stick spin: the board lands ~77 deg off; Air Auto-Align off) | rides it out | 200 %: rides; 30 %: bails (bad landing angle, request 5, 1.35 rad) |
| Auto Revert | spin_6.txt, Air Auto-Align off: the board's angle to its travel 10 ticks after touchdown | 36 deg | off: 55 deg (squared up by the wheels ~20 ticks after touchdown either way) |
| Push Strength | push.txt, the first push | 4.79 m/s | 200 %: 6.24; 50 %: 3.86 |
| Top Speed | push.txt | pushes stop at 8.50 m/s | 150 %: 11.8 m/s |
| Rolling Friction | coast.txt, ticks 300-480 | 7.88 -> 6.84 m/s (0.35 m/s2) | 0 %: 7.86 flat; 300 %: 7.81 -> 4.83 (0.99 m/s2) |
| Carve Response | carve.txt, heading change over 0.67 s at ~8 m/s | 46 deg | 50 %: 35 deg; 200 %: 66 deg |
| Trick Speed | kickflip.txt, deck flat -> upside down -> flat | 21 ticks | 50 %: 42; 150 %: 14 |
| Board Weight | kickflip.txt | 21 ticks | 200 %: 42 |
| Manual Catch | kickflip held 20 / 35 / 60 ticks after the flick | 20: one flip, caught; 35 / 60: TU3 catches after one flip near the ground and rides on | 20: the same; 35 / 60: Cyc1 -> Cyc2 (a double), still flipping at touchdown, WipeoutGround |
| Grind Magnetism | rail1923_side178.txt (a handrail) | grinds (403 / 401) | 30 %: grinds; 0 %: no lock, the board bounces off |
| Manual Wobble | manual_roll.txt, the manual's target angle over its 69 ticks | span 0.248 rad, deck pitch up to 16.8 deg | 0 %: 0.000 (steady), 15.4 deg; 300 %: 0.744 rad, 17.9 deg |
| Skater XL preset (an early preset, since dropped for Realistic) | clip_ride.txt (1700 ticks, written for stock) | 1 bail | 5 bails (harder: no assists, Manual Catch, 60 % landing tolerance) |
| Camera | coast.txt | distance 1.85 m, height 0.51 m, FOV 66.7 deg | height 50 % + distance 80 %: 1.48 m, 0.36 m; FOV 120 %: 76.6 deg |

| Air Spin Speed | spin180_16.txt (left stick 16 ticks in the air) | yaw -199.6 deg | 50 %: -100.4; 200 %: -398.4 (lands: a 360 from the same input) |
| Powerslide Friction | powerslide.txt, speed lost over the slide (ticks 220 -> 250) | 2.20 m/s | 30 %: 1.29 m/s; 300 %: the wheels grip, the slide ends at once and the board rolls on at 4.84 m/s |
| Grind Magnetism | rail1923_side178.txt | grinds | 200 %: grinds (the first version, which also doubled the pull a frame, yanked the board to 15 m/s and bailed) |
| Flick Sets Trick Speed | kickflip.txt (a scripted flick, 1 tick a point: GestureSpeed 1) | flip 16 ticks (deck up.y < 0.5) | on: rate 1.15, 14 ticks; sensitivity 200 %: rate 1.30, 12 ticks |
| Flick Sets Trick Speed, slow flicks (Realistic base, DownTown plaza, the user's skater) | the right stick swept in a straight line from the Kickflip pattern's first point to its second over N ticks (session tools slow_flick.py) | - | N 0: GestureSpeed 1, rate 1.15, upside down 10 ticks, lands; 3: 0.91, 1.08, 11, lands; 6: 0.53, 0.80, 15, lands; 8: 0.34, 0.66, 18, lands (caught at touchdown); 10: 0.15, 0.51, 21, bails (deck up.y 0.65 at touchdown); 14: 0, 0.40, 25, bails (board upside down) |

The `flick NAME FILE DWELL` script command cannot make a slow flick: holding the first point does not age a Flick-It gesture and the
pattern's points are close enough that GestureSpeed stays 1. Only ticks spent between the points (out of both tolerances) slow it, and
over 10 such ticks the gesture is dropped. `flick` writes the pattern's Y negated (pattern +Y = the stick pulled back); a `right X Y`
line written from pattern coordinates must negate Y too, or the stick goes up first and the game reads an ollie.

**Realistic base** (the built-in Realistic preset, `--realistic` with its values; Easy; the same pads, written for stock):

| Script | Stock | Realistic |
| --- | --- | --- |
| pop_flat.txt | ollie rise 0.96 m, 44 air ticks | 0.81 m, 36 ticks (lands) |
| push.txt | pushes stop at 8.50 m/s | 7.23 m/s |
| coast.txt | 7.88 -> 6.84 m/s over ticks 300-480 (0.35 m/s2) | 6.57 -> 5.88 m/s (0.23 m/s2) |
| kickflip.txt | lands | lands (32 air ticks, rides on) |
| kickflip held 35 ticks | caught by TU3 near the ground, rides on | still flipping at touchdown (Manual Catch): WipeoutGround |
| spin180_16.txt | yaw -199.6 deg | -148 deg (air spin 80 %), lands |
| clip_ride.txt (1700 ticks, counted as `enter WipeoutGround` lines) | 3 | 1 |
| ride_ollie_kickflip.txt | no bail, air 44 / 44 ticks | no bail, 37 / 37 |
| rail1923_side178.txt (handrail, the stock ollie) | grinds | no lock: the ollie's 0.83 m (pop 75 %) with 60 % magnetism lands beside the rail; a Realistic grind needs a bigger pop / truer line |
| camera (coast.txt) | distance 1.87 m, FOV 66.7 deg | 1.68 m, 71.8 deg |

The ollie comes out at 0.81 m over 0.6 s, not the 0.72 m first worked out: Pop Height scales the launch speed by sqrt(pop), but the
deck's rise in the game moves less than the launch's height (60 % alone gave 0.73 m, not 0.58 m), so part of the rise is not the launch.

**Demos and TAS runs.** A TAS run started with the mod on records `set realistic on,...` in its start; 545 recorded ticks, saved,
then opened in a new process twice (the PC's mod off; `--realistic gravity=2,pop=0.5,...` on the command line): both run with the
file's tuning, fast-forward all 545 ticks with every checksum equal (greenzone 545, no desync). Recorded demos carry `set realistic`
and `set realistic_changes 200=...` (a change made mid-run); their playbacks run with the file's tuning (the PC's own and a conflicting
command line give the same tick hashes) and apply the change at its tick. A demo recorded from a scripted `--script-realtime` run did not
verify from tick 0 in this harness, but the same happens with the mod off and with the stock exe (the same hashes): a harness / pre-existing
matter, not the mod's (the CE main session has it as a follow-up).

**Normal and Hardcore** (the same scripts, `--physics-mode normal | hardcore`): Air Spin 200 % -201 -> -402 deg (both); Gravity
150 % air 41 -> 33 ticks (both); Top Speed 150 % pushes to 11.8 (Normal) / 11.2 m/s (Hardcore) instead of 8.5; Trick Speed 50 %
(Hardcore) doubles the upside-down time of the kickflip, 12 -> 24 ticks. The mod-off identity (both pads) holds in both modes too.

**Found on the way** (each corrected before the numbers above): Air Spin first scaled MaxSpinSpeed (no effect on a left-stick spin);
Powerslide Friction first scaled only Powerslide_SpeedToForce (no effect); Pop first scaled v_jump - v_deck (x1.2 for x2); Grind
Magnetism above 100 % first doubled the pull rate (a yank); Flick Sets Trick Speed first timed the stick from the centre (a fast flick
can skip the centre between two samples). `--script-live` never records the history (only `--script-realtime` and live play do).
