# Vendored: ReXGlue / Xenia Xenos shader translator

This directory contains the Xbox 360 (Xenos) microcode analyser and the
microcode -> SPIR-V translator from **ReXGlue**, which is derived from the
**Xenia** Xbox 360 emulator.

- ReXGlue: Copyright (c) 2026, Tom Clay. Fork used: `github.com/mchughalex/rexglue-skate3`.
- Xenia: Copyright (c) 2022, Ben Vanik and Xenia project contributors, https://xenia.jp
- Licence: BSD 3-Clause, see [LICENSE](LICENSE) (copied verbatim from the ReXGlue SDK root).
  Each copied file keeps its original header.
- Source: local checkout `G:\Projects\skate3recomp\third_party\rexglue-sdk`, commit
  `7eb0faf7787f5e01333c228b8e3f03c32f7295ea` (`7eb0faf`).

The glslang SPIR-V builder that the translator depends on is vendored separately
in [`../glslang_spirv_builder/`](../glslang_spirv_builder/NOTICE.md).

## Files taken (byte-identical copies, same relative paths as in the SDK)

Headers (`include/`):

- `rex/assert.h`, `rex/platform.h`, `rex/math.h`, `rex/types.h`, `rex/literals.h`
- `rex/string/buffer.h`
- `rex/graphics/xenos.h`, `rex/graphics/registers.h`, `rex/graphics/register_table.inc`
- `rex/graphics/format/ucode.h`
- `rex/graphics/pipeline/shader/shader.h`, `spirv.h`, `spirv_builder.h`,
  `spirv_translator.h`, `translator.h`

Sources (`src/`):

- `core/string_buffer.cpp`, `core/math_msvc.cpp`, `core/math_gcc.cpp`
- `graphics/xenos.cpp`, `graphics/registers.cpp`, `graphics/format/ucode.cpp`
- `graphics/pipeline/shader/shader.cpp`, `spirv.cpp`, `spirv_builder.cpp`,
  `spirv_translator.cpp`, `spirv_translator_alu.cpp`, `spirv_translator_fetch.cpp`,
  `spirv_translator_memexport.cpp`, `spirv_translator_rb.cpp`, `translator.cpp`,
  `translator_disasm.cpp`

Not taken: the D3D12/DXBC back end, the CPU shader interpreter, the Vulkan
command processor / pipeline cache / render-target and texture caches, the
register file, `util/draw.{h,cpp}`, cvars, logging and the rest of the runtime.

## Local modifications

**None of the copied files is modified.** (`diff` against the SDK checkout is
empty.) Everything needed to build them outside ReXGlue lives in `shim/`:

| Shim | Replaces | What it provides |
|---|---|---|
| `shim/skate3_cxx23_compat.h` | (C++23 standard library) | `std::byteswap` / `std::unreachable` when absent. ReXGlue builds as C++23; this target builds as C++20. Force-included (`/FI`, `-include`) by `CMakeLists.txt` |
| `shim/fmt/format.h` | {fmt} | `fmt::format` / `fmt::runtime` mapped onto C++20 `<format>` |
| `shim/rex/memory.h` | `rex/memory.h` (+ `memory/utils.h`, arenas, guest memory) | `Reinterpret`, `fourcc_t`, `make_fourcc`, a portable `copy_and_swap` |
| `shim/rex/logging.h` | `rex/logging.h` | `REXGPU_ERROR` routed to a replaceable sink (`rex::shim::gpu_error_sink`, stderr by default) |
| `shim/rex/cvar.h`, `shim/rex/graphics/flags.h` | cvar system, `graphics/flags.h` | `REXCVAR_GET(draw_resolution_scaled_texture_offsets)` (default `true`, as in ReXGlue) and `REXCVAR_GET(dump_shaders)` (empty: never dump) as process-wide variables in `rex::shim_config` |
| `shim/rex/filesystem.h` | `rex/filesystem.h` | `rex::filesystem::OpenFile` (only used by the debug `Dump*` helpers) |
| `shim/rex/string.h` | `rex/string.h` | empty; included but unused by `shader.cpp` |
| `shim/rex/ui/vulkan/device.h` | `rex/ui/vulkan/device.h` | a plain `VulkanDevice` data holder with the properties `SpirvShaderTranslator::Features(const VulkanDevice*)` reads (same field names and defaults) |
| `shim/rex/graphics/pipeline/render_target/cache.h` | `RenderTargetCache` | only the `kPSIColorFormatFlag_*` constants and `AddPSIColorFormatFlags` (copied from ReXGlue, FSI path) |
| `shim/rex/graphics/util/draw.h` | `util/draw.h` | only `kD3D10StandardSamplePositions2x/4x` (values copied from ReXGlue `draw.cpp:96-97`) |

Shims marked "copied from ReXGlue" carry Xenia/ReXGlue code and the same BSD-3
licence; the others are new code written for this project, also offered under
BSD-3 so the directory has a single licence.

## Re-syncing

Copy the files above from a newer ReXGlue checkout over the ones here, rebuild,
and adjust only the shims. Keep this file's commit and file list up to date.
