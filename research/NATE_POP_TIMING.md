# Nate pop / tomahawk pop: timing window and height (branch `nate-pop`)

Working notes, appended as the work goes (2026-11-22). Worktree `..\skate3-nate-pop`, test build
`skate 3 cpp\.TESTING BUILDS\builds\nate-pop` (game preset). Easy mode, University.

User report: "the timing is too tight and the height of them is off, like theres a version called a tomohawk pop (its a
version where you dont grab its normally the easiest version)".

## 1. The reference clip (`Downloads\tomohawk pop.mp4`, data only)

2560x1440, 30 fps, 136 frames (4.5 s): one video frame = 2 game ticks. Controller overlay top left (stick caps move
about 22 px at full deflection; RB / LT / RT / D-pad light up). The overlay itself repeats frames (it updates at
15..30 Hz), so a 2-tick flick can fall between two overlay frames. Decoded with scratch scripts (cap centroid per frame).

The line (frame numbers; tick = 2 x frame):
- f21-27 RB held, right stick up-right -> up (nose manual), left stick sweep = "BS Revert" (HUD f30).
- f28 right stick neutral, f29 flick down-right with RB = "360 Hardflip Dark Catch" (HUD f32). Leaves the ground ~f31.
- f33-36 LT with the left stick down-left -> down (the same LT + left stick the real-game Nate pop line has at 459-469).
- f39 right stick up = "Dark Late Heelflip" (HUD f41). Left stick right f38-51 = "FS Half Cab" f46, "FS Cab 360" f51.
- f43-45 the right stick rolls from up to right and stays right to f50, then eases to down-right
  (0.49, 0.45 down) by f54: the board adjust. NO trigger here: this is the only difference from the real-game Nate pop
  line (which holds LT = tail grab over these ticks).
- Lands between f54 and f55 (board on the ground at f55, deep squat f56-58, hand on the ground).
- Right stick neutral from f56 (overlay frames f54 / f55 are a repeat): the ollie flick is not visible, i.e. it was
  1-3 ticks long, like the real-game Nate pop line's (2 ticks: 0.64 up, 1.0 up, neutral).
- f59 the board swings up, f60 it is vertical and off the ground; HUD "Ollie" f61-62.
- In the air f60..f98, on the ground again at f99 ("Method 360 Frontflip" in between with RT + left stick).

Numbers from the clip:
- landing -> board off the ground: ~5 frames = 10 ticks (+-2). Real-game Nate pop trace: 8 ticks (lands 507, 103 at 511,
  200 PhysicsAir at 515).
- time in the air: ~38 frames = 76 ticks (+-2), 1.27 s. (Real-game Nate pop trace: 60 ticks; a normal ollie 43-52.)

## 2. Where the game stood before any change (main 94ff6ef8, profile skater = goofy, style 3 Aggressive)

Lines: `mate_control` = the real-game Nate pop line (TU3 tu3-20261030-203226 rows 1736.., pad per tick, from its spawn
299.189,73.249,-434.678 yaw -64.81); `mate_no_grab` = the same with LT removed at 483-506 (= the tomahawk shape).

| line | result |
| --- | --- |
| mate_control | 103 x3 -> 200 -> 201, 51 ticks in the air, deck rise 0.95 m (TU3: 103 x4 -> 200, 60 ticks, 1.72 m) |
| mate_no_grab | BAILS on the landing: 201 -> 300 at tick 504, wipeout request 2 (closing velocity, board contact, wheels 0), board pitch 35 deg |

Before-fix timing sweep (`mate_control`, real-game save copy, flick = 2 ticks 0.64 up / 1.0 up, nothing pressed after it;
the line lands on tick 507; "air" = ticks in 200 / 201):

| flick tick (after landing) | take-off | air ticks |
| --- | --- | --- |
| 505, 506 (before / at the landing) | no pop | - |
| 507 (+0) | ordinary manual pop 103 x5 -> 201 | 44 |
| 508 (+1) | ordinary 103 x5 -> 201 | 39 |
| 509 (+2) | board first, 103 x4 -> 200 | 45 |
| 510 (+3) | board first, 103 x3 -> 200 | 50 |
| 511 (+4) | board first, 103 x4 -> 200 | 50 |
| 512 (+5) | board first | 47 |
| 513 (+6) | board first | 44 |
| 514, 515 (+7, +8) | ordinary 103 x5 -> 201 | 38 |
| 516+ | no pop (the stick has been neutral too long for the Ollie pattern) | - |

## 3. What the real game does on the Nate pop line (from the notes kept in HANDOFF (44); the recording itself is gone)

TU3 tu3-20261030-203226 / the three replays of 2026-10-31: lands 507, flick 511, 103 from 511 for 4 ticks, 200 PhysicsAir
at 515, 201 at 516, 60 ticks in the air, deck rise 1.72 m. Animated board Z.y (skel_board_zy) 507..516 =
-0.252 -0.245 -0.208 -0.153 0.310565 0.376966 0.493 0.55336 0.57009 0.583557. Deck pitch 511..515 = 26.8 37.8 48.7 55.3 58.3;
tail manual 14-16.4 deg.

## 4. Finding 1: the riding style (RECOVERED rule, MEASURED outcome)

The user's skater record (the port's profile and the real game's own save
`AppData\Roaming\skate3\B13E07DFF9AB6772\454108E6\00000001\ALIAS_SKATER\SKATER.P`) is goofy, style 3 (Aggressive).
The port gives an Aggressive skater the `Idle.AggressiveOrLoose` riding-idle state (ground.xml: BTREE_RIDING with a 0.4 s
blend; `Idle.Default` is 0.2 s). On the Nate pop line the stick is neutral for one tick (510) before the flick, so that
idle blend is in the take-off pose:

| port run | animated board Z.y 510 / 511 / 512 | take-off |
| --- | --- | --- |
| style 3 (the record) | -0.156145 / 0.324212 / 0.38666 | 103 x3, 200 at 514, 201 at 515 (one tick early) |
| style 0 (`SKATE3_TEST_STYLE=0`) | -0.153258 / 0.310565 / 0.376965 | 103 x4, 200 at 515, 201 at 516 = TU3 |
| TU3 | -0.153 / 0.310565 / 0.376966 | 103 x4, 200 at 515, 201 at 516 |

The real game matches the no-style run to the digit. A second real recording agrees: tu3-20261115-164145 tick 7855
(a tail manual let go on the ground): skel_board_zy 0.319 0.308 0.288 0.259 0.224 0.185 0.143 0.102 0.065 0.032 0.012
0.007 = 12 ticks to rest (the port: style 0 12 ticks to the same 0.00705, style 3 24 ticks).

TU3 code (IDA, notes `nate-pop-style-tu3.md` in the session notes folder): ApplyPlayerAttributes 827D8450 copies the
record's +8212 into the player table +124; GetCACSettings 82590B50 maps 0 -> null, 1 Loose, 2 Gonzo, 3 Aggressive for
a custom skater (identity -1) and returns "Aggressive" for every non-custom identity except four pros; the name is read
only by Conditions::IsProSkater 82BA6A48 and PlayAnimation::Begin's "ProSkater" selector value. By that code the
Aggressive name should be set at spawn, yet both recordings show the Default blend. OPEN: why (see section 4b).

## 5. Finding 2: the no-grab line bails on its landing

`mate_no_grab` at tick 504: KnownAir 201, `board 1 wheels 0` (the tail touches a tick before any wheel: board pitch 35
deg; wheels touch first below about 29 deg), closing velocity 7.31 m/s = xz 6.36 / y -3.60 in the animation frame,
Processed2476 = 0x4020000 (bit 26: the body flip from LT + left stick in the dark catch is still latched). Limits
(db.big): air xz 3.1 / y 60, wheels-on-ground xz 9 / y 60, trick xz 0.1 / y 0.6, body-flip deck scalar 0.5. So the limit
on that tick is 3.1 x 0.5 = 1.55 -> request 2, and with bit 26 set it cannot be a run-out -> WipeoutGround 300.
With the request ignored (`--host-wipeout`) the line lands at 505 and pops 103 x3 -> 200 -> 201, 57 ticks in the air,
COM leaves at 8.6 m/s: the tomahawk is there, the landing check is what stops it.
The body flip: BackFlip gesture at 461 with LT; KnownAir's predicted flight is 0.802 s against the 0.8 s flat-ground
threshold (CalculateBodyFlipSpeed 82D35F40), so it starts. The clip's skater is upside down over f46-52: the real line
has the same dark-catch body flip.
