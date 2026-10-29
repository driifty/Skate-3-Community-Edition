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

## Board frames (2026-10-29)

User report: board brightness very wrong, underside barely lit. Cause: the
board still used S3SKTR03 (normal only), so the host built T from UVs with a
handedness w and map.vert published `cross(T, cross(N,T)*w) = w*N` to the
native PS. RX2 data: the deck's large top and bottom faces and most wheel
sides are w = -1, so they were lit inside out (top lit as if facing down,
underside dark when facing the sky and bright when facing the ground). Only the
narrow deck rim (w = +1) was right.

RECOVERED: the board materials run character programs; cacstamp_shift_defaultVS
and defaultcharacter_defaultVS fetch TANGENT/BINORMAL (not NORMAL) and publish
o2 = T, o3 = B, o1 = cross(T,B). The owned RX2 streams (deck/truck/wheel SHA-256
as in research/BOARD_RENDER_ASSETS.md) give cross(T,B) along the face normal on
all but 8 deck and a few wheel triangles. They also show B tracks -dP/dv
everywhere and T flips with the UV mirror, so a UV rebuild can't reproduce them.

- `tools/board_native_frames.py` writes S3SKTR07 = the S3SKTR03 payload with the
  S3SKTR05 frame layout. It matches every corner bit for bit against its RX2
  source (position minus the root bind, normal, UV, material) and refuses on any
  mismatch. All 7,860 corners match.
  Output SHA-256 624bc509c372fab7cd6cec5c626afd2b3911c115fe26434f510d8b8cf90fcce5
  from input 668a609f… (V3). The loader reads V7 as rigged rigid + native frames.
  `skin_rigid_vertices` rotates T and full-float B without renormalizing them.
- HOST fallback for bundles without authored frames (board V2/V3, character
  V1/V4): map.vert now publishes the bundle's authored normal as N instead of
  w*N. T/B stay the UV rebuild, so normal-map xy orientation is unverified there.
  With the V3 board, N matches the V7 result: mean underside colour is equal to
  0.1/255.

Captures (private, University, paused): the underside facing the sky in the
skater's shadow went from (48,57,78) to (58,70,104). Facing down toward the Low
camera mid-kickflip it went from (147,161,196) to (71,81,103), correctly darker. The sunlit griptape is no
longer near black. Pixel changes stay inside the board's bounding box. Zero
Vulkan validation messages with `--validation`.

Not changed, still open (these affect the board and the skater equally):
- `i_shmult` still gets the authored `render_locations/freeskate` default SH
  (strong +y/+z terms, 0.09 for a ground-facing surface). TU3 instead uses the
  world probes. 827E6AC8 picks the nearest RX2 0xEB0024 irradiance record
  (+144 position, +156 link; falls back to manager+16), and 827E6D90 copies it
  raw. 827824E8..82782574 blends it into the instance's +512 rows by
  `old*(1-k)+new*k`, with k at (*(inst+920))+28. 82783E70..82783E98 then calls
  SetParameter(i_shmult 0x040E4D1E, inst+512, 9). A second class does the same
  through 827C2AD4 into +1232 (bound at 827C26D0). Supporting this needs a
  per-frame SH input in the generated program (generator change and
  regeneration), the probe query box/cache constants and k. Recovering those
  values is the next step. The University spawn probe (330,133.5,-710) is
  sh0 = (0.072,0.096,0.128), much dimmer than the default's 0.3, so swapping it
  in alone would darken shaded faces.
- 826DE7D8 binds `g_charattributes` (0x22500DA4) by pointer to the VLT record
  `default` (hash64 key D7EDBD362D7D2152). So the authored exposure row is at
  least the bound source. A later runtime overwrite was not ruled out.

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
