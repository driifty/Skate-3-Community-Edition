# Skate 3 physics from the Skate 2 port (branch `skate3-phys`, 2026-11-05)

User request: "the skate 2 port has now got a complete implementation of the skate 3 physics animation and trick scores
assume our implementation is incorrect ... the docs for the skate 3 physics should also include ida offsets too so check
against them if not sure", plus mid-task: "the like offboard to onboard needs changing too, ours is very very buggy".

Branch `skate3-phys` (worktree `..\skate3-phys`, based on main c7cec44). Build: `skate 3 cpp\build-skate3-phys` (fresh cmake
dir, Release), launcher `skate 3 cpp\build-skate3-phys\run.bat`. Labels: RECOVERED (read in TU3 code with my own IDA copy
`research/private/tu3/symbols/sk83_tu3-s3phys.i64` or the ReXGlue listing), INFERRED, HOST (port glue, no TU3 counterpart).
TU3 identity warning unchanged: the base-XEX/TU3 identity/signature question in HANDOFF still stands.

## 1. What the Skate 2 port's Skate 3 physics is

- Skate 2 Rust port 0.3.0 (`skate 2 rust rewrite`, commit 54a89fa). Its Skate 3 physics is
  `crates/skate2-core/src/physics/modes/skate3/` (physics 38k lines, graph_host 14k) on top of the vendored engine
  `vendor/skate3-engine/crates/{skate-core,skate-data,skate-dynamics}`.
- `SOURCE-SNAPSHOT.json` / `SOURCE_PORT.json` / `UPSTREAM-SYNC.json`: both are captures of the SK8-ENGINE
  `skate-3-rust-engine` (base 60efdef, synced to upstream 2e16697) with local changes. That upstream is exactly our read-only
  `skate 3 recomp` checkout (HEAD 2e16697), which is what our C++ reference ports (`skate3::viewer::reference::*`,
  `*_vs_rust.cpp`, `research/private/*-ref-stage`, built 2026-10-27/28) were taken from.
- So "S2's Skate 3 physics" = R (upstream) + the friend's fixes. The work split in two:
  1. the friend's fixes = the S2-vs-R delta (format-insensitive statement diff, `research/skate3_phys/treediff2.py`;
     file lists `research/skate3_phys/files_*.txt`): skate-game physics 173 files / ~2.8k statements, skate-core 194 files
     (~2.3k, of which menus/camera ~430), graph_host 34 files (~330), skate-dynamics 5 files (format only);
  2. places where our own C++ integration departs from that code (the mount wiring, section 5).
- The TU3 addresses are in the S2 source comments (its `docs/evidence/*.md` are Skate 2 sk82 evidence, not TU3).
- License: S2 0.3.0 and the Skate 3 Rust Engine are GPL-3.0-only. Our repository has no license file and already ports that
  engine (bit-exact reference ports). The new ports below are more of the same; attribution is in
  `docs/licenses/SKATE3_RUST_ENGINE_ATTRIBUTION.md`. Licensing the repository is the user's decision.

Per-subsystem evidence (subagent reports, read-only research, written against the base c7cec44; where they say "not ported"
the status column below is current): `research/skate3_phys/A_onboard.md` (on-board game physics), `B_offboard.md`
(off-board), `C_core.md` (engine core + dynamics), `D_anim_scoring.md` (animation graph, gestures, scoring), `E_mount.md`
(off-board -> on-board wiring).

## 2. What changed (all in this branch)

| id | subsystem | change | TU3 evidence | label | files |
|----|-----------|--------|--------------|-------|-------|
| P1 | input (riding listener) | emit `NoInput` (after every producer), `ExitGrind` (raw rising edge of push L/R or brake, no actor gate) and `AutoPumpAngle` / `AutoPumpMag` (left stick, unless the automatic push owns it) | Fill 825999F0 decompiled: ExitGrindIntent / AutoPumpAngle+Mag / NoInputIntent emitted under exactly those conditions (8259A214..A2C8, 8259A510..A53C, 8259A6C0..A75C, emitted 8259AAA4 / AD94 / ADC8) | RECOVERED | `animation/input/src/intentions.cpp`, `listener.cpp`, `intentions.hpp` |
| P2 | input (pad) | the whole pad line goes through PlayerInputData Pack/Unpack: buttons 0/1, triggers trunc(x*255)/255, sticks trunc((pos-neg)*127)*(1/127); the gesture-only 1/127 workaround (HANDOFF 44 FIX 3, "code site not found") is replaced by it | Pack 828E1F98 / Unpack 828E2260 decompiled (127.0 / 255.0 multiplies, int truncation, Unpack 0.007874016 / 0.003921569); the earlier gesture_rx/ry measurements are this round trip | RECOVERED | `animation/input/src/controller.cpp` (`player_input_round_trip`), `listener.cpp` (`PadInput::tick`), `gesture.cpp` |
| P3 | foot IK | support failure tests the most vertical toe contact normal Y > 0.7 (SkeletonCollision+1152, kept through 702), not the hips' world Y (a height in metres, so it was always "failed": TellAnimDontPushOrBrake / SkateboardDontPush whenever that branch ran) | 82BEFC80: `vspltw` lane 1 of `mDataIn.mMostVerticalToeContactNormal`, `vcmpgtfp` vs 0.7 | RECOVERED | `tools/deck_viewer/foot_ik.hpp`, `main.cpp` |
| P4 | air trajectory | a predictor batch completes on a later tick than its launch (`begin_tick`; the Rust-reference test path keeps same-call completion) | TrajectorySelector::Update 82D68800 waits on `mPhysicsPredictorQuery` `mIsReady` / `mFutureResult` | RECOVERED (structure) | `air_trajectory.hpp/.cpp`, `main.cpp` (4 call sites) |
| P5 | skater world contacts | REVERTED (see K5), then RESTORED 2026-11-08 on `offboard-gestures` (K5'): assembly AND per-part group against the world; both TU3 run-mount replays still land | - | - | `src/deck_lab.cpp` |
| P6 | shove | the shove channel uses its attributes (`use_attributes = !anticipation`) so the clip's Shoving (Processed2484 bit 19) reaches physics | S2 infers it from 82BBCDF0's stack; not re-checked | INFERRED | `animation/host/src/motion/hand.cpp` |
| P7 | off-board marker / location return | S2's manual target: kept through 702 and the reset ticks, cleared once the target family is published; while set it is the graph's off-board byte (State75: graph, gestures, stick remap); at BipedGround Enter after an off-board return: Processed608 = 0, the COM seeded from the standing hips drive frame, the animated velocity zeroed and the physical skater reset to the standing pose before the first Biped update | S2's own PC host fix (no TU3 address). TU3 recording tu3-20261031-143423 rows 1123..1126: 702, 100 x2, 500 with a settled ~0 Processed608 and no wipeout | HOST (TU3-consistent) | `main.cpp`, `offboard_owner.hpp`, `graph_skater.cpp/.hpp` |
| P8 | tests | input unit tests expect the raw-edge ExitGrind; `anim_input_rust_parity` runs with the round trip off and filters the four TU3-only intents (the reference has neither); `foot_ik_vs_rust` feeds the reference's operand | - | - | `animation/input/tests/*`, `foot_ik_vs_rust.cpp` |

## 3. Disagreements settled against S2 (ours kept)

| id | S2 change | why ours stays | evidence |
|----|-----------|----------------|----------|
| K1 | landing quality (CalcLandingQuality 82DE61D0 output) retained between landings, reset only on teleport | its only writes are `PhysOut_Animation` +80..+96 / +163 (Sketchyness*), and `Update5_ProcessOutput` 82DB6EC0 calls the PhysOut default reset 82DE53F0 unconditionally every tick, which memcpy's the 176-byte `PhysOut_Animation` block (PhysOut+56) from defaults. R (reset every tick) = TU3 | RECOVERED (struct layouts from the IDA copy) |
| K2 | grab interactable accepts a ray hit at fraction 0 | S2's own comment calls it a "PC prop-menu repair"; R / ours / TU3 require fraction != 0 | S2 source |
| K3 | no animation transition-node pool (4 nodes / 3 blends) | ours has it from TU3 (HANDOFF 44 FIX 1, 82D181D0 / 82D186F8) and it is what makes the TU3 nate pop reproduce | HANDOFF 44 |
| K4 | puddle drag / grip / wipeout 12, shove probe, world proxies, streamed-world plumbing, prepared triangles | Skate 2 host features (weather, props, world streaming) | S2 source |
| K5 | per-part world culling (skeleton_colliders.rs retain_world_volumes: each part's group vs the world, citing 8277BD40..BD7C) | the listing does test a group at +212 of each entry of a per-volume list, but with the per-part groups our controller has after a mount (legs 17 / torso 18 through the post-mount KnownAir) the TU3 run-mount replay tu3-20261031-182128 row 8639 bails on its landing (201 -> 300, request 2: the board hangs ~0.45 m up instead of dropping to the ground); with the assembly group (ours) it follows TU3 tick for tick (section 5). Open: whether TU3 resets the per-part groups at the mount, in which case S2's cull plus that reset would both be right | TU3 recordings |

## 4. Checked, not ported (reason)

| id | item | reason / what would settle it |
|----|------|-------------------------------|
| N1 | S2 respawn `occupants()` = TestForLWRespawnContraints 82BFB928 (pedestrian / vehicle radii Hash_E64C980EE2114070 / Hash_59E1F2B3CDC4E658) | needs the living world's actor positions plumbed into `respawn.hpp` (`occupants` still returns true); worth doing with the living-world work |
| N2 | S2 respawn stance restore (`restore_foot_forward`, flip of an on-board checkpoint when mirrored, biped `flip_heading`) | no TU3 address on the change and no recording of a stance-mismatched bail; check a TU3 bail in switch with a regular-stance checkpoint first |
| N3 | collision-plane override from Processed880 / 896 under Processed2480 bit 0 (S2) / bit 1 (R), off-board | our animation side does not produce AnimOut 10880 / Processed880 yet (always 0), so either bit would put the plane at the origin; port with the 880 producer |
| N4 | OB_* attribute kinds: ours dispatches only kind 0 (`graph_skater.cpp` attribute block), S2's process_attributes dispatches every kind != 3 | R's attribute dispatcher is structured differently; needs a TU3 check of the attribute dispatch before changing a pipeline every graph flag goes through |
| N5 | board-vs-own-skater contact filter location (S2 `owned_attached`, 82768418, vs ours inside BoardGround 82C07F30..7F4C) and BoardGround `update_with_groups` (collision_flags bits 27..30) | different mechanism, same effect for normal riding; S2's host never calls `update_with_groups` |
| N6 | OffBoardPushing 502 / MovingObject / object intentions (8259C4B0) / skitching 104 kernel | prop pushing and skitching are not in this build (teammate 29d6cc5 has its own pushing port) |
| N7 | PhysicsAir Update `UpdateAirCollision` 82D91660 re-requests | HANDOFF 45 notes them as minor; unchanged |
| N8 | landing-tick root / reckoning order (E2: the ground reckoning should run after the selection, 82D8C8F0, so a landing tick can re-derive the root) | HANDOFF 44 "OPEN (landing half)"; a structural move of the reckoning in main.cpp, not attempted here |

Subsystems where S2 = R = ours (nothing to do; detail in the appendix reports): contact solver, contacts, joints/drives,
skeleton_body construction/runtime/drive dynamics/collision feedback, grind contact/forces, wipeout_state, crouching,
playback / phase_blend / channel playback, filtered state, board possession / retrieval / hold / LetGo / hand-back,
ground sync, grab scene, biped air / air launch / landing state, surface frame, slide, movement, footplant (refactored,
behaviour-identical), ground jump (S2 dropped the hippy branch; ours is the listing transcription without it), WipeoutControlX
sign and State83 camera remap (already as S2), skate-dynamics (format only), gesture recogniser (identical; S2 has no 1/127
step of its own because P2 covers it).

## 5. Off-board -> on-board (user: "very very buggy")

Findings (`research/skate3_phys/E_mount.md`):
- The Enter / Exit / SetPhysicsState / selection wiring of the standing mount, air mount, landing on the deck and the hand-back
  is a faithful port; the standing-mount state sequence equals TU3 tick for tick (TU3 143423 rows 349..362 vs
  offboard_drop_pickup 419..432, including the 100 / 103 flapping, which TU3 does too).
- Proven bug, fixed (P7): an off-board marker / location return went 702 -> 100 -> 500 -> 300 on its 3rd tick (pose error,
  request 18). The same route is used by the bail respawn off board, Challenge Map locations and district arrival.
- Coverage gap: every mount script mounts at rest (<= 1.9 m/s). 11 of the 20 `500 -> 200` mounts in the TU3 recordings are
  RUN mounts (COM 6.7..9.8 m/s, board pulled in at 9..22 m/s).
- RUN MOUNTS vs TU3 (follow-up, user: "Yes, do run-mounts"). The two TU3 run-mounts that start from an off-board Go To Marker
  (so the port can reproduce the start) were cut with `cut_replay.py` (`research/skate3_phys/runmount_182128_8434.txt` and `_2300.txt`; the cut
  must include the whole LB + D-pad-up hold: the marker needs 0.2 s, 13 ticks, under 100 m, as in TU3):
  - tu3-20261031-182128 rows 8434..8720 (`--spawn 331.040,70.842,-385.950 --spawn-yaw 142.00 --marker-preset
    306.8,74.55,-435.662,23.92`): Go To Marker, 185 ticks of running (A), Y retrieves the board, mount at COM 9.6 m/s.
    TU3: 500 x185, 200, 201 x22, 100 x24, 103 x6, 201 x17, 501. Port: 500 x186, 200, 201 x23, 100 x23, 103 x6, 201 x17, 501.
    Speeds: mount 8.7 / landing 10.1 / riding 9.7 m/s (TU3 10.8 on its 200 tick, 8.6 mid-air, 9.3 at the landing, 9.6).
  - tu3-20261031-182128 rows 2300..2990 (`--spawn 184.593,67.684,-380.492 --spawn-yaw -55.48`, same marker): 599 ticks off
    board. TU3: 500 x599, 200, 201 x23, 100 x29, 103 x6, 201. Port: 500 x600, 200, 201 x23, 100 x29, 103 x6, 201.
  - Both only with P5 reverted (K5); with it the first one bailed on its landing. Main cannot run either line: it bails on
    the 3rd tick after the off-board Go To Marker (P7), so the visible "very buggy" in these lines was that return.
  - Clip: `build-skate3-phys\clips\4_run_mount_*.mp4` (the first line; main shows the bail at the marker).
- Open (N8): landing ticks keep the previous state's reckoning for the root.

## 6. Trick scoring (compare-only, at the parent session's request)

Driifty's retail scoring (origin/main 29d6cc5, `src/scoring.cpp`, `tools/deck_viewer/score_feed.hpp`, `scoring_retail.hpp`) is
his fresh work and is NOT changed here; this branch is based on c7cec44 (before that merge), whose `trick_feed.hpp` banks base
points only. S2 scores Skate 3 with the Skate 2 ScoreModule plus ~20 `skate3_enabled()` branches citing TU3. Where S2 differs
from 29d6cc5 (detail and file:line in `research/skate3_phys/D_anim_scoring.md` section S):

| id | topic | S2 | 29d6cc5 | TU3 that settles it |
|----|-------|----|---------|---------------------|
| S1 | collector selection for flatground tricks | animation-category override (class 0 -> Ground, 3 -> Air, state 600 -> Special); R has the same, so TU3-backed | not ported | S2 / R module_selection; changelog "Fixed scoring parity mistakes with flatground tricks" |
| S2 | trick conversions (darkcatch etc.) | LINKS table registered; gate on `LINKS.0` (R gates on `.1`) | conversions never registered | the stride-24 table 820862A8: which int the air collector tests |
| S3 | landing reward | clean factor (vault 0x5a2d..., 1.1) and sketchy from CalcLandingQuality's result | clean factor missing; sketchy by graph-state string | CheckForAirSequenceReward 82DEA800, reward 82DA32F0..3304 |
| S4 | manuals | no speed gate; id from flag bit 27; distance along the board velocity with a 0.005 m step threshold; tracker score only | speed gate, other id rule, plain distance, base banked | UpdateManual 82DAA8E0, 82DB0588 |
| S5 | powerslide / revert | powerslide banks max(base, tracker); revert banks its scorable once, no RevertPoints | sum; +RevertPoints | UpdateRevert 82DAAC10 |
| S6 | spin scoring | rotation tracker (rotation.rs, identical in R) | yaw-delta stand-in | UpdateSpinMetric 82DA8BE0, RotationTracker 82DAC880 / 82DAC9D0 / 82DACB20 |
| S7 | score hold while the air trajectory is locked | ScoreHolder+0x1C5D from PhysOut_Air+452 | none | ScoreModule::Update 82DA3520, 82DA8E90 / 82DA8FD8 |
| S8 | hippy jump / off-board collector, hippy flip | ported (0.2 start scalar unless > 4 m/s) | hippy states mapped to air | 82DABE98, 82DAC068 |
| S9 | Hall of Meat | WipeoutScorer | none | 82DAE4F0, 82DAEBC0 / 82DAECB8, 82DAD640 |
| S10..S13 | repeat scalar timing, line end conditions, trick-name composition, data adapter | see appendix | partial / base names | display 825E51A0 / 825C2700 / 82DA4EE8, RefreshTrickDisplay 82619580 |

## 7. Regression (37 scripts, hidden, --advance-ticks 60 where the script asks, fresh save copy per run)

Baseline = this branch before any change (= main c7cec44), built in build-skate3-phys and frozen. Comparators: line-level
(log lines up to SCRIPT_DONE, presentation lines dropped) and outcome-level (state transitions, sequences, landings, wipeouts,
grinds, SCRIPT_DONE phase / launches / landings / diagnostics / final graph state). Attribution: per-port A/B runs of the
differing scripts with a TEMPORARY env switch that reverted one port at a time (removed before the commit; the final exe has
no switch).

- All 37 runs exit 0 with 0 graph diagnostics, in every build.
- Line level: 37 of 37 logs differ numerically from main. Expected: P2 quantises every stick / trigger value of every script
  (e.g. 0.8 -> 101/127), so all trajectories move in the low decimals from the first stick input.
- Outcome level: 29 of 37 identical to main. Stage 1 (P1..P6) and stage 2 (+ P7) give the same outcomes on all 37 (P7 only
  acts on marker / location returns, which no script uses).
- The 8 that differ, and the port that causes each (reverting it alone restores main's outcome):

| script | what changes | cause |
|--------|--------------|-------|
| ride_ollie_kickflip | main recognised the kickflip flick at 361 but had slipped into RidingIdle.Bumped at 325 and never reached the anticipation, so no kickflip; now the anticipation runs at 330 and the kickflip lands (+100, TRICK kickflip): the script's intended line | P2 pad round trip |
| boneless | the grind after the boneless enters as 401 FiftyFifty at 337 instead of 403 FiveO at 336 (and the script ends grinding) | P1 intents (NoInput coasting friction in the hands-off stretch) |
| grind_ledge | an extra ollie at 377 (3 take-offs instead of 2); neither build grinds the ledge | P1 intents |
| handplant | the grind (401 -> 403 FiveO) lasts to 476 and leaves through 701 -> 200 -> 201 -> 100 (a second landing at 507) instead of leaving 403 at 363 (701 -> 100 at 369) | P1 intents (ExitGrind / NoInput) |
| wallride | the wall-ride take-off 2 ticks earlier (521 vs 523), then a later ollie and a re-take-off (4 landings instead of 2) | P1 intents (reverting P4 gives a third result) |
| footplant | final idle state Riding...Idle instead of Bumped | P1 intents |
| surface_grass | final idle state Bumped instead of Riding...Idle | P1 intents together with P4 (reverting either restores main) |
| surface_water | the water-wipeout teleport one tick earlier (274 vs 275), same sequence | low-decimal shift; not attributed further |

P3 (foot IK), P5 (world culling) and P6 (shove) change no outcome in the 37 scripts (they act on the biped / support / shove
paths the scripts reach only briefly).

CTest (build-skate3-phys, Release, all 131): 130 pass. `anim_graph_parity_replay` fails with 215 / 217 scenarios identical
(goofy_holddark_Kickflip_8 and _14 differ on their last tick, out.cmd 29 vs 25); main's own build-vulkan-debug exe (2026-11-03)
gives the identical 2 mismatches on the same recordings, so it predates this branch. `anim_input_rust_parity` passes with the
TU3-only additions filtered (P8).

Pre-existing build break fixed on the branch: `viewer/examples/pause_menu_host.hpp` (from c7cec44) used `std::max` where four UI
test targets include windows.h without NOMINMAX; `(std::max)` makes the full build clean. Main needs the same one-token fix.

## 8. Clips

`skate 3 cpp\build-skate3-phys\clips\` (60 fps, hidden `--record` runs on fresh save copies, Easy, University). For each clip:
`*_skate3phys.mp4` (this branch), `*_main.mp4` (main c7cec44 with the same input) and `*_side_by_side.mp4` (main left, branch
right). Inputs: `research/skate3_phys/gesture_spam*.txt`, the TU3Trace recordings named below.

| clip | input | main | skate3-phys |
|------|-------|------|-------------|
| 1 gesture spam, back to back | ten flick-it tricks 62 ticks apart from standing (`gesture_spam62.txt`) | Kickflip, 360 Flip, Varial Kickflip, FS Pop Shuvit, Heelflip; every other flick (8 ticks after a landing) ignored; no bail | identical trick list and timing |
| 1b gesture spam, tight | ten flicks 50 ticks apart (`gesture_spam.txt`): each next flick lands mid-air | Kickflip, Late Heelflip, bail at 124; after the respawn Kickflip, Late Heelflip, a second bail | the same first half; no second bail |
| 2 speed glitch (spread eagle) | TU3Trace `replay.txt` (TU3 tu3-20261031-131529 rows 6563..6776; TU3's own F8 runs in tu3-20261101-181313 / -184704) from riding at 297.07, 73.09, -471.48 (yaw -157.5), off-board marker 313.11, 74.54, -410.14: Go To Marker, sprint, X jump, RS down, Y | marker return, 501 at k 82 and the hand-back 501 -> 200 at k 129 as TU3; hand-back 22.8 m/s, rides at ~21.5 | the same ticks; hand-back 22.6 m/s (TU3 group A: 22.58..22.61 on all three of its 181313 runs), rides at ~19 (TU3 A: the board then hits the skater and rides at 9.2; TU3 B keeps 30) |
| 3 nate pop | the playtest's F8 example (`natepop-example.txt` = TU3 tu3-20261030-203226 rows 1736..2329) from the settled default spawn | 103 at 571 -> 200 PhysicsAir 575 -> 201 576 -> lands 631 (55 air ticks), 14 tricks | 103 571 -> 200 575 -> 201 576 -> lands 632 (56 air ticks, TU3 60), the same 14 tricks |
| 4 run mount | TU3 tu3-20261031-182128 rows 8434..8720 (`runmount_182128_8434.txt`, args in section 5): Go To Marker off board, run, Y, mount at ~9 m/s | bails on the 3rd tick after the off-board return (500 -> 300), respawns, rides, dismounts and mounts elsewhere | TU3's line within a tick: 500 x186, 200, 201 x23, lands and rides at 9.7 m/s, 103 x6, ollie, 501 |

The backwards cannonball (TU3 tu3-20261031-143423: four F8 replays, hand-back 47.2 m/s, Go To Marker -> 702 -> 100 x2 -> 500 ->
501 x47 -> 200): cut with `cut_replay.py tu3-20261031-143423 1109 1500` (`--spawn 314.852,73.085,-412.468 --spawn-yaw 30.12
--marker-preset 315.292,74.545,-411.456,-152.72`). Main bails on the 3rd tick after the off-board marker return (500 -> 300,
pose error request 18). The branch stands (P7): 702, 100 x2, then 500 for 228 ticks like TU3, and the walk matches TU3 within
~0.1 m (COM at the jump 315.80, -416.11 vs TU3 315.88, -416.13). The board's knock at the 500 entry matches TU3 within a few cm
for ~70 ticks; after it lands, the walking skater kicks it harder than in TU3 (2 m/s vs ~0.8 at k ~88) and it rolls on at 0.23 m/s
to ~2 m from the jump spot (TU3: ~3.3 m), so the port's jump is predicted onto the board (Motion.Mount.Air.IntoLandingOnBoard,
503) instead of the in-air retrieval: no speed glitch on this line yet. The same happens with every other port of this branch
turned off, so it is not caused by them. Next: the board-vs-legs contact during the first walking steps after the return.

Harness fix (HOST, main.cpp): `--record` fed the script's pad to the physics but not to the session marker (only the live
controller reached marker_step), so a recorded replay could not Go To Marker; the recorded tick's scripted buttons now reach it,
like the scripted (non-record) runner. The "main" speed clip was recorded with c7cec44 + only this hunk (scratch worktree).

## 8b. Follow-up round: grinds, manuals, posture (user: "put all the rust in", "grinds ... extremely buggy", "forwards man
are still broken", "i cant change my posture to hunched"; the Skate 2 port's new docs/skate-3-physics pulled, 07a42a8)

The Skate 2 port now ships `docs/skate-3-physics/` (written for porting it to another host): `02-tick-pipeline.md` (the TU3
tick order), `03-states-and-subsystems.md`, `05-what-we-fixed.md`, `06-porting-guide.md`, `08-open-items.md`,
`91-address-index.md`. Several of its fixes are the ones ported above (P2 pad round trip, P3 toe normal "mongo pushes weak",
P4 trajectory latency "big air at speed gave a small jump"). Comparisons: `research/skate3_phys/G_grinds.md`,
`M_manuals.md`.

| id | change | evidence | status |
|----|--------|----------|--------|
| P9 | riding posture: the record's posture (Edit Skater: 1 stiff, 2 slouch / hunched, 3 buff) now reaches the riding animation's posture profile (`SkaterAnimation::set_posture`, set at spawn and re-synced every tick so an Edit Skater change applies); the profile was never set, so riding never applied any posture pose | the Skate 2 port's skater_animation.rs `set_style_preferences` -> `posture.set_profile` (GetCACSettings 82590B50); the posture latch 82678990 / 82B984C8 was already ported | done |
| G1 | Processed2468 bit 9 (Grinds 318 "on front") and bit 8 (322) published from the completed tick's grind output; without bit 9 a nose tipslide / backslash dropped its nose contact the tick after entry (grind contact families, 402 / 404) | the Skate 2 port's input_phase/publication.rs 245-246 | done |
| - | `--marker-preset X,Y,Z,YAW,1` places an on-board mark (HOST harness, for replays of on-board returns) | - | done |
| G2 | the ground's grind-proximity edge (hang-ups 82D39510, halfpipe wheel catch 82D39868): hang geometry not ported, inputs stubbed | G_grinds.md | open |
| G3 | the 82D944E8 collision response inside grind substates (before the pop) and 701 | G_grinds.md | open |
| G4 | boardslide / darkslide rail-bail impulse (Wipeout16, 2472 bit 11, Processed816) | G_grinds.md | open |
| G5 | 701 anti-flip torque (82C075B8) and steering | G_grinds.md | open (the kernel exists; needs the angular displacement path on the grind board) |
| G7 | per-volume world query box = TU3 82777E70 (shape + radius swept over the 1/60 step, x1.05), not the HOST radius + 0.5 m: removes the speculative contacts that stopped every grind at the end of a handrail (below) | the Skate 2 port's vendor board_world/broadphase.rs volume_query_bounds; TU3 listing 82777E70 | done |
| G6 | grind reckoning (82D8E3E0) on the same tick: first in 400..405, last in 701; the one-tick lag bailed every slide entered with the board across the travel (MaxAngularDeckError) | the Skate 2 port's grind/advance.rs reckon() | done |
| G8 | an off-centre 5-0 catches the handrail support posts | below | open |
| K5' | per-part world culling is TU3 (docs: assembly then part culling 8277AF90 / 8277A6C0, GroundPipeline 8277BC58 excludes groups 7 and 16), so our run-mount bail with it means our skater keeps the biped part groups (legs 17 / torso 18) into the post-mount KnownAir longer than TU3; the fix is the skeleton collision request switching at the mount (82D911A8), then per-part culling back | 03-states-and-subsystems.md | DONE 2026-11-08 (`offboard-gestures`): the PhysicsAir / KnownAir Enter requests 7 / 6 (077cf08) now restore the normal policy at the mount, so the per-part cull is back; it also stops the standing biped's feet from touching the ground, which had pinned SkeletonCollision's weight at 0 under DangerZone and put the arms on the soft collision drive (the off-board gesture flailing) |

Grind round 2 (user video 2026-11-05 17-56-49: ollies onto the University stair handrail, BS Overcrook / BS Lip end in bails):
- G3 / G5 ported: the 82D944E8 collision response now runs first in the grind substate chain (an applied response queues force
  15, becomes the prediction velocity and pre-empts the pop / contact chain) and in 701 after the -40 up force; 701 now applies the
  riding anti-flip (82D94190 through 82C075B8) before it (the Skate 2 port's substate.rs collision_force / nonspecific.rs).
- Reproduction: `research/skate3_phys/rail_stairs_ollie180.txt` with `--spawn 301.5,73.1,-428.1 --spawn-yaw -65` (the stair
  handrail, owner 1594, 270.29,73.09,-413.52 -> 281.48,75.15,-418.74 plus three tiny top segments) lands a FiveO on the rail's top
  end and loses it after 3 ticks (403 -> 701 -> 403 -> 701 -> 200). `--grind-manager-trace` (new diagnostic) shows the cause: the
  entry (Processed1516 bit 30) sets the board velocity along the tiny top segment, which rises 4.5 cm toward the travel direction
  (vy +0.65), the contact hands over correctly (281.575->281.662, then 281.482->281.575, then the long rail), but the board keeps
  rising (+0.25) while the rail falls ~1.3 m/s along the travel, so on the third tick the deck is 4 cm above the rail and the
  investigation drops it (valid 0). Open: what keeps the board on a descending rail in TU3 (entry velocity from the first
  segment vs the contact forces Update_Contact 0x82D41D70 / ReorientSkateboard 0x82D40890, G6's tick-late reckoning).
- Other ollie timings into the same rail hit the rail end with the body (request 0, regions force 5-6.6: a genuine crash, the
  deck comes up from below the rail top).

Grind round 3 (user: "when i get to the end of the rail it always stops me"; session recording
`build-skate3-phys\recordings\test-University-20261105-183127.*`, the University stair handrail owner 1923, 329.5,70.90,-330.43 ->
329.5,68.94,-318.64, then short segments bending down to the ground):
- G7 (fixed): the per-volume world query box. Every grind on that rail lost 7..9 m/s in 3..4 ticks at z ~ -318.9 (0.3..0.4 m
  before the bend) while still in the grind state, then bailed or dropped off (tipslide 9.4 -> 2.5 m/s; 50-50 10.4 -> 5.7 ->
  500 -> 300). `--grind-manager-trace` now lists every contact with its world point and solver impulse: the brake was a 9.7
  impulse on skater part 21 (a lower leg) plus smaller ones on the front wheel / truck, all from contacts whose two points lie
  INSIDE the volume, 0.1..0.25 m from any real surface (e.g. the shin 4.5 cm clear of the rail; the triangle that produced it,
  780478, is a 3 cm piece of the down-bend's underside 0.43 m away). The same capsule / triangle through the Skate 2 port's
  engine (`primitive_triangle_world_contacts`, scratch crate) gives the identical contact, so the pair query is not the bug:
  the triangle should never have reached it. TU3 tests each world triangle's vertex box against the volume's box from
  82777E70 (primitive bounds = shape + radius only, padded by the extent difference x min(|angular step|, 1), swept by the
  1/60 linear step, scaled 1.05; the Skate 2 port's vendor `volume_query_bounds`; the listing here shows the 820849C8 1/60 and
  the centre / half rescale and no separation term). Ours used a HOST box, shape +- (radius + MaximumSeparatingDistance 0.5 m),
  so triangles up to ~0.6 m away produced speculative contacts. Ported for the board volumes and the skater parts
  (`DeckLab` `swept_volume_box`; `--host-volume-box` restores the old box for A/B).
  - A/B, `research/skate3_phys/rail1923_side178.txt` (`--spawn 331.2,70.0,-352 --spawn-yaw -3.7`, push, ollie onto the rail
    from the side): old box: 5-0 x15, 50-50 x60, 9.5 -> 7.8 -> 0.3 m/s at z -318.74, then off the board (500). New box: 5-0
    x15, 50-50 x59, 5-0 x3, 701 x3 round the bend, off the end into the air at 9.7..10.3 m/s.
  - Spin landings on the same line (`rail1923_side178` plus `181 left +-1 0 N`; old box -> new box): boardslide L12 stalls at
    the end 0.16 m/s and bails -> 71 ticks, off the end at 9.9 m/s; boardslide R12 crawls off at 2.2 m/s -> 72 ticks, off at
    9.8; 5-0 R22 thrown off the board at the end -> 78 ticks, off at 9.7. L22 (a 5-0 riding 9 cm to the +x side of the rail)
    loses the board mid-rail with both boxes: wheel 1 strikes a real support post's top corner (329.537,70.164,-326.429, 4.7 cm
    under the rail top), G8 below.
  - The user's own input no longer replays the same line (open loop: the off-board walk and the run mount before the rail
    also changed, riding 9.36 instead of 8.69 m/s after the mount), so the fix is checked with the scripted lines above.
    Cutting one attempt from the session (each starts at the same Go To Marker) does not reproduce it exactly either, even
    with the old box: some state survives the marker return (diverges after the run mount, ~k 160).
  - 37 scripts vs the previous branch build: 26 same outcomes. boneless: the 50-50 that stalled on the ledge (0.29 m/s, script
    ends still grinding) is now a 5-0 that rides 16 ticks and leaves at 4 m/s; wallride and ride_ollie_kickflip lose their
    phantom bumps (old: extra 100 -> 200 hops, "Bumped" at the end); pop_strength / push_ollie_kickflip_tre180 now land the
    crouched ollie that failed before, grind_ledge loses its first one (its planter ledge grind did not happen with either);
    carve_after_Ollie / PopShuvit take off 103 -> 200 -> 201 (1 / 8 ticks PhysicsAir; TU3 recordings do this on 26 of 320
    takeoffs); footplant / handplant / kickflip_camera are tick shifts.
  - TU3-anchored replays: both run mounts unchanged (8434: TU3's sequence within a tick as before; 2300: 201 x24 / 100 x28
    with either box, one tick off TU3, from an earlier change); the spread-eagle hand-back unchanged (17.2 m/s at the 200
    tick with either box); the nate pop 2 ticks shorter (57 -> 55 air ticks, take-off 4.31 -> 4.06 m/s; TU3 60), the one TU3
    number that moved away: open.
Grind round 4 (user: "we no longer stop however its bugging when doing anything thats not on the trucks ... 5050
nosgrind and salads and the rest work basically fine"; recording `test-University-20261105-194225.*`, replayed exactly with
the same exe):
- G6 (fixed): the grind reckoning (UpdateGrindStates 82D8E3E0) ran one tick late. Every landing into a slide with the board
  across the travel (tipslide / boardslide; ticks 1098 and 1316 of the recording, and 2400) bailed on its first grind tick
  with wipeout request 3 (MaxAngularDeckError 1.1 rad, the grind post check 82D43098 -> 82D909B0): the deck error jumped from
  0.06 to 1.68 rad while the physical deck did not move (yaw 104 -> 105 degrees). The ground skeleton update (82BDF530)
  re-derives the root heading from the animation board each tick and maps it onto the reckoning heading; on the entry tick
  that heading was still the air reckoning (along the travel), not the grind's (the deck's forward), so the animated board
  target sat ~90 degrees off the deck. Truck grinds have the deck along the travel, so they never showed it. The Skate 2
  port's grind/advance.rs reckons first in 400..405 (before the substate) and last in 701; ported: `GrindBoard::
  apply_reckoning` runs `GraphSkater::apply_grind_reckoning` inside the grind Update and refreshes this tick's reckoning
  frames; the next graph tick keeps the spin reset and skips the repeat (`--host-grind-reckoning` restores the old lag).
  - The recording, old -> new: tipslide at 1098 1 tick + bail -> 40 ticks and off the end of the lower rail; boardslide at
    1316 1 tick + bail -> 46 ticks (until the recorded Go To Marker press); 5-0 / 50-50, nosegrinds, the 55-tick tailslide
    unchanged. The scripted rail lines (side178, spin L12 / R12 / R22 / L22) are unchanged; 37 scripts: same outcomes 37 of
    37 against the G7 build; CTest 130 / 131 (anim_graph_parity_replay, failing on main too).
  - The "bs_blunt" at 1725 still becomes a 5-0 after 2 ticks (402 -> 701 -> 403): the board landed along the rail (yaw 2..11
    degrees, nose up 27 degrees), which the engagement re-selects as a FiveO; a bluntslide needs the board across the rail.
    Not checked against a TU3 recording.
- G8 (open): an off-centre 5-0 catches the support posts under the University handrails (the posts stop 4.7 cm below the rail
  top, the hanging wheels reach them when the deck rides ~9 cm to one side). Whether TU3's FiveO Align / Pin keeps the truck
  more centred is not checked.

Manuals (M_manuals.md): the manual kernel and its inputs equal the Skate 2 port line for line; no defect found that explains
"forward manuals broken" other than P9 (no posture). Untested paths: a full-pull ManualBrake manual and a board-flipped manual
(no script does either; `research/skate3_phys/manual_*.txt` add tail / nose at 60 % and full pull).

## 9. Reproduce

- Build: `cmake -S ..\skate3-phys -B build-skate3-phys -G "Visual Studio 17 2022" -A x64 -DSKATE3_BUILD_VIEWER=ON
  -DSKATE3_BUILD_FEATURE_VIEWER=ON -DSKATE3_BUILD_DECK_VIEWER=ON -DSKATE3_BUILD_MISSIONS=ON` (+ the Lua / joystick / stock asset /
  Vulkan paths as in build-cartwheel), `cmake --build build-skate3-phys --config Release --target skate3_deck_viewer`.
- Play: `build-skate3-phys\run.bat` (University, Easy, copy of the save in `build-skate3-phys\test-profile`, F8 = the nate pop
  example).
- Replays: `research/skate3_phys/cut_replay.py STEM FIRST LAST OUT` cuts a TU3Trace recording into a port script and prints the
  spawn / marker arguments.
- Diagnostics added in this branch: `--grind-manager-trace` (GRIND_MANAGER per tick: family / entry / primitive / deck /
  velocity, then every contact `cBODY/OTHER imp IMPULSE at A w WORLD n NORMAL`; also ACTOR_WORLD / ACTOR_TRI lines naming the
  skater part's capsule and the triangle behind each of its world contacts), `--dump-tris X,Y,Z,R` (the collision triangles
  near a point: index, mesh, surface, edges, normal, vertices), `--host-volume-box` (the old HOST query box, for A/B).
