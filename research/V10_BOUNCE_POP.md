# The 1.0 "bounce pop": what TU3 changed and the port's toggle

Status 2026-11-11, branch `v10-bounce-pop`. The user: "you used to do 360 pop shuvit grab then get off your board right
before the floor and it would bounce you". Labels: **RECOVERED** (read in the 1.0 / TU3 code or data), **INFERRED**,
**PROVISIONAL**. No 1.0 or TU3 recording of this trick exists. The 1.0 side is read from code only, and the bounce
height comes from the port's physics.

**Identity warning (still open, PROJECT_MEMORY.md / AGENTS.md):** the base `default.xex` reports media ID 1488D4E4.
The public TU3 package names 5C087C2C, and the loader's signature warning is unresolved. "1.0" below means that
base `default.xex`; "TU3" means it plus `default.xexp`. Matching code is candidate evidence, not Xbox verification.

## 1. Inputs and identities

| Item | Identity | Label |
| --- | --- | --- |
| 1.0 base executable `..\skate 3 data\game\default.xex` (same file in `recomp build\source-data\game` and `Skate3Recomp-Windows\game`) | MD5 268efd1b625a1dbfe077b5311a12565c, SHA-256 c4872d72… | RECOVERED |
| 1.0 mapped image `research/private/v10/base-mapped.bin` (0x82000000, 0x1130000 bytes) | SHA-256 ce1e3ae5…; regenerated from that default.xex with the read-only reference's XEX reader (`skate 3 recomp\.local\ida-research\unpack.exe`, a format decode only), byte-identical to its earlier `retail-mapped.bin` | RECOVERED |
| TU3 mapped image `private/menu/tu3-mapped.bin` | the project's recorded TU3 image (tools/prepare_tu3.py) | RECOVERED |
| `..\s3 debug symbols\sk83_tu3.i64` and `sk83_tu3_base.i64` | **Both are TU3.** Copies of both contain the MD5 of `sk83_tu3.xex` (e4e3ae80…) and not the 1.0 default.xex MD5. "_base" means the database with fewer annotations, not the 1.0 build. No IDA database of 1.0 was used. | RECOVERED |
| TU3 title-update package `TU_12K2276_000000C000000.00000000000O3` | STFS file table: `default.xexp` and `data/webkit/EAWebkit.xexp` only. **TU3 patches no game data** (no db.big / physics attributes), so the change is in code. | RECOVERED |

Function matching (`research/private/v10/`, ignored; no diff tool was downloaded):

- `fmatch.py` takes function bounds from each image's `.pdata`: 33,653 in 1.0, 33,940 in TU3.
- It pairs functions by unique normalised-instruction hash, then call-graph propagation, then ordered gap fill.
- `fdiff.py` gives a semantic diff. Each external call is mapped through the pairing, and each lis/lo address is
  compared by the data it points at, so constants are checked by value.
- `bitshift.py` / `flaguse.py` track flag-bit renumbering. `fscan.py` scans everything. `q.py` looks up an address.

## 2. What changed (the change set behind the bounce)

All four items are RECOVERED from the listings of both images.

| # | Function | TU3 | 1.0 | Change |
| --- | --- | --- | --- | --- |
| A | PhysicalPlayerStateChanger::CalcSuggestedState, KnownAir 201 branch | 82D8ADE8 (len 0xD40): 82D8B5B0..B5DC, 82D8B69C..B6BC | 82D5FF10 (len 0xCF0) | two wipeout gates added (below) |
| B | ProcessInput | 82DB4048 (0x153C): 82DB4128..4138 | 82D89368 (0x1528) | 5 instructions added: Processed2480 0x10000 <- Player1296 0x20000 |
| C | PostInput latches (leaf 82DB5CF8, no .pdata entry) | 82DB5DDC..5DE8 | 82D8B0D8..B0F0 has no such store | Player1296 0x20000 <- Processed2480 0x20000 (OB_Dismount), every tick |
| D | the Processed flag bitfield | a new member at 2480 0x10000 | absent | every later flag (2480 0x8000 and below, all of 2484 and 2488) moves down one bit in TU3; layout only |

D accounts for most of the raw instruction differences between the builds (single-bit masks shifted by one).
`bitshift.py` maps them: 1.0 2480 bit 15 (IBM numbering) is TU3 bit 16, and so on through 2484 and 2488. With D
factored out, A..C are the only differences in the KnownAir / in-air dismount path.
The off-board launch 82D7BA78 (1.0 82D50BA0) and BipedAir Enter 82D2E5C0 (1.0 82D03880; the matcher listed it as
"new" because a compiler-generated destructor 82D2E540 was inserted before it) differ only by D.

**A: the two KnownAir gates** (port: `tools/deck_viewer/state_selector.hpp` `select_known_air`; Processed fields in
TU3 numbering):

```
KnownAir 201, TU3:                                           1.0 (82D5FF10):
  2480 0x2000000 (foot plant)            -> FootPlant 601      same
  NEW: Processed2772 (trajectory collision time) < 0.05 s
       and (OB_Air 2476 0x80 or OB_Traj 2476 0x8000)
                                         -> WipeoutGround 300  (absent)
  OB_Air and not 2484 0x01000000         -> BipedAir 501       same
  OB_Traj                                -> BipedGround 500    same
  ... (wipeout, force known air, grinds, airborne branch: same)
  landed (colliding and timer >= grace):
     2472 0x4                            -> PhysicsAir 200     same
     NEW: OB_Unmounting 2480 0x40000, OB_Dismount 0x20000
          or the preceding tick's OB_Dismount 0x10000
                                         -> WipeoutGround 300  (absent)
     2472 0x8000 / 0x4000 ? GroundAnimation 103 : PhysicsGround 100   same
```

The jump target of both new blocks, 82D8B1B8, is `li r3,300` (1.0: 82D602E0). The constant 0.05 s is 0x3D4CCCCD.
Every other float the branch reads has the same value in both images.

B..D add the second gate's "preceding tick" input. PostInput copies OB_Dismount into Player1296 (C). The next tick's
ProcessInput puts it back at 2480 0x10000 (B), after ResetProcessedInput 82BF9EF0. ProcessAnimAttributes 82BDA0D0
only ORs bits into 2480 (one masked insert of 0x8), so the bit survives to the selector.

Its one reader is the gate itself, 82D8B6B4. A scan of every lwz 2480 in TU3 followed by a single- or multi-bit test
covering 0x10000 finds no other site. The leaf-chain scan cannot see a copy of the whole word into another struct, so
"one reader" is RECOVERED for direct reads and PROVISIONAL beyond them.

## 3. Why 1.0 bounces (INFERRED, with port evidence)

1. **RECOVERED (stock data, same in both builds).** In the air, Y (`NewToggleOffBoardState`) is accepted only while
   `TimeToLand > 0.3` s (ActionGraph `onboardgeneral.xml` TransToOffBoardAir). The physics leaves the board only
   when the dismount clip raises OB_Air / OB_Traj (graph_skater attribute 1 / 0).
2. **Port runs.** With a grab, the grab's `ToOffBoard` dismount (`BR_DISMOUNT_fs_INTO_BR_AIR`) starts only when the
   grab's Into clip ends. Off a 360 pop shove-it the FS grab can only begin when the shove-it ends (tick ~136 in the
   runs). So Y pressed ~0.4 s before the floor puts the touchdown inside the dismount clip: OB_Dismount is set, OB_Air
   not yet.
3. **RECOVERED.** At that touchdown TU3's second gate selects WipeoutGround (a bail). 1.0 lands into PhysicsGround 100
   with the board still kicked out: 42 degrees nose-up, no wheel in contact, the rider's COM falling at 5.3 m/s.
4. **Port observation, INFERRED as the 1.0 bounce.** On a downhill landing the next tick goes PhysicsGround ->
   PhysicsAir 200. The deck leaves at about (-3.9, 11.9, 16.1) m/s and the rider's COM at 14 m/s upward. The rider
   rises ~10 m (COM 75.3 -> 85.0 m) and lands riding 2.85 s later.
   - On the flat lane the same input lands riding without the launch. The 1.0 / TU3 difference is then only "bail or
     stay on".
   - The launch comes from the port's ground/contact solver answering a state sequence TU3 no longer allows. Its size
     is not verified against 1.0 (no trace).
5. **The first gate (OB_Air within 0.05 s of the predicted collision) is not reached by these inputs.** OB_Air always
   came 10+ ticks before the landing or after it. In 1.0 that case would enter BipedAir 501 at the floor and run the
   off-board launch 82D7BA78 there. **PROVISIONAL**: not exercised.
6. TU1 is not available, so whether TU1 or TU3 introduced A..D is unknown.

## 4. Other 1.0 / TU3 differences seen near this path (not in the toggle)

- **PhysicsGround Enter 82D37538 (1.0 82D0C6D0), RECOVERED.** The entry target speed (Ground+260; port
  `ground_riding.hpp` `entry_target_speed`) is `|v . forward|` in 1.0. TU3 takes
  `min(|v . forward|, |(v - (v . n) n) . forward|)` with n = Processed464, the wheel normal.
  - Only landings whose forward axis is not perpendicular to that normal differ: nose-down landings ride away faster
    in 1.0.
  - For the bounce landing (nose-up) both give the same value, so it is left out of the toggle. It is a candidate
    follow-up toggle.
- **Grind / air trajectory, PROVISIONAL classification.** A byte + float at the air trajectory's +9663 / +9664 is set
  in 82D66DC0 / 82D67228 / 82D68FE8 and used by the grind functions 82D69D68 / 82D6A840. It looks like a TU3 grind
  approach assist.
- **Other changes, not examined.** 82D3B5E8 copies Skeleton+16176 to +432 at the wipeout. 82D0B0B0, 82D50D00,
  82D54C90 and 82D9DB70 are constructors / initialisers.
- The whole-image scan (`fscan.py`, `scan_all.txt`) lists 1,086 TU3 functions with no 1.0 match and 10,920 matched
  pairs whose token streams differ. Most of the latter are flag renumbering (D), struct offset moves and register
  allocation. They were not audited outside the physics range 82BB0000..82E20000.

## 5. The port's toggle

Default **off = TU3**. On = the 1.0 KnownAir selection.

- `tools/deck_viewer/state_selector.hpp`: `StateSelector::v10_known_air` skips gate A1 and gate A2 (1.0 82D5FF10).
- `tools/deck_viewer/main.cpp`:
  - `--v10-bounce-pop` / `--no-v10-bounce-pop`; F5 toggles it in play (log line `V10_BOUNCE_POP`, window status
    `1.0 bounce pop (F5)`).
  - The selector reads the option every tick.
  - New TU3 port of B: Processed2480 0x10000 <- Player1296 0x20000. Before this the port had C
    (`physical_player.hpp`) but never published the bit, so gate A2's third condition could not fire. It is not
    published with the toggle on (1.0 has no such bit), nor with `--host-dismount-latch` (the old port behaviour).
- `tools/deck_viewer/playtest_config.hpp`: config.ini `v10_bounce_pop = on|off`, written into new default configs.
- `tools/deck_viewer/scripts/v10_bounce_pop.txt`: the trick (University, rolling north down the slope at
  268, 75.6, -520; 360 pop shove-it at 95, FS grab from 118, Y at 138).

The F5 / function-key pattern follows main's F2 (debug camera) and F3 (frame cap). Main has no in-game options
screen for host toggles, and its Extras cheat codes only show TU3's popup text.

## 6. Proof (2026-11-11, `.TESTING BUILDS\builds\v10-bounce-pop`, Release, fresh build of the branch)

**ctest:** 163/163 passed (`ctest -C Release --parallel 4`, gesture tests configured from build-vulkan-debug).

**Hidden runs:** `skate3_deck_viewer --hidden --no-controller --physics-mode easy --script-input
tools/deck_viewer/scripts/v10_bounce_pop.txt`, scratch profile:

| Mode | States after the touchdown | Peak physical COM |
| --- | --- | --- |
| default (TU3) | 163: 201 -> 300 WipeoutGround (ragdoll) | no rise |
| `--v10-bounce-pop` | 163: 201 -> 100, 164: 100 -> 200, 172: 200 -> 201, 335: 201 -> 100 riding | 85.03 m (deck landed at 75.16 m) |

**Sweeps** (Y press tick x mode, spawn variants):

- Y <= 136: an ordinary kickout to BipedAir in both modes.
- Y 137..139 (138..140 depending on the spawn): TU3 bails every time, 1.0 never does.
- Y >= 140: ignored (TimeToLand <= 0.3 s).
- Flat lane (270, 73.1, -493, heading 30): 1.0 lands riding with a one-tick COM snap of 0.22 m.
- Slope spawns z -520 / -518: the ~9 m bounce. Spawn z -516: no launch.

A side-by-side clip of the two modes is in the test build folder (`v10_bounce_pop_side_by_side.mp4`).

## 7. Not done / untested

- **Not played by hand.** Only scripted runs. The in-game F5 key and the config.ini key were not exercised in a
  live session; the hidden runs use the command-line flag.
- **Gate A1 is not exercised.** OB_Air within 0.05 s of the landing, which in 1.0 enters BipedAir at the floor.
- **The bounce's size is unverified.** No 1.0 recording exists. It comes from the port's solver and may differ from
  the console.
- **Ground Enter's speed (section 4) still runs TU3's version with the toggle on.**
