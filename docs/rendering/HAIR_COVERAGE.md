# Hair coverage passes — 2026-10-26

User supplied close-ups showing the original's soft hair boundary and our hard,
faceted cutout. RECOVERED current bug: the C++ native branch discarded hair
alpha below the GLB's inferred 0.5 cutoff, wrote depth and disabled blending.
UV1 and alpha texture sampling were already corrected; that alone could not
restore continuous strand coverage.

REFERENCE evidence: the existing Skate 3 recomp explicitly draws the same hair
shader twice with opposite culling, SRCALPHA/INVSRCALPHA blending and no depth
writes. Its comment identifies cac_hair.xml default passes0/1. See
[skate3_native_scene_gpu.cpp](https://github.com/mchughalex/skate3recomp/blob/main/src/skate3_native_scene_gpu.cpp),
hair PSO creation and transparent submission. This was already available in the
local read-only reference mirror; no code was copied from the unlicensed repo.
The independent Skate 2 reference documents the same blended hair color passes
and an additional depth-only pass. The latter is NOT transferred by assumption.

TU3 shader evidence: cac_hair_defaultPS outputs sampled i_alpha(UV1).r times
instance opacity; its native instruction body contains no fixed0.5 cutoff or
ordered dither. ReXGlue's host epilogue can implement GPU alpha-to-mask if guest
state enables it, but that support does not prove this material enables it.
Bounded image/string/xref searches did not recover the S3 effect-state builder.
Therefore the two color passes are REFERENCE-derived; actual S3 constructor,
stencil/depth-only pass, sampler state and Xbox MSAA remain unverified. No Bayer
pattern or guessed alpha-to-mask offsets were introduced.

Implementation:

- Generated private bank word11 selects the hair pass route for the four known
  original hair pixel families. Loader rejects unknown route values. No S3SKTR
  wire-layout change or game data in Git.
- In-memory hair materials override the GLB MASK classification. Their triangles
  occupy a separate mesh-ordered index range, excluded from opaque/generic blend
  ranges; no triangle sorting or duplication in the stored buffers.
- Two Vulkan pipelines blend RGB with original strand alpha, depth test on and
  writes off. Far-facing surfaces draw first, then near-facing. Under this
  renderer's CCW frame these use FRONT culling then BACK culling. All1,148 source
  hair triangles have geometric cross products aligned with authored normals.
  Engine cull names must not be copied without mapping coordinate conventions.
- Static and CPU-skinned character paths use the same two-pass range; the
  dynamic path preserves its shared model-buffer base offset.
- Hair bypasses the inferred fixed cutoff and retains original shader alpha.
  Original generated ALU bodies, UV1, recipe color and all physics stay intact.

Validation: full MSVC Release build in build-vulkan-debug passes, including all
viewer consumers of the extended scene layout. CTest43/43 passes. Rendering
suite951checks includes profile route, exclusion from other draw lists, mesh
order, index boundaries and dynamic base. Python adapter tests2/2 pass including
hair route tagging. Six real native equation reverse-rewrites remain exact.
Controlled University tick180 standard-camera five-frame capture
private/hair-alpha-blend.png: zero validation messages. Compared with the prior
character-recipe-colors.png,360pixels change only within hair bbox
(632,156)–(673,198). Private profile remains53entries; previous profile retained
as character-native-before-hair-passes.s3matx. SHA256 of active profile:
7d3faa142515b9f9d692cffd9259fbcc50fca8cadf8147e0a8c83dc615cc1024.

This resolves the definite hard-cutout error, not all original render state or
lighting. Renderer remains1sample; no Xbox/PS3 sample-pattern parity claim.
Base-XEX/TU3 media identity/signature warning remains unresolved.

## Hair depth pass — 2026-12-01 (HOST)

User 2026-12-01 (a close-up of a dyed cut from behind, strands of the far side
drawn over the near ones): "rewrite the shader so it actually does zdepth
checks on hair so they dont overlap". The two blended passes above write no
depth, so within the hair the card drawn later in the mesh wins wherever two
overlap, whichever is in front.

HOST change (`vk_renderer.cpp` `hair_passes`, `map.frag` "hair depth"): the
hair range is drawn three times.

1. Core: the char blend pipeline with depth write (the cac_alpha one, unculled),
   push constant `mode.w = 2`: map.frag discards hair alpha below 0.7 and draws
   the rest opaque, so the strands' solid part lays depth.
2. and 3. TU3's two blended passes as before (far faces, then near), now with
   a strict depth test (GREATER, reverse-Z): they draw only in front of that
   core, i.e. the soft edges and any card in front of another's strands; the
   core itself is not blended over again.

HOST diagnostic `SKATE3_HAIR_CORE=0` leaves the core pass out (the A / B). Not
TU3: the original keeps its two-pass blend; this trades its order dependence
for an opaque core at alpha 0.7 and up. The shadow pass is unchanged.
