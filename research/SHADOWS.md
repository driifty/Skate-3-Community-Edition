# Dynamic shadows: evidence and recovered rules

2026-10-26, Claude. The user asked for retail dynamic shadows and a retail
board shadow ("look how skate 3 does it so it's accurate instead of guessing").
Status labels follow AGENTS.md: RECOVERED (read from TU3 code or original data),
INFERRED, PROVISIONAL/HOST. The base-XEX/TU3 identity warning (media 1488D4E4
versus update 5C087C2C, post-loader signature mismatch) still applies to every
address below.

Tools used: ReXGlue listing `C:\Users\manni\AppData\Local\Temp\text.asm`,
`research/private/tu3/feature_dis.py` (vmx_audit decoder), owned
`skate 3 data/game/data/big/db.big` read with the Rust reference's read-only
`owned_game/big.py` + `asset_pipeline/vlt.py`, and the private shader-reader
bundle `%TEMP%/skate3-cpp/shader-math-20261026-verified/`. No game bytes were
copied into the repository.

## 1. Objects and call graph (RECOVERED)

- Render manager: global `*(0x82083C5C)`; GPU device/state: `*(0x82083C60)`.
- **Shadow pass manager** = render + 3696 (0xE70). Constructor `827F7CA8`
  (called from render init `827FDAE8` at `827FE014`) creates:
  - +28: 1536x512 depth target, format 0x2D200196 (D24S8) — the CSM atlas.
  - +32: 1536x512 colour target (formats 0x2D20AB8D / 0x2D200199) — the
    blurred atlas.
  - +36: 512x512 D24S8 — world (static) shadow map.
  - +40: 512x512 colour — blur ping-pong tile.
  - +108: the shadow post effect (blur/convert techniques).
  - `827F7F90`: +128 = 1024x512 two-tile colour target (park-edit far set).
  - `827F80D0`: clears +28/+32/+36/+128.
- Per frame `827FF7D0` calls, in order: CSM fitter `vtable[3]`
  (`827FC4D0`), world-shadow fitter `vtable[3]` (`827FD0E0`), then the pass
  `827F82F8(render+3696)`.
- **CSM fitter** object = render + 0xC9D0, vtable `0x82312128`
  (`[2]=827FBDC8` fit + cull, `[3]=827FC4D0` depth range + final matrices).
  **World-shadow fitter** = render + 0x199C0, vtable `0x82312140`
  (`[2]=827FCC60`).
- **Settings block** S = render + 0x345C0, filled each frame by `827FFFB0`.

## 2. Settings block S (RECOVERED code, values RECOVERED data)

`827FFFB0` reads Attribulator class `rendering` (0x1FFDC8E3ACA07C1F). The
collection comes from render+32 when set; gameplay sets it to
`rendering/cascade_shadowmap` (`82531A38`, key 0xB9A92367E7AC68B9); park edit
uses `csm_park_edit`. `csm_freeskate`/`csm_cas_*` are only referenced from
`cac_camera` collections (Create-a-Skater cameras), not gameplay.

| S offset | Source | cascade_shadowmap value | Use |
| --- | --- | --- | --- |
| +0 | 0 when render+32 set | 0 | 1 selects the park-edit far set |
| +16 | normalize(-sunDir) | — | light Z axis (sun travel) |
| +32 | normalize(Z x X) | — | light Y axis |
| +48 | normalize(Z x (0,1,0)) | — | light X axis |
| +64 | field 0x62C03852C5F4D2AB | (1,1,1) | centre offset mask |
| +80 | layout[100] 0xAED1DC92 | 12.0 | depth range margin (+-6) |
| +84/88/92 | 0x3DA30A65 / 0x43068E04 / 0x519DAFE0 | 1.8 / 7.2 / 28.8 | cascade half extents (m) |
| +96 | bool 0xFAABDFDD | 0 | fixed depth range override |
| +100/104 | layout[92]/[96] | 0 / 0 | override near/far |
| +108/112 | 0x15156791 / 0xA98B942A | 1.5 / 0.6 | blur sigmas (5-tap, 3-tap) |
| +128 | 0xDFF18F97 (.x only) | (0,…) | `g_CSMBlurBias` |
| +144 | 0x025E617C xyz, 0x02064C6B w | (0.0025,0.005,0.012,0.06) | `g_CSMSelfBias` |
| +160 | 0xBA703392 xyz | (0.004,0.004,0.004) | `g_CSMSelfBiasNIS` |
| +176 | 0x0FB8D6F7 | (0,0,0) | world shadow centre mask |
| +192 | 0x7CF59B35 | 28.8 | world shadow half extent |
| +240/244 | S+0==1 ? env : 0 / 50 | 0 / 50 | world-shadow / clear heights |
| +256/272/288 | S+0==1 ? env : (0.2,0.2,0.2,1) | 0.2 | `g_DynamicShadowColour`, `g_ExponentialShadowColour`, `g_SelfShadowColour` |
| +304..+367 | camera world matrix (`827A0C70`) | — | rows right/up/row2/position |

The sun vector is read from device + 0x44340. Parameter names come from
FNV-1 32-bit hashes registered in `827FE0D0..827FE1E4`:
`shadowAtlasDepth` 0x62D9D2F5 (atlas +28), `shadowAtlasBlurred` 0x78D79B4A
(+32), `shadowWorld` 0x8AB5C317 (+36), `g_CSMBlurBias` 0xB69BE806,
`g_CSMSelfBias` 0x543BAEDB, `g_CSMSelfBiasNIS` 0x5605C96F, `g_CSMExpBias`
0xD44C91A4 (S+224), and the three shadow colours. The names were resolved by
hashing the shader constant names from the private bundle.

## 3. Cascade fitting (RECOVERED, `827FB200`, `827FB608`, `827FC368`)

For cascade i with half extent s = S[84+4i]:
1. **Centre** P = camPos + s * (camRow2 ∘ S+64). INFERRED: camRow2 is the
   camera forward row; not yet proven from the camera object.
2. **Light world** rows X(S+48), Y(S+32), Z(S+16), P → `82530A70` inverse = V.
3. **Ortho** rows (1/s,0,0,0), (0,1/s,0,0), (0,0,0.001,0), (0,0,0,1).
4. **Depth range**: `827FC368` takes, over the casters culled into all three
   cascades, min of world-AABB min.y and max of max.y (min starts FLT_MAX,
   max starts FLT_MIN). Each cascade's range is padded by 5% of its height
   (0.05 at 0x82165A00); near = min, far = max over cascades. `827FC4D0` then
   pads by S+80/2 = 6 m on both sides (or uses S+100/104 when S+96 is set).
5. `827FB608` replaces V's column 2 with (0, -1/(f-n), 0, f/(f-n)) and the
   projection's row 2 with (0,0,1,0) (permute-table entry +128 inserts z).
   So **clip.z = (far - worldY) / (far - near)**: depth is a world height
   ramp, shared by all three cascades.
6. M = V x Proj (row-vector convention). **Texel snap**: M[3].x and M[3].y
   become floor(v * 256) / 256 (`82F4DE80` is floor; 256 = one texel of a
   512 tile in NDC).

## 4. Pass (`827F82F8`, RECOVERED)

For each cascade i = 0..2: bind atlas +28, viewport x = 512i, 512x512, z 0..1;
scissor the same tile; clear depth to the depth of world height S+240 (0);
draw the cascade's casters (`827FC8E8`); write the **transposed rows 0..2**
of M_i into the shadow manager arrays (+0, +4, +8 → CSM_Mat_Row0..2).
Then blur: cascades 0/1 use a horizontal pass into the 512² tile (+40) and a
vertical pass back into the blurred atlas (+32) at x = 512i; cascade 2 uses a
different technique at x = 1024. Weights: `827F81E0` is a normalised
Gaussian, g(σ,x) = exp2(-x²/(2σ²)·log2 e)/(σ√(2π)); 5-tap weights at x=0,1,2
with σ = S+108 (1.5), 3-tap at x=0,1 with σ = S+112 (0.6), divided by the
symmetric sum.
After the loop, `827F94AC..827F9880` replaces CSM_Mat_Row0[1] and [2] by
packed sub-box transforms (scale.xy, offset.xy) of cascades 1 and 2 relative
to cascade 0 (C_i · inverse(C_0)), the layout the environment receivers use
(c0 = X row, c1/c2 = sub boxes, c3 = Y row, c4 = depth row).

## 5. Implemented (2026-10-26, uncommitted)

- `renderer/src/shadows.cpp`: fitter (basis, centres, ortho, height-ramp depth,
  1/256 snap, packed sub-boxes, Gaussian weights). The depth range is the
  player instance's AABB centre +- margin/2 (`827FC4D0`; that the flagged
  instance is the skater is INFERRED). Tests are in `rendering_tests` (979 checks).
- Vulkan (`vk_renderer.cpp`): 1536x512 D24S8 caster pass (skater and board
  from the dynamic stream). It writes stencil 0xFF as coverage (INFERRED ref)
  and clears to 1.0/0 (`82A7BDE8`). A HOST alias pass rebuilds the 8888 view.
  The translated `shadow_hblur/vblur_5` (cascade 0), `_3` (cascade 1) and
  `shadow_convert_format` (cascade 2) run into RG16 (k_16_16) targets.
  `tools/generate_shadow_shader.py` writes the ignored
  `src/generated/shadow_native.glsl`.
- Characters: `generate_character_shader.py` aliases `shadowAtlasDepth` to the
  atlas and reads CSM rows/`g_CSMSelfBias` per frame. `shadowWorld` is white
  with zero rows (HOST: static world-shadow pass not implemented). The bank is
  byte-identical.
- World (`map.frag`, still a stand-in): the shadow term is transcribed from the
  `defaultenvironment_defaultPS` ucode, lightmap^2 = min(lightmap^2,
  s + (0.05,0.09,0.13)). The border sampler returns transparent black (INFERRED).
- **Board shadow = `postfx_deck_AO`** (found via the FNV-1 hash of
  `f_board_texture` = `board_occlusion.Texture`, 64x128 RGB565 in
  `miscboot.big/globaltextures.rx2`). The setup is `827F1710`: the deck matrix
  is camWorld x inverse(boardWorld), and params (1.6, 0.9, 5.0) come from
  `rendering/deck_ao`. colour.w = 4*b, where b is post-FX +1392.x; its only
  writer, `827EF1F0`, stores 0. Output = saturate(tex + |h|*5 + colour.w),
  multiplied over non-character pixels (multiply blend INFERRED).
- `HOST` footprint shader `board_shadow.*` removed. Viewer: J deck AO,
  K dynamic shadows, `--game-data`, `--no-dynamic-shadows`.

## 6. Still open

- Deck AO height: board-space y now adds the Skateboard_Root bind Y 0.089
  (RECOVERED; that the board matrix is the model origin is INFERRED). The
  capture private/shadows-deckao-fixed.png matches the retail close-up
  private/rpcs3-board-closeup.png qualitatively: a soft footprint, darker
  toward the trucks. No pixel-level match is claimed.
- Static world-shadow pass (`827FD0E0`/`827FCC60`, 512^2, size 28.8).
- camRow2 = forward (INFERRED); stencil ref, cull mode, sampler filters,
  ZFUNC and the deck-AO blend are INFERRED.
- RPCS3 references are copied to private/rpcs3-*. Only the board close-up
  has been compared, and only qualitatively.

## 7. Earlier open list (superseded)

- Shader translation of casters, blur, convert and receivers (next).
- Exact world-shadow pass (`827FD0E0`, `827FCC60`) and caster lists.
- Board shadow method (dynamic shadows off). Leads: `board_occlusion.Texture`
  (821A01BC), `rendering/deck_ao` collection.
- camRow2 direction (INFERRED forward).

## 6. Earlier reference notes

The read-only reference native renderer captures cascade matrices live, so it
lacks the fitting rule. Its notes agree with the above: three 512² tiles side
by side, finest covering cascade, uncovered texels lit, character receivers
with nine taps at ±1 texel and per-cascade bias, and a skipped hat.

## Receiver filtering correction (Codex, 2026-10-26)

User comparison shows a continuous soft edge in retail versus discrete blocks in
our world receiver. The blurred RG16 atlas was bound to a nearest-filtered
transparent-border sampler. Changed only that receiver sampler to bilinear; raw
depth PCF, alias and integer-offset blur taps remain point filtered. No blur
weights, cascade size, bias or shader equations changed. This sampler selection
is INFERRED from the visible reconstruction error and supplied retail reference,
not recovered native sampler-state evidence. The reference is RPCS3/PS3; it does
not establish the Xbox sampler state.

Fresh Release build-vulkan-debug deck viewer passed. Paused University tick180,
five frames: private/shadow-linear-receiver.png, zero Vulkan validation messages.
Compared against private/character-after-authored-frame.png: the visible shadow
edge now interpolates continuously. Full native softness remains to be matched;
no pixel-exact reference-camera comparison or moving playtest performed.

