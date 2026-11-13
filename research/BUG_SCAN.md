# Bug scan: the port's code checked against TU3 (running log)

Branch `bug-scan` (worktree `..\skate3-bug-scan`, off main 1363d6b), build `skate 3 cpp\.TESTING BUILDS\builds\bug-scan`
(Release, all modules ON, gesture tests from main's build-vulkan-debug). Started 2026-11-10 (user: "setup a bug scanning
session its only job scower the code weve already got inplace double check it against tu3 code"). NOT merged, NOT pushed.

Method: every TU3 address the code cites is decompiled in one batch (IDA 9.5 on the copies
`research/private/tu3/symbols/sk83_tu3-bugscan.i64` / `-bugscan2.i64`, script
`research/private/tu3/symbols/bugscan/bugscan_dump.py`; output `bugscan/phys/`, `bugscan/all/` (2762 functions, 571 data
words: every 82xxxxxx / 83xxxxxx the source cites), `bugscan/need1/`: `F_<start>.c` pseudocode, `F_<start>.s`
disassembly, `index.tsv`, `data.tsv`). Sonnet reviewers compared code and TU3 per area (reports: session scratchpad
`review\*.md`, 29 areas); every finding was checked here on the code and the TU3 listing (addresses in the commit messages)
before anything changed; unconfirmed ones were dropped (below, with the reason).
Riding changes are checked with the regression scripts (`tools/deck_viewer/scripts/*.txt` minus the 4 marked "Not part of
the 37-script regression set": 39 scripts, hidden, Easy, University, `--advance-ticks 60` where the script says,
`--frames 2`, scratch profile + career save), baseline = main 1363d6b's exe.

Rust-parity tests: several fixes change behaviour the `*_vs_rust` recordings contain (the Rust reference has the same
bugs). `tools/deck_viewer/rust_parity.hpp` holds one switch per such fix; production never sets them, each differential
test sets only its own (the rest of its recording still compares word for word) and checks the TU3 behaviour itself
(same pattern as `set_player_input_round_trip(false)` / `DriveInterpolationPolicy::rust_reference`). The input library
has `InputListener::set_rust_reference_trick_intents`.

Labels: RECOVERED (read in TU3 code / data), INFERRED, PROVISIONAL.

## Subsystems

| # | subsystem | status |
| --- | --- | --- |
| 1 | skating physics / ground / air / landings / grinds / manuals | reviewed (7 areas); fixed; open items below |
| 2 | tricks, gestures, animation graph | reviewed (graph skater, graph runtime, motion, input, playback); fixed; open below |
| 3 | bails, ragdoll | reviewed; nothing to fix (1 dropped, notes) |
| 4 | camera | reviewed; fixed (7bbacff); open: shake effect 1 |
| 5 | scoring, trick display | reviewed; fixed (969b0ef); rest LOW |
| 6 | off-board / walking | reviewed (air, controller, possession, contacts / pushing); fixed (cd84723); open LOW |
| 7 | front end, pause menus, Edit Skater | reviewed; fixed (99f687e, efc22cf); open below |
| 8 | park editor / object dropper | reviewed; fixed (7121506); DMO stall open (renderer) |
| 9 | Replay Editor | reviewed; fixed (8e57c9e) |
| 10 | living world | reviewed; fixed (93317e5); open below |
| 11 | controllers / input | reviewed; fixed (dca3438) |
| 12 | renderer, shaders | reviewed; fixed (6218c3d); stalls open |
| 13 | saves | reviewed; fixed (71447be, 4f596cb) |
| - | unmerged branches | reviewed (report only, below) |

## Fixed (branch bug-scan; each commit message has the TU3 addresses)

| commit | area | finding |
| --- | --- | --- |
| 2120b2d | tests | `rust_parity.hpp` switches (above). |
| 52e743f | air | CalculateTimeOfCollision 8276C558 near-zero-gravity branch floors the contact frame (8276C798 vrfim128); the port used ceil. |
| 69b491b | plants | FootPlant CheckForGrinds re-reads the height reference each edge (82D6F9AC / 82D6FCEC / 82D6FD2C); HandPlant hint: reset and bit-28 block are separate ifs, slope >= 0.95 clears only the hint (82D38520..860C). |
| 3cfa6cf | assembly | record timestep word is 820849C8 (1/60), not 82084AC8 (field unused); grind-material labels (the zero grind triplets are right: Init 82C09084..90A4). |
| 8161f55 | input | Fill 825999F0: TweakX / TweakY as a pair; DarkCatch gated by actor+1908 bit 4, NewDarkCatch per-button edge; BoardAdjust = AnticAngle / Mag values. 4 unit checks. |
| 168e7e7 | ground | ConsiderPinning 82D39A30 tests Processed2488 bit 24 (`lbz 0x9B8; clrlwi 31`), not bit 0. Other bit-0 tests checked (full-word loads). |
| 1d261d1 | reckoning | Reckoning+1580 (ground blend) zeroed by the air / plant / biped updates (82D8DC24 / 82D8E234 / 82D8E450). |
| a3b1814 | respawn | category-8 checkpoint records the off-board frame (82BFB35C); vertical-At spawn keeps identity (82DB8A90); degenerate edges skipped (82BFB6F8). |
| 458fc8a | teleport | TeleportPlayerNow 82DB8998 resets Player1360 / 1324 / 1352 / 1356 and masks Player1296. |
| 661b848 | graph | FilteredState 201 reads the per-tick Air+443 (82DE5F30 / 82DB6EC0), not KnownAir's Enter latch. |
| 9a18a7d | grinds / anim | IsGrindApproach was inverted: "F" matches approach word 0 (ctor 82BCB680, activation 82BBDD30..DD54; the word is CalcApproach 82DEE7E0 copied unchanged by 82DEF518). Every frontside / backside approach choice was swapped. Unit test updated. |
| cc933ec | trajectory | grind lock 9653 = sticky 9652 && index 0 (82D68C80, set 82D69D38, cleared 82D679E4 / 82D69590). |
| 5884e51 | reckoning | spin pair cleared on every PhysicsAir exit (82D346B4 / B8) and PhysicsGround entry (82D375C8 / CC). |
| cd84723 | off-board | teleport's second Stop pass zeroes the throw countdown +444 (82DB8D6C..8DA4). |
| 71447be | saves | CAC counts bounded before resize; STFS status read bounded, reserve capped; SharedVars nesting limit 256. |
| 4f596cb | saves | `write_file_atomic` (temp, FlushFileBuffers, rename) for SKATER.P, native and content saves; content INDEX / DDATA no longer truncated in place; remove() rewrites the index before deleting files. |
| 7121506 | park editor | session-marker validity rays go UP 20 m (8286E504..E554); five undos from a full history (82517260 / 82516F10 eviction). |
| 6218c3d | renderer | cascade_matrix flat depth column on an empty range (827FB608) instead of throwing; dynamic-prop state cleared with its map. |
| 969b0ef | scoring | HUD points add wraps (82DA6630), no signed-overflow UB. |
| 8e57c9e | replay | footage length in whole editor frames (8250B590); stick steps capped at the 8 ticks after a hitch; marker comment constants. |
| 93317e5 | living world | 3D census speed / look-ahead (826B7570 / 826B76C4) and cull `>=` (826BA990..9B0); 3D AI spawn ring (824595CC..95E8); random pick labelled HOST. |
| 7bbacff | camera | heading threshold 0.9998 (82DF3888, 822F8B98); exact 70 / 30 degree air constants (82DFE0E0); follow trail resets at d2 - 0.0625 > 5 (827B24F8). |
| 99f687e | front end | Music Player: B leaves the screen from edit mode (8260BCF8); volume only on row 0 (83026E70 table). |
| efc22cf | front end | set_dropper_catalog resets the catalogue indices (OOB in the dropper key handlers). |
| dca3438 | controllers | pad manager log lines serialised across the worker / game threads (data race on the config app's ostringstream). |

Checks: every batch built clean (`--parallel 8`, below-normal priority) and ctest 162 / 162 (the parity tests 0 mismatches with
their switches, the new TU3 checks pass). Harness: see below.

## Dropped (checked, not a bug or not reachable)

- DeckLab::reset leaves `drag_saved_`: every caller restores the drag before the reset (main.cpp 4833, 4867, 7197, 7563, 7586).
- Grind materials {0,0,0} vs TU3's three triplets: all three are 0.0. Grind Enter / Exit hook channels {0,0,0,2} and
  Skateboard+290: the port's `disable_animation` writes the same.
- restore_normal leaves partial_ragdoll / part_enabled: the viewer's teleport runs Ground Enter's skeleton request 6
  (main.cpp 4080 -> normal collision), so the stale state is not reachable.
- Trajectory 0x2550 gate in CalculateGrindPenalty: 9552 is set exactly when the last query found edges (82D69CA4 / 9D14),
  the port's `!nearby.empty()`.
- Off-board possession `hands.at(424 == 2)`: no path gives it. Off-board controller knot-order throw: stock data loads.
- Reviewed with no discrepancy: anim playback (decoder, clocks, blends, foot IK sampled), anim graph runtime (audit D1-D8
  closed), bail triggers / timers / ragdoll, KnownAir / trajectory / selector, ground forces, grind lock / balance /
  forces, grind air adjust, scoring arithmetic, off-board air / controller / possession / contacts, saves round trips,
  pad conversion (8296D5F8 / 82966F30 / 828E1F98 / 828E2260).

## Open (confirmed or likely, not fixed; why)

- Renderer stalls (performance, left for the renderer sessions working on vk_renderer.cpp today): `upload_dynamic_props` =
  2 x vkDeviceWaitIdle + 2 x vkQueueWaitIdle + 4 allocations per call, every tick a DMO / held park piece moves
  (main.cpp 497 / 6943 / 8334 / 8830); `update_ui_texture` vkDeviceWaitIdle per startup-movie frame; draw() validation
  throws after vkResetFences (a caught retry would hang on the fence); blend sort recomputes keys per comparison.
- GrindLookAheadScalar target (82D3F6B0..F6E0, Skeleton[0x402C] look object from 82D73040): not ported (visual).
- FilteredState grind category is Grinds+228 from a grind record (82D40FA8); the port hard-codes 3.
- CalculateGrindPenalty position: predRes+0x00 or zero when predRes+0x30 has a negative lane (82D69E28..E7C); PredictionResults
  layout not decoded.
- Pumping blend in/out slots (riding.cpp 353 / 355) may be swapped (anim_pump +1716 / +1720 order unknown).
- ConsiderEmergencyExit's attribute (+1188 -> OffBoard +296, 82D44A10 / 82D46FD0) not published; consumer unknown.
- Off-board: ground sample sort is introsort in TU3 (unstable above 28 samples, 82D95390) vs stable_sort; teleport does not
  reset the landing / feet managers (82DB92D0; their Enters re-reset); per-tick allocations in StaticScene queries.
- Camera shake effect 1 (82DFEE80: option byte, 0.88 / x50 factors) unmodelled; default off.
- Living world: initial fill not re-armed after a teleport (826B71F0 bit +169 & 0x40 writer not found); per-frame
  allocations (Roads::exits, NavMesh::locate / path); vehicle limit multiplier (82C3FF38 +920 / +921).
- Front end: APT onEnterFrame removing its own clip (use after free in AptPlayer::advance); crossbar blur 30 Hz vs 60 Hz FE
  tick (825C08B0 not dumped); interpreter allocates a 256-slot register vector per call; unchecked operand reads on corrupt
  .apt; random(0.5) modulo by zero.
- Edit Skater: CorrectHair parts-version 4 branch (82540538); morph zone / colour slot indices from attrib unchecked
  (TU3 ignores zone > 0x12).
- Replay: key jump lands exactly on the key (TU3 +0.0001, eps 1e-5; no visible effect); popup over Play not modelled.
- Scoring: holder+0x12A8 grind length total unmodelled; HUD feed state not cleared on a restart that skips 702.
- Park: primitive types 5 / 6 (fan / strip) mis-decoded if ever used; two recipe selectors; corrupt-data reads in
  park_collision.cpp / object_dropper.cpp.
- Controllers: DS3 feature-report layout (parse_ds3 49 vs 48 bytes) untestable without a DS3; DS4 averaging stops at 254.
- Saves: ContentFolder career-photo layout disagrees with the reader (dead path); list writes drop grown elements (no hook
  grows one); startup decodes unguarded.
- Robustness (TU3 saturates where the port throws): manual::normalize, surfaces::choose_surface (id >= 16), WillExpire missing
  tag, landing Fill before Update, Pedestrian::play missing clip.

## Findings on other unmerged branches (NOT edited; for their sessions)

| branch | where | problem | fix |
| --- | --- | --- | --- |
| world-dmos | tools/deck_viewer/main.cpp `world_dmo_census` (~7371) | `lab.reset()` restarts `lab.ticks()` at 0 on every respawn but `world_dmos::next_tick` is only cleared at map load, so after a respawn `ticks >= next_tick` stays false until the new count catches up: no DMO spawn / cull runs meanwhile (CONFIRMED read). | `if (ticks < world_dmos::next_tick) world_dmos::next_tick = ticks;` at the top of the lambda. |
| world-dmos (+ cheat-codes) | census | TU3 826B7B48..B68 skips the DMO spawn (826B9D58) while IsZombieMode (vt+156); the cull still runs. Matters once both are merged. | skip `e.spawn` while `session.cheats.zombie`. |
| world-dmos | viewer/examples/dmo_physics.hpp `make_shape` | capsule inertia: TU3 82AE7368 / 736C fsel gives r = max(r, 0.05 * hh); the port only floors r at 1e-7 (thin capsules). | apply the fsel max. |
| sounds | MusicStream::release() | resets then joins with no lock around the worker's `running_` check and waveOutWrite (grain / aems outputs lock): a buffer can be re-queued after the reset and freed while the driver owns it. | join the worker before the reset. |
| sounds | MpfProject::parse | throws on a branch destination 0xFFFF; TU3 82957E70 extsh treats negative as "track stops" (matters for world.mpf / game.mpf). | accept negative destinations. |
| sounds | MusicSystem branches | always controller 0; TU3 82957D80..7E08 uses / decrements a per-track repeat counter. | port the counter (if ipod nodes repeat). |
| cheat-codes | main.cpp `lab.ticks()-*cheat_wipeout_since` | unsigned underflow when a reset happens mid-wipeout (mini-skater hips jump for a frame). | clamp or reset `cheat_wipeout_since` on reset. |

## Harness (39 scripts, base = main 1363d6b exe md5 8edf811c, fix2 = exe after 5884e51 md5 e0d0fc33)

Base 39 / 39 exit 0; fix2 39 / 39 exit 0; 39 / 39 identical (every tick-bearing line, SCRIPT_DONE with its 6-digit speed /
rise, state transitions; timing lines excluded; session scratchpad `runs\h\`, `cmp_harness.py`). So the riding fixes do not
change any of these scripts: they land on flat University ground (the ground-blend candidate equals the ground normal),
never respawn or teleport (pinning, teleport resets, checkpoint frame), never lock a grind (`grind_ledge`: grind pops 0:
IsGrindApproach, the sticky lock) and do not hit the plant / biped -> ground spin transitions. Those fixes rest on their TU3
code proofs and unit / parity checks. The later commits (cd84723..dca3438) touch no riding path the scripts reach.

## Next

- Open items above, roughly in order: grind category (82D40FA8 record), pumping blend slots, predRes layout, living-world
  refill after teleport, the renderer stalls (coordinate with the renderer sessions).
