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

### 4b. Style: what was changed, and what is still open

FIX (tools/deck_viewer/main.cpp, the Create-A-Skater record at spawn): the record's riding style is no longer given to the
animation as the skater's name (`set_customisation(stance, 0)`), so a custom skater plays `Idle.Default`. `--cas-style-name`
restores the old behaviour (HOST switch); `SKATE3_TEST_STYLE=N` forces a style (HOST test switch). The log line says
`style 3 (animation style name not set, as TU3 plays it)`.

Checked in TU3 code (IDA copy, session notes `nate-pop-style-tu3.md`): RecipeData::Unpack 82DDE8E0 reads the style into
record +8212 (and the next field +8216 only for recipe version >= 11); ApplyPlayerAttributes 827D8450 copies +8212 to the
player table +124 and +8216 to +144; GetCACSettings 82590B50 returns the name from +124 for identity -1;
SkaterAnim::Initialize 82B97E38 stores a non-null name (vtable +52 -> the FastString<30> at +0x11C, five packed words);
IsProSkater 82BA6A48 compares all five words; the generated controller has StateUpdate_AggressiveOrLoose_1169 and tests
IsProSkater at 823F0770 / 07D0 / 0830. So by the code an Aggressive custom skater should take the 0.4 s state. The two
recordings say it does not. OPEN: the reason. Until a TU3 trace of the player table +124 / the stored name settles it, the
port follows the measured behaviour.

## 6. The landing check (request 2) against TU3 (IDA audit, session notes `nate-pop-landing-tu3.md`)

RECOVERED, all as the port has them: KnownAir::UpdatePostPhysics 82D3662C calls the air check 82D90358 in state 201 on the
contact tick; board contact = body +868 (parts with a spy record: row word 11 bit 8 and accumulated normal impulse word
20 > 0), wheel contact = body +869 (wheels 0..3), both written by 82C07D20; closing velocity = normal x dot(normal, the
part's previous-tick velocity) of the record with the largest closing speed (body +656, reset every tick); it is rotated
by WorldToAnim = the inverse of the skater ROOT frame (Skeleton +0x2ED0), xz and y are compared with: trick limits
(0.1 / 0.6) when Processed2472 bit 15 and jump-fix frames > 4, ground limits (Easy 9.0 / 60) with a wheel in contact, air
limits (3.1 / 60) otherwise; Processed2476 bit 26 (body flip) halves xz (DeckAccBodyFlipScalar 0.5). No cooldown, no
manual / dark-catch exemption. A lone request 2 is a run-out only with bit 26 clear.
Port check: on the tail-first tick the closing record is a ground record (`closing_own 0`), so the audit's lead about the
rider's own records does not apply here.

So the landing passes or fails on the ROOT TILT at touchdown, i.e. on how far the dark-catch body flip has turned
(Easy: PerfectBodyFlips, the flip is paced to finish with the predicted flight). Moving the line's LT + left stick block
(459-469) in the no-grab line:

| LT block | touchdown | closing xz / y (limit) | result |
| --- | --- | --- | --- |
| +2 | 505, tail first | 6.72 / -2.98 (1.55) | bail |
| 0 | 504, tail first | 6.36 / -3.60 (1.55) | bail |
| -2 | 504, wheels | 5.30 / -4.68 (4.5) | bail |
| -4 | 503, wheels | 3.58 / -3.93 (4.5) | lands, board-first pop 103 x4 -> 200, 50 ticks |
| -6 | 503, wheels | 2.87 / -3.95 (4.5) | lands (the fixed-tick flick then comes 8 ticks after it: ordinary pop) |

The clip's LT is 8-16 ticks after its flick, the Nate pop line's 10.5-18.5: the clip is about 2 ticks earlier, within the
clip's +-2 tick resolution of the -4 row.
