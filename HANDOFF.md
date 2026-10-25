# Shared Codex / Claude handoff

Format version: 1
Updated: 2026-10-25
Updated by: Codex
Checkpoint: full seven-body free board implemented and verified

## 1. Active task and user instructions

The user's Claude continuation prompt authorized the full board milestone and
local commits. It is complete: native joint/drive records, actual wheel/truck
bodies, seven-body DeckLab, physics-owned deck viewer and validation. No hook,
player input or controller approximation was added.

Keep the native C++ TU3/Easy target, explicit inputs and numerical/order rules.
Neither Rust reference may be modified. Do not edit renderer/, viewer/, assets/,
docs/rendering/ or tests/rendering/ for this workstream; tools/deck_viewer is the
physics-owned integration point. Never push or rewrite history. The user's main
branch consolidation is retained; the prompt's old physics branch was not recreated.

## 2. Repository and working tree

- Repo: `M:\Skate 3 Modding and saves\Native build\skate 3 cpp`, branch `main`.
- Validated code commit: **c7b642b**, `physics: assemble seven-body board with native joints and drives`.
- Origin/main remains 6b6df52. The code commit is local only; continuity docs and
  this handoff are committed separately afterward. Check actual HEAD with Git.
- The pre-existing `docs/rendering/HANDOFF.md` edit remains deliberately
  uncommitted and untouched by this task. Do not stage/reset it with physics work.
- No other code edits remain after the code commit. Root startup/memory/handoff
  files and the Skate 2 reference review are checkpointed in the following docs
  commit. Proprietary files, generated includes and build artifacts stay ignored.

## 3. Implemented state and evidence

Read **research/BOARD_ASSEMBLY.md**, then JOINTS.md and PARITY_STATUS.md.
Older "board missing" milestone bullets are superseded.

- board_records.hpp/.cpp: explicit Attribulator inputs; six 64-byte parameter /
  80-byte frame joint records; two 32-byte parameter / 64-byte frame truck drives;
  authored poses, per-part mass/inertia/material/enable, steering and preparation.
- Native activation confirms definition body 1 -> live Joint A at
  82ADFE6C..82ADFF20. Four wheels are spheres, two trucks are capsules. The deck
  aggregate/inertia remains the existing constructor-derived private input.
- DeckLab owns seven bodies/eight reaction buffers. Body-major world dispatch,
  existing retention/builders, contact -> joint -> drive per iteration, then body
  updates. Builders are gated on at least one active body. No snapping/suspension.
- Offline tools/physics_attrib_dump resolves actual retail db.big defaults with
  inheritance. New constructor inputs do not come from Rust stock constants.
  tools/compare_board_records_reference provides the reproducible read-only
  external Cargo differential. Neither reference was modified.
- Physics-owned viewer draws all 21 enabled GP volumes and publishes seven
  snapshots. Renderer-owned code and PLAY_PHYSICS.ps1's provisional controller
  were not edited or replaced.

## 4. Validation and reproduction

Fresh MSVC 19.44 /W4 /WX /fp:strict builds in **build**:

```powershell
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
cmake --build build --config Debug --parallel
ctest --test-dir build -C Debug --output-on-failure
```

**15/15 Release and 15/15 Debug passed.** Includes 122 analytic record checks and
a 1209-check, 1200-tick full-board smoke test. All four wheels support every
settled sample, ticks 601..1200. Height 0.0870104805..0.0870104879 m;
deck tilt component <= 7.12290639e-05. Final seven-body FNV-64 in both configs:
**907bd60540e0ba1c**. Bounds are test tolerances, not runtime physics tuning.

Construction differential: **128/128 cases, 62720/62720 words exact** under both
policies; zero numeric/zero-sign differences. Input SHA-256
69fd77f2936ea826e20a051a278de296b4a77d6e69ffec246c88374e622667a6;
output 260b5da37628409318cdcc539d0a034479fe282aedf2a5d097fcca0e9e6f340a.
738 Rust source/manifest fingerprints checked unchanged. Geometry stays stock
in the corpus because Rust joint_records internally assumes stock transforms.

Fresh headless IDA/ReXGlue: 12 routines / 2883 instructions, only known register,
operand-display and alias differences. Fresh DB/listings/reports stay private.
University: 1200-tick finite deterministic replay, contacts on 1174 ticks.
Final viewer Release build in **build-vulkan-debug**: 12-frame close inspection
after 1200 ticks, zero Vulkan messages; earlier 30-frame follow run also clean.
`private/board-seven-body-final.png` is the final screenshot. The default launcher
passed a 3-frame validation run: seven bodies, 25 iterations, zero messages.

Run **VIEW_DECK.cmd**. Space pause, N step, T reset; arrows add HOST TEST velocity.
Default is private/board.s3deck (S3DECK02). Deliberate legacy free-deck selection:
`scripts/Run-Viewer.ps1 -Mode Deck -Profile private/deck.s3deck`.
Profile is a CLI alias for BoardProfile, avoiding PowerShell's automatic PROFILE.

Regenerate private includes before a fresh build. The generator refuses existing
outputs: generate into fresh private files, compare/install to src/generated,
then reconfigure. Both regenerated byte-identically at task startup.

```powershell
python tools/listing_transcriber/transcribe.py tools/listing_transcriber/joint_build_82AE3BC8.json NEW_PRIVATE_joint.inc
python tools/listing_transcriber/transcribe.py tools/listing_transcriber/drive_build_82AE1AE8.json NEW_PRIVATE_drive.inc
cmake -S . -B build -DSKATE3_BUILD_PHYSICS_ATTRIB_TOOLS=ON
cmake --build build --config Release --target skate3_board_profile
build/tools/physics_attrib_dump/Release/skate3_board_profile.exe OWNED_DB.big private/deck.s3deck NEW_PRIVATE_BOARD.s3deck
```

CMake/CTest: VS2022 BuildTools Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin.
Vulkan SDK and licensed headless IDA 9.5 are installed. Owned database:
`M:/Skate 3 Modding and saves/xbox modding/skate 3/skateout/skate 3/data/big/db.big`.
University is in sibling recomp build/data/installations/eca3010fa39e4723a617c970ef0e0190/maps/University.skate.
See BOARD_ASSEMBLY.md and tool READMEs for precise formats/hashes. Tests/builders
are conditional on private inputs; full-board profiles refuse missing builders.

## 5. Open problems and failed checks

- Optional older default-policy drive-builder projection/force-scaling mismatch
  remains undiagnosed. Constructor equality does not fix the separate 4096-case
  builder corpus. No policy was forced to match.
- Animated hook/skater coupling, input/animation forces, true pushing/braking,
  original broadphase/island/exclusion scheduling, self/dynamic collision and
  hardware-confirmed Easy timing/tuning remain outside this milestone.
- Stock N is 25; the later writer behind Rust's live observation of 50 is unknown.
  N remains explicit. Physics/default +0x20 **is resolved** to
  TriangleEdgeCullingTolerance = 1.0; earlier unnamed-field notes are stale.
- Base-XEX/TU3 identity/signature warning remains (1488D4E4 versus 5C087C2C).
  Nothing is hardware-verified Xbox parity.
- Setup generator overwrite refusal was resolved by fresh private generation.
  A local documentation script encoding error was corrected before installation.
  No failing build/test remains and no background commands are running.

## 6. Next actions, in order

1. Let the user test VIEW_DECK.cmd and capture a concrete divergence. Do not wire
   this into the renderer-owned playable controller implicitly.
2. If continuing parity research, diagnose the separate old drive-builder
   projection mismatch word by word.
3. Recover the animated hook/player attachment and actual input/animation/force
   owners before making the free board controllable. Consult Skate 2 references,
   then verify the corresponding Skate 3 TU3 code/data.
4. Expand slope/rolling/impact and original-world ordering fixtures, preserving
   numerical policies and actual iteration/body/contact order.

## 7. Handoff update protocol

Keep these seven headings. Update date/author, Git state/validated code commit,
dirty paths, implementation/evidence, exact checks/results, failures/unknowns and
the next step after milestones and before stopping/context exhaustion. Distinguish
inherited results from checks rerun now. Detailed proof belongs in research/;
durable facts in PROJECT_MEMORY.md. Keep proprietary data/secrets out. One writer
owns this checkpoint if agents work concurrently. Verify Git before resuming;
never overwrite newer work or trust stale machine paths/deleted branches.
