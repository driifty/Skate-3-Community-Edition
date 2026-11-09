# Pull-downs and pops: where the speed comes from (branch `pulldowns`, 2026-11-07)

User report: "pulling down when doing tricks like or 'popping' doesn't gain speed it should", with the Skate 2 Rust port's
Skate 3 physics (`skate 2 rust rewrite` 0.3.0, `crates/skate2-core/src/physics/modes/skate3/` + `vendor/skate3-engine`,
called S2 below) as the reference that behaves correctly. Labels: RECOVERED (read in the TU3 listing with
`research/private/tu3/feature_dis.py`), INFERRED, HOST. TU3 identity warning unchanged (see HANDOFF).

## Cause

TU3's pop (Toolkit_CalcGroundJump 82D93618, our transcription `src/generated/ground_jump_82D93618.inc`) ends with

    projected = dot(velocity, filtered ground normal)              // the pop's speed along the normal
    side      = normalize(cross(up, forward))
    velocity += side * -(Processed2628 * JumpAdjustXFactor * projected)
              + cross(side, up) * (Processed2632 * JumpAdjustZFactor * projected)

Processed2628 / 2632 are the jump controls. ProcessAnimAttributes (82BDA0D0) writes them:

- PrepareJump handler 82BDB764..B7D8 (RECOVERED): sets 2468 bit 21 (`oris 32`), then calls 82590358 and 825903C8
  (cInputMap 64 = GP_LStickX and 65 = GP_LStickY, per S2 / R and our `animation/input/src/controller.cpp` table), clamps
  each to [-1, 1] with an fsel pair and stores them at Skeleton16488 / 16492.
- The suffix 82BDC5B0..C620 (RECOVERED): `lbz 452` of the selected physics_jump layout (AdjustOnPrepare). Set: Processed2628
  / 2632 = Skeleton16488 / 16492 (82BDC5BC..C5C8). Clear: 82590358 / 8255E010 (cInputMap 64 / 68 = right stick Y) of this
  tick, clamped (82BDC5F0..C620).
- Stock data: physics_jump AdjustOnPrepare = true, JumpAdjustZFactor = 0.18 (0x3E3851EC), JumpAdjustXFactor = 0.2.

So a pop pushes the board in the direction the LEFT stick held when the pull-down's PrepareJump ran: forward by up to
0.18 x the pop speed (~3.4 m/s on flat, so up to ~0.6 m/s), sideways by up to 0.2 x. S2 implements it
(`skate-core animation/skeleton_input/attribute_finalization.rs` PrepareJump / finish, `skate3/physics/animation_input.rs`
AdjustOnPrepare, `ground_animation/board.rs` jump_controls). Our port never wrote 2628 / 2632: `GroundJumpInputs` is
zero-initialised and `main.cpp` filled only 2468 / 2624 and the vectors, so every pop launched with zero controls.

## Fix (HOST plumbing only; the arithmetic is the existing 82D93618 transcription)

- `include/skate3/ollie_graph.hpp`: `JumpAttributes::jump_control_x / jump_control_z` (+2628 / +2632).
- `tools/deck_viewer/graph_skater.cpp`: the Skeleton16488 / 16492 cache (`prepared_jump_controls`, zeroed once like the
  skeleton constructor 82BD7A54), AdjustOnPrepare from `physics_jump/default`, and the handler + suffix above using this
  tick's gameplay actions (S2 passes `pose.actions`, the same unremapped map).
- `tools/deck_viewer/main.cpp`: both 82D93618 call sites write 2628 / 2632.

## Checked and equal (S2 = R = ours), so not the cause

| part | TU3 | where |
|------|-----|-------|
| Pumping Update / Calculate | 82D8F228 / 82D8F470 | `riding_reference.hpp` PumpingState vs `skate-core riding/pumping/controller.rs` |
| CalcPumpForce (tag 8) | 82D933D0 | `ground_riding.hpp` pump_force vs `riding/pumping.rs` |
| crouching / auto pump | 82BB7DA0 / 82BB8818 | `animation/host/src/core/crouching.cpp` vs `animation/crouching.rs` |
| Crouch intent (stick ramp x literal 0, triggers) | 8259A398..A424 | `intentions.cpp` vs `input/riding_intentions.rs` |
| AutoPumpAngle / Mag | 8259A510..A53C | already ported on skate3-phys (P1), merged in main |
| prepared jump velocity 704 | input phase | `main.cpp` vs `player/input_phase/runtime.rs` (Processed416 = ground velocity) |
| com_to_deck (COM - board part) | 82BEBF88 | `graph_skater.cpp` vs `physics/skeleton_animation_record.rs` |

Stock Easy pump values: PumpEffectFactor 18, absorption 1, UnintentionalPumpScalar 1.0 (so 2476 bit 1 changes nothing in
Easy), max acceleration 10 m/s^2. One HOST difference remains in the pump input: our pumping deck angle is 0 (S2 measures
the physical deck against the animated board target); it only feeds the compression / crouch feedback, not the force.

## Evidence

- Transition pumping already works: TU3 recording tu3-20261031-182128 rows 35880.. (bowl drop-in with left-stick pumps),
  replayed with `cut_replay.py` at the same spot: TU3 reaches 10.99 m/s at the bottom, ours 10.96 (10.00 without the
  left-stick Y input). A right-stick crouch from the lip, released at the bottom: 11.38 m/s vs 8.35 from gravity alone.
- Pop A/B (flat, University, Easy, push to 4.83 m/s, pull-down 25 ticks, flick Ollie at tick 95; horizontal board speed
  10 / 60 ticks after landing; scripts in `research/pulldowns/`, run hidden with `--advance-ticks 60 --pos-trace 1`):

  | script | before fix | after fix |
  |--------|-----------|-----------|
  | pd_nocrouch (no held pull-down) | 4.791 / 4.788 | 4.791 / 4.788 |
  | pd_crouch (pull-down, left stick neutral) | 4.745 / 4.743 | 4.745 / 4.743 |
  | pd_crouch_lsfwd (pull-down, left stick forward) | 4.745 / 4.743 | **5.352 / 5.351** |

  +0.608 m/s = 1.0 x JumpAdjustZFactor 0.18 x the 3.38 m/s pop. Pop vertical speed and timing are unchanged (tick 168,
  3.377 m/s in both builds).
- Regression (37 scripts in `tools/deck_viewer/scripts`, hidden, Easy, University, `--advance-ticks 60` where the script
  asks, fresh profile copy per run, base = main 44d7a60 vs this fix): all exit 0, 0 graph diagnostics. 36 / 37 logs are
  line-identical (scratch profile path masked). push_ollie_kickflip_tre180 differs numerically from tick 374 with the same
  outcome (3 launches, 4 landings, identical pop ticks and vertical speeds, same final state): its script holds the left
  stick right (`272 left 1 0 24`) inside the 360 flip's setup, so that pop now gets TU3's sideways push
  (-(1 x 0.2 x 3.57) m/s); expected (INFERRED: PrepareJump ran after lab tick 332).
- CTest (build-pulldowns, Release): 135 / 141 pass. Not run: the 4 authored UI tests whose targets do not build on main
  (`windows.h` max macro in viewer/src/startup_fe_sound.hpp, mixmap_format.hpp, mixmap_tables.hpp; untouched here).
  Failed: anim_graph_parity_replay and anim_motion_host_scaffold, both already failing on main (HANDOFF 2026-11-05).
- TU3 flat pops (all recordings, `tu3_pops2.py` in the session scratchpad): the physical COM's horizontal speed in the air
  is typically +0.5 m/s above its value before the crouch, but that column includes body lean and PrepareJump does not fire
  at the crouch start, so it is supporting, not conclusive.

## Pull-downs out of manuals / nose manuals: the reversed board (branch `manual-pulldowns`, 2026-11-09)

User (playtest 430589): "pulldowns still dont work properly in nose manual"; "they are working when just doing normal tricks just
not out of manuals/nosemanuals".

### Cause (RECOVERED)

82D93618 builds the jump-control push from Processed352 (`side = normalize(cross(up, 352))`, forward = `cross(side, up)`) and its
2488 bit 28 branch from Processed160. Both are written by Skateboard::PrepareBoardToolkit 82C013F0 on the Processed struct
(this+304; same function writes 2660 total mass, 2620, 2616):

- 82C01464 GetEffectiveTransform 82C01BF8 -> Processed128..191; row 2 = Processed160 = deck Z negated when the board is flipped.
- 82C01520..C01524 Processed352 <- Processed96 (deck row 2 = deck Z); 82C01528..C01544 Processed2620 = Processed2468 bit 20
  (board flipped, `rlwinm r4,r5,0,11,11`) ? -1.0 (8216DEE0 = BF800000) : +1.0 (8231A844 = 3F800000);
  82C015BC..C015E4 Processed352 *= Processed2620 (and 320 = deck X x 2620 at 82C0154C..C015B8).

So TU3 pushes along the skater's (effective) forward. The port's two 82D93618 call sites (main.cpp GroundAnimation and the
--host-air-owner takeoff) wrote the RAW deck Z into 160 and 352 ("old HOST values"), so with Processed2468 bit 20 set -- the
board reversed under the skater after a shove-it, 360 flip / laser flip / 360 inward heelflip dark catch, a dark-to-light
shuvit, ... -- the pull-down pushed BACKWARDS (and a sideways push was mirrored). The Skate 2 port's Skate 3 physics already
uses the toolkit's effective forward (`ground_animation/board.rs` effective_forward / forward = `board_toolkit.rs`
effective[2] / forward, both x control_sign).

Not manual-specific in the code: any pop with a reversed board was affected. It showed up in the user's manual lines because
those are dark-catch chains (INFERRED from the user's playtest log `build-dist/.../_internal/last_run.log`, build 430589:
116 `Takeoff.FromManual` pops, 64 of them with the board reversed; they land in a nose manual and flick the next nollie flip
1-3 ticks later, usually through `NoseManual.Out`; 166 `FromAntic` pops, 84 reversed; the log has no stick values).

### Checked and equal (port = TU3), so not the cause

- PrepareJump / the cache: only 82BDB7CC / B7D8 write Skeleton16488 / 16492 and only the suffix 82BDC5C0..C620 writes
  Processed2628 / 2632 (whole-image displacement scan; the other hits are other structs / replay copies).
- PrepareJump timing out of a manual: TU3 recordings (all 16 TU3Trace files with proc_2468 / proc_2484): every TrickFromManual
  pop has PrepareJump 5 ticks before the launch (phys 100 or 103), every normal pop 13 ticks. Port: FromManual _G clip carries
  PREPAREJUMP on its first tick (e.g. 186) and launches at 191 (+5); FromAntic 171 -> 184 (+13).
- physics_jump has one layout (`default`, AdjustOnPrepare true), so manuals use the same factors.
- With a normal (unreversed) board the port already gave the push out of both manuals before this fix (table below, f0 rows).

### TU3 recordings (supporting)

`research/pulldowns/tu3_launch_push.py` over the 16 TU3Trace recordings (326 launches): change from the deck's ground velocity
before PrepareJump to the skater COM velocity 3..7 ticks into the air, split along / across travel. The TU3 players held the left
stick sideways (rarely forward), so the sideways push is the visible part: stick right gives a push to the same side whether
the board is reversed or not (flip 0: +0.385 m/s, n 30; flip 1: +0.173, n 17), stick left likewise (flip 0: -0.187, n 10;
flip 1: -0.507, n 6); neutral stick: side +0.003 / +0.032. Raw-deck pushes would have flipped the sign with the board.

### Port before / after (hidden, Easy, University, `--advance-ticks 60 --pos-trace 1`, scripts in `research/pulldowns/manual/`)

Push to ~4.8 m/s; `f1_*` first pop-shove-it (board reversed, ANIM "board flipped"), `f0_*` not; then a tail manual (right stick
-0.6) or nose manual (+0.6) 50 ticks, or a plain 25-tick pull-down (`pd`), and the flick; `lsfwd` holds the left stick forward
from 15 ticks before the flick, `ls0` leaves it neutral. Number = deck horizontal speed 10 ticks after landing, lsfwd minus ls0
(the pull-down push). Summaries: `research/pulldowns/manual/summarize.py RUNS before|after`.

| case (takeoff node) | board normal: before / after | board reversed: before / after |
|---------------------|------------------------------|--------------------------------|
| tail manual -> Ollie (TailTrick.Ollie.Takeoff.FromManual) | +0.521 / +0.521 | **-0.542 / +0.522** |
| nose manual -> Nollie (NoseTrick.Nollie.Takeoff.FromManual) | +0.512 / +0.512 | **-0.575 / +0.511** |
| tail manual -> Laserflip (TailTrick.Laserflip.Takeoff.FromManual) | +0.602 / +0.602 | **-0.605 / +0.605** |
| nose manual -> N_Laserflip (NoseTrick.N_Laserflip.Takeoff.FromManual) | +0.555 / +0.555 | **-0.540 / +0.549** |
| plain pull-down -> Ollie (TailTrick.Ollie.Takeoff.FromAntic) | +0.544 / +0.544 | **-0.609 / +0.544** |

The 15 runs with a normal board or a neutral stick are line-identical before / after (gameplay lines; scratch paths and
timings masked); only the 5 reversed-board stick-forward runs change, from the launch tick on. Pop
vertical speed and timing are unchanged in every case (e.g. nose manual Nollie 3.22 m/s at tick 190). The 1-tick scripted
Kickflip / N_Kickflip flick leaves the manual before the trick (graph `Manual.Out` / `Idle`, no pop) in both builds, so the flip
cases use the user's Laserflip / N_Laserflip patterns.

## Not done / open

- S2 port not run (no headless script runner, and building it would write into the read-only reference tree).
- The pumping deck angle (HOST 0) above.
- Off-board / hippy / boneless launches do not use 82D93618 and are unchanged.
- Manual pull-downs (2026-11-09): no TU3 recording has a manual pop with the left stick held FORWARD; the reversed-board
  forward push is taken from the listing (82C013F0) and the sideways TU3 data above, not measured directly.
