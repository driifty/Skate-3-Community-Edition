# Reading the original compiled shader math

2026-10-26. The reader works on the user's owned shaders_final.big, using the
already-vendored ReXGlue/Xenia analyser and translator. No replacement lighting
model or hand-written shader decoder is introduced. Physics return checkpoint:
[PHYSICS_RETURN.md](../../research/PHYSICS_RETURN.md).

## Route and evidence

1. Existing assets/xenos_shader parser reads the XDK object, CTAB names,
   literals and microcode. Names come from the untruncated embedded debug path.
2. Existing skate3_xenos_translate runs ReXGlue/Xenia AnalyzeUcode and translates
   to SPIR-V. It now writes native disassembly and structured bindings alongside
   each SPIR-V module. CTAB guest registers map to packed uniform indices;
   literal words are preserved separately from runtime inputs.
3. spirv-val checks Vulkan1.3 with scalar block layout. SPIRV-Cross produces
   GLSL450 and reflection; spirv-dis retains the intermediate instruction view.
4. tools/shader_math.py adds reversible CTAB aliases and register comments.
   No equations, operations, swizzles, branches or literals are simplified.
   Removing aliases reproduces the raw GLSL text exactly for each output.

All392programs (261pixel,131vertex) translated, validated and yielded readable
GLSL; zero failures. All392named outputs pass exact annotation roundtrips.
Reports include literal float values as well as bits. Public counts and hashes
are in shader-math-summary.json; full generated data stays private.
Archive SHA256:
`aac10b1fd571b0a6a874e7c25dbcdad42ab85a42bb06f6941677172e3fa652ba`.

The translator is the existing BSD-3 ReXGlue/Xenia code; its copied sources and
notices are unchanged. SPIRV-Cross/Tools are provided by the installed Vulkan
SDK. The Python wrapper and CLI additions are project GPL-3.0 code. Generated
shader text is private game-derived output, not publishable project source.

## Run

Build the existing translator (the viewer build configures its dependencies):

```powershell
cmake --build build-vulkan-debug --config Release --target skate3_xenos_translate --parallel 8
```

Then, from the C++ repository:

```powershell
python -B tools/shader_math.py "../skate 3 data/game/data" --program character_skin_defaultPS
python -B tools/shader_math.py "../skate 3 data/game/data" --all
python -B tools/test_shader_math.py
```

The data argument contains big/shaders_final.big. Repeat --program for a subset;
--all exports the whole archive. A new timestamped system-temp directory is
the default output. --out can select another NEW directory outside the repo;
existing directories are refused. --translator selects a different build path
(needed on other machines/build layouts). spirv-cross,spirv-dis and spirv-val
must be on PATH, or in VULKAN_SDK/Bin. The C++ translator's old hard-coded
user-specific output directory has been replaced with system temp.

Open the printed INDEX.md; useful first programs are character_skin_defaultPS,
defaultcharacter_defaultPS,defaulthair_defaultPS,baseenvironment_defaultPS and
the postfx families. Inventory/material matching remains in
skate3_shader_inspect --shader NAME / --materials MAP.skate.

## Reading bundle

| File | Purpose |
| --- | --- |
| INDEX.md | Every program, stage and unresolved vertex-input warning |
| NAME.md | Original CTAB table, guest/packed register map, literal bits/floats and texture bindings |
| NAME.named.xenos.txt | Compact original Xenos operations with CTAB register/texture comments |
| NAME.named.glsl | Explicit translated math with reversible constant aliases |
| NAME.xenos.txt / NAME.glsl | Unannotated analyser/decompiler outputs |
| NAME.bindings.json | Machine-readable source names, original registers, literals and packed offsets |
| NAME.spv / NAME.spvasm | Translated module and intermediate instruction listing |
| NAME.reflect.json | Descriptor sets/bindings and stage interface |
| manifest.json | Archive/tool/exporter hashes, per-output hashes and validation/error counts |

The final local bundle is outside Git at system temp/skate3-cpp/
shader-math-20261026-verified. Do not move generated files into public source.
Public summaries may contain counts/hashes; no extracted instructions or binary
words belong in committed reports. The wrapper never downloads game data.

## What this establishes and what remains

We can inspect the actual compiled ALU/texture/control-flow operations and map
their inputs to original names. GLSL is a translation with Xenos support code,
not original HLSL source. Register/temporary names and control-flow scaffolding
from translation do not imply the game's original high-level structure.

All131vertex programs still contain placeholder fetch layouts. Their native
instructions are readable, but valid SPIR-V does not make the placeholder
vertex decoding correct. Patch from the real RX2 mesh declaration before using
them to draw. Pixel shaders also need their correct paired interpolators,
runtime float/bool/fetch constants, textures, samplers and render state.

Validation is module legality, not Xbox arithmetic or frame equivalence. ReXGlue
numeric lowering and offline modification choices remain explicit caveats.
No shaders are newly wired into the live renderer by this task. Its current
character/world shading and ToneOut input scaling retain their documented gaps.

Next: compare the character family's actual operations/constant sources with
the current character stand-in, recover unresolved runtime bindings, then run a
controlled native-shader draw. Keep material math, texture-format support,
render state, tone chain and shadow inputs distinct during that recovery.
Base-XEX/TU3 provenance/signature warning remains; archive hash identifies this
specific shader data, not a verified hardware-parity result.
