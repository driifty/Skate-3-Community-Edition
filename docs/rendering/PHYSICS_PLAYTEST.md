# XInput physics playtest

Build `skate3_physics_debug_demo` from the renderer worktree, then run the
launcher. It prefers `private\University.skate`, then searches the local
Skate3Rust installation for `University.skate`. If the local
`F:\downloads\skater project.glb` exists, the launcher converts it once to an
ignored bundle in `private/` and loads the static skater mesh:

```powershell
.\PLAY_PHYSICS.ps1
```

To choose another map, pass its path: `.\PLAY_PHYSICS.ps1 -MapPath <path>`.

Pass a `.skate` package instead to see its visual map as well as its embedded
collision. Keep map and generated skater bundle in ignored `private/`; they are
not part of the source tree. The character mesh follows the skater body root
without animation. The board remains a box proxy.

| Input | Action |
| --- | --- |
| Left stick up/down | Accelerate forward/reverse |
| Left stick left/right | Steer |
| A | Jump when grounded |
| X | Brake |
| B | Reset to the map spawn |
| Right stick | Orbit/follow camera |

This is a first movement playtest, not a Skate 3 physics port. Its controller
uses a hand-written acceleration model, gravity, and a downward collision
raycast to stabilize the character above the nearest surface. It does not have
rigid-body integration, wheel contacts, friction impulses, board/skater joint
constraints, character animation, tricks, or retail collision response. Use it
to exercise input, camera, map loading, and early movement feel while native
physics work continues. The next step toward a real physics test is replacing
the kinematic update with an integrated body/contact solver and replacing the
board proxy with the selected CAS assembly.
