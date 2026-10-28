# Retail hand animation WIP — 2026-10-28

> Superseded later on 2026-10-28 (Claude): the blend-pose selector stream is
> recovered and ported (research/HAND_ANIMATION.md), the provisional two-frame
> idle blend below is gone, the RAW compressed-rotation decoder here was wrong
> (now RawDiscretize::QuatDecompress 8258AD20), and the viewer path is built,
> tested and captured (tools/deck_viewer/README.md, Hands). Kept as Codex's record.

Branch/worktree: `codex/hand-curl-wip` in `cpp-wt-hand-curl`. This is isolated
from Claude's checkout. Nothing was committed or pushed.

## Root cause and recovered game path

The previous HOST hand curl was structurally wrong. It rotated regions of the
mesh around the body `LEFTHAND` / `RIGHTHAND` joints because the GLB bridge had
collapsed the character to 35 joints. TU3 does not animate fingers that way.

Recovered from the copied TU3 IDA database:

- `Sk8::Actor::DispatchHandsFaceAnim` (`82593318`) calls
  `SetUpBlendPoseStream` independently for `szLeftHand` and `szRightHand`.
- `Sk8::SkaterPresentation::InitAnimation` (`82787EA8`) loads
  `SkaterLeftHandPres.abin` and `SkaterRightHandPres.abin`.
- `Sk8::SkaterPresentation::InitOffsets` (`82789E18`) appends every left/right
  hand hierarchy bone to the final render pose buffer.
- Simulation loads `SkaterLeftHand.abin` / `SkaterRightHand.abin`, clip
  `POSES`, and registers all 62 frames as fixed SQTs.
- Each hand hierarchy has 17 actual finger bones. The original Arm RX2 retains
  those bones, per-vertex weights, and inverse bind matrices.

Evidence/dumps are under ignored
`research/private/hand-research/pipeline/hand-pipeline.txt` and adjacent output.

## Implemented in the worktree

- Added a bounds-checked RAW (`RD`) animation decoder to
  `animation/data/src/animation_frames.cpp`, ported from the owned recovered
  reference implementation. Both retail hand banks now decode as 17 bones x
  62 frames.
- Extended the skater bundle loader/model for `S3SKTR06`, which stores original
  RX2 inverse-bind matrices.
- Extended `tools/glb_to_skater.py --native-frames` to restore RX2 joint names,
  parents, finger indices, weights, and inverse binds instead of keeping the
  collapsed GLB skin.
- Generated ignored test asset `private/skater-skinned-v6.s3skater` (7,130
  vertices, 11,964 triangles, 62 joints expected from the Arm palette).
- Removed the procedural broad-mesh curl from renderer/viewer APIs and tests.
- Began deck-viewer integration that loads both retail hand banks, composes the
  17-bone hierarchies beneath the animated wrist, and skins them with RX2 bind
  matrices. It currently uses a deliberately labelled provisional blend between
  two authored pose frames; the exact body-clip blend-pose selector stream is
  not recovered yet and must not be described as native selection.

## Validation completed

- `skate3_anim_data_tests` builds and passes.
- Both owned hand banks decode successfully through the new C++ RAW path:
  `SkaterLeftHand.abin` and `SkaterRightHand.abin`, each 17 bones / 62 frames.
- V6 exporter completed successfully and topology/UV/native-frame checks passed.

## Current stop point / required cleanup

The user asked to stop before the full viewer compile completed. The attempted
viewer build hit shader generation first: `renderer/shaders/map.vert:66` fails
because this build invocation's GLSL variant has unavailable `nonuniformEXT`,
`textures`, and `samplers`. This is outside the hand code, but means the new
viewer path has not yet compiled or been visually inspected.

Before resuming:

1. Compile the modified C++ without regenerating the broken shader variant, or
   restore the correct configured private shader inputs for this worktree.
2. Fix any C++ errors in the still-uncompiled deck-viewer integration.
3. Remove the temporary `--list-hand-attributes` and `--inspect-hand-bank`
   diagnostic modes from `animation/data/tests/anim_data_tests.cpp`, replacing
   them with focused permanent RAW tests if useful.
4. Run rendering/asset tests, then launch with
   `--character private/skater-skinned-v6.s3skater` and capture close-up hands.
5. Verify wrist/root composition and choose/drive pose IDs from the actual
   blend-pose selector stream. Do not tune guessed Euler curls.
6. Only after visual verification replace the active ignored
   `private/skater-skinned.s3skater`.

No commit/push was requested or performed.
