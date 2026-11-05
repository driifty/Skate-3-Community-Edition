# G2: why the C++ grind loses the descending University handrail after 3 ticks (vs the Skate 2 port's Skate 3 code)

Read-only static comparison. Nothing was built or run.

Path keys:
- `S2/` = `M:\Skate 3 Modding and saves\Native build\skate 2 rust rewrite\crates\skate2-core\src\physics\modes\skate3\physics\`
- `V/`  = `M:\Skate 3 Modding and saves\Native build\skate 2 rust rewrite\vendor\skate3-engine\crates\skate-core\src\physics\`
- `C/`  = `M:\Skate 3 Modding and saves\Native build\skate3-phys\tools\deck_viewer\`

## Bottom line

1. Everything in questions 1-4 matches S2 line for line: entry velocity, SetVelocity on all seven parts, the FiveO op order and its arguments, the manager pre/post code, the investigator, and the per-tick order. I found no C++ divergence in those paths. The few that exist are listed in section "Real, small differences" and none of them can explain a rail loss.
2. The rejection at tick 280 is almost certainly the depth gate in `five_o` / `fifty_fifty_candidate_on_splines`: the rail hit on a truck plane is more than 0.13 m below the deck origin, measured along board-up. The trace supports this (details below).
3. That gap grows because the board has a net upward velocity (+0.65 m/s at tick 278) while the rail falls about 1.3 m/s along the travel. Neither S2 nor C++ has any code that projects velocity onto the rail, pins the board to it, or reduces vy on a descending rail. So whatever keeps S2's board on the rail is in the physics (support, weight, contact), not in the grind logic. That is where a difference between the two must live.
4. Fix: nothing in the grind code needs changing (section "Recommended next step"). The one-run experiment that decides it is at the end.

## Evidence that the failure is the depth gate (Q3)

Investigator at tick 280 (state 403) returns "no candidate" yet the proximity fallback still fired. The measured result is `family 0, valid 0, flags1516 0x08000000` with bit 26 clear.

- `fallback()` (`V/grind_contact/investigator.rs:fallback`, C++ `C/grind_core.cpp:508-518`) only sets `0x08000000` when `trucks[0]`, `trucks[1]`, a deck hit, an inverted hit or a tip hit exists. Bit 26 (`0x04000000`) is set only for a deck hit. So at 280 a truck hit existed (rail inside a truck rectangle) and every family still rejected.
- With `family 0`/`flags 0x08000000` the candidate was `None`. It was not rejected by `tweak_geometry` (that would keep `family 3` and clear only `valid`).
- Gates left for a hit truck, state 403 (`retained = fifty().or_else(five)`, then the other families):
  - `five_o` (`V/grind_contact/families.rs:159-215`, C++ `C/grind_core.cpp:388-426`): `projected = board_up * dot(deck - hit, board_up)`; reject when `|projected|^2 >= 0x3c8a71de`, which is 0.12999999^2, so reject when depth >= 0.13 m (`families.rs:178`, `grind_core.cpp:399`). Admission with state 403 and category 400 is StayInGrind (90 deg), which cannot fail here. `|dot(right, dir)| < 0.906` and `|dot(up, dir)| < 0.46` do not fail for a 10 degree rail.
  - 50-50 (`V/grind_contact.rs:161-200`, C++ `C/grind_core.cpp:196-215`): `max(front_depth, rear_depth) >= 0.13` rejects.
  - Both are fed from the same truck probe rectangles: `truck_contacts` `V/grind_contact.rs:232-285`, C++ `C/grind_core.cpp:237-270`. The rectangle starts 0.02 below the board origin along board-up and extends 0.20 further down, centred at +/-`DeckCenterToTruck` along board forward, +/-`TruckToWheel` across.
- Numbers from your trace, deck y minus rail y at the same x (rail slope: 2.05/12.4 = 0.165 per metre along the edge; use the horizontal run for the rail y):
  - tick 277: 75.1647 - 75.1129 = 5.2 cm
  - tick 278: 75.1755 - 75.145 = 3.1 cm
  - tick 279: 75.1832 - 75.1291 = 5.4 cm
  - tick 280: board has moved about 0.125 m further toward -x, so the rail there is about 75.145 - (0.21 * 0.183) = 75.106; gap is about 8 cm (deck 75.1874). Your own "75.145" estimate for the rail at 280 is the flat top segment's height, not the long edge's height at the board's x; I believe the rail is lower, about 75.106 or less.
  - The gap grows about 2.5-3 cm per tick (vy ~ +0.5 vs rail -1.3 m/s, times 1/60 s is ~3 cm).
  - The front truck hit is further along -x, so its rail point is lower by `0.17 * 0.9 * 0.183` = about 3 cm. Depth to the front hit at 280 is therefore about 11 cm plus whatever the board's nose-up pitch adds (the ollie pitch is not blended out yet: `orientation_blend(..., 0.1)` per tick, `C/grind_core.cpp:1456`). That crosses 0.13 m. This is consistent with the loss at exactly the 3rd tick.
- Both truck hits stay in the 0.02-0.22 m rectangle window long enough to keep the proximity fallback alive (flags 0x08000000), but fail the 0.13 m depth gate. A lost contact from the rectangle would have produced no proximity flag at all.

I could not confirm the actual depth values statically. The experiment at the end prints them.

## Q1: entry velocity (1184) and SetVelocity

S2 and C++ are identical in both selection and application.

Selection of the direction (short end segment):
- The direction is the selected primitive only. No spline neighbour, no projection onto the whole rail.
  - S2 `S2/player_input/grind/pre.rs:78-83`: `fields.direction_1136 = manager::directed_tangent(edge.start, edge.end, velocity_400, previous_direction)`; `V/grind_contact/manager.rs:5-18`.
  - C++ `C/grind_game.cpp:347`, `directed_tangent` `C/grind_core.cpp:521`.
  - The sign is chosen by `dot(direction, deck velocity_400)`, not by COM velocity. For `|speed| < 0.1` it follows the previous direction.
- The entry for category 200 (KnownAir/air) is `airborne_velocity` (`V/grind_contact/entry.rs:151-166`, C++ `C/grind_core.cpp:954-970`):
  `across = cross(grind_normal, direction); v' = (v - across*(v.across))*k + v*(1-k)`, `k = 0.4` for FiveO/FiftyFifty, 0.2 for slides, 0.8 for tip/backslash. `v` is Processed608 (skater COM velocity, `vectors_544_560_592_608[3]`), not the deck velocity.
  - Only the horizontal-ish across component is removed (the normal is near vertical). vy passes through unchanged: `across.y = n.z*d.x - n.x*d.z ~ 0`. So the entry velocity keeps the COM vy (+0.65 at tick 278) and the rail slope is never applied. This is the same in S2.
- Gate before it (`entry.rs:80-90`, C++ `grind_core.cpp:908-912`): `|dot(up, direction)| > 0.5` invalidates the entry and requests wipeout reason 13 for category 200. The tiny rising segment has y = +0.43 (about 25 deg), so it is under the gate by a small margin. A steeper top segment on another rail would reject the entry.
- Processed608 source: S2 `V/player/input_phase/publication.rs:221-225` picks `physical.air.vector_160` only if `air.use_air_reckoning_452 != 0`, else `reckoning.vector_16` = `animated_skeleton.board_frames.com_velocity` (`S2/render_pose.rs:56-59`). `use_air_reckoning_452` is set only when `flags_2468 & 8` (time freeze) in KnownAir fill (`V/air/known/output.rs:20-24`). C++ `main.cpp:3404` uses the skater actor COM velocity. Same value in the normal case.

Application:
- S2 `S2/grind/substate.rs:67-79`: `else if !state.already_jumped { if processed.grind.flags_1516 & 0x4000_0000 { set_animated_velocity(board, entry_velocity_1184) ... } else { match substate { 1 => contact::advance, 2 => involuntary::advance } } }`.
- `set_animated_velocity` (`S2/ground_runtime/mod.rs:144-148`) writes `linear_velocity = v` on every board body (7 parts, angular and forces untouched).
- C++ `C/grind_state.cpp:514-517`, adapter `C/main.cpp:2699` -> `DeckLab::set_linear_velocity` (`skate3-phys/src/deck_lab.cpp:133-135`) writes `body[8..10]` for every `bodies_` entry (`body_count_`, 7 parts). Same.
- Important consequence, same on both sides: on the entry tick (flag bit 30) `contact_advance` does NOT run. No pin, no align, no friction, no orient in that tick. The prediction velocity is the entry velocity (`pos + v*dt` in both). The skater and the hook are not given a new velocity either.

## Q2: what holds the board down in substate 1

Nothing grind-specific holds it vertically in either implementation. The FiveO op list is identical (S2 `S2/grind/contact.rs:66-73`, C++ `C/grind_state.cpp:558-560`):
`Orient, Align{3000, 0.234, 0.07}, Pin, Friction{50,40,40}, Coping, ExitLean`.

Per op, with the force and its inputs. All of it is the same on both sides.
- Orient: target frame from `orientation::target` (family 3 uses the "truck" frame, `orientation_blend(deck, target, 0.1)`), noise 0.09. `set_hook_transform(frame)` then `enable_angular_only` (hook angular only, linear off). Then `FiveO/FiftyFifty` add `truck_compensation = -|pitch_1508| * 600 * normal` at the deck position (`V/grind_forces/support.rs:30`, C++ `C/grind_core.cpp:1431`). The force is small unless the stick pitch input (`pitch_1508`) is non-zero.
- Align = `lateral_pin`: pulls the reference point toward `point_1120` along `across` only, strength 3000, forward offset 0.234, up offset 0.07, damped, scaled by `pin_slope` (1 if gravity_relief > 0 else `PinVsSlope(dot(normal, upmost))`). Horizontal only. It holds the board on the rail laterally, not vertically.
- Pin: `-40 * normal` with y zeroed, only if `gravity_relief_1512 > 0`. Gravity relief is set only for a grounded entry (category 100 and engagement slope > 0.85, `V/grind_contact/manager.rs:gravity_relief`; C++ `C/grind_game.cpp:435`). For an air entry it is 0, so Pin/Coping do nothing (and Align's slope multiplier uses the PinVsSlope curve).
- Friction: tangential drag opposite the velocity projected off the grind normal; magnitude `load/speed * time_mult * flag_mult * material_mult * strength * -0.48`, with `load = max(upmost.y, 0)` (`C/grind_core.cpp:1387`). No vertical component beyond what the normal tilt gives.
- Coping: zero here. ExitLean: only if `exit_lean_1500 > 0` (after the 2 s default entry delay).
- All forces go through `apply_world_force` into the deck accumulator at `position = deck[3]` (S2 `S2/grind/board.rs`, `apply_to_deck`; C++ `DeckLab::add_deck_world_force`, `src/deck_lab.cpp:76`). Same math.
- Inputs per tick: `velocity = Processed400` = deck velocity captured BEFORE this tick's entry velocity or step, `normal/direction/across = state.output.*` copied at the top of `advance` from `manager.geometry.normal_1152 / direction_1136` (`S2/grind/advance.rs:49-56`, C++ `C/grind_state.cpp:463-467`), `point = point_1120`. `frame = toolkit.deck` (current deck, not the previous tick). All of these are the same ticks' values on both sides.

Observed in your trace: vy goes 0.65 -> 0.46 -> 0.25 over ticks 278-280, a drop of 0.19-0.21 per tick. Gravity alone is 9.81/60 = 0.163 per tick. So the deck is ballistic with perhaps 2 m/s^2 of extra downward force: there is no contact reaction from the rail at all in those ticks.

There is no velocity projection onto the rail tangent per tick in S2: neither `contact::advance`, `lateral_pin`, nor `post_update`. I searched `S2/grind/*`, `S2/player_input/grind/*`, `V/grind_forces/*` and `V/grind_contact/*`.

So S2's board stays on the rail because of physical support (mesh contact of the trucks/wheels with the rail collision geometry, zero-friction zero-restitution grind materials, the skater's weight through the drives onto the deck), plus the ground-truth entry state. These are not in the grind code and cannot be compared by reading it.

## Q3: the investigation test that fails

See "Evidence that the failure is the depth gate" above. Measured from the same points on both sides:
- `truck_contacts` probe rectangle: centre = `deck - 0.02*up`, +/- `DeckCenterToTruck * forward`, half-width `TruckToWheel * right`, 0.2 down along board up. Identical (`V/grind_contact.rs:232-285` vs `C/grind_core.cpp:237-270`).
- `test_above` / `test_below` (`TestDepthEpsilon`, `TestDepth`) are NOT used by `five_o`, 50-50, tip, or backslash. They only parameterise the deck rectangle (`deck_contact`, used for boardslide) and the inverted rectangle. So they cannot cause a FiveO loss. (C++ loads them at `C/grind_game.cpp:256-257`, identical to S2.)
- Depth gate 0.13 m: along board up, measured from `deck[3]` to the rail point at the truck plane. `five_o` squares it (`0x3c8a71de`); 50-50 compares `max(front_depth, rear_depth) >= 0.13`.
- Other gates for completeness: `|dot(right, dir)| < 0.906`, `|dot(up, dir)| < 0.46` (five_o only), and the 50-50 `across` offset gate when the two trucks hit different primitives. On this rail, with the two trucks straddling the tiny top segments and the long edge, the cross-primitive gate (`dot(front - rear, cross(upright_normal(dir), dir)) > 0.1`) is a possible secondary fail at tick 279-280. Print it (see below).
- `tweak_geometry` is only reached after a candidate and cannot explain the observed family-0 state.

## Q4: order of the per-tick pipeline

S2 order (`S2/frame.rs:150-335`, `docs/skate-3-physics/02-tick-pipeline.md` section C): graphs -> ProcessInput (grind PreUpdate 82D8A828, query, materials, investigate, probes) -> PostInput (grind PostUpdate 82D8AB08, selector Update, CalcSuggestedState, `set` Exit/Enter) -> PreState (prediction) -> state Update -> state timer -> possession -> solve -> reset outputs -> `finish_skater` (grind post, Fill, camera).

C++ (`C/main.cpp:3387-3466`, `3730-3800`, `4207-4251`) matches that, per `research/skate3_phys/G_grinds.md` "Verified identical". Specific items checked here:
- Material mode is applied inside pre_update, before the grind history advance, same position as S2 (`S2/player_input/grind/pre.rs:28`, `C/grind_game.cpp:307-309`).
- `p.state_2508/2504`, `category_2512`, `flags_*`, `velocity_400`, `speed_2652`, `ground_normal_464`, `up_544`, `com_velocity_608` are populated just before pre_update (`C/main.cpp:3392-3404`); `gc.board = deck_frame4()` is the live deck (Processed64..127, `PreContext.board = solve::deck_frame(board)`, `S2/input_phase.rs:237`).
- Post uses the same `gc` as pre (`C/main.cpp:3406-3419`). S2's `PostContext` is rebuilt after "intervening producers" (`S2/player_input/grind.rs:43-54`), but the board does not move between the two, so no value differs.
- Entry velocity: the manager that computes it (tick 277, state still 201) and the state Update that applies it (tick 277, state 403) are in the same tick in both. Not delayed by a tick.
- The pin is not delayed by a tick either: `contact_advance` first runs in the first tick after entry (278), and in S2 as well, because the entry tick consumes the bit-30 branch.
- The only real order difference is G6 (reckoning, below).

## Q5: other entry work

S2 on KnownAir -> grind:
- `known_air::exit` (`V/air/known/lifecycle.rs:57-73`): reset reckoning flipping, restore velocity only for next state 100, reset trajectory selector, zero body spin speed/angle, clear `grind_air_adjust` started/activated. C++ does these (`C/main.cpp:3714-3720`, selector reset).
- `grind::enter` (`S2/grind/phase.rs:5-45`, `S2/grind/lifecycle.rs:10-26`): hook `disable_animation`; `skeleton_16505 = true`; feet 19/15/20/16: `volume_group = 4`, `enabled = false`, `disable_count = 0`; deck `angular_drag = 0x40666665`. C++ `C/grind_state.cpp:387-403`: hook off, feet disabled, same drag. The group 4 write is absent in C++ (G8), which is harmless while disabled.
- Skater velocity is NOT reset on entry by S2. Only the board parts get the entry velocity.
- Materials (`S2/grind_materials.rs`): `Grind` mode sets board collision group to 4 and wheel/truck/deck materials to 0/0/0 (static friction, dynamic friction, restitution). `Standard` sets group 4 and restores the standard triplet. C++ (`src/deck_lab.cpp:189`) sets zero material when `set_grind_materials(true)`, standard otherwise, but does not set collision group 4. See "Real, small differences".

## Real, small differences found (none explains the loss)

Ranked by chance of mattering for a rail that sits within a few cm of the trucks:

1. Board collision group not set to 4 by the grind material hook. S2 `S2/grind_materials.rs:39` always sets it for Standard and Grind. C++ `C/main.cpp:3386-3388` (`grind_materials` lambda) only calls `lab.set_grind_materials(...)`. If the board group is 7 (wipeout) or otherwise not 4 on a grind entry, trucks/wheels would collide with different things. Fix: in the lambda also call `lab.set_collision_group(4)` when `mode != Unchanged`. Check first: `lab.collision_group()` at ticks 277-280 in the trace (should be 4).
2. Zero-friction grind material is overridden by `board_material_override_` (`src/deck_lab.cpp:190`, set by wipeout Enter). In S2 the grind apply writes `settings.*_material` directly. Check the override is clear at 277-280. Low.
3. G6 (reckoning one tick late). S2 reckons first in common-grind `advance` (`S2/grind/advance.rs:61`); C++ defers to next graph tick (`C/graph_skater.cpp:714-745`). Affects `reckoning.ground_normal` seen by `update_ground`/collision response and the skater pose in the first grind tick. Vertical hold is not affected by it; the pose placement of the skater might be (the skater's weight/drive placement is the thing that matters most for a rail). Fix per `G_grinds.md` G6 by running the reckoning inline before the substate.
4. Feet collision group (G8) described above.

## Recommended next step (the experiment that decides it)

Add to `--grind-manager-trace` (C++ only; no S2 run is needed, the S2 formulas are the same):
- For every tick 277-281: the `truck_contacts` hits (primitive index, position), `depth_front = dot(deck - hit_front, board_up)`, `depth_rear`, `dot(right, dir)`, `dot(up, dir)`, which gate in `five_o` / 50-50 returned none, and `board_up`, `board_forward`.
- `lab.collision_group()`, `lab.grind_materials()`, `board_material_override_`.
- The seven board parts' linear velocities and the skater COM velocity at 277-280 (is `body[8..10]` of every part set to the entry velocity, and what does the skater COM do next?).
- The number of board/rail contacts and normal impulses in the lab (`last_contacts()`) for ticks 278-280. If there are none after 277, the rail has no collision shape in the C++ world, or the zero-material/collision-group arrangement is wrong. S2's tests ran on its University provider and `surfaces()` test-level rail faces, so confirm the real map has collision triangles under this handrail.

Expected outcome: the front-truck depth crosses 0.130 at tick 280 and the board has no contact impulses from tick 278 on. If contacts exist but are pushed up (restitution not zero, or a collision-group mismatch), item 1 or 2 above is the fix. If contacts do not exist, the problem is the world/collision data for this rail, not the grind port.

## Details by file

| Topic | S2 | C++ |
|---|---|---|
| Substate dispatch (collision force, pop, entry velocity, contact/involuntary) | `S2/grind/substate.rs:17-113` | `C/grind_state.cpp:488-529` |
| FiveO ops and arguments | `S2/grind/contact.rs:66-73` | `C/grind_state.cpp:558-560` |
| Forces | `V/grind_forces/support.rs`, `S2/grind/forces.rs`, `S2/grind/board.rs` | `C/grind_core.cpp:1375-1431`, `src/deck_lab.cpp:60-76` |
| set_velocity all parts | `S2/ground_runtime/mod.rs:144-148` | `src/deck_lab.cpp:133-135`, `C/main.cpp:2699` |
| Manager pre/post | `S2/player_input/grind/pre.rs`, `post.rs` | `C/grind_game.cpp:293-489` |
| Investigator, families | `V/grind_contact/investigator.rs`, `families.rs`, `V/grind_contact.rs` | `C/grind_core.cpp:196-270, 341-520` |
| Entry/engagement | `V/grind_contact/entry.rs` | `C/grind_core.cpp:900-970` |
| Gravity relief, tweak geometry, directed tangent | `V/grind_contact/manager.rs` | `C/grind_core.cpp:521-580`, `C/grind_game.cpp:435` |
| Enter/Exit | `S2/grind/phase.rs`, `lifecycle.rs`, `V/air/known/lifecycle.rs` | `C/grind_state.cpp:387-411` |
| Materials | `S2/grind_materials.rs`, `S2/grind_host.rs` | `C/main.cpp:3386-3388`, `src/deck_lab.cpp:189-190` |
| Tick order | `S2/frame.rs`, `docs/skate-3-physics/02-tick-pipeline.md` | `C/main.cpp:3387-3466, 3730-3800` |
