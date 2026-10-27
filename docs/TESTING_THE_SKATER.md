# Testing the graph-driven skater (deck viewer)

What this build has, how to get it running from a fresh checkout, and what to
look at. Everything below is the C++ viewer (`VIEW_SKATER.cmd`), not the full
game.

## What's new

- **Trick animations from the game's own graphs.** The stock ActionGraph and
  MotionGraph drive the skater: every OnBoard.Trick state, TU3 transition
  blending, VBR keys and the deferred ACS rounding. Verified against TU3's own
  pose code on all 86,399 recorded ticks.
- **Retail Low camera** (Drifty's port), held steady through flips and shuvits.
- **Game steering.** Truck tilt from the animation's Turn value and the board's
  control sign (82D92440 / 82C040F0), so fakie and switch steer like the game.
- **Game air states.** Pops go PhysicsGround -> GroundAnimation -> KnownAir ->
  PhysicsGround through the game's state selector (82D8ADE8) and trajectory
  selector. KnownAir gives retail-strength left-stick spins (about 8 rad/s,
  ~300 deg on a flat ollie), the real time-to-land and landing normal, and
  the board follows the predicted path. Rolling off a ledge becomes an air
  through the game's wheel-line test.
- **Air reckoning, skater root frame, prepared jump velocity.** Spins turn the
  skater in the air, the skater no longer rotates with the board during flips,
  and flips keep their speed.

## Setup (Windows x64)

1. Install Visual Studio 2022 C++ build tools (with CMake), the Vulkan SDK
   (including glslc), Python 3.10+ and Git.
2. Clone or pull `main` of the repository.
3. Get the private build-input bundle zip from the repo owner (it contains
   game-derived files; it is shared privately, never through Git). From the
   repository root:

   ```powershell
   python -B tools/private_build_bundle.py import --zip "PATH/TO/skate3-build-inputs.zip"
   .\BUILD_VIEWER.cmd
   .\VIEW_SKATER.cmd
   ```

   The import checks every file's SHA256 and only writes ignored folders
   (private/, src/generated/, work/retail-ui/). If you imported an older bundle,
   add `--replace`. BUILD_VIEWER builds and runs the tests; it takes a while the
   first time.

If the console prints `GRAPH_SKATER unavailable`, the bundle is missing the
animation files (private/stock/data/anim, state, joystick); ask for a newer
bundle.

## Controls (Xbox controller recommended)

- Left stick: steer on the ground, spin in the air.
- Right stick: flick-it tricks (hold down to crouch, flick to pop).
- Hold A/X: push. B: brake. Triggers: grabs.
- Back: reset. Start: pause menu. RB: single step while paused.
- Without a controller: arrow keys steer and push (Up), Space pauses, T resets.

## What to test and report

- Trick feel: ollies, kickflips, heelflips, shuvits, 360 flips, nollies.
- Spins: hold the left stick through the air; compare how far you rotate with
  retail.
- Fakie / switch: roll backwards or land a 180, then steer and spin.
- Camera during flips, shuvits and landings.

To capture a log, run the viewer from a terminal and save the output:

```powershell
.\VIEW_SKATER.cmd > skater-log.txt 2>&1
```

The log shows each state change (`STATE`), the air time-to-land and spin
(`AIR_SPIN`), and any graph diagnostics.

Comparison flags go on the exe's own command line (VIEW_SKATER.cmd does not
forward them):

```powershell
.\build-vulkan-debug\tools\deck_viewer\Release\skate3_deck_viewer.exe private\board-v4.s3deck private\University.skate --physical-skater --no-vsync --host-steering
```

`--host-steering` (old raw-stick steering), `--host-air-owner` (old air
owner), `--skater-on-deck` (old skater placement).

## Not in this build yet

- Grinds, manuals, wipeouts and getting off the board.
- The viewer runs the Easy physics mode (Easy ollie height does not depend on
  flick strength; that is the game's data).
- No parity check against real Xbox hardware or a running game: everything is
  checked against the game's code and the Rust reference.
