# Seven-body board assembly candidate

2026-10-25. RECOVERED static TU3 candidate semantics, with an INFERRED host
integration schedule/broadphase. Nothing is hardware-verified Xbox parity.
The base-XEX/TU3 media/signature warning in `PARITY_STATUS.md` still applies.

## Construction and records

`include/skate3/board_records.hpp` and `src/board_records.cpp` add typed inputs
and raw record producers. Runtime tuning is supplied through `BoardSettings`;
there are no implicit stock tuning defaults. The offline tool under
`tools/physics_attrib_dump` resolves the retail `default` collections, including
inheritance, using the existing assets library's public VLT API. Renderer-owned
files were not edited.

| Native candidate | Implemented boundary |
| --- | --- |
| `82C0C268` CreateJoints | Six definitions in order `(6,4), (6,5), (4,0), (4,1), (5,2), (5,3)`; each emits the 64-byte parameters and 80-byte frames consumed by the existing joint builder |
| `82C0BC90`, `82C0ADF0` | Truck-axis/base transforms and authored seven-part poses; front/back slot reversal and the rear truck's actual polynomial pi/2 residual are retained |
| `82C0B770`, `82C0C1F8` | Two truck/deck drives, 32-byte parameter records, no hook or alternate wheel drives; native hard/soft/disabled linear branches and hard angular scaling |
| `82C0B9C0`, `82C0C088` | Explicit steering targets in radians -> 64-byte child/parent drive frames, preserving native base-slot order |
| `82763BD0..82763C44` | Separate pre-Build normalization of both drive quaternions, with explicit Dot4/rsqrt/refinement policy |
| `82C0A6F8 -> 82AD9708`, `82C0AA78 -> 82ADD6A8` | Two actual truck capsules and four wheel spheres, per-part material and collision-enable inputs |
| `82AE7228 -> 82AE7770` | Sphere/capsule forward moments, native radius floors and mass fallback, two reciprocal refinements for inverse principal inertia, scalar inverse mass/spherical inertia and constructor caps |

The sin/cos and standalone cosine multiplication trees follow `82473A08` and
`82473930`. Matrix-to-quaternion candidates retain the helper's trace/dominant
axis selection and two refinements. These are named semantic functions, not a
new interpreter or guessed joint model. Existing private row transcriptions are
reused unchanged. The deck aggregate and its inertia still come from the legacy
constructor-derived private deck profile, not a new Xbox capture.

### Verified live body reversal

`82ADFBB8` first creates each definition descriptor with body 0 at descriptor
`+0` and body 1 at `+4` (`82ADFCF4/F8`). During activation:

- `82ADFE6C/70` load those two Part pointers;
- `82ADFE7C/80` resolve their bodies into r5/r6;
- `82ADFF1C/20` store r5 to Joint `+20` and r6 to `+16`.

Consequently live A is definition body 1, live B is definition body 0. Drive
creation similarly stores r4 at `+20`, r5 at `+16` (`82AE6564/68`): the live truck
is A and deck is B. This is natively checked, not inferred from Rust naming.

## Actual stock data and provenance

Owned retail `data/big/db.big` used by the tool:
SHA-256 `b5c5967a2b31b28b4a03b1232061228d3d2c5a84dfc3e27e19e28f8da53ba87a`,
2,615,040 bytes. Dumps and field-by-field raw reads are private under
`research/private/tu3/board-assembly/`.

Truck layout reads include positions `+4/+8/+16`, twist velocity `+20`, twist
angle `+24`, rotation-axis angle `+32`, mass `+40`, radius/half-height scalars
`+52/+56`, and volume enable. Wheel radius, mass, spacing, swing velocity and
materials are resolved by their attribute keys, not layout assumptions. Drive
angular settings come from `physicstrucks_drives +20/+24/+28`. Linear enable is
`physicstrucks.UseTruckDrives`, not `physicstrucks_drives.UseSoftDrives`.

`physics/default.RWMaxIterations` is 25 in this database. It is copied to an
explicit profile field; callers can provide a separately justified count. The
Rust live observation of 50 and its later writer remain unresolved. The tool
also resolves `TriangleEdgeCullingTolerance` to 1.0 for the edgeless runtime
override; this field is no longer unnamed (see `TRIANGLE_FEATURES.md`).

## Profile format and simulation

Legacy `S3DECK01` remains the deliberate free-deck mode. New `S3DECK02` retains
the entire legacy payload and appends **27 little-endian words** from
`pack_board_settings`; their order is declared by that function. These are
resolved constructor inputs, not serialized host structs. Missing builders cause
an explicit error for full-board profiles. No silent downgrade occurs.

The profile exporter takes a legacy deck input and writes a **new** profile;
it refuses an existing output. The original deck profile is retained. On this
machine `private/board.s3deck` SHA-256 is
`58f35c08a245ea41e5156131793ac88538abf0f51520b60a62c800d8c18ebf06`.

`DeckLab` owns seven bodies, independent inertia and eight reaction buffers
(seven parts plus static world). Each tick:

1. Transform all enabled original part volumes. Native capsule GP construction
   is reused. The stock board yields 21 query volumes: 4 spheres, 2 capsules,
   and 15 deck children.
2. Traverse body order, then triangle/child order per body as in the ground
   worker's 6032-byte body-record loop. Build/reduce/compile world contacts with
   the existing candidates. The conservative BVH and sorted triangle IDs remain
   host diagnostic policy; original scheduler/island order is not established.
3. Build each joint/drive row only if at least one linked body has active bit 4.
   Update truck frames and normalize them before the drive builder.
4. For each explicit iteration, run **contact -> joint -> drive** using the same
   reaction buffers. Then integrate all seven bodies using the existing body
   update. There is no plane snapping, fabricated suspension or pose correction.

The host keeps the board active and omits the separate animated hook body.
Neutral initial steering targets are zero, matching constructor stores
`82C0671C/24`; the public lab setter accepts explicit replacement targets.
Self-collision, other dynamic assemblies, original exclusion tables, complete
island scheduling, player/input/animation forces and Easy live tuning remain
outside this test. Arrow-key velocity changes remain explicit host test inputs.

## Validation

MSVC 19.44, `/W4 /WX /fp:strict`:

- The private joint/drive transcriptions regenerated byte-identically before
  baseline testing: original 13/13 passed after rebuilding.
- New `board_record_candidates`: **122 analytic checks** across reference and
  Rust policies: topology/reversal, raw modes, sphere inertia, capsule dimensions,
  authored positions, frame normalization, steering and missing-provider refusal.
- New `seven_body_board_flat_smoke`: **1,209 checks**, 1,200 fixed ticks, replaying
  every word of all seven bodies. All four wheels support every sampled settled
  frame (ticks 601..1200); wheel centers remain within 2 mm of one radius above
  the floor. Height `0.0870104805..0.0870104879` m, maximum deck up-vector X/Z
  component `7.12290639e-05`. These tolerances are test thresholds, not tuning.
- Full core ctest: **15/15 Release and 15/15 Debug**, freshly rebuilt.
- Release and Debug final body FNV-64: `907bd60540e0ba1c` (seven raw body records).
- New `tools/compare_board_records_reference` uses the unchanged Rust core as a
  read-only external Cargo dependency. **128 cases x 490 words = 62,720 words**:
  128/128 exact under both policies; zero-sign differences 0, numeric differences 0.
  Reports: `board-record-{rust-policy,native}-msvc.json`. The 738 source/manifest
  fingerprints stayed unchanged. Cases vary limits, mass and linear-drive branch
  while keeping the stock geometry that Rust joint_records internally assumes.
  The comparison includes six joints, seven pose/quaternion records, six new-body
  inertias (the separate deck slot is zero in this producer), and two raw drives.
- Fresh headless IDA/ReXGlue cross-check: 12 bounded routines, **2,883 instructions**;
  2,651 exact, 94 known extended-register display differences, 80 operand-order
  displays and 58 mnemonic aliases. No unclassified differences. Full listings,
  fresh database and comparison reports remain private.
- The physics-owned deck viewer builds against the unchanged public viewer API.
  Seven real GP volume bodies are drawn on University; automated runs used Vulkan
  validation and private screenshots (30-frame follow run and 12-frame close
  inspection run, each with zero layer messages). A 1200-tick University replay
  is deterministic and produces contacts on 1174 ticks.

This constructor agreement does **not** resolve the older drive-builder projection
row mismatch on other inputs. That optional arithmetic investigation remains
open. No reference or default arithmetic policy was changed to force agreement.

## Reproduce

```powershell
cmake -S . -B build -DSKATE3_BUILD_PHYSICS_ATTRIB_TOOLS=ON
cmake --build build --config Release --parallel
build/tools/physics_attrib_dump/Release/skate3_physics_attrib_dump.exe OWNED_DB.big physicstrucks
build/tools/physics_attrib_dump/Release/skate3_board_profile.exe OWNED_DB.big private/deck.s3deck private/board.s3deck
ctest --test-dir build -C Release --output-on-failure
build/Release/skate3_board_tests.exe --smoke private/board.s3deck
```

Regenerate the two ignored row-builder includes first, as documented in
`tools/listing_transcriber/README.md`. Build the physics viewer with both
`SKATE3_BUILD_VIEWER=ON` and `SKATE3_BUILD_DECK_VIEWER=ON`. `VIEW_DECK.cmd` now
selects the board profile; `Run-Viewer.ps1 -Mode Deck -Profile ...` explicitly
selects another profile. Rendering-owned directories were not changed.
