# EA "Score2" trick scoring: implementation spec (Skate 1 source + Skate 2 rewrite)

Status labels:
- **S1** (CONFIRMED-S1SRC): seen in the Skate 1 decompiled source.
- **S2** (CONFIRMED-S2RE): seen in the Skate 2 Rust rewrite, which cites retail addresses (Skate 2 XEX `sk82_na_m.xex`).
- **INF** (INFERRED).
- **UNK** (UNKNOWN).

Nothing here is confirmed for Skate 3 itself. Skate 3 is assumed to be closest to Skate 2.

Path abbreviations:
- `S1/` = `G:\Skate 3 recomp\skate 1 codebase\Skate_1_Source_60_percent\Source.rewrite\sk8\code\score\`
- `S1G/` = `...\Source.rewrite\packages\sk8generated\dev\generated\attribsys\classes\`
- `S2/` = `G:\Skate 3 recomp\Skate 2 rust rewrite\crates\skate2-core\src\physics\player\output\conditioning\scoring\`
- `S2UI/` = `...\crates\skate2-core\src\ui\`
- `EV/` = `G:\Skate 3 recomp\Skate 2 rust rewrite\docs\evidence\`

The addresses that appear in S1 comments (`0x82F8....`) are **Skate 1 XEX** addresses. Addresses written in S2 file headers (`82df....`) are **Skate 2 XEX** addresses.

---

## 0. Clock and units

- The sim runs at a fixed 60 Hz. `kfUpdateHz = 60`, and `kfUpdateDelta = 1/60` (bits `0x3c888889`). The meter decrement uses this fixed delta, not the render frame time. **S2**: `S2/module_update.rs:~150` (`decrement_meters(f32::from_bits(0x3c88_8889), 60.0)`).
- **S1** reads `mPhysOut->mPhysics->mTimestep`, which is the physics step (`S1/score2/types/toolkit.cpp:46`).
- Ticks come from `Simulation::mTick` (sim) and `mVisualTick`. All "min trick time" values are in sim ticks: `(seconds) * kfUpdateHz`. **S1**: `S1/score2/types/scorable.cpp:80-82`.
- Angles are in degrees. The code uses `57.29578f` and `0.0055555557f` (= 1/180). Distances are in metres (world units).

---

## 1. Data model

### 1.1 TrickScoringSettings (copied from vault class `scoring_trick`)

**S1**, `S1/trickscoringsettings.cpp:74-160`. Fields:

| Field | Notes |
| --- | --- |
| `mIsValid` | |
| `mTrickIndex` | |
| `mScorableID` | `EScorableID`; 0..138 in S1, 0..268 in S2 (`S2/scorable.rs` `valid_id`: `0..269`) |
| `mFakieVariantID`, `SwitchVariant` | |
| `mBaseScore` | int |
| `mTrickType` | `ETrickType` |
| `mTrickMetricPoints`, `mTrickMetricTypes` | |
| `mTrickName`, `mTrickNameHal`, `mTrickDescriptionHal` | |
| `mDifficulty` | |
| `mTrickTutorialType` | |
| `mSubstituteTrickGroup` | |
| `mMinTrickTime` | float, seconds |
| `mTrickBookSortingIndex` | |
| `mTrickGesture` | |
| `mTrickInputs[7]`, `mTrickInputsGoofy[7]` | |

Lookup is by animation or grind name: `TrickScoringSettings::LookupTrick(name)` (`S1/trickscoringsettings.cpp:212-460`). S2 uses a sorted DB lookup (`S2/database.rs`, `db.lookup`).

### 1.2 Enums

**S1**, `S1/trickpattern.h:213-313`.

`EScorableIDCategory`:

| Value | Name |
| --- | --- |
| -1 | INVALID |
| 0 | GROUND |
| 1 | GRINDS |
| 2 | GRABS |
| 3 | FLIPS |
| 4 | AIR |
| 5 | METRIC |

`ETrickType`:

| Value | Name |
| --- | --- |
| 0 | None |
| 1 | Air |
| 2 | Flip |
| 3 | Gap |
| 4 | Grab |
| 5 | Grind |
| 6 | Invert |
| 7 | Lip |
| 8 | Manual |
| 9 | Slide |
| 10 | Spin |
| 11 | Revert |

Metric scorable IDs used in S2 code:

| ID | Metric |
| --- | --- |
| 129 | air_horizontal_distance |
| 130 | height_to_peak |
| 131 | total_height_gain |
| 132 | player_spin |
| 133 | player_flip |
| 237 | gap / over-context reward |
| 253 | handplant height metric |
| 128 | late flip base |

Sources: `S2/air_lifecycle.rs` (exit), `S2/handplant.rs:158`, `S2/hud_stats.rs:17`. In S1 these are the `eScorableID_air_*` names (`S1/score2/nursary/aircollector.cpp:324-332`). The S2 numbering differs from S1 because S1 has 139 IDs.

### 1.3 Scorable (one trick instance)

**S1**, `S1/score2/types/scorable.cpp`. **S2**, `S2/scorable.rs`.

Fields:
- `TrickScoringSettings mTrickScoringSettings`
- `float mPointScalar`: the per-instance scalar, which already includes the repeat penalty
- `float mPointRateScalar`
- `uint mStartTick`
- `uint mMinTrickTimeInTicks`
- `float mScore`
- `bool mIsBeginningAnnounced`, `mIsEndingAnnounced`, `mWasATapTrick`, `mStartedSwitched`, `mStartedFakie`
- S2 adds `bool had_object_between_board_and_skater` (hippy-flip bonus latch)

Pseudocode:

```
Init(name, pointScalar, physOut, startTick, addMinTime):          S1 scorable.cpp:50-91
  flags=false; startedSwitch/Fakie = anim.mIsRidingSwitch/Fakie
  mPointScalar = pointScalar; mScore=0; mStartTick=startTick
  LookupTrick(name)
  if valid:
     mPointRateScalar = mPointScalar * Graph(scoring2_general.PointRateScalarVsBaseScore, BaseScore)
     mMinTrickTimeInTicks = (int)((MinTrickTime + addMinTime) * 60)
  else: mPointRateScalar = 0; mMinTrickTimeInTicks = 0

CalculateBaseScore():                                              S1 :160-174
  s = BaseScore * mPointScalar
  return mWasATapTrick ? s * scoring2_general.TapTrickPointScalar : s

IsReadyToBeAnnounced(): !announced && valid && (tick - mStartTick) >= mMinTrickTimeInTicks   S1 :94-110
AnnounceBeginning(): announced=true; mScore += CalculateBaseScore()     S1 :113-118
AnnounceEnding():                                                   S1 :121-141
   if !beginningAnnounced: mWasATapTrick=true; mScore += CalculateBaseScore()   // tap-trick: base*TapScalar
   endingAnnounced=true
AnnounceConvertedFrom(): endingAnnounced=true (no points)          S1 :144-149
AnnounceConvertedTo(): beginAnnounced=true; mScore += CalculateBaseScore()   S1 :152-157
AwardExtraPoints(p): mScore += mPointRateScalar * p                 S1 :183-186
```

A **tap trick** is a trick that ended before `MinTrickTime` elapsed. It still scores its base, scaled by `TapTrickPointScalar`. **S1/S2**.

### 1.4 Sequence (the combo)

**S1**, `S1/score2/types/sequence.cpp`. **S2**, `S2/sequence.rs`.

The sequence holds:
- A ring of the last 4 finished scorables: `mScorables[4]`, indexed `TrickIndexToArrayIndex(i) = i & 3`.
- `mTrickCount`, `mTappedTrickCount`.
- `Quicklist<Scorable,4> mActiveScorables`: tricks in progress this frame.
- A trick-pattern matcher group with 3 pattern slots, used by challenges.
- Flag bits in word[350]: bit31 `mInSequence`, bit30 `mJustFinishedSequence`, bit29 `mJustBeganSequence`.
- Start ticks (sim, visual, replay frame).

Pseudocode (`sequence.cpp:185-219`, `:154-182`):

```
Update(worthy, resetSequence):
  clear JustBegan/JustFinished
  if !inSeq:  if worthy: Begin()
  else if worthy: if resetSequence { End(); Begin(); }
  else End()
  inSeq = worthy; physOut.mLiveCappedSequenceTrickCount = mTrickCount

AddScorable(s):  pattern-match; ++mTrickCount; ring[(count-1)&3]=s; if s.wasTap ++mTappedTrickCount

End():  publish mFinishedSequence{PatternMatches,TrickCount,TappedTrickCount,StoredTrickCount=min(count,4),
                                  StartVisualTick,ReplayStartFrame,StartSimTick}+ring copy; reset all.
```

### 1.5 ScoreHolder (the accumulators)

**S1**, `S1/score2/nursary/scoreholder.cpp`. **S2**, `S2/holder.rs`.

Floats:

| Field | Meaning |
| --- | --- |
| `mSessionScore` | |
| `mLineScore` | |
| `mSequenceScore` | banked ground, grind and finished non-air tricks for the current combo |
| `mBankedSequenceScore` | |
| `mAirSequenceScore` | |
| `mAirSequenceScorePending` | flip points of the current air, which are lost on bail |
| `mTrickScore` | live, unbanked points of tricks in progress, rebuilt every frame |
| `mInitialSequenceScore` | int |

Histograms:
- `mLineAccumulator[EScorableID]`: repeat counts per line.
- `mTricksInSequence[id]`.
- `mTrickTypesInSequence[type]`.
- In S2 all three are signed bytes, saturating at ±127 (`S2/holder.rs` `accumulate`, retail `Histogram82ded098`).

Event lists (Quicklist 4 each): `mTricksBegun`, `mTricksEnded`, `mTricksConvertedFrom`, `mTricksConvertedTo`. S2 adds `tricks_cancelled`.

Pending-air state: `mPendingAirPeriodData` (AirPeriodData), `mAirSequenceRewardPending`, `mAirSequenceRewardPendingFrameCount`.

```
EndTrick(id, pts):    LineAcc[id]++; if type!=None {TricksInSeq[id]++; TypesInSeq[type]++}; mSequenceScore += pts      (S1 :198-214)
EndTrickGeneric(id):  same counters, no points                                                                     (S1 :153-165)
EndAirTrick(id, pts): counters as above;                                                                           (S1 :168-195)
     if category(id) != METRIC: mAirSeq += mAirSeqPending; mAirSeqPending = 0
     if category(id) == FLIPS: mAirSeqPending += pts else mAirSeq += pts
UpdateActiveScorable(s): if ready -> AnnounceBeginning + TricksBegun.Add; if valid && !beginAnnounced?? (S1 checks byte149=endingAnnounced==0) -> Sequence.activeScorables.Add
AnnounceTrickEnding(s): if valid: s.AnnounceEnding(); TricksEnded.Add; Sequence.AddScorable(s)
ConvertTrick(old,new): old.AnnounceConvertedFrom(); new.AnnounceConvertedTo(); lists
StartUpdate (per frame): clear 4 lists + activeScorables; mTrickScore=0; mBanked=0; mInitialSequenceScore=(int)mSequenceScore
```

So the most recent flip stays "pending" until the next non-metric air trick ends. If the skater bails, only that pending flip is lost in S1.

---

## 2. Frame update order (ScoreModule::Update)

**S1**: `S1/score2/scoremodule.cpp:269-382`, S1 XEX `0x82F98FA0`. **S2**: `S2/module_update.rs`, retail `ScoreModule.Update 0x82dfcd18` (`EV/braking-and-scoring-reaudit-2026-10-01.md:29`).

```
1. if externalInput.flags & 0x2000000: Reset()
2. DigestExternalInput: manualsAreConnectors = flags&0x40000000; resetSequence = (flags bit31) && inSequence;
   isMultiplierActive = flags & 0x4000000; activate/deactivate 3 trick patterns.        (S1 :497-530)
   [S2 also: CheckRunout first (30-frame memory of requested runout) S2/module_finish.rs check_runout]
3. GlobalMetrics.takeoffNormal = ground up (ground) | grind normal (grind) | +Y
4. ScoreHolder.StartUpdate (inline)
5. ManageCurrentCollector (state switch -> old.Exit(scoreInProgress = new!=Other); new.Enter())
6. currentCollector.ProcessAnimData(); currentCollector.Update2_TrickAnalysis()
7. if holder.CheckForAirSequenceReward(): RewardAirSequence()
8. LineTimer.Decriment(collector.GetLineDecrimentFraction(), preventZero)    (see 6.2)
9. MomentumMeter.Decriment(collector.GetMomentumDecrimentFraction(), false)
10. CheckSequence(); 11. CheckLine(); [S2: CheckGestures]
12. FillPhysOut(); 13. distanceTravelledThisFrame = |deckPos - lastPos| (S2 uses system COM)
```

Collector selection uses the filtered physics state (`CalculateFilteredPhysicsState`, S1 `:533-588`):
- If physics requested a teleport, the state is treated as WIPEOUT.
- GROUND state with no wheels in contact: the state is held at TELEPORT until the skater has been on the ground once.
- The state is smoothed by the current animation's category. AIR→GROUND stays AIR while the animation is a FLIPS scorable. GROUND→AIR stays GROUND while the animation is a GROUND scorable.
- Mapping: GROUND→GroundCollector, AIR→AirCollector, GRIND→GrindCollector, else→OtherCollector (S1 `:627-647`).
- WIPEOUT is state 4. Entering it sets `mJustEnteredWipeout`.
- S2 adds Handplant and Offboard collectors: `S2/module_selection.rs` (retail `82dfc770`) and `S2/module_dispatch.rs` (vtables `8236c2b8..8236c3ac`).

---

## 3. Per-category formulas

### 3.0 Generic graph evaluation

`PointGraphEval::Evaluate(8, x[8], y[8], v)` is a piecewise-linear 8-point graph. Each `PointNegGraphData8` is 80 bytes: a 16-byte header, then `float x[8]`, then `float y[8]`.
- **S1**: callers pass `layout+16` and `layout+48` (`S1/score2/nursary/scoreholder.cpp:103-107`).
- **S2**: `S2/attributes.rs` `curve()` reads `offset+16`, 64 bytes.

Clamping and extrapolation outside the x range are **UNK**. They are in `util/PointGraph.h`, which was not read; check it.

**Repetition penalty (point scalar at trick start).** **S1**: `nursary.cpp:84-96`, `scoreholder.cpp:96-108`. **S2**: `holder.rs` `penalty`, retail `CalcPointPenalty 0x82dee2e8`.

```
penalty(id) = (id invalid || category(id)==METRIC) ? 1.0
            : Graph(scoring2_general.DuplicateTrickPenalty, (float)LineAccumulator[id])
StartScorable(name,id,pointScalar,...) -> scorable.Init(name, penalty(id)*pointScalar, ...)
```

So the input is the number of times this exact scorable ID has already **ended** in the current **line**. Repeats are counted per line, not per combo. The graph maps that count to a multiplier, typically 1 → lower. The authored values are in vault (**UNK**).

The penalty multiplies:
- the base score, through `mPointScalar`;
- all continuous points, through `mPointRateScalar = mPointScalar * PointRateScalarVsBaseScore(BaseScore)`.

The `LineAccumulator` is cleared when the line ends (`CheckLine`, §6.3). In S1 it is also cleared on the early path at `scoremodule.cpp:493` (`memset`), which is reached only when the line timer has no seconds remaining.

### 3.1 Continuous tracker: TimedArcLengthScorable

Used for manual, powerslide, ground grab and grind. **S1**: `S1/score2/types/timedarclengthscorable.h:~120-215`. **S2**: `S2/timed.rs` (retail `82df2130`).

```
Update(inState, eligible, pointRate, id):
  if !inState:
     if wasInState: JustExited=1; holder.EndTrick(id, mScore)   // banks into mSequenceScore + repeat history
     mScore = 0
  else:
     prevDist = mTotalDistance
     if !wasInState: mTotalDistance=0; mTotalTime=0; JustEntered=1
     elif eligible: mTotalDistance += |deckPos - lastPos|; mTotalTime += dt
            [S2: distance increment only added if > minimum_distance param]
     lastPos = deckPos
     if eligible:
        dDist = DistGraph(mTotalDistance) - DistGraph(prevDist); dDist = max(dDist,0)
        mScore += (dt * TimeGraph(mTotalTime) + dDist) * pointRate
  mInState = inState
ForceExitAndScore(id, tapped): mScore = max(mScore - tapped, 0); Update(false,...)
```

- The **time graph** is a points-per-second rate as a function of elapsed time.
- The **distance graph** is cumulative points as a function of total distance, so only its increase is awarded.
- `eligible` = the scorable is valid and its beginning has been announced, i.e. after `MinTrickTime`.

Graph assignment (S1 `scoring2_states` graph index; layout float offset = 20·k):

| Tracker | Time graph | Distance graph | Source |
| --- | --- | --- | --- |
| Manual | 0 `ManualTimeScore` | 6 `ManualDistScore` | S1 groundcollector.cpp:87-95 |
| Powerslide | 10 `PowerslideTimeScore` | 1 `PoweslideDistScore` (sic) | :77-85 |
| Ground grab (coffin only) | 4 `GroundGrabTimeScore` | 11 `GroundGrabDistScore` | :96-102 |
| Grind | 7 `GrindTimeScore` | 12 `GrindLengthScore` | grindcollector.cpp:29-38 |

### 3.2 Manuals

**S1**: `groundcollector.cpp:434-518`. **S2**: `ground.rs:~412-470` (retail `82df...`).

- `inState` = (`isNoseManual` || `isTailManual` anim bits) && !`state.mRevertExitedNormally`.
- `eligible` = inState && manualScorable announced && `deckSpeed > scoring2_general.ManualMinSpeed`. Below that speed the manual earns no points.
- A slow manual that is not yet announced and not in a sequence does not count at all (inState=false).
- **Connector rule.** If `!manualsAreConnectors`, the manual is still in state, the sequence has more than 0 tricks, `totalTrickScore < 0.0001`, the skater is not reverting, and the animation is not a trick, then the manual is cut (inState=false). In other words, a bare manual cannot keep extending a combo when manuals are not connectors.
- On entry: `StartNewManual(isNose? : tail)`. The scorable ID is `2|(!bit27)`, giving manual ID 2 or 3 (INF: nose/tail).
- On exit: EndCurrentManual, which publishes `mFinishedManualLength = totalDistance`.
- Live manual points are added into `mTrickScore` every frame.
- S2: ManualMinSpeed is key `0xacf91a8e58660550` in scoring2_general (`ground.rs:440`).

### 3.3 Powerslides

S1 `:306-379`.
- FS/BS powerslide bits select the ID (FS=0, BS=1).
- A change of direction ends the slide and starts a new one.
- Points are continuous, from tracker graphs 10 and 1.
- On end: `mScore = max(trackerScore - scorable.mScore, 0)`, then banked through the tracker's EndTrick.
- Base points from announcements are banked separately through AnnounceTrickEnding → Sequence (scorable.mScore). (INF: this is to avoid double counting.)

### 3.4 Reverts

S1 `:521-620`. A revert scorable (ID 4=FS, 5=BS) starts when `state.mRevertExitedNormally` rises, using pointScalar 1.0.

When it ends: AnnounceTrickEnding, then `EndTrick(id, scoring2_states.RevertPoints)`. RevertPoints is a flat amount (it is not multiplied by the penalty). The base score is also added via announcement.

S2 note: on collector exit, a revert only announces its ending, without the EndTrick banking (`S2/ground.rs:139-140`).

### 3.5 Air: takeoff scalar (AirCollector::Enter)

**S1**: `aircollector.cpp:168-240`. **S2**: `air_lifecycle.rs:40-100` (retail `Enter 82df49d8`).

```
RewaredAirSequence(1.0)  // bank any still-pending previous air
inAirScalar = 1.0
recent = Sequence.GetMostRecentScorable()
if recent.TrickType == Manual(8): inAirScalar *= AirFromManualBonusScale
if recent.TrickType == Grind(5):  inAirScalar *= AirFromGrindBonusScale
tangentialSpeed² = |dampedCOMvel - proj(dampedCOMvel onto up)|²
stationary = AirLaunchMinGroundSpeedForNonStationary² > tangentialSpeed²
if stationary: inAirScalar *= AirFromStationaryBonusScale
switch = anim.isRidingSwitch; fakie = anim.isRidingFakie; if both: both=false
if switch: *= AirFromSwitchBonusScale;  if fakie: *= AirFromFakieBonusScale
mJustTookOff = true
```

**This is the only speed dependence in the air system.** The sample is the system-reckoning damped centre-of-mass velocity, minus its component along the up vector, taken once at takeoff. It is compared against a single threshold, and there is no speed graph. Ground speed enters scoring in only one other place: the manual minimum speed (§3.2). Speed is never a continuous multiplier. **S1/S2.**

### 3.6 Air trajectory metrics (every air frame)

**S1**: `UpdateTrajectoryMetrics`, `aircollector.cpp:418-678`. **S2**: `air_metrics.rs` (retail spin `82df4e60`, flip `82df5188`, trajectory `82df5340`).

```
d = deckPos - takeoffDeckPos
TotalHeightGain = dot(d, takeoffNormal)
HorizontalDistance = |d with y=0|
highestAltitude = max(highestAltitude, deckPos.y);  HeightToPeak = highestAltitude - takeoffAltitude
HorizontalDistancePoints = Graph(AirHorizontalTravel, HorizontalDistance) * S
HeightToPeakPoints       = Graph(AirHeightToPeak,     HeightToPeak)       * S
TotalHeightGainPoints    = Graph(AirTotalHeightGain,  TotalHeightGain)    * S
PlayerSpinPoints         = Graph(AirPlayerSpin, |180 * Spin180Count|)      * S
PlayerFlipPoints         = |NumPlayerFlips| * AirPointsPerFlip             * S
  where S1: S = inAirScalar ; S2: S = inAirScalar * mostRecentTrickPointScalar  (repeat penalty of first announced air trick; S2 air_tricks.rs:60-63,176-180)
holder.mTrickScore += HDist + HPeak + Spin + Flip     (TotalHeightGain NOT added to live trick score; it is in the return value)
```

These values are recomputed (replaced) every frame, not accumulated. They are banked once at Exit:

```
EndAirTrick(horizontal), (height_to_peak), (total_height_gain), (player_spin), (player_flip)
```

These are METRIC-category IDs, so the repeat penalty never applies to them. S1 `:311-333`.

**Spin quantisation.** S1 `:586-598`, `GetSpin180CountFromAngle` `:987-997`. S2 `air_metrics.rs:47-55`.

```
angleDeg = bankedSpinDeg + playerTrackerDeg + boardTrackerDeg   (signed, accumulated)
count180 = sign(angle) * (int)((|angle| + AirThresholdFor180Spins) * (1/180))
```

So a 180 counts once |angle| ≥ 180 − threshold. The threshold is the recognition allowance in degrees, for example 30 to 45 (**UNK** value). Partial rotation below that earns nothing.

Spin points come from the graph at 180·count (180, 360, 540 ...). The `AirThresholdFor360PlayerFlips`/`BoardFlips` attributes exist but have no use in the visible S1 code (**UNK**).

**RotationTracker.** S1 `rotationtracker.cpp:37-57`. Each frame it computes the rotation delta between this frame's matrix and last frame's, wraps it to (−π, π], and accumulates it in `mAccumulatedAngleRadians`.

The player tracker uses the skeleton root matrix. The board tracker uses the deck transform. While a valid air trick (flip or grab) is active, board rotation is ignored: it is reset each frame and player spin is banked (S1 `:526-573`). Board spin from flip tricks therefore never counts toward body-spin points.

**Body flips (inverts).** S1 `:599-636`. While `air.flag377` holds (INF: an inverted body-flip state), a flip is counted when the root Y axis is below 0 and the current announced trick is a GRAB. The value is ±1 from `air.flag381` (direction). `NumPlayerFlips` is ±1, so in practice it is binary.

**Offboard hippy-jump spin (S2 only).** `S2/offboard.rs:39-67`. relative = player − board, `count = sign*(int)((|rel| + 80.0) / 180)`. The 80° allowance is hard-coded. Points = Graph(states@?, |180·count|), and only the increase is awarded: `score += pointRate * change`.

### 3.7 Air tricks (flip and grab scorables)

**S1**: `UpdateTricks`, `aircollector.cpp:800-920`. **S2**: `air_tricks.rs` (retail `82df7a90/7c18/8f98/9080`).

```
id = animAnalysis.scorableID
if id != current:
   if id invalid: EndCurrentTrick(); reset
   elif GetScorableIDConsumed(id) valid:  ConvertToTrick(id)      // e.g. kickflip -> kickflip-to-grab combo naming; old ends w/o points, new gets base
   elif current is GRAB && !current.announced && id is GRAB:      // quick grab-to-grab (tweaked) transition
        ++tweakedGrabSeqCount; extra = (count>1) ? AdditionalMinTrickTimeForTappedGrabTransitions : 0
        StartNewTrick(id, current.startTick, extra)               // inherits start tick
   else: tweakedGrabSeqCount=0; EndCurrentTrick(); StartNewTrick(id, now, 0)
UpdateActiveScorable(airScorable)
if valid && announced && category==GRABS:
   airGrabTime += dt
   score += pointRateScalar * Graph(AirGrabTimeScore, airGrabTime) * dt
mTrickScore += airScorable.mScore
```

- StartNewTrick uses pointScalar = inAirScalar, so the takeoff bonuses multiply trick base scores too. The repeat penalty is applied inside StartScorable.
- **Grab duration** is a rate graph (points/s) of cumulative grab time in this air, scaled by pointRateScalar. The time accumulates across successive grabs in the same air.
- EndCurrentTrick: AnnounceTrickEnding (a tap if not yet announced) followed by `EndAirTrick(id, score)`. Flip points therefore go into `AirSeqPending` and grab points into `AirSeq`.
- **Hippy flip bonus (S2).** For a FLIPS trick, when `is_hippy_flipping` first holds: `score += pointScalar * (BaseScore * states[0x1ca631042d292121])`. `air_tricks.rs:194-205`.
- **Tweak.** `mTweakOccuredInAir` is set when |tweakX| or |tweakY| exceeds `scoring2_general.TweakThreshold` (S1 `:382-389`). It is informational, published in AirPeriodData.

### 3.8 Air landing: deferred reward

**S1**: `AirCollector::Exit` `:311-365`, `scoreholder.cpp:259-330`, `scoremodule.cpp:217-266`. **S2**: `holder.rs`, `module_finish.rs reward_air_sequence` (retail `RewardAirSequence 0x82df2888`, `CheckForAirSequenceReward 82dea800`).

```
Exit(scoreInProgress): if scoreInProgress: EndCurrentTrick + 5 metric EndAirTricks (+ S2: gaps, over-context)
   build AirPeriodData (grabTime, heights, distances, points, flips, spin180Count, raw spin deg, trickCount,
                        tweak/grab occurred, startedSwitched/Fakie, wipedOut = filteredState==WIPEOUT)
   holder.pending = true; pendingFrameCount = 2
CheckForAirSequenceReward (each frame): if pending:
   if anim.justAnalyzedSketchyness: sketchy = (result==1 && sideSpeed > MinSideSpeedForSketchyLanding)
                                    [S2: && |anim.sketchyness_anim_scalar| > minimum_sketchy_scalar]; justLanded=true
   if frameCount==0 return true (due) else frameCount--
RewardAirSequence: factor=1
   switch/fakie from current anim (both -> neither)
   if switch: factor = AirToSwitchedBonusScale  (NOTE: assignment, not multiply)
   if fakie:  factor *= AirToFakieBonusScale
   if current collector is Grind: factor *= AirToGrindBonusScale
   if current is Ground && manual in state: factor *= AirToManualBonusScale
   [S2 only: if landingWasSketchy: factor *= AirToSketchyLandingPointScale]
   holder.Rewared(factor): mSequenceScore += (AirSeq + AirSeqPending) * factor; publish mAirFinished + data; clear
```

So the air total is banked about 3 frames after touchdown, multiplied by the landing-state factors.

In S1 `AirToSketchyLandingPointScale` exists (states float 274) but is never read in the visible code. S2 applies it (`EV/braking...md:34-35`).

### 3.9 Grinds and slides

**S1**: `grindcollector.cpp:163-200`. **S2**: `grind.rs` (retail `82df9858/9600/9790`).

- The grind ID comes from `filtered.mGrindScorableID`, and the name from `mSkatingGrindName_Scoring`. pointScalar is 1.0, times the repeat penalty.
- A grind-type change ends the old scorable (AnnounceTrickEnding: base points into the sequence ring) and starts a new one.
- The **continuous tracker is not reset on change**. Time and distance points keep accruing until the entire grind ends (`S2/grind.rs:30-31`). It always runs with inState=true while in the grind collector, and `eligible` = the current scorable is announced.
- Exit: `mJustFinishedGrind`, `mFinishedGrindLength`. The tracker banks via EndTrick on exit. Points: §3.1 with graphs 7 and 12.
- No speed term.
- `MinGrindDistance`/`MaxGrindDistance` (scoring2_general) are used by stats or challenges, not by visible scoring (INF).

### 3.10 Wallrides, handplants, other

**Wallride.** There is no scorable for wallrides in S1. `IsWallRiding` checks deck `yAxis.y < 0.65`. `DoesWallRidingMaintainSequence` returns true only in a challenge activity whose attribute == 2 (S1 `groundcollector.cpp:797-833`). Wallrides are named via animations (scorables) if authored; this is **UNK**.

**Handplant (S2 only).** `S2/handplant.rs` (retail `82dfad90/0708/c078/c1f8`):
- Per frame: `points = pointRate * Graph(states@320, framesInHandplant/60) * (1/60)`, accumulated.
- Plus a height metric `Graph(states@400, maxHeightAboveGround)`, ended as ID 253.

**OtherCollector.** S1 `othercollector.cpp` is a no-op: not sequence-worthy, decrement fractions 1.0. It is used for teleport and wipeout states.

### 3.11 Gaps and object clearance (S2 only; absent from S1 Score2)

**Gaps.** `S2/air_gaps.rs` (retail `AirGroundData 82df44d8`, `AirGapData 82df45f0`). There are four gap trackers:

| Tracker | Condition |
| --- | --- |
| grass | above grass, took off not from grass |
| stairs | above stairs |
| small drop | relHeight > `states[0x0ba6f149f1462eb0]` |
| large drop | relHeight > `states[0x44746535286e1613]` |

Each accumulates horizontal distance while active. Score = Σ Graph(states@{1440,1280,1360,1200}, accumulated + current). The trackers are banked at Exit as ID 237.

**Over-context bonus.** `S2/air_lifecycle.rs:120-200`.
- crossed = the UID context accumulated in air, minus the takeoff context, minus the landing context.
- Groups: 0 = pedestrians, 1 = vehicles, 2 = skaters (only if `score_over_skaters`), 3 = DMOs. The group meaning is INF from `S2/hud_stats.rs:45-48`.
- bonus factor = product over non-empty groups of `states[key_g]`. Group 1 assigns rather than multiplies. Keys: g1 `0x2be55edc393f3d9b`, g0 `0x16cb3f5d3d560676`, g2 `0x3bd67fae1e671f26`, g3 `0xba0b9725b1f7aba7`.
- All 5 air metric point values are multiplied by the bonus.
- Additionally, for each group, a flat reward `states[key2_g] * inAirScalar * mostRecentTrickPointScalar * bonus` is ended as ID 237. Keys: `0xf1f451420d10d2c5`, `0x67ebca6dbb3ee9f1`, `0xf577378023aadaa2`, `0xc5bec05471041171`.

Entity detection is described in `EV/scoring-live-2026-09-30.md`:
- vehicles: damped COM local box;
- pedestrians: two-endpoint cylinders;
- DMOs: 10-unit ray/AABB, radius 8, at most 8 candidates.

### 3.12 Big-trick thresholds (S2)

`S2/thresholds.rs`, ground `82df0480..04e0`; HUD `BigTrickUpdate 827c6b68` iterates 15 thresholds (`hud_frame.rs:109`).

- scoring_general layout: 12-byte records `{u32 id, f32 low, f32 high}` at `index*12`.
- Per metric: keep the maximum value, and set `was_achieved = [v > low, v > high]`.

These feed the HUD "big trick" popups, not points. In S1, `MinimumBankedPointsForBigTrick` (int) exists in scoring2_general.

### 3.13 Offboard / bail (S2)

`S2/holder.rs`:
- `wipeout`: zeroes both AirSeq and AirSeqPending. **This is a difference from S1**, where only the pending flip points are lost.
- `offboard_runout`: same as wipeout, and publishes `run_out_lost_trick_score`.
- `went_offboard` (stepping off mid-air): if not landed, loses the air points.

---

## 4. Sequence-worthiness (what keeps the combo alive)

| Collector | IsActivitySequenceWorthy(wasInSeq) | Source |
| --- | --- | --- |
| Air | wasInSeq \|\| airFrames > 5 \|\| anim.isTrick | S1 aircollector.cpp:923-935 |
| Grind | always true | S1 grindcollector.cpp:203-206 |
| Other | false | S1 othercollector.cpp:48-51 |
| Ground | see below | S1 groundcollector.cpp:836-887; S2 ground.rs:34-100 |

Ground returns true if any of the following hold:
- `totalTrickScore > 0`, or reverting, or (wasInSeq && revert anim), or anim.isTrick
- a grab is announced
- a powerslide is valid
- (wasInSeq && wheelsInContact < 3 && (manualsAreConnectors || trickCount == 0))
- (wasInSeq && framesOnGround < 3)
- wasInSeq && (pumpingAccel > 0.1 || wallride-maintain)

So **plain rolling ends the combo 3 frames after landing**, unless a manual, revert, powerslide, grab or pump keeps it alive. Pumping maintains the sequence in S1 (`0.1f` is hard-coded).

---

## 5. Combo lifecycle summary

1. **Start.** `Sequence.Update(worthy=true)` while not in a sequence calls `Begin()`, which sets `mSequenceBegun`. A typical trigger: air for more than 5 frames, or any trick anim.
2. **Add.** Tricks announce their beginning after `MinTrickTime`, which adds base points to the scorable. Continuous points accrue in trackers and scorables, and the live total goes to `mTrickScore`. On end, `AnnounceTrickEnding` adds the trick to the ring, and EndTrick/EndAirTrick move points into `mSequenceScore` or the air accumulators.
3. **Landing.** The air reward is deferred 2 frames and then banked with landing factors (§3.8).
4. **Finish** (`CheckSequence`, S1 `scoremodule.cpp:400-462`; S2 `module_finish.rs check_sequence`, retail `0x82df61e8`):

```
if justEnteredWipeout (S2: or isRunningOut): holder.Wipeout(); scale = WipeoutSequencePenalty; worthy=false
else worthy = collector.IsActivitySequenceWorthy(inSeq); scale=1
Sequence.Update(worthy, resetSequence)
if JustFinished:
   RewardAirSequence()
   raw = AirSeqPending + AirSeq + SequenceScore;  points = (scale >= 1) ? raw : raw*scale
   mult = 1
   if isMultiplierActive:
       mult = Momentum.mMultiplier            // OLD multiplier (before this combo's contribution)
       Momentum.EndSequence(points)
       if Momentum.mMultiplier > 1.01: LineTimer.StokeWithPoints(points)
   holder.EndSequence(mult*points, lineActive = isMultiplierActive && LineTimer.points>0)
```

5. **Bank** (`ScoreHolder::EndSequence`, S1 `scoreholder.cpp:333-354`; retail `0x82dee660`):
   - If the line is active: if `lineScore <= 0 && adjusted > 0`, set `mJustStartedLineTimer`; then `lineScore += adjusted`.
   - Clear the sequence and air scores. Set `mBankedSequenceScore = adjusted` and `mFinishedSequenceScore = (int)adjusted`.
   - Copy the trick histograms to the "completed" outputs, then clear them.

   When the line is not active, the banked points never reach the line or session. INF: in free-roam the multiplier is active (S2 `IsScoringMultiplierActive 827accc8` returns true with no challenge), so the line becomes active after the first combo that reaches a tier.

6. **Bail cancel.** The wipeout scale is `scoring2_general.WipeoutSequencePenalty`. If it is < 1, the whole combo is multiplied by it, so it is not necessarily zeroed. Pending flip points (S1), or all current-air points (S2), are lost.
7. **Timeouts.** The combo itself has no timer. Its end is purely activity-based (§4). The *line* has the timer (§6).

---

## 6. Meters: multiplier and line timer

### 6.1 ScoringMeter (base)

**S1**: `toolkit.cpp:22-84`. **S2**: `meters.rs` (retail `82dea250/390/3e8`).

```
Decriment(frac, preventZero): if points>0: prev=points; points -= rate*dt*frac
     if preventZero && points < 1.001 && prev > 1.000001: points = prev; return true (held)
     if points<=0: points=0; justReachedZero=true
Stoke(p): points = min(points+p, MaxPoints)
SecondsRemaining = points / rate
```

Rates and maxima:
- LineTimer: `LineTimerPointsPerSecond`, `LineTimerMaxPoints`.
- Momentum: `MomentumMeterPointsPerSecond`, `MomentumMeterMaxPoints`.
- All four are in scoring2_general.

### 6.2 Decrement fractions per collector (scoring2_states)

| Collector | Line fraction | Momentum fraction |
| --- | --- | --- |
| Air | AirLineCountdown | AirMomentumCountdown |
| Grind | GrindLineCountdown | GrindMomentumCountdown |
| Ground with trickScore > 0 | GroundTrickLineCountdown | GroundTrickMomentumCountdown |
| Ground idle, Other | 1.0 | 1.0 |
| Handplant (S2) | `0xad14550eff3920de` | `0x04a1775cb52a8e4d` |

So while doing tricks the timers drain slower (fraction < 1, INF).

preventZero (line only) = inSequence && (collector != Ground || framesGroundHolds < (int)(MaxSecondsGroundSequenceMaintainsLine*60)). Held ground frames are counted. S1 `scoremodule.cpp:339-348`, S2 `module_dispatch.rs:395-430`.

### 6.3 MomentumMeter and multiplier

**S1**: `toolkit.cpp:93-141`. **S2**: `meters.rs` `end_sequence` (retail `0x82dea488/668`).

```
Reset: points=0, multiplier=1.0
EndSequence(raw):  points = min(points+raw, MomentumMeterMaxPoints)
   tier = 1.0
   if points >= ThirdMultiplierPointThreshold:  tier = ThirdMultiplier
   elif points >= SecondMultiplierPointThreshold: tier = SecondMultiplier
   elif points >= FirstMultiplierPointThreshold:  tier = FirstMultiplier
   if tier > multiplier || raw > MomentumMeterMinSequenceScore: multiplier = tier
EndLine: multiplier = 1.0
```

- Multiplier values: the authored HUD labels are **x1, x1.5, x2, x3** (`EV/multiplier-ring-2026-10-14.md`, TR sprite frames 0/14/29/44). A live S2 run reached 1.5 after a kickflip (`EV/scoring-live-2026-09-30.md`). The likely retail values are First=1.5, Second=2, Third=3 (**INF**; read the vault).
- The multiplier only rises, unless a combo bigger than `MomentumMeterMinSequenceScore` re-evaluates it. Such a combo can lower it if the meter has drained below a threshold.
- The momentum meter drains continuously (§6.2), but the multiplier is only re-evaluated at combo end.
- The multiplier applies to the whole finished combo total (raw air + ground + trick points × wipeout scale). It uses the multiplier from *before* this combo is added.
- Debug override (S2): cvar 1..3 selects multiplier[i-1].

### 6.4 LineTimer and CheckLine

**S1**: `scoremodule.cpp:465-494`. **S2**: `module_finish.rs check_line` (retail `0x82df2b00`).

```
if justEnteredWipeout || lineTimer.justReachedZero [S2: || runningOut || retrievingBoard]:
    mLineTimerFinished=true; lineTimer.Reset(); momentum.multiplier=1.0
    session += line; line = 0; clear LineAccumulator (repeat history)
elif lineTimer.SecondsRemaining <= 0:
    session += line; line = 0; [S1: clear LineAccumulator] [S2: clear only if not in sequence]
```

- The line timer is only stoked (refilled) by combos that finish with momentum multiplier > 1.01. The amount is the raw combo points, capped at LineTimerMaxPoints.
- Line length in seconds = points / LineTimerPointsPerSecond.
- A bail ends the line, resets the multiplier to 1, and clears the repeat history.
- The S2 HUD timer ring: `maxFrames - clamp(seconds*60 - 30, 0, maxFrames)`, with maxFrames=500 (`EV/braking...md:52-55`, retail `GetLineTimeRemaining 0x82605e50`).

---

## 7. Attribute classes and fields

### 7.1 `scoring2_general`

`S1G/scoring2_general.h:25-84`. S1 layout float index → field (verified against code uses). The two graphs occupy 20 floats each.

| idx | Field | Role / use site |
| --- | --- | --- |
| 0-19 | DuplicateTrickPenalty (graph) | repeat penalty vs line count (scoreholder.cpp:103) |
| 20-39 | PointRateScalarVsBaseScore (graph) | continuous-point rate vs BaseScore (scorable.cpp:74-78) |
| 40 | MomentumMeterSecondMultiplier | toolkit.cpp:125 |
| 41 | MaxAirHorizontalDistance | stats (INF) |
| 42 | WipeoutSequencePenalty | scale on bailed combo (scoremodule.cpp:427) |
| 43 | MomentumMeterFirstMultiplier | toolkit.cpp:121 |
| 44 | TapTrickPointScalar | scorable.cpp:173 |
| 45 | MaxAirHeight | stats |
| 46 | MomentumMeterMinSequenceScore | allow-drop (toolkit.cpp:133) |
| 47 | MomentumMeterFirstMultiplierPointThreshold | toolkit.cpp:120 |
| 48 | MinGrindDistance | stats |
| 49 | MinAirHorizontalDistance | stats |
| 50 | MinSideSpeedForSketchyLanding | scoreholder.cpp:303 |
| 51 | MinAirStepHeight | stats |
| 52 | MomentumMeterThirdMultiplier | toolkit.cpp:130 |
| 53 | ManualMinSpeed | groundcollector.cpp:467 |
| 54 | MomentumMeterMaxPoints | |
| 55 | MomentumMeterPointsPerSecond | |
| 56 | MaxGrindDistance | |
| 57 | MinAirHeight | |
| 58 | MinimumBankedPointsForBigTrick (int) | |
| 59 | LineTimerPointsPerSecond | |
| 60 | MaxAirStepHeight | |
| 61 | TweakThreshold | aircollector.cpp:382 |
| 62 | MomentumMeterThirdMultiplierPointThreshold | toolkit.cpp:116 |
| 63 | MomentumMeterSecondMultiplierPointThreshold | toolkit.cpp:118 |
| 64 | LineTimerMaxPoints | |

S2 keyed accesses: the S2 class layout differs, and these are attribute-key hashes.

| Role | Key |
| --- | --- |
| LineTimerPointsPerSecond | `0xfe02a45231f7b06a` |
| LineTimerMaxPoints | `0x57478337accfff18` |
| MomentumMeterPointsPerSecond | `0x88407506dc9780ed` |
| MomentumMeterMaxPoints | `0x28767a5f961c7129` |
| Thresholds [first, second, third] | `0x829887d8c24a5b8a`, `0xfb8408a15c17a9d4`, `0x30aae071a7868771` |
| Multipliers [first, second, third] | `0x4752056364ff91fe`, `0xf4993a13ed7b44c1`, `0xdc0c3853f6c5fc2e` |
| MinSequenceScore (allow-drop) | `0xe36197bfc8ea1cad` |
| TapTrickPointScalar | `0x2577df0fce5251e4` |
| MinSideSpeedForSketchyLanding | `0x6dc5982591f80a4c` |
| WipeoutSequencePenalty | `0xb0b56ff046508506` |
| ManualMinSpeed | `0xacf91a8e58660550` |
| gesture frame count | `0xd588009ec03aa21a` |

Graphs in the S2 layout:
- PointRateScalarVsBaseScore at byte 180 (+16 header).
- DuplicateTrickPenalty at byte 260 (+16 header = x at 276, y at 308; `EV/braking...md:41-43`).
- Big-trick thresholds: 12-byte records at byte 0.

Sources: `S2/attributes.rs:85-100`, `S2/scorable.rs`, `S2/holder.rs`, `S2/module_finish.rs`, `S2/ground.rs:440`. The mapping of key to name is by role (**INF**). Confirm it by hashing the names with EA's attrib key hash.

### 7.2 `scoring2_states`

`S1G/scoring2_states.h` _LayoutStruct. Graph k occupies floats 20k..20k+19, and scalars start at 260.

Graphs:

| k | Graph |
| --- | --- |
| 0 | ManualTimeScore |
| 1 | PoweslideDistScore |
| 2 | AirHorizontalTravel |
| 3 | AirGrabTimeScore |
| 4 | GroundGrabTimeScore |
| 5 | AirPlayerSpin |
| 6 | ManualDistScore |
| 7 | GrindTimeScore |
| 8 | AirHeightToPeak |
| 9 | AirTotalHeightGain |
| 10 | PowerslideTimeScore |
| 11 | GroundGrabDistScore |
| 12 | GrindLengthScore |

Scalars:

| idx | Field |
| --- | --- |
| 260 | AirThresholdFor360PlayerFlips |
| 261 | AirToFakieBonusScale |
| 262 | AirFromStationaryBonusScale |
| 263 | AirPointsPerFlip |
| 264 | GrindMomentumCountdown |
| 265 | AirFromManualBonusScale |
| 266 | AirMomentumCountdown |
| 267 | AirLaunchMinGroundSpeedForNonStationary |
| 268 | AdditionalMinTrickTimeForTappedGrabTransitions |
| 269 | MaxSecondsGroundSequenceMaintainsLine |
| 270 | AirFromGrindBonusScale |
| 271 | GroundTrickLineCountdown |
| 272 | AirThresholdFor180Spins |
| 273 | AirLineCountdown |
| 274 | AirToSketchyLandingPointScale |
| 275 | AirToGrindBonusScale |
| 276 | AirFromSwitchBonusScale |
| 277 | AirToSwitchedBonusScale |
| 278 | GroundTrickMomentumCountdown |
| 279 | AirFromFakieBonusScale |
| 280 | RevertPoints |
| 281 | AirThresholdFor360BoardFlips |
| 282 | GrindLineCountdown |
| 283 | AirToManualBonusScale |

All of these are verified against the use sites cited above.

S2 `scoring2_states` has more graphs (byte offsets): 320/400 (handplant), 800, 880, 960, 1040, 1120, 1200-1440 (gaps). Mapping by role:

| Byte offset | Graph |
| --- | --- |
| 800 | TotalHeightGain |
| 880 | PlayerSpin |
| 960 | HorizontalTravel |
| 1040 | HeightToPeak |
| 1120 | AirGrabTime |
| 1200, 1280, 1360, 1440 | gaps: large, stairs, small, grass (by zip order: grass→1440, stairs→1280, small→1360, large→1200) |

S2 states keys used:

| Key | Role |
| --- | --- |
| `0x25b11e405c140e61` | 180 spin threshold |
| `0x694410fc8d57e794` | points per flip |
| `0x123e054e8895cafe` | from-manual |
| `0x063e61d37475e6ab9` | from-grind |
| `0xab8eacf72b291746` | stationary speed |
| `0x945369ebd1e9a062` | from-stationary |
| `0xee42ba52a1313fdb` | from-switch |
| `0xac54de5c98b5dfad` | from-fakie |
| `0xe2afe1b06292209d` | to-switch |
| `0x05bbaf2e866e083e` | to-fakie |
| `0x77dd0728b4736957` | to-grind |
| `0xb0d7a3876d2d274e` | to-manual |
| `0x62b9c3daa846e240` | to-sketchy |
| `0xc4bdc0cd02c83a58` | tapped grab extra min time |
| `0x1ca631042d292121` | hippy-flip bonus fraction of base |
| `0x0ba6f149f1462eb0` | small gap height |
| `0x44746535286e1613` | large gap height |
| `0xc33e4aa507a2cb4c` | air line countdown |
| `0xbc91e9c84e099f2c` | air momentum countdown |
| `0xb3c69aaf221f34f9` | grind line countdown |
| `0x391821526c05a7f1` | grind momentum countdown |
| `0xbfda1a507e2e55a1` | MaxSecondsGroundSequenceMaintainsLine |
| `0xf813b960d0450300`, `0x4bea9c285a3cda06` | ground/offboard line/momentum countdowns (ground.rs:96,108) |

Sources: `S2/air_*.rs`, `S2/module_finish.rs`, `S2/module_dispatch.rs`. The names are **INF** by role.

### 7.3 `scoring_trick` (one collection per trick)

`S1G/scoring_trick.h` layout:
- TrickName_HAL, TrickDescription_HAL, name, TrickName
- mTrickMetricPoints, mTrickMetricTypes
- TrickButtonInputsGoofy[7], TrickButtonInputs[7]
- **BaseScore** (int), SortingIndex, FakieVariant, ControllerGesture, **MinTrickTime** (float s), SwitchVariant, SubstituteTrickGroup
- ScorableType (category), TrickDifficulty, ScorableID, TrickType
- Non-layout: TrickTutorialIndex, TrickTutorialType

### 7.4 `scoring_general`

`S1G/scoring_general.h`:
- PlayerTwistRecognitionAllowance (short)
- BoardFlipRecognitionAllowance (short)
- PlayerFlipRecognitionAllowance (short)
- LineTimerMaxSeconds, LineTimerSecondsRewarderPerPoint: legacy Score1, keys `0x626722B60D882DA8` and `0x7E90E653CF6C2ACF`

The allowances are used by the trick recogniser, not by Score2 point formulas (INF). S2's `scoring_entities` class is used for vehicle and DMO classification.

### 7.5 Hard-coded constants

| Constant | Use | Source |
| --- | --- | --- |
| 60 Hz | tick conversion | |
| 2 | air reward deferral frames | |
| 5 | air frames for worthiness | |
| 3 | ground frames and wheel count | |
| 0.1 | pump acceleration | |
| 0.65 | wallride deck-up Y | |
| 1.01 | multiplier stoke gate | |
| 1.001 / 1.000001 | prevent-zero hold | |
| 0.0001 | connector trick-score epsilon | |
| 4 | combo ring size | |
| 80° | hippy spin allowance | S2 |
| 30 frames | runout memory | S2 |
| 500 frames, −30 | HUD timer | S2 |
| 2000 ms | context popup lifetime | S2, `S2UI/trick_context.rs` |

---

## 8. Published outputs (PhysOut `Scoring2`) and HUD

**S1** physout fields written in this code (see `S1/../physics/output/data/physout_scoring2.h` for the full struct):

| Category | Fields |
| --- | --- |
| Scores | mSessionScore, mLineScore, mSequenceScore (=Air+Seq+Pending), mTrickScore, mHUDSequenceScore (=SequenceScore+TrickScore), mPreMultipliedHUDSequenceScore (=mult × that), mBankedPointChangeThisFrame, mFinishedSequenceScore, mWipedoutTrickScore |
| Trick events | mTricksBegun/Ended/ConvertedFrom/ConvertedTo (Quicklists, 4 each) |
| Sequence | mCurrentSequence{PatternMatches, TrickCount, StoredTrickCount, ring}, mFinishedSequence{...}, mSequenceBegun, mSequenceCompleted, mInSequence, mLiveCappedSequenceTrickCount |
| Meters | mLineTimerSeconds, mLineTimerPoints, mLineTimerFinished, mJustStartedLineTimer, mMomentumMeterSeconds, mMomentumMeterPoints, mMomentumMeterFinished, mMomentumMeterMultiplier |
| Air | mAirFinished + AirPeriodData, mJustTookOff |
| Grind/ground | mJustFinishedGrind, mFinishedGrindLength, mCurrentGrindLength, mManualLength, mPowerslideLength, mFinishedManualLength, mFinishedPowerslideLength |
| State | mJustWipedOut, mWipeoutInterruptedTrick, mJustReactivatedScoring, mHasBeenReset, mDistanceTravelledThisFrame |

S2 adds:
- tricks_cancelled
- run_out_lost_trick_score, offboard_in_air_lost_trick_score
- is_running_out, is_hippy_jumping/flipping, hippy_jump180_count
- score_thresholds (big trick)
- context data
- tricks/trick_types in current and completed sequence

**HUD pipeline, Skate 2.** **S2**: `S2UI/trick_backend.rs`, `S2UI/trick_display_hud.rs`, `S2/hud_frame.rs`.

1. `PhysOutModule_Hud::Update 0x827c79b8` reads Scoring2 once per sim update.
2. `TricksBackEnd` (`Update 82564a88`, `ClearData 82a735f8`, `SetReadyToScore 82565048`):
   - A begun trick triggers `Start` (SetCurrentTrick). A converted trick replaces the name.
   - The first nonzero spin in the air with no named trick triggers a `Start` that shows a pure spin, e.g. "180".
   - The ended list gives one Success per frame, not one per element. Wipeout gives a `Landed`(fail) event.
   - When the sequence completes without a wipeout: `tricks_in_sequence = finishedTricks - finishedTaps`, `sequence_score = finishedSequenceScore`, `EndSequence`.
   - Displayed sequence score = `mHUDSequenceScore` (pre-multiplier live).
   - Air timer, line timer and sequence timer advance at the sim rate.
3. `TrickDisplayHUD::Update 0x826bda40` (ctor `826c04b0`, `826bd9d8`) sends APT screen states:
   - state 10 UpdateMultiplier when the multiplier changes;
   - state 11 UpdateLineDisplay when the line score changes, or on the frame after linePoints ≥ max;
   - state 7 UpdateTrickScoring when score, total tricks, fakie, nollie or stance (Regular=0) change;
   - 18/19 Show/Hide.

   Float translation is at `0x826b8df0`. The dispatch chain is FrontEndManager::SetScreenState `0x826063c0`, then ScreenManager::CallASFunction `0x82696688`.
4. Frontend order (`FrontEndManager::Update 0x82640130`): AptIntegration (`0x82640220`), then HUDManager2 (`0x82640240`), then TrickDisplayManager (`0x82640294`).
5. Movie: `data/fe/screens.big` → `hud2/trickdisplay2`.
   - The multiplier ring TR sprite frames are x1=0, x1.5=14, x2=29, x3=44, with RGB cbcbcb / 02bf38 / f7ee0d / 202020.
   - Score digits are FF000000. Line label and digits are FFF3C81A.
   - Timeline stops queue until the next APT tick (`_tick 0x82a21c10`, `RunActions 0x82a1c828`).
   - On reset, the multiplier goes to 0, which maps to x1 (`ReactivateScoring 0x827c7230`, `TrickDisplayManager::Reset 0x82607c90`).
6. Context popups: seven slots, at most 3 big-trick + 3 entity, with a 2000 ms lifetime (`AddBigTrick 825650b0`, `UpdateContextTrickLanded 825651d0`, `UpdateContextTimers 8255c438`).
7. Render order: the HUD draws after the scene post-FX at APT level 5 (`AptRenderingIntegration::Render2D 0x82631a98`).

**Trick name string.** The trick name comes from the trick DB (`TrickName`/`TrickName_HAL`) plus stance/fakie/nollie flags. String assembly beyond that is in TricksBackEnd/ActionScript (**UNK**; see `S2UI/trick_display.rs`).

---

## 9. Skate 1 vs Skate 2 differences (Skate 3 likely follows S2)

1. **Scorable IDs.** S1 has 139; S2 has 269. Handplant, offboard/hippy, gap and context IDs were added.
2. **New collectors in S2:** Handplant and Offboard.
3. **Bail.** S2 wipeout zeroes all air points of the current air, where S1 loses only the pending flip. S2 adds runout and offboard loss paths and a `tricks_cancelled` list.
4. **Sketchy landing.** S2 applies `AirToSketchyLandingPointScale`, and the sketchiness test adds an animation-scalar gate.
5. **Air metric scaling.** S2 multiplies the air metrics by the repeat penalty of the first announced air trick (`mostRecentTrickPointScalar`).
6. **Gaps and over-entity bonuses** (vehicles, pedestrians, skaters, DMOs) exist only in S2.
7. **Big-trick thresholds** (15) and context popups exist only in S2.
8. **Attribute access.** S2 reads by attribute key hash, and the class layouts changed. Repeat graph: S2 byte 260, S1 byte 0. Rate graph: S2 byte 180, S1 byte 80.
9. **Histograms.** S2 histograms are signed-byte saturating; in S1 the type is not visible.
10. **CheckLine.** S2 adds runout and board-retrieval resets. On a normal empty timer, the repeat history is kept until the sequence ends.
11. **TimedArcLength.** S2 adds a minimum per-frame distance before distance accrues.
12. **Gestures.** S2 has a gesture tracker (`CheckGestures`; gesture 35, frame-count key).
13. **Unchanged:** the meters and multiplier logic and the combo banking order (`EV/braking...md:57`, "matched").

**Retail Skate 2 addresses** cited by the rewrite:

| Function | Address |
| --- | --- |
| ScoreModule.Update | 82dfcd18 |
| CheckSequence | 82df61e8 |
| RewardAirSequence | 82df2888 |
| CheckLine | 82df2b00 |
| ScoreHolder.EndSequence | 82dee660 |
| CalcPointPenalty | 82dee2e8 |
| MomentumMeter.EndSequence | 82dea488 |
| MomentumMeter (other) | 82dea668 |
| ScoringMeter.Decriment | 82dea250 |
| ScoringMeter (other) | 82dea390, 82dea3e8 |
| CheckForAirSequenceReward | 82dea800 |
| TimedArcLength.Update | 82df2130 |
| Histogram | 82ded098 |
| AirCollector Enter | 82df49d8 |
| AirCollector Exit | 82dfb898 |
| Spin | 82df4e60 |
| Flip | 82df5188 |
| Trajectory | 82df5340 |
| AirTricks | 82df7a90, 7c18, 8f98, 9080 |
| AirGroundData | 82df44d8 |
| AirGapData | 82df45f0 |
| GroundCollector analysis | 82dfbfe8 |
| Ground IsActivitySequenceWorthy | 82df00e0 |
| Ground Exit | 82dfbe08 |
| Ground thresholds | 82df0370, 82df0480 |
| Ground FillPhysOut | 82df0580 |
| Grind | 82df9858, 9600, 9790 |
| Handplant | 82dfad90, 0708, c078, c1f8 |
| Offboard | 82df8400, c250, c308 |
| Collector selection | 82dfc770 |
| Anim smoothing | 82dfc6e8 |
| ManageCurrentCollector | 82dfca20 |
| ResetSequence | 82deb608 |
| IsPumping | 82deb2d8 |
| IsWallRiding | 82df0048 |
| IsLateFlipTrick | 82dee1d8 |
| GetEntityTypeCount | 82de8ae8 |
| Runout | 82de9f80 |
| Gestures | 82dea060 |
| PhysOut.Reset → Scoring2.SetResetValues | 82e2f740 → 82e2a3f8 |
| Freeroam IsScoringMultiplierActive | 827accc8 |
| World producer | 827af468 |
| ChallengeScoringManager ctor | 82da2178 |

HUD addresses are listed in §8.

---

## 10. Open items (UNK)

- The authored vault values for every field above: graph points, multipliers, thresholds, rates, scales. None are in these sources. Read them from the Skate 3 vault (`attribsys` bin) using the class layouts in §7.
- PointGraph clamping behaviour (`util/PointGraph.h`).
- How a trick name string is assembled (stance prefixes, "to" conversions): TricksBackEnd/ActionScript.
- Whether Skate 3 changed the gap, context or object bonuses, added new collectors (e.g. Skate 3 "hall of meat", object tricks), or re-tuned the multiplier tiers.
- The physout `mGrindScorableID` filtering and `GetScorableIDConsumed` table (conversion pairs): these live in trickdatabase/publictypes and were not traced here.
