# Wheel-ground correction and controller-operated board lab

2026-10-25. User identified camera-near wheel clipping in the previous screenshot,
then requested controller movement and a forward debug arrow.

## Actual cause and correction

The previous change compared the solved rear axle to constructor sphere rest
positions. That was wrong. TU3 82DB9C60 forms front body0-body1; 82DB9E00 forms
rear body3-body2. **Both compare against -X.** The opposite subtractions already
handle the part ordering. In the settled candidate, rear body indices occupy
opposite geometric sides compared with their initial free-sphere positions.
The constructor-rest override therefore produced a near-pi angle and saturated
rear visual truck tilt, sinking one side and floating the other.

Restored the native common -X reference in board_skin_poses. Removed its unused
constructor-rest argument and viewer reconstruction. No world-space wheel lift,
ground snapping, new scale, radius, material or physics tuning was introduced.
Native/reference evidence is the prior ReXGlue listing documented in
BOARD_POSE_CONTROLS.md. No new IDA or hardware audit was performed here.

A private CPU audit loads the original University collision, the actual V3
bundle and board profile, then advances the existing DeckLab 1200 ticks.
For each wheel mesh vertex it casts a downward diagnostic ray to record height
relative to the original collision surface. This query is measurement only.

| Asset wheel owner | Minimum clearance before (m) | After (m) |
| --- | --- | --- |
| 0 | -0.000526428 | -0.000526428 |
| 1 | -0.000473022 | -0.000473022 |
| 2 | +0.0185471 | -0.00191498 |
| 3 | -0.0237198 | -0.00165558 |

Thus the major 24mm burial / 19mm floating pair was a render-pose bug. It is
removed. The original wheel mesh/bind pivot differs slightly from its 31mm
collision sphere, leaving at most about1.92mm in this capture; this is **not**
claimed to be zero geometric penetration. Original data is retained rather
than hiding that residual with a guessed offset. The audit uses the original
.s3collision spawn; the visual package's spawn differs, so these coordinates
are not asserted to match the rendered capture's body positions exactly.

Regression fixture now models the observed settled rear part order and checks
all four visual support heights on an analytic flat floor, in addition to the
existing wheel-axis/spin and raw rear-frame isolation assertions. The earlier
fixture was not proof of native carrier conventions; the handoff/memory have
been corrected to avoid reintroducing the bad override.

## Controller and arrow

Reuses the existing prototype's Windows **XInput9_1_0** API/library, SDK button
and deadzone definitions. Does not reuse its kinematic movement controller.
Inputs continue to drive the seven-body DeckLab's existing native candidates.

| Input | Diagnostic action |
| --- | --- |
| Left stick X | Analog steering through both existing truck drive targets |
| Hold A or X | Push along deck local +Z, applied per fixed physics tick |
| Hold B | Brake along the forward axis, without commanding reverse |
| Back | Reset/drop |
| Start | Pause/resume |
| RB | One physics step while paused |
| Y | Forward-arrow visibility |

The first connected XInput slot0..3 is selected. Disconnect supplies neutral
input. Commands use rising edges, so holding Start/Back/Y/RB does not repeat
every frame; pushing and braking are held inputs. Stick normalization handles
-32768 and +32767 exactly and applies the SDK's left-stick deadzone. Analog
steer sign agrees with the existing positive-host-steer-is-left convention.

The cyan debug arrow is on by default and follows the actual deck basis +Z,
regardless of velocity/reversing. Y or keyboard U toggles it. Keyboard arrows
remain secondary inputs. --no-controller and --no-forward-arrow support
deterministic automation. --inspection-height controls the close camera's Y
offset after --advance-ticks; .08 gives the inspected low angle.

Movement is still **explicit HOST TEST control**, not the game's skater input,
push animation or braking-force recovery. Existing exposed acceleration and
steer-limit settings remain. B applies an explicit test deceleration, capped
only to avoid crossing zero in a tick; it does not alter solver tuning or
inject a reverse push. No character or hook is added.

## Verification

- VS2022/MSVC19.44, build-vulkan-debug. Release rendering checks **930**;
  Debug rendering checks **930**. Added pad endpoint/deadzone/analog/sign,
  held-versus-edge, release/disconnect and independent brake checks.
- Final full Release build and **18/18** ctest suites pass. Board smoke1209
  checks, four-wheel support mask15, FNV64 **907bd60540e0ba1c** unchanged.
- Default launcher detects the user's actual **XInput slot0**, six presented
  frames, zero Vulkan validation messages. Physical button-by-button manual
  operation has not been performed by the agent; decoder behavior is tested
  with synthetic states.
- Low inspection, paused after1200 ticks, original University visual package:
  private/board-controller-ground-low.png, zero Vulkan validation messages.
  Inspected the near wheels and forward marker. The first marker was oversized
  close to the camera; reduced it to a compact board-mounted diagnostic arrow.
- Core simulation, profile and proprietary asset bytes unchanged. No commits,
  pushes or Rust reference edits. Full animated-carrier precision remains open.

Base-XEX/TU3 media/signature warning remains (1488D4E4 versus5C087C2C).
None of these checks constitute hardware-verified Xbox parity.
