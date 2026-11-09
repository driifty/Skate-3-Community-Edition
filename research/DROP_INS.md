# Drop ins (TU3) and the port

User bug (playtest 2026-11-08): "drop ins dont work". Branch `drop-ins` (2026-11-09, Claude side session).
TU3 = Skate 3 Xbox 360 TU3 (sk83_tu3 debug-symbol database, a copy; names are S2 matches and may be wrong).
No TU3 recording contains a drop in (no 500 -> 100 / 500 -> 4xx transition in any `TU3Trace/recordings/*.trace.tsv`),
so everything below is from TU3 code and the MotionGraph data, labelled RECOVERED / INFERRED.

## How TU3 drops in (end to end)

1. **Input / graph (RECOVERED, MotionGraph_OnBoard tree + compiled conditions k17..k28).** Off the board,
   `Motion/Mount/Ground` (precondition HasIntent OB_Mount = Y) picks `IntoDropIn` when
   `(LocoState Stand or CurrentState OffBoard.OBGround.IntoStand) and DistToEdge <= 1.5 and IsHoldingSkateboard`,
   else `IntoMount`. IntoDropIn creates OB_DropIn, OB_Traj, MagScale 0, TurnScale 0.
   - `Into`: `BigStep` (DistToEdge > 1.0, DROPIN_BIGSTEP_INTO), `SmallStep` (> 0.4, DROPIN_STEP_INTO), `NoStep`
     (DROPIN_STAND_INTO); IsAnimInterpToEdge. Expires into `Cycle` (DROPIN_STAND_CYC, BipedBoardOnGround).
   - `Cycle.TryToLeave` when OB_SteerMagnitude <= -0.5 or Y released; then `OutOfDropIn` when Y is released and
     `IsArmChannelPlaying` is false, `BackToLoco` (DROPIN_STAND_INTO_STAND_0) when the stick is pulled back.
   - `OutOfDropIn` (TransitioningOnOffBoard, OB_Mounting, OB_DropIn, DROPIN_STAND_OUT, whose own tags carry OB_Traj for
     its first ~10 ticks): -> `OnBoard.Grinding.DroppingIn.Nose` at WillExpire 0.2, -> `OnBoard` on
     `IsDropInWithoutTransition` or expiry.
   - `OnBoard/Grinding/DroppingIn` (precondition IsDroppingIn = Grinds 324): `Nose` DROPIN_RIDE_CYC / `Tail`
     DROPIN_RIDE_FAKIE_CYC.
2. **DistToEdge (RECOVERED).** Factory 82F88090 -> 82BC6118, activation 82BA8238 = `OffBoard +116`, published by the Ground
   Fill (82D32D38) as |contact - Ground geometry frame| when the geometry state 752 is set (kind 2 = ledge, up.y > 0.98,
   reach). The geometry comes from Ground Sync 82D31DC0 -> 82D32808, which calls
   **GrindData::Implementation::BoxTest 82C1EAD8** (the level's grind data octrees, then the two placed providers, <= 40
   results of the primitive's start / end) and then the 7-line batch 82C20728, interpreted by **82C20C08**.
   The contact toolkit 82D81610 and the respawn edge test 82BFB6F8 call the same BoxTest.
3. **82C20C08 blocking line (RECOVERED).** `kind = 3` when `results[0].hit && results[1].hit || results[5].hit`
   (sp+0x1C0 = CollResults[5]; sp+0x200 = the optional 7th line). Line 5 is the raised cross line, line 4 the centre line.
4. **Conditions (RECOVERED).** `IsArmChannelPlaying`: factory 82F87750 -> ClassHelper 82BC47A0, vtable 8231F7DC slot 12 =
   82BA84F0: the actor's channel owner (+28, vt+24) has "GestureBoth" (830BE040), "GestureLeft" (830BE084),
   "GestureRight" (830BFCC0) or "Shove" (830BE010). `IsDropInWithoutTransition`: factory 82F86C78 -> 82BC2DF8, activation
   82BA4268 = completed grind output byte 325 (IsDroppingIn 82BA41F0 reads 324).
5. **Physics (RECOVERED).** State selection 500 (82D8B... `select_biped_or_plant`): stays 500 while OB_Traj (2476 0x8000)
   or 2480 0x40000; then PhysicsGround 100 when 2484 bit 0 (BipedBoardOnGround), 2488 0x10000000 (OB_DropIn) or
   0x80000000 (IsGroundMount), else PhysicsAir 200. The Ground update's possession step 82D31D1C..D44: 2484 bit 0 ->
   **82D75AC8** (448 = 5), cleared while 448 == 5 -> HoldSkateboard 82D75370 (448 = 1). 82D75AC8 disables the selected hand
   drive, sets the board's animated byte (+290) and the hook's linear words {Globals+12, 0, Globals+912, 2}, calls
   HookEnableAngularDriveSoft 82C0D5C0, SetStandard 82C03AF8, EnableCollisionVolumes 82C06ED8; **it does not clear
   Controller+452** (StopController 82D75EA0 does). So the next SetPhysicsState out of 500..502 still lets go of the board.
   PhysicsGround Enter 82D37538 and BipedGround Exit 82D30CC0 have no drop-in special case.
6. **Grind side (ported earlier, Rust reference).** Admission 82D886B8: category 100, tipslide / 5-0 request and speed < 1.45
   -> EntryKind DropIn; the tipslide test 82D89428 rejects a DropIn whose board centre is not above the hit or whose centre
   is more than 6 cm from the hit along the board up. In 402 the 7th (down) line finds the drop (GrindSurface 0x08000000):
   "tipped" -> board animation off, the tip nudge 82D421B0 pushes the board over the coping, Grinds 324 -> DroppingIn.

## What the port did and the fixes (branch drop-ins)

| step | before | fix |
|---|---|---|
| DistToEdge | always 1e10: `retail_collision_world` leaves `static_edges` empty (the Rust reference's too), so 82D32808 / 82D81610 / 82BFB6F8 never saw an edge; Y at an edge was a normal IntoMount | `board_world::BoardWorld::set_grind_box_test`: the off-board and respawn worlds call the map's grind provider (`StaticProvider::query` = 82C1EAD8: octree order, placed objects / park pieces, 40 cap). `--host-offboard-edges` = the old behaviour |
| edge kind | 82C20C08 port tested line 4 (centre): every coping whose spline sits on the deck corner read "impossible" (kind 3) | line 5, as TU3 and the grind classifier `resolve` |
| graph | `IsArmChannelPlaying` / `IsDropInWithoutTransition` unsupported: on release "Unsupported MotionGraph condition", "GRAPH_SKATER stopped: static bind pose", then a segfault | both conditions (82BA84F0 / 82BA4268) |
| board on the coping | BipedBoardOnGround ran StopController (system 452 off); the later Hold re-armed the hand drive with the system off, so 500 -> 100 never let go: the board stayed glued to the hand, the board-locked root and the hand dragged each other to ~14 m/s, bail | `board_possession::State::put_on_ground` = 82D75AC8 (the Rust replay test keeps the reference's Stop via `update_possession<true>`) |

## Checked (hidden, University, Easy; scripts `tools/deck_viewer/scripts/dropin/`)

Far quarter pipe (coping z -623.54): BigStep hold / tap, SmallStep from 0.45 m, the side quarter pipe (x 419.44): every run
enters IntoDropIn, sets up, releases (OFFBOARD summary `holds 1, let-gos 1; controller 448 0 system 0`), no wipeout, ends
riding in the bowl. From ~0.45 m the release goes 500 -> 501 -> 200 -> 201 -> **402 GrindTipslide,
Motion.OnBoard.Grinding.DroppingIn.Nose (DROPIN_RIDE_CYC)** -> 701 -> riding.

## Still open (INFERRED / unverified)

- BigStep release: 500 -> 100 -> 103 / 200 flapping, then the board tips nose-down through KnownAir and lands riding. The
  tipslide DropIn is found from the 8th tick (family 2, entry 6) but only while GroundAnimation / PhysicsAir hold the state
  (neither selects grinds); on the one PhysicsGround tick the board, still in DROPIN_STAND_OUT's nose-up setup pose, is ~7 cm
  from the coping along its up axis (82D89428 allows 6 cm). Whether TU3 reaches DroppingIn here is not verified (no recording).
  Lead (RECOVERED names, consumers NOT traced): `Skeleton::ProcessAnimAttributes` 82BDA0D0 sets AnimOut+20 bits from four
  clip / state attributes: IsTakeDownByBoard 0x2000000 (global 830C02CC), **DropInLock 0x1000000** (830BF470, initializer
  82F865C0), **DropInRelease 0x800000** (830BF1F0, 82F865D8, string 820DC8A8) and OB_DropIn 0x400000 (830BF030; OB_DropIn also
  sets the Processed bit 2488 0x10000000, the only part the port has). In the BigStep run the clips publish DropInLock at tick
  308 (board onto the coping) and DropInRelease at 397 (after the 500 -> 100 switch at 391). The port ignores both. A
  decompile scan of 82BD0000..82BF0000 and 82D20000..82DC0000 finds one reader: PhysicalPlayerHiLOD::Update5_ProcessOutput
  82DB6EC0 copies 0x800000 (DropInRelease) into a PhysOut byte (+52 -> byte 62; 0x10000000 / 0x8000000 go to bytes 51 / 52),
  i.e. towards the animation side, not a physics consumer; nothing there reads 0x1000000 (DropInLock). Their remaining
  readers (outside those ranges) were not traced.
- SmallStep from ~0.8 m: the contact toolkit (now seeing edges) drops the support bit 0.24 m before the coping while the
  Biped is animation-directed at ~0.5 m/s, and Ground launches BipedAir before the setup; the skater falls in and lands
  riding. TU3 presumably keeps the Biped grounded; not found.
- BackToLoco (stick back while holding Y) checked once: TryToLeave -> BackToLoco (DROPIN_STAND_INTO_STAND_0) ->
  Locomotion.Stand.WithBoard, board back in hand (448 1, system 1). The on-board slow roll off a coping is not a TU3 DropIn
  (the board centre drops below the coping point), so it stays a plain roll-off.
- The new edges also reach ordinary off-board walking near ledges (toolkit / Ground geometry) and the respawn edge test.
