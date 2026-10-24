# Physics-first evidence ledger

Initial target: Xbox Skate 3 with TU3, Easy. This project is not yet playable.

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
  layout +0x20; the field name is unresolved. A whole-image store scan found
  no other writers. The `830BDD40` threshold is 0 in the post-loader image and
  34000000 after CRT init. Rust hard-codes these values.
- IDA 9.5 cross-checked the feature listings. Every IDA/ReXGlue disagreement
  is IDA's VMX128 VA+32 misdecode, vmaddfp field-order printing, an alias or
  padding (TRIANGLE_FEATURES.md).
- Added the physics/world pair query `8277B720`, with the sphere/triangle SAT,
  maximum features and prism paths (WORLD_QUERY.md). 119 checks. Unchanged
  Rust is exact under the Rust policy: 2,048 synthetic and 8,192 University
  cases (1,044,480 words). The default candidate has 1 University accept flip.
  Dispatch, retention and builder conversion are not done.
- Native Windows/MSVC 19.44 (`/W4 /WX /fp:strict`): 7/7 ctest suites in
  Release and Debug, and the University survey is unchanged. The contact
  differentials reproduce Linux byte-for-byte. The feature differentials are
  exact under the Rust policy, but their probe-normal inputs differ from Linux
  (`std::cos`/`std::sin` in the generator). The Vulkan viewer was not built:
  no Vulkan SDK on that machine.
- Original University static collision: 1,133,649 triangles in 301 meshes.
- C++ and the offline Rust asset bridge agree on canonical decoded-data FNV-64
  `b55b2ddd9b1c96d1`. This is a port-consistency checksum, not a physics verdict.
- Vertex compression modes 0/1/2, unsigned 16-bit offsets with signed saturated
  base addition, original surface/group IDs, edge bytes and sidedness retained.
- Primitive/world pair query (SAT, feature prisms, clipping), triangle dispatch
  filters, contact retention and conversion into builder rows are not yet
  implemented. Fixup filters normals; it does not generate them.
- The host BVH/raycast is for inspection only. It does not replace native
  wheel/contact generation, TOI, feature selection, solver or collision filters.
- Doors, dynamic props, character bodies and rails are not integrated yet.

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
