# Original character frames and inspection shadows

2026-10-26. Rendering only; Drifty owns physics. No hardware parity claim.

## Character frame correction

RECOVERED asset data: the seven selected character RX2 meshes contain independent
tangent and binormal streams for all 7,130 vertices. The existing read-only Rust
RX2 decoder exposes both. The original translated character VS publishes T, B
and cross(T,B). The former HOST bridge reconstructed T from UVs, quantized it to
SNORM8 and reconstructed B from the GLB normal. Besides losing the authored
frame, mirrored UVs could reverse the normal supplied to the native pixel shader.

`tools/glb_to_skater.py --skinned-character --native-frames` now requires an
explicit RX2 model root and parser directory. Mesh index order and float32
primary UV correspondence are checked before attaching T/B. Missing or ambiguous
sources are refused. Neither reference is modified.

HOST wire format S3SKTR05 retains the 56-byte vertex stride: normal stores T,
decal_uv stores B.xy, and the final four bytes store float B.z. Both UV streams
remain independent. Material flag32 selects this interpretation; vertex input12
aliases the final bytes as R32_SFLOAT. CPU skinning transforms both directions
without normalization or SNORM quantization. The vertex shader publishes
cross(T,B), matching the original VS operation. Older map/board/character
formats keep their old interpretation. Material attachment must not reconstruct
or overwrite a V5 frame.

This is an improved HOST input bridge, not execution of the complete native
vertex program. Tangent/binormal morph deltas, exact native skin arithmetic and
runtime vertex declarations still need verification. The GLB already contains
appearance morphs; the attached frame streams are the original selected RX2
streams before any separately applied morph-frame deltas.

No specular-strength, exposure, dye or native PS equation changes were made.

## Shadow camera ownership

PROVISIONAL inspection policy: the existing Low gameplay camera is evaluated
every frame independently of the displayed low/follow/free camera. The native
cascade fitter receives that gameplay camera, while shading and projection still
receive the displayed camera. Thus inspection movement cannot change the cascade
centre or coverage. Existing Low tuning/smoothing and the recovered fitter,
cascade sizes, blur and depth bias are unchanged. F/L mode changes no longer
reset the gameplay shadow camera; teleport still resets it.

The game's native camera graph has not been recovered by this change. See
research/SHADOWS.md for recovered settings and remaining inferred pass state.
World receivers and static world shadows remain incomplete.

`--standard-camera --advance-ticks 180 --inspection-scale 8` provides a repeatable
distant inspection capture; the scale changes only the inspection camera.

## Private artifacts and reproduction

Active `private/skater-skinned.s3skater` is V5; the V4 backup is
`private/skater-skinned-before-authored-frame.s3skater`.
V5 SHA256: e65e47724db927a24f48935708e8f8fe37de966d9df1bca16fa9890de4b0eb84.
Positions, both UV streams, material IDs, indices, textures and all skin bytes
are byte-identical to V4. Only the header version and frame storage change.

Export using the existing Python environment (always -B):

```text
tools/glb_to_skater.py INPUT.glb OUTPUT.s3skater --skinned-character --native-frames
  --rx2-model-root OWNED/assets/private/stock/data/content/createacharacter/model/cas_db
  --rx2-parser-dir ../skate 3 recomp/tools/vendor/skate3_anim
```

INPUT here is the installed owned assets/private/skater.glb under the installation
eca3010fa39e4723a617c970ef0e0190 in ../recomp build/data/installations.

Fresh MSVC Release build-vulkan-debug full build passed. CTest43/43 passed;
rendering executable985 checks, including V5 roundtrip, non-normalized direction
skinning, full-float preservation and UV retention. Python secondary-UV tests3/3.
Near, far(scale8), and legacy-frame control captures: five frames each, clean
shutdown and zero Vulkan validation messages. Paused University tick180, 1280x720.

Captures in private/: character-before-authored-frame.png,
character-after-authored-frame.png, character-far-authored-frame.png,
character-legacy-frame-stable-shadow.png. The last uses the same new shadow
camera but V4 geometry, isolating the frame change: 27,788 RGB pixels change,
bbox(583,151)-(713,540), entirely on the character. Bright streaks visibly clear.
Combined frame/camera change versus initial baseline:27,802 RGB pixels,
bbox(583,151)-(1020,607), including the shadow.

Live world SH/probe ownership, frame exposure, target gamma and full original
vertex fetch/skin/morph pipeline remain open. Base-media/update signature
warning remains; these results do not establish Xbox hardware parity.
