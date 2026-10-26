> **Superseded as the current handoff (2026-10-25).** Read the repository-root
> [HANDOFF.md](../../HANDOFF.md), [AGENTS.md](../../AGENTS.md) and
> [PROJECT_MEMORY.md](../../PROJECT_MEMORY.md). The text below is historical;
> its G:/F: paths, deleted branches and old dirty/push state are not current.

# Skate 3 physics and playable-build handoff

Paste the prompt below into a new Claude Code session (or give it to a new
developer). This handoff reflects the active workstream, not the older
rendering-only plan.

**Updated:** 2026-10-25. The XInput push runaway was changed from held-frame
acceleration to press-triggered strokes with a provisional speed guard. The
Release target rebuilt successfully and completed a three-frame University
render smoke run; controller-driven speed behavior still needs an in-game
playtest. No push to GitHub has been made.

---

## Prompt

Continue work on the Skate 3 C++ project in
`G:\Skate 3 recomp\skate3-cpp-renderer`, branch `feature/materials-shaders`.
The active goal is a playable XInput build whose skater, board, controls,
camera, and physics increasingly match **retail Xbox 360 Skate 3 TU3 on Easy**.
The current physics is a kinematic prototype and is visibly buggy. Prioritize
recovering and porting the retail physics from the owned retail XEX/TU using
IDA and the local ReXGlue tooling. The user explicitly invited IDA-assisted
reverse engineering. Keep moving the physics toward a real native body/contact
solver; do not conceal missing retail behavior behind claims of parity.

### Non-negotiable user instructions

- **Do not touch anything related to RPCS3**: no RPCS3 files, paths, settings,
  processes, or extracted assets. Use the owned retail Xbox data and this C++
  repo only.
- **Do not push to GitHub unless the user explicitly asks.** They have asked
  before that work stay local until they say to push. Do not commit as a
  substitute.
- Keep XInput as the controller target. The current user-facing priority is a
  playable skater and board with correct-feeling controls/physics.
- Prefer the default retail CAS skater assets, not the user's custom skater.
- When inspecting the retail game, keep proprietary binaries, IDA databases,
  disassembly and converted game data in git-ignored `research/private/` or
  existing private asset folders. Never publish these or generated game code.
- Label evidence **RECOVERED**, **INFERRED**, or **PROVISIONAL**. Rust-engine
  work is a research clue and can be wrong; verify important behavior against
  the matching retail Xbox image before porting it.

### Repo status and current build

- Repo: `G:\Skate 3 recomp\skate3-cpp-renderer`
- Branch: `feature/materials-shaders`, tracking `origin/feature/materials-shaders`.
- Existing local modifications include `viewer/examples/physics_debug_demo.cpp`,
  `viewer/include/skate3/viewer/debug_viewer.hpp`,
  `viewer/src/debug_viewer.cpp`, and
  `docs/rendering/PHYSICS_PLAYTEST.md`. Preserve and inspect them; do not reset.
- Renderer, original map/collision loading, default CAS fallback, board,
  XInput demo and low follow camera already exist. See
  `docs/rendering/PHYSICS_PLAYTEST.md` and `docs/rendering/PHYSICS_TESTING.md`.
- Demo launcher: `PLAY_PHYSICS.ps1`; target:
  `skate3_physics_debug_demo`.
- `research/PHYSICS_RESEARCH_LOG.md` records current push-state leads from the
  Rust reference and marks them unverified pending retail image identity and
  IDA confirmation.
- Verified Release executable:
  `build-lowcam-final\viewer\Release\skate3_physics_debug_demo.exe`. It loaded
  the University map and `private\default-cas-retail.s3skater`, presented
  three frames at 1280x720, and exited cleanly with zero Vulkan validation
  messages. `PLAY_PHYSICS.ps1` now searches `build-*` Release directories.
- The latest push correction in `viewer/examples/physics_debug_demo.cpp` is
  rebuilt, but has not yet been tested with a controller. A/X now trigger a
  single tangent-plane impulse on the press edge, with a 0.38 s placeholder interval and a
  12-unit/s speed cap. These values are stability guards, not retail tuning.
  The previous bug was frame-by-frame acceleration while a button was held;
  with low damping it ran away to implausible speed.
- Reset is XInput Back. Reset restores spawn and reattaches the follow camera.
- Do not make public parity claims from the hand-written controller. It still
  lacks the native body integration, wheel contacts, friction/constraint
  solver, push mechanics, and retail action/animation graph.

### Retail identity and reverse-engineering cautions

- `research/PARITY_STATUS.md` and `research/SNAPSHOTS.md` are the physics
  evidence ledger. Read them before expanding the existing isolated body
  kernels.
- A supplied `default.xexp` has SHA-256
  `eb9ef9109dfa6d940df2e156e7eaeda4603d2b2319ca6451f324b1c27f2b1f4c` and
  matches the declared TU3 payload. However, the locally found base
  `default.xex` hashes to
  `1db39496585c521d17a2137804f42cf73ebed2b32cac166ec42dbf772f4dcf7f`, while
  the expected base hash in the ledger is
  `c4872d721a21bbb50b78551f75cd44b0fd3dbccd9611a337d18da449fc2e3ada`.
  The supplied base header reports media ID `1488D4E4`; the TU3 reference
  reports `5C087C2C`. Treat the image/build match as **unresolved**. Do not
  claim candidate XEX constants are authoritative TU3 until the base identity
  is resolved.
- The existing post-loader candidate image hash and its signature warning are
  recorded in `research/PARITY_STATUS.md`; a successful patch/dump is not proof
  of retail equivalence.
- IDA Pro 9.5 is installed. Its config must select Xbox VMX128
  (`PPC_ISA_SUPPORT=0x0103`); generic AltiVec decoding is insufficient. IDA
  still mis-displays some extended VMX128 source registers and VMADDFP operand
  ordering. Cross-check bounded instruction ranges with the existing
  ReXGlue-derived VMX128 decoder and preserve bytes/provenance in private
  research.
- Existing isolated candidate kernels: DynamicUpdate prefix
  `82AE6598..82AE6660` and sleep tail `82AE6958..82AE69A4`. They are not a full
  body update. No actual Xbox numerical captures are recorded yet.
- Rust research checkout, for clues only:
  `G:\skate3rust-windows-x64\skate-3-rust-engine-experimental\skate-3-rust-engine-experimental`.
  Its `docs/physics/quarter-pipe-transition-input.md` reports TU3 action 65
  (left-stick Y) flowing through `PlayerInput` helper `0x825903C8` into
  `ProcessedPhysIn+0xA4C`, read by trajectory adjustment `0x82D67D08`.
  This is an input/trajectory lead, not push-physics proof.
- The Rust `input/riding_intentions.rs` source and
  `input/gameplay_map_tests.rs` describe face-button actions: X (action 78)
  emits `LeftPush`, A (action 80) emits `RightPush`, B (81) brakes, and Y (79)
  toggles board state. This supports the face-button assignment but does not
  recover the push force or solver. Verify against the correct retail image.

### Immediate work order

1. Rebuild the push fix into a fresh ignored build directory if the old demo
   executable is locked. Launch it with the retail default CAS and map, verify
   holding A/X does not repeat/add force each frame, speed stays bounded, and
   Back resets the skater and camera together. Report the exact build/run path.
2. Resolve retail image provenance before trusting constants: identify which
   owned base XEX matches the supplied TU3 patch/media ID. Keep hashes and
   evidence in `research/PARITY_STATUS.md`; do not inspect or modify RPCS3.
3. Set up a per-database IDA VMX128 analysis without changing global IDA
   settings. Map `.pdata` function extents, locate retail `Pushing`,
   `NewPush`, `LeftPush`, `RightPush`, body update/contact/solver paths, then
   record function addresses, call chains, input/output fields and exact
   instruction ranges in a new `research/PHYSICS_RE.md` or the evidence ledger.
   Cross-check every arithmetic range with the VMX128 decoder.
4. Recover the missing stages around the existing body prefix/tail: integration,
   orientation, inertia, speed caps, contact generation, wheel/board/skater
   coupling, friction/constraint order, ground filtering, and push state/force.
   Build small isolated probes with clearly sourced fixtures before wiring the
   full game loop. Separate derived guesses from facts. Use the Easy setting
   and simulation timestep observed in the target.
5. Replace the prototype push impulse and ground probes progressively with
   recovered native input/body/contact paths. Keep the renderer/demo usable
   for controller testing throughout.
6. Update this handoff and `PHYSICS_PLAYTEST.md` as evidence/build status
   changes. Never push unless explicitly instructed.

### Toolchain and checks

- Visual Studio 2026 generator: `Visual Studio 18 2026`, x64.
- CMake bundled with VS at
  `C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`.
- Vulkan SDK 1.4.363 at `C:\VulkanSDK\1.4.363.0`.
- Use the repo's existing CMake options/build instructions rather than
  changing global machine state. Build after source edits; run targeted checks
  when needed to establish that the playable target works.
- Keep commits small when requested. Do not create a commit or push without
  direct user instruction.

---

## End prompt

