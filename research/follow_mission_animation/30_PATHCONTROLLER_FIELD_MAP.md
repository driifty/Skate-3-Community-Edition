# 30 — PathController field map (offsets 560-946), by use (static audit, no game run)

2026-11-09. Method: census of every `lwz/lfs/lbz/stw/stfs/stb rX, off(this)` in the PathController functions (listing 82468000-82472000, `ai_all.txt`) with read / write function sets, plus the semantics established in docs 22-27. Names are INFERRED from use unless noted; the offsets and the read / write sets are RECOVERED.

| off | type | name (inferred) | written by | read by / notes |
|---|---|---|---|---|
| +560 | u64/u32 | state id / path-alias word | MinimalReset, Update | dtor |
| +564, +580 | f32 | timers of the unstick machine | MinimalReset, Update | |
| +568 | i32 | **unstick / stuck state** (2..6; 4 = skip push, wipeout request; doc 25 sec. 5) | Update, MinimalReset | GeneratePushIntents, UpdateRubberBanding |
| +572, +576 | i32 | unstick counters (state 5 tests both zero) | | UpdateRubberBanding |
| +592, +600 | u64 | current path id / branch id (FindNewPath) | FindNewPath | |
| +608..616 | f32x3 | node velocity (interpolated node, scaled) | | GenerateSpeedIntents (gradient), CalculatePathWidthRatio |
| +620..628 | f32x3 | predicted-node point | UpdatePredictedNode | GeneratePushIntents (push-direction test uses these), CalculatePathWidthRatio |
| +644..646 | u8 | join / width flags | AttemptToJoinPath | |
| **+648** | u8 | **current node flag byte** (bit 0 switch/board-flipped, **bit 1 crouch**, bit 2 air, bit 3 off-board) | node copy | GeneratePerFrameTrickIntents (`& 2` -> `Crouch`), Update |
| +652 / +656 | i32 / f32 | current node index / fraction (interpolated node) | UpdateApproximatedNode | CheckForImpending*, AdvanceAndBranch... (the path cursor, doc 27) |
| +660..668 | f32x3 | approximated node position | UpdateApproximatedNode | |
| +692 | i32 | trajectory id | | AddTrajectory |
| +704 / +708 | i32 / f32 | predicted node index / fraction | AttemptToJoinPath, UpdatePredictedNode | |
| +756 / +760 | i32 / f32 | last good node (respawn point) | HandleWipeouts, UpdateRubberBanding | FindRespawnNode |
| +764 / +768 | i32 / f32 | approximated node idx / fraction | UpdateApproximatedNode | |
| +772 / **+776** | i32 | next event node index / **frames to it** | CheckForImpendingTrick | push gate (+776 < 40), GeneratePerFrame |
| +780 / +784 | f32 | anticipation weight (1.0 pop) / angle marker (0 or pi) | CheckForImpendingTrick | GeneratePerFrameTrickIntents |
| +788 / +792 | i32 | trick type / trick id of the impending event | CheckForImpendingTrick | |
| +796 | u8 | impending trick | CheckForImpendingTrick | |
| +797..799 | u8 | pop-type flag / swap flags / trick-started | CheckFor.., GenerateTrickIntents | |
| +800 | ptr | current `AIPath::Path*` | FindNewPath, Update | everywhere |
| +804 | i32 | (rubber band mode) | UpdateRubberBanding | |
| **+808** | f32 | **signed speed along the effective deck** (doc 27) | UpdateVelocity | push / brake / speed intents |
| +812 | i32 | trick pattern index | TrickPatternTrickSwap | |
| +816 | i32 | progression / branch counter | AdvanceAndBranch, FindNewPath | |
| +820 | i32 | landing node | UpdatePredictedNode | GenerateTrickIntents |
| **+824** | f32 | **steering (heading) error to the look-ahead** | CalculatePathDeviation | TurnOnGround, push / brake gates (40 deg), anticipation gate (45 deg), slide start side |
| **+828** | f32 | **path-width ratio** (lateral offset / width; > 3.0 suppresses impending tricks; speed-intent gates 2.0 / 4.0) | CalculatePathWidthRatio | CheckForImpendingTrick, GenerateSpeedIntents, BlendToPath |
| +832 | i32 | **trick state = trick class** (docs 24 / 26) | GenerateTrickIntents, BlendToPath | push skip list {4,7,10,12} |
| +836 | f32 | manual hold value | GenerateTrickIntents | state 8 |
| +840 / +844 | i32 | trick id queue / **scorable id in flight** | GenerateTrickIntents, StartDataTrick | SetPerFrame..., UpdateAirborneStatus (random failure) |
| +848 / **+852** | i32 | off-board node index / **frames to it** (< 60 -> push x0.3, brake scale 0.12) | CheckForImpendingOffBoard | GeneratePush / BrakeIntents |
| +856 / +860 | f32 | board adjust angle / magnitude for the landing | CalculateRequiredBoardAdjustForLanding | GenerateTurnIntentsAir |
| +864 / +868 / **+872** | f32 | rubber-band scalars: +872 = follow `s`, +864 / +868 race / path-width | CalculateRubberBandingFor*, CalculatePathWidthRatio | AdjustDesiredSpeed (+872) |
| +876 | i32 | aerial trick air info (`|+876|` in the failure roll) | UpdateAirborneStatus | |
| +880..+892 | | wipeout: +880 begin flag, +884 duration, +888 recovery counter, +892 state | WipeoutBegin, HandleWipeouts, UpdateWipingOut | |
| +896 / +900 / +904 | i32 | aerial counters / hold parameter | UpdateAirborneStatus, GenerateTrickIntents | GeneratePerFrame |
| +908 / +912 / +916 | i32 | rubber band / update / gesture counters | | GenerateGestureIntents |
| +920 | u8 | slide-start flag | AttemptToJoinPath, BlendToPath | GeneratePerFrame (powerslide) |
| +922, +924 | u8 | wipeout bookkeeping | HandleWipeouts | |
| +923 | u8 | impending off-board | CheckForImpendingOffBoard | push / brake scale |
| +925 | u8 | use physics deck forward (vs effective deck transform) | Update | UpdateVelocity |
| +926 | u8 | **pushed this frame** | GeneratePushIntents (`stb 1`), reset in UpdateRubberBanding | anticipation / crouch guards |
| +927..931 | u8 | airborne bookkeeping | UpdateAirborneStatus | GenerateTurnIntentsAir |
| +932..937 | u8 | path width / deviation / blend flags | CalculatePathWidthRatio, ... | |
| +938 | u8 | **external wipeout request** (writes `WipeOutRequest`) | WipeoutBegin / ExternalReset | Update |
| +941..943, +946 | u8 | unstick / respawn flags; +946 = suppress `ResolveOffBoardStatus` | | |

## Evidence the node flag bit 1 is a CROUCH marker (recorded)
In PCU Tour (run `grind1`, 2468 telemetry rows) node flag 0x02 appears in exactly 3 runs: line frames 362-372 (11 frames, right before the ollie at 380), 385-416 (the ollie + backside grab air time) and 1181-1192 (the ground grab at 1185): the recorded player was crouching. `GeneratePerFrameTrickIntents` writes `Crouch = 1.0` for `(+648 & 2)` when not pushing, not anticipating and in state 0 (doc 26 sec. 2). CE ignores bit 1: the early ollie and the grabs lack the recorded crouch (CE's own antic window is a different crouch). Candidate small change when implementation resumes: write `Crouch` from node flag 0x02 on the ground.
