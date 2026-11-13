# 11 — Prioritised root-cause report

Question: *why do Community Edition follow-mission skaters look broken, unnatural or clunky compared with retail?* (Q12, Q15, Q16.) No visual retail capture exists
(`12`), so "look" claims are tied to mechanisms; each mechanism is graded by how directly the evidence shows it exists and how large its visual effect is expected to be.
Physics is **not** the default suspect: the leader has no physics; the player's physics is out of scope and unchanged.

## 1. Ranked root causes

### RC-1 — The NPC is a kinematic replay, not an intent-driven skater (D-01, D-02) — VERIFIED
Retail: `PathController` → intents → ActionGraph/MotionGraph → physics packet (F-R01..F-R05). CE: `sample_path` position/orientation + `Move` enum with literal clip names (F-C01/C02).
Everything below is a symptom or a consequence. This is the single dominant cause; it is an **architecture gap**, not a bug in one function.

### RC-2 — No locomotion graph evaluation: fixed riding pose, push/turn/brake/landing not graph-driven (D-03, D-04, D-05, D-08, D-10) — VERIFIED (mechanism) / HIGH (visual weight)
The riding state in retail is a blend tree reacting to speed, turn, crouch and lean; CE plays one looped idle-ride clip from a random phase and crossfades by a fixed 0.15 s (some 0 s cuts).
Fast, constantly turning leaders (median 8 m/s, p90 turn rate 70–146 °/s, `03` F-R14) therefore read as a stiff statue sliding on rails.

### RC-3 — Orientation comes from two inconsistent recordings (D-12, D-26) — VERIFIED (data) / HIGH (consequence)
`03` F-R15: the recorded board↔skater relation varies from 0° to 180° between files/groups. The leader rule (body = skater quaternion, board = recorded board × a rest taken once while "regular") cannot be right across
files and stances; switch/fakie (7–56 % of nodes) is not mirrored. Expected symptoms: body facing the wrong way relative to the board for stretches, board "walking" under the feet, abrupt changes at the 0x01 flag edges.
Competing explanation: stance/mirroring only (no orientation conflict) — distinguished by T-08.

### RC-4 — Rubber banding is time scaling, so speed changes are not "pushed" and clips desynchronise (D-06, D-24, D-21) — VERIFIED
The retail scalar `s` and window are reproduced exactly, but retail applies it to the *desired speed* so the skater pushes/brakes through physics and the graph (push cadence, brake pose, deceleration). CE slows the whole timeline
(0.875× whenever the follower is ≥15 m behind: observed in `run.log`) while clip rate stays 1×: ride/push/air clip phase no longer matches line progress, and the leader looks slowed rather than coasting/braking.
Whether the unexplained term `0.3·X` matters is U-03.

### RC-5 — Clip root motion is computed then discarded; feet-versus-ground travel is not reconciled (D-07) — VERIFIED (mechanism) / HIGH
Visible mostly during push strokes (planted foot while the root moves at recorded speed) and in the pop window. Magnitude needs T-03.

### RC-6 — Trick/special states bypass the graph (D-09, D-11, D-25) — VERIFIED
Name-derived clips (INFERRED), air half rate-fitted to 0.5..3×, neutral upright grab/grind leaves, no look-ahead anticipation. Affects 24–69 trick nodes per route; visually conspicuous but local.

### RC-7 — No contact/IK/ground handling for NPCs (D-17) — VERIFIED (absence)
Retail NPCs share the player's physical skeleton (F-R05). CE feet are only as good as the clip + board bone; the leader's board is driven by a separate recorded quaternion.

### RC-8 — Off-board, bail, start-state and cadence details (D-13, D-14, D-18, D-19) — VERIFIED (absence) / UNKNOWN (retail behaviour for bail/start)

### Not causes (refuted)
* **H-INTERP** (piecewise-linear position interpolation causes roughness): `interp_error.py` → linear-vs-Hermite midpoint error p90 0.07–0.09 m, >0.2 m in 0.6–1.9 % of spans. Position interpolation is at most a minor contributor.
* **H-FPS** (position depends on frame rate): `a.seconds += dt·rate` with `dt = Δticks × timestep` (F-C10) → no. Stepping to 60 Hz without sub-tick interpolation is a separate presentation issue (D-19).
* **H-DECODE** (wrong clip decoding for NPCs): the same sampler as the player; no evidence of a defect (not independently re-verified here, U-11).

## 2. Competing explanations and discriminating tests

| Competing explanations | Distinguishing experiment (see `12`) | Expected if A | Expected if B |
|---|---|---|---|
| A: orientation conflict (RC-3) vs B: only missing mirroring | T-08: per-node angle between rendered body forward and board forward vs retail recorded values, on flag edges | spikes at 0x01 edges and in univ_02 | steady offset equal to 180° only on flagged nodes |
| A: foot slide from root-motion mismatch (RC-5) vs B: from missing IK (RC-7) | T-03: measure foot world velocity vs ground during push (stance foot contact windows) with and without root-motion-matched playback rate | slide ∝ (clip travel speed − line speed) | slide persists when speeds matched |
| A: "slow-motion" look from time scaling (RC-4) vs B: from missing brake/decel states (RC-2) | T-06: leader with rubber band forced 0.875 vs a synthetic speed intent producing the same slow-down, compare pose phase/push cadence | clip phase drift with time-scale | no drift; posture differs only by missing brake/coast |
| A: pop timing late (RC-6) vs B: pop clip mismatch | T-07: compare root-height trajectory from clip vs line during the pop window (frame offset between clip apex and recorded apex) | apex lag ≈ look-ahead length | apex aligned, amplitude differs |
| A: stepping at 60 Hz visible (D-19) vs B: not noticeable | T-10: render at 144 fps with/without NPC sub-tick interpolation; per-frame position delta jitter | alternating 0/1-tick deltas | no difference |

## 3. What to correct first (Q16)
1. **R0 (no behaviour change):** extract the retail numbers that gate the design (stategraph transitions, blend spaces, remaining `ai_skater` fields, clip inventory) and resolve U-03/U-07 — cheap, derived from the user's own files.
2. **R1 + R2:** an *intent producer* that converts the recorded line (+ rubber band `s`) into the same intents/observations the player graph consumes, and a second `SkaterAnimation` per NPC driven by them; position/orientation of the root stays line-driven.
   This one architectural step removes RC-2, most of RC-3/RC-4 and part of RC-6 with the smallest footprint and **without touching physics, pathfinding or timing**.
3. R3/R4 (root-motion/cadence sync and board/ground contact), R5 (tricks, off-board), R7 (cadence/interpolation), and only if validation still shows gaps R6 (physical NPC body).
