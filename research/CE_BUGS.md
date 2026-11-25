# Community Edition bug log (branch `ce-bugs`)

Small bugs and quick jobs done on the `ce-bugs` branch (worktree `..\skate3-ce-bugs`), newest first. Each entry: what was
wrong, what changed, how it was checked, what was not. The user's test folder for this branch is
`.TESTING BUILDS\Skate 3 Community Edition - Bugs` in the Community Edition clone (tools/make_test_folder.py with that OUT).

## 2026-11-24: other players jittering on Wispp's 0.3.6

User: "its got no interpolation on its jittering ... check its actually working on the new packet data". Checked against the
real Rust game 0.3.6 (built from the tag, run as a hidden peer on a local 0.3.6 server): the 0.3.6 frames are the 0.3.5 layout
and pace, and this game blends every shown moment between two received frames (2818 moments: none held, none going back). The
one frame change 0.3.6 made is the turn-wait flag (0x0800, a player skating during someone else's turn): this game drew and
heard that skater, the Rust game hides it; now hidden here too. New diagnostic `SKATE3_ONLINE_FRAME_LOG=1`; the motion trace
counts steps that turn back. Not checked at the user's frame rate or over a real link. Details: research/ONLINE.md "Other
players' motion on 0.3.6 frames".

## 2026-11-24: other online players' sound (landings odd, nothing else heard)

User, after a six-player Spot Battle with Skate 2 Rust players: "the audio for other people is really weird like i can kinda
hear them land but no other sounds and landing sounds weird".

**Causes.** (1) Another skater's landing pair (the board on the ground) and rail landings went to collision states nothing
updated, so a landing was its wheel clicks alone. (2) Only its rolling and Contacts ran (and the Contacts only while the
local skater rode): no grind loop, wheel spin, push foley, steps or bail body sounds. (3) A frame without its record cut its
sounds off and restarted them. (4) This game sent no grind, feet or body values, so the other games could not play ours.

**Fixed.** The objects TU3 runs for a skater who is not the local player (the Rust port's PlayerState): the remote Contacts
plays into the game's one collision manager; Rail, Wheels and Clothing run for the heard skater on the mixer's second
instances; OffBoard steps and the push leg foley use that state's mixer objects; the heard skater is held through a missing
frame (half a second at most); the sent record carries the grind, feet, board in hand, jump, torso and limbs, bail slides.
Still the real game's rules: one other skater at a time (the one kept while within 30 m), and no flip whoosh for others (the
real game plays that for the local skater only). Details: research/ONLINE.md "The other player's whole sound".

**Checked.** Build clean, ctest 221 / 221. Two hidden clients through a local 0.3.6 server (scratchpad remote_sound.ps1): the
listener played the rider's push foley, plants, takeoffs, wheel hits, wheel spin, and its bail's cloth falls and body slide;
peak -2.9 dBFS. The repeated wheel hits while pushing are in the rider's own sound too (its physics). **Not checked:** a
remote grind or walk, the real Rust game as the other player, by ear.

## 2026-11-24: Skate 2 players drawn as a floating head

A Skate 2 Rust player whose game links Skate 3 data wears Skate 3 clothing: its look names Skate 3 cas_db parts that Skate 2's
archives do not hold ("Arm: not in the Skate 2 data"), so only the head and a part or two were drawn. The look builder now
reads such a part from this game's own character archives (createacharacter.big and the DLC's), with Skate 3's hair UV rule
(commit 2fda494b).

## 2026-11-24: Party Play+, Drifty's party mod as a built-in mod

User: "also driftty had made a better party mod and its just not here now any ideas", then "Yes, build it".

**What it was.** Drifty's Cheat Engine table `Native build\cheat engine\PP.CT` (July 2026), also the launcher's example
mod `launcher/examples/extended pp` ("1 player party play", a `.cea` memory patch of the RECOMP `skate3.exe`): Party Play
from 1 player (default 1), "always custom player" (the player's own skater with its gestures, trucks, wheels, stance,
posture and animation set), "always easy", and a "timer skip". The launcher applies `.cea` patches to the recomp exe only,
so the Community Edition never had any of it (its Party Play is TU3's: 2 to 4 players, pros from the marquee list, Normal).

**Built (HOST).** A fourth built-in mod, Party Play+ (`party-play-plus`, config.ini `[mods] party_play_plus = on`, the
launcher lists it from config.ini): the setup screen starts at 1 player and goes 1..4; The Legend (Free Play's label for the
player's own skater, recipe `player`) is every player's first skater; the party scene keeps the player's own saved skater
for it (its customisation: stance, style, posture, gestures; trucks and wheels as before) and its natural stance on a swap;
Easy physics; alone, the hand-over ready screen between turns is skipped (the table's timer skip was not identified: this
is the closest wait a lone player has). Off = TU3's Party Play as before.

**Checked.** ctest 221 / 221 (mods_check / playtest_config_tests: four mods). The lab plays each event with one player:
Spot Battle (`ots_univ_01_ol`) and Hall of Meat (`hom_univ_01`) play all their rounds to `complete`; S.K.A.T.E.
(`skate_dwtn_01`) and 1-Up (`1up_univ_01`) end at once, their graphs crowning the lone player (TU3's own scripts: the recomp
table's 1-player party would do the same). Hidden runs on a copy of the user's playtest profile (`--saved-skater`): the setup
screen shows "Player 1 < The Legend >"; `--party-play ots_univ_01_ol:player` plays the user's own skater (natural stance
goofy), Easy (difficulty 0), three rounds, the ready screen skipped each round. **Not checked:** by hand; a mixed party (The
Legend with pros: the pros keep the own skater's gestures and style, as the scene applies them once).

## 2026-11-24: online on Wispp's 0.3.6, the EA Nation sign-in popup, extended rounds

User: "can we make online work too atm its on the wrong version i think to sign in so, make the sign in thing actually be
like the connected to ea nation thing too instead of some random text on the screen ... the new version number for wispps is
v0.3.6 and also hes changed some packet shi read the code changes plus extended rounds stuff".

**Cause.** The Rust port's 0.3.6 raised the release (the build secret is derived from it) and the protocol (16 -> 17), so
its servers refused this build; it also added messages this build could not decode. The sign-in's state went out as
central messages ("Signed in as ...", "This build does not match the server's version").

**Fix.** Phase 1 (4614420d): release 0.3.6 / protocol 17, the new messages, the EA Nation popups (TU3's "Connecting to EA
Nation..." with B Cancel; "The EA server is not available at this time..." / the Rust port's texts with A Continue).
Phase 2: Infinite Rounds, End Challenge, a Spot Battle joined in play (the carry), 1-Up Round Lock, the host's Challenge
Options / End Challenge rows. Details, the wire layout and what was run: research/ONLINE.md "The Rust port's 0.3.6".

**Checked.** ctest; a hidden client signs in to a local Rust 0.3.6 server (same build id); the popups on screen (hidden
screenshots with `SKATE3_TEST_SIGNIN_POPUP=1`); two hidden clients through that server: Infinite Rounds, a join in play,
End Challenge, in step tick for tick. **Not checked:** the live server (not contacted), the Rust game as a peer for the
new parts, Round Lock in a 1-Up, the new crossbar rows by hand.

## 2026-11-24: the launcher squashes its pages in a small window (Controllers page)

User: "ui looks good at scale on controller config however when its minimized to run in a window it squishes it all can
we make it properly scale itself to fit in smaller and smaller windows" (screenshots: full screen at 2560 x 1440 looks
right; the default 1200 x 750 window wraps the Controllers page's rows and cuts it off behind a scroll bar).

**Cause.** The launcher draws at one fixed size (main.qss: 10 pt text, fixed paddings; fixed widget sizes). A small
window could only re-flow the page (FlowLayout rows wrap) and scroll: at 1200 x 750 the Controllers page needed 810 px
more height than it had.

**Fix (HOST, launcher only).** `launcher/gui/ui_scale.py`: the whole window is drawn at one scale, the largest step
(0.5 .. 1 in 0.025 steps) at which the Controllers page (the fullest page) fits the window with every row of boxes on one
line; never above 1, so the full-screen look is unchanged. What scales: the stylesheet's px / pt lengths (fonts,
padding, radii; 1-2 px lines stay), layout margins / spacing, spacers, fixed / minimum / maximum widget sizes, label
pictures (logo) and button icons; the stick preview draws its lengths times the scale; the mod list's icon / grid sizes
follow it. One scale for every page (changing page never resizes the sidebar). Below 0.5 the text is unreadable, so the
pages scroll instead. The window's minimum size went from 960 x 620 to 640 x 400.
- How the scale is chosen: `ControllersPage.natural_size()` (every flow row on one line, nothing scrolled) plus the
  window around the page, measured AT a scale; sizes do not shrink in proportion (the style's own arrows / frames, 1 px
  lines: the need per unit of scale grows from 1301 px at scale 1 to 1464 px at 0.5), so a linear guess picked 0.7 where
  0.8 fits. `fit_scale` binary-searches the steps; each step's need is cached (it does not depend on the window size) and
  the cache is dropped when the need at the current scale changes (another handler's boxes, a longer device name). A
  restyle costs about 60 ms; a first fit up to about 300 ms, later fits one restyle. Fits run 40 ms after the last resize,
  on show (before the first frame) and when the page's boxes change.
- Values the launcher's own code sets while scaled are taken as new full-size values at the next fit; the mod details
  panel (animated width) is left out (`ui_scale.SKIP`).

**Measured (hidden window, WA_DontShowOnScreen, scratch launcher root, no pad read):** scale 1 at 2560 x 1400, 0.8 at
1920 x 1040, 0.75 at 1600 x 1000, 0.65 at 1440 x 900, 0.525 at 1200 x 750 (all with nothing to scroll); 0.5 and scrolling
at 1000 x 620 and below. The same size gives the same scale whichever way the window was resized. Home / Mods / Game
Settings checked at 1200 x 750 and 2560 x 1400 (smaller with the window, nothing broken).
Tests: launcher/tests/test_ui_scale.py (stylesheet scaling, steps, the search, a window at 1280 x 800 / 1500 x 950 / back
to full size restores every size, a tiny window stops at 0.5 and scrolls); launcher suite 55 / 55.

Test folder: `.TESTING BUILDS\Skate 3 Community Edition - Bugs`, build 562515 (this commit's launcher and game).

User's choice (asked: every page shrinks with the window, or only the Controllers page?): "Keep it for all".

**Not checked:** a real drag-resize by hand (the fit waits for a 40 ms pause; the page re-flows at the old scale while
dragging); a 125 % / 150 % Windows display scale (measured at run time, so it should hold).
