# Skater animation graph: tricks with TU3 graph blending

Goal (user, 2026-10-27): every trick animation, driven and blended the way the
game does it, replacing the HOST clip sequencer in the deck viewer.

## How the game chooses and blends trick animations

Stock data (owned install, `private/stock/data/...`; never committed):

| Data | Role |
| --- | --- |
| `joystick/skater*.pat` | Right-stick flick patterns (Ollie, Kickflip, Heelflip, PopShuvit, Varial..., tolerances). Read by `82696B18`; recogniser already ported (`src/gesture.cpp`, research/GESTURES.md). |
| `state/ActionGraph_OnBoard.stategraph` | 1,608 elements, 8 behaviour / 23 condition types. Turns gesture and controller intents into AG intents, `CreateMGIntentFromAGIntent` publishes motion-graph intents (e.g. `L_F_Kickflip` -> `U_L_F_Kickflip`). |
| `state/MotionGraph_OnBoard.stategraph` | 16,297 elements, 94 behaviour / 94 condition types, 1,276 `PlayAnimation`. States per trick (e.g. `Kickflip_MikeCarroll`) play clips with authored transitions: `transType` play/blend/channelblend/sequence, `time`, `transitionUnder`, matching, parameters. |
| `anim/OnBoard.abin`, `OffBoard.abin` | 3,322 clips, VBR-compressed; clip metadata (attributes, blend spaces, selection spaces). Decoder verified against TU3 code (ANIMATION_DECODER.md). |

The stategraph format is `ReadElement 82C15DE0`: NUL tag, big-endian attribute
count, per attribute name/text strings + f32 word + bool byte
(`BinaryAttributeMap 82C14F38`), big-endian child count, children in order.
Includes are already expanded in the binary files.

Blending happens on local bone SQTs (pose blend before hierarchy), so the
viewer needs decoded local poses at runtime, not the pre-baked 24-part S3POSE03
samples.

## Module plan (`animation/`, independent of skate3_core physics)

Ported from the Rust reference (read-only; addresses there are leads, verified
where marked), each with its own CMake target under `animation/<module>`:

1. **data** (`skate3_anim_data`): ABIN bank reader, hierarchy, named poses,
   clip frame access with the VBR decoder, clip metadata (attributes, blend /
   selection spaces). Reference: skate-data `abin/`, `animation_banks.rs`,
   `animation_frames*`, `animation_metadata*`; skate-core `animation/vbr`.
   Check: word-exact against the Rust decoder (itself TU3-exact under host
   arithmetic, ANIMATION_DECODER.md).
2. **graph** (`skate3_anim_graph`): stategraph decoder, binding, TU3 graph
   runtime (activation, selection, controller, conditions, expressions,
   intents, intent handlers) and the compile bridge. Behaviours and conditions
   are registered by name by the host; an unregistered name is an explicit
   error/flag, never a silent default. Reference: skate-data `state_graph*`,
   skate-core `graph/`, skate-game `graph_runtime.rs`.
3. **playback** (`skate3_anim_playback`): frame selection / VBR key
   interpolation, pose add / blend / mirror / trajectory, clip clock, playback
   clip / tree / transition (play, blend, channelblend, sequence, matching),
   phase blend, blend and selection spaces, playback attributes/parameters.
   Reference: skate-core `animation/pose_*`, `playback*`, `phase_blend.rs`,
   `clip_clock.rs`.
4. **host** (later): graph behaviours and conditions (trick subset first:
   PlayAnimation, ScoringTrick, CreateAttribute, SetTrickHeight, EndGesture,
   AttachIntent, JumpInto, IsDoingTrick, HasIntent, WillExpire, LastState,
   PhysFilteredState, TimeToLand, ...), controller-derived input and the
   ActionGraph input listener. Reference: skate-game `graph_host/`,
   skate-core `input/`.
5. **viewer**: graph-driven local pose -> hierarchy -> 24 physical parts ->
   the existing drive feed, replacing the HOST sequencer. Physics code stays
   unchanged (Drifty owns physics); physical outputs are read, not altered.

Shared types: `animation/common/include/skate3/anim/sqt.hpp` (`Sqt`, `Pose`,
`SqtWords`).

## Graph-level parity check (record and replay)

The reference game frame runs headless (`tests/recorded_playback.rs`:
`GamePhysics`, flat world, `SkaterRuntime`, `PlayerControls`,
`ControllerInput::sample_raw_for_test`, `frame::advance`), so the actor's
inputs come from the reference's own physics instead of a toy model.
Reference side, in the PRIVATE staged copy `research/private/graph-ref-stage`
only: a recorder in `physics/animation_phase.rs` serializes, per tick and
immediately before `SkaterAnimation::advance`, everything the actor and its
hosts receive (dt, the final AG intent map, `AnimationPhysical`, and every
MotionHost / ActionHost observation that function writes: gameplay, grind,
landing, prelanding, air leg, wipeout, runout, toggle board, shove, native,
gesture, riding conditions, ...), then the outputs (both controllers' states,
current tree, MG intents, MG and tree attributes, pose commands, pose SQT
words, packet fields, actor flags and phase). Floats are bit patterns. The
scenario driver (`tests/graph_parity.rs`) scripts controller traces (flick
patterns via `animation/input/tools/input_reference/make_scenarios.py`
`gesture()`, triggers for grabs) to reach every `OnBoard.Trick` descendant
with regular/goofy, fakie and mirrored variants, and writes a coverage report.
Recorded (private `research/private/anim-graph-parity/`, `run.py`,
`FORMAT.md`): 217 production-frame scenarios on flat ground, 55,014 ticks
(all 30 `skater.pat` flicks regular + goofy, fakie, holds, half / 1.5 dark
catches and underflips, manual-into-trick, Gonzo / MikeCarroll pro tricks,
push tricks, no-comply, late flips, grabs with tweaks, finger flips); a
shadow replay (a fresh reference actor fed only the captured inputs)
reproduces every output bit for bit on 217 / 217, so the capture is
complete. Coverage: 305 of 576 `OnBoard/Trick` descendants; the rest need
grind / drop-in geometry (192), more air than flat ground gives (72: Cyc2+,
Out3/4, 2.5/3.5, pro TrickCyc2/3), or an MG intent `NoComply` no stock
producer publishes (3), each listed with its reason in `coverage.txt`.
C++ side: a replay runner feeds the recorded inputs into
`skate3::anim::SkaterAnimation` (`animation/host/src/skater_animation.cpp`,
port of `skater_animation.rs`) with `KeySampling::Decoded` (the reference's
production evaluator) and requires identical outputs; the default
`VbrBlockBoundary` sampling is the TU3 behaviour and differs from the
reference only at VBR block boundaries (see below). Outputs live in
`research/private/anim-graph-parity/` (decoded game data).

Result (`anim_graph_parity_replay`, `animation/host/tests/graph_parity_replay.cpp`):
every tick compares both controllers (state path, last state, active
behaviour/instance list, state times), the current tree, MG / filtered / AG
intent maps, MG / tree / packet attributes, pose commands, all pose words,
packet and reset fields, actor flags / phase / stance, score packet, force
mode, MG flags and every Play request; unconsumed recorded inputs fail the
scenario, and corrupted recordings are caught. **217 / 217 production-frame
scenarios and 144 / 144 actor-level scripted scenarios
(`anim_graph_parity_replay_actor`: grind and drop-in publications, long air and
the NoComply intent injection spliced into production inputs, marked
`ACTOR-LEVEL SCRIPTED`) pass: 86,399 / 86,401 ticks identical, the other 2
being the documented TU3 deviation below; no C++ fix needed.** Combined
`OnBoard/Trick` coverage **576 / 576** (305 production frame; 96
GrindOutAssist, 32 FromGrind, 64 FromDropIn, 76 long-air and 3 NoComply states
at actor level). The 3 `PushTrick/NoComply/PlantingFoot` (+ Left/Right) states
need MG intent `NoComply`, which nothing in TU3 publishes: the image's only
case-sensitive "NoComply" strings are the Lua `Score::ETrickType` enum
(8283C348), `NoComply_CLASS` (82DA2020) and the MotionGraph's own compiled
state / intent-condition text, the ActionGraph's compiled attributes name none,
and lowercase "nocomply" is only hashed into a trick-name table
(sub_8268EA98), so the shipped game cannot enter them. They are covered by an
explicit injection event (`ev mg_intent_inject`, applied after the AG->MG
handover on both sides; C++ test hook `MotionHost::after_action_graph_handover`):
every tick before PlayAnimation matches the reference, which then fails on the
missing clip `B_NOCOMPLY_L_G`, while the C++ actor follows TU3's VERIFIED
missing-animation rule (KeepDefaultAnim, speed 1.0) with identical controller
states; the runner accepts exactly that deviation (`DOCUMENTED TU3
DEVIATION`) and rejects any other. The game configuration (`--tu3`: VBR
sampling + Tu3Generated semantics; `anim_graph_tu3_replay_*`) runs every
recorded tick without a diagnostic; on these inputs its controller states,
intents and attributes equal the reference and only pose words differ (28,056
of the original 85,819 ticks, the TU3 block-boundary key sampling). Those pose
command lists were then run through TU3's own code: see "TU3 interpreter check
of the pose path" below (immediate ACS exact apart from scale lane 3; the game's
deferred ACS quantises clip times and blend weights first).

## Stock settings (Attribulator)

The hosts' settings (`anim_motion/*`, `anim_carving`, `anim_wipeout`,
`animation/default`, ...) come from the game's own vault in `db.big`
(`skaterschema` / `skatercollections`, read by `assets/attrib_vlt`) through
`skate3::anim::StockCollections` (`animation/host/.../stock_collections.hpp`),
which reproduces skate_data `Collections` lookups (numeric names, parent
chain, typed getters, `words<N>`). Check `anim_stock_collections`: all
87,668 fields of the 6,849 collections in the reference's converted
`skater-collections.json` (flattened by
`animation/host/tools/export_collections_listing.py` into
`research/private/anim-collections/collections.tsv`) match the vault
byte-for-byte (type, stored bytes or text, array elements, parent, field set),
and the typed getters agree on 56,445 Float/Int/Bool fields.

Run notes for the staged copy: build with the project CMake on PATH
(SDL3 builds from source), `CARGO_TARGET_DIR=<stage>/target`,
`cargo test --release --offline -p skate-game --no-run`; run the test exe
with the Rust sysroot lib dir
(`C:\Users\manni\.rustup\toolchains\stable-x86_64-pc-windows-msvc\lib\rustlib\x86_64-pc-windows-msvc\lib`)
and `<stage>/target/release/deps` on PATH (Bevy dynamic linking) and
`SKATE3_ASSET_ROOT` set. Junctions `maps`, `vendor`, `docs`,
`crates/skate-data` point at the original (read-only) for include paths.

## TU3 runs the skater graphs as GENERATED controllers (open parity question)

Partial debug symbols (user's `s3 debug symbols/sk83_tu3.i64`, names
matched from another build; work only on copies under
`research/private/tu3/symbols/`) show that `Sk8::SkaterManager::InitPlayer`
82598B30 calls `AbstractHierarchicalController::EnableGeneratedStateGraph`
82413960 for "state/ActionGraph_OnBoard.xml" and "state/MotionGraph_OnBoard.xml"
(flags 830828C0 / 830828C2) before `HierarchicalController::Load` 82C12DD0;
`AbstractHierarchicalController::Create` 82413C90 then returns
`GenUtil::TemplateHC<Gen::HCDelegate_ActionGraph_OnBoard>` /
`TemplateHC<HCDelegate_MotionGraph_OnBoard>` (ctor 82414D30, Update
8241C5D8) instead of `DynamicHierarchicalController` (VERIFIED in the
decompiled TU3 code). The generated controller builds its behaviours from
compiled-in descriptors (`HCDelegate_MotionGraph_OnBoard::kBehaviours` via
`GenAttributeMap`) and walks compiled topology tables (`kIndexArray`), so the
graph the skater runs is the one compiled into the XEX. The reference and this
port interpret the `.stategraph` data with a port of the dynamic controller;
that is faithful only if (a) the compiled graphs equal the data and (b) the
TemplateHC algorithm equals the dynamic one.

Audit result (`research/private/tu3/symbols/audit/REPORT.md`, compiled
tables decoded and the 1,286 + 218 generated EvaluateExpression cases
symbolically executed): (a) holds: states, hierarchy, flags, transitions,
priorities, behaviours, params, hooks and attribute text are identical to the
`.stategraph` data for both graphs (0 diff lines), and every expression is the
same boolean function; TemplateHC never reads the data file. (b) does NOT
hold: TU3 deduplicates conditions into shared static instances (Motion 4,106
-> 571, Action 508 -> 172) with a per-controller, per-update result cache;
evaluates direct conditions before sub-expressions; folds IsPushOffEnabled,
IsInDebugAnimationsMode and IsInLocomotion to constants; re-enters the
parent on a self-transition (UpdateLists 82422360 / FindCommonAncestors
8242A4D0); and enters states one at a time (UpdateEnterStates 824226D8).
Observable example: RidingIdle/Random's Rand2 is never chosen after Rand1
fails within a tick (cached RandomCond bit), where the dynamic semantics
redraw.

Implemented: `graph::ControllerSemantics { Reference, Tu3Generated }`
(`graph_runtime.hpp`). `SkaterAnimation` defaults to `Tu3Generated` (what
the game runs); `Controller` / `RegisteredGraph` default to `Reference`, and
every Rust parity test requests `Reference` explicitly (the recorded actor
replay must too). Tu3Generated: k-rule condition instances computed at load
(571 Motion / 172 Action, equal to TU3's numbering), a per-controller cache
cleared at each update (first evaluation through that use's own bound
condition, later reads bit 0), conditions-before-sub-expressions order, the
three folded conditions, self-transition parent exit/re-entry, interleaved
enter. Checks: `anim_graph_tu3_expressions` drives the runtime with a
recording host over every stock expression use and mask and requires TU3's
evaluation tree (5,460 / 5,460 cases, 4,614 instance numbers and the folded
set equal; listing `research/private/tu3/symbols/audit/tu3-expression-listing.txt`
from the audit's symbolic execution); `anim_graph_tu3` covers D1/D2 (stock
Rand1/Rand2 aliasing on k459)/D4/D5/D6. Not modelled (no stock effect found):
attribute floats via `atof` (only `name` strings differ), shared per-instance
state inside host condition objects (results are shared through the cache),
the GetSubState memo, Reload, null-parent construction.

Symbol names also resolve two open items: the Play-time list resets
82D17498 / 82D16E90 are `Andale::TransitionStore::Clear` and
`Andale::TreeStore::Clear` (node-store pool resets; INFERRED to have no
observable effect beyond allocation, to be confirmed), and the cited
playback addresses match their roles (82B961F8 `TransitionBlend::Eval`,
82B963D8 `TransitionBlend::GetBlend`, 82B95C18 `Sequence::AddTime`,
82D24D80 `PhaseBlend::Eval`, 82533660 `AddSQT::Eval`, 828CAE48 / 828CC210 /
828CCC08 `AnimCommandSystem::Blend` / `ChannelBlend` / `AddSQT`).

## Verified TU3 details

- **Two-key extraction at VBR block boundaries.** Both the FetchSys block
  select (`82D1E0C0..E0`) and the frame output (`82E89BD0..BF4`) test
  `block(first) != block(second) && (first % 8 == 7 || second % 8 == 0)` and
  then use the second frame's block and intra-block index for the first key.
  Native sampling between frames 8k+7 and 8k+8 therefore holds frame 8k+8.
  The C++ evaluator defaults to this (`KeySampling::VbrBlockBoundary`); the
  Rust reference's production evaluator (plain `sample_key`) differs from TU3
  here, while its exporter (`sample_key_vbr`) matches. Executed under the
  interpreter for every block boundary of all 3,324 clips: exact (section
  below). In the game's deferred ACS the times reaching BatchFetch are
  quantised first, which moves 60 Hz times from just above a frame to just
  below it (section below).
- **Transition smoothing (VERIFIED in the listing, `82B963D8`).** Reads time
  (+20) and elapsed (+24); w = elapsed/time clamped to [0, 1] with two fsel
  against 0.0 (`82165A10`) and 1.0 (`8231A844`); returns w when
  time < 0.05 (`82165A00` = `3D4CCCCD`) or w outside [0, 1]; otherwise
  `fmsubs(w*w, 3.0, (w*w*w)*2.0)` with 3.0 at `82063B08` and 2.0 at
  `82060C50` (the cube and its doubling are rounded before the fused
  subtract). The C++ `PlaybackTransition::weight` is this exact sequence.
  Sequence (kind 4)
  runs the source to its end and carries the overshoot into the target; match
  modes 2 (phase) / 3 (frame) drive the target clock from the source.

- **PhaseBlend evaluation: two TU3 slots; pose uses the immediate one
  (VERIFIED).** Every tree node vtable has AddTime at slot -4, an immediate
  Evaluate at slot 0 (vtable+12, e.g. clip `82D25B00`, transition
  `82B961F8`, phase blend `82D24D80`) and a packed-job evaluate at slot +4
  (vtable+16, e.g. phase blend `82D24F38`). The skater pose path is the
  immediate one: the bind-pose wrapper `82533660` (vtable slot `822FE704`)
  evaluates its children through +12 and then calls the immediate AddSQT
  `828CCC08`, while its packed slot `82533738` only forwards to one child's
  +16 (no bind-pose add) and the mirror wrapper's packed slot `825475C0`
  forwards and sets a flag; the packed path therefore cannot produce the
  skater pose. Immediate `82D24D80` is exactly the reference model: cull
  threshold from the evaluation parameters (`r4+16`, stored at +48), window
  `[c, 1-c]`, `t = (clamped - c) / fnmsub(c, 2, 1)`, end-shaped weight
  (`fnmsub(t,4,4)*t*t` / `fmsub(8-4t, t*t, 4t)+1`) used both to gate
  (`enabled && w<1`, `enabled && w>0`) and as the immediate blend weight
  (`828CAE48`). The packed slot `82D24F38` differs (fixed .rdata window
  0.3 `820D06C0` .. 0.7 `821161AC`, scale `40200001` `822F8FF4`, blend
  weight t, gating by the end value and raw weight); it is kept only as the
  diagnostic `Evaluation::packed_phase_blend`. Which fetch uses the packed
  path is open.
- **Packed blend weights.** The packed emitter `82D21E28` encodes a weight
  as `trunc(w * 1048575.0)` (`822F861C` = `497FFFF0`, `fctidz`) into 20 bits
  of a job word. The pose path (immediate slots) passes float weights to
  `828CAE48`/`828CC210` directly (e.g. transition `82B961F8`). CORRECTION
  (interpreter check below): the ACS the game builds for the skater is in
  deferred mode, and its Blend / ChannelBlend encoders quantise the weight to
  floor(w x 8191) / 8191 (13 bits) before the job blends; NBlend weights stay
  float.
- **Default transition time** when `time` is not authored: source literal
  `82099280` = `3E4CCCCD` = 0.2 s (read from the TU3 image).
- **Missing authored animations** (`B_NOCOMPLY_L_G`, `B_NOCOMPLY_R_G`,
  `B_NOCOMPLY_G`, `NB_LAND_JUMPOUT_BWD_TO_RUN_FWD` are absent from both banks):
  GetAnimTree `82B980A0` -> `82D19648` walks the databases with tree lookup
  `82D1B5B8` and returns null; service Play `82D18488` (SkaterAnim vtable
  `8231E050`, GetAnimTree at +72) then only repeats its list resets
  (`82D17498` on +14160, `82D16E90` on +13960) and returns 0, leaving the
  current tree. PlayAnimation Begin `82BB560C..5660` falls back to playing
  the string at `8231DB3C` = `KeepDefaultAnim` (a real OnBoard clip, 101
  frames at 60 fps) with the play slot (+16) at speed `3F800000` = 1.0. The
  Rust reference propagates an error here instead; the C++ follows TU3.
- **Open:** the two list resets at the start of every Play (`82D17498`,
  `82D16E90`) are not modelled by the reference; identify the lists.

### TU3 interpreter check of the pose path

2026-10-27, Claude. The C++ pose path was compared word for word with TU3's own
code, executed by the listing interpreter (method: ANIMATION_DECODER.md).

**Harness.** `tools/listing_interpreter/anim_pose_tu3.cpp`
(`skate3_anim_pose_tu3`), closure listing
`research/private/anim-pose-tu3/pose-closure.asm` (297 functions, rebuilt by
`make_closure.sh` / `pose_closure.py` there). Guest memory holds the mapped TU3
image, both stock banks (OnBoard at `60000000`, OffBoard at `61000000`, record
offsets unchanged), a heap, stacks and a zeroed PCR (r13; hardware thread 0).
TU3 code builds every runtime object it uses:

- `FetchSys` ctor `82D20298` with the arguments NewACS `82474408` passes for the
  Simulation ACS: hierarchy = the bank's hierarchy record, r7 = 1, r8 = 100,
  truncation offset 0.5 (`8209975C`), trajectory flag 1, codec VBR; and a
  second instance with the trajectory flag 0 for plain sampling.
- `AnimCommandSystemImpl` ctor `828CF6D8` with the skeleton record NewACS builds
  (parents + mirrors copied from the hierarchy) and the ACSParams words of
  `Simulation::InitAnimation` (`82858924..89C8`); word 13 (impl+100) selects
  the immediate (0) or deferred (1) paths, word 14 (impl+104, default fetch
  mode) is 1 (frame blending).
- Per evaluation, as the callers do (`825340D8..41C4`): inlined BeginCommandSet
  (impl+52 += 1, impl+148 = 0), BeginCommands `828D1830`, the ops in command
  order, ExtractData `828C8E00` (type 0 SQTs; type 1 matrices after SQTtoLocal
  `828CE348` and after LocaltoGlobal `828CE760`, as EvalCurrAnim `82D18D58`
  does), EndCommands `828D1890`, EndCommandSet `828D19B8`, Sync `828D1B80`.
  Clip fetches pass mode 2 as EvalCurrAnim does (`82D18D8C`).

Host stubs (no game arithmetic): the allocators (operator new[] `828AAC28` /
`828AAD30`, `XCore_EASTL_Category_Alloc 828AAE90` and the heap vtable they
reach), memset `82EE5E80`, XMemCpy `82EDF460`, and `GetClipHeader 82D1A038` /
`GetPoseHeader 82D1A138`, which return the DataHeader (record start) for the
id passed. Deferred mode adds a synchronous stand-in for `Anim::AnimJobScheduler`
(vtable `822FBAF8`): CreateJob, LoadJobCode, SetCodeForJob, DependsOn,
Job::Clear, ScheduleJobWithNoDep / ScheduleTree (run the job and its linked
jobs, dependencies first, each on its own register file and stack), WaitForJob,
IsJobDone; its pure-store methods (`82474370`, `824743A8`, `82474380`) run as
TU3 code; a job without an EntryPoint is a dependency-only ("null") job.

**Results, Rust host arithmetic** (full run, `research/private/anim-pose-tu3/`
`fetch-ops-ticks-results-rust.txt`; 36.9 G guest instructions):

| Check | Samples | Result |
| --- | --- | --- |
| Fetch `GetSQTs 82D20160` (BatchFetch `82D20788` -> `82D1DE08` -> `82E89B80`/`82E89A60`) vs `sample_clip` (VbrBlockBoundary): all 3,324 clips of both banks, exact frames, mid-frame, random, clamp, start | 104,264 | exact in 11 of 12 words; scale lane 3 differs (below) |
| Same, every block boundary `8k+7 -> 8k+8` of every clip, 6 fractions | 87,384 | exact in 11 of 12 words |
| With the trajectory flag (TrajectoryCalculation `82D178D8`) vs the evaluator's Clip command: advance / loop wrap (loops 1, previous > time) | 3,324 / 6,648 | exact in 11 of 12 words |
| Blend `828CAE48`, weights 0, 1, 0.5, 1e-7, 1-ulp, smoothstep values | 1,488 | exact |
| NBlend `828CB640` (2-4 inputs, normalised weights) | 300 | exact |
| ChannelBlend `828CC210`, use_channels_from_weights 0 / 1, channel-animation clips | 49,200 / 49,200 | exact |
| AddSQT `828CCC08` (RIG_TPOSE add 1, BOARD_BACKWARDS add 0, clip on clip both flags) | 248 | exact |
| Mirror `828CDAF8`, trajectory modes 0 / 1 / 2 | 62 each | exact |
| SQTtoLocal (`828D3800`) / LocaltoGlobal (`828D3B58`) + ExtractData | 100,622 each | exact |
| TransitionBlend::GetBlend `82B963D8` sweep (13 times x 403 elapsed) | 5,252 | exact |
| PhaseBlend::Eval `82D24D80`: blend weight / child gating (2-3 children, culls 0-0.45, weights -0.25-1.5, enabled 0/1) | 17,457 / 48,480 | exact |
| Recorded ticks: every `out.cmd` list of all 361 recordings (217 production + 144 actor files), 86,399 ticks, incl. all 28,272 where VbrBlockBoundary differs from the recorded reference pose | 86,399 | SQT pose exact in 11 of 12 words; local and global matrices exact (49,765,824 / 49,765,824 each) |

Op inputs in the op rows are the C++ Clip results written into TU3's fetched
buffers, so each row tests only the op; the tick rows are end to end.

**Scale lane 3 (the only immediate-path difference).** The C++ / reference pose
carries 1.0 in scale lane 3 (`sqt_from_words`). TU3's two-frame extraction
(`82D1E1E0..E240`, vperm control `822FB890` = lanes 0,1,0,0, lane 2 inserted)
interpolates a copy of lane 0, so scale.w == scale.x; the one-frame path keeps
the identity prefill (`82D1DF60..E054`, 1.0). Over the fetch sweep:
6,783,134 bones carry a copy of lane 0, 116,194 the 1.0 prefill, 0
anything else. No operation or matrix reads scale lane 3 (all matrix words are
exact), so this changes pose words only.

**Results, Xenon VMX reference candidate** (`first-full-run-both-policies.log`, an earlier build of the same tool with
the same comparisons; the final build's VMX rerun was stopped at wrap-up):
last-bit differences where the candidate's vrsqrtefp / FTZ lanes enter
(quaternion normalisation in the key and blend paths): fetch 41,962,370 / 45,042,048 (plain), 34,960,656 / 37,749,888 (block
boundary), 1,319,384 / 1,435,968 and 2,646,011 / 2,871,936 (trajectory) words,
worst 1.9e-6; ops
Blend 626,929 / 642,816 words, ChannelBlend 20,608,978 / 21,254,400 and
20,637,130 / 21,254,400, NBlend 125,932 / 129,600 (worst 1.2e-7); AddSQT,
Mirror, SQTtoLocal, LocaltoGlobal, GetBlend and PhaseBlend exact; ticks pose
33,104,981 / 37,324,368, local 42,521,518 / 49,765,824, global 32,021,828 /
49,765,824 words (worst 1.7e-6).

**The game evaluates the skater with the DEFERRED ACS (major finding).**
NewACS stores ACSParams word 13 in impl+100; non-zero selects command encoding
plus engines and jobs instead of the immediate paths. Word 13 at the NewACS
call sites (the 48-byte ACSParams copy read back to its stores):

| Caller | Word 13 |
| --- | --- |
| `Simulation::InitAnimation` `82858A30` (per-slot loop; word 14 = 1), `82858DBC`, `8285931C` | 1 deferred |
| `SkaterPresentation::InitAnimation` `8278811C`, `82788B48`; SkaterAnim face ACS `82B97B5C` | 1 deferred |
| pedestrians / vehicles / hands / faces `827BA240`, `827BA268`, `827BA6F8`, `827BAAA4`, `827BE0AC`, `827BE6B8`; `LivingWorld::AnimMan` `826B61E0` | 1 deferred |
| `CASCharacterAnimator::Init` `82533ED0`, `ViewerCharacterAnimator::Init` `82547D04`, `SceneCharacterAnim::Init` `8282E2FC` | 0 immediate |

So the immediate ACS is game code (character creator, viewer, cutscenes), but
the in-game skater runs deferred. `82858A30`'s PlaybackData keeps the ACS at
+44, the FetchSys at +48 and the hierarchy at +52 (`82858AA4..ABC`), the layout
EvalCurrAnim `82D18D58` reads from the object at Animatable+32; that the physics
skater's pose comes from this ACS is INFERRED from that chain. The deferred
encoders quantise the inputs:

- Clip times (Fetch `828CABA8..AC88`, decoded by FetchEngine::EnQueueCmd
  `828D7B14..7BF0`): q18 = floor(prev x 1456.35f) (`82174ED8`, fmuls then
  floor `82F4DE80`), prev' = q18 x `3A34002D` (0.000686648); not looping:
  d = time - prev' (|d| <= 0.000686648 -> 0), q11 = floor(d x 1023.5f)
  (`82174EDC`), time' = fma(q11, `3A801002`, prev'); looping: time' = floor(time
  x 1023.5) x `3A801002`. q18 has 18 bits, q11 11 bits (code reading: looping
  times >= 2.0 s would wrap).
- Blend and ChannelBlend weights (`828CB0E0..B110`, ChannelBlend `828CC4A0`):
  q13 = floor(w x 8191f) (`82174ED0`), w' = q13 x `39000400` (SQTProcessEngine
  `828D66B4..6708`; command type 0 Blend, 1 ChannelBlend). NBlend copies its
  float weights (XMemCpy at `828CB930`): not quantised.

Recorded 60 Hz times sit a few ulps above a frame; floor quantisation moves them
just below it, so the block-boundary rule above fires on different ticks in the
game: e.g. HARDFLIP_LOW_G at time 0.116667 (frame 7.00002 at 60 fps) holds frame
8 on the immediate path, while the game fetches at 0.11617 (frame 6.97) and
interpolates 6 -> 7.

Deferred run (`deferred-results-rust.txt`, Rust host arithmetic, all 86,399
recorded ticks, 21.5 G guest instructions in the deferred guest; jobs run: VBR
fetch `82D1E648` x 88,225, ACSsqtBlend `828D6A58` x 88,225, SQTtoLocal /
LocaltoGlobal jobs `828D61F8` / `828D6260` x 86,399, reuse-buffer `828D31D8` x
1,826; blend commands 312,186 Blend + 13,718 ChannelBlend):

| Comparison | Ticks equal | Words |
| --- | --- | --- |
| deferred TU3 vs C++ (recorded float times / weights) | 347 (local and global matrices) | global 15,220,718 / 49,765,824 exact, worst 1.63 |
| deferred TU3 vs immediate TU3 (same inputs) | 347 | same |
| deferred TU3 vs immediate TU3 fed the times / weights the deferred engines produced (watched at BatchFetch `82D20788` and `828D6708`) | 86,399 | every SQT and matrix word |
| deferred TU3 vs C++ fed the same quantised values | 86,399 | all but scale lane 3; global 49,765,824 / 49,765,824 |

So the C++ arithmetic is the game's on every tick, and the remaining game-parity
gap is entirely the deferred input quantisation (plus scale lane 3). The
deferred run under the VMX candidate was not run (stopped at wrap-up).

**Not run under TU3 code / not established:** EA::Jobs itself (the scheduler
is the stand-in above; job order is dependency-first and single-threaded);
EntryPoint names (`EntryPoint::SetName`) are omitted; the database lookups
(stubbed); which ACS feeds the physics skater (INFERRED); the deferred run
under the VMX candidate; the 11-bit wrap of looping times >= 2.0 s (code
reading only).

**C++ deferred encoding (DONE, VERIFIED).** `CommandEncoding::Deferred`
(`animation/playback` `deferred_command_inputs`, applied by `PoseEvaluator`
before each Clip / Blend / ChannelBlend) ports the encoders and decoders from
the listing, constants read from the TU3 image: previous q18 = floor(prev x
`44B60B33`) low 18 bits, prev' = q18 x `3A34002D`; looping (loops >= 1, word 4
bit 0) q11 = floor(time x `447FE000`) low 11 bits, time' = q11 x `3A801002`;
otherwise d = time - prev', zeroed unless |d| > `3A34002D` (zero at
`82165A10`), q11 = floor(d x `447FE000`) low 11 bits, time' = fmadds(q11,
`3A801002`, prev'); weights q13 = floor(w x `45FFF800`) low 13 bits, w' = q13 x
`39000400`; the engines read every field unsigned (`828D7B3C`, `828D7B70`,
`828D66B4`). The floor `82F4DE80` returns std::floor for every input (it
returns x unchanged above `1e18`, which is already integral). `SkaterAnimation`
defaults to Deferred (with VbrBlockBoundary and Tu3Generated, the game's
configuration; the deck viewer uses these defaults); the Reference-mode parity
replays request Immediate. The harness's deferred task now also runs the C++
Deferred evaluator on the recorded commands with nothing taken from TU3 and
compares its encoded times / weights with what BatchFetch and the blend jobs
received, and its pose / local / global words with the deferred TU3 result.
Full run (`research/private/anim-pose-tu3/encoding-full/`, Rust host
arithmetic, all 361 recordings): encoded clip times 825,186 / 825,186 exact,
encoded weights 325,904 / 325,904 exact, local and global matrices equal on
86,399 / 86,399 ticks (49,765,824 / 49,765,824 words each), pose words exact
apart from scale lane 3. The quick CTest subset (152 ticks) fails if any of
these differ. The TU3-configuration replay (`--tu3`) still runs all 361
scenarios without a diagnostic and still differs from the reference only in
`out.pose`.

**Open (C++).** (1) TU3's NBlend rejects weights outside [-1e-4, 1.0001] or
summing outside [0.9999, 1.0001] (ACS error bit 2, blend skipped); the C++ has
no such check. No recorded tick reaches it. (2) Scale lane 3 is optional: no op or matrix reads it, so only pose words
change; reproducing it (lane 0 on two-frame keys, 1.0 on one-frame keys,
carried through the ops) only matters if pose words must equal TU3 byte for
byte, and would break the reference-parity pose comparison unless it is gated
the same way.

CTest `anim_pose_tu3_interpreter` (registered in the root build when
`SKATE3_BUILD_ANIMATION` or `SKATE3_BUILD_PHYSICS_ATTRIB_TOOLS` is on, and in
`build-anim-pose-tu3`; skips with exit 0 without the private inputs) runs a
quick subset of fetch, ops, ticks and deferred under host arithmetic in about
7 s. It passes when every compared word is exact except SQT scale lane 3, no
TU3 scale lane 3 breaks the rule above, and the deferred path equals the
immediate TU3 path and the C++ evaluator on its quantised inputs. Full run:

```
skate3_anim_pose_tu3 research/private/tu3 research/private/anim-pose-tu3/pose-closure.asm   <stock asset root> research/private/anim-graph-parity research/private/anim-pose-tu3 [--policy rust|vmx|both] [--tasks ...]
```

## Status

- Scaffold and plan: this file, `animation/CMakeLists.txt`, shared `sqt.hpp`.
- **data** (`animation/data`): ABIN banks, VBR decoder, frames, metadata.
  Word-exact with the Rust decoder on all 3,324 clips of both banks
  (47,391,120 / 47,391,120 words; 9 named poses) and line-exact on the
  28,062-line metadata listing (`anim_data_rust_parity`). 36-bone hierarchy.
- **playback** (`animation/playback`): pose maths, attributes, clip clock,
  playback clip, phase blend, blend space, selection space, transitions,
  bind pose, channels, posture latch, PlayAnimation, the main-tree owner
  (`MotionAnimation`) and the pose command evaluator. Units pass.
- **host bridge** (`animation/host`): stock tree construction from metadata
  and a FrameSource over decoded frames. Parity scenario
  `tests/scenarios/trick_transitions.txt` (ride -> McCarroll kickflip with
  blend/sequence/transitionUnder -> phase-blend landing -> ProSkater selector
  -> blend space by channel blend -> selection space with frame matching ->
  mirrored blend -> start-time play with current-frame matching) is
  word-exact with the Rust reference in commands, poses and attributes on all
  205 ticks, with both key-sampling modes (`anim_playback_rust_parity_*`).
  The graph's 830 PlayAnimation names resolve to 412 clips, 372 phase blends,
  2 blend spaces, 25 selection spaces and 14 selectors; `B_NOCOMPLY_L_G` and
  `NB_LAND_JUMPOUT_BWD_TO_RUN_FWD` are authored but absent from the banks.
- **graph** (`animation/graph`): stategraph decoder (both stock graphs
  re-encode byte-exact), binding, compile bridge, TU3 controller runtime and a
  name-keyed operation registry. Bound structure equals Rust (MotionGraph
  2,088 states / 2,390 transitions / 8,305 operations; ActionGraph 234 / 128
  / 876), and a 1,200-tick stub-host simulation digest equals Rust for both
  graphs. ParseMask, ExpressionOperator, GetActivationMasked, GetActivation,
  GetNextState, the retained path and NumericCondition VERIFIED in the listing.
- **pose -> physical parts** (`tools/deck_viewer/anim_parts.hpp`): evaluated
  local pose + RIG_TPOSE -> hierarchy -> 24 parts (ProcessData 82BD8BB4..8CAC,
  physics frames from the TU3 transcription 82BD6E24). Word-exact with the Rust
  export S3POSE03 that currently feeds the skater drives: 144,768 / 144,768
  words over its 8 clips and 377 samples (Rust policy for that comparison).
- **input** (`animation/input`): pad/history/controller chain, every intent
  producer, PAT parser and gesture recogniser, gesture groups and trick
  mapping, CreateMG/filter/attach graph-intent helpers, turn conditioner,
  SetTurning, animation packet. Rust differential: 235,836 / 235,836 trace
  lines identical over 93 scenarios (17,277 ticks: every pattern of all 7
  stock PATs, named tricks with fakie/mirror/dark/late/fingerflip variants,
  grabs, manual, crouch, push, bail, off-board, 40 random walks); equals the
  existing research recogniser on 8 corpora (7,485 stock `skater.pat`
  recognitions, as GESTURES.md). `8259BF50`, `8259BA28`, `82BA07F0` VERIFIED.
  AG intents live exactly one tick (`82594310` clears the map).
- **ActionGraph host** (`animation/host/src/action`): all 8 behaviour and 23
  condition types, 876 / 876 stock operations supported. Rust differential
  (`anim_action_rust_parity`, private staged driver `tests/action_trace.rs`):
  65,099 / 65,099 trace lines identical over 38 scenarios (16,252 ticks; every
  one of 159 leaf states and 368 runtime behaviours visited). HasAGIntent,
  BoardAdjust, DisableDismount, DisablePushBrake (native asin), dismount /
  landing / locomotion leaves VERIFIED in the listing.
- **MotionGraph host** (`animation/host/src/motion`, `src/core`): every
  reference operation, condition and hook ported (8,234 / 8,305 stock
  operations recognised; the same 71 conditions the reference leaves
  unsupported). Families riding, air + character gesture, tricks + landing +
  native + intent filter + stock gameplay, grind + sliding + wipeout + shove,
  push + off-board each carry the reference's unit tests with exact expected
  values (`anim_motion_family_*`), stock-graph routing checks and a
  field-by-field settings check against the converted vault; synthetic sweeps
  of landing quality, intent filter, grab score selection, crouching, body
  tilt, pumping, riding fakie, bump, slope asin and length/dot match FNV
  digests from offline Rust harnesses (`research/private/anim-*-ref-stage`).
  The reference's own unimplemented producers stay explicit errors
  (ScoringHandPlants, SetHandPlantAnticLength, FootPlantAbsorb, the skitch
  nodes). `load_motion_settings` loads all 15 settings structs from db.big in
  the reference's order.
- **SkaterAnimation actor** (`animation/host/src/skater_animation.cpp`, port of
  `skater_animation.rs` + state.rs + output packet/reset/attributes): smoke run
  on the stock data (`anim_skater_animation_smoke`) rides `BTREE_RIDING` for
  600 ticks with no diagnostics; parity is the recorded replay (pending).
- Build: `cmake -S animation -B build-anim-all -DSKATE3_ANIM_MODULES="data;graph;playback;input;host"`;
  35 / 35 CTests pass (Release, /W4 /WX /fp:strict). In the root build the
  tree is added by `SKATE3_BUILD_ANIMATION` (on with the deck viewer).
- **Deck viewer** (`tools/deck_viewer/graph_skater.cpp`, README): the HOST
  clip sequencer is gone; XInput -> input module -> SkaterAnimation
  (Tu3Generated semantics, VBR sampling) -> AnimationPartMap -> skater
  drives; the pop comes from the graph's `PrepareJump` / `jump` attributes via
  `finalize_jump`, and the airborne board follows the animated board part.
  Scripted trick tour (heelflip, pop shuvits, varial kickflip, hardflip, 360
  flip, nollie, nollie kickflip, ollie + grab): 9 launches, 9 landings, 0
  graph diagnostics. Physical observations: 99 of 180 from the reference
  producer formulas on lab output, 81 labelled HOST stand-ins (table in the
  README); physics untouched.
- **Deck viewer integration** (2026-10-27): root option `SKATE3_BUILD_ANIMATION`
  (default = `SKATE3_BUILD_DECK_VIEWER`) adds `animation/` with all modules after
  the viewer's `skate3_assets`; `skate3_deck_viewer` links `skate3_anim_host`.
  `tools/deck_viewer/graph_skater.cpp` runs pad -> input module -> AG intents ->
  every `animation_phase.rs` observation from the completed lab tick (99 REF
  formula / 81 HOST stand-ins / 0 absent after the feedback ports; table in
  `tools/deck_viewer/README.md`) -> `SkaterAnimation::advance` (its defaults:
  Tu3Generated semantics, VBR sampling) -> `AnimationPartMap` -> skater drives;
  packet attributes -> `finalize_jump` -> 82D93618 pop; the angular-only hook
  follows the animated board part from PrepareJump through the air. The old
  HOST clip sequencer / OllieRunner path is removed; missing data falls back to
  the bind pose. Headless scripted runs (`--script-input`) on University: push,
  crouch + ollie and kickflip, and a nine-trick tour (heelflip, pop / FS pop
  shuvit, varial kickflip, hardflip, 360 flip, nollie, nollie kickflip, ollie +
  BS grab) all enter their stock trick states, pop, land and return to
  `BTREE_RIDING` with 0 graph diagnostics; the physical deck rolls through a full
  kickflip (up.y 1 -> -0.99 -> 1, forward axis horizontal). Root CTest 77/77
  (adds the animation tests and `anim_parts_s3pose03`). Open: turn conditioner,
  pumping, ground acceleration, reckoning, KnownAir and off-board/grind owners are
  HOST stand-ins; push forces and root/IK owners are not applied by the lab.
