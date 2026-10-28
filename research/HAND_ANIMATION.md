# Skater hands (TU3 finger animation)

Status 2026-10-28 (Claude, branch `codex/hand-curl-wip`). Game: Skate 3 Xbox 360
TU3 (the base-XEX / TU3 identity warning in PROJECT_MEMORY.md still applies).
Sources: the TU3 listing (`text.asm`, ReXGlue decoder), a private copy of the
partial-symbol IDA database (`research/private/hand-research/ida-claude/`, dumps in
`research/private/hand-research/claude/r1..r12`), the owned stock banks under
`<install>/assets/private/stock/data/anim`. Codex's first pass (the bank loads,
the RX2 skin restoration and the 17-bone hierarchies) is in
`docs/rendering/HAND_ANIMATION_WIP_2026-10-28.md`; this file supersedes its
"selector stream not recovered" open item.

Implementation: `animation/playback/{include/skate3/anim,src}/blend_pose.*`
(buffer, node writers, stream interpreter), `animation/host/.../hand_animation.*`
(bank load, fixed-SQT registration, per-tick dispatch),
`animation/data/src/abin.cpp` (clip streams), `animation_frames.cpp` (RAW
rotations), `tools/deck_viewer/graph_skater.cpp` / `main.cpp` (`==== hands ====`).

## Data (RECOVERED)

- `data/anim/SkaterLeftHand.abin`, `SkaterRightHand.abin` (simulation) and
  `SkaterLeftHandPres.abin`, `SkaterRightHandPres.abin` (presentation). One
  17-bone hierarchy per hand: `{LEFT,RIGHT}HAND{THUMB,INDEX,MIDDLE}{1,2,3}`,
  `{LEFT,RIGHT}INHAND{RING,PINKY}` + `...HAND{RING,PINKY}{1,2,3}`; the roots
  (THUMB1, INDEX1, MIDDLE1, INHANDRING, INHANDPINKY) have parent -1 and hang off
  the body's LeftHand / RightHand bone. No trajectory bone.
- Simulation banks: clip `POSES` (62 frames, 60 fps, codec RAW "RD") and pose
  `RIG_TPOSE` (RAW). Presentation banks: `RIG_TPOSE` only (left VBR, right RAW).
- POSES are deltas on RIG_TPOSE: rotations of a few to ~100 degrees per bone
  (frame 0 a relaxed hand, 32 / 57 / 58 fists), translations zero on the right
  hand and at most 3.5 mm on the left.
- Body clips (OnBoard / OffBoard): clip flags bits 13..17 count blend-pose
  streams; word +48 of the clip payload is the payload-relative offset of a table
  of payload-relative stream offsets; a stream is two FastString36 names (stream,
  mirror partner: LEFTHAND/RIGHTHAND, RIGHTHAND/LEFTHAND, FACE/FACE), a key count
  at +48 and 4-byte keys at +52: int16 time in 1/8191 of the clip length (keys
  may start before the clip, down to -8191) and uint16 pose id
  (Clip::EvalBlendPose 82D26010..60C4). 3,322 of the 3,324 stock clips carry
  streams; hand pose ids stop at 58.
- RAW part layout (RECOVERED fields, INFERRED order): compression header masks
  (words 0/1 scale, 2/3 rotation, 4/5 translation, one bit per channel), frame
  size u16 at +24, compressed-translation byte +27, compressed-quaternion byte
  +28; per frame, per channel: rotation then translation. The order is
  inferred from the stock records (only this interleaving gives finite
  bone-length translations; the left POSES frame is 17 x 4 + 12 x 12 = 212
  bytes). No stock RAW record uses scale channels or compressed translations;
  the decoder refuses both.
- Compressed rotation word (RawDiscretize::QuatDecompress 8258AD20, helper
  8258A858; the in-game extractor Andale::Vector_ExtractPackedN 82D1E658 unpacks
  the same 11/10/11-bit fields with the same 2047 / 1023 scales):
  r = bits 0..10 / 2047, phi = bits 11..20 x pi/1023 - pi/2, theta = bits
  21..31 x 2pi/2047 - pi; q = (r cos(theta) cos(phi), r sin(theta) cos(phi),
  r sin(phi), sqrt(1 - r^2)). Check (`anim_data_hands`): the simulation
  RIG_TPOSE decoded this way equals the presentation RIG_TPOSE through the
  verified VBR decoder within 0.006 rad (quantisation) and 0.17 mm. Codex's
  first decoder (radius from the middle field, angles from the outer fields)
  was wrong and is replaced.

## Load (RECOVERED)

Simulation::InitAnimation 82858810 (left 82858C..8E9C, right 8285931C..9434):
one deferred ACS per hand (NewACS 82858DBC / 8285931C, ACSParams word 13 = 1,
see ANIMATION_GRAPH.md), PlaybackData `SkaterLeftHand` / `SkaterRightHand`, the
clip `Poses`; for k = 0..61: 825902C0 moves the clip clock to k/61 of its length
(previous time = current first), Clip::Eval 82D25B00 fetches with fetch mode 0
(the registration's tAnimationEvalParams BlendFrames word is 0; Fetch 828CAA00
sets the blend-frames bit only for mode 1), BatchFetch 82D20788 takes the
nearest frame (truncation offset 0.5), ExtractData, and the SQTs become fixed
SQT k (RegisterFixedSQT layout, ids in order). `anim_hand_animation_stock`
checks that the deferred time quantisation still lands on frame k for all 62.
Actor::Actor 825912B4..9304 sets SkaterAnim +0x3B04 / +0x3B08 (the clip
argument of SetUpBlendPoseStream) to 0, so pose ids go through SetSQTById
828C8D10.

## Per frame (RECOVERED)

SkaterManager::UpdateAnimation3 82596DB8 (after the body's evaluation) calls
Sk8::Actor::DispatchHandsFaceAnim 82593318 (dt, lod):

1. Reset the BlendPoseBuffer at Actor+0x758 (825933A0..33D8): no streams,
   mirror flag clear, every stream's last index -1.
2. SkaterAnim vtable +0x8C = Animatable::EvalBlendPose 82D18EB0 (the symbol
   names put SkaterAnim's vtable 8 bytes late; the real table starts at
   8231E050): the root animation's vtable +0x10 slot. Node writers:
   - Clip 82D26010: per authored stream, CreateStream 82D167F8 (stream + mirror
     partner, three streams at most); the first key with
     length x (key x 1/8191) >= time (GetTime 827B8B90 = the clamped clip time,
     GetLength 8282A310): key 0 pushes its pose; otherwise pose(k-1), pose(k),
     weight 1 - (L t_k - t) / (L t_k - L t_(k-1)) and PushBlendCommand(2).
     Stream slots 0..2 the clip did not write get pose 0 (82D26390..).
   - PhaseBlend 82D24F38: t = (clamp(w, 0.3, 0.7) - 0.3) x 2.5000002; the
     end-shaped gate (the same shaping as Eval 82D24D80) >= 1: right child only;
     else left, and when w > 0 the right child plus 82D21E28(t).
   - BlendSpace 82D23FB8: the current simplex' clips, one weight word per child
     on all three streams (82D16B28), PushBlendCommand(j, d+1) for j = 0..2.
   - TransitionBlend 82B96300: GetBlend 82B963D8 >= 1: target only; else source,
     and when > 0 the target plus 82D21E28(blend). ChannelBlend 82D26928: base,
     then when the coefficient (+20, the Eval coefficient) > 0 the channel plus
     82D21E28(coefficient). Sequence 82B95D40: the child its Eval selects.
     Selector / selection space 82D1AB08 / 82D1AEA0: the current child. AddSQT
     82533738: the motion operand. Mirror 825475C0: the child, then the buffer's
     mirror flag (+0x48). Pose / SetSQT: nothing (blr).
   - 82D21E28: on every created stream holding a word, a weight word and
     PushBlendCommand(2). Weight words: tag 1, fctidz(w x 1048575) in the low bits.
   - PushBlendCommand 82D16C58: when the `keys` words ending `keys` words before
     the top are the same pose word, drop 2 (two keys) or 2 keys - 1 words
     (TU3's own window, ported as is); else push tag 2 with keys << 20.
3. For the local player (LOD 0) both hands: SetUpBlendPoseStream 82592C90
   (buffer, `SkaterLeftHand` / `SkaterRightHand`, clip 0, `LeftHand` /
   `RightHand`, SkaterAnim +0x3A7C / +0x3A84, 10000, true): GetStreamIndex
   82D21F08 (the mirror partner while the flag is set); per word: pose ->
   SetSQTById (an id beyond the registered SQTs latches the ACS error and
   ExtractData is skipped: the previous SQTs stay), weight -> (w & 0xFFFFF) x
   9.536752e-7 into a ten-entry array, blend -> Blend(w) when one weight and at
   least two poses are pending, NBlend(weights, n) when n > 1 weights; stop when
   more than 10000 poses were read and fewer than two remain. Then FetchPose
   `rig_TPose` and, when any pose was pushed, AddSQT(channel from the first
   operand) on top; ExtractData to the hand's SQT buffer.

Downstream: ISubmittableSkater 82590A50 / 82590A78 return the two SQT buffers;
SkaterPresentation::WriteData 827897B0 -> 8278A4E0 sends each hand's rotations
only (827876D8 packs x, y, z as int16 with w >= 0), sized by
SkaterPresentation::InitOffsets 82789E18 from the presentation banks.

## Viewer port and provenance

- RECOVERED: everything in the two sections above.
- INFERRED: the RAW per-channel order (data, above); a blend whose operands are
  missing fails the command set like an unregistered id (stock data never does
  this); the local player runs at LOD 0 (no other pose limit, both hands every
  frame); TU3's channel list maps onto MotionChannels as nested ChannelBlends
  (the C++ body evaluation already does this and is verified against TU3).
- HOST arithmetic: the RAW rotation decode uses std::sin / std::cos / std::sqrt
  for XMVectorSin 824531C8 / XMVectorCos 82473930 / vrsqrtefp (+ two Newton
  steps); 82D1E658's vectorised arithmetic is not ported (last-bit differences
  only). Two-key Blend weights take the deferred 13-bit quantisation, NBlend
  weights stay float, as on the body ACS.
- HOST presentation: the viewer composes each finger's SQTtoLocal (rotation and
  translation of the simulation result) under the body hand bone's evaluated
  global, in the frame tick (no previous/current tick interpolation, like the
  body's unmapped bones). TU3's presentation receives only the quantised
  rotations and takes the bone offsets from its presentation banks; the two
  RIG_TPOSE sets agree within 0.17 mm (above). The face stream is evaluated
  (it shares the buffer) but not rendered.
- The skin: S3SKTR06 (Codex) carries the RX2 joints, weights and inverse binds;
  every joint is skinned with its RX2 inverse bind, as the model's own skin is.
  The RX2 binds sit within 2 cm / ~1 deg of the stock RIG_TPOSE (feet worst),
  fingers within 1.2 cm, hands consistently (`--hands-trace` prints each joint).

## Checks

`anim_blend_pose_units` (synthetic buffer, writers, interpreter),
`anim_data_hands` (bank shapes, RAW decode vs VBR, streams of all 3,324 clips),
`anim_hand_animation_stock` (fixed-SQT frames, a stock clip's program, mirror,
non-trivial finger rotation). Viewer runs and captures: tools/deck_viewer/README.md
("Hands").
