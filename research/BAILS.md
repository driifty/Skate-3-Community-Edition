# Bails (wipeouts) in Skate 3 TU3 and the native port

Status 2026-10-31. Sources: the TU3 XEX (partial-symbol IDA copies under
`research/private/tu3/symbols/bails/`, `research/private/tu3/feature_dis.py` listings), the owned stock graphs
(`private/stock/data/state/MotionGraphIncludes/wipeout.xml`, `ActionGraphIncludes/onboardgeneral.xml`,
`private/mission-data/raw/assets/big/miscload.big/data/script/camera/cameragraph_low.xml`) and db.big
(`skate3_physics_attrib_dump` / `skate3_camera_dump`). The Rust reference was not used as evidence. Labels: RECOVERED
(read in the TU3 code or data), INFERRED, OPEN. Not verified against the real game in play, and no TU3 trace of a bail
was recorded (the user asked for code-only work). The base-XEX / TU3 identity warning in PROJECT_MEMORY.md still applies.

Warning: `names.tsv` / IDA labels for the graph and camera condition classes (8231xxxx, 82329xxx) are shifted by one
class. Every class below was resolved through its registration string, then the factory, then the vtable.

## Summary

- A TU3 bail is a ragdoll in physics state **300 WipeoutGround**. Its only exit is **702 Teleporting**, which ends in
  the respawn (TeleportPlayerNow). There is no physical get-up and no blend from ragdoll back to animation. The only
  animated "bail" is the runout, where the skater steps off and the physics goes to the 500s.
- The port's bail code (wipeout requests, 300, recovery, 702, runouts) matches the TU3 listing in every function that
  was compared (list below). Two real deviations were found and fixed:
  1. **Camera** (the user's "camera wrong when bailing"): the port had no WipeOut camera states and kept the board-chase
     shot rooted on the flying deck. TU3 switches to the `wipeout` follow shot on the skater's COM (3.4 m, 35 deg up).
  2. **Left stick during a bail**: TU3 makes WipeoutControlX / Y camera-relative while State+83 is set; the port used
     the raw stick axes as world X / Z.
- Still OPEN: the body's "Skate 2 look" while falling and lying. The 300 logic and its runtime weights match TU3, so if
  it still looks wrong the cause is lower: the soft-drive / joint solver, ragdoll masses and limits, which have been
  checked only against the Rust reference, never against TU3 output.

## 1. How a bail starts

- **Requests** (Wipeout object, request bytes from +20, values +56, count +200, cooldown +192, mode +208), RECOVERED and
  compared line by line with `tools/deck_viewer/wipeout.hpp`: ground 82D8F9E0 (squash 18 / displacement 1 / regional
  contact force 0 via Skeleton::CheckForCollisionForceWipeout 82BD88A0, vehicle 82D90C98, deck flipped 82D909B0 = 3,
  deck acceleration 82D90AB8 = 2 (+0 when a part force > 1 / arms 20), balance 82D907B0 = 11, conflicting = 16,
  leaning 82D90FE8 = 19); GroundAnimation 82D8F918 (+ air contact 0, opposing contact 20); air 82D90358 (trick
  thresholds for FramesAtStartOfAirToIgnoreDangerZone = layout [85] = 4); air collision 82D8FEE8; bad landing
  82D90D08 (landing-angle PointNegGraph [4..19] x mode scale, speed into ground: layout [63] 11.2 m/s, or [62]
  5 m/s when the board's +872 word is negative (stairs), x the Easy scale 1.5, grind [64] 8 m/s). The layout indices
  were checked against the db.big `physics_wipeout` schema offsets (0xF8 = 5.0 stairs, 0xFC = 11.2 ground,
  0x100 = 8.0 near grind).
- **IsRunoutRequested 82DB9188**: count == 1 with reason 2, 10 or 24, Processed2468 bit 5 clear, 2476 bit 26 clear and
  |Processed544.y| > 0.81; or 2484 bit 12 in category 400. **IsWipeoutRequested 82DB9100** = !runout && (any reason
  || Processed2480 bit 3). RECOVERED, same as `wipeout.hpp:165-175`.
- **Manual bail**: AG intent `WipeOutRequest` (8259BDCC..BEF0: both triggers full, both stick buttons, a fresh edge;
  actor bit 6 clear) -> 2480 bit 3 -> IsWipeout. The port has it (`intentions.cpp produce_wipeout`); a hidden run
  with LT+RT+LS+RS in the air enters 300 with no request reason.
- **Into 300**: PhysicsWantsWipeOut 82BA4400 = State63 || State65 (IsWipeout) -> the motion graph's WipeOut ->
  its Wipeout output byte -> Processed2468 bit 2 (ProcessAnimOut 82DB5C54) -> Processed2468 bit 18 (82DB4624..464C)
  -> State+59 and CalcSuggestedState 300. Wipeout requests are blocked for 0.4 s after a teleport (82DB8DB4).

## 2. The physics states

Only two exist: **PhysState_WipeoutGround 300** (vtable 82327280: Enter 82D3B5E8, Exit 82D3B990, Update 82D3B9C8,
post-physics 82D3ED30, Fill 82D3EEE8) and **PhysState_Teleporting 702** (82D431D8 Enter / 82D431F0 Update / 82D43280
Fill). There is no separate wipeout-air state: 300 handles the fall itself. RECOVERED.

Update 82D3B9C8 per tick, in order (RECOVERED; the port's `wipeout_owner.hpp advance` has the same order):
- contact = SkeletonCollision+4082 || below a special surface; airborne frames (+556) reset on contact;
- material responses and the collision-mode switch 82D3EC08: `air = !contact && predicted time > 0.3`;
  request 9 on material 11, else 11 in the air (normal joint limits), else 8 (ragdoll limits); gate 82D911A8 maps
  requests 8..11 onto modes 7..10;
- drag (SetWipeoutDrag 82BE32D0): 0.05 while slow with contact, `clamp(0.05 + 0.15 x settled time, 0, 0.5)` once over;
- the control branch: control_air 82D3DD40 when below the surface / imminent surface 12; the push-off response
  82D3E678 when 2484 bit 8 and 0.1 s since the last; the profile air control 82D3CB50 + drift 82D3C928 after 15
  airborne frames; plain control_air with no contact after 15 frames or once over; else the ground control 82D3D660;
- weights (below), UpdateWipeout 82BDFA88 -> UpdateRootTransformsWipeout 82BDFBE8 (root on the physical hips,
  translation blended to COM - 0.8 m over 1 s) -> UpdateRagdoll 82BEB0C8;
- ManageRecovery 82D3EAE0 last (82D3C028).

**Profiles** (82D3C3F8, from the right stick Processed2916 / 2920 = WipeoutGestureX / Y): both |g| < 0.2 -> 0
free_fall; |x| <= |y|: y > 0 -> 1 cannon_ball, else 3 swan_dive; |x| > |y|: x > 0 -> 2 judo_kick, else 4 torpedo
(`physics_wipeout_control` collections, verified by hash). The left stick (Processed2824 / 2828 = WipeoutControlX / Y)
is read by 82D3C3F8 (forward / sideways input), 82D3CB50 (tilt), 82D3DD40 and 82D3E678 as a world X / Z vector; the
ground control does not read it, and control_air returns at once with contact. RECOVERED.

**How strongly the ragdoll follows the animation** (RECOVERED, layout offsets checked against db.big):
- hook removed at once (TimeToRemoveHook [68] = 0);
- collision weight: +-0.1 per tick ([88] DynamicDriveWeightVelCollision) toward 1 on contact, 0 off it; forced to 0
  while the right stick is held;
- start weight = (1 - collision) x fade^2 over TimeToRemoveDrives [69] = 1.5 s;
- controlled weight: +-0.0075 per tick ([87] DynamicDriveWeightVelControlled), rising whenever a control branch ran or
  ControlledWipeout (Processed2472 bit 19) is set;
- per part `start x c0 + residual x c1 + controlled x c2 + end x c3` (`physics_skeleton_drives` PART_* words 0..3),
  soft angular drives; StrongWipeoutArms / Legs (2484 0x20 / 0x10) switch arms / legs to a mode-5 drive with
  extra x 0.03.
- Stock rows (start / normal / controlled / end): hips .2/.3/.1/.4, spine .06/.4/.2/.4, neck .2/.18/.18/.18,
  shoulders .1/.1/.5/.1, arms .1/.1/.5/.02, forearms .1/.1/.35/.02, hands .06/.1/.35/.02, upper legs .002/.05/.35/.02,
  lower legs .002/.05/.2/.02, feet .2/.01/.05/.2, toes .2/.02/.02/.05.
- Result: airborne the limbs stiffen gradually (arms 0.1 -> 0.37 at 1.5 s); about 10 ticks after ground contact only
  the end row applies: torso 0.4, neck 0.18, feet 0.2, arms and legs 0.02 (limp). Holding the right stick keeps the
  airborne schedule (the tuck / torpedo pose holds).
- Port runtime check (`--wipeout-trace`, a 9 m drop): contact from the first tick, collision weight 1 after 9 ticks,
  controlled weight cancelled by it, `over` at 1.2 s: the TU3 schedule.

## 3. Ragdoll vs animated; the animation targets

- **No animated trick bail in TU3**: EnableAnimTrickWipeOuts (82BC3F68) returns 0 and no graph references it.
  IsPushOffEnabled (8281DD70) returns 1. RECOVERED.
- Motion graph WipeOut (wipeout.xml): Water (OnBack / OnFront, Splash_*), Air (EnableWipeoutGestures 82BC07A8 / 07F8:
  BraceForImpact `B_WIPEOUT_BRACE_GESTURES` when WipeoutTimeToLand (82BC0B28 = the predicted contact time) < 0.75,
  else Flailing `B_WIPEOUT_FLAIL_GESTURES`), PushOff (SS_WIPEOUT_PUSHOFF(_TUCK)), RestAndRecover (IsDoneWipingOut
  82BC0AB8 = Skeleton+599 = the state's `over`: `SS_WIPEOUT_RECOVER`, blend 0.4, MatchTwistAndLean).
- The gesture clips are a Lean x Twist grid plus G_GSTR_WIPEOUT_{CANNONBALL, JUMPKICK, SWAN_DIVE, TORPEDO} by the
  right stick; SS_WIPEOUT_RECOVER selects one of nine W_RECOVERY_* clips (on back face / left gut / sprawls, on
  front, left, right) by the captured Twist / Lean. The Wipeout behaviour (Begin 82BBFF88, Update 82BC01C0) smooths
  Lean / Twist from Fill's hips angles (Skeleton496 = angle(hips X, response normal 82D3C2B0), Skeleton500 = the
  projected angle + pi wrapped, 82D3F0D8..F170) and emits ControlledWipeout above gesture^2 0.49. These clips reach
  the body only as drive targets through the weights above. RECOVERED.
- Runout: the graph plays Dismount.Ground.Runout (SS_RUNOUT_GROUND) or Dismount.Air.Jumpout and the physics goes to
  the 500s by the graph attributes; a runout while landing, grabbing or push-tricking is a normal graph wipeout. The
  port runs this (a current-build case runs out into BipedGround and stays on foot).

## 4. How a bail ends

- `over` (post-physics 82D3ED30): hips speed < WipeoutOverSpeed 0.5 m/s (head too unless the extra weight has been 0
  for 0.5 s, then the speed doubles), time > WipeoutOverMinTime 0.5 s, response strength 0. Earliest about 1 s.
- ManageRecovery 82D3EAE0 / ShouldTeleport 82D3E980: manual reset on a rising edge of **A or X** (AG `WipeOutRecover`,
  8259BC28 -> Processed2472 bit 20) once settled or after 1.6 s; automatic when time > 3.5 s, settled > 2.5 s and the
  response time > 2.5 s, then a 0.5 s delay (TeleportAutoResetFadeOutTime); hard cap 20 s; AI skaters 8 s;
  DisableWipeoutReset (Lua 8283DD80 -> 2468 bit 0) blocks both. Then State68, State69 two ticks later -> 702.
- 702: Update calls Actor::TeleportSomewhereAppropriate 82592518 until the reply (2468 bit 1); Fill sets State61 and
  State8 = 100 (on board) or 500; two ticks later TeleportPlayerNow 82DB8998 (state 100, board reset, wipeout cooldown
  0.4 s, SetUpNormal). Respawn spot: BreadCrumbManager Pop 82BFC9B0 (the wipeout spot 82BFC038 = the physics COM with
  the last riding heading if the ground checks pass, else breadcrumbs). No engine fade (cMsgWipeoutAlmostOver is sent
  for a Lua / HUD consumer, OPEN).
- The port matches all of this (`wipeout.hpp:918-1014`, `wipeout_owner.hpp`, `respawn.hpp`).

## 5. The bail camera

RECOVERED unless marked. Graph (`Default_cameragraph` root policy Priority; the Low file's order is WipeOut,
OffBoard, Skitching, NPC_Security, OnBoard; the High file has the same WipeOut block):
- WipeOut: IsWipingOut (82DF5518, Subject+658 = State+59 = Processed2468 bit 18);
  - SlowMo: IsBrokenBoneSlowMo (82DF5550, Subject+688: the Hall of Meat bone scorer 82DAF1D8 with a 30-tick hold AND
    bit 2 of the gate word built at 8275F558; its free-skate default is OPEN) -> `wipeout_slowmo`, in 0 / out 1;
  - CannonBall / JudoKick / SwanDive / Torpedo: IsWipeoutBodyTweak (82DF5748, Subject+652 = Animation+148, written
    only by the Wipeout300 Fill 82D3EF98 and not reset per tick) -> `wipeout_cannonball` etc.;
  - Freefall -> `wipeout`, transitionIn 0.1.
- Shots (`camera_shots`): all leaves, anchor 1 (the COM), aim 0.9 COM + 0.38 damped COM, compass north 7 (follow),
  heading 180, elevation 35, distance 3.4 m, smoothing 0.6, follow in air, no stance mirror, lens 12. SwanDive:
  elevation 50, distance 4.5. SlowMo: distance 2.0, elevation smoothing 0.2. Cannonball / judokick / torpedo equal
  `wipeout`.
- Subject while State59 (82DF80D8): the effective skeleton root (PhysOut Skeleton+432, 82BE3650), which 82BDFBE8
  keeps on the ragdoll, instead of the delayed physical deck. Compass 7 (82DF4608) keeps the camera's bearing and slews
  it toward the root's horizontal velocity above 0.7 m/s; with Air+452 (the Wipeout Fill sets it during its
  retained-velocity phase, 82D3F008) it aims at Collision+64 (the predicted impact). Other wipeout readers, already in
  the port: compass stopped timer held, shake off, MinDistanceDuringWipeout 1.5, anchor smoothing 0, avoidance ease-out.
- After the bail: 702 has category 700, so the graph is back in OnBoard; TeleportPlayerNow raises the camera reset
  (this+1296 bit 29 -> Processed2472 bit 10 -> State+62 -> Subject+657): instant frames, compass reset. No camera
  fade.

## 6. Port changes (2026-10-31)

- `src/camera_rig.cpp` `choose()`: the WipeOut branch first (states and transitions above), gated by
  `CameraSubject::wipeout_branch`; `publish()` takes `fixed_in_air` (Air+452) and `compass_look_target` (Subject+560)
  for the follow compass. `include/skate3/camera_rig.hpp`: the new subject fields.
- `tools/deck_viewer/main.cpp` camera_tick: in every REF category it publishes the WipeOut inputs; while State59 the
  subject root is the effective skeleton root (the wipeout root); the body-tweak index latched from the Wipeout300
  Fill; Air+452 / the predicted impact during 300; the HOST "jump > 2 m" camera reset no longer fires on the tick the
  followed point switches between the deck and the wipeout root. `--host-wipeout-camera` restores the old camera.
- State+83 (`graph_skater.hpp` publication, `main.cpp`, `plants.hpp`): the Wipeout300 Fill (82D3EF84) and the
  FootPlant Fill when its 626 || 627 (82D7112C) set it; `graph_skater.cpp` runs the PlayerUI remap (82898B80..8BE0:
  State75 ? !OffBoard304 && state != 503 : State83), so the left stick is camera-relative in a bail and in a foot plant.
  `--host-state83` restores the raw stick.

## 7. OPEN

1. The body's look while falling / lying: 300 and its weights match TU3; the solver layer (soft-drive rows, joint
   enforcement, ragdoll masses / limits 82BE6D60 / 82BE59A8) is unverified against TU3 output.
2. Broken-bone slow motion: the gate at 8275F430..F558 (option `[*(0x8306707C)+184]`, vcall `+328`) and the HoM bone
   scorer are not ported; the port publishes false.
3. Subject+689 (an options byte, 8252FF7C) enables ShakeEffect[1]; the port reuses shake[0]'s flag.
4. Whether the port's wipeout root equals PhysOut Skeleton+432 every ragdoll tick (no TU3 trace).
5. The runout-time off-board launch / selector pre-submit (Update5 82DB7298..72E8 -> 82D2DB98, 82D7BA78 with
   current = 1, 82D6CA58) is not run; BipedAir's Enter fallback supplies the first off-board trajectory.
6. The air-frames > 300 teleport and T / Back bypass 702 (HOST "reset like T"); State61 (-> Processed2472 bit 30)
   is not published.
7. ProcessAnimAttributes 82BDA0D0 was not walked for the 12 wipeout attributes (the port's bit table comes from the
   Rust reference); no consumer was found for IsWipeoutPushOff (2484 0x200) or IsStumbling (0x400).
