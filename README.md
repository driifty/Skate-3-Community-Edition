# Skate 3 C++ — physics-first parity work

Target: Xbox Skate 3 **TU3, Easy difficulty**. This is a fresh C++ project,
not the Rust engine renamed and not a ReXGlue-based game runtime. The Rust
project and existing playable build are left intact.

Current milestone is collision plus isolated native-body probes, **not a playable game**.
There is deliberately no invented pushing/steering/landing model presented as
retail physics. Rendering and custom UI are not priorities.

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

`TEST_PHYSICS.cmd` runs the synthetic regression checks. The recovered
force/displacement prefix and sleep/cooldown tail are isolated probes, not a
full body step. A binary snapshot harness compares every output word exactly;
its explicit host arithmetic backend is not yet validated against Xbox.
See [capture format and recovery notes](research/SNAPSHOTS.md).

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
