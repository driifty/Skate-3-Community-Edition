# Xenos -> SPIR-V translator (vendored ReXGlue/Xenia)

2026-10-26 update: [SHADER_MATH.md](SHADER_MATH.md) adds a reproducible reading
bundle: native disassembly, CTAB/packed-register metadata, validated SPIR-V,
reflection and readable GLSL. All392programs export; live shader binding is
still separate. The historical results below remain useful translator evidence.

Status, 2026-10-25: **vendored and working offline.** All 261 original pixel
shaders and all 131 original vertex shaders from the user's `shaders_final.big`
translate to SPIR-V and validate with `spirv-val --target-env vulkan1.3
--scalar-block-layout`. Nothing is wired into the renderer yet. No game-derived
bytes (microcode, SPIR-V, disassembly) are in the repository. The tool refuses
to write output inside it.

Background: [SHADER_RECOVERY.md](SHADER_RECOVERY.md) §1.2 (shader objects) and §2
(translator API and draw-time contract), and [SHADER_REBUILD_PLAN.md](SHADER_REBUILD_PLAN.md).

## 1. What was vendored

| Directory | Content | Licence | LOC |
|---|---|---|---|
| `renderer/third_party/rexglue_shader/` | ReXGlue `7eb0faf` microcode analyser + SPIR-V translator (`include/`, `src/`), byte-identical copies | BSD-3 (Tom Clay 2026 + Xenia 2022), `LICENSE` verbatim | ~27.1k copied |
| `renderer/third_party/rexglue_shader/shim/` | 11 small replacement headers for the ReXGlue runtime | BSD-3 | ~310 |
| `renderer/third_party/glslang_spirv_builder/` | glslang `f4f1d8a3` `spv::Builder` (the version ReXGlue pins), byte-identical | BSD-3 / Apache-2.0 / Khronos MIT, `LICENSE.txt` verbatim | ~8.3k |
| `renderer/tools/xenos_translate.cpp` | offline CLI | GPL-3.0 (project) | ~330 |

The exact file lists and every shim are in
[`rexglue_shader/NOTICE.md`](../../renderer/third_party/rexglue_shader/NOTICE.md) and
[`glslang_spirv_builder/NOTICE.md`](../../renderer/third_party/glslang_spirv_builder/NOTICE.md).
**No copied file is modified.** The vendored trees diff clean against the ReXGlue checkout.

Why glslang is vendored: Vulkan SDK 1.4.363.0 ships `glslang/SPIRV/{GlslangToSpv,Logger,
SpvTools,disassemble}.h` and `spirv.hpp11`, but not `SpvBuilder.h`. The translator also
targets the 2020 builder API that ReXGlue pins, so only the builder and its IR are copied.
`SpvPostProcess.cpp` is left out: it needs the glslang AST, and the translator never calls `postProcess()`.

### Shims (summary)

- C++23 to C++20: ReXGlue builds as C++23. `shim/skate3_cxx23_compat.h` supplies
  `std::byteswap` and `std::unreachable`. The target force-includes it (`/FI`, PUBLIC,
  because `rex/types.h` needs it in consumers too).
- `{fmt}` is replaced by `<format>` (`fmt::format`, `fmt::runtime`).
- `rex/memory.h`: `Reinterpret`, FourCC and `copy_and_swap` only.
- `rex/logging.h`: `REXGPU_ERROR` goes to `rex::shim::gpu_error_sink` (stderr by default;
  the tool collects messages per shader).
- cvars become plain variables in `rex::shim_config`:
  - `draw_resolution_scaled_texture_offsets = true`, the ReXGlue default.
  - `dump_shaders = ""`. Keep it empty so the translator never dumps game microcode.
- `rex/ui/vulkan/device.h` is a plain `VulkanDevice` property holder. The renderer can fill
  it from its own `VkPhysicalDevice` query and pass it to `SpirvShaderTranslator::Features`.
- `RenderTargetCache` FSI colour-format flags and the D3D10 sample positions are copied
  out of `render_target/cache.h` and `util/draw.cpp`.

### Build target

`skate3_xenos_translator` is a static library built as C++20. It does not link
`skate3_core`, so `/WX` and `/fp:strict` do not apply. The relaxed warnings are
scoped to this target: `/W3` plus `/wd4244 4267 4305 4100 4146 4996`, and
`/bigobj /utf-8`. It links `skate3_glslang_spirv_builder` and `Vulkan::Headers`.
The include dirs are `SYSTEM`, so consumers built with `/W4` see no vendored warnings.

## 2. Running the tool

Configure and build. Use your own build dir; the owner builds in `build-viewer/`.

```
set VULKAN_SDK=C:/VulkanSDK/1.4.363.0
cmake -S viewer -B build-translator -G "Visual Studio 18 2026" -A x64 -DSKATE3_GAME_DATA_DIR=G:/Skate_3/data
cmake --build build-translator --config Release --target skate3_xenos_translate
```

Run it:

```
skate3_xenos_translate <data dir> <program name> [--out DIR] [--disasm]
skate3_xenos_translate <data dir> --all [--ps|--vs] [--out DIR]
```

- The program name is the untruncated name from the object's debug path, for example
  `baseenvironment_defaultPS`. Seven PS names have no `PS` suffix: `bloom_dof_tap4/16`,
  `minimap_PixShader`, `postfx_basictex`, `postfx_deck_AO`, `shadow_convert_format`,
  `simpledraw_NullPixelShader`.
- The default `--out` is `%TEMP%\skate3-cpp\shader-translation`. A path inside the
  repository is refused with exit code 2.
- `--disasm` prints the Xenos microcode disassembly to stdout. Never commit it.
- Each successful program also writes NAME.xenos.txt and NAME.bindings.json
  beside NAME.spv, all outside the repository. The metadata preserves CTAB
  names, guest/packed float mappings, literal words and texture binding names.
- Output: the ucode size and hash, `SQ_PROGRAM_CNTL`, the modification bits, analysis
  flags (interpolators written, colour targets, kill, depth, dynamic addressing,
  memexport), vertex bindings (fetch constant, stride, per-attribute format, offset and
  sign) and texture bindings (tf index plus the CTAB sampler name). It also prints the
  constant register map, with each used `cN` mapped to its packed UBO index and to its
  CTAB name or "literal", and the post-translation SPIR-V texture/sampler binding lists.

How the tool drives the API (SHADER_RECOVERY §2.2):

1. `XenosShader::microcode` holds host-order values. The tool byte-swaps them back to
   the console's big-endian layout and constructs `SpirvShader(type, hash, words,
   count, std::endian::big)`, the same way Xenia reads guest memory. The tool checks
   that `ucode_data()` equals our parse. The hash is FNV-1a 64 over the big-endian
   bytes. It is only a cache key, not Xenia's XXH64.
2. `AnalyzeUcode(StringBuffer&)`.
3. `SpirvShaderTranslator(Features(true) with fragment_shader_sample_interlock = false,
   no 2x MSAA, no FSI, resolution scale 1)`.
4. Default modification from `GetDefault{Pixel,Vertex}ShaderModification`, with the
   dynamic-addressable register count taken from descriptor word 2 (`SQ_PROGRAM_CNTL`).
   The interpolator mask is set as `VulkanPipelineCache` would:
   - PS: `GetInterpolatorInputMask(SQ_PROGRAM_CNTL, SQ_CONTEXT_MISC = 0)`, with no param_gen.
   - VS: `writes_interpolators()`.
   - `depth_stencil_mode` stays `kNoModifiers`.
5. `TranslateAnalyzedShader`, then `translated_binary()` is written as `<name>.spv`.

## 3. Results (user's disc, `G:/Skate_3/data`)

| Set | Translated | Failed | spirv-val vulkan1.3 (default rules) | spirv-val vulkan1.3 `--scalar-block-layout` |
|---|---|---|---|---|
| Pixel shaders | **261 / 261** | 0 | 0 / 261 (all fail one layout rule, see below) | **261 / 261 pass** |
| Vertex shaders | **131 / 131** (with placeholder fetches, see §4) | 0 | not run separately (same struct) | **131 / 131 pass** |

- No translation reported an error, and `REXGPU_ERROR` never fired.
- `--all --ps` takes a few seconds and produces 13.6 MB of SPIR-V. VS output is 2.9 MB.
- Named PS checked one by one, all OK and valid with scalar block layout:
  `baseenvironment_defaultPS` (83,136 B), `decalenvironment_defaultPS` (90,552),
  `defaultenvironment_defaultPS` (72,620), `tree_defaultPS` (24,240),
  `treeanimate_defaultPS` (28,632), `transparentenvironment_defaultPS` (58,836),
  `ocean_defaultPS` (69,076), `water_defaultPS` (120,000), `sky_defaultPS` (26,240),
  `baseenvironmentreflective_defaultPS` (94,020), `scrollincandescent_defaultPS` (17,712),
  `dynamicobject_defaultPS` (90,796), `proxyworld_defaultPS` (18,596).

**The one validation failure, and why it is expected:** ReXGlue's `SystemConstants`
places `user_clip_planes` (a `vec4[6]`) at byte offset 28. ReXGlue added three
dwords before it compared with Xenia, and moved `vertex_index_min/max` to offset 496.
std140 and std430 both require 16-byte alignment there. ReXGlue enables
`VkPhysicalDeviceVulkan12Features::scalarBlockLayout` on its device
(`ui/vulkan/vulkan_device.cpp:671`). With that feature every module validates.
**Our renderer must enable `scalarBlockLayout`**, which is core in Vulkan 1.2 and
supported by every desktop driver. The alternative is to patch the struct, which
would be a local modification. Not done.

`baseenvironment_defaultPS` analysis, from the tool:
- `SQ_PROGRAM_CNTL 0x10001000`. One colour target, no kill, no depth write, no dynamic
  addressing. The interpolator input mask is 0xFFFF offline: 16 GPRs, and no VS to
  intersect with.
- Texture fetches: tf7 `i_specular`, tf5 `i_diffuse`, tf8 `i_normal`, tf6
  `i_macrooverlay`, tf4 `i_detail`, tf3 `i_lightmap` (4 taps), tf0 `shadowAtlasBlurred`.
  All are `tfetch2D`.
- 17 float registers are packed in register order:
  - c0-c2 `CSM_Mat_Row0`, c3 `CSM_Mat_Row1`, c4 `CSM_Mat_Row2`, c5 `g_CSMBlurBias`
  - c6 `g_vLightDir`, c7 `g_vViewPos`, c10 `g_envattributes[2]`, c11 `m_params`
  - c249-c255 literals
  - `g_envattributes[0..1]` (c8, c9) are declared in the CTAB but never read.
- No bool, loop or vertex-fetch constants.

## 4. Vertex shaders: what the translator needs from the vertex fetches

`baseenvironment_defaultVS` as stored (`SQ_PROGRAM_CNTL 0x00510006`, 6 interpolators
written, mask 0x3F). It **translates and validates**, but the result is useless:

- `AnalyzeUcode` builds one vertex binding: fetch constant 95, stride 0, with 4
  `vfetch_full` attributes (r6.xyz1, r2.xy, r4.xyzw, r3.xyz). Every attribute has
  format 0 (`kUndefined`), offset 0, unsigned and normalized.
- With format 0, `GetVertexFormatNeededWords` returns 0. `ProcessVertexFetchInstruction`
  then stores only the constant swizzle components. In the SPIR-V there are **0 loads
  from the shared-memory SSBO**. The vertex fetch constant is still read 4 times to
  compute the address. Every vertex gets position (0,0,0,1): degenerate output.
- `Shader::GatherVertexFetchInformation` contains `assert_not_zero(stride)`. It is
  compiled out in Release. **A Debug build of the translator would assert on every
  unpatched VS.**
- Fetch constant 95 is probably not a placeholder. The Xenia disassembly prints it as
  `vf0` (`translator_disasm.cpp:331`: `vf{95 - index}`), which is D3D vertex stream 0.
  The XDK allocates vertex fetch constants downward from 95. Only format, stride and
  offset are blank. They are the fields the D3D runtime patches from the bound vertex declaration.

What a patcher must write per `vfetch_full` instruction. Instruction = 3 dwords at
`slot * 3` in the microcode, host-order values; layout per `ucode.h`
`VertexFetchInstruction`. Example slot 4: `05F86000 00000A88 00000000`.

| Field | Dword / bits | Source (RX2 vertex declaration element for this input) |
|---|---|---|
| `const_index` (5) + `const_index_sel` (2) | dw0 bits 20-24, 25-26; fetch constant = `const_index*3 + sel` | stream: 95 - stream index, by the D3D convention. Already 95 for stream 0 |
| `format` (6) | dw1 bits 16-21 | D3DDECLTYPE mapped to `xenos::VertexFormat` (`k_32_32_32_FLOAT`=57, `k_16_16_FLOAT`=31, `k_8_8_8_8`=6, `k_2_10_10_10`=7, `k_16_16`=25, `k_16_16_16_16`=26, ...) |
| `fomat_comp_all` (signed) | dw1 bit 12 | 1 for signed types (`SHORT2N`, `DEC3N`, ...) |
| `num_format_all` | dw1 bit 13 | 0 = normalized (`*N`, `UBYTE4N`, `D3DCOLOR`), 1 = integer (`SHORT2`, `UBYTE4`) |
| `exp_adjust` (6, signed) | dw1 bits 24-29 | normally 0 |
| `stride` (8) | dw2 bits 0-7, **in dwords** | stream vertex size / 4. All attributes of one fetch constant must agree; Xenia asserts this |
| `offset` (23, signed) | dw2 bits 8-30, **in dwords** | element offset / 4 |
| keep | `dst_reg`, `dst_swiz` (dw1 bits 0-11), `src_reg`, `is_mini_fetch`, predication | already correct in the stored ucode |

- `vfetch_mini` reuses the preceding full fetch's address. Patch only its format,
  offset and sign.
- Which declaration element belongs to which fetch slot: the VS descriptor input words
  (`0x100004`, `0x5005`, ...) carry the instruction slot in bits 0-11 and D3DDECLUSAGE in
  bits 12-15 (SHADER_RECOVERY §1.2). Match them to the RX2 declaration by
  (usage, usage index). Bits 16+ (usage index?) are unresolved. Validate against patched
  ucode from the recomp (`Shader::DumpUcode`).
- The draw also needs vertex fetch constant 95 in the Fetch UBO (`uint4[48]`, word index
  `95*2 = 190`):
  - word 0 bits 2-31 = base address in dwords into the guest-memory SSBO, with bits
    0-1 = fetch constant type 3.
  - word 1 bits 0-1 = endian (`k8in32` for big-endian vertex data) and bits 2-25 = size in dwords.
  - Vertex data is read from set 0 binding 0 by `gl_VertexIndex`. There is no Vulkan
    vertex input state.

## 5. Descriptor / constant contract of `baseenvironment_defaultPS`

Extracted with `spirv-dis` (scratch only). SPIR-V 1.5, `OriginUpperLeft`. Capabilities:
`Shader`, `SampleRateShading`, `DerivativeControl`, and the float-controls
`DenormFlushToZero`, `SignedZeroInfNanPreserve` and `RoundingModeRTE` (all 32-bit). Those
come from `Features(true)`. With real device features they disappear where unsupported.

| Set | Binding | Variable | Type | Notes |
|---|---|---|---|---|
| 0 | 0 | `xe_shared_memory` | SSBO `{ uint[] }`, NonWritable, Restrict | declared in every module (SPIR-V 1.4+ interface list). This PS never reads it |
| 1 | 0 | `xe_uniform_system_constants` | UBO `XeSystemConstants`, 36 members, explicit offsets, ends at 504 bytes | needs `scalarBlockLayout` (offset 28 `vec4[6]`). Field order and offsets per `spirv_translator.h` `SystemConstants` |
| 1 | 2 | `xe_uniform_float_constants` | UBO `{ vec4[17] }` | PS float bank, **tightly packed** in register order (c0-c7, c10, c11, c249-c255). The VS uses binding 1 instead |
| 1 | 3 | `xe_uniform_bool_loop_constants` | UBO `{ uvec4[2] bools; uvec4[8] loops }` (offsets 0, 32) | unused by this shader, but declared |
| 1 | 4 | `xe_uniform_fetch_constants` | UBO `{ uvec4[48] }` | 32 texture fetch constants x 6 dwords |
| 3 | 0-13 | `xe_texture{7,5,8,6,4,3,0}_2d_{u,s}` | `OpTypeImage float 2D, Arrayed, sampled` (a **2D array** view), separate unsigned/signed views per fetch constant | binding order = first-use order in the ucode, `u` then `s` |
| 3 | 14-20 | `xe_sampler{7,5,8,6,4,3,0}_fff` | `OpTypeSampler` | one per fetch constant. Filters come from the fetch constant (`kUseFetchConst` = 3, aniso 7) |
| in | Location 0-15 | `xe_in_interpolator_N` | `vec4` | only as many as the interpolator mask allows (0-15 offline; 0-5 when paired with the VS's 0x3F) |
| in | builtin | `gl_FragCoord`, `gl_SampleMask` (output) | | |
| out | Location 0 | `xe_out_fragment_data_0` | `vec4` | colour target 0 |

- Set 2 (vertex-shader textures) is not used.
- 20 texture taps, all `OpImageSampleExplicitLod`. The LOD is computed in the shader
  from fetch-constant bias, filter and derivatives.
- `baseenvironment_defaultVS` uses set 1 bindings 0, 1 (float vertex bank), 3 and 4, plus
  set 0 binding 0. Its outputs are `xe_out_interpolator_0..5` (Locations 0-5) and `gl_Position`.

## 6. Known gaps and next steps

1. **Vertex fetch patcher** (§4). Patch from RX2 declarations, then validate against
   patched ucode dumped from the recomp (`dump_shaders` in ReXGlue, which gives the
   unpatched hash plus the patched dump). Re-run `--all --vs` and check that the SSBO loads appear.
2. **Per-pairing modification.** The PS interpolator mask must be
   `VS.writes_interpolators() & PS input mask`, and the modification is part of the cache
   key. Add `--vs <name>` pairing to the tool, or do it in the renderer's pipeline cache.
   Fill `Features` from the real device through the shim `VulkanDevice`.
3. **Renderer back end** (SHADER_RECOVERY §2.3):
   - Pipeline layout with 4 sets as above.
   - Enable `scalarBlockLayout`.
   - Guest-memory SSBO arena for VB/IB.
   - Fetch UBO built from RX2 texture info (texture fetch constants) and vertex buffer
     placement (vertex fetch constants).
   - Float banks filled by CTAB name and packed with `GetPackedFloatConstantIndex`.
   - System constants (`ndc_scale/offset`): `draw_util::GetHostViewportInfo` is
     **not** vendored. Port it, or derive `ndc_*` directly for 1280x720 with the
     half-pixel offset.
4. **Texture views:** 2D textures must be bound as 2D-array views, with both unsigned
   and signed views when the shader declares them. Signedness comes from the fetch constant.
5. A Debug build of the translator would hit `assert_*` on unpatched VS (stride 0).
   Asserts with messages (`assert_true(x, "msg")`) abort even in Release. None fired on the
   392 programs.
6. The VS descriptor input words (bits above 15), the definition-table header and the
   meaning of `SQ_PROGRAM_CNTL` for PS beyond `ps_num_reg` and `ps_export_mode` remain
   PARTIAL (SHADER_RECOVERY §5).
