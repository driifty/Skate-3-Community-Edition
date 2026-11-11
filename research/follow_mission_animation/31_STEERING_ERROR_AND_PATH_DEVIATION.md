# 31 — `CalculatePathDeviation 8246AA00`: how the steering error is computed (static audit, no game run)

2026-11-09. Listing: `research/private/follow_mission_animation/ai_all.txt`. RECOVERED structure, constants decoded from the mapped image.

## 1. Inputs and output
* The steering error `this+824` (consumed by `TurnOnGround` = `-sign * min(1, |err| / 18 deg)`, the 40-degree push / brake gates, the 45-degree anticipation gate and the slide-start side; docs 22-26) is the SIGNED ANGLE (`82xx 824536C8`, the vector-angle helper) between the actor's EFFECTIVE DECK forward (`Actor::GetEffectiveDeckTransform 82592A00` row +16 region: the deck axis; negated when the push-direction stance test fails, same `GetPushDirection 82468FC0` result) and the vector from the actor to a TARGET point (path-relative position, `AI::GetActorsPathRelativePosition 82467FC8`).
* It is NOT the angle between the velocity and the look-ahead (what CE computes: `atan2(look-ahead) - atan2(velocity)` in `graph_locomotion`): retail uses the deck's facing; a skater whose deck points away from its velocity (powerslide, revert, fakie) produces a large error and steers the deck back; CE's velocity-based error stays small there.

## 2. The target point
`this+304` (a vec4 = the predicted / look-ahead path point) is the default target. If the controller flag `+920` (slide-start flag, doc 26) is set AND `dot(deck forward, ?) < 0`, the point is mirrored through the origin (the `vxor` sign flip at `8246AAA4..AAB4`).
Path-width correction: `+944 = (+932 set) && (|+868| < 0.6)` ("on the path"); `+945 = !(+933) && state != 9 && !(+944) && (+828 > 0.4)` ("off the path, correct it"). When `+945`: the target is blended toward the path CENTRE LINE point (`this+144` vec): if the path-width ratio `+828 > 3.0` the target IS the centre-line point; otherwise `target = predicted + (centre - predicted) * ((+828 - 0.4) * 0.3846 [= 1/2.6])`, i.e. a linear pull that grows from 0 at ratio 0.4 to 1 at ratio 3.0. Then the vector to the target is projected onto the deck's plane (removing the component along deck up, `v - up * (v . up)`) and its length tested against 1e-5 (degenerate -> no error).
So a retail leader that has drifted laterally (ratio > 0.4 of the path width) steers back toward the recorded centre line; CE never drifts (kinematic replay) and has no equivalent.

## 3. Consequences / gaps
| id | gap |
|---|---|
| E-01 | CE's steering error is velocity-based; retail's is deck-forward-based (powerslides / reverts / fakie read differently) |
| E-02 | no path-width ratio `+828` (lateral offset / width) and no centre-line pull (needs a physical or dynamic leader, F-01) |
| E-03 | the target point is the controller's predicted node, CE uses a fixed 15-frame look-ahead |
