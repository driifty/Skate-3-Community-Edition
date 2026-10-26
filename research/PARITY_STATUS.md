# Physics-first evidence ledger

Initial target: Xbox Skate 3 with TU3, Easy. This project is not yet playable.

## Shared physical skater milestone (2026-10-26)

Steps1–6 now connect the real26part skater and7part board in one Horus
iteration/reaction array:28joints,51drives,world contacts,static endpoints,
then33dynamic body updates. Native normal group4/5 masks filter own-board/
skater contacts. Extra COM capsules use recovered82BE18B8/82BD3D90 followers.
General assembly query82AD43A8,sphere/sphere and box/box SAT added.
VIEW_SKATER.cmd shows actual physics volumes using explicit HOST static-pose
targets. This does not recover live animation/root/IK or physical COM+592.

Full MSVC Release core39/39 and viewer42/42 pass; shared replay deterministic,
board momentum word-exact to board-only normal mode.2048pair Rust-policy
differential270336words exact; native521zero-sign/1025numeric,0count/accept
changes. University180settle+600push/steer ticks clean with0Vulkan validation
messages. Details,hashes and limits:SKATER_SOLVE.md. Raw rig scale/5.74mm initial
anchors and native pose producer remain unresolved. Default iteration50 comes
from the newer board-v4 profile; older25below describes the earlier milestone.
Base-XEX/TU3 identity/signature warning persists; nothing is hardware verified.

## Current board milestone (2026-10-25)

The full free board now simulates seven rigid bodies (four wheel spheres, two
truck capsules and the existing deck), six joints and two truck drives in
DeckLab. Contact, joint and drive passes share reactions in every iteration,
then body update runs. No animated hook or player controller is connected.
The physics-owned deck viewer draws the actual shapes; the renderer-owned
playtest/controller was not changed.

Stock inputs are read from retail db.big by tools/physics_attrib_dump; N is an
explicit profile input (stock 25). All four wheels support every sampled settled
flat-floor frame over ticks 601..1200. The 128-case construction differential
matches unchanged Rust on 62,720 words under both policies, with no numeric or
zero-sign differences. Fresh IDA/ReXGlue cross-check covers 2,883 instructions.
See BOARD_ASSEMBLY.md and JOINTS.md for the evidence and exact validation.

This supersedes older "board assembly missing" bullets below, which describe
prior milestones. Original broadphase/island scheduling, live Easy tuning,
self/dynamic collision, the hook/skater coupling and input/animation forces
remain incomplete. The older default-policy drive-builder projection mismatch
remains open. The base-image/signature warning below is unchanged; no hardware
Xbox parity is claimed.

## Working foundation

- Fresh C++20 core, CMake/MSVC build, strict FP settings, 128 contract checks.
- Added isolated native-body prefix and sleep-tail probes, with 596 synthetic
  checks and strict binary snapshot replay. These are not a complete body step.
- Added quaternion prediction/normalization, native basis and inverse tensor
  layout, then connected drag/caps/sleep/reaction clearing into a complete
  rigid-body update candidate. See ROTATION.md. No full constraint pipeline or skater is
  implemented, and the numerical backend is not hardware-verified.
- Reused ReXGlue's existing estimate lookup-table algorithm with BSD notices.
  Found an upstream fixture/table discrepancy; do not equate either to hardware.
- Added the packed contact-iteration candidate and ordered single-pass host
  interface; see CONTACTS.md. 112 checks include body-reaction consumption,
  snapshot integrity, friction and ordering fixtures.
- Differential comparison against unchanged Rust: 128 synthetic cases, 12,288
  words. Explicit Rust arithmetic policy matches exactly; default candidate
  differs only in 106 zero signs. Neither result is Xbox verification.
- Added raw-to-compiled contact building, activation-gated inverse-mass/inertia
  response, effective-mass grouping, targets and injectable reciprocal response.
  See CONTACT_BUILD.md. 46 checks include full builder/solver/body linkage.
- Expanded builder differential: 128 synthetic rotated-frame/coupled-inertia
  cases, 8,960 compiled/mass/reciprocal words, all exact against unchanged Rust
  under both tested policies. This remains reference agreement, not Xbox proof.
- Added native world-triangle feature selection: GetUnitVolumes edge decode,
  TriangleVolume/CreateGPInstance and FixUpTriangleResult (TRIANGLE_FEATURES.md).
  129 checks. The unchanged-Rust differential matches exactly under the Rust
  arithmetic policy: 2,048 synthetic cases and 8,192 original University
  triangles (491,520 words). The default candidate flips one synthetic
  boundary decision.
- Recovered that face tolerances `82FD55F4/82FD55F8` are runtime globals.
  `8275D610` overwrites the latter from Attribulator `physics/default` at
  layout +0x20 = `TriangleEdgeCullingTolerance`, 1.0 in the retail db.big
  (resolved with the merged VLT reader; TRIANGLE_FEATURES.md). A whole-image store scan found
  no other writers. The `830BDD40` threshold is 0 in the post-loader image and
  34000000 after CRT init. Rust hard-codes these values.
- IDA 9.5 cross-checked the feature listings. Every IDA/ReXGlue disagreement
  is IDA's VMX128 VA+32 misdecode, vmaddfp field-order printing, an alias or
  padding (TRIANGLE_FEATURES.md).
- Added the physics/world pair query `8277B720`, with the sphere/triangle SAT,
  maximum features and prism paths (WORLD_QUERY.md). 119 checks. Unchanged
  Rust is exact under the Rust policy: 2,048 synthetic and 8,192 University
  cases (1,044,480 words). The default candidate has 1 University accept flip.
  Subsequent dispatch/retention/producer work is recorded in WORLD_CONTACTS.md.
- Native Windows/MSVC 19.44 (`/W4 /WX /fp:strict`): 7/7 ctest suites in
  Release and Debug, and the University survey is unchanged. The contact
  differentials reproduce Linux byte-for-byte. The feature differentials are
  exact under the Rust policy, but their probe-normal inputs differ from Linux
  (`std::cos`/`std::sin` in the generator). The Vulkan viewer was not built:
  no Vulkan SDK on that machine.
- Original University static collision: 1,133,649 triangles in 301 meshes.
- Subsequent Vulkan continuation: SDK installed; existing visual-map/feature
  viewers build, with read-only world-query replay on the visual map. Layer
  validation is clean on RTX 4070 Ti SUPER. Physics arithmetic is unchanged.
  Case 4169's estimate/normal -> refinement-gate split is diagnosed in
  WORLD_QUERY_4169.md. No hardware parity claim; Linux checks still pending.
- C++ and the offline Rust asset bridge agree on canonical decoded-data FNV-64
  `b55b2ddd9b1c96d1`. This is a port-consistency checksum, not a physics verdict.
- Vertex compression modes 0/1/2, unsigned 16-bit offsets with signed saturated
  base addition, original surface/group IDs, edge bytes and sidedness retained.
- Sphere/triangle pair queries, triangle dispatch filters, full temporary
  contact retention and uncompiled record production are implemented as
  candidates. The generated rows reach builder, solver and body update in
  isolated tests (WORLD_CONTACTS.md). Actual board primitives, other primitive
  kernels, broadphase, scheduler and live tuning remain missing.
- The host BVH/raycast is for inspection only. It does not replace native
  wheel/contact generation, TOI, feature selection, solver or collision filters.
- Doors, dynamic props, character bodies and rails are not integrated yet.
- Capsule continuation: native maximum-feature, single/batch projection and
  segment initializer callbacks are implemented with explicit scratch and
  numerical policies (CAPSULE_CALLBACKS.md). Rust policy agrees word-exactly
  on 2,048 synthetic / 8,192 University-derived probes. Capsule pair queries,
  board primitive identity and segment/face prism work remain missing.
- Glass continuation: existing environment/specular bindings, full cube faces,
  partial family-13/16 alpha/reflection response, two-sided flags and stable
  transparent sorting now work in the diagnostic renderer. Lightmap lookup is
  corrected to clamped bilinear mip 0, following the existing recomp's recorded
  canopy/awning diagnosis. Original shader,
  HDR/lighting and draw-order parity remain unverified (docs/rendering/GLASS.md).
- Contact continuation: Release/Debug 14/14 integrated tests; unchanged Rust
  producer/retention agreement under Rust policy on 512 synthetic and 1,024
  University-derived cases (10,043,904 words), with no state mismatches in
  either policy. Default arithmetic differs in tangents/zero signs. Fresh IDA
  cross-check: 1,155 instructions, only known register/printing/alias differences.
  The isolated University run takes 65,331 contacts through builder/solver/body.
- Box/triangle SAT, box projection and features, and segment/face and face/face
  prism kernels (WORLD_KERNELS.md). Unchanged Rust is byte-identical under the
  Rust policy on 4,096 capsule/triangle/box pair cases. A native review of the
  SAT and projection fixed a normal sign-multiply and three FPU compares; the
  prism kernels are Rust-agreement only. The free-deck lab comes to rest
  deterministically on a flat floor (Rust-derived profile, not a capture).
  Release/Debug ctest 10/10.
- Board primitives identified from TU3 constructors (BOARD_PRIMITIVES.md): wheels
  one sphere, trucks one capsule, deck a type-6 aggregate of box, 2 capsules,
  2 spheres (code radius 0.035) and end triangle fans. Aggregate expansion
  into world queries is still untraced.
- Joint/drive solver passes (JOINTS.md) are exact against unchanged Rust under
  the Rust policy (1,024 cases each). The joint row builder `82AE3BC8` is a
  mechanical listing transcription (generated, kept private). On unit-quaternion
  inputs it agrees with Rust to rounding on every word the solver reads. On raw
  inputs it diverges where Rust substitutes a matrix product for the native RQD
  basis. Drive builder, board joint table and the seven-body step remain.
- Visual map now consumes existing family-3/4 decal textures/UV/address data;
  University bank graphics display, Vulkan validation clean. Basic lighting
  remains approximate; original decal ordering/depth bias is unresolved.

## Reference identity

Owned base XEX SHA-256:
`c4872d721a21bbb50b78551f75cd44b0fd3dbccd9611a337d18da449fc2e3ada`.

Supplied TU package SHA-256:
`a3fcff1e0b6059d307e9877063e50a99aca8ac41c93ca054de653f7bf16bca0e`.

Extracted `default.xexp` SHA-256:
`eb9ef9109dfa6d940df2e156e7eaeda4603d2b2319ca6451f324b1c27f2b1f4c`.
This matches the public Skate-specific recomp's declared TU3 payload identity.
The existing extraction helper was reused, not reimplemented.

The optional ReXGlue research tool runs in tool mode, no game/GPU execution,
loads the base with the extracted sidecar patch, and dumps mapped memory. It
reported version `3.0.0.0 -> 3.0.3.0` and image base `82000000`, size `011B0000`.
Mapped post-loader image SHA-256:
`740f1780533a9513fc0645a9d31dd960df7633a294b4ce759cd6d725b133ec40`.
This is post-loader memory, not a pristine signed XEX; loader import fixups can
change its hash. A base RSA-signature digest warning was emitted and remains
recorded; successful patching is not proof of console-authentic equivalence.

The supplied base execution header reports media ID `1488D4E4`, title
`454108E6`, and version/base-version raw words `00000005`. The public TU3
reference identifies its update as media ID `5C087C2C`. The other supplied
`Skate3Recomp-Windows/game/default.xex` has the same SHA-256 as this base, so it
does not provide an independent matching image. This may reflect a modified
header or a different base edition; the cause is not established. Preserve the
warning and obtain/verify a matching owned base before treating this patched
image as the authoritative Xbox TU3 numerical baseline.

Private images, IDA databases and disassembly are under `research/private/tu3`.
Never publish these game artifacts or generated game code.

## IDA findings / precautions

- Select Xbox VMX128 explicitly: IDA 9.5's installed `ida.cfg` documents
  `PPC_ISA_SUPPORT=0x0103`. Generic PowerPC/AltiVec misdecodes many instructions.
- Collision GetVertex at TU3 `82AC79D0`: mode-1 path zero-extends halfwords
  (`vmrghh` with zero), adds with `vaddsws`, converts to float and multiplies
  granularity. This corroborates the collision decoder's signedness/order.
- Cross-checked RigidBody::DynamicUpdate candidate `82AE6590` using ReXGlue's
  existing binutils-derived VMX128 decoder. IDA displays incorrect extended
  source registers in multiple instructions even in VMX128 mode. The prefix
  and sleep tail have now been translated as isolated probes, not a full body
  update. See `SNAPSHOTS.md` for exact scopes, provenance and limitations.
- Use the CE `.pdata` packed length, not the next entry, for function extents:
  leaf functions may have no entry. This follows the existing SDK parser.
- A Rust TU3 menu-table test failed its recently added screen-title-table
  assertion (0 titles vs 13). This is an example of a disc-layout assumption in
  the reference, not evidence of a broken collision decoder or a reason to copy
  its behavior blindly. The Rust project was not altered to hide the failure.

## Not recovered / not implemented

Native input processing, animation/physical body coupling, exact simulation
cadence, Easy parameters, console-verified body arithmetic, contact/constraint order,
pushing, braking, carving, pops and landings remain work. Host strict FP is not
Xenon math parity: FMA, rsqrt/reciprocal estimates, saturation, NaNs, denormals,
and instruction order need explicit treatment and comparison fixtures.

The supplied Skate 1 `Source.rewrite` has useful reconstructed class/system
structure and bodies, but no Skate 1 gameplay code was copied into this initial
core. Shared names and ancestry do not establish Skate 3 behavioral equivalence.

Next acceptance gate: validated TU3 numerical/input fixtures and native body /
contact kernels before introducing a controllable skater. No generic “similar
skateboarding” controller is used to mask unrecovered mechanisms.
