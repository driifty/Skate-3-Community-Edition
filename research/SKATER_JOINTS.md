# Physical skater joints: step 4 (2026-10-26)

Candidate implementation: `include/skate3/skater_joints.hpp`,
`src/skater_joints.cpp`, `tests/skater_joint_tests.cpp`.
22 joint definitions and existing-row-builder integration are implemented;
drives, shared simulation and physical COM publication remain steps 5–7.

## Native evidence

Owned mapped TU3 candidate, ReXGlue VMX decoder, bounded by `.pdata`:

- InitJoints `82BE5B30..82BE6B74`: 1041 instructions.
- Normal limits `82BE58A8..82BE59A8`: 64 instructions.
- Nearest physical ancestor `82BD3720..82BD3854`: 77 instructions.
- Attribute loader `82BE7860`: joint copies `82BE7EC4..812C`.

Private listings: `research/private/tu3/evidence/82BE5B30-skater-joints-rex.asm`,
`82BE58A8-skater-limits-rex.asm`, `82BE7860-skater-attrib-rex.asm`,
`82BD3720-skater-ancestor-rex.asm`. Regenerate with feature_dis.py / vmx_audit.
No fresh IDA or hardware comparison. This is a reviewed hand translation,
not an independent execution of all 1041 instructions or a new generated
transcription. Keep this distinction when assessing parity.

**RECOVERED:** walk 24 physical children, admit only parents mapped to a
physical part; 22 stock joints in child order 1..22. Root0 and hips23 have
no physical parent. Live A=child, B=parent. Reaction base is an explicit input.

**RECOVERED:** joint settings are **five-word** records from owner[+104]'s
physics_skeleton_joints layout, copied to owner+1612+20*j. Source byte offsets:
240,20,320,360,280,40,180,220,140,0,60,80,100,380,340,300,260,420,200,160,120,400.
Exporter verifies all offsets against the 22 named JOINT_* schema fields and
20-byte sizes. The older handoff's nine-word lead was **drive** data.
Words: ball byte, normal swing/twist scalars, ragdoll swing/twist scalars.

## Inputs and records

- New S3SKEL03 extends V2 by two explicit out-of-layout raw bool words:
  EnforceSwingFree `9CF0C7C389179E4C` (82BE6674), EnforceTwistFree
  `265499FAEA27836A` (82BE6848). Reader keeps V2 support with absent inputs;
  joint construction refuses absent flags. Stock database resolves both false.
  Existing private/skater.s3skel is unchanged; new skater-joints.s3skel hash:
  `d9e5eb3ca67d89eda765a8cdff1685626d3a5b5f0f23c3af5befc78349a8e4e0`.
- REFERENCE-DECODER topology: tools/skater_rig_export optionally writes
  S3PAREN01 from actual rig hierarchy, walking to the first mapped physical
  ancestor. Reader checks names, uniqueness, bounds, cycles, 22-edge count,
  bank hash and rig provenance. Parents SHA256:
  `2ad41fbe987c92dbeec3fcc0cad21bd1efbcf26b2f822a3958f7213e2c4ce05b`.
  Regenerated S3RIG01 remains byte-identical to the prior rig:
  `644fbdb150a98cd05f144ed74a552d72bab78da5d14ca90fbadf23483c8a1582`.
- Native frame math (82BE5DCC..6520): inverse authored volume frames,
  relative initial animation bones, parent-orientation inverse and joint
  orientation from PHYS_TPOSE words0..7. Native FMA trees and existing
  quaternion selection/two-rsqrt-refinement candidate graph are retained.
- 80-byte frames: child quaternion/anchor, parent quaternion/anchor,
  identity linear quaternion (82BD3858). 64-byte parameters: zero correction,
  displacement vector (skel+16) times refined reciprocal of 1/60 (820849C8);
  scalar twist/swing displacement (+112/+136) times 426FFFFF (822F860C).
- Swing mode4/twist mode2 for ball or explicit free mode; otherwise mode1.
  Normal limits (82BE58A8) multiply authored bone words21/20 by settings;
  native fsel floor 3C23D70A, including unordered values; native cosine
  82473930. Limits are written even for free joints, preserving mode selectors.
  No guessed clamp or tuning.
- build_skater_joint_rows preserves order, admits if either body state has
  bit4 (82AE39D0), and calls existing 82AE3BC8 with actual spawned bodies and
  explicit context. It does not create a separate simulation or reactions.

## Validation

MSVC19.44 /W4 /WX /fp:strict. Fresh full build Release: ctest35/35.
Fresh full build-vulkan-debug Release: ctest38/38. Analytic test165 checks;
stock+analytic2235 in Release AND Debug.
Tests cover rigid independent anchors, mode/limit semantics, NaN polarity,
active gate/reaction mapping, bad topology/provenance/missing inputs and all
22 stock rows compiled with finite outputs. Private fixtures stay ignored.

Unchanged Rust SkeletonJoints::new: 22 x36 =792 guest words:

| Arithmetic | Exact | Zero-sign | Numeric |
| --- | ---: | ---: | ---: |
| Rust policy | 792 | 0 | 0 |
| Default VMX candidate | 780 | 0 | 12 |
| Default with only Rust rsqrt estimate substituted (diagnostic) | 792 | 0 | 0 |

Twelve default differences are quaternion words at joints0,1,11, at most
2ULP /1.1920929e-7 absolute. Parameters, cosine, topology and anchors agree.
Runtime policy is unchanged. Default raw record SHA256:
`5c232dab8a6477a6186b304bffc0721cf2f6c343dd460532e65328bb4499657e`;
Rust/policy/hybrid:
`be0734143a48fe451a30cf3228fa8ed673361becd5283b119424d5cbe951e720`.
Public count/hash summaries: research/skater-joints-*-msvc.json. Full
word differences stay in ignored research/private/skater-joints-*-msvc.json.
Reproduction scripts: tools/compare_skater_joints_reference.

## Open initial-pose ownership issue

The raw reference-decoder RIG_TPOSE contains scale (e.g. right-arm squared
axis lengths~0.98). InitJoints uses transpose inverse; Reset orthonormalizes
mapped body frames. An initial strict stock anchor-coincidence assertion
failed: max separation0.0057437392m. INFERRED cause is this input mismatch,
not proven native initialization behavior. With explicitly rigid diagnostic
input (part_basis on the rig before both constructors), error2.38912833e-7m.
The rigid analytic invariant passes. Production code and private rig are
unchanged; no corrective anchor offset/normalization or tolerance hides this.
The failed stock invariant is now an explicit measurement plus the rigid-input
check. Recover the actual native initialization-pose producer before calling
the exported rig final physical-skater data.

Base media1488D4E4 versus update5C087C2C/signature warning remains. Nothing
here is hardware-verified Xbox parity. No Linux or new IDA results are claimed.
