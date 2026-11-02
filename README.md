# Skate 3 C++ — physics-first parity work

Agent startup: read [AGENTS.md](AGENTS.md), [PROJECT_MEMORY.md](PROJECT_MEMORY.md)
and the shared [HANDOFF.md](HANDOFF.md) before continuing work.


Target: Xbox Skate 3 **TU3, Easy difficulty**. This is a fresh C++ project,
not the Rust engine renamed and not a ReXGlue-based game runtime. The Rust
project and existing playable build are left intact.

Current milestone is collision plus native body-update and contact-iteration candidates,
**not a playable game**.
There is deliberately no invented pushing/steering/landing model presented as
retail physics. Rendering and custom UI are not priorities.

## Current viewer / teammate setup

For the current renderer and board/skater viewer, follow
[teammate setup](docs/TEAM_SETUP.md). Import the private build-input bundle,
run `BUILD_VIEWER.cmd`, then `VIEW_SKATER.cmd`. `SETUP_NATIVE_SHADERS.cmd`
regenerates shaders from owned data. Generated code/data remain ignored.
Older physics milestone notes below are historical; HANDOFF.md is current.

## Build

Use Visual Studio 2022 C++ tools and CMake 3.24 or newer:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The runtime and tests are C++20, with no Rust/Bevy dependency and no downloaded
dependencies. Floating-point contraction/fast-math are disabled; that alone does
**not** reproduce Xenon reciprocal/rsqrt estimates, VMX arithmetic, denormals or
solver scheduling. Those are explicit parity work, not accuracy claims.

## Original collision data

An offline bridge can read the already prepared Rust `.skate` map container and
extract its original `RWCM` extension byte-for-byte into a `.s3collision` file.
It does **not** run Rust physics, weld vertices or replace collision with render
geometry. It exists so the C++ project can reuse the existing disc extraction
work while we build native tooling. Rust is required only to run this bridge.

```powershell
cargo run --release --manifest-path tools/export_collision/Cargo.toml -- INPUT.skate private/University.s3collision
build/Release/skate3_lab.exe --inspect-collision private/University.s3collision
```

The bridge and C++ decoder report the same canonical FNV-64 fingerprint of
decoded positions, surface/group IDs, native edge bytes and sidedness. This
checks a port against the Rust reference, **not** against the original solver.
The mesh filtering policy inherited from Rust is separately flagged in the API.
BVH/raycast code is a diagnostic query, not a retail contact algorithm.

## Native-body probes

The physics tests (`BUILD_VIEWER.cmd` runs them with the rest of ctest) cover isolated-probe, rotation/inertia and complete-body
candidate checks, plus packed contact iteration. Body/contact reactions connect,
with native-style row construction/effective mass, but contact generation,
the full constraint pipeline and skater controller are
not implemented. Snapshot replay compares every
output body and reaction word exactly. Arithmetic remains explicitly unverified
against Xbox. See [capture format](research/SNAPSHOTS.md) and
[rotation/body recovery notes](research/ROTATION.md). The reused ReXGlue estimate
algorithm's BSD notice is retained under `third_party/`.

See [contact recovery and Rust differential results](research/CONTACTS.md).
The [contact builder](research/CONTACT_BUILD.md) now feeds those compiled rows;
its expanded differential corpus matches all 8,960 checked Rust output words.
The optional Rust checker is offline tooling only; ordinary C++ builds remain
independent of Rust. Renderer code and collision API ownership are unchanged.

Native world-triangle **feature selection** candidates are now translated and
verified against TU3 instructions: RWCM edge-byte decoding, GPTriangle
construction and FixUpTriangleResult (see
[triangle features](research/TRIANGLE_FEATURES.md)). On 8,192 original University
triangles, the result matches unchanged Rust under the explicit Rust arithmetic
policy (393,216 words). This is still not contact generation: the primitive pair
query, clipping and contact buffering that feed the builder remain to do.

## Renderer and visual diagnostics

The renderer/viewer work from `origin/main` (`renderer/`, `viewer/`, `assets/`,
`docs/rendering/`, `tests/rendering/`) is included unchanged. It is enabled with
`-DSKATE3_BUILD_VIEWER=ON`; see [docs/rendering/VIEWER.md](docs/rendering/VIEWER.md).
The physics-owned `skate3_feature_viewer` / `skate3_feature_preview`
(`-DSKATE3_BUILD_FEATURE_VIEWER=ON`) draw decoded edge features, GP normals and
a fixup probe on the original collision through the renderer's public API. See
[tools/feature_viewer/README.md](tools/feature_viewer/README.md). Both need the
Vulkan SDK; physics-only builds do not.

## Evidence policy

Use Skate 1 reconstructed source as structure/symbol reference; verify what
Skate 3 TU3 actually does before claiming equivalence or directly reusing it.
Do not copy whole unverified systems or assume their constants/timing match.
Use IDA disassembly to check inferred decompiler types and operation order.
Record source hashes, build-specific addresses, differences and validation.
Keep proprietary executables, generated game code and decoded game assets in
ignored `private/` / `research/private/` directories, not published sources.
No public distribution license is asserted for the supplied Skate 1 material.

Roadmap:

1. Validate TU3 identity; original collision and Easy tuning; comparison harness.
2. Recover input/state/animation-to-physics order and rigid-body/contact kernels.
3. Pushing, steering/carving, braking, popping and landing on original collision.
4. Repeatable Xbox comparisons, then flips, manuals and grinds.
5. Renderer parity only after gameplay behavior is established.

Original animation-driven bodies/feet, solver order and input latency are part
of “feel”; they are not optional visual polish. No 1:1 or playable claim is made
until those paths are implemented and measured.
