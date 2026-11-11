# 27 — Retail path following (position based) and obstacle avoidance inventory (static audit, no game run)

2026-11-09, audit-first. Listings: `research/private/follow_mission_animation/ai_all.txt` (82468000-82472000, git-ignored). RECOVERED unless marked.

## 1. `UpdateVelocity 8246BCF8` — what "speed" is
* `this+96` = previous path-relative position, `this+112` = velocity. First frame (previous position unusable): velocity from the actor's virtual +24. Otherwise `velocity = (AI::GetActorsPathRelativePosition 82467FC8(actor) - previous) * (1/dt constant at 82xx-4600)` (a finite difference of the ACTOR's position).
* `this+808 = |velocity|` (the speed used by every push / brake / rubber-band rule).
* `this+128` = the deck forward axis: from the actor's physics component (+44 virtual +20, field +20) when the byte `+925` is set, else row +32 of `Actor::GetEffectiveDeckTransform 82592A00` (the effective deck: X / Z negated while `board_flipped`).
* **Signed speed:** when the speed is above an epsilon, `dot(deck forward, velocity) < 0` -> `this+808 = -speed`. So retail's speed is negative while the skater rolls backwards along the effective deck. Combined with `GeneratePushIntents` (no push when `velocity . pushDir < 0`, doc 22 sec. 10), a fakie skater never pushes. CE's `v` in `graph_locomotion` is the unsigned line speed.

## 2. The retail follower is POSITION based, not a time replay
`UpdateNodes 8246D560` calls `AdvanceAndBranch 8246D3C0` (nearest node from the actor's path-relative position: `Path::GetNearestNodeIndex 82455BB0`, `FindNewPath`, `CheckForBranch 8246BEE0`), `UpdateApproximatedNode 8246C930` (`Path::GetApproximatedNodeIndex 824563D8`: node index + fraction from the projection of the physical position onto the recorded line, `Path::GetFutureNodeIndex 82456628`, `GetNodeFrameDifferenceUnordered 824568E0`, `Path::SetInterpolatedNode 82459D08` -> the interpolated node `+652` / `+656`), `AttemptToJoinPath 8246E2B8`, `UpdatePredictedNode 8246E3B8` (look-ahead node), then the obstacle block (sec. 3), then `CheckForImpendingTrick` / `CheckForImpendingOffBoard`. The cursor therefore follows WHERE the physical skater is; the speed the skater actually achieves (desired * rubber band, push / brake, friction, slopes) decides how fast the cursor advances. CE replays the line by TIME (`a.seconds += dt * leader_rate_`), so CE's leader is always exactly on the recording, while retail is on the recording only as closely as its controller + physics manage (path deviation `CalculatePathDeviation`, `BlendToPath 8246DB50`).

## 3. Obstacle avoidance (inventory, not decoded)
Called from `UpdateNodes` (`8246D82C..8246D940`) in this order: `ObstacleAvoider::AddSkaterObstacles 82464968`, `AddPedestrianObstacles 82463C08`, `AddVehicleObstacles 82464000`, `AddDynamicObstacles 82464448`, `CalculateSpeedAdjust 82464FA8`, `CalculateSkitching 824650A0` (grabbing a car), `CalculateSafePosition 82465198`, `PickAvoidanceStrategy 82465578` (+ `PickOptimumAvoidanceWidth 82465280`), `AdjustDesiredDestinationNode 82464E30` (moves the destination node sideways by the chosen avoidance width, using `CalculatePathWidthRatio 8246CCC8`). The per-obstacle classes: `AI::Obstacle` (`CalculatePathObstruction 824629A8`, `TestIfApproaching 82462D00`, `TestIfSkitchable 82462ED0`, `CalculateMinMaxAvoidanceSpeeds 82463200`), `ProxyObstacle`. Result: the AI can slow down (speed adjust), swerve within the path width, or skitch. CE has none of this (D-14 / missing feature "obstacle avoidance").
Open: the data (path width per node, obstacle radii) and how the avoidance moves the target node; whether FTL leaders enable it (U-05: `AIController` ctor flags).

## 4. Symbol facts confirmed
`82453A58` is `Node::GetEffectiveBoardOrientationAsMatrix`, `82453AD0` is `Node::GetMatrix`, `82453970` `GetBoardOrientationAsMatrix`, `82453B70` `GetSkaterOrientationAsMatrix`, `82454B28 CalculateSkaterOrientationAsQuaternion`, `824548A0 CalculateBoardOrientationAsQuaternion`: the node stores both a board and a skater orientation; `GetMatrix` picks the effective board one (doc 22 sec. 1).

## 5. Gaps
| id | gap |
|---|---|
| F-01 | time-based replay vs position-based following (the physical skater can lag / lead the line; rubber band and obstacles work through the desired speed) |
| F-02 | signed speed (negative while moving backwards along the effective deck) not modelled |
| F-03 | no obstacle avoidance (skaters, pedestrians, vehicles, dynamic obstacles), no skitching |
| F-04 | no `BlendToPath` / join / unstick / `CalculatePathDeviation` |
| F-05 | no `PredictedNode` look-ahead (CE uses fixed 15-frame / 30-frame look-aheads for turn and push) |
