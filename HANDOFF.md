# Shared Codex / Claude handoff

Format version: 1
Updated: 2026-10-29
Updated by: Claude (branch codex/hand-curl-wip)
Checkpoint: branch `codex/hand-curl-wip` (worktree `../cpp-wt-hand-curl`, build `build-vulkan-debug` Release, reconfigured so the private generated sources are found), not merged, not pushed. The fingers now run TU3's blend-pose hand path (research/HAND_ANIMATION.md, tools/deck_viewer/README.md "Hands"): the body clips' LEFTHAND / RIGHTHAND streams pick and blend the SkaterLeftHand / SkaterRightHand POSES on the S3SKTR06 retail skin; `--host-hands` keeps the old HOST curl. The S3SKTR06 helper / twist joints (seat, shoulders, arms) run TU3's presentation function 82474A80 (the crouch "butt out of the jeans" fix, research/HAND_ANIMATION.md "Helper and twist joints"); `--host-helpers` keeps them rigid. Fresh full build, CTest 114/114 (serial), all 36 deck viewer scripts 0 graph diagnostics and identical up to SCRIPT_DONE with the helpers, with `--host-helpers`, with S3SKTR05 and against the hands-only runs. The main checkout's `private/skater-skinned.s3skater` is still S3SKTR05: after a merge regenerate S3SKTR06 there (README "Hands"). Main-checkout state before this branch: local `main` 81090cc (physics work continues there in another session). Camera WipeOut/look-stick, grab objects, getting knocked over, the hippy takeoff TU3 check and the README HOST lists remain open.

## 1. Active task and user instructions

2026-10-29 (Claude subagent, branch `codex/hand-curl-wip`, worktree `../cpp-wt-hand-curl`).

- **Bug.** The user's play test found that with S3SKTR06 the butt pokes out of the
  jeans when crouching (side view, pushing). S3SKTR05 was fine.
- **Cause.** The skin's 12 helper / twist joints were rigid on their physical part:
  L/R ArmTwist, ForeArmTwist, ForeArmTwist1, ShoulderHlp, UpLegTwist and UpLegHlp.
- **What TU3 does** (TU3 listing and the private IDA copy):
  - SkaterPresentation::InitAnimation 82787EA8 loads SkaterPresentationDB.abin.
    Its RIG_TPOSE is the bind, and it looks up 20 bones.
  - Each frame, 8278CBA0 calls 82474A80 before the skinning matrices are built.
    82474A80 runs twist 82475080 eight times, the shoulder helper 82475298 for each
    side and the up-leg helper 824756E0 for each side. Swing is 82474DA8, whose
    axis is not normalised.
  - The ratios come from Attribulator `animation` / `twistbones`: -0.55, -0.5,
    -0.3, -0.9.
- **Ported.**
  - `tools/deck_viewer/presentation_helpers.hpp` (the math);
  - main.cpp `==== helpers ====`: the PresDB bind, slots, ratios, the driver locals
    from the render pose, and the skin joints with their RX2 binds;
  - the RAW decoder now accepts zero-size frame parts, which the PresDB RIG_TPOSE
    has;
  - the `presentation_helpers_units` test;
  - flags: `--host-helpers` for the old rigid look, and `HELPERS_BIND` /
    `HELPERS_WORLD` under `--hands-trace`.
- **Checks.**
  - At rest the helpers sit on the RX2 binds within 0.013, the body joints within
    0.020.
  - Hidden captures compare `--host-helpers`, the port and S3SKTR05. Scenes: push
    ticks 68 and 80, the ollie anticipation crouch at 148, the Biped walk at 165
    (after `--advance-ticks 60`), the kickflip at 378 and a backside grab.
  - Before the port, the seat sags and juts out of the jeans in every crouch.
    After it, the seat and shoulders match S3SKTR05.
  - The captures are in the session scratchpad's `helpers/` folder.
  - The scripts ran 108 times (3 configurations): exit 0, 0 graph diagnostics,
    identical up to SCRIPT_DONE. CTest passed 114/114 serially.
- **Open.**
  - The face joints are still rigid on the head.
  - INFERRED / HOST items are listed in research/HAND_ANIMATION.md "Helper and
    twist joints".
- The interrupted WIP checkpoint (5b6c57a, `research/HAND_HELPER_JOINTS_WIP.md`) is
  superseded and its file removed.

2026-10-28 (Claude subagent, branch `codex/hand-curl-wip`, worktree `../cpp-wt-hand-curl`):
the user reported the fingers stay straight / pointed and that Codex's HOST relaxed curl
did not work; do it from the game's data and code. Codex's state is checkpointed as
9349a20 (HOST curl) and 83a031f (RAW decoder, S3SKTR06 RX2 skin, provisional idle
blend). Found in the TU3 listing / a private copy of the symbol database: every body
clip carries LEFTHAND / RIGHTHAND / FACE blend-pose streams (pose-id keys over its
time); Sk8::Actor::DispatchHandsFaceAnim 82593318 lets the animation tree write a
BlendPoseBuffer (Clip 82D26010, PhaseBlend 82D24F38, BlendSpace 82D23FB8,
TransitionBlend 82B96300, ChannelBlend 82D26928, Mirror 825475C0 swapping the hands)
and SetUpBlendPoseStream 82592C90 runs each hand's program over the hand bank's 62
POSES (fixed SQTs registered by Simulation::InitAnimation 82858810), then adds
rig_TPose (AddSQT). Ported: `animation/playback` blend_pose.* (buffer, writers,
interpreter), `animation/host` hand_animation.* (banks, registration, dispatch), clip
streams in abin.cpp, the RAW compressed rotation (RawDiscretize::QuatDecompress
8258AD20; Codex's decoder was wrong), graph_skater / main.cpp `==== hands ====`
(fingers composed under the body hand bones, RX2 binds). The worktree's active
`private/skater-skinned.s3skater` is now Codex's S3SKTR06 export (reproduced
byte-identically, SHA-256 DC9A254A..39704BC); S3SKTR05 kept as
`private/skater-skinned-v5.s3skater`. Flags: `--host-hands`, `--hands-trace`,
`--inspection-offset` / `--inspection-look` (HOST capture framing). Tests: new
`anim_blend_pose_units`, `anim_data_hands`, `anim_hand_animation_stock`; root CTest
113/113 serial (a parallel run once failed animation_pose_stock, the known flake, and
segfaulted rendering_scene before the HOST curl guard fix); the 36 scripts x 3
configurations (S3SKTR06 retail, S3SKTR05, `--host-hands`): exit 0, 0 graph
diagnostics, logs identical up to SCRIPT_DONE. Captures (hidden) in the session
scratchpad `hands/` folder: retail vs `--host-hands` close-ups (grab, kickflip, push,
riding, standing / carrying the board) and `ollie_grab_retail*.mp4`. HOST / INFERRED
items: research/HAND_ANIMATION.md "Viewer port and provenance".

2026-10-28 (Claude subagent, branch `hippy-fix` from d188dfc, worktree
`../cpp-wt-hippy`, build `../hippy-build` (Release, build-vulkan-debug's options),
not merged; junctions removed): the user reported that in the hippy jump "your
feet come off the board before you actually go up". Measured with the new
`--hippy-trace` (heights above the deck): the last 100 tick 185 has the feet at
0.044 and the hips at 0.636; from the first 503 tick the whole crouched skater rises
with the trajectory (feet 0.095 / 0.145 / 0.187 at ticks 186..188) while the legs
extend only 0.5..3 cm per tick. The reference does the same: the 503 skeleton
(82BE0858) puts the animated COM on InitTraj's ballistic trajectory, which starts
at the physical COM with the full launch velocity; Enter's clear_ik keeps the feet
off until time_to_land < 0.2; the graph's Into state raises HippyJumping at its
first tick and blends B_HIPPYJUMP_INTO in over 0.1 s from the crouch. A new private
harness research/private/hippy-ref-stage (copied to the main checkout) replays the
viewer's dumped takeoffs through read-only skate-core: identical positions / roots
at every 503 tick, so the takeoff itself was not changed. One real deviation on
this path was found and ported: the ProcessAnimAttributes 82BDA0D0 suffix's
HippyJumping strength (jump_strength = TrickHeight; the viewer launched every
hippy at strength 0 = the MINI height). Now `research::process_jump_attributes`
(src/ollie_graph.cpp, graph_skater; off with `--host-offboard`): strength 0.4615,
launch 3.55 -> 3.91 m/s, COM apex 1.35 -> 1.49 m above the deck, hippy_jump.txt
503 185 -> 229 (was 224) and 345 -> 389 (was 383). CTest `hippy_jump_vs_rust`
(20,004 jump passes, 2 entries, 88 updates, 0 mismatches); root CTest 116/116 in
`../hippy-build` Release; all 34 scripts 0 graph diagnostics and unchanged state
sequences, only hippy_jump's log changes (`--host-offboard` identical). README
"Off-board" paragraph "Hippy takeoff" has the per-tick numbers. If the real game
keeps the feet down longer, the cause is outside the recovered path (none of the
HOST items runs at the takeoff); a hardware / IDA check of 82BE0858's COM input
and the Into blend would be the next step.
2026-10-28 (Claude subagent, branch `surfaces-port` from d188dfc, worktree
`../cpp-wt-surfaces`, build `../surfaces-build`; not merged, junctions removed):
TU3 SURFACE TYPES in the deck viewer, replacing the HOST "always smooth". New
`tools/deck_viewer/surfaces.hpp`: the wheel surface vote 82C08818 -> Collision+16
(FillPhysOut 82C02FE0) -> the next ProcessInput's state variant override
(82DB4484..4514) and SurfacePhysics 82D86018 -> Processed2540 / 2544 / 2552, which
select the ground profile (PhysicsGround / GroundAnimation / Revert / Slide settings
and wheel material, Slide's power-slide surface); the special-surface writer
82DB8120 (surface 6 -> State69 teleport, 9 / 12 -> State65 wipeout, water ->
Collision 3481 / 28 -> Processed2488 bit 30 / 2924 for WipeoutGround's water path);
the FilteredState stairs counter; LandingOnDeck's 2540. RECOVERED from the TU3
listing (the Rust reference never writes its `surface_default_mode`, so it always
selects smooth): Processed2540's input is PhysOut+24 (collision record) +16, see
README "Surfaces". main.cpp / graph_skater.* / CMakeLists edits are in `==== surfaces
====` blocks; `--host-surfaces` reproduces the previous logs on all 34 older scripts;
`--surfaces-trace`. CTest `surfaces_vs_rust` (private research/private/surfaces-ref-stage,
copied to the main checkout's research/private: 132,416 records, 1,076,520 words, 0
mismatches), `surfaces_rust_tests`, `surfaces_stock_settings`; root CTest 118/118 in
`../surfaces-build` Release. With surfaces the 34 older scripts keep their state
sequences and 0 graph diagnostics (the planter rims north of the spawn are rough;
only carve_after_PopShuvit's speeds move by <0.03 m/s); no re-timing. New scripts
(HOST placements): `surface_water.txt` (drops onto the water channel: 100 -> 300 by
State65, the water path, teleport, then 201 -> 300 by KnownAir's water probe) and
`surface_grass.txt` (the veryslow lawn: one push peaks at 3.6 m/s and the board
stops on the slope; smooth rolls to 9.7 m/s into the wall). Open: the respawn ground
category (the parallel respawn port can use `surfaces::choose_surface`), GrindTrick
202, audio.
2026-10-28 (Claude subagent, branch `respawn-camera-port` from d188dfc, worktree
`../cpp-wt-respawn`, build `../respawn-build` Release; not merged, its junctions are
removed): the TU3 respawn checkpoint history and the camera subject off the board.
New `tools/deck_viewer/respawn.hpp` (skate-core player/respawn.rs History; skate-game
respawn.rs Scene / settings / heading, offboard/contact_queries.rs, input_teleport.rs
horizontal_spawn) and `include/skate3/camera_compass.hpp` (compass headings 6 / 7 / 8
exact, the subject transform selection, the effective skeleton root). main.cpp
`==== respawn ====`: observe every tick, Teleporting 702's request takes
History::automatic, the reply carries Processed1536 / 1600, the teleport places the
deck at horizontal_spawn(checkpoint) and resets the physical skater to the animation
pose; State77 (Processed2496 = 500) for an off-board checkpoint. `==== camera ====`:
the TU3 camera subject in category 500 and in HandPlant 600, the Low graph's OffBoard
branch and OnBoard HandPlant state in `camera_rig.cpp`. Flags `--host-respawn`,
`--host-offboard-camera`. CTest `respawn_camera_vs_rust` (private harness
research/private/respawn-camera-ref-stage, copied to the main checkout's
research/private): 90,548 records, 2,433,682 words, 0 mismatches; root CTest 116/116
in `../respawn-build` Release (serial; one parallel run had animation_pose_stock fail
and pass on rerun). All 34 scripts: 0 graph diagnostics; 33 log identically up to
SCRIPT_DONE with and without the two flags; the on-board camera trace is unchanged
(trick_tour 1,260 / grind_ledge 700 frames identical). Cross-check: with the flags 33
scripts also match the main checkout's build-vulkan-debug exe; hippy_jump differs from
that exe (landings 229 / 389) but matches the README's d188dfc values (224 / 383), so
that exe predates the final off-board merge (rebuild it). Result:
`wipeout_bad_landing` now respawns at the bail spot on the stairs (surface 8 =
off-board checkpoint), SpawnDismounts, and (OPEN, see README "Wipeouts") the Biped
entry starts at ~13.8 m/s and wipes out again (ids ... 300 702 100 500 501 300); on
foot the camera follows the skater (offboard_ground); the hand plant uses
handplant_fs. Details, HOST lists and script results: README "Wipeouts", "Off-board"
(Camera off the board), "Plants" (Hand plant camera).

2026-10-28 (Claude subagent, branch `retime-scripts` from 9b3612a, worktree
`../cpp-wt-retime`, not merged; only `tools/deck_viewer/scripts/*.txt` and the
README / HANDOFF text changed, its junctions are removed): the deck viewer test
scripts were re-timed after 87e34e4 (BoardGround contact flags, so the game's
ground speed model runs). Checked against the main checkout's build-vulkan-debug
viewer; `--host-board-contacts` shows the old behaviour. Ticks below: file ticks
for the script edits, log (lab) ticks = file ticks + 60 for the results.
Re-timed (selected ids new, was): `revert_after_180` first stick point 272 ->
260 and `lflick` 284 -> 272 (the fakie roll goes Turning.Switch.NoPush at tick
343, which has no Revert transition): 200 201 100 103 201 100 102 100 (was no
102), Revert.Fs 334, 100 -> 102 at 337, 23 updates, 3.13 -> 1.85 m/s, -> 100 at
360. `wallride` kick turn 13 -> 9 ticks (13 now turns ~16 deg, was ~8), crouch /
pop 568 / 598 -> 545 / 575: 200 201 100 103 201 100 200 201 100 201 100 (was ...
103 201 100 300: past the wall, a wipeout on the ground), PhysicsGround on the
wall at 673, 12 contact ticks, wall jump 686, landing 703. `wipeout_bad_landing`
turn 41 -> 37 ticks: 200 201 100 103 201 300 702 100 200 201 100 (was it rode
away), WipeoutGround 441 from KnownAir (reason 0, regional force; the old header
/ README said reason 6, which does not fire on this line), Teleporting 727,
riding again. `grind_ledge` both crouches and ollies 11 ticks earlier (279 / 309
/ 384 / 414): 200 201 100 103 201 401 403 701 200 201 100 (was 401 403 701 403
701 200 103 200 201 100: the 5-0 ended at tick 472, before the ollie), 401 at
421, 403 at 452, Takeoff.FromGrind 475, grind pop 479, landing 516. `footplant`
6 ticks later (296 / 326 / 344 / 352): 200 201 100 103 201 601 201 100 (was ...
601 201 401 701 200 100: the release landed back on the ledge as a 50-50).
Rechecked and left alone (same state sequences or cleaner, 0 graph diagnostics,
the header still holds): `pop_strength` (pops of strength 0.2 and 1, 200 201 100
103 201 100 103 201 100; the old-flag run bounced on the ledge and grinded),
`ride_ollie_kickflip` (ollie, kickflip, clean landings, no ledge grind),
grind_rolloff, carve_after_Ollie / PopShuvit (both still end up in the planter
grinds, as before), shuvit_push (the second push is interrupted by a Bumped
against the planter at tick 388, then pushes on), trick_tour (nine tricks, one
200 hop), boneless, handplant, powerslide, push_ollie_kickflip_tre180 (kickflip
pop strength 0.89), carve, manual_roll, pivot_left, steer_left, spin180_*,
air_*, kickflip_camera, fakie_roll. The windows are narrow (wallride 22..24
ticks, wipeout turn 37 only of 34..38, grind_ledge 10..12, footplant 4..8), so a
further physics change will drift them again; README "Wall rides", "Wipeouts",
"Grinds", "Slides and reverts" carry the new ticks.

2026-10-28 (Claude subagent, branch `wallride-port` from 2d6dd41, worktree
`../cpp-wt-wallride`, not merged; its junctions are removed, build dir
`../wallride-build` can be deleted after the merge): the TU3 WALL RIDE feed is
ported into the deck viewer. New `tools/deck_viewer/wallride.hpp` (wall line
82C01F10 + the sixth StartBoard query, contact response 82D93DF0, the wall-jump
launch packet and Ground Exit restore, BoardToolkit filtered normal 82C013F0 ->
Processed576 for the pop, board_reports collect, RidingOutputs = BoardGround
82C07D20 with the wheel lines and the wheel angular drag 82C08634), wired in
`main.cpp` / `graph_skater.*` (delimited `==== wallride ====`; also
`TrajectoryWorld::ThinLineHit` gained `position`). An ollie at a wall: the
selector scores it (Air 444), KnownAir lands the board on it, PhysicsGround rides
it on the BoardGround wheel normal with the anti-gravity force, the auto jump
(82D38800 animated branch, Ground316 -> FilteredState Air and PostInput's
state-frame reset) launches KnownAir. The HOST wheel normal / overall normal
stand-ins (Processed464, Ground80 for push_brake.ground_axis_y and
riding_conditions.surface_up_y, Collision+32) and Processed576 = up are replaced;
`--host-wallride` keeps the old behaviour (all 21 older scripts' logs equal the
previous binary). CTest `wallride_vs_rust` (private research/private/wallride-ref-stage,
copied to the main checkout's research/private: 145,001 records, 2,119,740 words,
0 mismatches), `wallride_rust_tests`, `wallride_stock_settings`; root CTest
106/106 in `../wallride-build` Release. New script `wallride.txt` (curved wall
NNW of the spawn: 100->103->201->100->200->201, PhysicsGround on the wall at
tick 694, 11 wall contact ticks, the wall jump at 707 -> 201 -> landing 724). With the feed 16 of 21 older scripts keep their sequences; five
that cross the planter ledge or the stairs change (carve_after_Ollie,
carve_after_PopShuvit, grind_ledge, pop_strength, wipeout_bad_landing; details
and the measured causes in README "Wall rides"; the wipeout and grinds still
happen). README 141 REF / 39 HOST.

2026-10-28 (Claude subagent, branch `slide-revert-port` from 2d6dd41, worktree
`../cpp-wt-slide`, build `../slide-build`; not merged, junctions removed):
SlideGround 101 (power slide) and RevertGround 102 owners ported into the deck
viewer. New `tools/deck_viewer/slide_revert.hpp` (revert_state.rs: Enter 82D43488,
capture / correction 82D43800 / duration, revert pumping 82D435FC..36A0;
slide_state: Enter 82D3A700 / Exit 82D3A828, angular correction 82D3AB14..AE4C,
sliding force 82D925E0, the UpdateSkateboard 82D3A900 composition; stock settings
from db.big), `graph_skater.*` (Slide / Revert / RevertDir attributes -> Processed
2732 / 2744 / 2472 bit 21; phases slide / revert: ground reckoning, the Slide
steering pair, no revert steering, revert pumping) and `main.cpp` (Enter / Update /
Exit, State66 -> bit 21, State84, Ground wipeout Post; all in `==== slide/revert
====` blocks; `--host-slide-revert`). `script_input.hpp` gains `lflick`. Collision
3475 / 3472 (2468 bits 16 / 17) are REF from the wipeout owner's BoardGround only
while the completed tick ran 102: the viewer's lab-narrowphase stand-in lists the
unloaded deck contacts and ended every revert after one tick. OPEN FINDING (not
changed): the same stand-in keeps the PhysicsGround speed model 82C04F68 off during
ordinary riding (its 2468 & 0x62010000 gate); the global BoardGround flags change
7 of 21 scripts' sequences and every speed (README "Slides and reverts"). CTest
`slide_revert_vs_rust` (private research/private/slide-revert-ref-stage, copied to
the main checkout's research/private: 101,001 records, 5,499,924 words, 0 mismatches),
`slide_revert_rust_tests`, `slide_revert_stock_settings`; root CTest 106/106 in
`../slide-build` Release (serial). Scripts: the 21 older ones log identically with
and without the owner; new `powerslide.txt` (100 -> 101 -> 100, SL_FS_INTO / CYC /
OUT, deck turns 127 deg, 3.48 -> 1.87 m/s) and `revert_after_180.txt` (SlideFs180
after a 180, B_FS_REVERT, 100 -> 102 -> 100, 171 deg in 23 ticks). README 138 REF /
42 HOST unchanged (selector inputs, not observation rows).
2026-10-28 (Claude subagent, branch `plants-port` from 2d6dd41, worktree
`../cpp-wt-plants`, build `../plants-build`; not merged): the TU3 plant states
are ported into the deck viewer. New `tools/deck_viewer/plants.hpp` (Boneless
602 82D4C900 / 82D4C9B8 / launch 82D4CB18; FootPlantManager 82D6FD60 /
82D6F5F0 / 82D6F910 / 82D70070 / Start 82D704B0 / 82D70E40 / Fill 82D71040 and
the KnownAir gate 82D36728; HandPlantManager 82D38430 / 82D37F38 / 82D63D40 /
Launch 82D613B0 / 82D66318 / 82D625C0 / IK 82D633B0; update_plant_roots
82BDEEB8; the ledge filter 82C1F310), wired in `main.cpp` / `graph_skater.*`
(delimited `==== plants ====`: Enter / Update / Exit, the plant skeleton on the
hook, the SkeletonCollision disable counts, Air 446 / 447 / 448, the committed
and State74 bits, the graphs' Air 324 / 320 / 448 / 212 / 208, the plant
attribute flags of every non-contact kind, FilteredState 600 / 601 -> Air, the
handplant's plant reckoning 82D8E1C0) plus `DeckLab::hook_enable_linear_and_angular_soft`
and a script `0 spawn X Y Z` / `--spawn` HOST test placement. `--host-plants`
keeps the old behaviour, `--plants-trace` traces the queries. CTest
`plants_vs_rust` (private research/private/plants-ref-stage, copied to the main
checkout's research/private): 30,097 records, 3,201,254 words, 0 mismatches;
root CTest 104/104 in `../plants-build`. New scripts boneless.txt (100 -> 103
-> 602 -> 201 -> 100), footplant.txt (201 -> 601 on the round planter -> 201 ->
100), handplant.txt (skatepark quarter pipe: 100 -> 600 -> 100); the other 21
scripts keep their state sequences and 0 diagnostics (`--host-plants`
comparison). README 143 REF / 37 HOST, section "Plants" (HOST list: the next
state's driven collision request, the HOST wheel normal in the hand plant gate,
the one-tick-late plant reckoning frame, special surfaces, scoring).
2026-10-28 (Claude subagent, branch `offboard-port` from 2d6dd41, worktree
`../cpp-wt-offboard`, build `../offboard-build`, not merged): the TU3 off-board
owner in the deck viewer, milestones 1 and 2. Getting off (Y), standing,
walking / running / sprinting on foot with the stock biped graph (Biped
controller, cadence, contact toolkit, Ground geometry queries, Ground FeetIK,
the Biped skeleton update and reckoning call), carrying, dropping (LT),
throwing (RT), hiding past MaxDistance and retrieving (LT / the mount) the board
(SkateboardController with its two hand drives in the shared solve), and
getting back on (Mount.Ground -> 200 / 201 -> 100). New files
`tools/deck_viewer/offboard_{types,controller,contacts,possession,air,owner}.hpp`,
`offboard_contacts.cpp`, five CTests `offboard_*_vs_rust` (private harness
`research/private/offboard-ref-stage`, a cargo workspace; 0 mismatches, NaN-payload
pairs counted separately) and scripts `offboard_walk_remount`,
`offboard_drop_pickup`, `offboard_throw_mount`; main.cpp / graph_skater.* /
CMakeLists edits are in `==== offboard ====` blocks; DeckLab / SkaterAssembly
gained volume flags, hook linear disable, hand drives and per-part pair groups.
`--host-offboard` keeps the old behaviour; the 21 older scripts keep their logs.
README "Off-board" (170 REF / 10 HOST). Milestone 3 (same branch): BipedAir 501
(jumping on foot from the Ground launch through the one persistent AirSelector,
consumed at the top of each fixed step; the air mount 501 -> 200), LandingOnDeck
503 and the hippy jump from riding (A + X: 100 -> 503 -> 100 on the landing
manager's trajectory), State63; scripts `offboard_jump`, `offboard_air_mount`,
`hippy_jump`. An off-board Enter now restores the pre-ProcessInput roots before
SetPhysicsState (no script changed). Reference behaviour: a 201 -> 501 kickout's
Enter launch is clobbered by the same tick's requery (README "Off-board").
Milestone 4: the runouts IsRunout leads to need no further owner code (the
stock graph's runout publishes OB_Traj / OB_Air into 500 / 501); verified with
`offboard_grind_runout` (Y on a ledge: 401 -> 500, board let go, remount).

2026-10-28 (Claude subagent, branch `wipeout-port` from 1415864, worktree
`../cpp-wt-wipeout`; fast-forwarded into main, the worktree's junctions are
removed and `../wipeout-build` can be deleted): the TU3 wipeout owner is ported into the deck
viewer. New `tools/deck_viewer/wipeout.hpp` (requests / IsWipeout / IsRunout,
the Ground / GroundAnimation / Air / bad-landing / plant / grind Post / KnownAir
upside-down checks, WipeoutGround 300 and its ragdoll drives, responses and
recovery), `skeleton_feedback.hpp` (SkeletonCollision 82BD4A30 via the contact
spy, pose errors, BoardGround 82C07D20) and `wipeout_owner.hpp` (stock settings,
ragdoll collision modes 7..10 / SetUpNormal, Teleporting 702), wired in
`main.cpp` and `graph_skater.*` (delimited `==== wipeout ====`); DeckLab /
SkaterAssembly gained collision groups, material overrides and the solved
contact rows. Bad landings, grind requests and collisions now reach
WipeoutGround (stock MG WipeOut animations) and the recovery teleports through
702 (MG Motion.Teleport) back onto the board; `--host-wipeout` keeps the old
behaviour. CTest `wipeout_vs_rust` (private research/private/wipeout-ref-stage:
10,606,944 words, 0 mismatches), `wipeout_rust_tests`, `wipeout_stock_settings`;
root CTest 103/103 in `../wipeout-build`. New script `wipeout_bad_landing.txt`
(stairs, reason 6 at 5.30 m/s); `push_ollie_kickflip_tre180` ended in a
reason-3 wipeout with its old timing (its 360 flip landed on the planter's
sloped edge, deck error 1.109 > 1.1 rad and rising), so the demo's kickflip and
360 flip were moved 10 / 20 ticks earlier and land on the flat; every other
script keeps its sequence. README: 138 REF / 42
HOST, section "Wipeouts" (HOST list: checkpoint history, MoveBoard / Wipeout16,
water, external / living-world impulses, LandingOnDeck, off-board runouts).
2026-10-28 (Claude, user away: "continue with grinds also add to the agenda get
manuals, pivots/skitching ... make pop height correct ... relook into the
animations, they are really close but something feels off"):
- Render pose: the viewer skins the character like TU3's physical pose worker
  82DB95E8 (render_pose.rs / skeleton_output): evaluated animation for every
  bone, the 24 solved parts on their mapped bones, mapped locals against the
  nearest physical ancestor, hierarchy recomposed (detached root 0). All 35
  skin joints map to hierarchy bones; bind = RIG_TPOSE through the rig-part
  transform (rig parts match within 1.2e-7). --host-skinning keeps the old
  rigid part skinning. Visible change: neck/head follow the animation.
- Physics mode: Normal by default (TU3 reset 82590028 requests mode 1);
  --physics-mode easy|normal|hardcore. Supersedes "the viewer runs Easy" below.
- Pop height FIXED: 82D93618 measures current height as (COM - Processed480) .
  Processed544; the viewer passed the deck centre and world up. Now the ground
  history's previous ground position (PlayerInput1200) and Reckoning96, so a
  full flat pop is ~3.4-3.5 m/s (was ~3.9), quick flick ~2.4 (was ~3.0), air
  ~46 ticks. Surface speed 2656 is the ground-plane deck speed. HOST still:
  Processed576 (BoardToolkit filtered normal192) = world up (only matters on
  slopes); the --host-air-owner pop site keeps the old stand-ins.
- Deck wobble (82BF2E48/2F18/2FB8, tools/deck_viewer/deck_wobble.hpp, CTest
  deck_wobble_rust_tests): landing from an air category rolls/squishes the
  drawn deck for MaxTime 1 s and tilts the trucks (DebugViewer::set_board_wobble).
- Skeleton error correction (82BD83E0 / 82BEC2C0, correction.rs): the drawn
  skater's parts 1..23 move by the deck prediction error (up to ~3 cm at
  landings); render only.
- Known issue (pre-existing, seen in scripts/pop_strength.txt second pop): a
  full pop with the tail still down (boardZ.y 0.69) goes 201 -> 100 after 3
  ticks, then re-pops 448 -> 451 and flies normally. Not chased yet.
- Foot IK merged (branch foot-ik a227dff, tools/deck_viewer/foot_ik.hpp; see
  the agent's paragraph below). Post-physics order now follows render_pose.rs:
  correction into record parts 1..23, deck wobble into record part 0 (and the
  IK board while it samples), then the IK passes; the drawn correction skips
  parts the IK rewrote.
  Merged scripts: trick_tour sequences/landing ticks unchanged, pops within
  0.006 m/s. pop_strength's last landing now touches one wheel 4 ticks early
  (482), bounces 5 ticks, lands 488 (was a clean 486): the IK-posed feet change
  the deck attitude; the landing IK adjustment (landing_on_deck
  calculate_accurate_ik_offset) is still HOST.
2026-10-28 (Claude subagent, branch `foot-ik` from 558a393, worktree
`../cpp-wt-footik`, not merged): skeleton IK / foot IK ported. New
`tools/deck_viewer/foot_ik.hpp` (skate-core animation/foot_ik: GeneralUpdate
82BDCA38's six stages, two-bone 8296F8C0, PostWipeoutCheck IK 82BF0680 /
82BF0C28 / 82BEDC10; skate-game physics/foot_ik.rs + foot_ik_queries.rs),
wired in `main.cpp` (IK drive frames into `update_animation`, post-physics
leg re-solve after `lab.tick`, toe line tests) and `graph_skater.*`
(pose_globals, Processed2560 contact bone, contact-event 2468 / 2472 bits,
DisableFeetTargetIK, REF support failure + toe positions). `--host-foot-ik`
reproduces the previous binary's logs exactly. CTest `foot_ik_vs_rust`
(private Rust trace research/private/foot-ik-ref-stage, 2,794,000 words, 0
mismatches), `foot_ik_rust_tests`, `foot_ik_stock_settings`; root CTest 96/96 in
`build-footik` Release. Scripts: state sequences unchanged, pops within
0.005 m/s, ride_ollie_kickflip 2nd landing 2 ticks earlier, shuvit_push 2nd
push ends 4.95 m/s (was 5.59: the push leg's ground contacts change). HOST and
evidence: tools/deck_viewer/README.md "Skeleton IK (foot IK)". Merge note:
main's later deck wobble (32a799b) should become the post-physics board when
sampled, and render_pose.rs runs the skeleton correction before the IK pass.
2026-10-28 (Claude, branch ground-port, for the coordinator to merge): PhysicsGround
ordinary riding ported into the deck viewer: manuals and kick turns / pivots now
behave on the physics. New tools/deck_viewer/ground_riding.hpp (skate-core
physics/manual CalcManualEffect 82C047F0 + manual entry 82D376F4 / 82D37960,
heading torque 82D92CF8, SpeedWobble 82C0DBE8, foot forces 82D931E8, speed model
82C04F68, slide friction 82D92970, pump force 82D933D0, straighten 82D92B60,
anti-flip 82D94190, braking / linear drag / push 82D94AE0 / 82D94A20 / 82D948B8,
propulsion, the 82D39338..82D39A18 corrections, PhysicsGroundState, FillPhysOut
82D3A388, the UpdateSkateboard 82D38800 composition, Enter / Exit motion) and
DeckLab ground services (force queue 82C03EF0 / 82C03718 with DeckForceYOffset,
82C07000, 82C075B8, the 82D389DC ground torque, SetLinearDrag 82D9CD60, mass sum
82C06F58, part velocities, truck bases, wheel material). main.cpp runs Ground
Enter / Update / Exit and GroundAnimation's non-jump forces / Exit 82D33DB8 in
game_owner_tick; the graph skater runs the steering prefix with the wobble and
publishes the ground attributes (Spin, Brake, RawTurn, ManualBrake, NoInput,
brake_contact ...) and Animation168 (manual_exit REF). The push is now the
tag-3 force (no lab.add_velocity with the ground owner). CTest
ground_riding_vs_rust (private research/private/ground-riding-ref-stage):
281,000 cases, 14.6M words, 0 mismatches; root build Release 95/95. Scripts
manual_roll.txt (TailManual, deck 16.9 deg on the back wheels) and
pivot_left.txt (KickTurn Left / Right, +130 / -124 deg heading); pushes from
rest 3.54 -> 4.84 m/s; the slow left carve now pivots. README: 118 REF / 62
HOST, section "Ground riding, manuals and pivots" (HOST left: wheel normal,
surface smooth, no wall-contact / skeleton-collision (2472 bit 17) / grind-edge
producers, PredictFutureDeck displacement, contact-state tracking).
2026-10-28 (Claude, branch grind-port, worktree under skate 3 recomp/.claude/
worktrees/agent-ae5e6c181c9910d03/cpp, for the coordinator to merge): TU3 GRINDS
in the deck viewer from the game's selection. New tools/deck_viewer modules
(Rust reference read only): grind_world (static provider of the .skate rails +
WMET: spline blob 82C1E568/82C1F098, loose octrees 82AD6830/82476158, query
82C1EAD8; University 27,008 primitives), grind_core (skate-core grind_contact /
grind_surface / trajectory grind / grind_forces leaves), grind_game (grind line
batches 82C20728/82E0AAD0, the trajectory selector's real GrindEvaluator,
GrindManager pre 82D8A828 / post 82D8AB08), grind_state (states 400..405 and
Nonspecific 701: Enter/Update/Exit, contact + release bodies, pops, Fill
82D40EA0, chromosome + 384 names, camera conditioner), grind_owner.hpp (frame
order glue). Physics APIs added (unused paths unchanged): DeckLab
add_deck_world_force (AddWorldForce 82C03F98), set_angular_drag,
set_grind_materials, update_frequency, total_body_mass;
SkaterAssembly::collision_disabled; DebugViewer::map_rails /
map_grind_extensions. Graph skater: PhysicalPhase::grind runs UpdateGrindStates
82D8E3E0; FilteredState grind, grind_physical / grind_conditions / grind_contact
/ dropping_in published (README 124 REF / 56 HOST, was 117 / 63). CTest
grind_vs_rust (private harness research/private/grind-ref-stage, in the branch
worktree's research/private: copy it to the main checkout's research/private
for the test to run there): 167,195 records, 19,323,664 words, 0 mismatches.
scripts/grind_ledge.txt: 100->103->201->401->403->701->200->201->100 on the
round planter north of the University spawn (Grinding.FS_50_50.Cycle /
FS_5_O.Cycle, Ollie.Takeoff.FromGrind); grind_rolloff.txt 100->103->201->401->
701->100; seven older scripts unchanged. Still HOST: KnownAir grind air assist,
grind Post wipeout checks and all wipeout requests (reported only), collision
response 82D944E8 in grinds, Nonspecific anti-flip, grind head tracking, grind
trick 202. README "Grinds". Root CTest (fresh Release build in the external
build dir Native build/grind-build: the nested worktree path is too long for
MSBuild's tracker logs) 94/94 = the 93 base tests + grind_vs_rust.

DONE, committed (Claude, user /goal): "all trick animations with graph
smoothing and game parity". Plan/status/evidence: research/ANIMATION_GRAPH.md.
New tree `animation/` (data, graph, playback, input, host; independent of
skate3_core physics) is a C++ port of the Rust reference's TU3-anchored stack:
stock banks + VBR, stategraph runtime, playback trees/transitions (TU3
smoothstep 82B963D8), ActionGraph + MotionGraph hosts (every family), input,
stock settings from db.big, and the SkaterAnimation actor. Root option
SKATE3_BUILD_ANIMATION (on with the deck viewer) adds it to the root build;
VIEW_SKATER / VIEW_DECK now drive the skater with the stock graphs
(tools/deck_viewer/graph_skater.cpp; HOST clip sequencer + OllieRunner removed;
README observation table 99 REF / 81 HOST / 0 absent after porting the
reckoning, turn conditioner, pumping, bump, COM-filter and deck-angle producers
into tools/deck_viewer/riding_reference.hpp; A/X push now comes from the graph's
push_contact event via the 82D948B8 speed change and lab.add_velocity;
physics untouched).
Evidence: every layer matches the Rust reference; the actor replays 357 / 357
recorded reference scenarios bit for bit in Reference mode (217 production-
frame + 144 actor-level scripted; 86,399 / 86,401 ticks, the other 2 the
documented missing-clip TU3 deviation), covering 576 of 576 OnBoard.Trick
states (3 NoComply/PlantingFoot states via an injected MG intent that nothing
in TU3 publishes). TU3 runs the skater graphs as GENERATED controllers
(found with the user's partial debug symbols, `s3 debug symbols/`): compiled
graphs equal the data, controller semantics differ; `Tu3Generated` mode (the
actor's default) reproduces all 5,460 stock expression evaluation trees, and the
TU3 configuration runs all 86,399 recorded ticks without diagnostics. TU3's own
pose code (tools/listing_interpreter anim_pose_tu3, ctest
anim_pose_tu3_interpreter) matches the C++ VbrBlockBoundary path on all 86,399
ticks: local/global matrices exact, pose words exact except the unread SQT scale
lane 3 (TU3 copies lane 0). TU3 builds the skater's ACS in DEFERRED mode
(82858A30, inferred for the physics skater), which quantises clip times and
Blend/ChannelBlend weights before the arithmetic; ported as
CommandEncoding::Deferred (pose_evaluator, SkaterAnimation default, viewer uses
it) and compared with TU3's deferred pipeline in the harness's deferred task
(results and formulas: ANIMATION_GRAPH.md "TU3 interpreter check of the pose
path"). Reference-mode replays use Immediate. Drifty's 571bc6f (retail camera) was
pulled 2026-10-27 by checking out its files and a 3-way merge of CMakeLists.txt
and tools/deck_viewer/main.cpp (backup patches in the session scratchpad); the
viewer feeds the camera a player frame (effective deck transform on the ground,
held from takeoff to landing), pushes/steers in that frame, and the forward
arrow is gone. private/camera.s3cam + camera-names.txt + stock/data/camera/*.shk
generated locally. Root build-vulkan-debug Release (SKATE3_BUILD_PHYSICS_ATTRIB_TOOLS
now ON): CTest 86/86. Standalone: build-anim-all 39/39.
Recordings: research/private/anim-graph-parity (run.py, FORMAT.md); audit:
research/private/tu3/symbols/audit/REPORT.md. Pop height NOT a bug: the jump
is the transcribed 82D93618 and the stock physics_mode data makes Easy ignore
jump strength (JumpMinHeight = JumpMaxHeight = 1.71 m; Normal 1.33-1.71,
Hardcore 1.21-1.71; Hash_BE3F74F978D777E5 alt minimum 1.53 / 1.33 / 1.33);
the viewer runs Easy (scripts: strength 0.2 and 1.0 both pop 3.9 m/s). Flips
losing speed FIXED: the viewer passed the current deck velocity as Processed704;
now the REF prepared jump velocity (PrepareJump snapshot of the ground velocity,
slope gravity after) - kickflip keeps 4.70 m/s through the air (was 4.2).
Open: lean/pump/bump, push forces, grinds/manual/wipeout/
off-board observations in the viewer are HOST stand-ins or absent owners.
PHYSICS RULE CHANGED (user, 2026-10-27): "drifty hasnt done any physics work
ingore that well do our own shit its my repo" - physics edits are allowed now;
the old "Drifty owns physics: no physics edits" lines below are superseded.
Viewer skater placement (2026-10-27): SkeletonRootFrames 82BE0318 ported from
skeleton_root.rs into tools/deck_viewer/skeleton_root.hpp; the physical skater
is placed at animation_to_world x part (ground and air), the air hook target is
its animated board target (82BDDA5C), and the graph's riding skeleton X/Z, fakie
board axis and off-board analog Z read the previous tick's effective root
(viewer README: 103 REF / 77 HOST). Flips no longer turn the skater (360 flip
hips 55 -> 25 deg = the clip's own motion; `--skater-on-deck` restores the old
carrier); the camera's reckoning up / ground normal are held from takeoff.
Air reckoning (82D8DBD8, BodySpin 82D8BF58, BodyFlip update 82D8EC70) ported
into tools/deck_viewer/air_reckoning.hpp and run in the graph skater's air phase
(CTest air_reckoning_vs_rust: 364,604 words exact; held left-stick spin turns
the heading 96 deg; README 106 REF / 74 HOST). In progress (background agents,
2026-10-27): air trajectory selector / KnownAir time-to-land
(tools/deck_viewer/air_trajectory.hpp, hook: GraphSkater::tick
air_suggested_normal) and the PhysicalPlayer state selector 82D8ADE8
(tools/deck_viewer/state_selector.hpp, header-only, integration pending). Then
grinds, wipeouts, off-board. BeginBodyFlip/ResetBodyFlip belong to KnownAir.
Rust is read-only (private staged copy
under research/private/graph-ref-stage). cmake is in the VS BuildTools CMake
bin (not on PATH).

2026-10-27 (Claude, uncommitted): state selection + KnownAir INTEGRATED into the
deck viewer; the physics state now comes from the game's logic, not the HOST
Air owner. main.cpp `game_owner_tick` runs in frame.rs order: ForcePhysics
latch (Skeleton16420), ProcessInput flags / contacts / ground position
82C02840 + history, PostInput 82DB5588 + latches 82DB5CF8 (new
tools/deck_viewer/physical_player.hpp), CalcSuggestedState 82D8ADE8
(state_selector.hpp), SetPhysicsState Enter/Exit (hook via lab.enter_air /
enter_ground), the GroundAnimation pop + trajectory launch, the PhysicsAir
trajectory owner and the KnownAir clock (air_trajectory.cpp added to
skate3_deck_viewer); State16 / Air 184 / 437 / 144 / 32 reach the graphs
through GraphSkater::tick's new PhysicalPublication (graph_skater.*:
FilteredState 103/201, force_mode, attribute flags, collections()). Every
scripted trick runs 100 -> 103 -> 201 -> 100 (pop shuvits add 201 -> 200 ->
201 on a tail contact under the DangerZone latch); all seven viewer scripts
keep launches = landings with 0 diagnostics; `--host-air-owner` restores the
old owner (logs equal the previous binary tick for tick). Published KnownAir
time-to-land vs the actual landing: mean |error| 0.052 s (old ballistic
stand-in 0.034 s; the prediction lands 2-6 ticks late on flat ground). README
(tools/deck_viewer/README.md "State selection and KnownAir"): 117 REF / 63
HOST. Air spins (coordinator: "much weaker than retail"): KnownAir now runs its
own Reckoning call (new tools/deck_viewer/known_air.hpp: InitTrajectoryInfo,
CalculateBodySpinSpeed 82D360B0 / BodyFlipSpeed 82D35F40, alignment weight,
Enter/Exit, Reset/BeginBodyFlip in graph_skater.cpp), so held spins use
BodySpin's proportional path instead of PhysicsAir's 2 rad/s auto clamp:
air_body_spin peak 7.97 rad/s, heading turn 301 deg (old PhysicsAir path 4.6
rad/s, 96 deg). CTest known_air_vs_rust (new private Rust harness
research/private/known-air-ref-stage, skate-core air/known through a recording
runtime): 20,000 cases, 2,880,000 words, 0 mismatches. HOST left: wheel-line
distance 856 = 0 (no natural air, PROVISIONAL), grind / external path / slide
/ revert / wipeout / off-board inputs neutral, KnownAir's COM-following
skeleton, foot plants and RestoreVelocity not run, request_teleport ->
T-style reset, unsupported selections kept at the current state. Root
build-vulkan-debug Release, CTest 92/92.

Previous task (Codex) kept below: original startup/boot/press-to-play, now
committed with FE audio as 34e6a6d.
Renderer fixes were pushed to main as9fd563a. Current task: original Skate3
startup/boot/press-to-play. User asked for VIEW_STARTUP.cmd to inspect it. User
explicitly prohibits approximating it: recover original states/assets/transitions
from code before wiring them. References are leads; verify against Skate3 TU3.
(Superseded 2026-10-27: physics edits now allowed.) Preserve prior renderer changes.
Rust is read-only; no RPCS3 access; original game inputs stay private.

## 2. Repository and working tree

M:/Skate 3 Modding and saves/Native build/skate 3 cpp, branch main.
Renderer publication follows c9174b4 on main; resolve current Git HEAD and remote
for the resulting commit. User authorized this publication; origin/main was
unchanged after fetch. Startup presentation changes are local/uncommitted; profile/storage admission remains unimplemented. Old317MB sharing ZIP still
corresponds to prior source. Current world bank changed48->64 words, so regenerate
shader/private bundle with this source when publishing next.
Active build is build-vulkan-debug Release. Plain build directory is stale.

## 3. Implemented state and evidence

LATEST STARTUP: docs/rendering/STARTUP.md is the complete evidence/reproduction
record. VIEW_STARTUP.cmd now defaults ESRB4s -> original combined EA/BlackBox VP6
(268frames,8.942305s, English EA-XA audio, original db volume.8) -> original
press-start APT; native IntroComplete selects state1, Start down/release codes0/44
with >1500ms gate selects state2. Original glyph tags now draw buttons.rx2 art
using native formatter82CA14D0 and font82808388/82808708/82808E58 spacing/size.
Shared assets apt_renderer + Vulkan update_ui_texture changed; no physics edits.
Movie decoder adapts MIT Skate2 EA-XA (notice retained), FFmpeg video through
hidden pipe, waveOut6ch48k audio clock. FFmpeg on PATH required.
Fresh full build-vulkan-debug Release passes, CTest43/43, asset1498 checks
without optional fixtures, plus original VLT fixture CTest. Fixed-clock1000frame
boot+Start, glyph3frame capture and16s real-time audio boot+Start (3837frames)
all validation0. Profiles/storage/gameplay admission is NOT implemented: stop at
authored fadeout. Native FE title/menu sounds, idle attract and optional GVR
remain; do not invent them. No hardware or subjective listening comparison.
Claude (Oct27, user retail capture M:/videos/Videos/retail boot sequence.mp4):
retail press-start plays a faint low-heavy ambience loop (fades in ~0.8s after
the movie, out after Start) that we lack; retail then shows the autosave
warning, a ~0.15s two-burst noise on black after it closes, loading, gameplay.
Renderer Options.smooth_upscale (startup viewer only) makes the 720p->window
present blit linear like the console output scaler; other viewers keep nearest.
Press-start sound trace (Claude, Oct27): pressstart.const calls
Audio.PlaySound(FE_SOUND_SKATE3_TITLE); startup viewer now logs Audio args
(currently undefined: no host constant). No FE_SOUND string exists in TU3 or
any fe .apt/.const, so native resolution is by hash (lookup NOT traced).
FE_SOUND_<X> -> vault class fe record lower(<x>) (key=lookup8) holds for 47/52
constants used by all screens (5 have no record). skate3_title = sk8_menu
sound 375 level .94 -> container -> record173: 5 layers of samples52/53
(pitch .5/1, delays .10/.60/.82/1.08/1.44s, fades, pans -20..-10), ~2.3s
one-shot. skate3_start=376 (likely the Start click), skate3_welcome=377,
skate3_tutorial=380. Retail's ~5s steady bed after it is NOT explained by 375;
likely FE music/ambience state (untraced). WIRED (user-authorized download):
vgmstream r2117 SHA-checked in private/tools; tools/prepare_startup_audio.py
decodes 63 sk8_menu samples to private/startup-audio (frame counts exact);
viewer/src/startup_fe_sound.hpp renders Splice sounds (Rsp0, fades, Pan2D1,
CRT rand) into 5.1 waveOut one-shots (overlapping). Volume uses free-skate Master
14568/32767. Press-start BED traced: backend22 -> table 83026088 -> record
45CD33B77C942951 mode 10 -> audio +1196; +1204 (ctor 1, cleared by
titlescreen_start on Start) -> 824D3E40 forces zone 5EADF1818A721AF9 = bed 23
`23_Press_start_screen` (vol 1, fades 1s/1s, -11dB bed output). Wired as
AmbienceBed; Start plays titlescreen_start (318) and fades the bed out.
titlescreen_startfx is a dead hook (no sound) and logged silent. Retail capture:
bed waveform corr 0.993 (starts 19.737s), Start click 24.603s, fade-out +0.083s;
click level puts FE volume at ~15.7-16.7k, within ~1dB of 14568 (kept). Earlier
"6-8dB quieter" note was wrong. Open: retail silent during ESRB (backend5 also
mode 10). Fixed and real-time runs validation0. Details: STARTUP.md. Uncommitted.

CRITICAL research correction: registry base8302F1A8 (Ignore/CommonBrowser precede
Loading_PressStart at index2). Earlier base8302F1C8 and inferred demo disclaimer/
save-warning/language order were WRONG. Correct path screen5 ESRB, fe_movie
key2BA7201FC1C3D6C5 ea_intro, backend24 movie, backend22 opens press-start2.
See STARTUP.md for addresses. All native listings/private configs ignored.
New viewer/src/startup_movie.hpp, startup_preview.cpp, VIEW_STARTUP.cmd,
STARTUP.md and tracked shared-renderer edits are LOCAL/UNCOMMITTED. Do not push
without request. Old shader-sharing ZIP remains older9fd renderer source.


LATEST: docs/rendering/WORLD_FIXES_WATER.md. Non-tileable native decals were
incorrectly repeating; added a fourth clamp/aniso sampler, tileable stays repeat.
Same-camera stairs capture removes repeated triangular stains. Spherical shrubs
are environmentsimple.alphatest: fixed2-texture admission and original simple VS
outputs(position,fog), extended reference30/255 cutoff to this class; native
alpha rejection occurs after gradients. Near/far captures no longer show black
centres. Cutoff remains provisional S3 raster state. Added environmentdiffuse PS.

Original water/flowingwater PS now run, all4 parameter rows, normal2 and actual
reflection cubes wired.15 world PS roundtrips exact. Seven water materials bound.
Recovered all810 PCA float words in TU3 at830118D8/83011A40; exact byte match to
the unchanged S2 reference. tools/prepare_retail_water.py verifies SHA256 and
writes private/retail-water.s3water; runtime uses reference30Hz scheduling
(INFERRED for TU3; HOST clock). Three/90-frame water captures validation0.

World bank now64words/material schemaS3W2, word25simple vertex layout, word40
normal2, rows48..59 extra water params. ShadowFrame appends PCA/time; stride512.
Rebuilt src/generated/world_native.glsl is PRIVATE and must match this source.

Added assets/tools/world_frames.cpp + private/University.s3frames:561,308 original
frame patches from3,017 RX2 meshes;0 unmatched;78,128 ambiguous keys left alone.
This fixed an exporter omission for environmentsimple.*, not the stair stains
by itself. Source N + quantized B bridge. S3FRAME2 validates geometry fingerprint
and all records before changing vertices. New20 asset checks; shrub/cube tests.
Both private sidecars now optional bundle inputs; TEAM_SETUP has regen commands.

Final MSVC Release build-vulkan-debug passes. CTest43/43;995 rendering checks,
1492 asset checks(including20 new frame-sidecar checks);5 bundle tests pass.
World-only Vulkan1.3 shader glslc -O -Werror + spirv-val pass. Final physical
skater/menu4xMSAA run:5frames,validation0; native materials8444/8547 and
561,308 frame patches loaded. CAMERA_CHECK behind deck=-1.8, side~9e-6.
Ready for user testing:VIEW_MAP.cmd / VIEW_SKATER.cmd. User authorized publication.
All temporary shader/point-sampler/texture-audit experiments were restored;
private diagnostic scripts/captures remain ignored.


LATEST TEAM SETUP: user requested sharing generated shaders/all inputs and
accepted a build workflow instead. docs/TEAM_SETUP.md covers both routes.
SETUP_NATIVE_SHADERS.cmd regenerates GPU includes and paired character bank;
explicit owned-data/Rust/export roots, cached-bundle route tested byte-identical.
private_build_bundle.py exports/imports1259 inputs with SHA256 verification and
conflict refusal. Five synthetic tests pass. Ready local ignored bundle:
private/sharing/skate3-build-inputs.zip (about317MB; renderer inputs284ec31).
Portable runtime paths: private/game-data/big, private/menu/tu3-mapped.bin,
private/joystick and private/University.skate. No generated game data/code is
published. Independent source-only test under sibling Rust .local/team-check,
build log TEMP/s3-team-clean-build.log. Source-only build passed. Fresh tests
passed41/41, then the two installation-path stock tests passed after importing
deck.s3deck and pointing CMake at private/joystick (43 total). Build-Viewer now
sets that local joystick path automatically. Fresh physical-skater/menu runtime
used only imported inputs, private joystick and local BIGs; validation0.
User authorized workflow push. Physics unchanged.


LATEST: docs/rendering/SKY_POSTFX.md. User requested sky, exposure/saturation
and subtle bloom from matched RPCS3 comparison. Original sky dome230vertices/
380tris, panorama and sun gradient are now packed by tools/prepare_retail_sky.py
into ignored private/retail-sky/University.s3skater (byte-reproducible hash in doc).
Original sky_defaultPS runs; camera-relative anchor from owned data, HOST far
placement. Original tree_defaultPS/treeanimate_defaultPS now run with actual
S3 rendering/default view/light fields; CPU producer follows S2 reference,
camera convention INFERRED. Frozen noise UV at explicit animation time0;
wind/displacement not implemented. World generator now12 programs; material
count7289/8547 inclsky. Input flags128sky/256trees, bank word39noise.

Recovered missing final output multiplier from Xbox postfx_fast_uberPS:
c254.x bits3FB47AE1 =1.41. Final scene*1.41+bloom occurs before FE blur/UI.
Bloom extraction/combine follows original S3 math; Gaussian/graph reuses S2
reference, quarter/sixteenth two visible levels, owned post_fx/bloom values
.4 threshold/0 saturation/.1 medium/.5 fine. Full native pass-state/sampling
phase not verified. Four small images + six descriptors; resize and MSAA tested.
World exposure separate from character baseline: fixed authored maximum2.5,
matching Rust startup; NOT native live auto-exposure. --legacy-exposure selects
prior default1, --no-bloom retains final1.41, --no-grade skips LUT.

Colour selection unresolved: database requests absent cc_financial.rgb. Default
logs COLOUR_GRADE off; do not silently replace it. --shipped-colour-cube opts
into unique shipped miscboot/data/colourcubes/cc_petes.rgb candidate. Its
selection is INFERRED and it warms the scene. Decoder verifies complete32^3
address permutation; flattened1024x32 implements trilinear3D lookup. Exact
native selection/channel/tiling upload still needs verification.

Final default capture private/sky-post-default.png: clean5frames validation0.
15-frame4xMSAA/retail-menu capture private/sky-post-menu-msaa.png: validation0.
Resize/minimise/restore:76frames,5recreations, validation0. Full MSVC Release
build-vulkan-debug passed, CTest43/43, rendering991 checks. Twelve original PS
roundtrips exact; world-only sky vertex/fragment compile + spirv-val passed.
Public sky packer regenerates byte-identically. No unresolved build/test error.
Last small rebuild added CLI help and excluded collision-only debug from postFX.
No physics edits. User authorized this main publication; main launchers use rebuilt binaries.

World foundation: docs/rendering/WORLD_MATERIALS.md. Original translated Xbox world
PS programs now execute with exact reverse resource substitutions. Original
material effect selects PS; owned db.big m_params/envattributes and original
texture roles supply inputs. University7289/8547 materials bind, including
normal/detail/specular, macrooverlay, decals and real reflection cubes. Other
1258 retain diagnostic shading. Runtime source viewer/src/retail_world.cpp;
generator tools/generate_world_shader.py; generated source/proof are ignored
src/generated/world_native.glsl/json. Regenerate before building elsewhere.

HOST input bank: one256-wide RGBA8 texture,48 words per map material. See doc
for layout. World flag64/reserved[1] bank stays separate from actor banks.
Converted map frame stores B, not T; VS reconstructs proper T/N/B. Original UVs
are restored for native ALU and stored2D fetch wrappers undo texture-row flips;
runtime CSM atlas/cube fetches have separate wrappers. DecalVS o5=decalUV,
o6=fog (earlier colored-terrain fault fixed). Fog disabled explicitly until
native frame writer. Authored default exposure1; real live exposure unresolved.

Foliage: converted package inferred cutoff0.5 caused sparse pines. Existing
Skate2 simple_materials.wgsl foliage cutoff30/255 restores canopy in matched
captures. This is PROVISIONAL REFERENCE state, NOT recovered Skate3 raster
state. --legacy-foliage restores package cutoff. Native tree pixel lighting is now wired as described above; wind/original mips,
S3 ViewDotLight writer verification and native alpha/blend/MSAA state remain open.
Original S3 tree VS is passthrough, PS returns diffuse alpha without kill.
Skate1 has different alpha refs80/48; do not treat either reference as S3 truth.

Prior fixes: docs/rendering/CHARACTER_FRAMES.md. Original full-float RX2 T/B for
7130 character vertices replaces reconstructed/quantized frame. Active private
skater-skinned.s3skater is V5, original geometry/UV/texture/skin bytes unchanged;
V4 backup skater-skinned-before-authored-frame.s3skater retained. Bright arm/
shirt streaks clear without specular/exposure tuning. Incomplete native skin/
morph frame pipeline remains. World banks are excluded from character VS fog
strip reads. Six original character PS, native dye/UV2/two-pass hair preserved.
See NATIVE_CHARACTER.md, CHARACTER_INPUTS.md, HAIR_UVS.md, HAIR_COVERAGE.md.

Shadows: research/SHADOWS.md. Claude native fitter/caster/alias/blur/deckAO
preserved. Gameplay Low camera evaluated independently of inspection camera;
freecam no longer degrades cascades. Blurred world receiver now bilinear rather
than nearest, smoothing texel steps (sampler INFERRED). Raw depth/blur taps point.
J deckAO, K dynamic shadows. Static world-shadow pass remains absent.
L cycles Low/follow/free; smooth camera and pose interpolation preserved.
Menu Start/Tab and4xMSAA from Drifty integrated; UI/blur1x, --no-aa opts out.

Physics checkpoint: research/PHYSICS_RETURN.md. Physical COM, skinned rendering,
stock ride/crouch/ollie/landing and VBR verification exist. Native interpolation
82D1DE08, SkeletonRootFrames82BE0318, graph/crossfades/IK were next. Drifty now
owns physics; do not resume old physics items automatically. HOST carrier/
sequencer and5.74mm native bind anchor issue remain documented.

## 4. Validation and reproduction

Current Oct27 final logs(TEMP):s3-world-final-build.log,
s3-world-final-ctest.log,s3-world-final-deck.log. All checks above are current.
Prior paragraphs below retain earlier renderer checkpoint evidence; their991
check/12-program/48word-bank counts are historical. Current15PS,64word bank,
995 rendering checks and8444 native materials supersede them.

Fresh full MSVC Release build-vulkan-debug passes. CTest43/43 pass;
rendering991 checks including world/actor bank isolation and reflection-cube
namespace/deduplication. Twelve actual original world equation roundtrips exact.
World-only and character-only fallback map.frag compile with glslc Vulkan1.3
-O -Werror, then pass spirv-val. Generated game source/proof/captures verified
ignored. git diff --check passes. No unresolved build/test failure.

Matched pine cutoff and native/legacy ground captures: clean3-frame shutdown,
zero Vulkan validation messages. Final combined physical-skater capture after
UV/resource correction: clean5frames, zero validation messages,
private/world-native-final-deck.png. See WORLD_MATERIALS.md for other captures.
No exact RPCS3 camera match or moving/controller playtest performed this session.

Launch VIEW_MAP.cmd or VIEW_SKATER.cmd (both rebuilt). Owned BIG directory
is auto-detected at sibling skate3data game/data/big; --game-data overrides.
--render-location KEY selects authored location (default university).
--legacy-world and --legacy-foliage provide comparisons (map/deck CLI).
Private shader bundle: C:/Users/manni/AppData/Local/Temp/skate3-cpp/shader-math-20261026-verified.
Python is sibling Rust target/package-venv/Scripts/python.exe, always -B.
Regenerate: python -B tools/generate_world_shader.py BUNDLE src/generated/world_native.glsl.

Pine camera: --camera 294.641,75.2,-432.601,-2.95,0.4 --frames 3.
Ground camera: --camera 294.641,75.0,-432.601,2.055,-0.65 --frames 3.
Map: ../recomp build/data/installations/eca3010fa39e4723a617c970ef0e0190/maps/University.skate.
Deck capture: private/board-v4.s3deck MAP --physical-skater --advance-ticks 180
--start-paused --standard-camera --frames 5 --validation --screenshot private/NAME.png.

## 5. Open problems and failed checks

Hands (branch `codex/hand-curl-wip`): the retail path is ported and verified in the
viewer (research/HAND_ANIMATION.md). Open: the RAW extractor 82D1E658's vectorised
arithmetic (host sin / cos / sqrt now; last bits only), the face stream (evaluated,
not drawn), TU3's presentation-side hand composition (the viewer uses the
simulation SQTs; the two rest poses agree within 0.17 mm). The S3SKTR06 skin
changes body binds to the RX2 ones (within 2 cm of RIG_TPOSE). Helper / twist
joints (82474A80) are ported; still open: the face joints (rigid on the head), and
the driver locals are read back from the render matrices (HOST) rather than taken
from TU3's presentation SQTs.

Startup: see STARTUP.md limitations above. Initial build char16->char warning
fixed with explicit ASCII conversion; installed FFmpeg removed -vsync, replaced
with supported -fps_mode passthrough. Expected cancel broken-pipe diagnostics
are retained in TEMP log. No unresolved build/validation failure.


Native world shader equations are recovered, full input/render pipeline is not. Sky and native foliage pixel math are now present; older open-item wording below is superseded by SKY_POSTFX.md for that slice.
Raw RX2 precision/vertex fetches, live exposure/probes/fog, original mips,
sampler sign/swizzle/exponent state and cube orientation need verification.
Unsupported effects, water, static world shadows, sky sampler state and foliage wind/state
still remain. Authored defaults look darker than old approximation; do not
invent exposure/highlight constants to hide missing frame inputs.
Character tangent morph deltas, exact skin math, SH/recipe CPU upload mapping,
target gamma and original hair render state remain open. See linked docs.

Resolved this session: initial unknown VS scalar input aborted whole world
attachment; now material admission retains unsupported records on old path.
Wrong decal/fog interpolator slots caused colored terrain; corrected. GLSL
sampler helper functions rejected constructors; builtin-call macros fixed it.
Private bad/intermediate captures retained as history; use final-deck image.

Base media1488D4E4 versus update5C087C2C and post-loader signature warning
remain. Nothing is hardware-verified Xbox parity. Scoped C++ writes/builds
require escalation under current workspace permissions; no permission change.

## 6. Next actions, in order

STARTUP FIRST: user test VIEW_STARTUP.cmd. Implement native profile/storage
admission + optional GVR and30s idle-attract from recovered backend22 (82609050),
then original FE sound callbacks. Do not turn old physics prompts into current
work. Preserve Drifty physics. Check live Git before any requested commit/push.


0. User test current sky/postFX version. Next native work: actual live exposure
   meter/adaptation and S3 colour-cube selection (missing legacy financial cube;
   optional petes candidate only), then fog and wind. See SKY_POSTFX.md.

1. User test rebuilt world materials/trees in VIEW_MAP and skater viewer.
2. Recover native S3 tree raster alpha reference/state and ViewDotLight producer;
   replace provisional Skate2 cutoff only with evidence. Original mip recovery.
3. Native world input precision (raw RX2 frames/fetches), live exposure/fog and
   reflection cube orientation/mips; then remaining world effects/sky.
4. Static world shadow827FD0E0; see SHADOWS.md. Coordinate Drifty before physics.
5. Commit/push only if requested. No branch recreation/remote cleanup inferred.
6. Hands: user review of the `codex/hand-curl-wip` captures; on approval merge the
   branch and regenerate `private/skater-skinned.s3skater` as S3SKTR06 in the main
   checkout (tools/deck_viewer/README.md "Hands").

## 7. Handoff update protocol

Keep seven v1 headings. Read AGENTS.md,PROJECT_MEMORY.md,HANDOFF.md and actual
Git/files first. Replace stale state; detailed evidence belongs in research/docs.
Never publish generated game code/data. No commit/push without user request.
