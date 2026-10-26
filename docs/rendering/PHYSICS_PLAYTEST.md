# XInput physics playtest

Build `skate3_physics_debug_demo` from the renderer worktree, then run the
launcher. It prefers `private\University.skate`, then searches the local
Skate3Rust installation for `University.skate`:

```powershell
.\PLAY_PHYSICS.ps1
```

To choose another map, pass its path: `.\PLAY_PHYSICS.ps1 -MapPath <path>`.

Pass a `.skate` package instead to see its visual map as well as its embedded
collision. A CAS bundle can be supplied with `-SkaterModel <path>`. The launcher
auto-loads `private\default-cas-retail.s3skater` when it exists and the selected
map is a `.skate` visual map. That bundle contains the stock fallback CAS skater
and the board, assembled from hash-verified original Xbox retail archive entries.

| Input | Action |
| --- | --- |
| Left stick left/right | Steer (prototype) |
| Left stick up/down | Crouch/pump is not simulated yet |
| Tap A / X | Push stroke (prototype; holding does not repeat strokes) |
| Right stick down, then flick up | Ollie (prototype pop) |
| Right stick down, then flick up-left | Kickflip board-rotation preview |
| Right stick down, then flick up-right | Heelflip board-rotation preview |
| Pull right or left during the crouch, then flick up with stick centered | Pop shove-it board-rotation preview |
| B | Brake (prototype action) |
| Y | Mount/dismount is not implemented yet |
| Back | Reset to the map spawn (debug action) |
| L (keyboard) | Toggle the Skate 3 Low follow camera |
| LT / RT | Grab inputs reserved; no CAS grab animation yet |
| Mouse camera controls | Orbit/follow camera |

This is a first movement playtest, not a Skate 3 physics port. Its controller
uses a hand-written push impulse, gravity, and three downward collision probes
to fit the board and rider to banked surfaces. Ground movement and gravity are
projected onto the support plane, so the prototype can gain and lose speed on
slopes. A/X currently add one provisional impulse per fresh press, with a
0.38-second interval and a 12 world units/s speed cap to prevent runaway speed.
These are temporary stability values, not recovered retail tuning. The earlier
held-frame acceleration made speed grow continuously while a button stayed
down. It does not have
rigid-body integration, wheel contacts, friction impulses, board/skater joint
constraints, retail character animation, or retail collision response. The
right-stick recognizer classifies basic Flick-It directions and rotates the
board physics transform in the air. When the retail CAS model is loaded, its
board geometry is rendered from that separate transform. The rider remains in
a bind pose; authored animation is not playing yet. The XInput mapping is still a prototype. Rust reference code
confirms that its retail listener publishes right-stick board-adjust angle,
magnitude, and tweak values continuously, while grabs are separate trigger
intents. That is useful input-path evidence, but the renderer does not yet run
the stock action/motion graphs, so the simple down-then-flick recognizer here
is not equivalent to Skate 3's complete trick input.

The local Rust reference has a rigged skater export (one skin, 37 nodes, zero
embedded animations) and the original
`OnBoard.abin` / `OffBoard.abin` animation banks. Rust validates the two banks'
shared eight-part hierarchy and decodes clips to a 131-bone pose. Its skater
runtime then feeds action/motion graphs, pose evaluation, and physics packets.
Those structures provide a strong reference, but the C++ renderer still needs
a native decoder, skinning, clip sampling, and graph/input integration before
authored animations play. The next step is validating decoded source clips
against the retail hierarchy and default CAS mesh, then adding that runtime
path before replacing the kinematic update with the native body/contact
solver.

