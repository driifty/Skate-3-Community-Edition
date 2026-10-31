# Skate 3 fingers, hand poses and character-creator presentation


**Implementation correction:** the subsequent audit found the native CAS manager's actual `cac_edit_male/female` banks. They contain the authored board grip and usable board track. The viewer-bank attachment conclusions below are historical and superseded by [Create-a-Character poses and finger animation](CREATE_A_CHARACTER_POSES_AND_FINGER_ANIMATION.md). Gameplay selector and packed-quaternion findings remain applicable.

Research checkpoint: 2026-10-29. Target: Xbox 360 Skate 3 TU3. Research only; no runtime hand implementation changed in this checkpoint.

## Findings that should guide implementation

1. **Gameplay uses compact whole-hand pose selectors embedded in the body animation banks.** They are separate from body joint tracks, but are still inside the ABIN clips. The selectors are not a byte per finger angle: an authored key is a signed 16-bit time plus a 16-bit pose ID. Runtime blend commands pack IDs and coefficients into 32-bit words.
2. **The character creator uses another path.** Modern `CAS_STAND` and `MARQUEE_STAND` clips contain animated finger joints directly. Their hand-selector streams are empty. Replacing these fingers with a guessed gameplay grip would discard authored animation.
3. **The existing reference RAW quaternion decoder is wrong for the packed hand-library data.** An independently checked alternative reduces bind-pose disagreement from up to about 159 degrees to below 0.24 degrees. Existing hand-library bakes made with the old decoder require redecoding before their shapes can be trusted.
4. **Skin weights and board placement are independent problems.** A mesh whose finger influences were folded onto the wrist cannot articulate fingers. Correct finger animation also cannot fix the host's manually positioned board.

This resolves the central “controlled by bytes” claim: it describes the compact gameplay pose-selection layer loosely, but is false as a universal explanation, especially for the character creator.

## Evidence policy and provenance

RECOVERED means supported by owned Skate 3 data or matched native scalar instructions. INFERRED means a conclusion from those observations. PROVISIONAL means a candidate requiring more native or visual verification. No claim here establishes Xbox hardware or bit-exact numeric parity.

Local inputs:

- Owned banks: `private/stock/data/anim/` (also available in the original data folder).
- Partial symbols: `G:/Skate 3 recomp/s3 partial debug symbols/sk83_tu3.i64`; extracted function/type/name indexes in `private/symbol-research/`.
- Compared images: `private/menu/tu3-mapped.bin` and `private/symbol-research/symbols-tu3-mapped.bin`.
- Read-only Skate 3 Python tools: `G:/Skate 3 recomp/skate 3 recomp/tools/vendor/skate3_anim/`.
- Read-only Skate 1 reconstructed source and Skate 2 Rust supply cross-checks, not authority over Skate 3.

All eight important native function ranges in `private/finger-research/final-provenance.json` match the symbol image byte-for-byte. Eleven earlier ranges are checked in `function-provenance.json`. This supports transferring these particular symbols; it does **not** remove the repository's broader unresolved base-XEX/TU3 identity/signature warning. Capstone output is useful for scalar PowerPC control flow; its generic decoder can misidentify VMX128 instructions. Raw/vector operands must be checked with a suitable decoder before implementation.

## 1. Data inventory

| Bank | Hierarchy | Clips | Clips with nonempty blend-pose keys | Interpretation |
|---|---:|---:|---:|---|
| OnBoard | 36 bones | 2672 | 2510 | Body animation plus hand/face selectors |
| OffBoard | 36 bones | 652 | 472 | Body animation plus hand/face selectors |
| cac_viewer_male | 148 bones | 1 | 0 | CAS_STAND, direct finger tracks |
| cac_viewer_female | 148 bones | 1 | 0 | CAS_STAND, direct finger tracks |
| marquee_viewer | 148 bones | 2 | 0 | Modern full presentation animation |
| sk83_marquee_viewer | 131 bones | 11 | 0 | Legacy presentation bank; part routing unresolved |

Both CAS_STAND clips and modern MARQUEE_STAND have 501 frames at 30 fps. MARQUEE_CALISTHENICS has 1724 frames at 60 fps. Sampled modern presentation clips animate 60 joints: body 0..25 and fingers 32..65. Trucks/wheels 26..31 have no channels in these samples. Across samples 0,1,125,250,375,500, 30 of 34 finger joints change; static metacarpal roots do not mean missing finger animation.

`SkaterLeftHand.abin` and `SkaterRightHand.abin` each provide 17 finger joints, a RIG_TPOSE and one POSES clip with 62 frames at 60 fps. Their `Pres` counterparts contain the bind pose without that animation library. Thus POSES is an indexed library of 62 poses, not a gesture to play continuously at 60 fps. Observed gameplay hand selectors range from 0 through 58; that observation does not invalidate library frames 59..61.

### Legacy bank warning

The older `sk83_marquee_viewer` contains CAS_SINGLE_POSE_1..8 (10 frames at 30 fps), MARQUEE_STAND and CALASTENICS_NEW. Its clip parts do not align with the hierarchy's ordinal part layout. For example, hierarchy part 6 starts at bone 26 with six channels, while the corresponding MARQUEE_STAND clip part has 17 channels; the next part also has 17. The existing Python placement function blindly uses positional table indexes and produces overlapping destinations.

Its reported 49 decoded joint IDs therefore cannot prove missing finger tracks. Do not bake or compare these legacy poses as authoritative until native part-to-hierarchy routing or the compatible hierarchy is recovered. Modern 148-joint CAS banks do not exhibit this mismatch in the audited samples.

## 2. Finger skeleton and skinning

A hand library has **17 finger joints excluding the wrist**, with local parent indexes:

`[-1,0,1, -1,3,4, -1,6,7, -1,9,10,11, -1,13,14,15]`

Each -1 root attaches to the corresponding body wrist. The CAC name dictionary and hierarchy give:

| Chain | Left CAC indexes | Right CAC indexes |
|---|---|---|
| Thumb1..3 | 32..34 | 49..51 |
| Index1..3 | 35..37 | 52..54 |
| Middle1..3 | 38..40 | 55..57 |
| InHandRing, Ring1..3 | 41..44 | 58..61 |
| InHandPinky, Pinky1..3 | 45..48 | 62..65 |

Left wrist LEFTHAND is 16; right wrist RIGHTHAND is 12. Names are taken from the existing game-name dictionary; they are not guessed merely from chain lengths. Thumb has three joints; ring and pinky have an extra in-hand root. There are 34 finger joints in total, not 33.

**Index-space trap:** OnBoard indexes 32..35 are reparenting helpers, whereas CAC indexes 32..35 are finger joints. The extended pro export relocates helpers to 66..69. Match by names and actual hierarchy/part metadata, not a universal numeric bone index.

The older default `private/skater-skinned.s3skater` has 35 joints and no retained finger articulation. Existing `tools/cas/convert_fingers.py` rebuilds pro exports with finger influences preserved (69 joints in current exports). Adding bones after conversion cannot restore influences already folded to ancestors: rebuild from original character geometry/weights. Preserve the source bind spaces for every mesh, then validate identity skinning before adding motion.

## 3. Gameplay selector binary layout

RECOVERED from `Andale::Clip::EvalBlendPose` at **82D26010..82D264C0**, checked against the banks by an independent inspector.

For record offset R, the aligned AnimationData base is `A = (R + 0x37) & ~0xF`.

| Offset relative to A | Field |
|---|---|
| 0x20 | float FPS |
| 0x24 | float frame count |
| 0x28 | float base speed |
| 0x2C | attributes offset |
| 0x30 | u32 blend-pose offset-table offset, relative to A |
| 0x34 | flags |
| 0x38 | joint-part offset table |

Blend-pose stream count is `(flags >> 13) & 31`; joint-part count is `(flags >> 8) & 31`. Each blend-pose table entry is a big-endian u32 offset relative to A.

A referenced BlendPosePart has:

| Offset | Field |
|---|---|
| 0x00 | FastString36 part name, six big-endian u32 words, base-38 packing |
| 0x18 | FastString36 mirror-part name |
| 0x30 | u32 key count |
| 0x34 | key array: signed big-endian i16 time, unsigned big-endian u16 pose ID |

Observed names include LEFTHAND, RIGHTHAND and FACE. The paired hand stream names swap in mirror metadata. Preserve both names and native mirroring/routing; do not assume all stance changes require a global left/right swap.

**Negative times are real.** Some keys precede time zero, including -4, -7019 and -8191. Unsigned interpretation or unconditional time clamping breaks authored timing. The native constant at 822F8620 is float bits 39000400, approximately reciprocal 8191. Key times are signed-time * that float * clip length. Native clip length/time evaluation must be retained; do not casually substitute frame_count/fps without checking endpoint semantics.

For example, R_STAND_IDLE_MONGO_0_CYC has 60 frames at 30 fps. Left selector keys are (0,0), (2935,1), (6143,28), (8191,0); right keys are (0,0), (2935,1), (6143,19), (8191,0). These are timeline positions and whole-hand IDs, not individual finger rotations.

Current `animation/data/src/abin.cpp::read_clip` reads attributes, flags and joint parts but omits the blend-pose table. `animation/data/include/skate3/anim/abin.hpp::Clip` does not expose these streams. This is a concrete missing feature in the gameplay animation pipeline.

## 4. Evaluation and crossfades

EvalBlendPose locates the bracketing keys and emits blend commands rather than choosing the closest hand pose. Its scalar sequence computes the previous-key weight from `(next_time-current_time)/(next_time-prev_time)`, then the complementary weight, with 20-bit coefficient quantization. Exact float operation order, integer conversion and endpoint behavior still need faithful transcription in the implementation.

The runtime BlendPoseBuffer contains 32-bit tokens:

- Top two bits distinguish KEY=0, BLENDCOEF=1 and BLENDN=2 (native type enumeration agrees).
- KEY pose ID is `(token >> 23) & 0x7F`.
- Coefficients use the low 20 bits; native constants include 1048575.0 at 822F861C and the reciprocal-like float at 822F8900 (bits 35800008).
- BLENDN creation shifts its count by 20. Full stack ordering, arity limits and simplification should be transcribed before treating this as a complete token specification.

`Andale::BlendPoseBuffer::PushBlendCommand` **82D16C58..82D16D80** folds same-key combinations. `CreateStream` is **82D167F8..82D16B24**; `GetStreamIndex` is **82D21F08**. Animation-tree crossfades can build nested expressions. A “dominant clip wins” or nearest-ID implementation would lose this behavior.

`Sk8::Actor::SetUpBlendPoseStream` **82592C90..82592FD4** consumes that expression, samples hand library poses, and uses ACS blend/NBlend operations. A pose ID is normalized by the library's frame-count-minus-one; for this 62-frame/60-fps library it identifies the corresponding discrete library frame. The hand path also obtains rig_TPose and composes the sampled delta with it using ACS AddSQT. Preserve the native quaternion/composition convention and apply bind once. IdentityPose exists as a native fallback; do not silently replace malformed data with it.

`Sk8::Actor::DispatchHandsFaceAnim` **82593318..82593640** dispatches separate hands/face buffers and has presentation-stage branches. Recovered offsets in SkaterAnim include left/right local buffers +0x3A7C/+0x3A84, hand clips +0x3B04/+0x3B08, face clip +0x3B0C and flags +0x3B4C. Stage values 3..6 occur, but their semantic labels are not established here. Do not copy these offsets into unrelated host classes.

Pedestrians have a separate `cLivingWorldPresPedestrianHandFaceManager`: InitHandAnimSys 827BDEC8, UpdateHands 827BE0D0, EvalBlendPose 827BEC80, IsValidBlendPoseBuffer 827BED98. Living-world replay also stores hand/face token groups with offset/count fields. Similar streams do not imply every NPC uses the skater Actor dispatcher.

### Is the board grip identified?

OffBoard JBR_STAND_0_TO_BIG_DN_0 has right-hand pose 45 throughout; many BR_LAND/JBR clips also use 45. That makes 45 a data-supported board-right carry candidate for those clips. It does **not** establish a universal grip name or justify forcing pose 45 into CAS_STAND. CAS already contains its own authored finger animation.

## 5. RAW quaternion decoder defect

The read-only reference `tools/vendor/skate3_anim/abin_importer.py::_raw_quat_decompress` interprets the packed 11/10/11-bit fields incorrectly. That decoder can generate plausible-looking but wrong hand shapes.

A compatible packing interpretation appears independently in Skate 1 reconstructed `Source.rewrite/sk8/code/anim/shared/quatcompress.h::QuatDecompress` and Skate 2 Rust `crates/skate2-core/src/challenge/visual_director.rs::quat_decompress`:

- high 11 bits: yaw = value * (2*pi/2047) - pi;
- middle 10 bits: pitch = value * (pi/1023) - pi/2;
- low 11 bits: r = value / 2047;
- quaternion XYZ = `(cos(yaw)*cos(pitch)*r, sin(yaw)*cos(pitch)*r, sin(pitch)*r)`;
- W = `sqrt(1-r*r)`.

This is a **strongly data-validated packing candidate**, not yet a word-exact Skate 3 math backend. Comparing packed hand RIG_TPOSE to the independent uncompressed CAC_MALE finger bind, with quaternion-sign equivalence accounted for:

| Decoder | Largest left error | Largest right error |
|---|---:|---:|
| Existing Python decoder | about 158.97 degrees | about 158.97 degrees |
| Candidate packing | 0.12481 degrees | 0.23919 degrees |

The residual is compatible with compression quantization. HandPres and hand-bank packed binds agree when decoded the same way. The initial apparent “incompatible bind rigs” was caused by the old decoder and should not be used as an explanation.

**Scope:** hand POSES uses RAW/RD codec 0x4452 with `compressed_q=true`, 68 bytes/frame for 17 joints. Its baked rotations are affected. Modern CAS/Marquee finger parts use uncompressed quaternion records, 272 bytes/frame for 17 joints, so this particular packed-quaternion defect does not invalidate their direct tracks.

Native packed extraction is identified at **82D1E658..82D1FFEC** (`Vector_ExtractPackedN`), with exact symbol-image bytes. Its VMX128 arithmetic and AnimSinCos2 backend are not fully reconstructed. Before claiming numeric parity, recover those operations and compare packed values, endpoints and near-boundary cases. Do not paste the wrong Python formula into C++.

Current native C++ `animation_frames.cpp` requires VBR; it needs RAW support for these hand/presentation assets. Existing `bake_hand_poses.py` output must be regenerated with a validated decoder before choosing grip shapes from its contact sheets. No read-only reference was modified: the research audit monkeypatched only its own process.

## 6. Character-creator and pose-menu pipeline

Recovered native entry points:

| Function | TU3 address |
|---|---|
| CASAnimationManager::LoadBaseAnims | 82532E58 |
| CASAnimationManager::ProcessRequestedGesture | 82532F60 |
| CASAnimationLibrary::Update / Load | 825330C8 / 82533178 |
| CASCharacterAnimator::Create / constructor / Init | 82533A18 / 82533A80 / 82533CA8 |
| CASCharacterAnimator::PlayAnimation | 82534938 |
| Animator evaluation helper, unnamed | 825349A8 |
| CASCharacterEntity::Update | 82532098 |
| CASPresManager::Update | 8253AD38 |
| ReceivePresCASCharacterDisplay | 8253B3A8 |

LoadBaseAnims references `cac_edit_male` and `cac_edit_female`. Animator types include ACS, animation DB, playback data, current animation name, blend-pose SQT buffer, twist SQT buffer and character entity. Byte-sized wrist/arm/twist bone fields in these types are bone indexes; their existence does not prove finger curls are byte angles.

Owned VLT `cac_body.default` / standing has field hash **249D0D4624998D68** selecting CAS_Stand; single_pose_5 selects CAS_Single_Pose_5, with single poses 1..8 represented. This establishes data-driven body/presentation selection. It does not establish that every legacy single-pose clip can currently be decoded correctly (see routing warning above). Requested gestures and animation-library loading form part of the native path; full state/transition behavior is not ported by this research.

### Current host gaps

Current `tools/deck_viewer/main.cpp` chooses a marquee versus CAS clip using a `/pros` model-path heuristic, loops baked frames and applies named bone transforms. That heuristic is not the recovered VLT selection mechanism. Current `tools/cas/bake_cas_clip.py`, `bake_cas_pose.py` and `convert_fingers.py` are useful extraction plumbing, subject to codec and legacy-routing warnings above.

The scene board is attached using manually chosen offsets/orientation and RIGHTHAND (bone 12), despite an older comment saying left. SKATE3_SCENE_BOARD overrides exist. The native SKATEBOARD_ROOT track's presentation/attachment coordinate treatment remains unresolved. Recover the board attachment/constraint transform separately before judging nose contact. There is no verified finger-to-board contact IK implementation established by this audit.

Default character finger weights still need rebuilding where absent. Pro finger animation visible in a screenshot proves articulation, not that grip, contact or native selection is correct.

## 7. Implementation plan for Claude or Codex

1. **Fix extraction trust first.** Add a validated packed RAW quaternion decoder in the owned implementation/tool layer, preserving reference files. Cross-check packed bind against uncompressed CAS bind and document arithmetic backend. Regenerate hand-library outputs; reject legacy part/hierarchy mismatches rather than emitting overlapping joints.
2. **Expose selector streams in C++ ABIN data.** Parse bounded relative offsets, both part names and signed key times. Preserve original ordering and values. Keep hand streams distinct from attributes and joint tracks.
3. **Add RAW evaluation.** Support the actual compressed/uncompressed flags and frame strides, with bind/reference SQT composition tested independently. Preserve the existing VBR path.
4. **Implement native blend-pose expressions.** Recover remaining token grammar, key bracketing, mirror routing, coefficient quantization, same-key folding and NBlend operand order. Evaluate expressions against the proper hand library; do not select one pose from the dominant animation.
5. **Integrate gameplay at the presentation stage.** Drive the 17 local finger joints from the resulting hand pose, attached to the correctly animated wrist. Keep body/board physics ownership separate. Respect native stage gating and distinguish skater from pedestrian dispatch.
6. **Use direct tracks for CAS.** Select authored animation through the VLT/presentation library, retain all 34 finger tracks and proper bind spaces. Do not overlay an arbitrary gameplay hand pose. Resolve legacy single-pose routing before implementing that menu from those clips.
7. **Restore all character weights and recover board attachment.** Rebuild affected bundles from source weights, then solve board transform/attachment from native evidence. Avoid compensating with finger offsets for a misplaced board.

### Acceptance checks

- Bind-only skinning reproduces the source mesh; both wrist attachments and all 34 finger mappings are correct by name.
- Packed hand bind agrees with uncompressed CAS bind within measured quantization; exercise zero/maximum packed fields and quaternion sign equivalence.
- Independent parser agrees across all 3339 audited clips. Signed negative times, truncated records, overflowing key counts and invalid offsets are tested.
- Check before/at/after selector keys, first/last keys, repeated IDs, negative-time keys and clip endpoints using native time policy.
- Compare expression results during two-way crossfades and NBlend, including same-key folding and mirrored routing.
- Modern CAS follows direct finger tracks throughout the 501-frame idle; static metacarpals remain valid. No extra bind applied twice.
- A properly weighted default character and multiple pros articulate correctly. A rigid hand is diagnosed as missing skin weights rather than “no hand animation.”
- Board nose/wrist/finger contact is checked after attachment recovery, at several idle times and poses. Screenshots alone do not establish arithmetic parity.

## 8. Reproduction and private evidence

Run from the C++ checkout with Python and no reference-directory bytecode writes:

```powershell
python -B tools/cas/inspect_hand_streams.py --bank-dir private/stock/data/anim --out private/finger-research/streams-independent.json
python -B private/finger-research/audit_banks.py
python -B private/finger-research/audit_raw_quaternion.py
```

The committed inspector is standard-library-only, independent of the reference joint decoder, bounds-checks streams and restricts owned-data output to this checkout's ignored private folder. The other two scripts and their outputs are local private research artifacts, not distributed game data.

Evidence under `private/finger-research/`:

- `streams-independent.json` and `pose-streams.json`: independent stream enumerations; all 3339 clip streams agreed during audit.
- `bank-audit.json`, `bank-audit.log`: hierarchy/clip/sample inspection.
- `raw-quaternion-audit.json`, `raw-codec-parts.json`: decoder comparison and codec flags/strides.
- `cas-vlt.json`: body/presentation selection records.
- `symbol-candidates.json`, `selected-types.json`, `hand-field-index.json`: partial-symbol/type leads.
- `function-provenance.json`, `final-provenance.json`: matched function ranges.
- Address-named `.txt` listings and `native_probe.py`: scalar control-flow evidence, with VMX caveats above.

`bind-comparison.json` records the earlier comparison using the bad decoder and is superseded by `raw-quaternion-audit.json`; do not cite it as proof of different rigs.

Verification for this checkpoint: independent stream scan completed; signed-time synthetic sample, oversized-key-count rejection and truncated-record rejection passed. No game build or runtime hand test was performed because this checkpoint changes research and an offline inspector only. No upload, reference-source modification or gameplay implementation change was made.
