# Board pose fixes, test controls and contact shadow

**Later correction:** see WHEEL_GROUND_CONTROLLER.md. The original standalone
constructor-rest axle override was incorrect; it has been removed in favour of
the game's common -X reference. XInput controls and the forward marker are now
implemented. Older validation counts/screenshots below describe that milestone.

2026-10-25. Supersedes the direct S3SKTR02 binding in BOARD_RENDER_ASSETS.md.
User reported incorrect wheel rotation axes/rear truck orientation and requested
a board shadow plus character-free push/steering controls.

## Pose evidence and adapter boundary

The previous renderer incorrectly treated raw sphere/truck body frames as final
mesh bone poses. TU3's physical-pose worker instead projects wheel-body Y into
truck space, calls signed-angle helper 8296EC98 about Z, then rotates the visual
wheel bone about its **local X** axle. Applying the whole physical quaternion
made wheels tumble around the wrong visual axis. Rear physical truck rest has a
90-degree frame; applying it directly also distorted the rendered assembly.

Read-only reference: GPL-3.0 skate-3-rust-engine
`crates/skate-core/src/physics/skeleton_output/board.rs`, with attribution in
renderer/src/visual_map.cpp. ReXGlue decoder checked the owned candidate slice
**82DB993C..82DBA55C** (776 instructions); the enclosing function is
82DB95E8..82DBA59C (1005 instructions). Evidence stays in ignored scratch/private
storage. Calls at 82DB9A70/9B08/9B88/9C0C reach 8296EC98; following calls reach
82473A08. Prologue confirms r31=16, r30=32, r29=48. The four input vectors are
the physical **Y** columns, not Z. Native axle subtraction is front 0-1 at
82DB9C60, rear 3-2 at 82DB9E00. Tilt clamps/settings and compression/displacement
appear at 82DB9F24..82DBA180. No fresh IDA/hardware comparison was performed.

**RECOVERED:** seven RX2 bone bind matrices, exact one-bone weights, original
topology/UVs, wheel projection structure, truck tilt/compression structure, and
the following physics_skeleton/default settings from the owned db.big:

| Setting | Hash | Raw float word |
| --- | --- | --- |
| TruckTiltScalar | ECDBB05BB9A9C877 | 3f666666 |
| TruckTiltMaxAngle | 770B3ABE0E17C90D | 3e800000 |
| TruckTiltWobbleScalar | 023CBBCDAEBDC56B | 3dcccccd |
| TruckDisplacementMax | 1BA7A9D7C680FFEE | 3c23d70a |

**CORRECTED:** both solved axle vectors use the native fixed -X reference.
The front/rear subtractions already account for the different part order. The
earlier constructor-rest override measured the settled rear axle against the
opposite direction, saturated tilt and buried one visual wheel. That override
and its unused pose API parameter have been removed. The old synthetic rest
fixture failed to model the candidate's settled rear wheel order; the regression
fixture now does. Wheel publication retains the native animation-name versus
physical-body permutation (owner xor 1).

Global bone frames are composed through deck -> truck -> wheel hierarchy; each
skinning matrix is current bone world * inverse original bone bind. Root-owned
baseplates stay with the deck, and mixed-body triangles remain intact. Rear
truck mesh orientation is not inherited from the raw capsule quaternion.

This is **presentation host float** math (host sin/cos/sqrt/acos), not an
instruction-exact new physics kernel or complete native skeleton port. Native
wobble/controller and animated carrier are absent; wobble inputs are explicitly
zero in this board-only viewer. Future full parity must recover the physical
pose producer/animation carrier and confirm body/bone mapping, not tune physics
or fit visual clamps around this adapter. Physics kernels and profiles did not
change.

## Asset format and reproduction

S3SKTR03 = S3SKTR02 payload, followed by seven 16-float column-major bone bind
matrices and four float setting words in the table's order. Decoder rejects
non-finite matrices/settings, negative settings, truncation and trailing bytes.
V1/V2 readers remain supported. The stock new runtime uses V3.

```powershell
python tools/retail_board_export.py --reference-root "../skate 3 recomp" `
  --game-data "../skate 3 data/game/data" `
  --attrib-dump build/tools/physics_attrib_dump/Release/skate3_physics_attrib_dump.exe `
  --output private/retail-board
```

The unchanged reference decoders and owned fallback recipe/model/texture hashes
are reused. Settings are resolved by the existing C++ Attribulator dumper using
field hashes, not copied from Rust tuning constants. All proprietary inputs and
outputs remain private. Two independent V3 exports match SHA-256
**668a609f2c48ce70488926bb246a3af49a64e5a131a215cdcbe86c4fc2e58cdb**.
2620 triangles / 7860 draw vertices / 60 mixed-body triangles remain unchanged.
The prior runtime bundle is preserved privately as board-v2-before-pose-fix.s3skater.
Runtime output replacement is atomic after successful generation.

## Controls: explicit host test inputs

- Hold **Up** to push along the current deck forward axis.
- Hold **Down** to slow/reverse along that axis.
- Hold **Left/Right** to direct the existing two truck drive targets. Releasing
  steering returns their target to zero; no artificial deck yaw is injected.
- **Space** pause, **N** single physics tick, **T** reset/drop, **H** GP/contact
  overlay, **J** contact shadow. Existing follow/orbit camera remains available.

Push acceleration is an exposed **host-test** default of 1.5 m/s^2, adjustable
with --push-acceleration. Maximum steering uses the actual profile's
TruckTwistAngle (stock 14 degrees), overridable by --steer-degrees. These are
not claims about the retail pushing/lean controller. There are no speed clamps,
snapping, artificial yaw velocities or new friction coefficients. No character
or animated hook was introduced.

The held input is sampled for each fixed physics tick. Render frame rate does
not scale acceleration or steering. When push is zero, no velocity addition is
performed (preserves signed zeros); zero steer supplies positive-zero targets.
Arrow inputs take priority over optional automation inputs instead of adding.

Automation after an unchanged settling phase:

```powershell
build-vulkan-debug/tools/deck_viewer/Release/skate3_deck_viewer.exe private/board.s3deck MAP.skate `
  --advance-ticks 1200 --drive-ticks 120 --test-push 1 --test-steer .5 `
  --start-paused --frames 2 --validation --no-vsync
```

CORRECTION (2026-10-25, user controller test): the runs below were labelled
backwards. Facing +Z with +Y up, left is +X, so "positive = left" actually
turned right. The negation in `control_tick` was removed; positive host steer
(stick/arrow left, `--test-steer` > 0) now turns left. The historical numbers,
recorded with the old sign: +.5: forward X=-0.310914, Z=0.950438;
-.5: forward X=0.629197, Z=0.777246. Both runs remain finite and report
zero validation messages. The actual University ground is asymmetric; this is
not a mirror-trajectory test or Xbox input differential. A 300-tick earlier
carving run also remained finite and rendered cleanly.

## Contact shadow

**PROVISIONAL rendering approximation:** a soft board-footprint shadow is drawn
on original collision receiver triangles under the board, with existing depth
testing and alpha blending. It follows orientation and fades with height. The
footprint derives from asset extents, widened for a soft penumbra. This is not
the original sun/cascaded shadow system or a retail lighting recovery.

No simulation geometry changes. The receiver uses a render-only reverse-Z
bias of 0.0005 to bridge the visual/collision mesh difference. The initial
0.000001 bias left the shadow occluded by the visual map; fixed before final
verification. This approximate pass may need further receiver/occlusion work on
complex layered geometry. J / --no-board-shadow allows direct comparison.

Paused identical-state screenshots at 1280x720 differ in **35559 pixels**, all
darker with shadow, max channel decrease 93/255. Inspected
private/board-pose-shadow-final.png against private/board-pose-no-shadow.png.

## Checks and limits

VS2022/MSVC 19.44, build-vulkan-debug:

- Full Release build; **18/18** ctest suites pass.
- **918 rendering checks**, Release and Debug. Added regression fixtures for
  physical-Z roll -> visual-X rotation, axle invariance, rear physical frame
  isolation, bind preservation and V3 serialization/truncation.
- Existing board smoke still **1209 checks**, 1200 ticks, wheel support mask15,
  FNV64 **907bd60540e0ba1c**. No simulation source/profile changed.
- Settled shadow/pose inspection and both fixed-step steering runs: zero Vulkan
  validation messages on RTX4070TiSUPER. Original map/collision fingerprints
  remain unchanged.
- The original interpretation of the synthetic rest fixture was wrong. It led
  to an override that caused visible clipping. A later quantitative world audit
  corrected this by restoring the native axle reference; see the later report.

Base-XEX/TU3 media/signature warning remains (1488D4E4 versus 5C087C2C).
Nothing here is hardware-verified Xbox parity; render pose and host controls
must not be counted as exact native controller/animation parity.
