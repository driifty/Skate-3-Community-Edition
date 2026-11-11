# Grind friction: TU3 vs the port (2026-11-11)

Bug from the user's playtest of build 654014: "grind friction is wrong" (grinds speed up / slow down differently from retail).
Branch `grind-friction` off main d2b340c (worktree `..\skate3-grind-friction`, build `.TESTING BUILDS\builds\grind-friction`,
launcher `.TESTING BUILDS\grind-friction.bat`). Easy physics throughout.

**Result: the port's grind friction already matches TU3's code and data; no grind-friction difference was found, so no grind
behaviour was changed.** Everything TU3 does to a grind's speed along the rail was read in the TU3 image
(`private/menu/tu3-mapped.bin`, base 0x82000000; listings with `research/private/tu3/feature_dis.py`) and compared with
`tools/deck_viewer/grind_*.cpp`. Hidden scripted runs then measured the port's grinds against TU3's own recordings
(`Skate3Recomp-Windows/Mods/TU3Trace/recordings`). The commit adds a regression test for the TU3 values, a per-tick grind
friction log and the test tooling used here. Labels: R = RECOVERED (read in TU3 code / data), I = INFERRED, H = HOST.

## 1. What TU3 does (R)

### The friction force: 0x82D3FD88 (called by each family's contact Update)

    tangent = v400 - n * (v400 . n)            v400 = Processed+400 (deck velocity), n = the grind state's normal (+64)
    speed   = |tangent|; nothing is applied when speed <= 0.001 (0x82063A48)
    load    = max(Processed1408 (upmost normal) . (0,1,0), 0)      (vector 0x82139A20, fsel against 0x82165A10 = 0)
    F       = tangent * load / speed * FrictionVsTime(1496) * curb * material * strength * -0.48    (0x822F93A8)
    AddWorldForce 0x82C03F98 on the deck at Processed+112: linear part scaled by the deck body's word 31 (inverse mass)

- curb: Processed1476 bit 30 -> 1.9 (0x82099480), else 1.0 (0x8231A844).
- material = Processed1472 through the jump table at 0x82D3FDF8 (each entry a `lis / lfs` pair):
  2 and 13 -> 1.7 (0x82099488), 3 -> 2.6 (0x8209948C), 4 -> 0.6 (0x821EE79C), 5 -> 4.0 (0x82257308), 6 -> 5.0 (0x821F1790),
  1, 7..12 and anything outside 2..13 -> 1.3 (0x82099484).
- strength = f1 for geometry kind 0 (thin rail), f2 for kind 1 (fat rail), f3 otherwise (ledge), passed by the callers:

  | family (state) | contact Update | f1, f2, f3 |
  | --- | --- | --- |
  | boardslide (400) | 0x82D41138 | 55, 55, 60 (0x8209959C, 0x821FF080) |
  | darkslide (405) | 0x82D41848 | 55, 55, 60 |
  | 50-50 (401) | 0x82D41D70 | 50, 40, 40 (0x8220E13C, 0x821EB794) |
  | tipslide (402) | 0x82D42030 | 60, 60, 60 |
  | 5-0 (403) | 0x82D42808 | 50, 40, 40 |
  | backslash (404) | 0x82D429F8 | 70, 80, 80 (0x8218155C, 0x820E5748) |

  The op lists of those six functions (orientation, align, pin, friction, coping, exit lean, wheels, slide control, tip
  stability) are the port's `contact_advance` lists, in the same order. The only friction call sites are these six.

### Its inputs

- **FrictionVsTime** (physics_grinds +320, db.big `physics_grinds/default` FrictionVsTime): PreUpdate 0x82D8A828 keeps a clock at
  manager +468: `+= timestep (2604)` while category 2512 == 400 or state 2508 == 701, else 0 (0x82165A10); PointGraph 0x82481E10
  over x (0, 0.957, 2.198, 4.0 s) / y (0.633, 0.719, 0.828, 1.0). Friction grows from 0.63x to 1.0x over 4 s of grinding. A
  change of family (50-50 <-> 5-0) does not reset it.
- **Surface material and curb** (grind surface investigation 0x82C20C08): curb test 0x82C21410 (ledge, both side hits with normal .
  up > 0.99 (0x820ED5E8), higher side within +-0.035 m (0x822F8C6C / 0x820C2078), lower side 0.20..0.24 m down (0x8208EA7C /
  0x822F8C70)) -> material 2 and the curb bit; otherwise 0x82C216A0: thin rail -> material 4, ledge / fat rail -> the hit
  triangle's packed surface (x >> 7) & 0x1F from probe pair 0/1 (the higher hit; equal heights take the second), then 2/3, then 4.
  Not submitted (0x82C20D20): kind 3, audio 3, material 1.
- **Exit** 0x82D40DA0 (common Update 0x82D3F4E8 switches substate 1 -> 2, where the release bodies run and the friction does not):
  family 2 with geometry bit 27 or control 2488 bit 28 and speed 2652 < 1.0; flags1516 bit 31; UserTriggeredExit (vtable +56,
  Processed2476 bit 29, the A button); more than 60 updates with speed < 0.15 (0x820994B4).
- **Board materials in a grind**: material mode 0x82D89DC0 (grind when near a grind in 200 / 201, category 400, state 701, or the
  landing tick after a grind lock): group 4 and the skateboard's grind triplets +8316 (wheels), +8328 (deck), +8340 (trucks);
  Skateboard init 0x82C08C28 sets all three to 0 (82C09084..82C090A4). Standard mode 0x82C090C0 uses +8280 / +8292 / +8304.
- **Enter / Exit** 0x82D3F318 / 0x82D3F430: deck angular drag 3.6 (0x822F8BE4), hook off, feet 19/15/20/16 off. No mass or linear
  drag change. The common Update also calls 0x82C040F0(skateboard, 0): it only filters the two truck steer angles (82C0D810).
- **Other forces along the rail**: pin 0x82D40080 (-40 * normal with y = 0, gravity relief only), coping 0x82D3FFC0 (+120 up),
  exit lean 0x82D40130 (graph +416 * -65 * high side), align 0x82D3FA18 (across only; 800/0/0.07, 3000/0.234/0.07,
  3000/0.39/0.025), slide control (across only). None adds speed along a straight rail.

All of the above equals the port (`grind_core.cpp forces::friction / material_multiplier / is_curb / surface_info`,
`grind_game.cpp` PreUpdate clock, `grind_state.cpp` op lists, exit test, Enter / Exit, `deck_lab.cpp` zero grind materials).

## 2. What TU3's recordings show (R from the traces, I for the model)

TU3's grind speed follows `a = g sin(downhill) - |F| / m_board`, with the friction above and the board's own mass (the seven
board bodies, 11.56 kg in the port's profile): the rider's mass does not slow the board in a grind. Two recordings give that
mass independently (I):

| TU3 trace | grind | measured | model with the port's surface |
| --- | --- | --- | --- |
| 182128 rows 1300..1366, University thin rail 282,75,-414, 9 m/s | 50-50 / 5-0, flat | -0.87 m/s2 | F 9.1-10.2 N (material 4, strength 50) -> 11.0 kg |
| 182128 rows 31084..31115, ledge -37,36,194 | 5-0 / 50-50, flat | -1.83 m/s2 | F 20.7-21.3 N (material 2, strength 40) -> 11.4 kg |
| 182128 rows 1586..1607, rail 246,72,-402 | tipslide, -9 deg | +0.49 m/s2 along the rail | +0.6 |
| 182128 rows 1932..1946, handrail 213,70,-389 | 5-0 / 50-50, -9.3 deg | +0.75 horizontal | +0.78 |
| 181930 rows 3723..3750, planter 286,74,-451 | 5-0, 1.2 m/s | -1.86 m/s2, then flat at 0.75 m/s | the A press at row 3738 (2476 bit 29) = user exit: no friction from then on |

## 3. The port, measured (hidden, muted, Easy, scratch profile)

- **The same grind as TU3**: the port launched into the grind of 182128 row 1300 (`make_replay.py ... 1300 1366 LEAD 2`,
  `--advance-ticks 5`) rides 50-50 -> 5-0 -> 50-50 on the same rows as TU3 and slows by -0.85 m/s2 (TU3 -0.87). The
  boardslide on the same rail: -0.93 m/s2 = F / m_board. (`research/grind_friction/results.txt`.)
- **Sweep** of University's straight grind runs (`sweep.py`, 288 runs from `--grind-edges 120`; 7 m/s launches along the run
  with the deck along (50-50 / 5-0) or across (boardslide)): flat, downhill 8-10 deg and uphill 8-10 deg, thin rails and ledges,
  materials 1, 2, 4, 8. Every moving grind agrees with the model within +-0.04 m/s2 (results.txt: 16 flat / downhill,
  6 uphill; c03X is a boardslide that never moved along the ledge, where the model does not apply). Many launches did not
  stay in a grind (the deck dropped from the spawn beside the edge): "too short" rows. Stair edges (material 8, STAIR) end
  in a runout after ~24 ticks; their friction also matches.
- **Entry speed**: TU3 and the port both set the board to the entry velocity 1184 from the physical COM velocity (608; across
  component cut by k = 0.4 / 0.2 / 0.8), so a grind keeps the COM's speed along the rail. Differences seen at entry in these runs
  came from the approach (air phase, the line onto the rail, or this harness's launch transient), not from the grind.
- **No behaviour change**: the rail1923_side178 script gives identical POS / STATE / GRIND lines with build-main's exe and this
  build for all 420 script ticks.

## 4. What changed (commit on `grind-friction`)

- `skate3_grind_tests` (ctest `grind_vs_rust`): data-free friction checks (formula, kind -> strength, load clamp, 0.001 gate,
  material table) and, with the TU3 image as a fourth argument (CMake passes `SKATE3_SCORING_TU3_IMAGE` /
  `private/menu/tu3-mapped.bin`), the material table re-derived from the jump table 0x82D3FDF8 and the constants above.
- `--grind-friction-trace` (H, diagnostic): `GRIND_FRICTION` line per friction op (`GrindRuntime::last_friction`).
  `.TESTING BUILDS\grind-friction.bat` turns it on, so a grind that feels wrong in play leaves its numbers in last_run.log.
- Script command `TICK launch SPEED [HEADING]` (H): board + skater horizontal velocity, clears each body's rest cool-down
  (word 43) so a resting board wakes.
- `research/grind_friction/`: `make_replay.py` (TU3 trace rows -> run-up + launch + TU3 pads), `cmp.py` (TU3 vs port per row),
  `scan_grinds.py` / `show_rows.py` (TU3 traces), `pick_edges.py` + `sweep.py` + `run_case.sh` / `run_sweep.sh` (the sweep), the
  case folders and `results.txt`.

## 5. Open

- **User, 2026-11-11 night: grind friction is still wrong when cavemanning** (off board, throw the board under you, land in a
  grind); to start on 2026-11-12. Leads: in a run mount the board is pulled in at 9..22 m/s while the COM runs at 7..10 m/s
  (research/SKATE3_PHYS_REPORT.md section 5), and a grind's entry velocity 1184 comes from the COM velocity 608: check what TU3
  feeds there, the grind entry from 200 / 201 straight after a 500 / 501 mount, and the TU3 run mounts in tu3-20261031-182128
  (rows 1130..1213, 1731..1818, 32238..32286, 8434..). None of the grinds measured above started from a caveman.
- What the user saw is not identified beyond that. Candidates outside the grind state: the approach (the port's air phase and KnownAir
  lock-on give a different line and COM velocity than TU3 in replays: 182128 row 1240 sails over the ledge TU3 lands on), and
  the speed a grind starts with. A grind logged with the test build (time and place) would show whether friction is involved.
- TU3Trace `yaw_deg` is 180 degrees from the port's deck +Z while riding forward (`make_replay.py` spawns along the travel).
- `launch` from rest loses ~0.3 m/s in the first ticks (the rest of the skater rig settling): HOST harness, not game behaviour.
- Seen in passing, not checked: `main.cpp` revert labels 82C040F0(0) as "zero linear drag" and zeroes the board's linear drag;
  in TU3 0x82C040F0 only filters the truck steer angles (82C0D810).
