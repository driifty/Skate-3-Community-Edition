# Demo files: does replaying inputs reproduce a run? (measured 2026-11-24)

The user wants demo files like the Source games': a recording that plays back exactly and can be re-run to check a clip for
cheating. This note is the test of the first question: given the same inputs, does the port's simulation do the same thing
again? Nothing of the demo system itself is built yet.

## Recommendation the test was for

One file holding both: the pad per game tick is the proof, a state track is the playback.

- Header: build number, map and its hash, physics mode, every setting that changes physics, skater stats, start position.
- Inputs, one row per tick: the authoritative part.
- States per tick (skater, board, moved objects) and a checksum.
- Playback re-runs the inputs and compares its checksum with the recorded one every tick: equal = verified; not equal = the
  clip still plays from the states but is marked unverified, with the first tick that differs.
- A re-run catches edited physics, speed, position, stats, scores, a tampered file, the wrong map or build. It does not catch
  tool-assisted input (slow motion, frame advance, macros): those inputs are legal.

## How it was measured

- `--state-hash` (tools/deck_viewer/main.cpp, new): one `HASH tick N <fnv64>` line per game tick over the raw words of every
  board body and every skater part. Two runs that differ in any bit of that state differ on that line.
- Inputs: `--script-input` scripts (script_input.hpp). research/demo/clip_long.txt (40 s from the University spawn: pushes,
  turns, ollies, five flip tricks, a manual, braking, off the board and walking, back on) visits PhysicsGround,
  GroundAnimation, PhysicsAir, KnownAir, both grinds it runs into (50-50, 5-0), WipeoutGround, BipedGround; 38 state
  changes. research/demo/clip_ride.txt is the same without the off-board part. research/skate3_phys/grind_182128_32156.txt
  is a real recording of the user's pad (analog sticks, 645 ticks).
- Three pacings: the script's ticks before the frame loop (default), one tick per rendered frame (`--script-live`), ticks
  on the real clock with frames in between as they come (`--script-realtime`, how the game runs when played).
- Hidden, muted, default skater, Easy, this PC only, one build.

## Results

| Test | Runs | Result |
| --- | --- | --- |
| clip_long, ticks before the frame loop | 3 | identical, all 2525 ticks |
| clip_long, one tick per frame | 2 | identical, all 2400; identical to the run above |
| clip_long, real clock | 2 | run 1 identical to the runs above; run 2 differs from tick 1261, in BipedGround |
| clip_ride (on the board only), real clock | 3 | identical, all 2521 |
| the real pad recording, real clock | 3 | identical, all 766 |
| clip_ride with pedestrians and traffic on, real clock | 2 | differ from tick 2131 |

So the skater and board simulation is exactly repeatable: same inputs, same bits, whatever the frame pacing. Two things
outside it are not:

1. **Off the board the left stick is camera-relative**, and the camera moves per rendered frame.
   `graph->set_camera_basis(camera_rig->basis())` (main.cpp, "the completed presentation frame for PlayerUI's off-board stick
   remap 82898D20") hands the control code a value that depends on frame timing. At tick 1261 the two runs' deck velocities
   differ in the third digit; by the end the skater is 70 m away. A bail has the same remap (State+83).
   Fix for a demo: the camera basis the tick read is part of that tick's input row.
2. **The living world is not repeatable between runs.** In one run the ambient skater pat_duffy rode into the player at
   tick 2131 (`LIVING_WORLD AI skater bump ... the player bails`); in the other he was not there. Until that tick the runs
   with and without the living world are identical, so it only matters when something of it touches the player.
   Fix for a demo: either make it tick-driven with a recorded seed, or record its actors' transforms and replay them as
   given (then a clip's verification covers the player, not whether the pedestrian was really there).

## Not tested

- **Another PC.** One CPU here. Maths library routines can pick different code by CPU and differ in the last bit; this is
  the main risk for checking someone else's clip and needs a second machine.
- Another build: any physics change breaks old input replays (the state track is what keeps them watchable).
- Props knocked around, vehicles hitting the player, online players, custom maps, the park editor, challenges and scoring,
  runs of several minutes, Normal / Hardcore, a saved skater with other stats.
- The checksum covers the board's bodies and the skater's parts only (not props, not the living world, not animation state).

## To repeat

```
skate3_deck_viewer retail University.skate --physical-skater --hidden --mute-audio --no-controller --physics-mode easy
    --script-input research/demo/clip_long.txt --state-hash --pos-trace 1 [--script-live | --script-realtime] [--living-world]
```

Run it twice and compare the `HASH tick` lines.
