# Wispp's Skate 3 animation fixes (Skate 2 Rust port 0.3.0 .. 0.3.3) vs the C++ port

Session: Claude side session, branch `wispp-anim-fixes` (worktree `..\skate3-wisppanim`, off main 73e3cff), 2026-11-08.
User: "we need to repull rust build and look at the animation fixes that wispp has added to the skate 3 physics
specifically around animations, the bug was originally discovered because mongo pushing wasnt "looking" right compared
to everything else".

## References pulled

- `skate 2 rust rewrite` (origin skate6743/skate2-rust-port): `git pull --ff-only` 07a42a8 (0.3.0, 2026-11-05) ->
  c7f9fb2 (0.3.3, 2026-11-08), 7 commits. All commits are authored `skate6743` with version-only messages; Wispp's work
  is identified by the changelog and `docs/skate-3-physics/05-what-we-fixed.md`. Skate 3 mode:
  `crates/skate2-core/src/physics/modes/skate3/` on the vendored engine.
- `skate 3 recomp` (origin SK8-ENGINE/skate-3-rust-engine): has 28 local modified files (not ours, left alone), so it was
  only fetched: origin/main is still 2e16697 (2026-10-09), nothing new.

The 0.3.3 changelog: "Fixed an animation related issue causing parity mistakes on Skate 3 Physics, this made mongo
pushes, etc. feel off previously".

## The fixes (Skate 3 mode, 07a42a8..c7f9fb2)

| # | Fix (Rust) | What it fixes | TU3 addresses (Rust docs) | C++ port before this branch | Here |
|---|---|---|---|---|---|
| 1 | `animation_pose.rs` `sample_clip` / `sample_bone` use `sample_key_vbr` (was plain `sample_key`) | Every stock clip is VBR-compressed in 8-frame blocks; for a frame pair across a block (8k+7, 8k+8) TU3 decodes the second key for both, so the pose holds frame 8k+8. Once per block the trajectory moves two frames in one tick and none in the next; the push target (\|trajectory delta\| / dt, 82BDABD8) spikes on that tick. The mongo contact clip R_PUSHLSP_HSTR_MONGO_0_CYC1 (9 frames) puts the spike on its last contact tick, which Easy's 1.5 m/s per-tick limit lets through: Rust's first mongo push from rest was 3.72 m/s instead of TU3's 4.87 | Vector_ExtractPackedNVBR 82D1E0C0..E0, DecompressTwoConsecFrames 82E89BD0..BF4 | ALREADY PRESENT: `animation/playback/src/pose_math.cpp` `sample_key_vbr`, `KeySampling::VbrBlockBoundary` (default of `PoseEvaluator` and `SkaterAnimation`; the deck viewer's `graph_skater.cpp` uses the default). Verified earlier against the TU3 listing (research/ANIMATION_GRAPH.md) | nothing to port |
| 2 | `animation_pose.rs` `fetch_times` before sampling | AnimCommandSystem::Fetch packs the clip times (previous floored to 1/1456.35 s in 18 bits; current as the floored step from it in 1/1023.5 s, 11 bits, fma-rebuilt, or on its own after a loop; a step <= one previous unit packs as zero). Whole-frame times therefore sample just under the frame and miss the block pair at an exact boundary. Rust also fixed a caveman launch (8.3 m/s -> 6.55, TU3 6.57) with it | Fetch 828CAA00, FetchEngine::EnQueueCmd 828D7B34, reciprocals 83035308 / 8303530C | ALREADY PRESENT: `pose_evaluator.cpp` `deferred_command_inputs` (`CommandEncoding::Deferred`, the `SkaterAnimation` default), same constants, the trajectory's previous sample uses the encoded previous time. VERIFIED earlier: the TU3 deferred pipeline under the listing interpreter equals it on 86,399 ticks (`pose_evaluator.hpp`) | nothing to port |
| 3 | `settings.rs` `force_point_y_offset`: physicsdeck **"debug"** DeckForceYOffset, 0 when absent | Pushes lifted the board's rear and rocked it (most on Easy, where a push adds up to 1.5 m/s a tick); the rear wheels slid, each push lost speed and the board yawed slightly. Every queued board force acted 5 cm above the deck's centre of mass | Skateboard ctor binds +0x554 to FindCollection(physicsdeck, "debug") 82C010DC..82C01178 (key 550740B00AA8D4AC); ApplyForces 82C03718 reads DeckForceYOffset there 82C0373C..82C03778, Attrib default 830D0850 (0) when missing | MISSING: `tools/deck_viewer/ground_riding.hpp` read physicsdeck/**default** DeckForceYOffset = 0.05 (3D4CCCCD) and `DeckLab::apply_deck_forces` added it to every force point | PORTED (below) |
| 4 | `SKATE2_TRACE_SKATE3_CLIP`, `SKATE2_DIAGNOSTIC_VBR_PAIR` env vars | diagnostics only | | n/a | not ported (our `KeySampling::Decoded` / `CommandEncoding::Immediate` already give the A/B) |

Rust open item (not fixed upstream either): the second stroke's push cycle (started by a sequence transition from CYC2's
leftover time) begins about half a tick after TU3's, so its last contact tick misses TU3's 8.97 m/s target (Easy strokes
TU3 4.87 / 8.455, Rust 0.3.3 4.70 / 7.74).

### Not animation (listed for completeness, not ported here)

Skitching (PhysState 104, its board forces / hand IK / deck offset / grab messages, MotionGraph skitching behaviours and
conditions, vehicle splines in the grab query), Pushing's per-tick grab upkeep (re-check, re-grab, emergency exit), online
self-collision culling and the 80-contact online cap, cars stopping for a skater ahead, the challenge water reset waiting
for the wipeout, and the "Online Speed" toggle (main already has TU3's 62 / 60, research/ONLINE_SPEED.md). None of them
touch skater animation sampling or pushing; they are separate features for their own sessions.

## Fix 3 cross-check against TU3 (RECOVERED)

- `research/private/tu3/feature_dis.py 82C010DC 82C0117C`: r4 = 0x550740B0_0AA8D4AC (rldimi 82C01154), class key in r3
  (82C0115C), `bl 82B69B08` (FindCollection) then `addi r3,r31,1364; bl 82B6CC78` stores the handle at +0x554.
- `feature_dis.py 82C03718 82C03800`: `lwz r3,1364(r3)` (82C0373C); null -> `lis -31987; addi 2128` = 830D0850
  (82C03774..78); else GetData `82B72420` with field key DE53599E_9C53FA4A, null -> 830D0850; `lfs f0,0(r11)` into the Y
  lane of the offset vector (stfs 84(r1)); `vaddfp128 v62,v63,v61` (82C037EC) adds it to each force point.
- `tu3-mapped.bin` word at 830D0850 = 0x00000000.
- Stock collections listing (`research/private/anim-collections/collections.tsv`): physicsdeck/default has
  DeckForceYOffset 3D4CCCCD (0.05); physicsdeck/debug has 3 fields (Hash_59D5044A7283FEB7, Hash_93D84377C4DA2D5B,
  Hash_BEE65FCE9C7183ED), no parent, no DeckForceYOffset -> TU3 applies 0.0.
- INFERRED (from the Rust docs, not re-hashed here): field key DE53599E9C53FA4A is DeckForceYOffset's.

The port: `ground_riding.hpp` `Settings::deck_force_y_offset` walks physicsdeck/"debug" and its parent chain and returns
0.0 when the collection or field is missing (as 82C03774), so an authored debug value would still be honoured.

## Why mongo pushes looked wrong in the C++ port

Fixes 1 and 2 were already in the C++ animation path, so the push target the board receives (TU3 82BDABD8: |trajectory
delta| / dt) already carried TU3's block-pair spike. What made pushes look wrong was fix 3: the push force (tag 3, queued
on the deck and applied by the 82C03718 port in `DeckLab::apply_deck_forces`) acted 5 cm above the deck's centre of mass,
so every push tick pitched the board, the deck bounced and the tail came down skidding (speed dip after each stroke).
Measured below, regular and mongo pushes bounced by the same amount in our port; Wispp's note ties it to Easy (up to 1.5
m/s per push tick), and the mongo contact clip ends on its block-pair spike (7.8 m/s target on the 8th contact tick), so
the jolt lands at the very end of the stroke. INFERRED: that is why it read worst on mongo pushes; the measurement shows
the defect on both, and the fix removes it on both.

### Measured (hidden, Easy, University, `--advance-ticks 60`, fresh profile copy; same binary, before = `--host-deck-force-offset`)

Scripts (session scratchpad): `push_hold.txt` = `0 hold A 150` (RightPush -> MotionGraph Push.PushStart.Right ->
B_MONGO_PUSH_INTO / CYC1 / CYC2, clips R_PUSHLSP_HSTR_MONGO_0_*), `push_hold_x.txt` = `0 hold X 150` (LeftPush ->
Push.PushStart.Left -> B_PUSH_INTO / CYC1 / CYC2, clips R_PUSH?SP_HSTR_RIGHT_0_*). Traces: `--anim-trace` (TRACE push
target, deck vy, speed), `SKATE3_TRACE_CLIP=PUSH` (sampled clip positions and frame pairs).

| | mongo before | mongo after | regular before | regular after | TU3 (Wispp, mongo from rest) |
|---|---|---|---|---|---|
| max deck vertical speed while pushing | 0.194 m/s | 0.018 m/s | 0.195 m/s | 0.014 m/s | (Rust before its fix: 7 cm/s and 0.17 rad/s pitch rate) |
| stroke 1 end speed / dip after it | 4.823 / -0.108 | 4.766 / 0.000 | 4.749 / -0.097 | 4.735 / -0.001 | 4.87 |
| stroke 2 end speed / dip after it | 8.481 / -0.116 | 8.449 / -0.008 | 8.473 / -0.089 | 7.974 / -0.002 | 8.455 |

- Before, every stroke bounced the deck (vy +0.12 during contact, -0.19 after) and lost ~0.1 m/s as the tail landed;
  after, the deck stays flat (vy within ~0.003 m/s through the strokes) and holds its speed. Mongo stroke 2 now ends at
  8.449 m/s, TU3 8.455 (the Rust port's open item, 7.74, does not occur here).
- Mongo push targets per contact tick (identical in both builds: animation unchanged): 0.041, 0.371, 1.058, 1.938,
  2.889, 3.389, 3.031, 7.802 (CYC1 position 7.118, pair 7,8 = VBR hold), 0.254; TU3 per Wispp 0.056, 0.389, 1.084,
  2.117, 3.202, 3.488, 2.758, 7.300. Same shape and spike tick; ours run ~0.95 frame / tick from position 0.528.
- Regular stroke 2 (7.974 vs 8.473) is not a cap: a 0.009 m/s speed difference before the stroke moves the
  speed-dependent playback so the low-speed CYC1 clip samples at 8.0129 (pair 8,9) instead of 7.9955 (pair 7,8, VBR
  hold), and the 5th contact target is 8.001 instead of 8.615. Same TU3 block-pair rule, different side of the boundary.

Frames (hidden `--record`, 960x540, same script; ignored `private/wispp-anim/`): `mongo_push_before_after.mp4`
(left / top = before, right = after, lower half a 3x crop on the board), `mongo_push_contact_sheet.png` (frames 34..48,
every second: top row before, bottom row after). Before, the board pitches nose-up with the rear wheels off the ground
on the push ticks; after, it stays flat on four wheels.

### Open (not resolved here)

- INFERRED: the ApplyForces field key DE53599E9C53FA4A = DeckForceYOffset (from the Rust docs; not re-hashed).
- The CYC1 contact phase / rate question that was listed here is resolved below: the port matches TU3, the measurement
  above pushed before the skater's crouch had recovered from the spawn landing.

## CYC1 contact phase and rate (branch `push-phase`, resolved: the port matches TU3)

Question (from the measurements above): our first CYC1 contact tick sampled R_PUSHLSP_HSTR_MONGO_0_CYC1 at 0.528 frames
and stepped ~0.947 frames / tick, and our push targets on contact ticks 1-5 were 5-10% below Wispp's TU3 numbers.

**Answer: the push path is correct. The difference came from the test setup.** The deck viewer drops the skater at the
spawn: it lands at tick 24 and the MotionGraph stays in Land.Normal.Straight (BLEND_LAND) until tick 73 when left alone.
With `--advance-ticks 60` the push starts at tick 60, inside that landing, so the push's Crouching starts from the landing
pose's crouch (below). Held A from a settled stance (`--advance-ticks 600`, same binary, no code change) gives TU3's
numbers to the last printed digit:

| contact tick | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | stroke 1 / 2 end |
|---|---|---|---|---|---|---|---|---|---|
| TU3 (Wispp, mongo held from rest) | 0.056 | 0.389 | 1.084 | 2.117 | 3.202 | 3.488 | 2.758 | 7.300 | 4.87 / 8.455 |
| port, settled (`--advance-ticks 600`) | 0.0558 | 0.3893 | 1.0841 | 2.1173 | 3.2017 | 3.4884 | 2.7575 | 7.2996 | 4.894 / 8.456 |
| port, push started inside the spawn landing (`--advance-ticks 60`) | 0.0407 | 0.3707 | 1.0581 | 1.9377 | 2.8894 | 3.3888 | 3.0306 | 7.8020 | 4.766 / 8.449 |

Settled, CYC1 starts at 0.586 frames and steps 0.983 frames / tick (8 frames in 0.1357 s blended length). The traced
CYC1 positions are after the deferred command packing (1/1023.5 s steps), so a per-tick step read from them is quantized
(the earlier "0.947" is such a reading; the 60-tick run's true rate rises from 0.932 to 0.950 over the contact).

### Mechanism (RECOVERED from the stock trees and the TU3 listing)

- Every push tree blends a standing and a crouched clip on DISTTOCOG (scratch dump of the stock bank metadata, not
  committed): `B_MONGO_PUSH_CYC1` = PhaseBlend VEL_E -> PhaseBlend HSTR_VEL_B / LSTR_VEL_B -> PhaseBlend ANGLE ->
  PhaseBlend DISTTOCOG over `R_CRPUSHLSP_HSTR_MONGO_0_CYC1` (13 frames, 0.2 s, DISTTOCOG attribute 0.572022) and
  `R_PUSHLSP_HSTR_MONGO_0_CYC1` (9 frames, 0.1333 s, 0.964177), all 60 fps. `B_MONGO_PUSH_INTO` has the same layout
  (LSP_HSTR INTO 33 frames for both the crouched and the standing clip).
- A PhaseBlend plays its children phase-locked over the weighted length (Andale PhaseBlend 82D24C40..82D25808;
  `playback_tree.cpp` `PhaseBlend::update_length` / `advance`). So the DISTTOCOG weight sets the CYC1 playback rate: a
  standing clip at weight w toward the crouched one advances 8 / (60 (0.1333 + 0.0667 w)) frames per tick.
- DISTTOCOG comes from the MotionGraph Crouching behaviour. Begin 82BB8818 sets the fraction from the animation height
  (82BB8914..8940: 1 - unit((Physical72 - min 1852) / (crouching_max_height(Physical164) - min))); Update 82BB7DA0 clamps
  fraction + delta (82BB85E4..8600), applies the deck-angle floor (settings 1776 x Physical532, 82BB8624..863C) and
  publishes min + (maxh(speed) - min) x unit(1 - settings 1856 x fraction) through vcall +80 (82BB8660..86D0).
  anim_motion/crouching: crouching_min_height 0.59, crouch_max_ratio 1, crouching_max_height 0.95 up to 11 m/s. A fully
  standing skater publishes 0.95, which is below the standing clip's 0.964, so even TU3 blends 3.6% of the crouched clip
  (0.983 frames / tick, the staged Rust recordings' 0.981 at low speed).
- Crouching runs in OnGround.RidingIdle and Begins whenever that state is entered, from the animation height at that
  moment. `SKATE3_TRACE_CROUCH=1`, hold A, same binary:
  - `--advance-ticks 60`: the push enters RidingIdle at tick 60 straight from the landing, Begin reads Physical72 0.799
    (fraction 0.420). The update lowers it by at most crouch_max_delta_delta 0.02 a tick: fraction 0.400 at tick 60,
    0.215 at 75, 0.119 at the first contact tick 91 (DISTTOCOG 0.9073, 14.5% crouched clip, 0.932 frames / tick), 0.088
    at the last (0.9184), 0.040 at 120, 0.003 at 200.
  - `--advance-ticks 600`: RidingIdle is entered at tick 73 when the landing ends, Begin reads 0.909 (fraction 0.110);
    0.019 at tick 120, 0.0009 at 200, 2e-5 at 300, 0 from about tick 400. The push at 600 runs at DISTTOCOG 0.950000.
- The push behaviours (`push.cpp`: InitPush 82BAD5B8, ComputeFirstPushStrength 82BAD6E8 / 82BAD7A8,
  ComputeTargetCoefsFromSpeedAndStrength 82BAD260, SetPushCoefs 82BACEF0 / 82BACF50, PushCycle 82BADCD0 / 82BADE38) only
  choose the speed / strength children and the INTO length. Their output, with the settled crouch, reproduces all eight
  TU3 contact targets, which depend on both the CYC1 start phase and its rate (the 8th is the VBR block-pair spike), so
  they were not changed and not re-read line by line here.
- Crouching update cross-check (listing read of 82BB7DA0..82BB86CC against `core/crouching.cpp` `State::update`, a
  Sonnet subagent, nothing run): every term matches, including the restoring curve at 1 - fraction (7EA0..7ED0), the
  damped absorbed velocity and sign flip (7F30..7F74), the ground / board combine (7F78..7FF8), the pump branch and idle
  literal 820849C8 (8498..852C), the pump_maxspeed clamp (852C..8560) and the delta_fraction clamp (8564..85DC). Literals
  read from the image: 1.0 8231A844, -1.0 8216DEE0, 0.0 82165A10, deadband 0.005 82099920, idle test 0.5 8209975C,
  manual floor 0.4 82181B90. Only differences: a NaN-only auto-pump reset branch (8240 `ble`), and the intent-map keys
  (angle, magnitude, crouch, hard turn, manual) are matched by order, not by name. So the recovery after a landing is
  TU3's for the same physical inputs (Physical 84 / 164 / 516 / 520 / 528 / 532, still HOST-produced by the port).

### Consequences

- No code change to the push or animation path. Added the `SKATE3_TRACE_CROUCH` diagnostic (riding.cpp
  `execute_crouching`, stdout only, no effect on the result).
- Measure pushes from rest after a settle (`--advance-ticks 400` or more; 600 used here), not 60 ticks after the spawn.
- The regression scripts start at tick 0 or 60, inside the spawn landing, so their first push runs with a part-crouched
  skater (Crouching begun from the landing pose). With the Crouching update matching TU3, that is what TU3 would do for a
  push during a landing, but it is not a "push from rest". Re-timing them to a longer settle would change every script and
  is a separate task. Open: whether TU3's landing lasts as long (Land.Normal.Straight 24..73 here) was not checked.
- Regression (37 scripts, hidden, Easy, University, `--advance-ticks 60` where the script asks; one viewer at a time):
  build-pushphase (this branch) vs build-wisppanim (a65463b): all exit 0, `graph_diagnostics=0`, 37 / 37 identical over
  every tick-bearing line, SCRIPT_DONE and the summaries after it. Excluded from the comparison: the wall-clock lines
  (`... ms`) and `CAMERA_CHECK`, which is printed after the presented frames and follows real frame time (it differs
  between any two runs). Expected: the only code change is the env-gated trace.

### Regression (37 scripts in `tools/deck_viewer/scripts`, hidden, Easy, University, `--advance-ticks 60` where asked)

- New binary with `--host-deck-force-offset` vs main's binary (build-playtestux, md5 bf528ab60ebe, = main 69dfc2c code):
  37 / 37 identical (tick-bearing lines and SCRIPT_DONE). So every change below comes from the force point alone.
- Fix vs main: all exit 0, 0 graph diagnostics, no NaN / exception / ERROR. Every log diverges at its first push contact
  tick (every script pushes). 27 keep their outcome (launches, landings, final state and tree); fakie_roll is identical.
- 10 change outcome, all path / timing: the skater keeps more speed after a push (no rear-wheel skid), so a fixed-tick
  script reaches the bump on the University route (MotionGraph RidingIdle.Bumped, B_BUMP, which blocks pops) at a
  different tick or not at all:
  footplant (bump skipped, so the scripted ollie, FS grab and FootPlant now happen), grind_ledge / grind_rolloff /
  offboard_grind_runout (bump skipped, one extra ollie; no grind in either build, offboard part identical),
  wipeout_bad_landing (bump skipped, ollie and a 5-0 now happen; no wipeout in either build), handplant (grind still
  entered, 5-0 instead of 50-50 at 3.26 vs 3.13 m/s), ride_ollie_kickflip / pop_strength / wallride (the bump now falls
  on a scripted pop and blocks it; no wall ride in either build), surface_grass (one push onto grass; the board stays
  on its wheels, so grass drag acts throughout: 0.94 vs 1.98 m/s at the end).
- These scripts were authored against the old dynamics and fixed ticks; several (wallride, wipeout_bad_landing,
  grind_*) no longer exercise their feature in either build. Re-timing them is a separate task.
