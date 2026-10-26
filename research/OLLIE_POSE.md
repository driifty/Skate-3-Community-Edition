# Bind-composed ollie pose and COM integration

2026-10-25, Codex. Resolves the below-board COM blocker in Claude's handoff.

## Cause and evidence

The decoded clip is motion relative to a bind pose, not a complete local rig.
The old exporter converted raw keys directly into matrices/hierarchy, omitting
the game's **AddBindPose** stage. This collapsed the skater offsets and made COM
appear below the board. No axis flip, absolute value, height offset or tuning
adjustment is needed.

The corrected exporter applies the unchanged reference operation
`pose_add::add(motion, RIG_TPOSE, true)` to every SQT before sqt_to_matrix and
compose_hierarchy_in_place, then map_animation_parts and the existing ordered
24-part volume-weighted COM accumulation. It asserts part0 is Skateboard_Root.
Neutral posture and head_has_hat=false remain explicit export inputs.

Independent TU3 candidate decoder evidence (ReXGlue, private listings):

- Init82B97E38..82B98050: FastString constructor823C3B00 and database lookup
  82D196A8 at82B97E58..7C reference the string **rig_Tpose at820D7188**; r20
  carries its record to82D181D0 (82B97F60..84).
- AddBindPose82B98118..82B984C4 emits the reference pose at+36 into the pose
  command list at82B9819C/A0 and an add node at82B981A4..FC. Optional backward
  board/mirror processing is separate.
- Unchanged reference playback_tree.rs BindPose emits RIG_TPOSE then Add with
  motion_is_a=true; animation_pose.rs executes that ordered operation BEFORE
  hierarchy. pose_add.rs identifies immediate AddSQT828CCC08.
- Existing native pop transcription82D93A48..68 reads processed+592 minus+480,
  then dot-products with reference-up+544. Feeding deck position as COM supplied
  zero height, explaining the prior excessive launch speed.

No fresh IDA or Xbox hardware verification; the Rust decoder is still a
reference, not authority for every unreviewed animation operation. No Rust
source was edited, and no Rust runtime is linked into the C++ application.

## Corrected data

Private format **S3POSE02** adds mandatory `REFERENCE RIG_TPOSE` and `SOURCE
<bank SHA-256>` lines, followed by the previous CLIP/FRAME raw-word records.
The C++ reader deliberately refuses S3POSE01, so the bad unbound export cannot
silently become a runtime pose. It checks counts, finite words, fps, duplicates,
missing frames, unknown records and trailing fields, preserving float bits.

Stock observations after composition:

| Clip / key | COM height above board |
| --- | --- |
| Anticipation cycle, key0 | 0.626405716m |
| OLLIE_LOW_G, key0 | 0.614686847m |
| OLLIE_HIGH_G, key0 | 0.592935264m |
| OLLIE_LOW_A, key0 | 0.931666255m |
| OLLIE_HIGH_A, key0 | 0.950420737m |

All exported keys have COM above the board. The original board takeoff tilt
remains; the fix composes the rig instead of changing animation axes.

Two fresh five-clip exports match SHA-256
**eba8439ebb800106d1b57ed3cfc5376f033ef3152102ac515a9a81f3c7e4eed9**.
Runtime private/ollie.s3pose is corrected; original retained privately as
ollie-unbound-before-fix.s3pose. Regeneration:

```powershell
python tools/ollie_pose_export/stage.py "../skate 3 recomp" NEW_PRIVATE_STAGE
cargo build --release --offline --manifest-path NEW_PRIVATE_STAGE/Cargo.toml --target-dir NEW_PRIVATE_STAGE/target
NEW_PRIVATE_STAGE/target/release/ollie-pose-export.exe ASSET_ROOT NEW_PRIVATE_OUTPUT OLLIE_LOW_G OLLIE_HIGH_G OLLIE_LOW_A OLLIE_HIGH_A R_ANTIC_OLLIE_N_0_CYC
```

The harness depends read-only on unchanged skate-data/skate-core. Its existing
atomic deprecation warning was left untouched. No proprietary data/listings
are committed. Metadata provenance does not resolve the base-XEX/TU3 warning.

## C++ connection and boundaries

- animation_pose.hpp/.cpp: strict reader, explicit key-hold lookup, native
  affine FMA order for point/direction transforms. Matrix-to-quaternion reuses
  the private82C00940 transcription; analytic +90-degree X checks verify the
  convention, not just identity.
- OllieRunner exposes selected clip and clock time. Its existing provisional
  graph timing, endpoint child selection, antic strength, mask and unknown
  slot292 flags are unchanged.
- Viewer feeds actual stock COM into processed+592 at JUMP and updates the
  static hook target from the stock board pose throughout takeoff and flight.
  Angular-only hook throughout takeoff/flight (see momentum fix below),
  existing ground-disable and drag restoration on landing. Reset clears the
  runner and restores drag. Jump kernel/tuning and body solvers are unchanged.
- **HOST carrier remains explicit:** basis frozen from actual physical deck at
  takeoff entry; origin tracks physical deck with animation-board translation
  removed. This is not a port of SkeletonRootFrames82BE0318 or the full root
  prediction/landing/IK pipeline. Other skater observations remain host fields.
- Key-hold sampling is **provisional**, not the native SQT interpolation before
  bind/hierarchy, nor PhaseBlend/transition blending. There is no invented
  interpolation claiming parity. Full native playback/root ownership is next.
- The skater's physical body/animation forces are absent. Board pitch can
  overshoot an authored target through the current candidate drive; do not
  clamp it or tune jump constants to hide missing owners/arithmetic differences.

## Validation

MSVC19.44, /W4 /WX /fp:strict, VS2022 x64:

- Full Release viewer build, **28/28** ctest suites pass.
- Full core Release build, **25/25** ctest suites pass. Board smoke1209 checks,
  support mask15 and FNV64 **907bd60540e0ba1c** remain unchanged.
- New pose tests: **150 checks in Release and Debug**, including malformed/legacy exports,
  exact signed-zero storage, key endpoints, affine COM rotation/translation,
  native quaternion convention and actual stock flight/landing.
- Stock flat-floor chain: launch tick9, landing66, COM height0.950424m,
  pop3.85846m/s versus5.7893m/s with deck-as-COM in the **same** unchanged
  jump kernel. Board rise1.13698m; maximum forward-Y tilt0.770626. This is
  candidate evidence, not captured Xbox ground truth.
- University viewer:1200 settling ticks,16 pose-ollie ticks, paused capture
  private/ollie-pose-pop.png inspected. Pop3.8584m/s, COMheight0.950447m,
  16-tick rise0.526894m, zero Vulkan messages.
- Complete150-tick University run launches and lands, rise1.1367m, state ground,
  zero Vulkan messages. New CLI --ollie-poses PATH and --ollie-test-ticks N.
- First test build failed /WX on int-to-float map fixture literals; corrected
  literals to float. No kernel/tolerance/policy change was used to make it pass.

Base media1488D4E4 versus update5C087C2C and the signature warning remain.
No hardware-verified Xbox parity is claimed.

## 2026-10-25 moving-ollie momentum fix

The first integration enabled 82C04708's linear animation-soft spring against
a static hook whose target was placed at the current deck position. Its zero
target rate and absent moving-skater/root owner made this an unintended brake:
5m/s became 2.87754 after one tick and 0.0625163 before JUMP at tick9.
The stationary trajectory test did not expose it.

The free-board viewer now uses the existing 82C05658 angular-only hook during
takeoff as well as flight. This is an explicit HOST integration limitation,
not a recovered claim about native ground-animation scheduling. Stock rotation,
COM, jump kernel, springs and solvers are unchanged; no velocity restoration
or extra impulse is applied. Do not re-enable the linear constraint without
recovering its complete target/root/skater owner. The unchanged Rust reference
has root prediction in skeleton_root.rs (82BE0318), and animated target/velocity
publication in skeleton_air.rs / board_animation.rs (82C041C0/82C04270); those
larger native owners remain incomplete in this free-board viewer.

Fresh MSVC Release and Debug pose tests pass **423 checks**, including rolling
ollies in both directions with push released. Initial +5m/s -> 4.66099 at
launch, minimum forward speed 4.56802 during flight ticks launch+6..25;
initial -5 -> -4.78018 at launch, minimum speed in that direction 4.57204.
Pop preserves both horizontal input words exactly. Test retention bounds are
regression assertions, not runtime tuning. Standing pop remains 3.85846m/s,
COM height0.950424m; land65 and rise1.12035m after removing the linear spring.
The prior land66/rise1.13698 result above describes the old integration.

Fresh build-vulkan-debug Release viewer and tests built; ctest28/28 passes.
No Rust source edits, game data changes or Git commits/pushes.

University rendered smoke: 1200 settling +200 push +30 ollie ticks with push released, speed4.70741 ->4.59433m/s, pop3.85855, 4 presented frames, zero Vulkan validation messages.
