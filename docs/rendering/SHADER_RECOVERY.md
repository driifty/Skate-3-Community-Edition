# Running the original Skate 3 shaders: recovery and translation plan

Historical snapshot below. Current implemented translator status is in
[TRANSLATOR.md](TRANSLATOR.md); the working compiled-math reader is in
[SHADER_MATH.md](SHADER_MATH.md). Historical G: paths are provenance references,
not paths to reuse on this machine.

Status: research notes, written 2026-10-24. **Nothing here is implemented.** No game bytes were
written to disk. All inspection of `shaders_final.big` happened in memory (`python -I`, helper
scripts under `%TEMP%\claude\shader-research\`, not part of this repo). It is not legal advice.

Goal: 1:1 parity by executing the game's own Xenos microcode (translated to SPIR-V) instead of
re-deriving each material by hand. Owner decisions: reuse ReXGlue's BSD-3 translator (Xenia-derived)
with attribution; the project is GPL-3.0; parity resolution is 1280x720, with true native high-res
rendering on top; the reference is the user's ReXGlue-based Skate3Recomp on PC.

Labels: **RECOVERED** = parsed from disc bytes and cross-checked across all entries.
**PARTIAL** = parsed, but some fields are unexplained. **GUESS** = hypothesis that still needs checking.

## 0. Sources

| Prefix | Path | Licence / identity |
|---|---|---|
| `[BIG]` | `G:\Skate_3\data\big\shaders_final.big` (533,184 bytes) | EA game data, owned by the user. Never redistribute |
| `[PY]` | `G:\Skate 3 recomp\skate 3 recomp\tools\owned_game\big.py` | MIT-derived (see `VISUAL_ASSETS.md` §0) |
| `[RXS]` | `G:\Projects\skate3recomp\third_party\rexglue-sdk\` | **BSD-3** (`LICENSE`: Tom Clay 2026 + Xenia 2022). `git HEAD = 7eb0faf7787f5e01333c228b8e3f03c32f7295ea`, origin `github.com/mchughalex/rexglue-skate3`. That is the cited upstream commit. It is the **only complete local copy** of the GPU/shader code |
| `[RXL]` | `G:\Skate 3 recomp\skate 3 recomp\.local\reference-rexglue\` | BSD-3, but a **partial** copy: `src/` has only `codegen/` and `system/`, with no graphics code or translator |
| `[S3R]` | `G:\Projects\skate3recomp\` (`HEAD f6e0ae87`), same project as `G:\skate3recomp-2.0.2` | **No licence file.** Read for understanding only. Never copy code or shader text |
| `[RS]` | `G:\Skate 3 recomp\skate 3 recomp\` | GPL-3.0 (Rust port) |
| `[SK1]` | `G:\Skate 3 recomp\skate 1 codebase\` | Unlicensed EA HLSL/C++. **Do not use** |

## 1. `shaders_final.big`

### 1.1 Archive (RECOVERED)
- EB BIG v3. Header `45 42 00 03`. Count = **392** (`0x188`), flags `0x0010`, alignment shift 6.
  index_size `0x1A40`, names_size `0x5460`, name record 55 bytes (`0x37`), dir record 26. These
  follow the parser fields at `[PY]big.py:96-117`.
- All 392 entries are stored uncompressed (compression 0, `big.py:182`). Sizes run from 260 to
  3,632 bytes, 492,604 bytes in total. There is one directory, `data/render/shaders/final/`.
- **261 `.fpo`** (pixel) + **131 `.vpo`** (vertex). Naming: `<effect>_<technique>{PS|VS}.{fpo|vpo}`,
  for example `baseenvironment_defaultPS.fpo`, `baseenvironment_skateparkPS.fpo`,
  `dynamicobject_defaultVS.vpo`.
  - There are 67 effect prefixes. The most common technique suffixes are `default` (107),
    `heatmap` (21), `simple` (19), `skatepark` (17), `shadow` (13), `foreground`/`highlight` (7),
    `ghost` (5), plus character variants (`skin_*`, `cloth_*`, `ropa_*`, `nis`, `unwrap`, `crowd`).
  - **Names are truncated** at 53 characters by the 55-byte name record. Examples:
    `bloom_dof_ta…`, `…_p_n_sc_`, `…_basict…`. The full name exists inside each object (§1.2,
    debug path). The inventory tool must key on that, not on the BIG name.
  - Pairing (by name): 87 bases have both VS and PS, 36 are VS-only and 167 are PS-only. Several
    techniques share one VS. **The VS↔PS pairing per technique and pass is not stored in the BIG.**
    It lives in the executable or effect tables (§3).

### 1.2 Shader object = standard Xbox 360 XDK compiled shader (RECOVERED structurally)
These are plain XDK compiler outputs, not EA effect blobs: no techniques, passes or render states.
All values are big-endian. The layout was checked on all 392 entries.

| Offset | Field | Evidence |
|---|---|---|
| +0x00 | magic `0x102A1100` (PS) / `0x102A1101` (VS) | 261 / 131 matches |
| +0x04 | virtual-part size V | `V + P == file size` for 392/392 |
| +0x08 | physical-part size P (literal constants + microcode) | same |
| +0x0C | `0x24` | constant in 392/392 |
| +0x10 | constant-table block offset | → `u32 len` + D3DX `CTAB` |
| +0x14 | definition-table offset (0 when no literals; 315/392 have literals) | |
| +0x18 | shader-descriptor offset | |
| +0x1C,+0x20,+0x24 | 0 | 392/392 (+0x24 corrected after implementation) |
| +0x28.. | `u32 len`, then the debug path `D:\P4\xbox2-ww-f\build\sk83\configure\render\shaders\final\object\xbox2\<name>.updb` | full untruncated name |

- **Constant table (RECOVERED):** a big-endian D3DXSHADER_CONSTANTTABLE (size 0x1C, version
  `0xFFFF0300` ps_3_0 / `0xFFFE0300` vs_3_0, creator `2.0.9328.0`). It holds 20-byte
  CONSTANTINFO entries (name, RegisterSet, RegisterIndex, RegisterCount, TypeInfo, Default),
  with offsets relative to CTAB start = block offset + 4. Across all objects there are **2,207
  float4 and 835 sampler** entries, and **no bool or int4 constants**.
  Example, `baseenvironment_defaultPS`: `CSM_Mat_Row0 c0[3]`, `CSM_Mat_Row1 c3`,
  `CSM_Mat_Row2 c4`, `g_CSMBlurBias c5`, `g_vLightDir c6`, `g_vViewPos c7`,
  `g_envattributes c8[3]`, `m_params c11`. Samplers: `shadowAtlasBlurred s0`, `i_lightmap s3`,
  `i_detail s4`, `i_diffuse s5`, `i_macrooverlay s6`, `i_specular s7`, `i_normal s8`.
  `baseenvironment_defaultVS`: `g_matVP c0[4]`, `g_vViewPos c4`, `g_FogK1 c5`,
  `g_FogColour c6`, `i_macroOverlayUVScale c7`, `i_detailNormalUVScale c8`,
  `i_macroOverlayOpacity c9`.
- **Sampler sN = texture fetch constant N (RECOVERED):** every `tfetch` const index in the
  microcode is a subset of the CTAB sampler registers (392/392). For example, the four
  `i_lightmap` taps all use tf3.
- **Definition table (PARTIAL):** `{0, n, 0, 0, 0x14, (reg<<16)|dwords, …}`. Example PS
  `0x01F8_0020` = register 504 = PS c248, 32 dwords (c248..c255). VS `0x00FC_0010` = c252..c255.
  The literal float4 values are the first `dwords*4` bytes of the physical part. *GUESS:*
  registers ≥256 address the pixel half of the unified 512-entry constant file.
- **Shader descriptor:** w0 = microcode offset inside the physical part (equals the literal byte
  count: PS 0x80, VS 0x40, or 0). w1 = microcode bytes (`w0 + w1 == P` for 392/392, RECOVERED).
  w2 looks like **SQ_PROGRAM_CNTL** (PARTIAL, strong). VS `0x00510006` = 6 GPRs, VS_RESOURCE,
  export count 5, and there are 6 interpolators. `dynamicobject_defaultVS` `0x00610005` has 7
  interpolators. PS `0x10001000` = 16 GPRs.
  Interpolator words such as `0xF050`, `0xF151`, `0x7454` look like
  `mask<<12 | reg<<8 | usage<<4 | index`, with usage 5 = TEXCOORD (GUESS, consistent with D3DDECLUSAGE).
  The VS input words (`0x100004`, `0x5005`, `0x15006`, `0x206007`) carry the vfetch instruction
  slot in bits 0-11 and the D3DDECLUSAGE in bits 12-15 (POSITION, TEXCOORD0, TEXCOORD1, TANGENT).
  The upper bits, the `0x290` word and the trailing `0x10xx` words are **unresolved**.
- **Vertex fetches are placeholders (RECOVERED, important).** In all 131 VS, every `vfetch` has
  fetch const 95, format 0, stride 0 and offset 0 (dword2 = 0). Only the dst register/swizzle
  are real. Example `baseenvironment_defaultVS` slot 4: `05F86000 00000A88 00000000`.
  On the console, the D3D runtime **patches the microcode** with the bound vertex declaration.
  Xenia sees the patched ucode in guest memory. **We must perform this patch ourselves** from
  the RX2 Xenos vertex-declaration records (`VISUAL_ASSETS.md:76-84`) before hashing and
  translating. That function's TU3 address is not known yet (§3.3).
- Microcode starts with control-flow (CF) instructions. A small CF walk (exec address/count/
  sequence) found every fetch slot. This matches the fence analysis in
  `[RS]docs/hails-additions/32-transparent-fences.md:33-49`.
  `[RS]…/vanilla_map_extraction/tools/extract_skate2_shader_ucode.py:17-49` assumes a fixed
  64-byte literal prefix. That is **wrong for Skate 3** (the PS prefix is 0x80, some are 0), so use descriptor w0.

### 1.3 Material → shader (PARTIAL)
- Meshes record `AttribulatorMaterialName`, for example `environment.default`
  (`VISUAL_ASSETS.md:98`). Mapping from `[S3R]src/skate3_native_scene.h:209-221`:
  - `environment.default` → `baseenvironment`
  - `environmentsimple.default` → `defaultenvironment`
  - `environment.reflective[_simple]` → `baseenvironmentreflective[_simple]`
  - `environment.reflective_trans` → `transparentenvironmentreflective`
  - `incandescent.backlituvscroll` → `scrollincandescent`
  - `environment.transparent` → `transparentenvironment` (`[RS]32-transparent-fences.md:35`)
  - The rest by analogy (`decalenvironment`, `tree`, `treeanimate`, `proxyworld`, `water*`, `ocean*`, `sky`).
- Technique suffix = render pass/view (`default` main view, `skatepark` = projected-lightmap
  variant, `heatmap`/`simple`/`shadow`/`ghost`/`highlight` = debug, LOD, shadow and FX passes).
  Which suffix a given view uses is **GUESS** until §3 RE confirms it.
- Constant naming convention (RECOVERED from CTAB plus the material channel list):
  - `i_<channel>` samplers = RX2 texture channels (`diffuse, normal, specular, lightmap, detail,
    macrooverlay, decal, environment, …`).
  - `i_<param>` float4 = raw material params (`detailNormalUVScale`, `macroOverlayUVScale`, …).
  - `g_*` = per-frame globals (camera, fog, sun, CSM).
  - `m_params` = per-material database row (`VISUAL_ASSETS.md:108`).
  - `f_*` = post-FX.
  - So binding is **by name from the CTAB**. No per-shader register table needs to be hand-written.

## 2. ReXGlue / Xenia translator

### 2.1 Location and licence
- Sources: `[RXS]src/graphics/pipeline/shader/`, with headers in
  `[RXS]include/rex/graphics/pipeline/shader/`. Every file has the Xenia BSD header plus
  `@modified Tom Clay, 2026` (for example `spirv_translator.h:1-11`).
- Line counts:
  - Translator front end: `shader.cpp` 161, `translator.cpp` 1,427, `translator_disasm.cpp` 507,
    `format/ucode.cpp` 118, `format/ucode.h` 2,064.
  - SPIR-V back end: `spirv_translator.cpp` 4,346, `_alu` 1,201, `_fetch` 2,254, `_rb` 3,412,
    `_memexport` 853, `spirv_builder.cpp` 279.
  - `dxbc_translator*.cpp` (~10k) is the D3D12 path: **not needed**.
  - `interpreter.cpp` is a CPU interpreter: not needed.
  - Headers `shader.h` 1,054, `spirv_translator.h` 1,078, `xenos.h` 1,648, `registers.h` 965,
    `register_table.inc` 3,721, `util/draw.h` 623 (+`draw.cpp` 1,211).
- Dependencies:
  - glslang `SPIRV/SpvBuilder.h` + `GLSL.std.450.h` (`spirv_builder.h:18`), plus SPIRV-Headers.
  - `fmt`.
  - SPIRV-Tools is only used by `ui/vulkan/spirv_tools_context.cpp` (optional validation).
  - No Xbyak.
  - Licences: glslang BSD-3/MIT-style, SPIRV-Tools Apache-2.0. Both are GPL-3-compatible.

### 2.2 Minimal offline API (Xenos VS+PS → SPIR-V)
1. `Shader(xenos::ShaderType, uint64_t hash, const uint32_t* ucode, size_t dwords, std::endian::big)`
   (`shader.h:825`). Pass the **patched** microcode (§1.2).
2. `shader.AnalyzeUcode(StringBuffer&)` (`shader.h:841`). This gives the disassembly plus
   `vertex_bindings()`, `texture_bindings()` and `constant_register_map()` (`shader.h:678-746,850-856`).
3. Create `SpirvShaderTranslator(Features(true or filled), native_2x_msaa_with_attachments=false,
   …no_attachments=false, edram_fragment_shader_interlock=false, scale_x, scale_y)`
   (`spirv_translator.h:404`).
4. `auto* t = shader.GetOrCreateTranslation(modification)` (`shader.h:961`), with the
   modification from `GetDefault{Vertex,Pixel}ShaderModification` (`spirv_translator.h:414-419`).
   Patch `interpolator_mask`, `depth_stencil_mode` and `param_gen` the way
   `[RXS]src/graphics/vulkan/pipeline_cache.cpp:907-1020` does.
5. `translator.TranslateAnalyzedShader(*t)` (`translator.h:43`), then `t->translated_binary()`
   (`shader.h:780`), which holds SPIR-V words.
- `[S3R]src/skate3_shader_disasm.cpp` proves steps 1-2 run outside the emulator. Do not copy
  that file: it has no licence. Our tool calls the BSD API directly.

### 2.3 Draw-time contract the translated SPIR-V expects
Reference implementation: `[RXS]src/graphics/vulkan/command_processor.cpp`. Descriptor model
(`spirv_translator.h:312-363`):

| Set | Binding(s) | Content we must provide |
|---|---|---|
| 0 SharedMemoryAndEdram | 0 | SSBO "guest memory" (`spirv_translator.cpp:444-451`). Vertex data is **fetched by guest dword address** (`spirv_translator_fetch.cpp:29-160`), not via Vulkan vertex input. We keep our own linear buffer and put buffer offset/4 in the vertex fetch constant. EDRAM bindings are only used with FSI (off) |
| 1 Constants | 0 System, 1 FloatVertex, 2 FloatPixel, 3 BoolLoop, 4 Fetch (UBOs, `command_processor.cpp:1134-1160`) | see below |
| 2 TexturesVertex | per `texture_bindings`/`sampler_bindings` | rarely used |
| 3 TexturesPixel | images `xe_texture{N}_{2d,3d,cube}_{s,u}` (2D are **2D arrays**), separate samplers (`spirv_translator_fetch.cpp:2100-2130`) | material textures |

- **System constants** (`spirv_translator.h:215-310`, std140). Fields:
  - `flags`: XY/Z divided by W, W not reciprocal, alpha-test func bits, `ConvertColorNToGamma`,
    depth float24.
  - `ndc_scale/offset`: viewport, **half-pixel offset** and resolution scale. Compute these with
    `draw_util::GetHostViewportInfo` (`draw.h:309`).
  - `alpha_test_reference`, `color_exp_bias[4]`, `texture_swizzles`/`swizzled_signs`
    (from texture fetch constants), user clip planes, point size, and `edram_*` (FSI only, zero).
- **Float constants:** tightly packed float4s, only those set in
  `constant_register_map().float_bitmap`, in register order
  (`shader.h:703-746 GetPackedFloatConstantIndex`). With relative addressing, all 256 are
  needed. Fill them **by CTAB name** from material params, frame globals and the definition-table literals.
- **BoolLoop:** `uint4[2]` bools + `uint4[8]` loops (`spirv_translator.cpp:~370-385`). There are
  no CTAB bool/int constants. Loops use XDK defaults: copy the values the game sets (GPU trace, §4d).
- **Fetch:** `uint4[48]` = 32 × 6 dwords (`spirv_translator.cpp:~400-412`).
  - Texture fetch constant N: format, dimensions, swizzle, sign, mips. Build it from the RX2
    texture-info block, which already holds a Xenos fetch constant (`VISUAL_ASSETS.md` §1.6).
  - Vertex fetch constants (3 per texture slot): base address, endian, size.
- **Render-backend state not in the shader:** blend, depth/stencil, cull and the colour write
  mask are Vulkan pipeline state. Derive them from the game's render-state values (§3). The
  alpha test runs **in the translated PS** via system flags. Gamma render targets
  (`k_8_8_8_8_GAMMA`) use `ConvertColorNToGamma`. The 7e3 / 16-bit float EDRAM formats need the
  same host-format choice and clamps Xenia makes (`gamma_render_target_as_unorm16`, `flags.cpp:24`).
- **Native high-res:** pass `draw_resolution_scale_x/y` (the translator scales EDRAM/texture
  offsets) or simply render at the target resolution with matching `ndc_*`. Parity runs use scale 1.

### 2.4 Extraction into `third_party/rexglue_shader/` (feasible, ~22-25k LOC)
- Take: `format/ucode.{h,cpp}`, `pipeline/shader/{shader,translator,translator_disasm,spirv,
  spirv_builder,spirv_translator*}`, `xenos.{h,cpp}`, `registers.h` + `register_table.inc`, and
  `util/draw.{h,cpp}` (the viewport and sample-position helpers only).
- Keep the BSD-3 `LICENSE` verbatim, plus a `NOTICE` that names Xenia and ReXGlue and gives the
  commit `7eb0faf`.
- Stub or replace these Xenia/ReXGlue runtime assumptions:
  - `REXCVAR_GET` (`draw_resolution_scaled_texture_offsets` `spirv_translator_fetch.cpp:980`,
    `dump_shaders` `translator.cpp:317`): replace with compile-time config.
  - `rex/logging.h`, `rex/assert.h`, `rex/math.h`, `rex/string/buffer.h`, `rex/memory.h`,
    `rex/platform.h`: small shim headers.
  - `rex::filesystem::OpenFile` (`shader.cpp:18`, dump only).
  - `ui::vulkan::VulkanDevice` in `Features(const VulkanDevice*)` (`spirv_translator.h:23,377`):
    remove it and fill `Features` from our own device query.
  - `RenderTargetCache::kPSIColorFormatFlag_*` and `AddPSIColorFormatFlags` (FSI-only,
    `spirv_translator_rb.cpp:1002-1053,2306`): copy the constants into a shim.
  - `draw_util::kD3D10StandardSamplePositions*` (`spirv_translator_rb.cpp:1933-1970`).
- No kernel, memory-mapping or threading code is needed. Risk: low to medium (mechanical).
  Re-syncing with upstream gets harder after local edits, so keep the shims outside the copied files.

## 3. CPU-side binding (what the game does; what needs TU3 RE)
- **Known hooks (TU3, from `[S3R]src/skate3_native_render.cpp`; read only, do not copy):**
  - `D3D::SetPending_AluConstants` `sub_82B83FE0` (:818-821): bank `0x4000` = VS, `0x4400` = PS
    (`skate3_native_scene.cpp:3085-3101`). It runs inside Draw*.
  - `SetPending_RenderStates` `sub_82B83C48` (:962-965).
  - `SetPixelShader`/`SetVertexShader` `sub_82B7F408`/`sub_82B7F150` (:946-956). Labels are
    swapped. The shader object holds the `.updb` debug path at **+0x54**
    (`skate3_native_scene.cpp:4527,5187`).
  - `DrawIndexedVertices` `sub_82B7AD68` (:847-850), `DrawVertices` `sub_82B7A970`.
  - `SetIndices`/`SetStreamSource` `sub_82B79190`/`sub_82B78FF0`.
  - `RenderMesh(MeshContext*, VertexProgramState*)` `sub_82795AD8` (:382-395).
  - `SceneRenderView` draw list `sub_827FAF50` (:408-412).
  - `PresentationEntity::BindConstants` `sub_827A6658` (:551-557). Param **pointers** are bound
    by name hash, for example `0x7DDF552B` → `&entity+416`, and dereferenced at draw time.
  - Swap `sub_82B82E08`. The device fetch-constant shadow is at `device+0x480`
    (`skate3_native_scene.cpp:5455`).
- **Constants Skate3Recomp replicates by hand** (`[S3R]src/native/shaders/scene_frame_cb.hlsli:7-89`):
  - PS c0..c5 CSM and shadow, c6 sun, c10.x exposure, c11.y material multiplier.
  - VS c5/c6 fog.
  - `m_params` rows for water and ocean, PCA ocean rows.
  - These agree exactly with the CTAB names and registers in §1.2 (`g_envattributes c8..c10`,
    `m_params c11`). That is an independent cross-check.
  - The Rust world shader ports this reimplementation (`VISUAL_ASSETS.md:214`).
- **Needs TU3 RE (none of it is in data):**
  1. The technique/pass table: which VS+PS pair and which render states (blend, z,
     cull, alpha ref/func, colour mask, sRGB/gamma RT) each material uses in each view.
  2. The **vertex-shader microcode patch** routine (vfetch format/stride/offset/fetch-slot), or an
     equivalent rule derived from the RX2 declaration.
  3. The sources of the `g_*` frame globals (CSM matrices, `g_envattributes`, fog K1, exposure)
     and of the material-param → `i_*` binding (name hash ↔ CTAB name).
  4. Sampler state per channel (filter/clamp; only partly known, `VISUAL_ASSETS.md:282`).
  5. Render-target formats and exp bias per pass.
  - Fastest route: **observe instead of disassembling**. In the reference recomp, a GPU trace
    gives the full register state per draw: `trace_gpu_prefix`/`trace_gpu_stream`,
    `[RXS]src/graphics/graphics_system.cpp:38-40`.

## 4. Staged plan for this repo

**(a) Inventory: BIG + shader container + disassembly** (≈1-1.5 wk, risk low)
- C++ `tools/shader_inventory`: BIG v3 reader (independent implementation; the GPL/MIT Python
  is reference only) → container parser (§1.2) → CTAB, definitions, descriptor, CF walk →
  disassembly via the extracted `translator_disasm`.
- Output: a **local** JSON (names, CTAB, sampler→tf, VS inputs, interpolators, SQ_PROGRAM_CNTL,
  ucode hash). No ucode. Unit tests run on synthetic objects, and on the user's disc behind
  `SKATE3_DISC_ROOT`.
- Resolve the §1.2 unknowns (VS input word bits, `0x290`, the `0x10xx` list) against Xenia
  disassembly and against patched ucode dumped from the recomp (`dump_shaders`, `flags.cpp:27`;
  `Shader::DumpUcode` names files by hash, `shader.cpp:122-147`).

**(b) One material end to end: `environment.default`** (≈2-3 wk, risk medium)
- Vendor `third_party/rexglue_shader/` (§2.4) with a CMake target, a `LICENSE` and a NOTICE.
- At **build or first run**, read `baseenvironment_default{VS,PS}` from the user's
  `shaders_final.big`, then patch the vfetch from the mesh's RX2 declaration. Write the
  patching code ourselves and validate it against the dumped patched ucode. Then translate to
  SPIR-V and cache it under the user's local data dir, keyed by `(ucode hash, decl hash, modification)`.
- Renderer back end:
  - Pipeline layout as in §2.3.
  - A guest-memory SSBO arena for VB/IB.
  - Fetch constants built from RX2 texture info.
  - Float banks filled by CTAB name from material params, the frame struct and literals.
  - System constants via `GetHostViewportInfo`.
- Acceptance: one University district renders with `environment.default` only, with no
  validation-layer errors.

**(c) Generalise** (≈4-8 wk, risk medium-high)
- All world families, then dynamic objects, characters (bone palettes `i_boneArray`), sky,
  water/ocean, shadows (`shadow*` techniques, CSM atlas), and post-FX (`bloom_dof_*`,
  `postfx_*`) with RTs in Xenos formats.
- Data-driven technique table from §3 RE. Keep a per-shader "unsupported feature" log
  (memexport, vertex textures, relative constants).
- Each material family needs the matching globals. Expect most of the effort here, not in translation.

**(d) Validation vs the recomp at 1280x720** (≈2 wk setup, then continuous; risk medium)
- Run the reference with `skate3_native_render=false` (`[S3R]src/skate3_native_render.cpp:29`).
  That gives emulated mode, in which ReXGlue runs the **original** shaders. Native mode is a
  hand reimplementation and only a secondary reference.
- Capture: GPU trace of a frame, plus the swap image at 1280x720 with resolution scale 1 and
  native 2x MSAA off (`flags.cpp:18`) to match our path.
- Compare in three steps:
  1. **Per-draw:** replay trace register state into our pipeline, so constants and fetch
     constants are identical, and diff the RT after each draw.
  2. **Per-frame:** use the same camera from snapshot and diff the full frame.
  3. Report PSNR / max-abs per channel, with an allowed tolerance only for documented sources
     (float24 depth, 7e3 RT rounding, texture filtering).
- Neither renderer may claim parity until steps 1 and 2 pass on a fixed set of views.

### Must NOT do
- Copy or adapt `[S3R]` code or HLSL (it has no licence), or `[SK1]` EA source. Port
  `[RS]`/Python logic only as an independent reimplementation unless GPL terms are intended.
- Ship, commit or upload `.fpo`/`.vpo` bytes, extracted ucode, translated SPIR-V, disassembly
  of game shaders, GPU traces or dumps. All of them derive from the game. Translation happens
  **locally** from the user's own disc, and caches stay in a user data dir that git ignores.
- Drop the BSD-3 notices or the Xenia attribution. Keep the vendored files close enough to
  upstream that they can be diffed.
- Hand-write substitutes for shaders and call the result parity. Each hand-written stand-in
  must be labelled as one.

## 5. Open questions
- The VS descriptor bits beyond slot and usage, and the exact vfetch patch rule (§1.2).
- The definition-table header words, and whether registers ≥256 always mean PS.
- Where TU3 keeps the effect, technique and pass tables (names are not in `shaders_final.big`).
- Whether ucode hashes in a GPU trace can be mapped back to BIG entries reliably. The plan is
  unpatched-PS hash equality plus the VS hash modulo vfetch dwords.
