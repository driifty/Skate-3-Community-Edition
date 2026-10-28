# Helper / twist joints (WIP checkpoint, 2026-10-28)

Status: **WIP, interrupted.** The port compiles (Release, /W4 /WX), its unit test passes, and the viewer
loads it with 0 graph diagnostics on one script. One capture set exists, but nobody has looked at it yet.
The full script rerun, CTest, docs (HAND_ANIMATION.md, README, HANDOFF) and the visual check are still
**not done**.

## The bug

User play test: with **S3SKTR06** the skater's butt pokes out of the jeans in a crouch (side view while riding
or pushing). S3SKTR05 looks fine.

## Diagnosis (verified)

- The S3SKTR06 skin has 103 joints. Before this work only 58 were animated: the 24 body joints
  (`RENDER_POSE ... 24/103 joints on hierarchy bones`) plus the 34 fingers.
- The 12 helper / twist joints fell back to `joints[j]=live[character_part[j]]` (`main.cpp`, the render-pose
  block). That made them rigid on their physical part. The face joints did the same.
  - Helper / twist skin joint indices: L/R ArmTwist 10/34, ForeArmTwist 12/36, ForeArmTwist1 13/37,
    ShoulderHlp 57/56, UpLegTwist 58/59, UpLegHlp 61/60.
- No animation bank (OnBoard / OffBoard) names these bones. TU3 builds them procedurally in the presentation.

## What TU3 does (RECOVERED from the TU3 listing, `text.asm`, and my IDA copy)

- **Setup.** `SkaterPresentation::InitAnimation 82787EA8` does three things:
  - loads `data/anim/SkaterPresentationDB.abin`, the 131-bone presentation skeleton;
  - extracts RIG_TPOSE as the bind;
  - looks up 20 bones (82788640..887D0). The struct order, per side, is: Arm, ArmTwist, Shoulder, ShoulderHlp,
    ForeArm, ForeArmTwist, ForeArmTwist1, UpLeg, UpLegTwist, UpLegHlp.
- **PresDB parents.**
  - ShoulderHlp 70/74 → SPINE3
  - ArmTwist 71/75 → Arm
  - ForeArmTwist(1) 72-73 / 76-77 → ForeArm
  - UpLegHlp 78/80 → HIPS
  - UpLegTwist 79/81 → UpLeg
  - The face bones are 82-130.
- **Per frame.**
  - `8278CBA0` calls `82474A80`, passing {bind SQTs, pose local SQTs, the 20 indices}.
  - It then calls SetData SQT / MATRIX, then PoseWithMatMult, then ExtractData.
  - `82474A80` runs in this order:
    1. twist `82475080` ×8: L arm, L forearm→Twist, L forearm→Twist1, L upleg, then the same for R;
    2. shoulder helper `82475298`, L then R;
    3. up-leg helper `824756E0`, L then R.
- **Ratios.** Attribulator class `animation`, collection `twistbones` (db.big), at layout +432 / +364 / +368 / +328:

  | Hash | Bone pair | Ratio |
  |---|---|---|
  | `Hash_38317705E5A4571A` | arm | -0.55 |
  | `Hash_246FC198B6F1624D` | forearm | -0.5 |
  | `Hash_5CDB40CA8C5A5044` | forearm1 | -0.3 |
  | `Hash_3EB708886E6E4607` | upleg | -0.9 |

  These were read at runtime: see the `HELPERS` line.
- **Swing `82474DA8`** (re-checked in the asm on 2026-10-28).
  - The angle is the acos of the clamped dot between the twice-normalised rotated axis and the normalised axis.
  - The output axis is `cross(once-normalised rotated axis, axis)`. It is **not normalised**: its length is
    sin(angle). This is a TU3 quirk, ported as-is.
- **Twist `82475080`.**
  - `rel = inv(BPsrc)⊗src`
  - `qt = (swing.axis·sin(a/2), cos(a/2))⊗rel`
  - `half = atan(qt.x/qt.w)`, or ±π/2 when w = 0 (`82474ED0`)
  - `dst = BPdst⊗(sin(half·ratio), 0, 0, cos(half·ratio))`
- **Shoulder helper `82475298`.**
  - `A = inv(BPshoulder)⊗shoulder`. `B = inv(BParm)⊗BParm`, which is ≈ identity (a TU3 quirk).
  - d1 is the Y swing of A, d2 the Z swing of A, d3 the Y swing of B. All are converted to degrees ×57.29578.
  - angle1 is (d1·0.5 − 4.671)° if d1 ≥ 9.343, otherwise 0.
  - scale is min(1, 0.944 − 0.003·(2·d1 + d3)) when |d3 + d1| > 9.343, otherwise 1.
  - angle2 = (d2 + 5.843)°.
  - `hlp = BPhlp ⊗ (0, Q1.y, 0, Q1.w) ⊗ (0, 0, Q2.z, Q2.w)`. The scale is written to the SQT scale slot.
- **Up-leg helper `824756E0`.**
  - `rel = inv(BPleg)⊗leg`, with its X swing.
  - k = 0.6 if |deg| > 0.673, otherwise 1.
  - `Q = (axis·sin(a·k/2), cos(a·k/2))`
  - `hlp = BPhlp ⊗ ((0, 0, Q.z, Q.w) ⊗ rel)`
- **Constants (from tu3-mapped.bin).**
  - 822F9340 9.343, 9344 4.671, 9348 0.003, 934C 0.944, 9350 5.843
  - 822F933C 0.673, 821EE79C 0.6
  - 82084620 57.29578, 8206D110 0.0174533
  - 82139A10/20/30 X / Y / Z axes
- **Products.** Quaternion products use Hamilton order with the listing's fused operations.

## What was ported

- **`tools/deck_viewer/presentation_helpers.hpp`** (header-only):
  - the math of `swing`, `twist`, `shoulder_helper`, `upleg_helper` and `update` (= `82474A80`);
  - `rotation_of`, the HOST matrix → quaternion conversion.
- **`tools/deck_viewer/main.cpp`:**
  - **Setup** (after RETAIL_HANDS, S3SKTR06 only):
    - loads PresDB RIG_TPOSE, maps the 20 slots by name, and resolves render parents and skin joints;
    - reads the ratios from `graph->collections()`;
    - prints `HELPERS ...` (with `--hands-trace`, also `HELPERS_BIND` lines).
  - **Per frame:**
    - pose = PresDB bind, with the 8 driver rotations taken from the rendered locals: `inv(global parent)·global`;
    - then `helpers::update`;
    - each helper's global = render global of its PresDB parent × `sqt_to_matrix(pose)`;
    - skin joint = `a2w·global·RX2 inverse bind`.
  - **Flags and traces:**
    - `--host-helpers` keeps the old rigid behaviour;
    - `HELPERS_WORLD` (hips / up-legs in world, under `--hands-trace`) is for capture framing.
- **`animation/data/src/animation_frames.cpp`:** the RAW decoder accepts frame_size 0 when all masks are zero.
  PresDB RIG_TPOSE parts 0 and 9 need this.
- **`tools/deck_viewer/presentation_helpers_tests.cpp`** and the ctest `presentation_helpers_units`: 51 checks,
  all PASS.

## RECOVERED / INFERRED / HOST

- **RECOVERED:** everything in "What TU3 does", the twistbones ratios, and the PresDB bind.
- **INFERRED:**
  - The helpers' translations stay at the PresDB bind values: 82474A80 writes only rotations and the shoulder
    scale.
  - The helper SQT goes through the same SQT → matrix as the other bones (the port's `sqt_to_matrix`).
  - The driver locals TU3 feeds 82474A80 equal the viewer's recomposed render-pose locals.
- **HOST:**
  - the driver rotations are recovered from render matrices (`rotation_of`: Shepperd, normalised columns, w ≥ 0);
  - std acos / atan / sin / cos / sqrt stand in for the XMVector* routines and the vrefp / vrsqrte refinements.

## Measured so far

- `HELPERS ... 12/12 on skin joints; ratios -0.55 -0.5 -0.3 -0.9; rest locals vs SkaterPresentationDB bind within
  0.0438 rad; RX2 binds vs rest helpers 0.0130`.
  - At rest, the helpers land on the skin's RX2 binds as closely as the body joints do (body 0.020).
  - The worst rest/bind gap is RightShoulder, 0.044 rad: OnBoard rest vs PresDB bind. TU3 sees the same gap.
- `ride_ollie_kickflip` 10 ticks: SCRIPT_DONE with graph_diagnostics=0.
- Capture (not yet inspected): `scratchpad\helpers\push_t80_side_compare.png`, laid out before | after | V5.
  - Full path: `C:\Users\manni\AppData\Local\Temp\claude\M--Skate-3-Modding-and-saves-Native-build\f3541cb2-70ce-4cdc-a764-a9de815986c2\scratchpad\helpers\`
  - Script: `scratchpad\capture_crouch.ps1 -Script X -Ticks N [-Advance 60] -Name N -View side|back|front|otherside`

## Ruled out

- **The animation banks.** No OnBoard / OffBoard / hand bank names the helper bones.
- **Skin data.** The RX2 binds of the helpers agree with the PresDB bind carried through T (see above).
- **"animation_twistbones" as a class name.** The ratios live in class `animation`, collection `twistbones`.
- **The Rust reference.** It was not used.

## Open questions

- Does the port actually fix the butt poke? The captures have not been viewed.
  - If not, the face joints and other skin weights are not the cause; check which joints weight the butt
    vertices (UpLegHlp vs Hips vs UpLegTwist) in the S3SKTR06 skin.
- **Is B really ≈ identity?** The shoulder-helper arm term (`inv(BParm)⊗BParm`) is what the listing shows.
  Double-check the register flow at 82475298 once more if the shoulders look off.
- **Face joints** (82-130) are still rigid with the head part. That matches V5, and TU3's face path is out of scope.

## Next steps to resume

1. In `cpp-wt-hand-curl`, run cmake `--build build-vulkan-debug --config Release --target skate3_deck_viewer
   skate3_presentation_helpers_tests -- /m`. The last build was OK.
2. View `push_t80_side_compare.png`. Then capture, always hidden:
   - `-View back` for push t80;
   - the ollie anticipation crouch: ride_ollie_kickflip, ticks ~120-150 (B_ANTIC_INTO / CYC);
   - the Biped walk: offboard_walk_remount with `-Advance 60`, ticks ~216-240.

   Use `-View side` and `-View back` for each. If "back" shows the face, the world is left-handed: use `front`.
3. Run `python scratchpad\run_scripts.py <repo> <out> retail= host=--host-helpers v5=--character
   private/skater-skinned-v5.s3skater`. All runs must exit 0 with 0 graph diagnostics.
4. Run serial CTest (`ctest -C Release -j1`). `animation_pose_stock` flakes in parallel only.
5. Fold this file into a "Helper joints" section of `research/HAND_ANIMATION.md`, and update the README "Hands"
   section (`--host-helpers`) and HANDOFF.
6. Commit with the Co-Authored-By line and report to the coordinator. No push, no merge.
