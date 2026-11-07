# skate.Park editor ("GodHand") simulation side: cursor, camera, picking, moving, placing

Research only, TU3 (Xbox 360). IDA copy: `research/private/tu3/symbols/sk83_tu3-pe-cursor.i64`; outputs `research/private/tu3/symbols/pe-cursor/run1..run5/`
(run1 = every function 0x82880000-0x82895000, run2 = item-provider vtables, run4 = 0x8286F000-0x82871400 snap code, run5 = FE handlers; `pe_dump.py` = dump script with SKATE_NAMES / SKATE_VTABLES).
Labels: RECOVERED = read in code/data; INFERRED = deduced from usage; NOT FOUND.
Attribute-field names are unknown (hashes only); a field is written `<64-bit hash>` and the code passes its LOW 32 bits (signed) to `Attrib::Collection::GetData`.
Image for float decoding: `private/menu/tu3-mapped.bin`, base 0x82000000 (verified: "GodHand" string at 0x82181C64).
Tick rate: the GodHand tick uses a fixed dt = 1/60 (0.016666668) and every speed below is "per tick" (per 1/60 s).

## 1. Function table

| Address | Role | Label |
|---|---|---|
| 0x8288B2E8 | GodHand constructor (called from 0x8285B780) | RECOVERED |
| 0x8288BAF0 | GodHand per-frame Update (called from 0x82859E70); spin-lock word at +0 | RECOVERED |
| 0x8288B708 | Enter editor: set up cursor/camera/bounds (called from FE 0x825C5B78 and 0x825C79E0) | RECOVERED |
| 0x8288B9E8 | Leave editor (teardown) | RECOVERED |
| 0x8288B4E0 | SetMode(godhand, mode 0..3) | RECOVERED |
| 0x8288B6A0 | Switch the `objectdropper` attribute collection (a1+5976) by key | RECOVERED |
| 0x8288C148 | Per-tick input driver (calls the next two) | RECOVERED |
| 0x8288C310 | Cursor movement / object rotation from the sticks (modes 1,2,3) | RECOVERED (VMX garbled: finished from ASM) |
| 0x8288CE40 | Camera orbit/zoom accumulators from the right stick and D-pad L/R | RECOVERED |
| 0x8288ADA8..0x8288B278 | 12 input readers (`cInputExec::Execute` of one GodHand action each) | RECOVERED |
| 0x828883D8 | Move the cursor by a vector (leash clamp, set position, drag held item) | RECOVERED |
| 0x82888890 | Smooth the stepped move (10 equal sub-steps) | RECOVERED |
| 0x82888990 | Rotate the held item (continuous or queue a stepped rotation) | RECOVERED |
| 0x82888CE0 | Smooth step of a queued rotation | RECOVERED |
| 0x828882A8 / 0x82887FA8 | Snap camera heading to the held item's nearest local axis (axes for stepped moves) | RECOVERED/INFERRED |
| 0x82887E88 / 0x82887F38 | Set cursor position, with / without park-bounds test and projection | RECOVERED |
| 0x82885C90 / 0x82885E80 / 0x82885B30 | Point inside any park volume / nearest point in volumes / load volumes | RECOVERED |
| 0x82887568 | Cursor tick: hover refresh, validity colour (SetState) | RECOVERED |
| 0x82887B78 | Pick: ray from camera against the 3 item providers | RECOVERED |
| 0x828877A0 | Cursor visual matrix (uses `unk_82181C50`..; render side) | PARTLY |
| 0x82889F58 / 0x8288A5E0 / 0x8288A540 / 0x8288AC90 | Snapping pass (build snap-to / snap-from lists, apply) | RECOVERED outline, internals in 0x8286F-0x82871 NOT FULLY READ |
| 0x82889940 | TestPlacement (provider test + world volume overlap query) | RECOVERED |
| 0x82889B40 | Pick up hover item (hover -> held) | RECOVERED |
| 0x82889438 | Delete / commit-delete the hover or held item (provider +40) | RECOVERED |
| 0x82889D08 / 0x82889A98 / 0x82889DA0 / 0x82889E38 | Release held (provider +36 / +32) / clear hover (+4) / clear +8 | RECOVERED |
| 0x828897E8 | Commit placement of the held item (provider +52) | RECOVERED |
| 0x8288D280 | FE-level "place" wrapper (list -> 0x828897E8) | RECOVERED |
| 0x8288D330 / 0x8288D398 / 0x8288D178 | Discard held / delete held / delete selection wrappers | RECOVERED |
| 0x8288D418 | Pick up what is under the cursor (0x82889B40 + zoom fit 0x8288D488) | RECOVERED |
| 0x8288D1F0 / 0x828891B8 | Start holding a list of items (new item from catalogue or a group) | RECOVERED |
| 0x8288D488 | Auto-zoom so the held item fits the view | RECOVERED |
| 0x8288D840 | Collect the held/hover items into a vector (112-byte entries) | RECOVERED |
| 0x82889548 / 0x82889EA8 | Group-selection phases (0 end, 1 begin, 2 apply) / create the group box item | RECOVERED outline |
| 0x828863A0 / 0x82886CC8 / 0x82886500 / 0x82886B78 | Camera init / camera tick (orbit, zoom, pitch) / camera collision / fixed look-at | RECOVERED |
| 0x8288DC58 | Apply profile options (flags + cursor speed) | RECOVERED |
| 0x8288DB00 / 0x8288DBC8 | Show/hide UI-mode flag / cursor visibility | RECOVERED |
| 0x8288E130 | Create the 3 item providers | RECOVERED |
| 0x82885958 | Create the "VolumeLineBatch" (bounds object, vtable 0x8231558C) | RECOVERED |
| 0x828871B8 | Cursor constructor | RECOVERED |
| 0x825C9580 | FE: copy item lock flags to GodHand+6000 | RECOVERED |
| 0x8288F1B8 | Park budget / feng-shui ratios (+5872): out of scope | seen |
| 0x82877CC0 | Sim-side command queue tick (called from Update while +6014): NOT READ (see pe-ops) | NOT FOUND |

## 2. The GodHand object

Single instance at `Simulation + 0x124` (global `SingletonHolder<Sk8::Simulation>::sInstance`, field 0x124; written `SIM::sInstance[1].IRandom::__vftable` in Hex-Rays). RECOVERED offsets (ctor 0x8288B2E8, Update 0x8288BAF0):

| Offset | Field |
|---|---|
| +0 | spin-lock word (Update returns if already running) |
| +4 | pointer to the mutex-protected render-thread mailbox (sim writes cursor/camera/colour state each tick) |
| +8 / +12 / +16 | `UCC::ObjectItemProvider` (vt 0x82315528), `TerrainItemProvider` (vt 0x82315808), `GroupItemProvider` (vt 0x823157A0). Index = item type 0 object(DMO) / 1 terrain / 2 group (item vtable +48 returns the index) |
| +32 | bounds object (`VolumeLineBatch`, vt 0x8231558C); list of park volumes at +48..+52, 80 bytes each (4 vectors + extent) |
| +5200 | Cursor sub-object (section 3) |
| +5728 | Editor camera (an `editor_camera` attribute instance + state, section 5); matrix out: +5760 xAxis, +5776 yAxis, +5792 zAxis(forward), +5808 eye position |
| +5840 / +5844 / +5856 | camera accumulators this tick: pitch delta, yaw delta, zoom delta (camera+112/+116/+128) |
| +5848 | camera current distance (camera+120), +5852 distance target (camera+124) |
| +5860 | = camera +132: the eye-height CEILING (G.Enter f1; the park editor: world field DDCCAD53668817DD), +5864 = camera +136 byte "fixed camera" (look at the cursor from the fixed eye, no orbit/zoom, zoom ratio forced 0.2), +5866 = camera +138 byte (G.Enter a6: the ceiling on); section 5.1 |
| +5965 | Feng Shui block (`+0x16F0`) `+0x5D`: the catalogue is open (FE writes only: 825CC4F8 in state 53, 825C7480 in state 55); 0x8288F048 then takes the bars' candidate from the catalogue's Cm+32 (remaining.md 1.7; ported in both states since round 9) |
| +5872 | park budget stats (0x8288F1B8; "FengShuiWarning" threshold 0.75) |
| +5968 | telemetry/park info helper |
| +5976 | `Attrib::Instance` of the `objectdropper` class: key 0xD7EDBD362D7D2152 "default" (set by `0x8288B6A0(godhand, 763175250=0x2D7D2152)`); other keys used: -1247178390 = 0xB5A9916A "manipulate"; "free_cam" and "object_spawner" keys are in the collections |
| +5992 | MODE: 0 off, 1 free (analog move), 2 rotate, 3 stepped/accelerating (section 4) |
| +6000 | lock flags: bit0 lock left/right, bit1 lock forward/back, bit2 lock elevation, bit3 rotation disabled, bit4 LT advanced modifier disabled |
| +6004 / +6008 | float yaw sign (invert X: -1) / pitch sign (invert Y: -1), default 1.0 |
| +6012, +6013 | byte, "active" byte (Update does nothing unless +6013 = 1) |
| +6014 | byte (1): run the sim command queue under the critical section at +6016 |
| +6048 / +6049 | bytes: UI visible, (set 1 by 0x8288DB00); +6048 = mailbox +300: the FE blur request (+461) and its stencil mask (RenderMan+0xDDE) in states 53 and 55 (remaining.md 6.2.2) |
| +6052 | int: stepped-move repeat counter |
| +6056 | float: elevate acceleration factor (0.3 .. 3.0) |
| +6060 | byte options: bit7 snap ON, bit6 collision(AllowCollision) ON, bit5 invert X, bit4 invert Y, bit3 persistent advanced-rotate; ctor sets `(b & 7) | 0xC0` |
| +6064 | float cursor speed (default 1.0) |
| +6068 / +6069 | bytes: yaw/pitch rotation input used this tick |
| +6076 | byte: stream focus (`cGameAssetManager::MoveStreamFocus(cursor pos)` every tick) |

Options source: profile word at `(*(0x8306707C)) + 652` = {u32 flags, float speed}; `0x8288DC58(godhand, &word)` copies flags to +6060, speed to +6064, sets +6004/+6008 to -1 when bit5/bit4, C+16 (snap on) = bit7, C+492 (collision) = bit6.
Native getters (FE): `GetCurrentSnapState` 0x825B5650 = bit7; `GetCurrentCollisionState` 0x825B5688 = bit6; `GetCurrentInvertXAxisState` 0x825B56C0 = bit5; `GetCurrentInvertYAxisState` 0x825B56F8 = bit4; `GetCurrentCursorSpeed` 0x825B5730 = `clamp(int((speed - 0.4999) * 10), 0, 10)` (speed 0.5..1.5, 1.0 = level 5). `IsFineTuneModeEnabled` 0x825B6740 reads FE state byte (+717; INFERRED = the stepped mode 3 held with LB).
Entry defaults: FE 0x825C5B78 (spawner-in-world entry) stores `flags & 0x37 | 0x48` (snap off, collision on, bit3 on); FE 0x825C79E0 (full park editor) stores `flags | 0xC0` (snap on, collision on) and copies the speed.

### Tick order (0x8288BAF0, RECOVERED)
1. spin-lock; return if not `+6013`.
2. for the 3 providers: `vtable+12(dt = 1/60)`.
3. if `+6014`: enter critical section +6016; 0x82877CC0 (command queue, not read); 0x8288F1B8 (budget); leave.
4. 0x8288C148: read the FE input (`FrontEndManager` local-player pad); `moving` = |RightMove-LeftMove|+|Fwd-Back|+|Up-Down| > 0.0001 (mode not 0/2); 0x82889F58 (apply a finished snap job); if mode != 0: 0x8288C310 (cursor) then 0x8288CE40 (camera input); if moving: update C+15 = (LT not held) (calls 0x8288AB50 when LT becomes held), 0x8288A5E0 (start a new snap job).
5. 0x82887568 (cursor tick).
6. stream focus (+6076).
7. 0x82886CC8 (camera tick) ; clears +5865.
8. 0x82887B78 (pick) with camera matrix.
9. publish to mailbox: item state 3 or 4 (`+6049`?4:3), camera matrix (+5760..), cursor visibility byte (+112), cursor pos etc.; mode 3 also publishes axes 0x828882A8 (mailbox +208/+224).

## 3. The cursor (object at GodHand+5200 = C)

Layout (ctor 0x828871B8, RECOVERED): C+0 held item ptr; C+4 hover item; C+8 second hover (group box); C+12 byte (1: "validity colouring"), C+13, C+14 (group-select active), C+15 (= LT not held), C+16 (= snap option); C+20 attribute instance `editor_cursor`/`objectdropper` key (class 0xDEC.. in code; fields below); C+80 float 0.25, C+84 = field `152E78A29D757762` (0.4), C+88 = field `C425B92F9E0C26C1` (0.7) (visual params for the render side; C+88 reset to 1.0 / C+80 = `9745F74AEB5231D5` 0.02 while holding, per 0x82887568); C+96 position (vec4); C+112 leash anchor (vec4); C+128 byte leash active; C+132 pointer to provider array (= GodHand+8); C+136 pointer to bounds object (GodHand+32); C+144 forward axis snapped to item, C+160 right axis snapped (0x828882A8), C+140 axes valid; C+176 camera-right axis cache; C+208 byte; C+224..C+256 last placed rotation (3 rows); C+272 byte; C+416 rotation-step active, C+432 axis, C+448 progress, C+452 total; C+456 move-step active, C+464 dir, C+480 progress, C+484 total, C+488 step size; C+492 byte (collision flag = option bit6, default 1); C+496/C+500 two `UCC::SnappingBatch` jobs (0x134B0 bytes each); C+504 snap result id (4 = none); C+508 snap job pending; C+509 snapped; C+510; C+512 provider mask (bit i set = provider i ignored in picking).

### 3.1 Input mapping (input.cfg lines 336-370; actions 184-210, registered in `InputManager::LoadInputMap` 0x82697740)
RECOVERED (file `build-dist/.../data/config/input.cfg`; same text as miscboot.big):
```
184 Cursor_MoveLeft    = LStickL^3     185 MoveRight = LStickR^3   186 MoveForward = LStickU^3   187 MoveBack = LStickD^3
188 Cursor_ElevateUp   = DPadU.held    189 ElevateDown = DPadD.held
190..195 Cursor_Simple_Move{Left,Right,Forward,Back}, Simple_Elevate{Up,Down} = LStick{L,R,U,D}.repeat, DPadU.repeat, DPadD.repeat
196 Camera_RotateLeft = RStickL^3   197 Right = RStickR^3   198 Up = RStickU^3   199 Down = RStickD^3
200 Camera_ZoomIn = DPadR.held       201 Camera_ZoomOut = DPadL.held
202 Rotate_Left/203 Right/204 Up/205 Down = LStick{L,R,U,D}^3
206..209 SimpleRotate_Left/Right/Up/Down = LStick{L,R,U,D}.repeat
210 AdvancedModifier = LTrigger.held
```
The cubic stick response is therefore in the input map (`x*x*x` of the per-direction magnitude after the normal stick deadzone). Reader helper -> action: 0x8288ADA8=184, AE18=185, AE88=186, AEF8=187, AF68=188, AFD8=189, B048=200 (ZoomIn), B0B8=201, B128=202, B198=203, B208=204, B278=205. 0x8288C310 also reads 190-195 (`.repeat`), 206-209 and 210 directly.

### 3.2 Speed (0x8288C310 top, RECOVERED)
```
t = (camera.dist(+5848) - camMin) / (camMax - camMin)      // camMin = editor_camera 5.0 (7F9E4FD28E069D0B via 0x828769E0), camMax = editor_camera C1D41A1A66112171 = 40.0
if (+5864) t = 0.2
v20 = Graph(objectdropper.D6BCD32064145E72, t) * speed(+6064)
```
Graph = `Sk8::PointGraphEval::Evaluate(8 points, x = data+0x10, y = data+0x30, t)` (0x82481E10), piecewise linear. Data blob (80 bytes): header words {0, 0.2, 1.0, 1.5} then x[8] then y[8]:
- `default`: x = {0, .125, .25, .375, .5, .625, .75, 1.0}, y = {0.2, 0.3625, 0.525, 0.6875, 0.85, 1.0125, 1.175, 1.5} (slow when zoomed in, fast when zoomed out).
- `object_spawner`, `free_cam`: same x, y = 1.0 for every point (constant speed).
Per-tick movement amounts (all RECOVERED):
- horizontal `h = objectdropper.BF2D64741246823F * v20` : default 0.5, object_spawner 0.35, free_cam 0.3. Applied as `(Right - Left)` along the camera-right-flat axis and `(Forward - Back)` along the camera-forward-flat axis (forward = camera forward with y removed and renormalised, GodHand+5824); each `^3` stick magnitude 0..1. Only when lock bits 0/1 are clear.
- elevate `e = objectdropper.23E188CB1C0B3760 * v20 * accel(+6056)` : default 0.15, spawner 0.1, free_cam 0.1; `(ElevateUp - ElevateDown)` along world +Y; lock bit2 disables. `accel` = 0.3 when no elevate input, else `min(accel + 0.15, 3.0)` per tick (so it ramps 0.3 -> 3.0 in 18 ticks).
- in `free_cam` (`objectdropper.D41775D720BA7D9E` = true, default false) the zoom actions (200/201) also move the cursor along camera-up (+5792? row) by `(ZoomIn - ZoomOut) * F352DA22.. * v20` with `objectdropper.0756B823F352DA22` = 0.3 (default 0.0).
Result vector -> 0x828883D8.

### 3.3 Modes (SetMode 0x8288B4E0, RECOVERED)
- 0 off (no cursor input), 1 free analog move, 2 object rotate (left/right/forward/back movement zeroed, elevate still works), 3 stepped/"accelerating" move.
- Leaving mode 2: mailbox byte +144 = 0 and 0x82888CE0 (finish rotation). Leaving mode 3: C+5340(cursor +140)=0, finish move step, mailbox +192/+193 = 0, counter +6052 = 0.
- Entering mode 2: mailbox +144 = 1, 0x8288BF28(1) (refresh axes), 0x8288AB50. Entering mode 3: 0x828882A8 (axes from camera heading +5824), mailbox +208/+224 = axes, mailbox +192/+193 = 1.
- FE selects the mode (0x825CA178, RECOVERED; button codes INFERRED = LB/RB): code 6 pressed (and item lock bits allow) -> mode 3 and FE sub-state +516 = 1; code 7 pressed -> mode 2, +516 = 0; their release codes (50/51) -> mode 1, +516 = 2. Item lock bits copied by 0x825C9580.
- Mode 3 details (0x8288C310): if LT (210, and not flag bit4) is held the stepped logic is bypassed and analog movement is used (counter reset, pending step finished). Otherwise each of the 6 `.repeat` actions (190..195) that is active yields a step `s = 0.75` for the first 3 pulses, `2.25` once the counter (+6052) >= 3 (counter increments every tick any input is active, resets when none). Only the axis with the larger value moves (left/right vs forward/back; elevation separate). The step vector is expressed in the held item's nearest local axes (+5344/+5360 row = cursor +144/+160 from 0x828882A8/0x82887FA8) and applied through the animated path: 0x828883D8(vec, a3=1) stores dir (unit) + total length at C+464..C+488 with per-tick step = min(remaining, 0.1*total) (10 ticks) via 0x82888890; a second pulse during a running step just adds to the total (C+484 += len, C+488 = 0.1*len).

### 3.4 Moving the cursor (0x828883D8, RECOVERED)
Non-animated branch:
1. `p' = C+96 + move`.
2. If `editor_cursor.26835378D7B948AF` (Bool, true) and leash `C+128`: horizontal offset from anchor `C+112` is clamped to radius `editor_cursor.893DA1B966231D76` = 9.0 (xz, renormalised), vertical `|p'.y - anchor.y|` clamped to `editor_cursor.0B2454C666410860` = 7.0. The leash is only enabled by the "spawner in world" entry (0x825C5B78 passes anchor = skater pos + (0,1,0), `a33 = 1`); the full park editor entry (0x825C79E0) has no leash.
3. Set position: no held item -> 0x82887E88 forced; held item -> 0x82887F38 (position must be inside a park volume: `0x82885C90` = point inside any 80-byte volume; otherwise the nearest valid point `0x82885E80`, margin 0.0001).
4. If an item is held: translate it by the actual cursor delta (`0x82888F28`: item vtable+8 get matrix, +32 set matrix).
There is NO ground raycast for the cursor: it flies freely in 3D inside the park volumes, start position = skater position + (0, 1, 0) (0x825C79E0, RECOVERED). "Height above ground" does not exist for the cursor; ground contact only enters through the placement test (section 7).
Park volumes: trigger volumes referenced by an array of 64-bit asset IDs (attribute key 1422494317 = 0x54 0xC16 ... of the world collection `sGameInfo.worldFile[28]`, indexed per entry; 0x825C79E0) turned into oriented boxes with `TriggerVolumeUtils::ComputeTriggerVolumeTransform/RadiusUtil` (0x82885B30). If the list is empty (`GodHand+48 == +52`) all positions are accepted.

## 4. Rotation of the held item (mode 2, 0x8288C310 + 0x82888990, RECOVERED)
- Disabled when lock flag bit3. First `0x8288BF28(a,0)` refreshes cached axes (C+144.. from camera matrix +5760.. and held item).
- Advanced (analog) path when `(LT held && !flag bit4)` or option bit3 (+6060 & 8): finish a pending stepped rotation, then `X = (Rotate_Up(204) - Rotate_Down(205)) * k`, `Y = (Rotate_Right(203) - Rotate_Left(202)) * k`, `k = objectdropper.32D332B6A37CB956` = 0.04 (default, free_cam) rad per tick at full deflection (2.4 rad/s). Only the larger of |X|,|Y| is used: Y -> rotate about world +Y (`gJVector`) with flag C+208 = 0; X -> rotate about the camera-right axis snapped to the item (C+176 = cursor `+5376` row) with C+208 = 1. Continuous: `0x82888990(axis, angle, a4=0)`: Rodrigues rotation of the item's matrix about its own position, `item vtable+32` sets it.
- Simple (stepped) path (LT not held): reads 207/206 (SimpleRotate_Right/Left, yaw) else 208/209 (Up/Down, pitch). Each press = +-90 degrees (`90.0 * 0.017453292`, constants `unk_82181C50` = 90.0, `kInclineAngle` 0x8206D110 = 0.01745329), yaw axis = world +Y, pitch axis = cursor +176 axis. The call is `0x82888990(axis, angle, a4=1)`: queues a rotation (C+416=1, C+432 axis, C+452 total; accumulates if one is running); `0x82888CE0` applies it as steps of at most 0.15 rad per tick (`min(|remaining|, 0.15)` with sign) until done. If the queued rotation is rejected (returns 0), the code refreshes axes (0x8288BF28(1)) and retries.
- No 45-degree rotation step was found in this code; 45.0 in `editor_cursor.31255295B85ECC39` is the SNAP angle (section 8).
- Fine tune: the stepped move (mode 3) with smaller step 0.75 m (first 3 pulses), grown to 2.25 m; "RefreshFineTune" UI state is FE-side (INFERRED mapping).

## 5. Editor camera (GodHand+5728, RECOVERED)
Init (0x828863A0): dist = target = `editor_camera.61D0436EB466B4C3` = 20.0; pitch delta start = `93D10E5C9044D9EC` -20.0 deg * 0.01745329 (stored in camera+112); yaw delta 0; zoom delta 0; flags +136/+138 = 0, +137 = 1; axes = identity; eye = cursor pos. Entry values per entry point come from collection `godhand_camera_start` (read by 0x82515A38/0x82516250, ring-of-camera-positions code, not the editor tick): `default` {829B..False, 2B81..40, D0A3..7.5, 5D1D..0, 613D..25, B215..6.7, 1C32..0.5, F48A..3, FCD0..1, 5CDE..8}, `object_spawner` {True, 40, 14, 3, 5, 13, -, 4}, `object_dropper` {40->30, 12, 20, 8, 0.5, 3, 2, 8}; exact meaning NOT FOUND.

Input accumulation each tick (0x8288CE40, only when `+5864 == 0`):
- yaw `+5844 += (+6004) * objectdropper.D5ABC2A4567B072F(0.04) * (RotateRight(197) - RotateLeft(196))` (the code adds the larger side only), pitch `+5840 += (+6008) * objectdropper.E2A0591E7E13858C * (RotateUp(198) - RotateDown(199))` (0.03 default, 0.02 free_cam).
- zoom (only when mode != 0 and a held item exists, `**(+5744) != 0`): `+5856 += objectdropper.5A1E29986CA4DCFC * (ZoomOut(201) - ZoomIn(200))` (0.7 default, 1.0 free_cam). In `free_cam` D-pad L/R instead move the cursor up/down (section 3.2).
Camera tick (0x82886CC8):
1. If `+136`: fixed look-at (0x82886B78).
2. Holding an item: `dist_target += zoomDelta`; `dist_target = clamp(dist_target, min = 5.0 (editor_camera 7F9E4FD28E069D0B), max = 40.0 (C1D41A1A66112171))`; `dist += (dist_target - dist) * L` with `L = editor_camera layout float[0]` = 0.7 (smoothing). Pitch limits from the layout floats: [5 deg, 80 deg] (`[1]`=5.0 and `[3]`=80.0, `F648C924`/`2355E78B`/`42414237`).
3. Not holding (free look): pitch limits -80 deg / +60 deg (layout `[2]` = -80.0 `0F3107CD`, `[4]` = 60.0 `D506436B`).
4. Yaw/pitch: pitch = angle between flat forward (+96) and camera Z about the right axis (+ the delta), yaw rotates the flat forward; yaw sign of the delta is negated when nothing is held.
5. `eye = cursorPos - dir * dist` (dir from pitch/yaw), look-at = cursor position, up = +Y (`Matrix44AffineFromLookAtUpEyePos`). Then flat forward (+96) = camera Z with y = 0 renormalised; deltas reset.
6. Collision (0x82886500): three sphere casts radius 0.4 (cursor -> eye, previous eye -> eye, category 3) with the collision manager (`Simulation mWorkspace` object, vtable +60 acquire / +28 cast); on hit the eye is pulled to the hit and `dist` reset to the hit distance (and target when zoom delta != 0). Optional floor: `+138` set -> eye.y >= `+132`.
7. FOV used for fit: `objectdropper.7F95A55E58B1CC17` = 62.5 (degrees; half = 31.25), see auto-zoom.
Auto-zoom when an item is picked up (0x8288D488): `needed = extent_of_item * 0.5 / tan(31.25 deg)`; the camera target distance is moved towards it only if larger than the current (one-shot, +5856 adjusted); skipped if `+5864`.
Other editor_camera fields (`4E5C84FB..`=0.05, `7D9599E7`=1.0, `F707F4EB`=40, `1FD11E7A`=80, `55AAD3FF`=5, `7F9E4FD28E069D0B`=5 (used as min dist), `61D0436E`=20, `93D10E5C`=-20): only 61D0/93D1/7F9E/C1D4/layout floats are read by the code found; the rest NOT FOUND.

### 5.1 The height ceiling and the fixed camera (round 8, 2026-11-06, IDA copy `sk83_tu3-pe-ui8.i64`, RECOVERED)
* G.Enter 0x8288B708 writes, after the camera init 0x828863A0 (which zeroes camera +132 / +136 / +138) and the look-at 0x82886B78:
  `G+5864 = a9`, `G+5860 = f1`, `G+5866 = a6`. Camera = `G+5728`, so these are camera `+136`, `+132`, `+138`.
* 0x82886500 begins (0x82886524..0x8288657C): `if (cam+0x8A && eye.y > cam+0x84) { eye.y = cam+0x84; changed = 1 }`, before its casts. The
  park editor's entry 825C79E0 (0x825C7E90..0x825C7ED0) passes `a6 = 1` and `f1 = GetData(world collection, DDCCAD53668817DD)` (absent ->
  the zero float 0x830D0850): db.big `default_skateparks` 12, `dist_megapark` 45, `dist_startpark` 35, `dist_downtownpark` 25,
  `dist_industrialpark` 29 (the `_full` / `_empty` variants inherit). The spawner's 825C5B78 passes `a6 = 0`, `f1 = 0.0`.
* With `a9` set (the spawner; the catalogue's 825CC4F8 too) camera +136 makes 0x82886CC8 only re-run 0x82886B78: the eye stays where
  G.Enter put it (startVec) and looks at the cursor (`cursor+96`), distance = |cursor - eye|.
* Port: `GodHandEnterParams::camera_ceiling` / `camera_ceiling_y` and `GodHand::enter` (camera +138 / +132; +136 = `fixed_camera` now also
  sets the look, which the spawner needs), `assets/park_world_data` `ParkWorldFields::camera_ceiling` (DDCCAD53668817DD through the
  inheritance chain), `park_editor::camera_ceiling` (`load_world_data`), main.cpp's entry. `GodHand::camera_collision` is unchanged (its
  ceiling test was already first). Test: `park_godhand_tests` `test_camera_ceiling_and_fixed_eye`.
* Verified (hidden, `build-parkvalid`, Downtown park `dist_downtownpark_full`, `60:option,80:select,100:select,140:pad=up/450,600:pad=left/200`):
  `camera ceiling 25 (world field DDCCAD53668817DD)`; the held item rises to the park volume's top (cursor y 20.0), then zooming out to
  40 m keeps the eye at y 25 exactly (`eye 66.0522,25,-103.709`). StartPark (35) cannot reach it: its roof stops the camera at ~27 m.

## 6. Picking / highlight (0x82887B78 + providers, RECOVERED/INFERRED)
- Each tick when nothing is held (`C+0 == 0`): for each provider not masked (C+512), call `provider.vtable+28(origin = camera eye (+5808), dir = camera forward (+5792), len = editor_cursor.E1CD8EB7B8E57904 = 200.0, radius = editor_cursor.1E93420AA852ED21 = 0.35)`. So the ray goes from the camera eye through the screen centre = through the cursor, sphere-cast 0.35 m, up to 200 m. Hit item (nearest, INFERRED) becomes `C+4` (hover) or `C+8` when group-select (C+14); `item.vtable+76(C+12?1:0)` = highlight state.
- Object provider pick (0x82882BC8): capsule/sphere cast against the collision world (acquire query `vtable+60(1,3,1)`, cast with filter mask category 3), take the hit entity (`LWEntityMan<Prop>`), require a dynamic prop that is editable (vtable+124 == 0) and has a valid asset id; wraps it in a 0x38-byte `Editor::SelectableObject` (vt 0x823154C0, +4 = 1 existing world object, +8 prop, +16 assetId).
- Terrain provider pick 0x8287C260 (reads the terrain manager); wrapper `SelectableTerrain` (0x48 bytes, vt 0x82315870).
- Pick up: FE (0x825C9818) calls `0x8288D418`: only if nothing held: `0x82889B40` (hover -> held: provider vtable+48(hover) re-creates the item as the "held" copy; then clamps to bounds via 0x82887F38) + auto-zoom 0x8288D488 + flag `+5968`. Type 2 (group) with an empty list is not picked.
- Colours/states set through `item.vtable+76(state)` (RECOVERED values from 0x82887568, 0x82889F58, 0x8288BAF0): 0 normal/off, 1 held "no check", 2 valid/snapped (used when C+12 or after a snap), 5 invalid (red, INFERRED), 3 / 4 = held items while the UI is hidden/shown (`+6049 ? 4 : 3`). Tint colours (attribute class `skatepark_presentation`): `selection` {D6FC..(0.216,0.647,1,1) blue, 89ED..(0.031,0.063,0.063,1), 68D9..(0.990,1,0.622,1) pale yellow, 9117..(1,0,0,1) RED, B615..(0.125,0.125,0.125,1)}, `axis` {598B..(0.216,0.647,1,1), 3C8F..(0.057,0.260,0.417,1)}; mapping of each to a state NOT FOUND.
- Group selection (`FEObjectDropperScreenMode_GroupSelect`, group provider vt 0x823157A0, 0x4A60 bytes): INFERRED design: a "group box" item (a white-tinted item with asset id -1, created by `0x82889EA8` via provider[2] `vtable+24`) is held at the cursor with flag C+14 = 1; the group provider +76/+68 (`0x82879EB0`, `0x82879CC0`) collect the items that overlap its volume (octree query over the world items of the 3 providers) into one group item (80-byte entries: item ptr + relative matrix); `0x82889548(case 0 end, 1 begin, 2 apply)` handle the phases; the box size/shape rule (radius vs AABB) NOT FOUND. Hide / show selection: FE modes `HideSelection`/`ShowSelection` call item vtable calls; NOT READ.

## 7. Placing, validity, collision (RECOVERED)
Validity every tick (0x82887568): `ok = TestPlacement(held matrix, C+492)` (0x82889940): `provider.vtable+56(item, matrix, collisionFlag)` then, if C+128 and ok, a world query: box query on the collision manager (`vtable+28` with the item's bounds `item+48`, category mask 3 hit flags) and `ok = no hit`. Then `item.vtable+76(state)`: if `C+12`: state = ok?2:5; else if `C+13==0` or ok: 1 else 5.
Object provider (DMO) test (0x82883180 -> +60 0x82882E68 -> +64 0x82883068):
- set up an overlap-query context (0x82878BF8/C80/D58);
- +60: when the park volume list is non-empty the item origin (matrix transformed) must be inside a volume (`0x82885C90`); then it shoots two downward rays (length 20.0, tolerance 0.05, categories 1 and 2) to find the terrain tile(s) under the item (stored at item +44/+48);
- +64: rejects if the second hit is higher than the first by > 0.000001; otherwise asks the dynamic-object manager `ILWDynamicObjectMan.vtable+4(assetId, matrix, mask)` with mask 127 (world prop) or 116 (item flag +24 set) whether the object fits (no overlap).
Terrain provider test (0x8287CF00 -> +60 0x8287C400 -> +64 0x8287CAC8): checks the connection/occupancy sockets of the piece against neighbours ("tile height" compare with 0.000001, 6 socket slots, asset kind 6/9 rejects); when `collisionFlag == 0` an additional overlap test `0x828784A0` must pass. Hence C+492 = option bit6 = AllowCollision (INFERRED naming: ON means overlap with other pieces is tolerated; the UI toggle `GetCurrentCollisionState`).
Place (A) in hold state: FE 0x825CA178 (button code 2) -> `0x8288D280` -> `0x828897E8`:
1. finish pending rotation/move steps (0x82888CE0, 0x82888890);
2. `TestPlacement`; if it fails return 0 (FE plays an error sound 0x9A81F2E6 / 0x...), nothing changes;
3. `item.vtable+76(0)`, `item.vtable+72(0)`; `provider[type].vtable+52(item, outMatrix)` = commit;
4. `C+0 = 0`, snap result cleared (C+504 = 4), `C+224..256` = rotation of the placed item.
Commit for a terrain piece (0x8287BE50, vtable +52): get asset id (item vt+4), if an instance of that id exists remove it (`0x828687C0` + `0x82866838` = remove terrain piece), then `0x828662B8(terrainMgr, assetId, matrix, pos(item vt+96), 0)` creates the "Terrain Piece" (288-byte object via `0x82865108`, registered in the terrain manager) and `0x82866838(mgr, piece+148)` finalises (recomputes neighbours/collision, INFERRED). New items from the catalogue: terrain `+24` = 0x8287BD28 (`0x828662B8(... flag 0)` then wraps `SelectableTerrain`); DMO `+24` = 0x828827C0 (`0x82883828` creates the dynamic prop through the LW object manager, wraps `Editor::SelectableObject`), DMO commit `+52` = 0x82882918 (`0x828839A0` delete the old, `0x82883828` re-create at the final transform).
Cancel (B): FE 0x825CA178 code 3 -> `0x8288D330` = `0x82889A98` (held.vt+76(0), provider.vtable+32(release/delete the temporary item), C+0 = 0, C+504 = 4) then returns the cursor to the camera focus `GodHand+5808`; FE leaves the hold state with `0x825CC4F8(a1,1)`. Delete (code 4): `0x8288D398` -> `0x82889D08` (provider vtable+36(item, 0) true -> C+0 = 0) then FE `0x825CC4F8`.
Pick-up of an already placed terrain piece (0x8287BF78, +48): creates a held copy at the same transform with the original's terrain-material (`piece+208` 16 bytes) via 0x828662B8(flag 1) and releases the old selectable; CORRECTION (2026-11-06, ASM 0x8287BFF4..0x8287C004): it then calls 0x82866838 with the ORIGINAL's serial (piece+0x94), so the committed piece is removed at pick-up (view rebuilt) and the commit re-creates it with a new serial (collision_bake.md 2.4).

## 8. Snapping (RECOVERED outline)
Option bit7 (C+16). Constants (`editor_cursor`): snap distance `B0C05776CE3E2630` = 1.5, snap angle `31255295B85ECC39` = 45.0 deg (stored as radians). The pass (0x8288A5E0): builds `UCC::Cursor - Snap To List` from the 3 providers' `vtable+72(box, list)` where `box = item bounds (vt+24) +-0.75` on each axis, and `UCC::Cursor - Snap From List` from the held item's own snap points (item vt+52 count / +56 get, +60 count / +64 get), then the lists are matched by 0x82870388 / 0x82870F68 (UCC::SnappingBatch jobs, `SnappingBatch` 0x134B0 bytes at C+496/+500, 2 jobs). The job param block (0x82889F58): distance 1.5, angle 45 deg*pi/180, 0.025, 0.75, 0.3 (tolerances, INFERRED), counts 1/1/3, flags. The result (0x82889F58) is either: no snap (C+509 = 0, C+504 = 4, item vt+40 reset), or snapped: the item matrix is replaced (`vt+36`) and state 2 set, C+509 = 1, C+510 = result of 0x8288AC90 (accepts the new snap when it differs from the last one and is not the "none -> A" transition; `unk_82181C4C` threshold tests), C+504 = snap-set index. While LT is held and the item vt+68() is true the pass is skipped (free placement). `Procedural Snap To List` (0x8286F7E8/0x828709E8/0x828710B8) is the second (procedural) variant. Snap of the pieces' edges/sockets and grid: the target points come from each item provider's snap list (terrain sockets / DMO "snap" locators); internals of 0x8286F-0x82871 NOT FULLY READ (decompiled in run4: 8286F7E8, 828709E8, 828710B8, 82870388, 82870F68, 8286FF10).

## 9. Collections (db.big `data/db/skatercollections`, values RECOVERED)
`objectdropper` (class 0x8F17062DAC4439CC; keys: default D7EDBD362D7D2152, object_spawner 0E4B664580F987BE, manipulate F363F96CB5A9916A, free_cam 3340A8163F2B09C8):
| field | default | object_spawner | manipulate | free_cam | use |
|---|---|---|---|---|---|
| C4A69E25CD2DC747 | 1.0 | 1.0 | 1.0 | 1.0 | not read in the code seen |
| D9DEC2550CCCE506 | 40.0 | 40.0 | 40.0 | 40.0 | not read |
| 23E188CB1C0B3760 | 0.15 | 0.10 | - | 0.10 | elevate speed |
| 7F95A55E58B1CC17 | 62.5 | - | - | - | camera FOV (deg) for auto-zoom |
| 0756B823F352DA22 | 0.0 | - | - | 0.3 | D-pad L/R cursor-up speed (free_cam) |
| D41775D720BA7D9E | false | - | - | true | zoom buttons move the cursor vertically |
| BF2D64741246823F | 0.5 | 0.35 | - | 0.3 | horizontal speed |
| E2A0591E7E13858C | 0.03 | - | - | 0.02 | camera pitch rate |
| 32D332B6A37CB956 | 0.04 | - | - | 0.04 | analog rotation rate |
| D6BCD32064145E72 | speed graph (above) | const 1.0 | - | const 1.0 | speed vs zoom |
| D5ABC2A4567B072F | 0.04 | - | - | 0.04 | camera yaw rate |
| 5A1E29986CA4DCFC | 0.7 | - | - | 1.0 | camera zoom rate |
`editor_cursor "objectdropper"`: 26835378D7B948AF=true (leash on), 5A901BC716EA1CC0=true (not read), BACEB4FDD0001A9B=(0.8,0.2,0.8) (not read: likely cursor box colour/size), 893DA1B966231D76=9.0 (leash radius), 0B2454C666410860=7.0 (leash height), 15EBF2E33CECD2F7=0.02, 152E78A29D757762=0.4, C425B92F9E0C26C1=0.7, 9745F74AEB5231D5=0.02, E1CD8EB7B8E57904=200.0 (pick length), 1E93420AA852ED21=0.35 (pick radius), 31255295B85ECC39=45.0 (snap angle), B0C05776CE3E2630=1.5 (snap distance).
`editor_camera "objectdropper"`: see section 5 (5.0 min dist, 40.0 max dist, 20.0 start dist, -20.0 start pitch, layout floats 0.7 / 5 / -80 / 80 / 60).
`godhand_camera_start`: values in section 5. `camera_droppredictor` (not editor).
`skatepark_presentation`: `tint` 64 Vector4 palette, `selection` 5 colours, `axis` 2 colours (section 6).

## 10. Open / not found
1. Exact owner of `skatepark_presentation.selection[...]` colours per state; mailbox fields +240..272 (the gizmo's +128..+288 are resolved: remaining.md 6.4; its pass is ported in states 53 and 55 since round 9).
2. Snap internals (0x8286F7E8..0x82871330 decompiled in run4/ but not analysed); socket/edge data per piece; grid snapping in 0.75/2.25 m steps is only the mode-3 move, not a world grid.
3. Group select box rule (size/radius), hide/show selection, undo/redo (command queue 0x82877CC0 and callers 0x82877490/0x82878038/0x828772A8; see pe-ops notes).
4. Terrain placement validity 0x8287C400 / 0x8287CAC8 (socket-level rules) and `0x828662B8`/`0x82866838`/`0x82865108` terrain piece creation internals.
5. The park-volume key (1422494317) name and which volumes a park contains; `godhand_camera_start` field meanings; unused fields of the three collections.
6. Mapping of FE button codes (2/3/4/5/6/7/50/51) to physical buttons (done in FE state code 0x825C9818 / 0x825CA178).
7. Pick tie-break between providers (the distance compare was lost in the decompile; assumed nearest).
