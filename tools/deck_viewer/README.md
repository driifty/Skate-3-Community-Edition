# Board / free-deck viewer (physics-owned diagnostic)

`S3DECK02` profiles run the full seven-body board: four wheel spheres, two truck
capsules, six joints, two truck drives and the existing deck. Every fixed tick
runs contact -> joint -> drive passes, then body integration. Shapes are drawn
from the actual world-space GP volumes; nothing is snapped to a floor.

`S3DECK01` still deliberately runs the old free-deck lab. There is no automatic
physics fallback. This is not a skater controller: arrows add velocity as an
explicit host test input, not recovered pushing. The hook body, animation/input
coupling and original island/broadphase scheduling remain outside this viewer.
See `research/BOARD_ASSEMBLY.md` and `research/JOINTS.md`.

## Build and run

Regenerate the ignored joint/drive row-builder includes first. Generate
`private/board.s3deck` from retail db.big and the existing legacy deck profile
using `tools/physics_attrib_dump`.

```powershell
cmake -S . -B build-vulkan-debug -G "Visual Studio 17 2022" -A x64 -DSKATE3_BUILD_VIEWER=ON -DSKATE3_BUILD_DECK_VIEWER=ON
cmake --build build-vulkan-debug --config Release --target skate3_deck_viewer
build-vulkan-debug/tools/deck_viewer/Release/skate3_deck_viewer.exe private/board.s3deck PATH/University.skate
```

`VIEW_DECK.cmd` selects `private/board.s3deck`. Pass
`scripts/Run-Viewer.ps1 -Mode Deck -Profile private/deck.s3deck` for a deliberate
legacy free-deck test. No renderer-owned code or game-controller UI was changed.

## Controls and automation

- Space: pause/resume; N: one fixed tick while paused; T: reset/drop.
- Arrows: add linear velocity (host TEST input, not native skating input).
- Right mouse/orbit and wheel: existing debug camera controls.
- Cyan volumes: wheels; blue: trucks; orange: deck. Yellow contact A->B and
  green normals come from the last solved tick. Default per-body axis markers
  are suppressed so the actual volumes remain visible.
- `--no-vsync` uncaps rendering; simulation remains on the profile timestep.
- `--validation` enables Vulkan layer checks.
- `--advance-ticks N` performs N fixed ticks before presentation, then uses a
  static close inspection camera. It does not change the physics timestep.
- `--frames N --screenshot private/board.png` automates presentation/capture.
  Keep screenshots private. Snapshot rejection is reported as an error.

The title/console distinguishes seven-body versus free-deck mode. Both are
TU3 candidates with an unresolved base-image identity warning, not
hardware-verified Xbox parity. Rendering is still the existing diagnostic map.
