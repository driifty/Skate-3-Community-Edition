# Physics return checkpoint — 2026-10-26

Physics work is deliberately set aside while the user investigates renderer
shader math. Preserve the current working simulation and smooth Low camera.
Repository baseline: main,6a19cb1 (Claude's character/tone shading commit).
Working tree was clean when this renderer task started. Earlier handoff labels
"Uncommitted" are stale: Claude's steps14–18 are committed through this baseline.

## Current physics and animation

- Seven board +26skater bodies share the existing contact/joint/drive solve.
  Normal board/skater collision groups exclude own-board contacts; don't force
  a new feet/deck constraint. See SKATER_SOLVE.md and SKATER_JOINTS.md.
- Step7 physical COM is connected: skater_record.hpp/.cpp ports82585CB0,
  82BEBD28,82BEC1E8 and82BD9FB0. SkaterAssembly::observe runs after the shared
  solve; the viewer pop reads physical processed+592 instead of animation COM.
  Check82BEBEA8 history coverage explicitly when extending this path.
- The rendered skater is skinned, with S3SKTR04 private asset support. S3POSE03
  carries24mapped parts per sample; ride,crouch,anticipation,ollie and landing
  clips feed real bone drives and target bodies. VIEW_SKATER.cmd is the entry.
- Playback sequencing and the deck-locked carrier are still HOST. Crouch input,
  grace,clip transitions and takeoff timing do not establish native behavior.
  Reported max-flick apex1.06m includes0.27m during takeoff target movement;
  do not tune pop constants to hide the incomplete carrier/graph.
- VBR decoder was checked by executing TU3 listings: Rust-policy47,391,120
  words/1,053,136frames match. Reference VMX has468,151rounding differences.
  See ANIMATION_DECODER.md. RIG_TPOSE scale is original decoded data, not a
  decoder bug; the5.74mm initial anchor discrepancy still needs its producer.
- Low camera defaults behind deck+Z. Presentation interpolation is a separate
  HOST display buffer; model,rig,arrow and camera must use the same phase.
  Do not alter authoritative physics to solve display problems.

## Resume in this order

1. Execute/check frame interpolation82D1DE08 under tools/listing_interpreter
   against unchanged Rust pose_sample; preserve operation/selection order.
2. Recover SkeletonRootFrames82BE0318 and replace the deck-locked carrier with
   native inputs. Keep unknown runtime state explicit. Compare stationary and
   rolling ollies, physical COM and horizontal momentum through takeoff.
3. Native animation graph/crossfades and crouch/anticipation input ownership.
4. IK,then collision feedback and remaining gameplay coupling. Recover the
   initialization-pose producer rather than adding guessed anchor offsets.

## Evidence and limits

Claude reported core39/39 and viewer43/43; these have not been rerun at the
start of this renderer task. Native/binary details are private. References are
read-only; IDA9.5 is available for independent cross-checks, ReXGlue VMX128 is
the primary listing decoder. Older drive projection arithmetic gap,hat/mass
frame/root alias omissions and live Easy self-culling input remain open.
Base media1488D4E4 vs TU5C087C2C/signature warning persists; no hardware parity.
