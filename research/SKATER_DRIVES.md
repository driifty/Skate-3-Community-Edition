# Physical skater drives: step 5 (2026-10-26)

Candidate implementation: skater_drives.hpp/.cpp. Four independent static
targets and 22 LOCAL/LOCAL_ROOT pairs (48 total) now produce rows through the
existing native drive builder. They are not connected to the live DeckLab
solve yet; that is step6. No renderer/viewer source was changed.

Luna did file searches, schema availability checks and the external reference
harness. Codex recovered/reviewed TU3 behavior, wrote C++, reviewed the harness,
built and verified the result. Work remains on main without new branches,
commits or pushes.

## Evidence and scope

ReXGlue decoder, owned mapped TU3 candidate. Listings remain ignored under
research/private/tu3/evidence/skater-drives/:

- Constructor82BEA670, InitHooks82BEAB70, BoneDrives constructors82BEC4A0/
  82BEC7B0, initialization82BED180.
- Update owner82BEB488, per-bone update82BECB40, EnableDrive82BECCE0,
  transition82BECFB8.
- SetDriveFrames82BD6FD0, target Reset82BD9DB8/9DE0,
  rotation normalization825C5710..57B0.

82BECCE0 and825C5710 have no .pdata entry: explicit bounds82BECCE0..CFB4
and825C5710..57B4 were decoded. No fresh IDA/Linux/hardware results.
These are reviewed hand ports, not independent executions of every instruction.

RECOVERED behavior:

- Targets map to physical parts[23,0,24,25]. Native static state1 gives zero
  physical response. Collisions on their construction volumes are disabled.
  The C++ owner retains four static body endpoints, not extra integrated bodies.
  Native target box allocation/mass construction is not duplicated: no collision
  shape is exposed for these endpoints. Fresh host index/cooldown storage follows
  the explicit simulation/reference convention, not a new constructor capture.
- Target0 hard linear/angular: velocity4415FFFF, strength470C9FFF.
  Target1 uses426FFFFF velocity; targets2/3 hard-zero linear and strong angular.
  Child frame of2/3: X=(0,1,0),Y=(0,0,1),Z=(1,0,0). Spy observation is retained
  for targets2/3 and all bone channels; it never disables a constraint.
- Reset publishes orthonormalized hips and explicit spawn to targets0/1.
  Other targets retain identity. set_skater_drive_target changes pose/inertia
  cache while preserving velocities/force state. No fabricated target derivatives.
- Initial bones use the actual rig hierarchy: LOCAL parent then ROOT hips23.
  Constructor enables LOCAL mode2 then ROOT mode0. All22 children1..22 exist.
- Frame common origin is current child animation position; common axes are
  identity, expressed through inverse child/parent frames (82BD6FD0).
  Existing joint affine/quaternion helpers were extracted without arithmetic
  changes to internal skater_frames.hpp. Joint records remain792/792 unchanged.
- Per-tick update accepts explicit IK-adjusted animation-coordinate physical
  pose, partial flag and actual collision weight. It does not manufacture these
  observations from world bodies. Partial selects1..5,7..9; unordered or <1
  collision weight selects mode3 for selected parts. Blended collision strength
  retains scalar fsubs/fmadds/fmuls order. Otherwise mode0 uses base strengths.
  Use_Drives=false makes base strengths zero; it does not itself remove rows or
  invent zero mode0 parameters (EnableDrive's hard mode does not read strength).
- All modes0..5 ported. Mode5 shares a call counter across both channels;
  LOCAL then ROOT can advance it twice per tick. Native unordered counter
  branching and fsel nonnegative selection retained. Unknown modes preserve
  the previous parameter records. No guessed clamp/fallback.
- Preparation normalizes both frame quaternions before active-pair admission.
  Then four targets, followed by LOCAL/ROOT per child, call82AE1AE8. Actual body
  states gate with bit4; explicit reaction bases map into the future shared solve.
  Preparation is separately injected: Rust packs with host rsqrt but prepares
  with its estimate-table module. Do not silently unify those two policies.

## Settings provenance

S3SKEL04 extends V3 by21 explicit words:18 standalone
physics_skeleton_drives attributes, then animation Use_Drives/DriveStrengthLocal/
DriveStrengthRootLocal. The 828-byte drive layout does NOT retain those
out-of-layout fields. No Rust constants populate production settings.

Order: CollisionDriveScalar; collision displacement/strength, ragdoll
displacement/strength;12 transition endpoints (linear then angular, each
spring2/strength2/damping2); transition calls; three animation values.
Keys and native offsets are documented in the exporter/source.

Per-part9-word blocks for parts1..23 come from layout offsets
432,468,648,684,756,576,288,324,396,216,0,36,72,108,540,720,612,504,180,360,252,144,792
(82BE78C8..7B40). Exporter verifies all against PART_<bone> names/sizes.
Words5/6 get CollisionDriveScalar once (82BE7B98..7C18). Other raw fields remain
available for later owners. Animation local/root layout is strength/disp/
angular-strength/angular-disp at0/4/8/12.

An initial export failed because Use_Drives is a one-byte Bool. The exporter
now preserves native lbz byte0 by storing it in the top byte of the host word;
it accepts only resolved1/4-byte scalars. It never replaces missing inputs with
defaults. Older V2/V3 profiles/readers remain supported; drive construction
refuses absent V4 fields. Existing private fixtures were not overwritten.
New private/skater-drives.s3skel SHA256:
3fd384a62f1fbe925bceb86bb85774348559fa3304d8cdc0ed00d84bd6e6edc0.

## Arithmetic and verification

MSVC19.44 /W4 /WX /fp:strict. 294 analytic checks,4711 with private stock chain.
Fresh core Release ctest37/37; viewer configuration Release ctest40/40.
Debug4711 checks pass. Tests cover modes, shared counter, masks, static response,
rate preservation, independent frame anchors, ordering/spy, activation and
finite compiled rows, plus256 nonzero-endpoint FMA oracle cases.

Native82BED0C0/C8/D0/D8 uses **fmsubs** for endpoint differences; Rust expands
multiply/subtract. C++ default remains fused. 256 deterministic nonzero endpoint
fixtures match independent std::fma results and distinguish split arithmetic.
The stock mode5 endpoints start at zero, so stock alone cannot expose the gap.

Unchanged Rust differential, before frame preparation:

| Records | Words | Rust policy exact/zero-sign/numeric | Default exact/zero-sign/numeric |
| --- | ---: | --- | --- |
| 48 drives x3 stages |3456|3456/0/0|3450/0/6|
| 4 target bodies |72|72/0/0|57/15/0|
| 36 mode/call samples |360|360/0/0|360/0/0|

All6 default numeric differences are constructor quaternion words,1ULP.
Substituting ONLY the pose rsqrt estimate removes all6; the15 signed zeros
remain. Runtime policy unchanged. Rust-policy hashes:
drives99c6ac9898ff188559a4b0d9a436276fd7fa3de0dd0c5a3e9027a73d6eb4e24b;
targets d69c6a3b1288e444f576775a7eff44a00a7b8bc146c3af7fca3bfb49c11379d6;
mode samples ea9159ab21fe5b3c8d3664cfff57a41e72789ec48253e7df6f327eaf696244f0.
Default drives bfbfc577718b7de2ce151947c79d39d987b323f3ba4351d78bc321fffc4db9e5;
targets6b3fa4e99bfd4bc0f130176a0da2ab132dbf7ce965a55496d51c3d0ba42c6a0f.
Public count/hash reports in research/skater-drives-*-msvc.json; detailed word
differences in ignored research/private/skater-drives-*-msvc.json.
Harness/source fingerprint check:738 unchanged sources,0 mismatches.

## Remaining boundaries

Step6 update: shared solve/actual world contacts and diagnostic static targets
are now connected; see SKATER_SOLVE.md. The earlier stock test mixed native
rsqrt into Rust preparation incorrectly: reciprocal_sqrt::estimate also delegates
to exact1/sqrt. Removed that test override; native runtime unchanged. The3888
word differential above is before preparation, and remains valid.

The shared solve borrows the same static targets and actual skater/board bodies;
native normal groups filter own-board/skater contacts. Original island scheduling
and live animation/collision/IK target producers remain unrecovered.
There is no independent kinematic or second skater simulation here. Static
T-pose is supported via explicit pose/target publication; actual animation/IK/
collision-derivative owners and hook-target movement still need integration.
Step7 must publish PHYSICAL COM to+592. Existing HOST animation COM is not native.

Raw rig scale/5.74mm initial joint-anchor discrepancy from SKATER_JOINTS.md,
hat/local mass-frame/root-alias gaps, and older default drive projection
arithmetic mismatch remain. No anchor offsets, new tuning or policy changes hide
them. Base media1488D4E4 vs update5C087C2C/signature warning persists.
Nothing is hardware-verified Xbox parity.
