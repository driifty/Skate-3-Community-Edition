# Shared Codex / Claude handoff

Format version: 1
Updated: 2026-10-26
Updated by: Codex
Checkpoint: steps 4–6 and smooth default Low camera complete; publish to main authorized; step 7 next

Latest (Claude, 14), on top of the Codex checkpoint below: STEP 7 DONE and the
skater is RENDERED. Uncommitted.
- **Step 7.** `skater_record.hpp/.cpp` port `82585CB0`, record `82BEBD28`, COM
  `82BEC1E8` and the publish `82BD9FB0` (Reset seed = hips translation).
  `SkaterAssembly::observe` runs after the shared solve with the deck frame.
  The deck viewer pop now reads processed +592 = the physical COM, which stays
  0.91 m above the deck in the 300-tick smoke test.
- **Skinned skater.** `glb_to_skater.py --skinned-character` writes
  `private/skater-skinned.s3skater` (S3SKTR04). The loader, renderer
  (`skin_character_vertices`, `board_stream_includes_actor`), `DebugViewer`
  (`skinned_character_model`, `set_character_joint_poses`) and the deck viewer
  (joint→part map, M = P × inv(A) × inv(RIG)) all handle it. Run
  VIEW_SKATER.cmd; H toggles the volumes. Screenshot:
  `private/skater-skinned-shot.png`.
- **Tests.** Core 39/39, viewer 43/43.
- **Next.** Replace the HOST static carrier with real animation/root/IK so the
  skater crouches and pops. The RIG scale issue is still open.

Latest (Claude, 15): the clip-driven skater works. Uncommitted.
- **Export.** S3POSE03 adds per-frame PARTS (24 mapped parts). It is
  `private/ollie.s3pose`; the old one is kept as
  `private/ollie-v2-before-parts.s3pose`.
- **Feed.** The deck viewer drives the bone drives and the hips/COM targets
  from R_IDLE_RIDE_N_0_CYC on the ground and the ollie clips while popping
  (HOST clip feed and carrier). It uses the new
  `SkaterAssembly::animation_world_pose`.
- **Result.** The skater stands in a real riding stance. The ollie pops at 3.79
  m/s (physical COM 0.977 m) and the board rises 0.60 m.
- **Tests.** Core 39/39, viewer 43/43.
- **Next.** The native animation graph/blend instead of key-hold clips, the
  SkeletonRootFrames carrier, IK, and the crouch/anticipation input.

Latest (Claude, 16): the animation decoder is VERIFIED, and the ollie
sequence plays. Uncommitted.
- **Decoder.** The new `tools/listing_interpreter` (guest-memory TU3 listing
  interpreter) runs TU3's VBR decode (FetchSys `82D20298`, `82E891D8`,
  InitPerAnim `82E88FA8`, frame `82E89A60`) on both stock banks.
  - Under Rust host arithmetic it matches the Rust decoder word-exactly for
    all 47,391,120 words (1,053,136 frames).
  - Under the reference VMX candidate about 1% differ in the last bits.
  - IDA headless cross-check of the 7 routines: every difference is a known
    IDA display or extended-register issue.
  - ctest `vbr_decode_tu3_vs_rust`; details in `research/ANIMATION_DECODER.md`.
  - RIG_TPOSE scale is real data, not a decoder artefact.
- **Ollie sequence.** `ollie.s3pose` is now 60 Hz samples (Rust-ported TU3
  select/blend) with the crouch-into, anticipation and landing clips added.
  The deck viewer's HOST sequencer plays ride, crouch (right stick held down),
  ollie and land.
  - Screenshots: `private/ollie-seq-*.png`.
  - Board apex is 1.06 m with the max automated flick (ballistic after a 3.86
    m/s pop, plus 0.27 m during the takeoff snap); not tuned.
- **Next.**
  - Run `82D1DE08` interpolation under the interpreter.
  - SkeletonRootFrames carrier (`82BE0318`) in place of the deck-locked HOST
    carrier.
  - The animation graph/crossfades.
  - IK.

Latest (Claude, 17): skater and board render shading (HOST). Uncommitted.
- **Maps.** Normal/roughness maps come from `private/skater-materials.s3matx`
  (`tools/material_maps.py`).
- **Shading.** Load-time tangents, skinned tangents, and a new
  `FLAG_DYNAMIC_LIT` path in `map.frag` (normal map, sky/ground ambient, sun,
  roughness highlight) replace the fullbright drawing of the skater and board.
- **Viewer.** The deck viewer uses it automatically.
- **Screenshots.** `private/render-lit*.png`.
- **Tests.** Viewer 43/43.

Latest (Claude, 18): skater and board shading v2. Uncommitted.
- **Character model.** Native character parameter rows, specular masks,
  default SH and the authored University sun now go through a parameter strip
  (`tools/material_maps.py`, `private/skater-materials.s3matx`) into a port of
  the character model in `map.frag`.
- **Tone chain.** The game's `ToneOut` tone chain is applied to both the
  character and the world. The world input is approximate, because the family
  constants are not ported.
- **Next.** Decode the character Xenos shader microcode from the game shader
  data (the reference recomp has an offline ucode interpreter). Then add
  dynamic shadows and AO.
- **Screenshot.** `private/render-tone.png`.

## 1. Active task and user instructions

User tested the camera smoothing and said it looks good. Latest request:
update handoff/next steps, fetch teammate changes, merge and resolve if needed,
then commit and push all completed work. This authorizes this publication;
future commits/pushes still require a user request. Do not rewrite history.

Native C++ Skate 3 Xbox TU3/Easy, physics first. Preserve instruction order,
explicit numerical policies and unknown inputs. No guessed tuning/clamps or
fallback mechanics. Rust is a read-only differential, not truth. No RPCS3
access. Game assets, binaries, listings and generated transcriptions stay in
ignored private/, research/private/ and src/generated/. User prefers Luna for
bounded searches/routine tasks, primary model for harder physics/architecture.

## 2. Repository and working tree

Repo: M:/Skate 3 Modding and saves/Native build/skate 3 cpp, branch main.
Starting HEAD a3e1ffb. Fetched origin/main on this publication turn: same commit,
no incoming teammate changes at that check. All completed work since that
checkpoint is included in this publication: skater joints/drives/shared solve,
profiles/exporters, pair kernels, tests/differentials, viewer and camera fixes.
No private data or generated code is included. Synchronize with origin before
new work; do not assume the starting commit remains current.

The prior uncommitted checkpoint was preserved privately as
private/handoff-before-skater-solve-20261026.md. Git status and the commit log
are authoritative for current publication state; this file cannot contain its
own commit hash. No automatic branch creation or deletion.

## 3. Implemented state and evidence

Physical skater candidate steps 1–6 exist. Read research/PHYSICAL_SKATER.md,
SKATER_JOINTS.md, SKATER_DRIVES.md and SKATER_SOLVE.md for addresses and proof.

- 26 physical bodies, 22 joints, 48 drives and four static endpoints. S3SKEL04
  adds standalone drive attributes; actual rig hierarchy provides parents.
- DeckLab optionally borrows actual board/skater/target state into one Horus
  solve. Reaction layout: board 0–6, hook 7, skater 8–33, targets 34–37, world 38.
  28 joint rows, 51 drives; contact -> joint -> drive each iteration, then
  integrate 33 dynamic bodies once. Static targets/hook never integrate.
- Actor world contacts use actual GP poses, normal material/enable settings
  and bend=-1 from 82BE5094. Normal board4/skater5 collision groups EXCLUDE
  own-board/skater contacts. Do not force feet/deck contacts. Native group
  initializer was integer-emulated; all 441 bits match the reference.
- General pair 82AD43A8 corrects triangle A then B; rejected fixups do not
  publish. World 8277B720 keeps its existing rejected-publication semantics.
  Added sphere/sphere 82ACE9C0 and box/box 82ACF448. Box crosses use RAW rsqrt
  estimates with no repair/refinement. Type5 remains unsupported.
- Extra capsule followers 82BE18B8 use (target-current)*60, native clamp
  82BD3D90 with max40 and strict short threshold2^-16. XYZ velocity replaced,
  W preserved. Centered local mass frame is checked explicitly.
- VIEW_SKATER.cmd shows cyan actual physics volumes, not a skinned character.
  Static bind pose, predicted carrier p+v*dt, bind COM and zero lift are HOST
  diagnostic inputs. Native animation/root/IK/COM target owners remain absent.
  VIEW_DECK.cmd retains board-only testing; controller controls remain HOST.

Low camera reuses the teammate's existing math/tuning. Board/skater viewers
default it on; deck +Z controls heading, not the sideways skater or wheel2.
L toggles; --standard-camera opts out for inspection. Speed hint is connected,
and resets publish teleport flags. No claim of native camera equivalence.

Presentation interpolation now buffers previous/current completed physics
poses and uses accumulator fraction. Board model, camera target, speed hint,
forward arrow and skater/board GP drawing copies share that phase. Position
lerps and shortest normalized quaternion interpolation avoid tick stepping
and sign flips. Physics is untouched. This adds one fixed tick of display
buffering; pause/single-step/reset use the current pose. Raw contact overlays
stay at actual physics positions; --raw-poses restores the comparison path.
User confirmed this looks good.

Correction to earlier evidence: Rust reciprocal_sqrt::estimate ALSO delegates
to exact1/sqrt. Removed an incorrect native-estimate override from Rust-policy
drive preparation. Native runtime unchanged. The earlier3888-word match is
pre-preparation evidence, NOT a compiled drive-row differential.

## 4. Validation and reproduction

MSVC19.44, /W4 /WX /fp:strict. Latest completed checks:

- Core Release 39/39; viewer Release 43/43 (includes interpolation test).
- Shared solve: 10,374 checks in Release/Debug, 300 ticks, deterministic
  26-body replay, actor/world contacts, correct row/reaction counts and bounded
  board/extra capsules. Normal-mode board state equals board-only word-exactly.
- Pair analytic 10 checks; corrected Rust-policy stock drive 4,711 Debug checks.
- Presentation: 291 checks for 60Hz physics/144Hz rendering, tick boundaries,
  shortest turn/quaternion sign, reset and immutable physics inputs.
- Pair v2 differential: 2,048 records/270,336 words. Rust policy all exact;
  default 268,790 exact, 521 signed-zero, 1,025 numeric, zero count/accept flips.
  Public count/hash reports: research/assembly-pairs-v2-*-msvc.json.
  First argument-order-dependent corpus retained privately; v2 uses sequential
  LCG draws, no libm. All 738 Rust source fingerprints unchanged.
- University physical rig: settling plus 600 push/steer ticks, and latest
  interpolation run with 300 live frames, all clean with zero Vulkan validation
  messages. Screenshots inspected, private/camera-smooth.png and
  private/skater-step6-rolling.png. Camera verified behind deck at rest/turn.

Build: cmake --build build --config Release --parallel 8; ctest --test-dir build
-C Release --output-on-failure. Viewer equivalent: build-vulkan-debug.
Generated joint/drive/part/hook transcriptions must exist; never silently omit
these optional builders when claiming full validation. Python here is sibling
Rust target/package-venv/Scripts/python.exe. Differential README files are in
tools/compare_skater_{joints,drives}_reference and compare_assembly_pairs_reference.
Run VIEW_SKATER.cmd or scripts/Run-Viewer.ps1 -Mode Deck -PhysicalSkater.

## 5. Open problems and failed checks

Raw decoder RIG_TPOSE contains scale, causing 5.7437392mm initial joint-anchor
disagreement. A rigid diagnostic input reduces this to2.39e-7m. Recover the
native initialization-pose producer; do not patch offsets or normalize the
production rig to hide it. Physical COM -> processed+592 is NOT connected.
The jump still uses HOST animation COM until step7.

Actual animation/IK/root, collision weights/feedback, target derivatives,
teleport owners and original island/broadphase scheduling remain incomplete.
Self-culling is an explicit matrix: viewer chooses all-culled constructor
branch; live Easy owner+8227 is unknown. Non-culled self publication is not
covered by the stock smoke. Hat/mass-frame/root-alias omissions and older
drive projection arithmetic mismatch persist. Biped/wipeout state remains.

Earlier stale unsupported-query tests, invalid triangle fixture flags and
strict shadow warning were fixed. No unresolved tested build failure.
Base media1488D4E4 versus TU5C087C2C/signature warning persists. No hardware
Xbox parity or new Linux/IDA execution is claimed.

## 6. Next actions, in order

1. Step7: recover physical record82BEBD28, history82BEBEA8 and COM publication
   82BD9FB0 -> processed+592. Trace actual call order/weights and what the jump
   consumes. Use TU3 ReXGlue decoder first; IDA is available for cross-checks.
   Existing animation COM is a comparison input, not the native physical owner.
2. Add independent weighted-body/translation/rotation/history tests and a
   differential against unchanged Rust. Preserve operation and part order.
   Connect the physical value to the jump only when the producer is verified;
   compare stationary/rolling ollies without losing horizontal momentum.
3. Recover the initialization-pose producer behind the raw rig scale issue
   before claiming a coherent native standing pose. No guessed normalization.
4. Replace HOST static carrier/COM inputs with real animation/root/IK/target
   producers, then collision feedback and gameplay coupling. Renderer/character
   skin can follow; prioritize feel and native evidence.

## 7. Handoff update protocol

Preserve these seven v1 headings. Read AGENTS.md, PROJECT_MEMORY.md, HANDOFF.md
and current Git/files before work. Update after meaningful milestones and
before context exhaustion. Keep detailed proof in research, stable preferences
in memory, and proprietary material private. Record failures/unfinished edits.
Preserve teammate changes; no commit/push unless currently authorized.
