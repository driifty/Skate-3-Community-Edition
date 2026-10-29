# Ollie path: flick to board pop (TU3 trace)

Current checkpoint: pop/hook/clip-event paths are partially ported; the exporter
COM blocker is resolved by the missing RIG_TPOSE add. C++ pose/COM hook integration
is running. Read **OLLIE_POSE.md** for current evidence, tests and explicit
remaining graph/root/interpolation gaps. Historical trace follows.

The addresses below have bounds from TU3 `.pdata`;
the listings are private under `research/private/tu3/evidence/*-ollie-rex.asm`.
Unless a step is marked RECOVERED, its semantics come from the Skate 3 Rust
reference and have been spot-checked against TU3 here, not fully reviewed.
**No hardware verification.**

## Key finding

Skate 3 has **no separate "ollie impulse" on the board**. The pop happens
like this:

1. The recognized gesture becomes animation-graph intents.
2. The ollie animation raises a **jump flag** at its pop frame and supplies a
   **jump strength**.
3. The ground-animation physics state computes a jump velocity from Attribulator
   jump settings, and **sets that velocity on all seven board bodies**, then
   launches the air trajectory.
4. In the air, the hook drive is switched to **angular-only**, so the board's
   orientation follows the animated board pose (the flip/level-out) while its
   position flies freely.

A hand-tuned "pop force" would therefore not be the game's mechanism.

## Chain

| Step | TU3 | What it does | Status |
| --- | --- | --- | --- |
| 1 | `82696030` / `826962D8` / `82697168` … | Flick-it recognition | **RECOVERED, ported** (GESTURES.md) |
| 2 | `82B938D8` (33 insns), listener `8259B878` (85) / `8259B9D0` (22) | Gesture message dispatch | Traced, not reviewed |
| 3 | `82BAEE90` (155) | Graph "Height" operation: `GestureSpeed` × 0.2 (0.27 manual, 1.0 grind) emitted as `JumpHeightOverride`; trick height from the graph attribute or intent | Per Rust, not reviewed |
| 4 | Animation graph + clips | Ollie node plays and raises the attribute flags at the pop frame | **Not recovered** (Rust graph host is ~10.6k lines; animation core ~7.9k) |
| 5 | Skeleton input finalization | Turns attributes into processed `flags_2468` bit `0x00400000` (jump) and `jump_strength` (trick height / height override) | Per Rust, not reviewed |
| 6 | `82D33E30` (196) | GroundAnimation physics: if the jump is active, set the animated velocity on the board, drag 0, launch the air trajectory | Per Rust |
| 7 | `82D93618` (501) | `Toolkit_CalcGroundJump`: jump velocity | **Ported** (transcribed), see below |
| 8 | `82C04168` (leaf) | **Jump path:** every part body's +32 linear velocity XYZ := jump velocity (W, angular kept). 82D33E30 calls this, then drag 0 via `82D9CD60`. (`82C04270` is the separate target-position variant: `(target − deck +16) × (1/dt)`.) | **RECOVERED, ported** |
| 9 | Air enter `82D34388` | Hook angular-only (`82C05658`); COM trajectory with acceleration `822F8B40` | Per Rust |
| 10 | `82C0D330` (164) / `82C04708` (58) / `82C0D5C0` | Hook drive creation and soft enables | 82C04708 spring 5000 (`820C6E1C`), damping factor 2.0 (`82060C50`), calls `82C0D5C0`; **RECOVERED constants** |

### Step 7: `82D93618` jump velocity

Partially **RECOVERED**:

- **Jump flag:** tests `+2468` bit `0x00400000`. If it's clear, the function
  stores 0 to the active byte and returns.
- **Minimum height:** `+2484` bit `0x800` selects mode `+64` versus `+68`.
- **Fixed-velocity branch:** `+2488` bit `0x10000000` selects the
  `forward × 2.3 + up` branch.
- **Divergence:** TU3 never reads `+2480`. The Rust port's "hippy" entry and
  height branch (`flags_2480 & 0x1000`) is **not in this function**. Rust
  combines another path here; do not port that branch into `82D93618`.
- **Formula:** per Rust, still to be reviewed instruction by instruction. The
  target height is interpolated between the mode's min and max heights by
  `jump_strength`, shaped by the `physics_jump` speed graphs. The lift speed is
  `sqrt(−2·g·(height − current COM height))` along the ground normal, plus the
  prepared velocity. A Y bonus and stick adjustments (`jump_controls`) follow.

### Data in the retail db.big

The `physics_jump` default exists: layout 460, which matches offsets up to
+456 in the kernel. `physics_mode` exists: layout 112.

## Step 1 result (pop kernel)

- **Kernel:** `src/ground_jump.cpp` plus the private `src/generated/ground_jump_82D93618.inc`. It is a mechanical transcription. acos `82453298` and clamp `82BD3D90` (two exits) are inlined. PointGraph `82481E10` is host-coded and reviewed branch by branch.
- **Global:** `830BD350` is the CRT splat of 1e-6 (`82F826F8`, table `82FA587C`).
- **Settings cache (`82D94C10`, RECOVERED):** slot 208 of the settings global matches the 460-byte `physics_jump` layout. `place_physics_jump` copies the ranges listed in `ground_jump.hpp`; HippyJumpMin/MaxHeight are not copied.
- **Retail mode heights** (COM heights, metres):

  | `physics_mode` | +64 | +68 JumpMin | +72 JumpMax |
  | --- | --- | --- | --- |
  | easy | 1.53 | 1.71 | 1.71 |
  | normal/default | 1.33 | 1.33 | 1.71 |

- **Tests:** `skate3_ground_jump_tests` runs 18 checks under both policies:
  - full strength at rest on flat ground gives v = sqrt(2·g·H_max) straight up;
  - zero strength reaches the minimum height;
  - only the remaining COM height is launched;
  - no flag means inactive;
  - +2480 is ignored;
  - the +2488 forward branch gives (0, 1, 2.3);
  - stick X steers sideways only;
  - `82C04168` keeps W and angular velocity.
- **Unchanged-Rust differential** (external Cargo harness, read-only crate, 738 fingerprints; 4,096 cases, input `6183ef1b…`):
  - Rust policy: **3,052/3,052 cases without the hippy bit are bit-exact**, including acos and the clamp. All 654 velocity and 147 activation differences are in hippy-bit cases, the documented Rust divergence.
  - Default policy: at most 5.5e-5 relative (vrsqrte/FTZ).
  - Reports are in `research/ground-jump-{rust-policy,native}-msvc.json`.
- **Rust's role:** it is a read-only cross-check, built outside the repo. Nothing in the product links Rust.

## Jump data in the profile (S3DECK03)

`skate3_board_profile DB.big private/deck.s3deck NEW` now writes **S3DECK03**:

- the unchanged S3DECK02 settings (verified byte-identical apart from the
  version byte);
- the raw `physics_jump/default` layout (460 bytes);
- the five raw `physics_mode` layouts (easy, normal, hardcore, motorized, test;
  112 bytes each).

Each in-layout field's big-endian bytes are placed at their own offset. No
names are mapped by hand. `DeckLab::jump_inputs(mode)` places `physics_jump`
into the toolkit cache through the recovered `82D94C10` mapping.

The private file is `private/board-jump.s3deck`. The S3DECK02
`private/board.s3deck` is untouched and still used by the existing smoke test.

| Mode | +64 | +68 | +72 (m) |
| --- | --- | --- | --- |
| easy | 1.53 | 1.71 | 1.71 |
| normal | 1.33 | 1.33 | 1.71 |
| hardcore | 1.33 | 1.21 | 1.71 |
| motorized | 1.33 | 1.33 | 1.71 |
| test | 1.33 | 1.33 | 1.71 |

## Step 2 result: hook drive in DeckLab

All of these were transcribed mechanically (private `src/generated/hook_*.inc`)
and are RECOVERED unless marked otherwise.

| TU3 | What it does |
| --- | --- |
| `82C0D330` CreateHookDrive | Translations +912 and +944 set to 0. Identity rows (`.rdata 82139A10/20/30`) go through `82C00940` (child quaternion → frames+0) and `82C00AF0` (parent → frames+32). Both dynamics halves +960…+988 = (0, 0, 0, 2). It creates a separate static target part. `82AE64F8` registers drive body A = hook body, body B = deck body. |
| `82C00940` / `82C00AF0` | Matrix-to-quaternion, not normalized. Uses the CRT sign masks `830BDB80` (0,0,−0,−0), `830BDB60` (0,−0,0,−0) and `830BDB50` (0,−0,−0,0), from initializers `82F83360/90/C0` (table `82FA0038`). |
| `82C0D5C0` | Angular soft: spring 20000, damping 2·√spring via the rsqrte refinement, strength `0x470C9FFF`, type 1. |
| `82C04708` | Animation soft: animated byte +290 = 1, linear soft (spring 5000 `.rdata 820C6E1C`, damping factor 2.0, strength `0x44E0FFFE`, type 1), then `82C0D5C0`. |
| `82C05658` | Air enter: angular-only. Byte +290 = 1, `82C0D5C0`, linear (0, 0, 0, 2). |
| Ground enter `82D375D0..5FC` (inline) | Clears +290 and writes both halves. The (0, 0, 0, 2) values are **INFERRED**; the register sources weren't traced. |
| `82D9CD60` | Linear drag for all parts = drag × `.rdata 822F860C` (59.999996) into inertia +32. The jump passes 0. |

The constants match those documented in the Rust reference (checked in tests,
not used as inputs).

DeckLab on a full board now has:

- **Hook body:** a separate static body (state 1, zero inverse mass and
  inertia, never integrated) at the board root on reset. It has reaction index
  7; the world contact moves to 8.
- **Hook drive row:** built with the drive builder after the two truck drives,
  matching TU3's creation order. The hook frames are normalized live each tick,
  like the trucks (`82763B08`).
- **API:**
  - `set_hook_target(q, pose)`: the animated board target. This is a **HOST
    INPUT** until the animation is recovered.
  - `hook_enable_animation_soft()`, `enter_air()`, `enter_ground()`.
  - `launch_jump(inputs)`: `82D93618`; if active, `82C04168` and drag 0.

**Validation:**

- **Regression:** with the hook created and disabled, the 1,200-tick
  seven-body smoke is unchanged: body FNV `907bd60540e0ba1c`, 1,209 checks.
  The disabled hook row is bit-for-bit neutral.
- **`skate3_board_ollie_tests`:** checks the hook routine constants and the
  disable/enable transitions. `--smoke private/board-jump.s3deck` then runs:
  - settle 600 ticks;
  - launch with easy mode at full strength: pop vy = 5.7893 m/s =
    √(2·g·1.71);
  - all seven parts carry the jump velocity;
  - air enter with the hook target at the launch pose: the board rises
    1.662 m (ballistic estimate 1.71 m), maximum tilt 0.00019, and lands at
    tick 70.

**Caveat:** this is a free board with HOST inputs for the skater fields (COM at
the deck, up +Y, forward from the deck). In the game, the current COM height is
the skater's, so the remaining height (and the pop) is smaller, and the board
follows the animated board target through the hook rather than flying
ballistically. **Not gameplay; not an Xbox trace.**

## Step 3 trace: what triggers the pop, and how strong

### Authored data (stock files, private)

**Graph.** The motion graph's XML sources ship with the game
(`data/state/MotionGraphIncludes`). `Tricks/Tricks.xml` instantiates
`Tricks/T_Ollie.xml` with `TRICK_NAME="Ollie"`, `ANIM_NAME="B_OLLIE"` and
`MIN_JUMP="0.0"`. A trick start also runs `CreateAttribute attName="PrepareJump"`.

- **Entry:** the Ollie state is entered on the `HasIntent Ollie` precondition,
  which is the gesture output (GESTURES.md).
- **Takeoff.FromAntic** (the normal case, from the anticipation crouch):
  - `PlayAnimation B_OLLIE_G` with a 0.05 s blend;
  - `SetTrickHeight from="AnticStrength" rename="TrickHeight"`.

  Other entries (manual, drop-in, grind) set fixed or derived heights:
  0.6 for drop-in, 0.5 from a grind.
- **Takeoff → LeftGround:** happens on `WillExpire InTime=0.05`.
- **LeftGround:** plays `B_OLLIE_A` (`transType="sequence"`), with the blend
  set from the last animation's `TrickHeight`, then goes on to `InAir` or
  `Land`.

**Clips.** These were dumped from the stock OnBoard/OffBoard Andale banks
through the unchanged Rust `skate-data` loader, used read-only from an external
Cargo harness.

| Tree | Kind | Clips |
| --- | --- | --- |
| `B_OLLIE_G` (takeoff) | PhaseBlend on TRICKHEIGHT | `OLLIE_LOW_G`; `B_OLLIE_WALL_G` (PhaseBlend on TILT_X: `OLLIE_HIGH_WALL_BS_G`, `OLLIE_HIGH_G`, `OLLIE_HIGH_WALL_FS_G`). All 13 frames at 60 fps. Attributes: TRICKHEIGHT 0 (low) / 1 (high), GSTRDISTTOCOG, and MANUALINTO timed at 2/3. **No JUMP.** |
| `B_OLLIE_A` (air) | PhaseBlend on TRICKHEIGHT | `OLLIE_LOW_A` (29 frames), `OLLIE_HIGH_A` (19 frames), wall BS/FS variants (29 frames). **Each carries an untimed `JUMP = 1`** plus TRICKHEIGHT 0/1. |
| `R_ANTIC_OLLIE_N_0_INTO` / `_CYC` (crouch) | Clips | ANTICSTRENGTH 1, COMPRESSION 1, DISTTOCOG 0.9656 |

### What the code does with it

| Step | TU3 | Status |
| --- | --- | --- |
| Clip attributes evaluated each tick | GetAttributes `82D25E30`, Attribute::Init `82D164F8`; an untimed attribute (begin −1) is active for the whole clip | Per Rust, not reviewed |
| Attribute pass | ProcessAnimAttributes `82BDA0D0` / extended dispatcher `82BDB6A4..82BDC4B4` | See below |
| `jump` → +2468 `0x00400000` | `82BDB7E4..82BDB800` | **RECOVERED**, see below |
| `jump_strength` (+2624) | Finalization suffix of `82BDA0D0`: TrickHeight (or MinJump / 1.0 at the configured extremes), raised to the cached `JumpHeightOverride` if larger and allowed | Per Rust, not reviewed |
| `JumpHeightOverride` | Graph Height op `82BAEE90`: GestureSpeed × 0.2 (0.27 manual, 1.0 grind) | Per Rust, not reviewed |
| `PrepareJump` | +2468 `0x200000`; caches stick axes 64/65 for jump controls | Per Rust, not reviewed |

`82BDB7E4..82BDB800` (RECOVERED) works like this:

1. It compares the attribute name with the global at 830C0AEC. That base
   comes from stack slot 96, which holds `lis −31988` = 0x830C0000.
2. That global is filled at start-up by CRT initializer `82F8AC28`, which
   encodes the string `jump` (.rdata 820D02D4) with the base-38 name encoder
   `823C3C78`.
3. On a match, it does `+2468 |= 0x00400000` (`oris 64`).

The encoder folds case, so `JUMP` in the bank matches `jump`.

### So, for a stock ollie from a crouch

1. The flick is recognized as `Ollie` → intents `Trick` / `Ollie` / `GestureSpeed`.
2. The graph enters `Ollie.Takeoff.FromAntic` and plays the 13-frame
   `B_OLLIE_G` blend (low/high by TrickHeight, which comes from AnticStrength).
3. About 0.05 s before that expires, `LeftGround` starts `B_OLLIE_A`. Its
   `JUMP` attribute raises the jump flag on that tick.
4. `jump_strength` is the blended TRICKHEIGHT, or the gesture-speed override
   if that's larger. `82D93618` then launches with it.
5. The physics state moves to air: the hook goes angular-only and its target
   follows the animated board pose from the air clip.

Remaining unknowns:

- the graph runtime's exact timing: when WillExpire and transitions are
  evaluated relative to physics within a tick;
- the trick-height settings flags read by the Height op;
- the Easy difficulty value passed to the recognizer.

## Step 3 port (first pass)

- **`animation_clip.hpp/.cpp`:**
  - AddTime `82D25A00` (elapsed mode; phase-controlled clips refused) and
    attribute status `82D264C0` (6/17/9/5), both hand-ported and reviewed
    against the listings, including `fcmpu`/`ble` NaN polarity where Rust
    differs.
  - Clock offsets: +32 time, +36 previous time, +40 loops, +48 looping byte,
    +49 phase byte.
  - GetAttributes `82D25E30`: untimed attributes always return status 4; timed
    ones pass `(mask & 0x1C & status)` and `(mask & 3 & status)`. Reviewed.
  - Attribute::Init `82D164F8` lanes and times follow Rust (not reviewed).
  - Curve attributes (`82D193E0`) are refused.
  - Name encoder `823C3C78` (base-38).
- **Height op `82BAEE90` (RECOVERED structure):**
  - GestureSpeed comes from intent lookup `8258EDF0`.
  - Height is node `setToValue` (+68/+72), else the TrickHeight intent, else
    the node's `from` attribute (+28).
  - Gesture shaping is gated by two bytes, +1636 and +1884, of the collection
    in slot 292 of settings global `830BFDA4`. The class is **not identified**,
    so they are explicit inputs; Rust hard-codes them as `(true, true)`.
  - JumpHeightOverride = gesture × 0.27 (`820DD4C4`, manual) / × 1 (grind) /
    × 0.2 (`82099280`).
- **`finalize_jump`:**
  - The `jump` flag is RECOVERED (`82BDB7E4`).
  - TrickHeight / MinJump / extremes / override rules follow Rust (not
    reviewed). The extremes thresholds are slot-292 layout +1872/+1876/+1880,
    explicit inputs.
- **Stock data:** `tools/ollie_clip_export` (external Cargo harness on the
  unchanged `skate-data`, read-only) writes the private
  `private/ollie.s3clips` with the trees, clips and attributes as raw bits.
- **`OllieRunner` (PROVISIONAL host sequencing):**
  - Takeoff.FromAntic plays `B_OLLIE_G`; on WillExpire 0.05 it moves to
    LeftGround with `B_OLLIE_A`.
  - PhaseBlend children are *selected* (TRICKHEIGHT low/high, untilted
    TILT_X) instead of blended.
  - The attribute query mask is 0x05 (active and untimed). The mask
    `82BDA0D0` passes is not confirmed.
- **Result:** `skate3_ollie_graph_tests --stock private/ollie.s3clips` runs 18
  checks. On stock data, **JUMP first fires at tick 9 (0.15 s after takeoff
  starts) with strength 1**, in state LeftGround.
- **Viewer:** wired. A right-stick Ollie flick starts the runner. Its JUMP
  calls `launch_jump` (easy mode, HOST skater fields), then air enter with the
  hook target at the launch pose. Wheel contact calls ground enter and
  restores the drag (HOST).
  `skate3_board_ollie_tests --flick` runs the same chain: JUMP at tick 9,
  landing at tick 78, rise 1.66 m.
- **Not yet:**
  - the general graph runtime (conditions, priorities, `waitForTransitions`,
    blend weights);
  - the anticipation crouch states;
  - the skater body (COM height), so the free-board pop is higher than in-game.

## Plan for a real ollie (each step verified against TU3)

1. **Pop kernel:** DONE for `82D93618` and `82C04168` (above). Still to
   do: load `physics_jump` / `physics_mode` from db.big into the profile, and
   the drag-0 call `82D9CD60`.
2. **Hook drive:** DONE in DeckLab (above). The animated target pose is still
   a host input.
3. **Jump flag and strength:** TRACED (above). The flag is the `JUMP`
   attribute on the `B_OLLIE_A` clips; the strength is TRICKHEIGHT /
   JumpHeightOverride. To run it for real, port: clip attribute evaluation
   (`82D25E30` / `82D164F8`), the attribute pass `82BDA0D0`, the Height op
   `82BAEE90`, and enough of the graph runtime to run T_Ollie's states. These
   come from the animation graph (steps 2–5).
   This is the large part:
   - the graph runtime;
   - the ollie node;
   - clip attribute events (pop frame);
   - skeleton input finalization.

   Until it exists, the pop timing and `jump_strength` would have to be
   explicit test inputs, which the user has declined as a stand-in. Recover the
   ollie graph path and clip events before connecting the pop to the flick.
4. **Board in the air:** the angular hook target is the animated board pose
   from the ollie clip (board bone). It needs the clip and the skeleton pose.

## Slot-292 settings and solver iterations (2026-10-26)

**Slot 292 (INFERRED: `anim_motion`, collection `jumping`).**

- The settings global `830BFDA4` is filled at `823BD7F8..823BDC30`. Slot 292
  comes from getter `823C6338` (request constant `0x524CEAAC`); slot 208 is
  `0x5E3A2FB6`. The 32-bit constants are not yet mapped to class names in code.
- The only db class whose layout matches every native load is `anim_motion`
  (layout 1960):

  | Offset | Load | Field type | `jumping` value |
  | --- | --- | --- | --- |
  | +1636 | `lbz` 82BAF004 | bool | 1 |
  | +1884 | `lbz` 82BAF010 | bool | 1 |
  | +1876 | `lbz` 82BDC4FC | bool | 1 |
  | +1872 | `lfs` 82BDC508 | float | 0.495 |
  | +1880 | `lfs` 82BDC51C | float | 0.9 |

  Only `jumping` among its 19 collections has these set.
- **The Rust reference mislabels this block:** it reads +1872 as the bool and
  +1876/+1880 as floats. Native has +1876 as the bool and +1872 as a float.
- **Jump-strength finalization `82BDC4DC..82BDC530`** is RECOVERED:
  - when the jump flag is set and switch +1876 is on: if not TrickHeight >
    low (+1872), MinJump; else if not TrickHeight < high (+1880), 1.0; else
    TrickHeight;
  - unordered comparisons select MinJump (C++ polarity fixed);
  - the override additionally requires `physics_mode` byte +76 (82BDC548),
    which is 1 for easy.

**Solver iterations (Simulation+176): RECOVERED as 50.**

- The solver thunk `82DC30B0` reads +176.
- Writers:
  - Simulation constructor `82AE4D64/4D8C`: 50;
  - `82763E00`: 50 when owner mode == 3, else 25. Its callers `8275DF14..30`
    pass mode 3 when the owner byte +16 is 0, which is the live state
    observed by the Rust reference.
- `physics/default.RWMaxIterations` (25) is **never** read into +176.
- The board profile now writes 50 (S3DECK04).
- The meaning of the owner byte is unknown; the Rust doc cites writers
  `826E5E78` / `826DA6C8`.

**S3DECK04:** S3DECK03 plus the raw `anim_motion/jumping` layout, with 50
iterations. The private file is `private/board-v4.s3deck`, now the viewer's
default when present.

| Test on V4 | Result |
| --- | --- |
| Seven-body settle | FNV `be01a863cd766523`, tilt 1.2e-5, all four wheels |
| Ollie smoke | rise 1.662 m, lands at tick 70 |
| Flick chain | jump at tick 9, lands at tick 78 |

The V2/V3 smokes and their hashes are unchanged.

## Height check against TU3 (2026-10-29, Easy)

Question: is the viewer's ollie too high? Answer from the listing: no, the chain matches TU3; Easy gives every
ollie the full pop by design.

- `82D93618` (IDA decompile, matching the transcription): target COM height =
  lerp(low, high, jump_strength), low = base(+1552) + SpeedCurve(+1424)(speed / max) x (mode min - base),
  high = base + SpeedCurve(+1488)(speed / max) x (mode +72 - base); mode min = +68, or +64 under Processed2484
  bit 0x800; lift = sqrt(-2 x Processed2648 x max(0, target - dot(Processed592 - Processed480, Processed544))).
  Easy +68 = +72 = 1.71 m, so jump strength does not change the Easy pop.
- Processed2648 = 822F8B40 (-9.8), set only by ProcessedPhysIn::Reset 82BF9EF0.
- Processed592 = Skeleton+16144, copied by UpdateRecords 82BD9FB0 from Skeleton+10928, which
  SkeletonState::CalculateCentreOfMass 82BEC1E8 fills with the mass-weighted sum of the 24 physical body
  positions: the physical skater's COM, as the viewer feeds it.
- KnownAir: UpdateRootTransformsKnownAir 82BDE7B8 puts the root translation at comPos - R x Skeleton+10960 (the
  animation COM), so the board's height over the COM comes from the ollie air clip (OLLIE_LOW_A / OLLIE_HIGH_A
  by TRICKHEIGHT).

Measured (deck viewer, flat University spawn; the GRAPH_SKATER pop line now also prints the animation COM and
the deck height):

| Pop | Mode | Strength | Lift (m/s) | Physical / animation COM at pop (m) | Deck rise (m) |
| --- | --- | --- | --- | --- | --- |
| full crouch ollie | easy | 1 | 3.38 | 1.126 / 1.146 | 1.04 |
| full crouch ollie | normal | 1 | 3.38 | 1.126 / 1.144 | 1.04 |
| 4-tick crouch ollie | easy | 0.2 | 3.40 | 1.119 / 1.152 | 0.70 |
| 4-tick crouch ollie | normal | 0.2 | 2.37 | 1.119 / 1.150 | 0.39 |

The physical COM sits 2 cm (ollie) to 6 cm (kickflip) below the animation COM at the pop, which raises the
apex by that much; not checked against hardware. Not reviewed against the listing: the TrickHeight /
jump_strength finalization (82BDA0D0 suffix, Height op 82BAEE90), which sets the strength and so the Normal
height and the clip blend.
