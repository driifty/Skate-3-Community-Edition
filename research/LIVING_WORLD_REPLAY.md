# Living world in the replay editor

Pedestrians and traffic in the replay editor (Back during play / Create > Replay Editor). Before this, the replay
recorder (`viewer/examples/replay_host.hpp`, since 2026-11-24 `replay/capture` capture.hpp) kept only the board, the skater's joint palette, the gameplay camera and
the hips. The population stayed in its live state while the take was scrubbed, played or reversed. The sim is held
while the editor is open, so pedestrians froze where they were and did not rewind with the skater.

Evidence labels: **R** RECOVERED (TU3 binary, headless IDA 9.5 on a scratch copy of
`s3 partial debug symbols/sk83_tu3.i64`), **I** INFERRED, **P** PROVISIONAL, **HOST** port-only choice.

## 1. TU3 (RECOVERED unless marked)

| Address | Symbol | What it does |
|---|---|---|
| `0x827BF090` | `LivingWorldPresentation::DoSimSubmit(DataProvider*, LivingWorld::Manager const*)` | Each sim submit writes every living-world entity into that tick's DataSysMan frame. Records are 16-byte aligned, one array per entity kind, each led by its `tEntityLivingWorldID`. The anim command buffer goes into the same frame (the compressed pose data, `mCompressionBuffer`). Full hand/face pedestrians also get three blend-pose token streams through `FillBlendPoseStream 0x827C0B50`, capped at 300 tokens (`0x12C`). |
| `0x821AA0F8` | `cLivingWorldPresEntityManager::kReplayDataTypeSizes` | Four record sizes: 128, 96, 80, 112 bytes. Retail has pedestrian, vehicle, prop and dynamic-object records (`tPedestrianReplayData`, `tVehicleReplayData`, `tPropReplayData`, `tDynamicObjectReplayData`). **I**: the sizes are in that order. |
| `0x827BADD8` | `cLivingWorldPresEntityManager::UpdateLivingWorldPresentationEntities(prev, current, percent)` | Draws the population from two recorded frames. It indexes the previous frame's entities by ID. For each entity in the current frame: if it is also in the previous frame, the transform is `rw::math::vpu::SLerp(prev, current, percent)` and `UpdateFromReplayData(prev, current, percent)` runs. If it is new, it is shown at the current frame's data with percent 1.0 (prev = current). If it has no presentation entity yet, it is created (`CreateLivingWorldEntity 0x827BB568`) at the current frame's matrix and `UpdateFromReplayData(cur, cur, 1.0)`. An entity missing from the current frame is destroyed (`DestroyLivingWorldEntity 0x827BB640`). |
| `0x827BCF58` | `cLivingWorldPresEntityManager::UpdateAnimationPoses` | For each presentation entity: when the entity's blend flag is set, `SetData(SQT, prev)`, `SetData(SQT, current)`, then `AnimCommandSystem::Blend(manager percent)`. Otherwise only the current SQTs. Then `PoseWithMatMult` and `ExtractData(MATRIX)`. The pose shown is the two recorded local poses blended by the frame percent. |
| `0x827C2448` | `cPresPedestrian::UpdateFromReplayData` | Decompresses six per-part axis-angle quaternions from the current record (`QuatDecompressAxisAngle`). It copies the colour / part indices and a byte + float from the record: the forced fade `+0x264 / +0x268`, which is written only here (`research/park_editor/remaining.md` 6.2.5). |
| `0x827C3E90` | `cPresDynamicObject::UpdateFromReplayData` | Per LOD part, `SLerp(prev, current, percent)` of the part matrices. Same rule as pedestrians. |
| `0x827C1188` | `cLivingWorldPresEntity::Update` | Opacity is the camera-distance fade from the presentation camera, combined (min) with the spawn fade. This applies in replays as well: the camera is the replay's. |

So in TU3 the living-world presentation is driven from DataSysMan frames both live and in a replay. A replay simply
feeds older frames, so pedestrians and traffic rewind, play and reverse with the skater. Leaving the replay is
`DataSysMan::ResetSystem 0x82726B68`. The simulation itself is never rewound, so live play resumes from the state
it was paused in. **I** from the editor flow already documented in `research/REPLAY_EDITOR.md`.

Not recovered: the exact byte layout of `tPedestrianReplayData`, the compressed SQT format, and whether
`cNoSimPresPedestrian` (`AddNoSimPresPedestrian 0x827BAB28`, used for the challenge sign-up characters) is recorded.
It is created by a direct call, not from replay data, so **I** it is not in the frames.

## 2. Port

- `lw::System::replay_record()` (`tools/deck_viewer/living_world_system.hpp`) builds one `ReplayFrame` per kept
  replay frame. It has one record per pedestrian slot and one per vehicle slot.
  - A pedestrian record holds active, spawn id, placement, clip + time + mirror, the crossfade weight, the
    crossfade's from-pose, the external pose and the spawn fade.
  - A vehicle record holds active, spawn id, placement, wheel roll (`travelled`) and the spawn fade.
  - **HOST**: TU3 stores the compressed SQTs. The port stores the deterministic inputs of `Pedestrian::locals`
    instead, so 5400 frames stay small.
  - The from-pose and the external pose are shared (`shared_ptr`) across frames while they do not change.
  - **HOST** entity identity: a viewer instance is fixed per slot, so the slot is the entity. Each record carries a
    spawn id. A new id is assigned when a slot goes inactive → active, or moves more than 4 m in one tick (a slot
    reused for a new spawn). Two frames with different spawn ids are not blended. This matches TU3's "new in the
    current frame → percent 1".
- `ReplayRecorder::capture(..., extra)` (`viewer/examples/replay_host.hpp`; now `replay::Recorder`, `replay/capture`) calls the builder only for a frame it keeps
  (at most one per sim tick). The builder gets `restart = true` for the first frame after `clear()`.
  `sample(t)` returns the two frames around `t` (`extra_prev`, `extra`) and `extra_percent`. A cut frame and the ends
  of the recording return `extra` alone at percent 1.
- `PauseMenuHost::replay_frame` calls the host's `replay_extras(viewer, sample, camera)` after it places the editor
  camera. `tools/deck_viewer/main.cpp` sets that callback to `lw::System::pose_replay`. It:
  - blends each pedestrian's two recorded local poses (`anim::blend_sample`, the counterpart of
    `AnimCommandSystem::Blend`);
  - blends the two placements with the replay's matrix blend (`replay_math::joint_blend`: lerp + nlerp/slerp,
    standing in for `rw::math::vpu::SLerp`);
  - computes the opacity from the editor camera with the recorded spawn fade;
  - draws pedestrians at LOD 0, hiding the LOD 2 instance (TU3 draws LOD 0 in replays, `RENDER_CULL_LOD.md` 1.4);
  - hides slots that are inactive in the frame.
- The live sim is not touched. While the editor is open the live `pose()` is skipped, and `lw_posed` is cleared. On
  the first frame after the editor closes, `pose()` draws the live population again, at the state it was held in.
  One frame (the closing one) still shows the last replay pose.

### Not covered

- Ambient AI skaters and the follow-the-leader leader (`ais_`) are not recorded. They keep their held live pose in
  the editor. Their palettes depend on the leader helper / finger / face rigs (follow-mission code; follow-mission
  work is off-limits).
- Challenge sign-up characters (`signups_`) are not recorded (**I** as TU3's NoSim pedestrians, see above).
- `--living-world` test actors (`lw_pedestrians`, `lw_vehicles`, `lw_ai_skaters` in `main.cpp`) are not recorded.
- Pedestrian hand / face streams (full hand/face pedestrians in TU3) are not modelled by the port's pedestrians at
  all.
- The opacity's speed term uses the live `speed_kmh_` (**HOST**). The University records have speed 0, so it has no
  effect there.

## 3. Verification

- CTest `replay_recorder_tests` covers the extra-record channel:
  - the record is built only for kept frames;
  - the restart flag is set on the first frame and after `clear()`;
  - the two ticks around the playhead come back with the right percent;
  - the ends and a reset cut return the newer frame alone;
  - frames after the cut blend again.
- `lw::System::replay_record` / `pose_replay` need the population's assets. They are not unit tested and were not run
  live (no viewer run without the user asking).
