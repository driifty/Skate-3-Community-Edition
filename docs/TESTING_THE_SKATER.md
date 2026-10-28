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
- **Game render pose (82DB95E8).** The skin is posed the way the game does it:
  the evaluated animation for every bone, the 24 physical parts on their bones,
  then the hierarchy recomposed. Neck, head and other bones without a physical
  part now follow the animation instead of riding rigidly on the nearest part.
- **Deck wobble on landing (82BF2E48).** The board rolls and settles for a
  second after every landing, from the game's TiltVsTime / SquishVsTime
  curves, and the trucks tilt with it. Presentation only, like the game.
- **Foot IK (82BDCA38).** The game's skeleton IK keeps the feet planted on
  the deck while riding, at the catch and on landing.
- **Manuals and pivots.** The game's PhysicsGround riding: manuals tip the
  board onto its back wheels (about 16 deg) and hold it; standing still,
  kick turns pop onto the back wheels and turn about 125-130 deg. Pushing,
  carving, speed loss and the speed wobble follow the game's ground forces.
- **Grinds.** Ollie onto a ledge or rail: 50-50, 5-0, boardslide,
  tipslide and the rest come from the game's grind manager and grind
  states, with the game's grind physics; ollie out of a grind.
- **Wipeouts.** Bad landings (too fast into the ground or stairs, the deck
  twisted too far from the feet, landing upside down) and grind bails throw
  the skater into the game's ragdoll: flail, brace for impact, rest and
  recover, then the game's teleport respawns them. The respawn spot comes from
  the game's checkpoint history: where they bailed if it's safe ground, else a
  recent checkpoint; on stairs they respawn standing with the board in hand.
- **Surfaces.** Each surface type behaves as in the game: grass and rough
  paving slow you down, stairs count as stairs, and riding into water bails.
- **Ground speed model.** Surface friction, slope gravity and the slow-down
  when you stop pushing come from the game's speed model (it was switched off
  by a wrong contact flag until 2026-10-28, so speeds feel different now).
- **Wall rides.** Ollie at a wall: the board rides it on the game's
  anti-gravity force, then jumps off.
- **Power slides and reverts.** Hold the left stick fully back-left or
  back-right while riding to power slide; after landing fakie, a half circle
  through the back of the left stick reverts.
- **Boneless, foot plants, hand plants.** Boneless: LT ground grab, then A.
  Foot plant: ollie at a ledge, grab, then A for the one-foot air. Hand plant:
  ride up a quarter pipe and hold RB at the coping.
- **Getting off the board.** Y gets off and on; walk, run and sprint with the
  left stick; X jumps on foot; LT drops / picks up the board, RT throws it.
  Hippy jump: A + X while riding. Bailing out of a grind can leave you running
  out on foot.
- **Easy physics mode (default).** The viewer runs Easy, published to the
  animation graph as the requested physics mode like the game's difficulty
  setting. Ollie height depends on how hard and how long you crouch and
  flick. The pop measures the skater's height from the ground under the
  wheels, as the game does (it used to measure from the deck centre and popped
  too high): about 2.4 m/s for a quick flick, 3.4-3.5 m/s for a full crouch on
  flat ground. `--physics-mode easy|normal|hardcore` picks another mode.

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
- Y: get off / back on the board. On foot: X jumps, LT drops or picks up the
  board, RT throws it. RB while riding: grab the world (hand plants).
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
owner), `--skater-on-deck` (old skater placement), `--host-skinning` (old rigid
skinning to the 24 physical parts), `--host-foot-ik` (no foot IK),
`--host-wipeout` (never bail), `--host-wallride`, `--host-slide-revert`,
`--host-plants`, `--host-offboard`, `--host-surfaces`, `--host-respawn`,
`--host-offboard-camera` (each turns its port off),
`--host-board-contacts` (the old contact flags, speed model off),
`--physics-mode easy|normal|hardcore`.

To record a clip of a scripted line (one PNG per physics tick, 60 fps):

```powershell
.\build-vulkan-debug\tools\deck_viewer\Release\skate3_deck_viewer.exe private\board-v4.s3deck private\University.skate --physical-skater --no-vsync --no-menu --no-controller --advance-ticks 60 --script-input tools\deck_viewer\scripts\push_ollie_kickflip_tre180.txt --record private\videos\frames
```

then `ffmpeg -framerate 60 -i private\videos\frames\frame_%05d.png -c:v libx264 -crf 18 -pix_fmt yuv420p private\videos\clip.mp4`.
Add `--hidden` to record (or take `--screenshot`s) without the viewer window
popping up; the frames come out the same.
Other scripts in `tools\deck_viewer\scripts` record a bail down the stairs
(`wipeout_bad_landing`), a wall ride, a power slide, a revert, the plants
(`boneless`, `footplant`, `handplant`) and the off-board moves
(`offboard_walk_remount`, `offboard_drop_pickup`, `offboard_jump`, `hippy_jump`,
`offboard_grind_runout`) and the surfaces (`surface_water`, `surface_grass`).

## Not in this build yet

- Getting knocked over by impacts or people.
- No grab objects for the off-board world grab; skitching is not in the
  reference either.
- The camera's wipeout shots and the look stick.
- The hippy jump's takeoff lifts the feet with the crouched body; the
  reference code does the same, so the real game's difference is not found
  yet.
- No parity check against real Xbox hardware or a running game: everything is
  checked against the game's code and the Rust reference.
