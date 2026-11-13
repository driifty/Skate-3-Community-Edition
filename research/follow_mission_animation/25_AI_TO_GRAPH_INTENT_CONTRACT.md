# 25 — The retail AI -> graph intent contract (which intents each AI function writes)

2026-11-09, audit-first, static (no game run). Method: the intent keys are named globals (`?<Name>Intent@Skater@Sk8@@3V?$FastString@$0CE@@Util@@B`, addresses `830BE0xx..830C08xx`, built at static init so their bytes are zero in the image); `retail_lookup.py names "Intent|FastString"` gives address -> name, and every `lis r,-31988 / addi r,r,off` pair inside the AI functions (`research/private/follow_mission_animation/ai_all.txt`, listing 82468000-82472000) resolves to one of them. Function attribution is by the nearest preceding symbol (the unnamed helper blocks `82470D78 / 82470DD8 / 8246FE38...` are attributed to the symbol before them). RECOVERED.

## 1. Intents written per retail AI function
| function | intents written (value 1.0 unless noted) |
|---|---|
| `GeneratePushIntents 8246B4C8` | foot: `RightPush` or `LeftPush` (by the stance comparison, doc 22 sec. 10), `NewPush`, `Pushing` |
| `GenerateBrakeIntents 8246B810` | `Brake` (continuous strength), `ManualBrake` |
| `TurnOnGround 82471070` / `TurnInAir 82471188` | `Turn`, `BodySpin`, `KickTurn` (the same value) |
| `SetBoardAdjust 82471008` | `BoardAdjustAngle`, `BoardAdjustMag` |
| `GeneratePerFrameTrickIntents 824696B8` | `AnticMag`, `AnticAngle`, `Crouch`, `Manual`, `GrabWorld`, `RightSlide`, `LeftSlide`, `RightSlideStart`, `LeftSlideStart` |
| `SetPerFrameAerialTrickIntents 824695A0` | `Trick`, `HoldPattern` (held while the aerial trick runs) |
| `StartRevertTrick 8246A1E8` | `Trick`, `SlideFs180` or `SlideBs180` |
| trick intent helper `82470DD8` (the scorable intent set) | `Trick`, the scorable name as an intent, `GestureSpeed` = 1.0, and for pop types (flag state 1/2) `TrickHeight` = 1.0 and `DontMirrorTrick` = 1.0 |
| `UpdateAirborneStatus 8246A700`, `UpdateRubberBanding 8246F5B0`, `Update 8246FA30` | `WipeOutRequest` (AI-requested wipeout; the two latter are INFERRED to be the wipeout floor / unstick) |
| `Update 8246FA30` | `GrabWorld`, `OB_Mag`, `OB_MagHeld`, `OB_Steer`, `ToggleOffBoardState`, `NewToggleOffBoardState` |
| `GenerateMoveIntents 8246AE08` | `OB_Sprint` (sprint while off-board) |
| off-board `GenerateMoveIntents 82470D08` | `OB_Mag`, `OB_MagHeld` = min(magnitude, 1.0) |
| off-board `GenerateTurnIntents 82470D78` | `OB_Steer`, `OB_MagHeld` (= the turn value) |
| `ResolveOffBoardStatus 824712E0` | `NewToggleOffBoardState`, `ToggleOffBoardState` after a 5-frame debounce (state 1 = going off, 2 = going on; fires when the counter is above 4) |

Other AI / skater intents that exist in the table (not yet traced to an AI writer): `AI_ForceOffBoard`, `OB_Jump`, `OB_Dismount` / `Dismount` / `NewDismount`, `OB_HoldBoard`, `OB_DropBoard`, `OB_ThrowBoard`, `OB_RetrieveBoard`, `OB_LookAtX/Y`, `NoInput`, `QuickOllie`, `Ollie`, `Slide`, `ExitGrind`, `GrindBalanceX`, `ForceBrake`, `HardTurn`, `HardTurnCrouch`, `AutoPumpAngle/Mag`, `WipeOutRecover`, the ground/air grab family (`Left/Right[Air|Ground]Grab`, `NewLeft/Right...`), `HandPlant*`.

## 2. CE's intents against that contract (`npc_graph_skater.hpp`, `living_world_system.hpp`)
| item | retail | CE | assessment |
|---|---|---|---|
| trick strength | `GestureSpeed` = 1.0, `TrickHeight` = 1.0 (pop types) | 0.75 and 0.4 / 0.9 (guessed from air time) | **CE is lower than retail**; the "too high" ollie the user saw was the DMO bench, not this. Retail always sends the maximum. |
| trick mirroring | `DontMirrorTrick` = 1.0 for pop types | not sent | **OPEN: in a mirrored (switch) stance the graph may mirror the pop unless this is set** (candidate cause of odd shuvit / flip poses in switch). |
| anticipation | `AnticMag`, `AnticAngle` (floats, every frame in `GeneratePerFrameTrickIntents`) | named `OllieAnticipation` / `PopShuvitAnticipation` intents 12 frames before the pop | different mechanism; UNKNOWN how the graph maps the pair (check the action graph's anticipation states). |
| aerial trick hold | `Trick` + `HoldPattern` every frame in the air | `HoldPattern` only (after the one-tick `Trick`) | possible mismatch (`Trick` held in the air). |
| slide | `RightSlide` / `LeftSlide` (+ `...Start` pulse); no `Sliding` | `Sliding` + `RightSlide`/`LeftSlide` + Start | CE adds `Sliding`; direction naming depends on the board Z (doc 22 S-08). |
| revert | `Trick` + `SlideFs180` / `SlideBs180` | `SlideFs180` / `SlideBs180` only | missing `Trick`. |
| turn | `Turn`, `BodySpin`, `KickTurn` | plus `PhysBodySpin` | CE extra. |
| brake | continuous `Brake` + `ManualBrake` | boolean `Brake` | doc 22 sec. 10. |
| push | foot + `NewPush` + `Pushing` | same names, own foot choice and a `new_push` per stroke | foot rule: doc 22. |
| off-board | `OB_Mag`, `OB_MagHeld`, `OB_Steer` (+ `OB_Sprint`) and the toggle intents | `OB_SteerMagnitude`, `OB_Mag`, `OB_BipedStickMag`, `OB_BipedWorldZ`, `OB_Steer`, `OB_Sprint` (L-21) | CE invents extra magnitude intents; the graph XML reads `OB_SteerMagnitude` / `OBL_SteerMagnitude`, so how `OB_Mag` becomes those (the intent translation in `animation/input/src/intentions.cpp`) must be checked before dropping CE's variants. |
| grabs | not in the AI per-frame list: the scorable's own intent set via the helper | `RightAirGrab` + tweaks | check against the scorable intent names. |

## 3. Next audit steps
1. Which graph conditions read `AnticMag` / `AnticAngle`, `DontMirrorTrick`, `TrickHeight` (grep the stategraph XML and the motion / action host code).
2. The translation from `OB_Mag` / `OB_MagHeld` / `OB_Steer` to the graph's `OB_SteerMagnitude` / `OBL_SteerMagnitude` (`animation/input/src/intentions.cpp`, around lines 290-360).
3. The writer of `AI_ForceOffBoard` and `WipeOutRequest` (what raises them for an AI).
4. The scorable intent set: which named intents a `scoring_trick` record produces for a grab / grind / slide.

## 4. Addendum — how the graphs read those intents (stock XML, `private/stock/data/state/ActionGraphIncludes`)
* **`DontMirrorTrick`** (`T_Trick.xml`): every gesture trick has a `Regular` sub-state (entered when the actor is NOT mirrored, or when `DontMirrorTrick` is present) that writes the motion intent `$TRICK_NAME$`, and a `Switch` sub-state (entered when `IsMirrored` and no `DontMirrorTrick`) that writes `$SWITCH_TRICK_NAME$` instead. The motion graph repeats the split (`MotionGraphIncludes/Tricks/T_*`: `Regular` vs `Switch`, e.g. `T_DarkToLightLateflip.xml`). So a mirrored actor that is told `Kickflip` plays the switch variant of the trick unless `DontMirrorTrick` is set. Retail AI sets `DontMirrorTrick` = 1.0 for every pop type, so the recorded trick is performed as recorded in any stance. **CE does not send it: while the leader's graph is mirrored (the B_SWITCH state) every pop is mirrored.** Matches the user's reports around the shuvits.
* **Anticipation** (`onground.xml:50-70`): the `Antic` state needs `AnticMag > 0.9` and then selects the anticipation by `AnticAngle` (radians): `OllieAnticipation` when `|AnticAngle| <= 0.52`, `NollieAnticipation` when `>= 2.62`, the (FS)PopShuvit / 360 / N_ variants by angle windows (`T_Antic_PopShuv.xml` with `SWITCH_ANTIC_NAME` swaps for the mirrored stance). `AnticMag` also becomes the motion intent `Compression` (the crouch before the pop). Retail AI therefore sends the stick-style pair (`AnticMag` = strength, `AnticAngle` = the direction of the coming gesture) and the named anticipation intents are produced inside the graph. CE writes the named intent directly, which works for the ollie and shuvit family but bypasses `Compression` and the angle windows (the pre-pop crouch depth).
* **`TrickHeight` / `GestureSpeed`** are copied to the motion graph (`CreateMGIntentFromAGIntent`, 61 and 6 references): they scale the pop and the flick speed; retail always sends 1.0.

### Updated next steps
2 and 3 above remain open; 1 is answered by this section.

## 5. Addendum — wipeout / off-board requests and the OB_Mag chain (static)
**`WipeOutRequest` has three AI writers** (xref of the key address `830BECC4`; the rest are the player's `Actor::GenerateActionGraphIntents` and input listeners):
* `PathController::Update 8246FA30` (at `8246FA84`): written every update while the controller flag `+938` is set (an externally requested wipeout: the script / challenge side, e.g. a forced bail; the setter is not traced yet).
* `UpdateRubberBanding` sub-block `8246F818` (`8246F8D8`): the unstick state machine (`+568`, states 2..6); in the state that reaches `8246F8D8` the controller requests a wipeout to free a stuck skater (the sibling cases set `+941` or call `AttemptToUnstickSkater 8246D168`).
* `UpdateAirborneStatus 8246A700` (`8246A9C4`): when the aerial trick the controller just issued (`+844` = the scorable id, 0..331, not 60) belongs to a trick class 2, 3 or 4 in the scorable table (`25256+12`, stride 24) and the skater profile exposes trick-failure data (`actor+1828 -> +156`), a random roll (`82460460`, inside the WeightGroup code, with the trick's value `|+876|`) can fail the trick: it writes `WipeOutRequest` = 1.0 and clears `+844`. **So a retail AI can bail on its own tricks, with a per-profile probability; the follow leader's profile decides if this applies (U-06 is therefore not "never": it depends on the leader's `ai_skater_profiles` trick entries).**
`AI_ForceOffBoard` has no direct code reference except its static initialiser (`82F8531C`): it is set from script / by name (the AI.* Lua API), not by a fixed C++ site.
`ResolveOffBoardStatus` is called from `Update` with the physics byte `+161` (current off-board state) and `(+160 | controller flag +946)`, and only when `+946 == 0`.

**OB_Mag chain** (stock XML): `ActionGraphIncludes/offboard.xml:10-11` and `onboardgeneral.xml:274,296` copy the action-graph intents `OB_Mag` -> motion intent `OB_SteerMagnitude` and `OB_BipedStickMag` -> `OB_BipedStickMag` (`CreateMGIntentFromAGIntent`). So writing `OB_SteerMagnitude` into the action-graph intent map (as CE's L-21 did) is ignored; `OB_Mag` is the right key. Retail AI writes only `OB_Mag` / `OB_MagHeld` / `OB_Steer` (+ `OB_Sprint`): it never writes `OB_BipedStickMag` / `OB_BipedWorldX/Z`, so the motion-graph conditions `OB_BipedStickMag greater 0.2` (`offboard.xml` IntoStand / Landing transitions) stay false for retail AIs; CE's extra `OB_BipedStickMag` / `OB_BipedWorldZ` may therefore take transitions the retail leader never takes (L-21 off-board stretch). Audit-only: no change made.
