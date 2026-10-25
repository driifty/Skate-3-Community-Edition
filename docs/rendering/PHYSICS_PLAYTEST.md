# XInput physics playtest

Build `skate3_physics_debug_demo` from the renderer worktree, then run the
launcher. It prefers `private\University.skate`, then searches the local
Skate3Rust installation for `University.skate`:

```powershell
.\PLAY_PHYSICS.ps1
```

To choose another map, pass its path: `.\PLAY_PHYSICS.ps1 -MapPath <path>`.

Pass a `.skate` package instead to see its visual map as well as its embedded
collision. The default run uses the collision viewer and proxy bodies; it does
not load a personal skater model. An explicit `-SkaterModel` path can still be
used for asset-development checks. The retail default CAS model and its rig are
being integrated from the game's own assets.

| Input | Action |
| --- | --- |
| Left stick left/right | Steer (prototype) |
| Left stick up/down | Crouch/pump is not simulated yet |
| A / X | Push (prototype acceleration) |
| Right stick down then up | Pop (prototype jump) |
| B | Brake (prototype action) |
| Y | Mount/dismount is not implemented yet |
| Back | Reset to the map spawn (debug action) |
| LT / RT | Grab inputs reserved; no animation yet |
| Mouse camera controls | Orbit/follow camera |

This is a first movement playtest, not a Skate 3 physics port. Its controller
uses a hand-written push acceleration model, gravity, and a downward collision
raycast to stabilize the character above the nearest surface. It does not have
rigid-body integration, wheel contacts, friction impulses, board/skater joint
constraints, character animation, trick recognition, or retail collision
response. The XInput mapping is being brought into line with Skate's standard
layout, but the input-to-gameplay path is still a prototype. The local retail
male animation database contains a `CAS_STAND` clip (30 frames, 131 bones);
the clip, CAS skeleton and stock model still need to be connected in the
renderer. The next step is integrating the retail CAS rig and skinning path,
then replacing the kinematic update with the native body/contact solver.
