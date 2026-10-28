# Retail Low camera (Skate 3)

Status 2026-10-27: ported from the Skate 3 camera candidate in the Rust recomp (`skate 3 recomp/crates/skate-core/src/camera`,
`crates/skate-game/src/camera`; both written from TU3 listings 82DF..82E0, marked "native correctness unverified") and fed with the
retail data. `src/camera_rig.cpp`, `include/skate3/camera_rig.hpp`, test `tests/camera_rig_tests.cpp` (ctest
`camera_rig_retail_profile`). An earlier first pass was built from the Skate 2 rewrite; that is withdrawn (the engines differ), the
Skate 2 code is not used as a reference any more.

## Data (RECOVERED from the retail files)
- Selection graph: `data/script/camera/Default_cameragraph.stategraph` (+ `cameragraph_low.xml`/`cameragraph_high.xml`) in
  `miscload.big`, camera type 0 = Low. Extract with `skate3_big_extract miscload.big cameragraph_low.xml OUT`.
- Attribute classes in `db.big`: `camera_shots` (243 collections, tree of blend shots), `camera` (collections `dynamics`,
  `subject_tracker`, `rotation`, ...), `camera_tracker` (heading, elevation, pan, tilt, distance), `camera_lag_profile` (push, pump),
  `camera_compass/default`, `camera_positioner/default`. `skate3_camera_profile DB.big private/camera.s3cam names.txt` writes every
  field by retail name (names come from the Rust loader and `names.txt`); `skate3_camera_dump` prints one class readably.
- Skate 3 shot layout (offsets): 0x48 name, 0x4c WorldHeading, 0x50 TransitionTimeUnits, 0x54 TransitionTime, 0x58 SmoothingYaw,
  0x5c SmoothingPitch, 0x60 SmoothingElevation, 0x64 SmoothingDirection, 0x68 SmoothingBlendValue, 0x6c ShotType, reference weights
  0x70 Trajectory, 0x74 (10th, unnamed), 0x78 Hips, 0x7c Head, 0x80 Grind, 0x84 Feet, 0x88 DampedCOM, 0x8c COM, 0x90 Board,
  0x94 Anchor, 0x98 ReferenceBoardOffset, 0x9c PositionHeading, 0xa0 PositionElevation, 0xa4 PositionDistance, flags 0xa8..0xad,
  0xb0 CompassNorth, 0xb4 CollisionType, 0xb8 Anchor, 0xbc Opacity, 0xc0/0xc4 blur, 0xc8 FramingYaw, 0xcc FramingRoll,
  0xd0 FramingPitch, 0xd4 LensLength, 0xd8 BlendValue, 0xdc BlendType, 0xe0/0xe4/0xe8 BlendPoint3/2/1; children 0x30/0x18/0x00.
- Facts: `bl_chase` blends `bl_chase_down/flat/up` by slope (-40..0..70 deg, blend type 6), each blends `_slow`/`_fast` by speed
  (10..20 m/s, type 1) and those blend `_right`/centre/`_left` by lean (type 13). Flat slow centre leaf: aim at the BOARD
  (weight 1) + 0.9 m along up, heading -160 deg, elevation 7 deg, distance 1.8 m, framing yaw 15 deg, pitch -4 deg, lens 12 mm,
  smoothing direction 0.9 / elevation 0.8 / yaw 0.9 / pitch 0.9. Fast: 2.5 m, 5 deg. `low_ollie` keeps the previous framing
  (use-previous), aims at the board, anchor 5 (damped COM), follow-in-air off (the camera height holds), transition in 1.0 / out 0.3.
  `bl_air` blends `air_small`/`air_big` by remaining trajectory time (1..3.5 s).
- Tracker words (names resolved): SpeedClamp, DeltaUmbra (0x14), DeltaPenumbra (0x18), AccelerationClampMin (0x1c) /Max (0x20): the
  heading tracker has min 1000 deg/s^2 far from the target and max 300 near it. Smoothing for the anchor uses the push/pump curves at
  0.5 s (`latch_time`), scaled 0.8 / 0.88, fading out above 4..8 m/s.

## Runtime (ported)
Per camera tick (1/60 s): SubjectPublisher (delayed physical transform, damped COM, anchors, reference points, compass) -> CameraMan
prepare (timing, trajectory/air state, incline) -> graph (`Begin` on state entry only: SetShot + transitionIn/Out) -> CameraMan update
(mirrors, shot update, anchor bind, BindShot, rig update, composer, orientation) -> frame. Rig update: mode, reference height (follows
the anchor immediately when follow-in-air is set), heading/elevation trackers (error gate 45 deg, smoothing = 1-(1-s)^2), anchor tracker,
framing (anchor change keeps the camera in place), positioning (distance tracker 7 m/s, accel 10, smoothing 0.8). Orientation: pan/tilt
angle trackers, roll about the view axis. FOV = atan(35/(2 lens))*114.59 deg, divided by sqrt(aspect+1).
Ported later: world collision (exact TU3 swept-sphere query, `camera_sweep.cpp`) and the drop predictor (see Verification).
Ported later: wall avoidance (path evaluators, trail breadcrumbs; `pillar` scenario).
Ported later: shake (`.shk` samples + landing impulse).
Not ported: grind/manual/wipeout
states, look stick. (2026-10-28: the Low graph's OffBoard branch and its OnBoard HandPlant state are transcribed in
`choose()`, fed by the deck viewer's TU3 subject off the board / in the hand plant; compass headings 6 (orbit), 7
(follow) and 8 are computed exactly by `include/skate3/camera_compass.hpp`; headings 2 and 5 stay 0, as the reference
never writes them. See tools/deck_viewer/README.md "Camera off the board" / "Hand plant camera".)

## Inferred / host-provided
Host values (deck viewer): board-under-skater = deck, head/feet from the hips, damped COM = COM, flat-floor ballistic trajectory
(launch/landing/apex) for the air conditions, steering = host steer, stance via `--camera-goofy`, camera at 60 Hz interpolated with the body phase.

## Verification against the Rust recomp (2026-10-27)
- `tools/compare_camera/`: `export_scenario.py` writes `private/camera-scenario.txt` (retail settings + all 243 shots from the profile and five
  scripted rides: straight, steering circle, low ollie, high ollie, stop/go); `stage.py` + `camera_reference.rs` build an external Cargo
  harness that runs the unchanged Rust `skate-core` `CameraMan` (read-only path dependency; subject publication and the stock graph choice
  are replicated in the harness, collisions replaced by a flat floor at y = -0.1 so the drop predictor sees ground). `tests/camera_rig_tests.cpp
  PROFILE SCENARIO RUST_OUT` replays the same ticks through the C++ port and compares frames (ctest `camera_rig_vs_rust`).
- Result: every scenario within 0.4 mm of camera position and 0.08 deg of look/up direction, FOV identical, 0 shot-choice mismatches.
  The first frame matches to 6 decimals, which also confirms the retail data mapping (shot tree, distances, trackers).
- Also checked: all 243 `camera_shots` read (74 blend, 169 leaf); the 50 shots reachable from the Low graph form complete trees.
- Finding: without ground the Rust drop predictor raises the camera elevation continuously (the camera tilts to keep a drop in view).
- Drop predictor port: five probes along the horizontal travel direction, each a horizontal and a downward fat line (radius 0.01 and 0.1),
  depth/angle selection, elevation step 0.1 deg + 0.04545 deg per degree of error (cap 1.6 deg per tick), clamps 70 deg (40 offboard),
  threshold 15 deg; results are consumed one update later. A `ledge` scenario (4 m drop at z = 40, floor shared by Rust harness and C++ test)
  matches within 0.4 mm / 0.07 deg. Harness fix: `MaxDropDistance` (6.0) is read from the profile instead of a hard-coded 7.0.
- Sweep port: `camera_sweep.cpp` vs skate-core `triangle_segment` on 40,000 seeded cases (ctest `camera_sweep_vs_rust`).
- The Rust camera itself is a candidate ("native correctness unverified"), so this verifies the port, not the game.

## Camera-only publication boundary (2026-10-27)

The standalone camera commit leaves the physics/root/IK/animation work local. The camera owns its PointGraph evaluator and has no dependency on the unpublished ground-orientation module. Its viewer publishes physical deck up as the HOST fallback until the separate native reckoning publisher is integrated. This input is provisional; camera differential tests verify the rig with supplied subject snapshots, not that fallback or game parity. Gameplay presentation and camera interpolation remain at the same body accumulator phase.

Publication validation (2026-10-27): isolated camera-only changes on main
34e6a6d compile in build-vulkan-debug Release with single-node MSBuild.
CTest passes 46/46, including camera_rig_retail_profile, camera_rig_vs_rust,
and camera_sweep_vs_rust. These are candidate/reference comparisons; native
hardware behavior and the HOST subject publisher remain unverified.
