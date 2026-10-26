# Shared Codex / Claude handoff

Format version: 1
Updated: 2026-10-25
Updated by: Codex
Checkpoint: rolling ollie momentum loss fixed; angular-only takeoff hook; native graph/root parity still incomplete

## 1. Active task and user instructions

Latest (Claude, 9): user asked for more Skate 3 physics parity. Recovered two
standing unknowns (research/OLLIE_PATH.md "Slot-292 settings and solver
iterations"): solver iterations = 50 (82763E00 mode 3 / ctor 82AE4D8C;
RWMaxIterations is NOT the source); slot-292 = INFERRED anim_motion/jumping
(+1636/+1884/+1876 bools, +1872/+1880 floats; Rust mislabels types);
finalization 82BDC4DC..530 RECOVERED incl. NaN polarity + physics_mode +76.
New S3DECK04 profile private/board-v4.s3deck (Run-Viewer prefers it). Code:
ollie_graph.hpp/.cpp (TrickHeightSettings fields, trick_height_settings(),
allow_height_override), deck_lab (S3DECK04 reader), board_profile.cpp,
deck_viewer main.cpp, CMakeLists (v4 ctests), Run-Viewer.ps1. Sonnet subagents
did the searches; claims verified here. Uncommitted.

Latest user task: ollie loses all rolling momentum; fix it now. Fixed the
free-board viewer's takeoff integration and rebuilt the playable viewer.
Continue real C++ Skate3 Xbox TU3/Easy work using original/reference evidence.

COM blocker is resolved, not an axis/origin mystery: exporter omitted AddBindPose.
All four listed next steps now have an initial implementation: corrected private
export, C++ reader, stock COM into pop, animated hook target, tests. This does
NOT mean the general animation graph/skater or Xbox parity is complete.

Do not guess native tuning/clamps/fallbacks. Unknown settings/host observations
stay explicit. Native numerical/order rules remain. No Rust source edits,
RPCS3 access, commits/pushes or history rewriting without user instruction.
User consolidated on main; do not recreate deleted branches automatically.

## 2. Repository and working tree

- Repo: M:/Skate 3 Modding and saves/Native build/skate 3 cpp, branch main.
- Verified HEAD1dd458c; physics milestone c7b642b; origin/main previously6b6df52.
  Check Git again before new work. No Git staging/commits/pushes this turn.
- All accumulated Codex rendering/controller work and Claude gesture/jump/hook/
  graph/viewer work remain uncommitted. Preserve everything. Pre-existing
  docs/rendering/HANDOFF.md edit remains untouched.
- Newest files: include/skate3/animation_pose.hpp, src/animation_pose.cpp,
  tests/animation_pose_tests.cpp, research/OLLIE_POSE.md. Edited CMakeLists.txt,
  include/skate3/ollie_graph.hpp (selected clip/time accessors),
  tools/ollie_pose_export/main.rs, tools/deck_viewer/main.cpp/README.md,
  PROJECT_MEMORY.md, research/OLLIE_PATH.md and this handoff.
- Game binaries/listings/data stay ignored private/ or research/private/;
  generated game-code transcriptions stay ignored src/generated/.
- Prior long checkpoint preserved privately as
  private/handoff-before-com-consolidation-20261025.md. Detailed evidence lives
  in research documents below, rather than contradictory old "Latest" entries.

## 3. Implemented state and evidence

Read research/OLLIE_POSE.md first, then OLLIE_PATH.md, GESTURES.md,
BOARD_ASSEMBLY.md, JOINTS.md and PARITY_STATUS.md. Renderer history is in
WHEEL_GROUND_CONTROLLER.md, BOARD_POSE_CONTROLS.md and BOARD_RENDER_ASSETS.md.

- Seven dynamic bodies: four spheres, two truck capsules and deck; six joints,
  two truck drives, original collision contacts, contact->joint->drive solver
  order. Constructor records use owned Attribulator values, not Rust constants.
- Original retail board assets render through V3 rig data. Native common -X
  axle reference is retained (front0-1, rear3-2); earlier constructor-rest
  override was wrong and caused24mm visual sinking. Residual mesh/primitive
  clearance difference up to1.92mm was measured, not hidden with a lift.
- XInput: LS steer, A/X push, B brake, Back reset, Start pause, RB step, Y cyan
  forward arrow (keyboard U). Right stick runs native gesture recognition.
  Push/brake/steering host controls remain diagnostic, not retail input parity.
  User confirmed flick recognition/pop. Steering sign correction is Claude's
  newer version; do not restore Codex's older sign from historical logs.
- Recovered pop82D93618 and set-board-velocity82C04168; S3DECK03 owned
  physics_jump + five physics_mode layouts. Separate static hook target body
  (reaction7, world8); native hook enable/disable routines/transcriptions.
  Default launcher prefers private/board-jump.s3deck when present.
- Existing provisional OllieRunner selects stock T_Ollie takeoff/air clips and
  fires JUMP tick9; root graph/clip attributes/flags are only partially recovered.
- **Pose export fix:** apply unchanged reference pose_add::add(motion,
  RIG_TPOSE,true) BEFORE matrix/hierarchy and physics-part mapping. Native
  rig_Tpose string820D7188, Init82B97E38 and AddBindPose82B98118 support this.
  Part0 is asserted Skateboard_Root. No axis flip or invented COM offset.
  Ordered24-part COM now stands~0.59..0.63m above board crouched and~0.95m at
  high ollie launch. Neutral posture/head_has_hat=false are explicit.
- S3POSE02 requires REFERENCE RIG_TPOSE and SOURCE bank identity. C++ reader
  rejects legacy S3POSE01, malformed/nonfinite/incomplete data and duplicates.
  private/ollie.s3pose regenerated; old export preserved as
  private/ollie-unbound-before-fix.s3pose. SHA256:
  eba8439ebb800106d1b57ed3cfc5376f033ef3152102ac515a9a81f3c7e4eed9.
- Viewer puts stock world-space COM in processed+592; updates the hook from
  stock board pose throughout takeoff/flight. Reuses native82C00940 for target
  quaternion. Angular-only hook throughout takeoff/flight, ground
  disable/drag restoration on landing. Reset clears runner and restores drag.
- No Rust runtime dependency: Rust is unchanged offline decoder/reference only.

## 4. Validation and reproduction

Slot-292/iterations (Claude, rerun now): see section 1; build and
build-vulkan-debug Release ctest 27/27 and 30/30.


MSVC19.44, /W4 /WX /fp:strict, VS2022 x64:

- Latest momentum fix: fresh build-vulkan-debug Release tests/viewer rebuilt;
  ctest28/28 passes. Fresh build Debug pose tests423/423 pass (Release423 too).
- Moving regression +5m/s -> 4.66099 at JUMP, minimum4.56802 in flight;
  -5 -> -4.78018, minimum4.57204 in direction of travel. Both horizontal
  pop words preserved exactly. Old linear-soft takeoff dropped5 to0.0625163.
- University moving viewer: 1200 settle +200 push +30 ollie ticks, push released; speed4.70741 ->4.59433m/s, zero Vulkan validation messages (4frames).
- New standing trajectory: launch9, land65, pop3.85846 unchanged,
  COMheight0.950424, rise1.12035. Older trajectory numbers below are historical.
- Takeoff now uses existing angular-only hook (82C05658), an explicit HOST
  limitation until translating root/skater target ownership is recovered.
  No speed restore/extra impulse, kernel or stock tuning edits. Detailed cause
  and evidence: research/OLLIE_POSE.md final section. Only main.cpp, pose tests
  and these two handoff/research files changed for the momentum fix.

- build Release full build, ctest **25/25** pass.
- build-vulkan-debug Release full build, ctest **28/28** pass.
- New pose checks **150 Release and150 Debug**: strict reader, signed zero,
  frame/end selection, affine COM rotation/translation, positive-X quaternion
  convention, stock COM positivity and actual native-solver launch/landing.
- Stock flat-floor pose chain: launch9, land66, COMheight0.950424m,
  pop3.85846m/s vs5.7893m/s with deck-as-COM in SAME unchanged kernel;
  board rise1.13698m, max forward-Y tilt0.770626.
- University1200 settling ticks +16 pose ticks: inspected
  private/ollie-pose-pop.png, pop3.8584, height0.950447, rise0.526894;
  zero Vulkan validation messages. Full150-tick viewer run launches/lands,
  rise1.1367, returns ground; zero messages.
- Existing board smoke1209 checks, support mask15,1200 ticks, FNV64
  **907bd60540e0ba1c**, unchanged. Two fresh pose exports byte-identical.
- Initial /WX fixture error (int-to-float map literal) corrected; no remaining
  failing checks. Rust's existing atomic deprecation warning left untouched.

Run VIEW_DECK.cmd; right-stick flick down then up. Native animations are
private inputs, not distributed. Reproduce corrected export with fresh paths:

```powershell
python tools/ollie_pose_export/stage.py "../skate 3 recomp" NEW_PRIVATE_STAGE
cargo build --release --offline --manifest-path NEW_PRIVATE_STAGE/Cargo.toml --target-dir NEW_PRIVATE_STAGE/target
NEW_PRIVATE_STAGE/target/release/ollie-pose-export.exe ASSET_ROOT NEW_OUT OLLIE_LOW_G OLLIE_HIGH_G OLLIE_LOW_A OLLIE_HIGH_A R_ANTIC_OLLIE_N_0_CYC
cmake --build build-vulkan-debug --config Release --parallel 8
ctest --test-dir build-vulkan-debug -C Release --output-on-failure
cmake --build build-vulkan-debug --config Debug --target skate3_animation_pose_tests --parallel 8
build-vulkan-debug/Debug/skate3_animation_pose_tests.exe --stock private/ollie.s3pose private/board-jump.s3deck private/ollie.s3clips
```

Viewer automation: PROFILE MAP --advance-ticks 1200 --ollie-test-ticks 16
--start-paused --frames 4 --no-controller --validation --screenshot PRIVATE.png.
--ollie-poses PATH selects export.

On fresh clone regenerate all8 tools/listing_transcriber JSON configs. Generator
refuses overwrite; use fresh ignored outputs, compare/install to src/generated.
Owned assets: ../recomp build/data/installations/eca3010fa39e4723a617c970ef0e0190/assets.
CMake/CTest are VS2022 BuildTools Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin.
Licensed IDA9.5 and Vulkan SDK installed. No fresh IDA/hardware work this turn.

## 5. Open problems and failed checks

- **HOST world carrier** is frozen to actual deck orientation at takeoff entry;
  origin tracks current deck with animation-board translation removed. This is
  not SkeletonRootFrames82BE0318, root prediction, landing/IK or a skater body.
  Other processed skater observations still use explicit host fields.
- **Key hold** of final decoded poses is provisional: native SQT interpolation
  before bind/hierarchy and transition/phase blending are not implemented here.
- Existing provisional graph transition timing, antic strength1, endpoint child
  selection and mask0x05 remain. Slot292 class/flags(+1636/+1884/+1872..1880)
  are unresolved inputs; do not silently assume Rust's defaults as truth.
- Actual skater mass/forces/input-driven crouch, animation target derivatives,
  full hooking/root ownership remain incomplete. Native springs can overshoot
  authored pitch in this partial assembly; do not hide it with angle clamps or
  jump-height tuning. Optional older drive normalization/projection mismatch
  remains undiagnosed.
- Original world broadphase/island/exclusions/self/dynamic collision ownership
  and live iteration-count writer (stock25 vs observed50) remain incomplete.
- Base media1488D4E4 vs update5C087C2C and signature warning persist.
  Nothing is hardware-verified Xbox parity. Render shadows remain approximate.

## 6. Next actions, in order

1. Let user test the updated flick/animated board. Preserve all uncommitted work;
   no commit/push without request. Do not reintroduce zero-COM or raw delta pose.
2. Recover native animation root/world carrier and processed COM producer using
   unchanged animated_skeleton.rs, skeleton_root.rs and TU3 evidence. Native
   world/root prediction, carrier timing and board offsets should replace the
   explicit host carrier before claiming full skater parity.
3. Port actual clip interpolation/transition/PhaseBlend and crouch/antic graph
   ownership (consult existing reference first), identify slot292 and verify
   attribute initialization/finalization. Preserve explicit backends/order.
4. Investigate target velocities/drive projection arithmetic and physical skater
   coupling if pitch/pop diverges. Do not substitute a cosmetic pop impulse.

## 7. Handoff update protocol

Keep these seven headings. Check Git/files before resuming; never trust old
paths/deleted branches or overwrite another contributor's checkpoint. Replace
stale current state, preserve detailed evidence in research, stable facts in
PROJECT_MEMORY.md. Record exact builds/checks/failures, unknown inputs and dirty
paths at milestones and before stopping/context exhaustion. Distinguish newly
rerun results from inherited history. Keep game data/listings/generated code private.
