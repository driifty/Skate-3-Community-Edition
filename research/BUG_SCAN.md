# Bug scan: the port's code checked against TU3 (running log)

Branch `bug-scan` (worktree `..\skate3-bug-scan`, off main 1363d6b), build `skate 3 cpp\.TESTING BUILDS\builds\bug-scan`
(Release, all modules ON, gesture tests from main's build-vulkan-debug). Started 2026-11-10 (user: "setup a bug scanning
session its only job scower the code weve already got inplace double check it against tu3 code").

Method: every TU3 address the code cites is decompiled in one batch (IDA 9.5 on the copies
`research/private/tu3/symbols/sk83_tu3-bugscan.i64` / `-bugscan2.i64`, script
`research/private/tu3/symbols/bugscan/bugscan_dump.py`; output `bugscan/phys/`, `bugscan/all/` (2762 functions, 571 data
words for every 82xxxxxx / 83xxxxxx the source cites), `bugscan/need1/`: `F_<start>.c` pseudocode, `F_<start>.s`
disassembly, `index.tsv`, `data.tsv`). Sonnet reviewers compare code and TU3 per area (their reports: session scratchpad
`review\*.md`); every finding is checked here on the code and the TU3 listing (address quoted) and, where it changes
behaviour, with a unit test or a hidden run. Unconfirmed findings are dropped (listed with the reason).
Riding changes are checked with the regression scripts (`tools/deck_viewer/scripts/*.txt` minus the 4 marked "Not part of
the 37-script regression set": 39 scripts, hidden, Easy, University, `--advance-ticks 60` where the script says,
`--frames 2`, scratch profile + career save), baseline = main 1363d6b's exe.

Rust-parity tests: several fixes change behaviour the `*_vs_rust` recordings contain (the Rust reference has the same
bugs). `tools/deck_viewer/rust_parity.hpp` holds one switch per such fix; production never sets them, each differential
test sets only its own (the rest of its recording still compares word for word) and checks the TU3 behaviour itself
(same pattern as `set_player_input_round_trip(false)` / `DriveInterpolationPolicy::rust_reference`). The input library
has `InputListener::set_rust_reference_trick_intents`.

Labels: RECOVERED (read in TU3 code / data), INFERRED, PROVISIONAL.

Baseline (main 1363d6b, this build dir): build clean; ctest 162 / 162.

## Subsystems

| # | subsystem | status |
| --- | --- | --- |
| 1 | skating physics / ground / air / landings / grinds / manuals | reviewed (7 areas); fixes committed; open items below |
| 2 | tricks, gestures, animation graph | reviewed (graph skater, graph runtime, motion, input, playback); fixes committed; open items below |
| 3 | bails, ragdoll | reviewed; nothing to fix (1 dropped, notes) |
| 4 | camera | reviewer running |
| 5 | scoring, trick display | reviewer running |
| 6 | off-board / walking | 4 reviewers running |
| 7 | front end, pause menus, Edit Skater | |
| 8 | park editor / object dropper | |
| 9 | Replay Editor | |
| 10 | living world | |
| 11 | controllers / input | |
| 12 | renderer, shaders | |
| 13 | saves | |

## Findings

### Fixed (branch bug-scan)

| commit | area | finding (RECOVERED from TU3) |
| --- | --- | --- |
| 2120b2d | tests | `rust_parity.hpp` switches (above). |
| 52e743f | air | tTrajectory::CalculateTimeOfCollision 8276C558 near-zero-gravity branch floors the contact frame (8276C798 vrfim128); the port used ceil (gravity branch's `bl ceil` 8276C8DC). No effect at normal gravity. |
| 69b491b | plants | FootPlant CheckForGrinds 82D6FBB0 re-reads the height reference each edge (caller passes this+288, 82D6F9AC; reload 82D6FCEC; store 82D6FD2C): the port compared every edge with the entry height. HandPlant UpdateHandplants 82D38520..860C: reset and bit-28 block are separate ifs; slope >= 0.95 (82072818) clears only the hint. |
| 3cfa6cf | assembly | UpdatePhysicsRecord timestep word is 820849C8 (1/60), not 82084AC8 (field unused). 82C090C0 is the standard material setter; the grind triplets (Board+8316/8328/8340) are 0.0 (Init 82C09084..90A4), so the port's zero grind material is right: labels only. |
| 8161f55 | input | Fill 825999F0: TweakX/TweakY published as a pair (8259AC5C); DarkCatch gated by actor+1908 bit 4 and NewDarkCatch on a per-button rising edge (8259AE44..AE8C, 8259A57C..A600); BoardAdjustAngle/Mag = the AnticAngle/Mag native atan / magnitude, gate != 0. 4 unit checks. |
| 168e7e7 | ground | ConsiderPinning 82D39A30 `lbz 0x9B8; clrlwi 31` = Processed2488 bit 24, not bit 0 (the 90-tick post-teleport pinning ran where TU3 skips it while bit 24 is set). The other bit-0 flag tests in the viewer were checked: they load the whole word in TU3 (82BD9140, 82D3EB04, 82BDE148, 82BDE248). |
| 1d261d1 | reckoning | Reckoning+1580 is one float: the ground update's blend accumulator (82D8C8F0, 0x62C) is zeroed by UpdateAirStates 82D8DC24, the plant update 82D8E234 and UpdateBiped/UpdateGrindStates 82D8E450; the port kept it through the air (every landing started the blend from the pre-takeoff value). |
| a3b1814 | respawn | 82BFB35C: a category-8 ground checkpoint records 82591E30(true), the off-board frame. TeleportPlayerNow 82DB8A90: near-vertical At keeps identity axes (no Ri fallback). 82BFB6F8: edges <= VECFLOAT_SMALL skipped. |
| 458fc8a | teleport | TeleportPlayerNow 82DB8998 zeroes Player1360/1324/1352/1356 and masks Player1296 (& 0x81EFFFFF, \| 0x60000000); the viewer's teleport kept them (jump latches survived a respawn). |
| 661b848 | graph | FilteredState 82DE5BA0 state 201 reads Air+443 (82DE5F30), refreshed from selector 9653 every tick (82DB6EC0); the port used KnownAir's Enter latch. |

Checks after these commits: build clean, ctest 162 / 162 (parity tests 0 mismatches with their switches; TU3 checks
pass). Regression harness: see "Harness" below.

### Dropped (checked, not a bug)

- DeckLab::reset leaves `drag_saved_` set: every caller restores the drag before the reset (main.cpp 4833, 4867, 7197,
  7563, 7586), so the stale restore cannot happen.
- Grind materials {0,0,0} for every part vs TU3's three triplets: all three are 0.0 (above).
- Grind Enter/Exit 82D3F318 / 82D3F430 hook channels +960..988 = {0,0,0,2} and Skateboard+290 = 0: the port's
  `disable_animation` (hook_disable_animation) writes the same.
- restore_normal (SetUpNormal 82BE7280) leaves partial_ragdoll / part_enabled: every viewer teleport goes through Ground
  Enter's skeleton request 6 (main.cpp 4080 -> select_driven normal collision, partial off, parts re-enabled), and an
  off-board arrival requests its own policy, so the stale state is not reachable.
- Anim playback (decoder, clip clock, blends, foot IK sampled), anim graph runtime (audit D1-D8 closed), the bail
  triggers / timers / ragdoll set-up, KnownAir / trajectory / selector, ground riding forces, grind lock/balance/forces,
  grind air adjust: reviewed against TU3, no discrepancy (details in the reviewers' reports).

### Open (confirmed or likely, not fixed yet)

- graph_skater.cpp 773-779: TU3 PhysicsAir Exit 82D346A0 and PhysicsGround Enter 82D37538 reset the spin pair
  (Reckoning 1568/1572) on every exit / entry; the port resets only for some phase pairs (air -> plant / biped /
  grind_trick and plant / biped / grind_trick -> ground keep a stale spin_speed that CalcLandingQuality reads). Needs the
  viewer phase -> TU3 state mapping and the tick order before changing (MEDIUM).
- IsGrindApproach (animation/host/src/motion/grind.cpp:149): TU3 ctor 82BCB680 sets byte 28 = (Facing == "F")
  (82BCB700..710) and activation 82BBDC80 returns word268 == 0 for "F", == 1 otherwise (82BBDD30..DD54); the port
  compares against 1 for "F". The port's word 268 is the chromosome approach (grind_state.cpp: dot(right, across) > 0 ? 1 :
  0); the chromosome code 82DEE508 has not been compared yet, so a compensating flip there is not ruled out. Next: compare
  the approach line with 82DEE508 / 82DEE918, then fix (test motion_family_grind.cpp:285-295 uses the port's convention).
- GrindLookAheadScalar target (82D3F6B0..F6E0: Skeleton[0x402C]+112 = velocity * scalar + point, flag +160) is never
  published; visual only (the head-look consumer is not identified).
- FilteredState grind category (82DE5BA0 takes Grinds+228, written from a grind record at 82D40FA8); the port hard-codes 3.
- Trajectory grind lock byte 9652 (82D68C80) may be sticky across passes in TU3 vs per-candidate in the port
  (air_trajectory.cpp:1170); grind penalty position / 0x2550 gate (82D69D68). Decompiles in bugscan/need1/ (to check).
- Pumping blend in/out slots (riding.cpp:353,355) may be swapped (anim_pump layout +1716 / +1720 order unknown, LOW).
- Robustness (TU3 saturates, the port throws): manual::normalize (8258DB98 fctiwz), surfaces::choose_surface (id >= 16),
  WillExpire on a missing InTimeTag (8296E988 falls back). LOW.
- Per-tick allocation: graph_runtime.cpp expression evaluation builds a std::function per node (LOW, not measured).
- SkeletonCollision Fill 82BD60C8 reads the velocity-delta array [253+i] and region array [236+i]; the port's
  fill_response uses the velocity array / force (outputs unused today).

## Findings on other unmerged branches (not edited)

(none yet)

## Harness

(pending: base vs fix1 exe)

## Next

- Verify the remaining open items above (IsGrindApproach first).
- Subsystems 4-6 (reviewers running), then 7-13.
