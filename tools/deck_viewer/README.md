# Board / free-deck viewer (physics-owned diagnostic)

Ollie pose update: flick the right stick down then up with the S3DECK03 profile,
private/ollie.s3clips and **bind-composed S3POSE02** private/ollie.s3pose.
The launcher prefers private/board-jump.s3deck when present. The stock COM now
feeds the pop and board animation drives the hook; this remains a partial graph
and root-carrier implementation. See `research/OLLIE_POSE.md` for regeneration,
checks and remaining parity gaps. `--ollie-poses PATH` selects the pose library;
`--ollie-test-ticks N` runs a reproducible takeoff/air/landing sequence after
`--advance-ticks` for inspection. Legacy unbound pose exports are refused.

`S3DECK02` profiles run the full seven-body board: four wheel spheres, two truck
capsules, six joints, two truck drives and the existing deck. Every fixed tick
runs contact -> joint -> drive passes, then body integration. Retail board
geometry now follows all seven bodies through original per-vertex bone
ownership. Optional GP volumes come from actual world-space collision records.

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
legacy free-deck test. The retail assets use the shared viewer/renderer; the
playable controller is separate.

Export the stock board from owned Xbox archives once (Pillow and NumPy needed):

```powershell
python tools/retail_board_export.py --reference-root "../skate 3 recomp" --game-data "../skate 3 data/game/data" --attrib-dump build/tools/physics_attrib_dump/Release/skate3_physics_attrib_dump.exe --output private/retail-board
```

The launcher automatically loads `private/retail-board/board.s3skater` when
present. Geometry, textures and provenance remain ignored/private. See
`research/BOARD_RENDER_ASSETS.md` for source hashes and binding limitations.

## Controls and automation

- **XInput controller (default):** left stick steers; hold **A/X** to push;
  **B** brakes without commanding reverse; **Back** resets; **Start** pauses;
  **RB** single-steps while paused; **Y** toggles the forward arrow. First
  connected controller among slots 0..3 is used and disconnect clears input.
- A small cyan arrow shows the actual deck local +Z forward direction by
  default. Keyboard **U** also toggles it. It follows orientation, not velocity.
- Space: pause/resume; N: one fixed tick while paused; T: reset/drop.
- Hold Up: push along the board; Down: brake/reverse. Left/Right: steer through
  the existing truck drives. These are HOST TEST inputs, not retail skater input.
  Push is applied per fixed physics tick, independent of rendering frame rate.
- Default test push acceleration is explicitly 1.5 m/s^2 (`--push-acceleration`).
  Steering magnitude uses the profile's TruckTwistAngle (`--steer-degrees` override).
- H: toggle GP/contact overlay (hidden by default with the retail model).
- G: toggle reference axes/bounds/spawn gizmos (also hidden by default).
- J: toggle the approximate soft contact shadow. `--no-board-shadow` disables it.
- `--board-model PATH` selects an articulated S3SKTR03 bundle;
  `--no-board-model` deliberately selects the GP-only diagnostic.
- `--wire-volumes` starts with the collision/contact overlay enabled.
- Right mouse/orbit and wheel: existing debug camera controls.
- Cyan volumes: wheels; blue: trucks; orange: deck. Yellow contact A->B and
  green normals come from the last solved tick. Default per-body axis markers
  are suppressed so the actual volumes remain visible.
- `--no-vsync` uncaps rendering; simulation remains on the profile timestep.
- `--validation` enables Vulkan layer checks.
- `--msaa N` sets scene anti-aliasing samples (default 4, clamped to the GPU); `--no-aa` turns it off.
  The pause-menu blur and UI draw single-sampled after the resolve, so they are unchanged.
- `--advance-ticks N` performs N fixed ticks before presentation, then uses a
  static close inspection camera. It does not change the physics timestep.
- `--frames N --screenshot private/board.png` automates presentation/capture.
  Keep screenshots private. Snapshot rejection is reported as an error.
- `--start-paused` freezes the initial presented state. `--drive-ticks N` runs
  fixed test-input ticks after `--advance-ticks`; `--test-push -1..1` and
  `--test-steer -1..1` supply reproducible inputs (positive steer means left).
- `--no-controller` makes automation independent of attached pad inputs;
  `--no-forward-arrow` hides the heading marker. `--inspection-height .08`
  gives a low contact inspection camera after `--advance-ticks`.

The title/console distinguishes seven-body versus free-deck mode. Both are
TU3 candidates with an unresolved base-image identity warning, not
hardware-verified Xbox parity. V3 projects physical wheel spin onto retail bone
axles and uses the game's common -X reference for both solved truck axles;
the full animated carrier
and wobble controller are absent. The contact shadow is approximate, not native
Xbox shadow rendering. See `research/BOARD_POSE_CONTROLS.md`.
The later wheel-ground correction and controller checks are documented in
`research/WHEEL_GROUND_CONTROLLER.md`.
