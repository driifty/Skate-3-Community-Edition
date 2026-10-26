# Compiled character pixel equations

Status: RECOVERED equation bodies; PROVISIONAL input bridge. No hardware parity
claim. Base-XEX/TU3 media identity and signature warning remain unresolved.
Physics sources and smooth pose/camera presentation are unchanged.

The default Deck/Skater viewer now uses six original pixel programs for the
current retail appearance: cac_cloth, cac_face, cac_hair, cacstamp_shift,
cacstamp_skin and defaultcharacter (all `_defaultPS`). Material selection comes
from the actual material collections, not a guessed generic character shader.
`--approximate-character` selects the previous path for controlled comparison.
World/glass rendering is unchanged.

## What is preserved

`tools/generate_character_shader.py` consumes the private bundle from
[SHADER_MATH.md](SHADER_MATH.md). It copies each SPIRV-Cross program body,
retains precise operations, native literal bits and numeric texture support,
and substitutes resource identifiers/interpolators. Reversing those names must
recover the original equation body exactly; all six actual programs pass.
It removes the translator's host render-target alpha/format epilogue: current
Vulkan render state owns alpha testing, blending and output format. It does not
add the old character ToneOut/exposure approximation after the native output.
This is source preservation, not a proof of GPU numerical equivalence.

Actual source data: material `m_params`, `material_charattributes.default`, raw
DXT5nm alpha/green normal maps, available specular/alpha maps, University sun/fog.
The old normal PNGs were already converted; they must not be decoded twice.
The native path uses original decoded RGBA instead. Shader constants, input
data and source hashes are kept in ignored private files.

## Explicit adapter inputs and remaining work

- Native diffuse RGBA now comes from the original decoded texture. Base/highlight
  colors come from matching S3 recipe records; the binding follows the Skate 2
  reference and remains unverified against the S3 CPU writer. CAC overlays remain
  transparent. See [CHARACTER_INPUTS.md](CHARACTER_INPUTS.md).
- Instance opacity is explicitly one. Native fade/state producer is unresolved.
- `i_shmult` receives authored default SH rows. The per-instance producer and
  precise row correspondence are unverified; do not call these recovered bindings.
- CPU/UV-derived tangents bridge normal/tangent/bitangent and world position.
  Authored secondary UVs are now retained; see [HAIR_UVS.md](HAIR_UVS.md).
  Original native vertex fetch/skin layout is pending.
  Hair now uses its reference two-pass alpha-blend route instead of the GLB's
  fixed cutoff; see [HAIR_COVERAGE.md](HAIR_COVERAGE.md) for state/evidence limits.
  The translated vertex shaders still contain placeholder fetch declarations.
- Shadow textures are white, matrices/bias zero: shadows-disabled diagnostic
  inputs. No new character shadow/AO pass was implemented.
- Textures use the existing repeat/aniso sampler and unsigned RGBA interpretation
  with actual dimensions, zero fetch exponent bias. Native sampler/fetch state
  and target gamma handling still need validation. The array layer is removed
  for these single-layer decoded 2D assets.
- Authored University sun/fog/default SH are not a recovered generic frame or
  instance upload system. Viewer exposure remains an explicit multiplier; the
  native frame exposure writer is unresolved, so the authored default can differ
  from the live value.

## Reproduction

Use Python with Pillow; the existing sibling Rust package-venv is suitable.
From the C++ root, with an existing shader-math bundle and installed private data:

```powershell
python -B tools/export_character_inputs.py '../skate 3 recomp' '<installed assets/private>' private/character-native-inputs.json
python -B tools/generate_character_shader.py '<shader-math bundle>' private/character-native-inputs.json src/generated/character_native.glsl private/character-native.s3matx
cmake -S . -B build-vulkan-debug
cmake --build build-vulkan-debug --config Release --parallel 8
python -B tools/test_generate_character_shader.py
ctest --test-dir build-vulkan-debug -C Release --output-on-failure
```

Exporter/sidecar generation refuses existing output files; preserve old artifacts
and choose a new private output name when regenerating, then replace deliberately.
Keep the installed native include/sidecar together. Generated program IDs are
stable SHA256-derived IDs; collisions are refused. No generated GLSL or game
textures belong in Git. Reconfigure after first generating the include: absent
include builds retain approximate shading and report that state explicitly.

S3MATX kinds 4–10 carry a 1064-word bit-preserving RGBA8 input bank and original
textures. Header magic/size/required texture roles are validated. Attachment
patches local IDs; shader addressing rebases them after actor/board/world merges.
Public synthetic tests cover exact equation rewrite/refusal, unknown inputs,
required maps, raw channel preservation and scene texture rebasing.

## Validation on 2026-10-26

MSVC Release full build in `build-vulkan-debug`, glslc Vulkan1.3 `-O -Werror`:
pass. CTest 43/43 pass. Two synthetic adapter tests pass, plus four shader-reader
tests. All six real equation-body roundtrips pass; 43 private sidecar entries.
Native and approximate paused University captures at tick180, 1280x720, five
frames: both clean shutdown and zero validation messages. Pixel differences
are confined to the character/board bounding box (556,0)–(722,595), 65,513 pixels;
world pixels outside it match exactly. Private captures: `character-native.png`
and `character-approximate.png`. No Xbox hardware comparison was performed.

An initial shader build rejected a wrapper sampler function; macros now keep
sampler construction at the builtin call. Initial captures also exposed an
uninitialized SampleMask on non-native paths; initializing coverage in main
fixed the world speckling. Those failures are resolved and captures were rerun.
