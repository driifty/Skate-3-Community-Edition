# Vendored: glslang SPIR-V builder

The `spv::Builder` SPIR-V module builder from **glslang** (Khronos Group), used by
the vendored ReXGlue/Xenia shader translator (`../rexglue_shader/`).

- Licence: see [LICENSE.txt](LICENSE.txt), copied verbatim from glslang. The copied
  files are under the 3-clause BSD licence (`SpvBuilder.*`, `spvIR.h`, `Logger.*`,
  `InReadableOrder.cpp`), the Apache-2.0 licence (`hex_float.h`, `bitutils.h`,
  Khronos) and the Khronos MIT-style licence (`spirv.hpp`, `GLSL.std.450.h`); each
  file keeps its original header.
- Source: `G:\Projects\skate3recomp\third_party\rexglue-sdk\thirdparty\glslang`, the
  glslang submodule pinned by ReXGlue `7eb0faf`: glslang commit
  `f4f1d8a352ca1908943aea2ad8c54b39b4879080` (2020-10-12).
- Why vendored: the Vulkan SDK (1.4.363.0) ships glslang libraries and a few SPIRV
  headers but not `SPIRV/SpvBuilder.h`, and the translator is written against this
  older builder API.

## Files taken (byte-identical, `SPIRV/`)

`SpvBuilder.h`, `SpvBuilder.cpp`, `spvIR.h`, `spirv.hpp`, `Logger.h`, `Logger.cpp`,
`hex_float.h`, `bitutils.h`, `GLSL.std.450.h`, `InReadableOrder.cpp`.

Not taken: the GLSL/HLSL front ends, `GlslangToSpv`, `SpvPostProcess.cpp` (needs the
glslang AST; the translator never calls `Builder::postProcess`), `SpvTools`,
the remapper and the disassembler.

## Local modifications

None.
