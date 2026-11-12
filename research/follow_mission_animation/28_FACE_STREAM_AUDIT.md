# 28 — FACE blend-pose stream audit (data facts from the stock banks, console probe `SMOKE_STREAMS=1 skate3_npc_graph_smoke`, no game run)

2026-11-09. Complements doc 22 sec. 8 (`DispatchHandsFaceAnim 82593318`) and `research/HAND_ANIMATION.md`.

## 1. What the stock data contains
* `OnBoard.abin`: 2672 clips, **2632 of them carry a FACE blend-pose stream** (3322 of 3324 body clips carry streams overall: LEFTHAND / RIGHTHAND / FACE), **10 634 FACE keys**, 1996 clips with at least one non-zero FACE pose. Pose ids used: 0 (neutral, 5548 keys), 1 (1687), 2 (498), 3 (272), 4 (357), then a long tail up to ~100. So retail skaters do change expression during riding, pushing, tricks and landings (blinks, mouth shapes, brows).
* `SkaterFacePres.abin` (114 KB): **49-bone face hierarchy** (`FACE` root, `OFFSET_JAW`, `JAW`, `OFFSET_CHIN`, `CHIN`, `OFFSET_LOWERLIP`..., `LEFT/RIGHT EYE`, `INNEREYEBROW`, `OUTEREYEBROW`, `UP/LOWEYELID`, `CHEEK`, `CREASE`, `NOSE`, `MOUTH`, `UPPERLIP`, `TONGUE`, `TONGUETIP`, the `OFFSET_*` rest-offset bones) plus **102 pose records** (6 parts each) = the expression poses the FACE keys index. `SkaterFaceSimPres.abin` (2.8 KB): the 31-bone simulation subset (`JAW`, `OFFSET_CHIN`, `CHIN`, `TONGUE`, lips, cheeks, creases, eyes, brows, lids, mouth, nose, tongue tip, upper lip) with 2 poses: **these 31 names are the "31 facial joints" of Reda's S3SKTR06 skin that have no OnBoard bones** (FTL_LEADER audit); the `FACE` root and the `OFFSET_*` bones belong to the presentation hierarchy.
* The FACE stream is evaluated per clip by `Clip::EvalBlendPose 82D26010` (HAND_ANIMATION.md: keys are fractions of the clip length in 1/8191 steps; weight = `1 - (L t_k - t) / (L t_k - L t_(k-1))` between pose k-1 and pose k; slots not written get pose 0) and then through the face playback data (`SkaterAnim::GetFacePlaybackDataName 82590238`, a per-character name) into `SkaterFacePres` poses -> bone locals of the face hierarchy.

## 2. What CE does and what that explains
* CE evaluates no FACE stream for the leader: the 31 joints get the Head's palette (`Binding::face_follow_head`, plus the L-26 geometric extension), i.e. a frozen neutral face rigidly glued to the head. There is no blink, no mouth movement, and any joint whose placement depends on the face-pose root (not the head) stays at its bind placement.
* The repo already has the hand-stream evaluation (player path); the face needs the same stream evaluation plus the `SkaterFacePres` pose bank and the face-hierarchy FK; the output feeds the skin palette of the 31 Reda joints (the player's `render_joint_bone` path ignores them the same way: "The face stream is evaluated (it shares the buffer) but not rendered", HAND_ANIMATION.md).

## 3. Implementation path (audit-only, NOT done)
1. Per frame: take the current graph clip's FACE stream (graph/playback `BlendPoseBuffer`, same as hands) -> weighted pose ids.
2. Evaluate the weighted `SkaterFacePres` poses into the 49-bone locals, FK on the face hierarchy (root = `FACE`, placed in head space).
3. Bind: skin joints named as the 31 Sim bones take `headGlobal * faceLocalChain * inverseBind`; stop using `face_follow_head` for those.
4. Check the placement of the `FACE` root pose against `Head` (the "eyes behind the head" report points at this placement; the pose bank decides).

## 3b. Open questions
* Which face pose (`SkaterFacePres` pose index) 0 means for the root (neutral placement), and whether pose 0 reproduces the bind pose exactly (then the rigid attach is exact for neutral frames).
* Whether retail AI actors run this path at all outside the LOD gate (doc 22 sec. 8: levels < 3 for AI skaters).
