# Physics/world pair query (sphere against world triangle)

These are translation candidates from the TU3 candidate image, decoded with the
ReXGlue binutils-derived decoder (`ppc-dis.c` `352a4f17...`, rebuilt with
MSVC). The rebuilt decoder reproduces the earlier listings byte-for-byte. This
is **not** hardware-verified Xbox parity, and the base-XEX/TU3 signature
warning in PARITY_STATUS.md still applies. Code:
`include/skate3/world_query.hpp`, `src/world_query.cpp`.

## Scope

| Kernel | Address | Notes |
| --- | --- | --- |
| Pair query | `8277B720` (231 insns) | Called by `8277BC58` with A = moving GP (stack copy), B = world triangle, f1 = limit, f2/f3 = settings +4/+8, r9 = ctx +61 |
| SAT dispatch | `82AD3AF0` | Table `82FD56F0[ta*6+tb]`. (1,1) = `82ACE9C0`, (3,4) = `82ACF950`, (4,3) = `82ACE968`, (4,4) = `82ACF448`, type 5 = `82ACFE70/82ACFEC8`; generic `82ACF070` elsewhere |
| Generic SAT | `82ACF070` (245) + leaf `82ACEA30` | Null axes become (0,0,1,0) |
| GP callback table | `82FD5870 + 16*type` (static .data, no code writers) | 1 = sphere, 2 = capsule, 3 = triangle, 4 = box, 5 = unknown (cylinder per Rust) |
| Sphere | GP `82ADD860`; feature `82ADD7E0`; projection `82ADD800`/`82ADD820` | Radius is GP fatness (+128) |
| Triangle | feature `82ADDD68` (403) + planes leaf `82AC6F88`; projection `82ADE3B8`/`82ADE400` | Plane threshold is read from `830BDD40` (the CRT global) |
| Prism | `82ACE190` point/point, point/segment (`82AC6EE8`), point/face (`82ACC160`) | Segment/face and face/face paths throw `domain_error` |

Only sphere/triangle kernels are recovered. Everything else is rejected, not
approximated. **Which board primitives query the world is still unrecovered;
spheres are not assumed to be wheels.**

## Native details the Rust reference collapses or differs on

- **82ACEA30 secondary axes.** Each secondary axis has its own length gate
  (`82ACECD4`, `82ACED68`); Rust normalizes both unconditionally once the
  perpendicular passes. A test locks the native behaviour. This path is
  unreachable for a sphere.
- **Refinement gate (`8277B940..B998`).** It uses all-lane compares on
  4-lane projection intervals, and flips if *any* lane has forward > reverse.
  Rust tests lane x only. The two agree whenever the projections splat, which
  sphere and triangle projections do.
- **Publication on rejection.** When fixup rejects, the output record (ids,
  count, −normal, fat-offset points) is still published, and only r3 = 0.
  Rust returns `None`.
- **vminfp/vmaxfp.** The default follows ReXGlue's SSE lowering (second
  operand on unordered or equal, flush mode). AltiVec architectural semantics
  differ; neither is verified.
- **Uninitialized plane slots.** 82ADDD68 first stores uninitialized registers
  into the plane slots; `82AC6F88` always overwrites them.
- For sphere/triangle, the only SAT axis is the triangle normal, so the
  triangle maximum feature is always the face. Edge and vertex contacts come
  from the point/face clamp plus the count==1 refinement.

## Validation

- **`skate3_world_query_tests`: 119 checks** under both policies. Oracles are
  a double-precision closest point (Ericson), covering face, edge and vertex
  regions, the gate boundary, back-face rejection with publication, fatness
  offsets, a disabled-vertex reject, axis ordering and speculative stores,
  maximum-feature branches, segment regions, prism paths and
  unsupported-path rejection.
- **University** (`--university`, 65,536 original triangles, sphere centres
  placed by barycentric targets): 39,137 accepted. All 29,644 accepted contacts
  not bent by fixup match the exact closest point (worst 6.9e-5). 26,399 were
  rejected by fixup; 9,493 accepted contacts were bent, so that oracle does not
  apply to them.
- **Unchanged-Rust differential** (`tools/compare_world_query_reference`,
  32 sources staged byte-for-byte plus the verbatim `decode_native_edges`
  excerpt; Rust commit 2e16697, staged paths clean). The corpus generator uses
  no libm, so inputs should be identical across toolchains.

| Corpus (input) | Rust-policy C++ | Default reference C++ |
| --- | --- | --- |
| Synthetic `786aa573...`, 2,048 cases / 208,896 words | **all exact** (`d535fd8d...`) | 1,821 exact; 753 numeric words; **0 accept flips** |
| University `2870421b...`, 8,192 cases / 835,584 words (private) | **all exact** (`593364a3...`) | 7,422 exact; 78 zero-sign + 1,298 numeric; **1 accept flip** (case 4169: C++ accepts, Rust rejects; stage not yet diagnosed) |

Reports are in `research/world-query-*.json`. Toolchain: MSVC 19.44 and
rustc 1.99.1, Windows 11. Linux has not been run.

## Not done

Isolated capsule maximum-feature / projection callbacks and segment
initialization have since been added; see CAPSULE_CALLBACKS.md. Full capsule
pair queries remain explicitly unsupported until their missing paths are ported.

- Native broadphase / moving-volume GP provider and actual board bindings.
- Capsule/box/type-5 kernels, and the segment/face and face/face prism paths.
- Native dispatch/retention viewer integration (pair replay alone is not dispatch).

## Subsequent Vulkan continuation

The Vulkan SDK is now installed and both existing viewers build. The visual-map
viewer includes read-only corpus replay of both policies, sphere/triangle/contact
lines and stage diagnostics. GPU validation passes on the RTX 4070 Ti SUPER.
See `docs/rendering/PHYSICS_REPLAY.md` for launchers and controls.

Case 4169 has been diagnosed: the estimate-derived GP normal changes the initial
projected separation across the direction-refinement >= gate. Replacing only
the rsqrt estimate with Rust's implementation is sufficient to reproduce its
edge0 rejection. No policy or native branch was changed. Exact words and the
one-factor experiment are in WORLD_QUERY_4169.md. Linux checks remain pending.

Triangle dispatch `8277BC58`, full TempContactBuffer retention and accepted-pair
conversion are now implemented as candidates. Tests connect the records to
builder -> solver -> body; see WORLD_CONTACTS.md for instruction evidence,
University smoke results and producer/retention differentials. The live GP,
query-box and tuning providers remain explicit boundaries.
