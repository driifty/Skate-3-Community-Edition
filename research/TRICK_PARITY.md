# Trick parity audit (TU3, Easy)

Date: 2026-10-29. Target: Xbox Skate 3 TU3, Easy physics mode (the viewer default). Map: University.
Not hardware verified: there is no recording of the real game to compare against. "Works" below means
the trick runs through the game's own data and code paths (stock PAT gestures, the stock ActionGraph /
MotionGraph, the TU3 physics owners) to its authored nodes and clips, launches / lands as the selection
logic decides, with zero graph diagnostics. Odd outcomes were traced to TU3 code or authored data before
being classed as TU3 behaviour; port bugs found on the way were fixed from the TU3 listing.

Reproduce (hidden, from the repo root; the deck viewer must be built):

```bash
bash tools/deck_viewer/trick_matrix/flip_matrix.sh OUT skater.pat
bash tools/deck_viewer/trick_matrix/run_cases.sh OUT tools/deck_viewer/trick_matrix/air_cases.txt
ADV=0 bash tools/deck_viewer/trick_matrix/run_cases.sh OUT tools/deck_viewer/trick_matrix/drop_cases.txt
```

Case files: `air_cases` (late flips, grabs, one-foot), `ff_cases` (fingerflips / varials inside a held
grab), `misc_cases` (dark catch, underflip, superman, nose manual, kickturn), `coffin_cases`,
`drop_cases` / `bf_cases` (9 m spawn drop: body flips, fingerflip, superman, late flip), `bank_cases` /
`grind_cases` (University quarter pipe at 411.5, 97.05, -648), `switch_cases` (flip tricks after a 180), `ledge1504_cases`
(ledge 1504 grinds), `tipslide_cases` (BS tailslide on ledge 1504), `slide_flipout_cases` (90 / N90 flicks out
of the planter's FS blunt), `bank_spin_cases` (spins at the bank coping), `darkslide_cases` (dark catch onto the
coping).

## Inventory (from the stock data)

- `skater.pat`: 30 distinct flip tricks (15 tail, 15 nose: Ollie, Kickflip, Heelflip, PopShuvit,
  FSPopShuvit, VarialKickflip, VarialHeelflip, InwardHeelflip, Hardflip, 360PopShuvit, FS360PopShuvit,
  360Flip, 360InwardHeelflip, Laserflip, 360Hardflip and their N_ forms). `skater90.pat` / `skaterN90.pat`
  repeat them for the 90-degree frames; `skater_air.pat` 6 late flips; `skater_fingerflip.pat`
  Fingerflip, FS_Varial, BS_Varial; `skaterls.pat` FrontFlip, BackFlip, SlideFs180, SlideBs180;
  `skaterstep.pat` StepForward / StepBackward.
- MotionGraph families: Tricks (dark catch, dark grind, dark / dark-to-light late flips, underflips,
  hippy jump), Grinds (grind, board, blunt, dark grinds and grind grabs), Sliding, Manual (nose / tail,
  manual revert), Handplants (air, ground, one-foot), GroundGrabs (FS, BS, double, coffin), GrabsTweaks
  (one-foot airs, superman, fingerflip shuvs, stale / mute), Skitching, Kickturn, BoardAdjusts.

## Results

| Family | Result |
| --- | --- |
| 30 flip tricks, flat ground | 30/30: recognized from the stock trace, own TailTrick / NoseTrick node and clips, launch, land, 0 wipeouts. Sketchy / bump landings: 360PopShuvit, N_360Hardflip, N_FS360PopShuvit (sketchy), N_360Flip, N_VarialKickflip (bump) |
| Switch (after a 180) | Ollie, Kickflip, Heelflip, 360Flip, Nollie, N_Kickflip launch and land |
| Late flips | L_F_Kickflip, L_B_Heelflip reach InAir.Lateflip.* and land; L_FS_Shuvit becomes LateHeelflip (see below) |
| Air grabs | RT BSGrab, LT FSGrab, both DBLGrab; one-foot air (A in the air) |
| Fingerflips / varials | Fingerflip, FS fingerflip shuv, fingerflip varial reach their nodes when flicked inside the held grab; land with enough air (9 m drop), bail from a flat ollie |
| Superman | DBLGrab + B: into / cycle / out; bails on short air and on the 9 m landing |
| Body flips | Grab + left-stick flick at takeoff: BodyFlippingSignal -> FrontFlip / BackFlip attribute -> CalculateBodyFlipSpeed starts the physics flip (the root turns through ~335 deg on the drop) |
| Dark catch | Flip + B: DarkCatchHalf -> InAirDark -> OnGroundDark; on flat ground the authored exits are run-out / jump-out / grinding only |
| Underflip | Kickflip then Heelflip during the flip: UnderflipHalf -> UnderflipHalfOut, lands |
| Ground grabs / coffin | RT, both triggers; coffin = both grabs first, then A + X |
| Nose manual, kickturn, hippy jump, boneless, powerslide, revert | existing scripts / cases reach their nodes (kickturn at rolling speed only, as authored) |
| Grinds | Bank coping sweep (`grind_cases`, 21 cases): FS_CROOK 5, FS_WILLY 5, FS_SALAD 3, FS_NOSEGRIND 3, FS_5_O 2, FS_FEEBLE 2, FS_BOARD 1, BS_LIP 1 (before the grind air assist, `--host-grind-air`: FS_CROOK 6, FS_WILLY 6, FS_SALAD 2, FS_BOARD 2, BS_LIP 1; no 5-0, feeble or nosegrind) |
| Ledge 1504 | `ledge1504_cases` (18), spawn moved to x 265.9 so the skater's foot is clear of the ledge side (at 265.4 the TU3 collision response pushed the board off it before the ollie). Default (response on): BS_SALAD 6, BS_TAILSLIDE 2, BF_BS_WILLY 2, BF_BS_NOSEGRIND 2, BF_BS_CROOK 2; 10 ride away, 8 wipe out (the late-kickflip variants). With `--host-skeleton-collision --host-physics-air-board` the same spawn gives fewer grinds (BS_SALAD / BF_BS_SALAD / BF_BS_5_O / BF_BS_50_50, 2 each) |
| Tip slides and blunts (ledge 1504) | `tipslide_cases` (8), spawn x 265.88 / 265.9 (re-authored for the collision response). Same standstill setup as before: the spawn drop rolls the skater to rest beside the ledge end, ollie (or nollie) from standstill, left stick left 19 / 21 ticks (a ~170 deg turn, `AIR_SPIN`). Default: `Grinding.BS_BLUNT.Rail` -> `Grinding.BS_TAILSLIDE` in 6 of 8, a nollie with right 0.7 x 10 gives BS_BOARD / nothing. With `--host-skeleton-collision --host-physics-air-board`: BS_TAILSLIDE 6 of 6, and the nollie right turn gives `Grinding.BS_BLUNT.Backslash` 2 of 2. All ride away, 0 graph diagnostics |
| Bank coping with spins | `bank_spin_cases` (University quarter pipe, at speed ~8 m/s): right stick 0.7 for 18 ticks (heading -111 deg) -> GrindTipslide `Grinding.FS_TAILSLIDE`, three times with the tipslide drop-in `Grinding.DroppingIn.Nose`; left 14 -> FS_TAILSLIDE; left 0.5 for 18 (+70 deg) -> FS_BOARD; right 0.7 for 14 (-97 deg) -> BF_FS_5_O / BF_FS_SMITH; left 12 / 18 -> FS_LIP, BF_FS_OVERCROOK, BS_FEEBLE; steer right + right 11 -> BS_OVERCROOK / BS_OVERWILLY. Body spin is thresholded: full left needs 6 ticks and full right 10..11 before the turn starts (then ~120 deg); half / 0.7 deflection gives the in-between turns |
| Darkslide | `darkslide_cases`: kickflip / heelflip + B (dark catch) onto the bank coping: DarkCatchHalf -> InAirDark -> GrindDarkslide 405 -> `Grinding.BS_DARKSLIDE_B` (B_BS_DARKSLIDE), about 1 s, then with no further input the runs end in a wipeout or a step-off (not traced further); 24 of 24 in the sweep, 4 kept |
| Noseslide / noseblunt (Hardcore) | `nose_cases_hardcore` (run with `--physics-mode hardcore`): parallel to the University kerb (edge x 265.97 along z, top on +x, ~0.4 m), spawn x 265.6 on the low side, ollie, left stick 0.7 for 10 / 14 ticks: GrindTipslide -> `Grinding.FS_NOSESLIDE` 4 of 4, all ride away; straight at the kerb's cross edge (z -174.48) with the ollie at script tick 102: `Grinding.FS_NOSEBLUNT.Rail`. Not reached in Easy: the same parallel setups land FS_50_50 / 5-0 / willy / salad / overcrook / lip / nosegrind, the perpendicular ones FS_LIP / FS_BOARD. Cause (data, `TRAJECTORY` line): physics_mode GrindLockDist is 1.35 m in Easy, 0.9 Normal, 0.15 Hardcore; above 0.5 the selector scores launch variants by grind penalty vs distance and takes one whose centre-of-mass sweep (TrajectoryRadius 0.2 m, aimed straight under the animation COM, the same as TU3 Launch 82D682E8) lands on the edge. The animation COM sits 0.11..0.15 m towards the tail (stock pose x mass fractions; part 0 has no mass), so a nose-towards-the-edge board lands its centre on the edge (boardslide / lip) and only tail ends reach tip slides in Easy |
| Slide flip-outs (90 / N90) | `slide_flipout_cases` (8), run with `--host-skeleton-collision --host-physics-air-board` (with the response on, the default ride line's toe brushes the first planter at tick ~337 and the run drifts ~3 m left of this one; re-authoring that approach is open). The round planter's FS_BLUNT (GrindBackslash 404) in 8 of 8, then the flick: `90_Kickflip` / `90_Ollie` -> ActionGraph `TrickOutOfTipSlashGrind.At90.TrickFrom90Tail` (6), `N90_Kickflip` -> `AtN90.TrickFromN90Tail` (2) (`--action-trace`). Since the board offset owners all 8 run out on the drop off the planter (deck closing ~4.8 m/s); `--host-root-board` (the root reading the pre-offset board) brings the two `90_Ollie` landings back. Not investigated further |
| Nate pop (2026-10-31: REPRODUCED for the tester's mate's real-game line (dark catch -> darktolight heelflip -> tail grab -> tail-manual landing -> ollie 4 ticks later): the recomp nate-pops it on all 3 replays (103 x4 -> 200 PhysicsAir, 60 ticks air) and the port now does the same (103 511 -> 200 515 -> 201 516, pitch / height within ~1 deg / mm) after two listing fixes: the animation service's 4-node / 3-blend pool (82D186F8 collapses the oldest blend, 82B97F50 sizes it) and the take-off root update keeping the previous tick's heading (82BE0318 runs in the selected state's update, player slots 9 -> 11 / 12). Mechanism: the ollie's first frame still carries the landing blend, the frozen heading aims the 103 target ~60 deg off the deck, the board swings up and leaves the ground before the jump attribute. See HANDOFF (44). 2026-10-30: the real game, given the tester's exact inputs for the tutorial line, also keeps the manual / revert board at 5.5-15.7 deg and pops a normal 1.47 m, matching the port; see HANDOFF (43)) | Tutorial video (3:25-3:26) inputs, decoded from its 60 fps controller overlay: a late heelflip flicked late (L_F_Heelflip, landing ~14 ticks after its last point) landing into a nose manual (right stick ~0.7 up), the manual revert SlideFs180 (left stick) at the landing, RB held, N_360Hardflip out of the manual; the board stands nearly vertical in the manual (35 -> 80 deg pitch) and at the pop; ~0.77 s air. Port (scratch cases, Easy): a late flip whose clip ends 2 ticks before the landing lands into `NoseManual.Holding.Cycle`; one tick later the animated board is still rolled past 45 deg (Processed2472 bit 15) at contact and the closing-velocity check (82D90AB8, trick thresholds) asks for a run-out; the rest of the line works (NoseManualRevert.Fs -> RevertGround 102 -> PhysicsGround -> GroundAnimation pop 3.75 m/s -> KnownAir 49 ticks = 0.82 s -> DarkCatch -> InAirDark), but the manual pitch stays ~6 deg and the board never stands up, so nothing like the video's pop. Same flow with the collision response and PhysicsAir board below (no compliant skater contact and no PhysicsAir on this path). Phase 3 (2026-10-29): the manual / ground-riding chain was audited against the listing and matches TU3 (README "Manual controller audit"; only the noise time input changed, `--host-manual-noise-time`): its target is ground-relative and at most 24 deg (30 braking), so it cannot stand the board up; port nose manuals reach -5 deg after 18 ticks and settle at ~-17 deg. The barely-land window is unchanged (flick at 188 lands, 189+ runs out). Open: what TU3 does at the delayed landing itself (the rolled board at contact, bit 15 / the closing check) |

## Port bugs fixed during the audit (TU3 listing)

- Pop on the first ground tick after a spun landing (2026-11-07, user video + pad recording; `pop_after_spin_cases.txt`).
  A ~250 deg body spin landed into NoseManual and N_Laserflip popped on the next tick: the board whipped round ~180 deg
  (deck yaw 77 deg in one tick). Take-offs keep the previous tick's heading (the nate-pop fix), but the port's landing tick
  kept the AIR heading, because it does not re-derive there (its reckoning is still the air one on that tick; HANDOFF "OPEN
  (landing half)"). RECOVERED: TU3's selected ground state runs 82BDF530 on the landing tick, which sets Skeleton+16417;
  82BE0318 then derives the heading from the board heading Skeleton11760 alone (AngleBetweenVectors to +Z about +Y,
  XMVectorSinCos), no reckoning. FIX (`main.cpp` after set_state, `skeleton_root.hpp` rederive_heading): on a landing tick the
  stored heading becomes TU3's re-derived one while the tick's root keeps the old order. Result: the 103 target sits 22 deg
  off the deck at the pop (the animation's own change since the landing) instead of ~130, deck at most ~26 deg/tick.
- Air mount hand-back (2026-10-29; README "Off-board" -> "Air mount hand-back"). (1) BoardGround 82C07D20 skips a
  board contact whose other body has the board's entity (Body+32, 82C07F38..7F4C). The viewer counted the rider's
  feet on the released board (group 7) as Collision 3472 / 3475, so KnownAir landed 0.05 s after every air mount
  and a late flip ran out. (2) PhysicsAir Enter's Request(7) + Request(6) and KnownAir Enter's Request(7)
  (82D343A0..343C0, 82D352F4..352FC) now run, so the Biped collision policy ends at the mount. fix_cases:
  `d_airmount_lateflip` lands a late kickflip after an air mount (before: lost to a mid-air "landing");
  `c_cannonball_early` lands once (before: a contact landing 1 m up and a bounce); in `d_airmount_lateflip_short`
  the flip now starts and is still turning at the real landing (WipeoutGround, request 2). Before, it ran out at once.
  Matrix (PAR=1): misc, darkslide and bank_spin summaries are identical with and without the HOST flags. Only
  off-board board speeds after run-outs differ. The original fix_cases are unchanged. Board retrieval (teleport to DistanceForMountedReturn, the 0.1 s
  mounting pull, TargetPositionWithVelocity) was checked and matches TU3. The cannonball's speed gain was not found:
  `c_cannonball_late` mounts and rolls away at about 4.9 m/s, and `c_cannonball_too_late` wipes out as TU3's
  graph does. `--host-board-own-contacts --host-air-collision-request` give the previous behaviour.
- Skeleton collision publication and the collision response (2026-10-29; README "Ground riding",
  "Collision response"): ProcessData 82BD8E54..8E88 publishes Processed2472 bit 17 (SkeletonCollision+4070,
  a compliant skater part touching the world) and Processed736 (Skeleton16272 while +4077); 82D944E8
  (transcribed from its listing) now answers in PhysicsGround, GroundAnimation, SlideGround and PhysicsAir
  and RevertGround leaves on bit 17. Before, nothing published either input, so 82D944E8 never answered.
  Effect: a foot or leg against a wall / kerb side pushes the board away at 1 m/s (tag 15, replacing that
  tick's riding forces). 24 of the 37 scripts change (all exit 0, 0 diagnostics); most share one toe contact
  on the default ride line (script ~tick 280..350, part 15 / 19 against a face with normal
  (-0.97, 0, -0.25)), which ends several flat runs in `RidingIdle.Bumped`. Matrix: flips 30/30 still land
  with 0 wipeouts (8 more end Bumped on that face); switch / misc / drop / air cases keep their nodes (air:
  the late flips / grabs now end Bumped); bank / grind / darkslide cases keep every grind family, only end
  phases move (grind_cases g_245_p, g_250_0, g_250_p, the last no longer bails; bank_spin b_240_0_L18;
  darkslide two step-off / wipeout swaps); `ledge1504_cases` 18/18 now bail with no
  grind and `tipslide_cases` change (BF_BS_5_O / BF_BS_FEEBLE / no grind instead of BS_TAILSLIDE): their
  spawns rest the skater's foot against the ledge side (part 19, normal (+1, 0, 0) from script tick 79),
  so the board is pushed away before the ollie; `slide_flipout_cases` reach the planter differently (no
  FS_BLUNT, ride away). These setups need re-authoring with the skater clear of the ledge.
  `--host-skeleton-collision` restores the previous results.
- PhysicsAir Update tail and UpdateSkateboard (2026-10-29, 82D349A4..34A48, 82D34AB0): on the COM
  trajectory the skater is placed by 82BDE600 at the stepped trajectory position (six off-board scripts
  change: their 500 / 501 -> 200 exits are on it), and off it, within 12 frames of a GroundAnimation launch,
  every board body's velocity is CalcVelFromJump (trick_tour's pop shuvit 201 -> 200 -> 201: one tick,
  speeds change in the fourth decimal). `--host-physics-air-board` restores the old PhysicsAir.

- Riding board after a remount (tools/deck_viewer/README.md): PhysicsGround Enter 82D37538 calls
  SetStandard 82C03AF8 first; the viewer ran only its angular drag, so a remounted board kept the
  released group 7 and SkateboardFriction (ollies bailed, manuals sped up).
- KnownAir Exit's RestoreVelocity 82D35998 (README "State selection and KnownAir"): every landing into
  PhysicsGround now takes the trajectory's tangential velocity (LandingSpeedScalarVsGroundNormalY
  downhill); flat-ground landings keep their takeoff speed instead of the hook-driven air's leftovers.
  Two of the seven sketchy / bump flip landings became clean.
- PhysicsGround Enter's LandingOnDeck exit force (README "Hippy landing back on the board"): the hippy
  jump's landing on the board now gets the TU3 type-19 skateboard force (physics_feet +280 / +284).
- UpdatePredictedSkateboardPos 82D38630: each PhysicsGround tick adds the queued forces' tangential step to
  the board prediction (Skeleton16112) the skeleton correction measures against (the hook-body half is not
  mirrored). Physics changes only in the third decimal; all scripts stay clean.
- Air dismount revert (README "Air dismount revert"): AnimOut 10932 bit 28 / 10800 now reach the KnownAir
  root and the LandingOnDeck root; grab + Y from the FS grab turns the skater 180 degrees over the dismount.
- KnownAir apex latch (82D36590): KnownAir+208 now latches when the deck starts falling, so the grind air
  assist can engage after the apex as in TU3.
- KnownAir grind air assist (README "KnownAir grind air assist", `grind_air_adjust.hpp`): GrindAirAdjust 82D34FE8 /
  82D712E0 (82D718F8, ProjectPoints 82D71430, 82D71F40, SelectContactPoint 82D721A0, SelectGrind 82D723D0,
  82D724E8, 82D72610, UpdateAngle 82D72810, 82D71D50, 82D71BB0, Settings 82D72B40), Skeleton::UpdateGrindAirAdjust
  82BDCFB0, UpdateSkateboardOffsetTransform 82BDD630 and SkeletonIK::AddOffsetTransform 82BF1C68, the KnownAir
  start / activation / reset and the targeting-grind foot collision disable (82D35D38). The selector's grind lock
  now turns and shifts the board into the nearest grind in the last 4..9 ticks of the air. Of the 37 scripts only
  `boneless` changes (its planter 5-0 rolls away instead of the landing-angle wipeout); every script exits 0 with 0
  graph diagnostics. `--host-grind-air` reproduces the previous logs.
- ProcessData DangerZone (82BD8CB0..8D2C, every tick before the offset owners): |X.y| of the animated board
  (Skeleton12624, drive frame 0) above 820C6AE4 (0.71) now sets Processed2472 bit 15 on top of the graph's
  DangerZone attribute, so the grind air assist stops during a roll, grind acquisition is disabled and the
  other readers (jump latches, CalcSuggestedState's GroundAnimation pick, the wipeout ground filter) see it.
  Flip scripts and every grind case are unchanged (the attribute already covers the flips); six off-board
  scripts shift slightly through the wipeout ground filter (the carried board tilts past 45 degrees) and all
  still end riding. `--host-danger-zone` reproduces the previous logs.
- The other board offset owners of ProcessData (README "Board offset owners", `board_offset_owners.hpp`, Claude
  2026-10-29, from the listing): UpdateOffboardAdjust 82BD8F10 (500..502: GetIKHandToAnimHandMapping 82BF1A78, the
  carried board follows the animated hand), UpdateLandingOnSkateboardAdjust 82BDCC28 (2476 bit 8 without bit 16: the
  animated board turns onto the physical one in the last 0.16 s before landing on the deck; translation y negated as
  in TU3) and UpdateLandingAdjust 82BD9028 (a COM-height spring after ground / manual / grind / coffin landings), in
  TU3 order around the grind air assist; Skeleton10960 from the post-offset drive frames; and two readers of the
  post-offset drive frame 0 the viewer had on the record's board part: the skeleton root (Skeleton11728, 82BD8DEC ->
  82BE0318) and the wipeout deck error's board target (Processed+0, 82BDDB5C -> 82D909B0). 37 scripts: all exit 0
  with 0 diagnostics, 22 change (hippy_jump 3.76 instead of 4.18 m/s, the walk / throw remounts hop once more,
  ride_ollie_kickflip 0.86 instead of 1.15 m/s; the rest mm / hundredths). Flips and tipslides unchanged; 7 grind
  cases change (landings after grinds compress instead of bouncing; `b_240_0_L18` no longer bounces into
  BF_FS_OVERCROOK / BS_FEEBLE, the matrix's only BS_FEEBLE; `g_240_p` lands instead of wiping out).
  `--host-offset-owners` reproduces the previous logs. Still HOST: the copy's readers Processed2768 / 2468 bits
  11..12 (82BD8E14..8E50); the hook-body half of 82D38630 needs Part::SetTransform 82BD4318 + OrthoNormalizeRotation
  825C5710 on the hook part (not ported).
- Grind tricks and the mirrored stance (Claude 2026-10-29, the user's play-test bugs; README "Grind tricks (GrindTrick
  202)" and Off-board "Mirrored stance (Processed2476 bit 2)", `grind_trick.hpp`, TU3 listing only). A darkslide
  flip-out (DarkSlideTrick, GrindTrick attribute -> Processed2484 bit 20) selects PhysicsAirSecondary 202 =
  PHYSICS_STATE_GRIND_TRICK (vtable 82327174: Enter 82D335F8, Update 82D336F8 / 82D33928, UpdatePostPhysics 82D33A70,
  Exit 82D33678), which the viewer did not run: it kept the grind state under the flip-out and the board went
  nonfinite (crash). Now ported: GroundAnimation's reckoning with the heading turned by the motion trajectory, the
  fast animated board on the angular-only hook, the surface wheel material and collision response / drag, the
  82D8F918 check (opposing contact x2 until 4 ticks without contact, then x0.5) and the deck velocity steered to 1.26 x
  the trajectory velocity; FilteredState 82DE5BA0 maps 202 to Air (the viewer kept the grind category, so the clip's
  end went back to the darkslide cycle). `fix_cases` a_dslide_out_330 / _345: crash -> 405 -> 202 (19 updates, board
  up.y -0.96 -> +0.86) -> 200 -> 201 -> PhysicsGround `Land.Normal.Spin`, ride away. Separately, Processed2476 bit 2
  (82DB4524..4530 <- AnimOut 10370, the mirrored stance) was never in the viewer's flag word, so the Biped root
  (82BDE060) was not re-mirrored while its Enter frame Processed192 (82BE3650) was: switch / fakie dismounts turned
  the root 180 deg (pose error 0.97 / 0.99 -> request 18). `fix_cases` b_switch_dismount / b_fakie_dismount now stand
  (first-tick pose error 0.0006), b_switch_remount rides away. 37 scripts and the darkslide / bank_spin / tipslide /
  misc / switch matrices are identical with and without `--host-grind-trick --host-mirror-2476` (none reaches 202 or a
  mirrored dismount).

- Pops out of a manual too high (user playtest 2026-10-29, "popping"): the viewer's 82D93618 input never carried
  Processed2484, so TrickFromManual (bit 0x800, graph attribute 37) could not select physics_mode +64 (Easy 1.53 m)
  as the minimum target height and every manual pop went to the flat-ground 1.71 m from a lower start COM. Now
  passed (with Processed2488); nose-manual pops 3.20..3.30 m/s instead of 3.58..3.67, deck rise ~15-20% lower.
  37 scripts unchanged (none pops out of a manual). `--host-manual-pop` restores the old input.

## Odd outcomes traced to TU3 (not changed)

- 360PopShuvit takeoff flickers GroundAnimation -> PhysicsGround -> GroundAnimation: is-animated
  82BDC6C8 compares the animation board's Z.y (Skeleton+12656, filled by ProcessData 82BD8BD8..8CAC from
  this tick's output) with MaxDeckZAxisYForAnimatedDeck 0.02; the shuvit clip crosses it (-0.020, 0.011,
  0.082), and the PhysicsGround tick re-seeds the heading from the mid-spin board (82BDF550), offsetting
  the landing ~12 deg.
- The authored L_FS_Shuvit trace is also recognized as Heelflip on the same tick; the ActionGraph
  LateFlips list maps Heelflip (listed first) to L_F_Heelflip.
- A dark catch landed on flat ground runs out: OnGroundDark's only exits are jump-out, run-out, grinding.
- Body flips started late under-rotate: the flip speed comes from the KnownAir collision time at entry
  and the FlipSpeedSmoothingFactor ramp.
- Manuals tilt slowly and never past 24 deg (30 braking): CalcManualEffect 82C047F0 accumulates ManualScalar_D
  (-0.8) into the persistent correction (a spring back to the entry angle) while P acts on an error clamped to
  MaxAngleDiff 0.1, and its frame is Reckoning 752 / 784 (ground normal 1216, heading Processed96). Port nose
  manuals: -5 deg after 18 ticks, ~-17 deg after ~40. The pitch anti-flip is off while Balance is held.

## Open

- The other board offset owner of 82BDD630 (Skitching 82D4A0C0); head tracking; the hook-body half of 82D38630.
- Grind coverage in the map: the grind selection is differential-tested (README "Grinds": 50-50, boardslide,
  tipslide, 5-0, backslash, darkslide families) and every family is now reached in the map (Results): 50-50,
  5-0, smith, salad, nosegrind, feeble, crooked / overcrooked, willy / overwilly, board, lip, BS / FS tailslide,
  BS / FS blunt, BS darkslide, and the tipslide drop-in. Noseslide and noseblunt (the nose end of the tipslide and
  backslash families) are reached in Hardcore only (Results). The tip contact is TU3's (82C20130, checked against
  the listing: index 0 is the +Z / nose end, the nose wins a tie, during 402 / 404 Processed2468 bit 0x200 picks
  the end). In Easy the grind lock magnetism (GrindLockDist 1.35 m) puts the centre of mass over the edge, and the
  measured animation COM sits 0.11..0.15 m towards the tail (`--pos-trace` "in deck frame"), so the board centre
  ends towards wherever the nose points: nose-towards-the-edge lands a boardslide / lip, tail-towards a tail
  slide or blunt. Every link is checked against the listing: the KnownAir root pins Skeleton+10960 to the target (82BDE7B8),
  which SkeletonState::UpdateAnimRecord 82BEBF88 fills each tick with the 24 animation-pose part positions x the
  record's mass fractions (+4656), exactly the viewer's animation COM; the selector aims straight under it (Launch
  82D682E8); the lock distance is physics_mode data. Stronger Easy turns on the parallel kerb (36 cases, left
  0.8 / 1.0 for 8..16 ticks) give FS_LIP 12 and FS_BOARD 4 (centre on the edge) and 50-50 / 5-0 otherwise. So the
  port predicts no Easy noseslide from these approaches; whether real Easy play reaches one is not verified
  without the game. Nollies behave like
  ollies; the scripted fakie runs lose speed after the 180, veer and never pop at the coping (no switch push). The grind_ledge
  planter is overshot in Easy (timed for Normal). `--grind-edges R` lists grind primitives near the spawn and
  `--pos-trace N` prints the deck position / velocity / forward and the animation COM every N ticks.
- No comparison against the real game (no recording exists); all evidence is the TU3 listing and data.
