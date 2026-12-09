# Back foot floating over the tail at the foot of a bank (2026-12-08)

User: "the back foot on the board will float slightly when the board is at a slight angle its not all the time"; their picture is
Industrial, the bank outside the quarry hangar, nose up, the back shoe level above the tail. TU3's code does the same;
the user chose to have it fixed ("Yes, fix it", 2026-12-08). FIXED in the drawing only.

## Cause
- RECOVERED: the post-physics foot pass (82BF0680) puts a planted foot on the deck with SolvePhysical 82BF1480. That accepts only
  result 0 of the two-bone solve 8296F8C0 (82BF1668 cmpwi r3,0; else return 0). A leg that is too short gives 1 (extended), so the foot
  gets no correction at all and stays where physics left it (the drive IK's 165 degree knee limit).
- RECOVERED: the body stands on the reckoning up, which follows the ground through smoothing, a delta limit and an acceleration limit
  (82D8C8F0). The deck tips with the ground at once. Until the body has caught up, the downhill foot is further from the hip.
- MEASURED: riding upright and slow, the back leg has 23-31 mm of reach left on flat ground, the front leg 43-48 mm.
- Not all the time: it needs an upright pose (slow, no crouch), a quick change of slope and the downhill foot on the tail.

## Measurements (port, hidden, the user's saved skater and config)
Industrial, --spawn 197.5,4.2,20 --spawn-yaw 100, script `90 hold A 12` / `480 end` (one push up the 11 degree bank):

| tick | pitch | back ankle over deck | leg short by |
|---|---|---|---|
| 179 | 5.2 | -13 mm | (6 mm left) |
| 180 | 6.7 | 15 mm | 2 mm |
| 183 | 11.2 | 47 mm | 35 mm |
| 186 | 11.3 | 35 mm | 20 mm |
| 188 | 11.3 | 20 mm | 0 mm |
| 189 | 11.3 | -2 mm | (9 mm left) |

About 9 ticks (0.15 s). The front foot stays down. A fakie roll-back's B_SWITCH on a 6 degree slope does it for 2 ticks (21 mm).
The user's 20 min demo (SanVanelonaSkate1): the same failure with a foot down for a brake / ForceBrake stand, up to 25 ticks, 45-54 mm on a
17-20 degree slope.

## Compared with TU3
- Listings of TU3 read against the port, no difference found: 82BF0680, 82BF0D70, 82BF1480, 82BD83E0, 82BEDF08, 82BEDC10, 82BEFC80,
  82D8C8F0. 8296F8C0: only its return values checked. 82BEEEB8 (BlendTransforms): not read.
- INFERRED: retail floats too. No TU3 recording or video of this moment was available, and the physics solver's hip height is not
  hardware-verified.
- Regression: none seen in the history of foot_ik.hpp (later commits touch hands / outputs); no older build was run.

## Tool
`--foot-ik-trace` also prints FOOT_GAP per drawn frame and per --demo-verify tick: the drawn shoes' lowest ankle and toe vertices over
the drawn deck in mm (DebugViewer::sole_deck_gaps; 9000 = not over the deck). It does not report for every skater model.

## The fix (HOST, drawing only; a deliberate departure from TU3)
- `planted_feet_for_drawing` (foot_ik.hpp): when SolvePhysical rejects a planted foot's deck target, a COPY of the physical record has its
  body moved by the least that lets the leg reach, the planted foot on its deck target, the other foot where it was, and both legs solved
  by TU3's own solve. The move is 0 at the edge of the reach, so it joins TU3's correction without a step. No tuned number in it.
- main.cpp `drawn_feet`: those frames as bodies, read only by `build_character_pose`. Each is tied to the physics body it was made for, so a
  teleport or a loaded state drops it. Physics, the record, demos and the graph never read it. Replays, TAS pictures and the pose sent
  online are the drawn pose, so they have it too (formats unchanged).
- Riding only (states 100 ground .. 102 revert). In a pop (103) a foot is meant to leave the deck; a one-tick dip of the body (up to 42 mm in
  the user's demo) would show there.

Same push, after: back ankle -7 .. -2 mm in all of ticks 180-188 (was 15 .. 47), front foot within 0.001 mm of before, body lowered 35 mm at most.

8 random runs of 2 min (pushes, brakes, turns, ollies; Industrial): dips mostly 5-60 mm, 158 mm at most (rolling off a ledge into a bank,
29 ticks). A few start or end with a step (up to 50 mm in a tick on sharp transitions). The largest and two sudden ones were looked at
tick by tick: they read as knees absorbing the bank.

Checks (build/game, Release): between ticks (alpha .25 / .5 / .75, what a high frame rate draws) both feet stay down; regular stance (24 mm
dip) and the default skater with default settings (27 mm) are drawn the same way; the user's 20 min demo verifies bit for bit (73,895 ticks);
full build (CL=-bigobj) and ctest 251 / 251. Test: a_planted_foot_out_of_reach_is_drawn_on_the_deck (foot_ik_rust_tests).
Not checked: live play in a window, an online session, the physical-leader skaters (physical_leader.hpp keeps TU3's behaviour).
