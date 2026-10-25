# Native world-triangle feature selection

This is the first bounded native collision step: original RWCM triangles become
native GPTriangle data, and FixUpTriangleResult accepts, rejects or bends a
candidate contact normal against triangle features. It is **feature
selection/filtering**. It is not contact generation from a moving primitive,
and it is not a wheel model. These are tested reconstruction candidates, not
hardware-verified Xbox parity. The base-XEX/TU3 signature warning in
PARITY_STATUS.md still applies.

## Scope and addresses (supplied TU3 candidate image)

| Kernel | Address | C++ |
| --- | --- | --- |
| ClusteredMesh::GetUnitVolumes, triangle edge decode | `82AC8DBC..82AC8EC4` (function `82AC8A68`, 582 insns) | `decode_unit_edges` |
| TriangleVolume constructor defaults | `82AC7770` (57 insns) | edgeless branch |
| Triangle normal cache | `82AC75B8..82AC7688` (leaf, no `.pdata`) | `build_gp_triangle` |
| TriangleVolume::CreateGPInstance, static path | `82ADE468` (179 insns) | `build_gp_triangle` |
| EdgeCosTest / EdgeCosTestFull | `82AD2860` / `82AD2928` (leaves) | `edge_cos_test` |
| ComputeTriangleFeatureTypeFromNormal | `82AD2A50` (leaf) | `classify_triangle_direction` |
| Contact reprojection | `82AD2BF0` (leaf) | `bend` |
| One-sided edge | `82AD2CB0` (84 insns) | `one_sided_edge` |
| One-sided vertex | `82AD2E00` (204 insns) | `one_sided_vertex` |
| FixUpTriangleResult | `82AD3130` (623 insns) | `fix_up_triangle_candidate` |
| World separation limit | `8277BF0C..8277BF88` in `8277BC58` | `world_separation_limit_candidate` |

Function lengths come from packed `.pdata`. Leaf helpers have no entry and were
read up to their `blr`. Disassembly comes from the existing ReXGlue
binutils-derived VMX128 decoder, built from `ppc-dis.c` SHA-256
`352a4f17...4c16b58`, over mapped image SHA-256 `740f1780...c3ec40`. The decoder's
output for `82AE10C8` was checked byte-for-byte against the earlier evidence
file. Operand order follows the decoder's conventional multiply/multiply/addend
order. Private listings are in `research/private/tu3/evidence/`
(`*-feature-rex.asm`, with IDA's in `*-feature-ida.asm`).

### IDA 9.5 cross-check

IDA 9.5 was run headless (`idat -A -t -pppc`, `PPC_ISA_SUPPORT=0x0103`, fresh
database `tu3-feature-crosscheck.i64`) over the same bounds: packed `.pdata`
lengths for functions, the ReXGlue listing bounds for the two leaf ranges.
Script `ida_feature_crosscheck.py` and comparator `compare_ida_rex.py` are
private. The comparator parses numbers and recomputes branch targets from the
raw word, so label and radix differences do not count.

| Range | Words | Agree | IDA/ReXGlue disagreements |
| --- | ---: | ---: | --- |
| `82AC75B8..82AC7770` (leaves) | 110 | 86 | 9 VA128, 14 operand order, 1 padding |
| `82AD2860..82AD2CB0` (leaves) | 276 | 173 | 66 VA128, 16 operand order, 17 alias, 4 padding |
| `82AC8A68` | 582 | 511 | 28 VA128, 43 alias |
| `82AC7770` | 57 | 57 | none |
| `82ADE468` | 179 | 147 | 13 VA128, 18 operand order, 1 alias |
| `82AD2CB0` | 84 | 72 | 7 VA128, 4 operand order, 1 alias |
| `82AD2E00` | 204 | 170 | 21 VA128, 8 operand order, 5 alias |
| `82AD3130` | 623 | 552 | 37 VA128, 4 operand order, 30 alias |
| `8277BC58` | 399 | 331 | 34 VA128, 16 operand order, 18 alias |

Every disagreement falls into one of four classes. None changes the translation.

- **VA128 (215).** In every VMX128 three-operand form (`vmulfp128`,
  `vmsum3fp128`, `vperm128`, `vor128`, `vxor128`, `vslw128`, the compares,
  `vsubfp128`, `vminfp128`, `vmaxfp128`, `vsldoi128`), IDA's vA is exactly 32
  above ReXGlue's. ReXGlue matches the binutils VA128 field extraction
  (`(w>>16)&31 | w&0x20 | (w>>4)&0x40`). Dataflow corroborates it: none of
  IDA's 215 source registers is written anywhere in these functions, and all
  215 of ReXGlue's are. **ReXGlue is trusted.**
- **Operand order (80).** For `vmaddfp`/`vnmsubfp`, IDA prints the raw field
  order vD,vA,vB,vC, and ReXGlue prints the assembler order vD,vA,vC,vB. Both
  denote the same encoding, `vA*vC ± vB`, which the C++ uses.
- **Aliases (115).** `rlwinm` against `slwi`/`srwi`/`extrwi`/`clrlslwi`/`clrlwi`
  (the field formulas were checked), `vor` against `vmr`, `dcbzl` against
  `dcbz128`, and RA=0 printed as `0` against `r0`. The encodings are identical.
- **Padding (5).** These are `00000000` words between leaves, which IDA leaves
  undecoded.

## Recovered behaviour

- **Edge bytes.** For RWCM edge byte `i` (authored corner `i -> i+1`):
  - cosine = `1 - pi^2 / (8 << (byte & 31))`, computed as `slw`, `extsw`, `fcfid`,
    `frsp`, `fdivs`, `fsubs`. The pi² word `411DE9E7` is at `822F88D0` and
    1.0 at `8231A844`.
  - Bit `0x20` sets convex flag `0x20<<i` and bit `0x40` sets vertex-disabled
    flag `0x200<<i`. Bit `0x80` is ignored.
  - Flags = `0x103 | mesh(+60)&0x10 | ...`.
  - Codes 28..31 keep their native meaning: 28 shifts to a negative divisor
    and gives cosine 1.0; 29..31 divide by zero and give −∞. Rust rejects these
    codes instead. University contains none.
- **Edgeless units** keep the constructor's flags `0x1E1|2` and cosines −1.0
  (`8216DEE0`). They do not read mesh sidedness. Every world triangle therefore
  carries `USE_EDGE_COSINES (0x100)`.
- **Normal.** `(p1-p0)x(p2-p0)` uses `vnmsubfp` cross arithmetic and one rsqrte
  refinement. It is normalized only if `Dot3 > [830BDD40]` (strict). That word
  is **0 in the post-loader image**. CRT initializer `82F837D8` splats
  `8212BF78 = 34000000` into it before gameplay, so that value is
  `tu3_words::crt_normal_threshold`.
- **GP layout.**
  - Vertices are at +0/+32/+48 and the normal at +16.
  - Unit edges +64/+80/+96 are `p2-p0`, `p1-p2` and `p0-p1`, each scaled by
    a once-refined rsqrte.
  - Lengths at +112 are `(len0,len1,len2,len0)`, each a twice-refined vrefp of
    the inverse length followed by ×1.0 (vperm mask `822FB890`).
  - Flags at +148 are copied after the dirty bit is cleared, and cosines are at
    +152..+160.
  - The guest pointer (+132) and type words (+136..+176) are not represented.
- **Classification** uses threshold `3D4CCCCD` (`8212BF7C`). Region `edgeN`
  names edge byte N; `vertexN` names corner N. Independent geometric tests
  check both.
- **FixUpTriangleResult.** Every branch matches the Rust port:
  - Native adjacency pairs `(edges[2-first], cos[first])` with
    `(edges[2-second], cos[second])`, where `first = (v+2)%3` and `second = v`.
  - In the two-sided vertex test, disabled vertices reject even for objects.
  - The disabled-vertex bend uses constants `3F7851EC` (`8208F68C`) and
    `3A83126F` (`82063A48`).
  - The object near-flat test compares against double `3EE4F8B588E368F1`
    (`822F90C0`).
- **World separation limit.** The approach is predicted with the literal 1/60
  (`3C888889` at `820849C8`), not the caller's dt. `fsel` with zero
  (`82165A10`) clamps it, then the maximum and padding (Volume+112) apply.

## Differences from the Rust reference

1. **Face tolerances are runtime globals.** Classification reads `82FD55F4` and
   the edgeless path reads `82FD55F8`.
   - Both start at `3F7FF62B`, copied from .rdata `822F87E4` by `8266BC2C` and
     `8277AC1C`.
   - `8275D610` (in constructor `8275D4B0`) **overwrites `82FD55F8` from
     Attribulator data**. The function does the following:
     - It allocates a 0x1C-byte object tagged `"AttribulatorHelper"`
       (`828AAE90`, tag `821C5794`).
     - `8276B988` constructs it.
     - `82762EA8(obj+0xC)` looks up class `04293D0F2ADCFBB4`, collection
       `D7EDBD362D7D2152` (`82B69B08`), and binds the layout with `82B6CC78`.
       A null layout defaults to `830D0850`, which is all zero in the
       post-loader image.
     - It stores the object at `this+0x4C`, then copies the float at layout
       `+0x20`.

     Under the Rust reference's lookup8 hash, the keys are **`physics` /
     `default`**. The merged VLT reader resolves it from the retail `db.big`
     (SHA-256 `b5c5967a2b31b28b4a03b1232061228d3d2c5a84dfc3e27e19e28f8da53ba87a`).
     Layout +0x20 is **`TriangleEdgeCullingTolerance` = 1.0** (`3F800000`);
     the name comes from hashing reference-source identifiers. So stock data
     replaces the initial `3F7FF62B` with 1.0. The full stock layout, all 13
     fields named:

     | Offset | Field | Stock value |
     | --- | --- | --- |
     | +0x00 | WorldGravity | Vector3 |
     | +0x10 | SkateboardStartPos | Vector3 |
     | +0x20 | TriangleEdgeCullingTolerance | 1.0 |
     | +0x24 | SimulationPadding | 0.1 |
     | +0x28 | RWMaxIterations | 25 |
     | +0x2C | PhysicsUpdateFrequency | 1 |
     | +0x30 | PhysicsDebugDraw | bool |
     | +0x34 | MaxLookAheadIterations | 0 |
     | +0x38 | MaxAngDispPerLookAhead | 10 |
     | +0x3C | MassFactor | 1.0 |
     | +0x40 | FreezingEnergy | 1e-6 |
     | +0x44 | FloorStaticFriction | 0.5 |
     | +0x48 | FloorRestitution | 0.0 |

     It is still data: `tu3_words::stock_triangle_edge_culling_tolerance`
     records it, and `FixupSettings` keeps it an explicit input. Reproduce
     with `tools/physics_attrib_dump`.
   - Rust hard-codes both values. C++ requires both as explicit
     `FixupSettings` and supplies no default.
   - World triangles never reach the edgeless path (see above), so University
     results do not depend on `82FD55F8`. Classification uses `82FD55F4`.
   - **Writer scan.** `scan_tolerance_writers.py` (private) tracks
     `lis`/`addi`/`ori`/`mr` constants linearly through every `.pdata`
     function and every uncovered `.text` gap. It checks all D-form, X-form
     and VMX stores, including derived pointers such as `addi r7,r30,0x55F4;
     stfs f0,4(r7)`. It found exactly five stores:
     - `82FD55F4`: `8266BC2C`, `8277AC1C`;
     - `82FD55F8`: `8266BC3C`, `8277AC2C`, `8275D610`.

     No pointer to `82FD55F4/F8` escapes into memory or a call, and no data
     word points into `82FD55E0..82FD560F`. Four calls receive `82FD5600`
     (`82AF7674`, `82B03404`, `82B08EBC`, `82B09A68`), a neighbouring global.
     Their callees could reach F4/F8 only through negative offsets, which was
     not checked. The scan is linear and cannot see addresses computed
     without a `lis` constant, so absence is strongly indicated, not proven.
2. **Unordered compare polarity.** `fadds; fcmpu; bge` makes a NaN epsilon sum
   *accept*, and `fcmpu; ble` makes a NaN cosine *reject*. Rust's `>=` and `<=`
   do the opposite. C++ keeps the native polarity, and tests lock it.
3. Rust rejects edge codes ≥ 28 (see above).
4. The native return value can be a flag mask (`0x20/0x40/0x80`). It is exposed
   as `native_return`, with `accepted = r3 != 0`.

## Validation

`skate3_feature_tests` runs 129 analytic/contract checks under both numerical
policies. The oracles are independent of Rust:

- edge bits and cosine arithmetic, including exponent-shift exactness and
  native codes 28..31;
- GP geometry and layout;
- a proof that W lanes cannot affect XYZ;
- the strict normal threshold;
- region geometry for all 7 regions;
- face, edge and vertex acceptance cones, convex epsilon, concave bends with
  reprojection (both `reverse` sides), and the disabled-vertex bend direction
  against an independent projection formula;
- `is_object` relaxations, edgeless settings, the native NaN polarity, and
  capacity and backend rejection.

### Differential against unchanged Rust (`tools/compare_feature_reference`)

The Rust sources are staged byte-for-byte and hash-checked. The only harness
shims are a plain math type, module wiring and the copied `PrimitiveKind`
variant list. `decode_native_edges` is a verbatim excerpt. Each case compares
48 words: flags, cosines, normal, edges, lengths, acceptance, fixed-up normal,
4 contact pairs and the separation limit. Signed-zero differences count as
mismatches.

| Corpus | Cases / words | Rust-policy C++ | Default reference C++ |
| --- | --- | --- | --- |
| Synthetic (input `4fc0b5cf...a3de38`) | 2,048 / 98,304 | **all exact** | 726 exact cases; 6,288 numeric words; **1 accept flip** |
| University original triangles (input `9d61f932...423b42`, private) | 8,192 / 393,216 | **all exact** | 2,279 exact cases; 2,573 zero-sign + 21,811 numeric words; **0 accept flips** |

- The University corpus samples real triangles and edge bytes evenly across the
  archive. Its probe normals are synthetic.
- The default-candidate differences come from the ReXGlue rsqrte table versus
  Rust's exact `1/sqrt`, FTZ, pairwise Dot3, and `vnmsub` zero signs.
- The one synthetic accept flip is a one-sided vertex cone test whose cosine is
  0.9999997. Region and path are identical; the comparison straddles a few
  ulps. **The arithmetic policy can change contact decisions at boundaries**,
  so hardware captures remain a gate for feel parity.

Fixup paths exercised (University corpus):

- face 131;
- one-sided convex edge 1,307, object-flat 356, bend-rejected 708, bend 196;
- vertex cosine test 3,054, disabled-reject 2,390, disabled bend 50.

Two-sided and edgeless paths are not reachable from University data. They are
covered by the synthetic corpus and the analytic tests.

Reference source SHA-256: `fixup.rs` `1d46170c...`, `edge.rs` `05cef14d...`,
`collision/arithmetic.rs` `16ddcf2e...`, `primitive_geometry.rs` `acec36b4...`,
`prism_math.rs` `a8976a2a...`, `native_arithmetic.rs` `4ea53657...`, and
`skate_world.rs` `c04c8f85...` (excerpt `f3887f58...`). Full hashes are in the
JSON reports. Toolchains were rustc 1.97.0 and g++ 13.3 on Linux x86-64.

#### Windows / MSVC rerun

The rerun used MSVC 19.44.35229 (`/W4 /WX /fp:strict`, Release) and rustc
1.99.1 on Windows 11 x64. The 13 staged sources are byte-identical to the Linux
hashes. Reports are `*-msvc.json`.

| Corpus (MSVC input) | Rust-policy C++ | Default reference C++ |
| --- | --- | --- |
| Synthetic `871d0a41...` | **2,048/2,048 exact** (output `a35e17a1...`) | 727 exact; 6,282 numeric words; **1 accept flip** |
| University `3ee53178...` | **8,192/8,192 exact** (output `e156d659...`) | 2,279 exact; 2,573 zero-sign + 21,811 numeric; **0 accept flips** |

**The corpus inputs differ from Linux** (`4fc0b5cf...` / `9d61f932...`). The
generator builds probe normals with `std::cos`/`std::sin` (in
`append_case`), and the MSVC CRT and glibc are not required to round those
identically. Triangles and edge bytes come from integer RNG or the asset, so
they should not differ.

- **University:** every per-field count of the default candidate equals
  Linux exactly (edges 12,929, lengths 4,632, normal 2,507 zero-sign + 4,053,
  fixup_normal 66 + 150, pairs 17, separation 30).
- **Synthetic:** the triangle-only fields equal Linux (edges 3,805, lengths
  1,169, normal 1,256). Only probe-dependent fields moved: fixup_normal 21
  (Linux 24), pairs 20 (Linux 23).

The Linux input files were not available here, so no word-by-word input diff
was possible. Evaluating the Linux `.bin` inputs on MSVC is the remaining
cross-platform check. The contact-iteration and builder corpora use no libm.
They reproduce Linux **byte-for-byte** on MSVC: inputs `e88f6a57...` /
`572c650b...`, the same C++ and Rust output hashes, 106 zero-sign default
differences and 8,960 exact builder words.

### Original-geometry survey

`--survey private/University.s3collision` builds a GP triangle for all
1,133,649 triangles in about 0.75 s:

- all triangles have edge bytes, and all are one-sided;
- 1,715,826 convex edges and 3,000,973 disabled vertices;
- no codes 28..31 and no non-finite words;
- 7,604 triangles keep a raw normal because their squared length is at or
  below 2⁻²³ (near-degenerate).

## Not implemented (next work)

- The physics/world pair query itself: SAT (`best_separating_direction`,
  triangle/box), maximum features, FindFeatureIntersectionPrism and clipping,
  refinement gates, and fatness publication (`8277B720`, `82ACE190`, ...).
  Those produce the normals and points that this fixup filters.
- Triangle dispatch `8277BC58`: query box, group/surface exclusion and the
  TempContactBuffer duplicate/retention policy. After that, conversion of
  accepted pairs into `UncompiledContact` records for the existing builder.
- The `physics/default` field at layout +0x20 that feeds `82FD55F8`, plus
  query settings +0/+4/+8 (maximum separating distance, bend threshold,
  convexity epsilon) and `is_object` for TU3 Easy.
- Which board primitives (wheels, deck, trucks) query the world, and how.
  **Sphere use for wheels is not assumed.**
- Evaluate the Linux corpus inputs on MSVC (see the libm note above).
