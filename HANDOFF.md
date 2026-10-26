# Shared Codex / Claude handoff

Format version: 1
Updated: 2026-10-26
Updated by: Codex
Checkpoint: native character pixel equations integrated and validated; ready to test

## 1. Active task and user instructions

User switched to renderer work, asked to save physics position, then authorized
using the actual compiled shader math for characters. Implemented in C++.
User authorized committing and pushing this work on 2026-10-26. Stay on main,
preserve teammate work; no RPCS3 access.
Rust references stay read-only. Native data/listings are private; generated game
shader code is ignored in src/generated. No claim of Xbox hardware parity.

## 2. Repository and working tree

Repo M:/Skate 3 Modding and saves/Native build/skate 3 cpp, main baseline6a19cb1.
Claude steps14–18 were already committed. No commit made in this renderer task.
Prior detailed physics checkpoint archived as
private/handoff-before-shader-math-20261026.md; resume research/PHYSICS_RETURN.md.

This changeset includes the offline shader reader and live character adapter:
renderer shaders/CMake/Vulkan descriptors, asset input sidecars, visual map
rebasing, viewer/deck hookup, tools/shader_math.py, export_character_inputs.py,
generate_character_shader.py and tests, rendering docs, memory and this handoff.
No physics implementation edits. Git confirms native GLSL/data ignored.

## 3. Implemented state and evidence

See docs/rendering/SHADER_MATH.md and NATIVE_CHARACTER.md for exact scope.
Offline reader reuses existing ReXGlue/Xenia translator, not a new decoder.
All392programs (261PS+131VS) decompile/validate; named/raw equation aliases
reverse exactly. Private bundle:
C:/Users/manni/AppData/Local/Temp/skate3-cpp/shader-math-20261026-verified/.
Owned shaders_final.big SHA256:
aac10b1fd571b0a6a874e7c25dbcdad42ab85a42bb06f6941677172e3fa652ba.

Six actual current-appearance PS programs now run by default in Deck/Skater:
cac_cloth,cac_face,cac_hair,cacstamp_shift,cacstamp_skin,defaultcharacter.
Generator copies the translated equation bodies and changes only resource
names/interpolator references; exact reverse-substitution is asserted for each.
Translator host RT alpha/format epilogue is omitted; current render state owns it.
Native literal words remain exact; no extra old character ToneOut is appended.

Game material collections select effects/m_params and g_charattributes.default;
native raw AG normals/specular/alpha are separate from the old converted maps.
University sun/fog/default SH are exported with source hashes. Input-bank header
validates size/magic/required textures; stable program IDs avoid enumeration drift.
Actor→board→world merges preserve local texture IDs via bank self-ID rebasing.
Vertex descriptors/barriers permit texture reads from both VS and PS.

Generated private files: src/generated/character_native.glsl,
private/character-native.s3matx (43entries), character-native.json (proof/hashes),
character-native-inputs.json. Default entry remains VIEW_SKATER.cmd.
--approximate-character selects previous shading. First generation requires
CMake reconfigure; a binary without native include reports approximation.

## 4. Validation and reproduction

Fresh MSVC Release full build in build-vulkan-debug succeeds. CTest43/43 pass
(including new native bank/channel/rebasing tests). Two Python adapter tests
pass; four shader reader tests pass. Six real body roundtrips exact. glslc uses
Vulkan1.3 -O -Werror. Both native/approximate paused University captures tick180,
five frames,1280x720: zero validation messages, clean shutdown. World pixels
outside character bounding box match exactly; 65,513changed pixels confined to
(556,0)–(722,595). Captures private/character-native.png and
private/character-approximate.png. Final header-bit read cleanup rebuilt/rechecked:
private/character-native-final.png is pixel-identical, zero validation messages.
Rendering test executable reports939checks. Git diff --check passes; all generated
data remain ignored. No unresolved build/test failure. A sandbox TEMP cleanup
error in the Python reader tests was resolved by rerunning outside that sandbox;
all four tests pass. No source workaround was added for the environment issue.

Reproduction commands/paths in NATIVE_CHARACTER.md. Python here is sibling Rust
target/package-venv/Scripts/python.exe; always -B. Existing input/sidecar outputs
are refused; use new private paths then deliberately replace paired artifacts.
Vulkan SDK supplies glslc,spirv-cross,spirv-val,spirv-dis.

## 5. Open problems and failed checks

Native equations are recovered; full input pipeline is not. Explicit bridge:
baked diffuse appearance, unit CAC modulation, transparent decals, opacity1,
authored-default SH (native per-instance producer/row mapping unverified),
white shadow maps/zero shadow matrices (disabled), HOST UV-derived tangents,
UV0 repeated for secondary UVs, existing repeat/aniso sampler and unsigned
RGBA/zero exponent fetch state. Native VS/skin layout, recipe uploads, shadows,
AO and final target gamma remain. Baked diffuse alpha can differ from original.
All131translated VS programs still have placeholder vertex fetch formats.
World/glass stand-ins remain unchanged. No guessed physics tuning added.

Resolved failures: initial GLSL sampler wrapper rejected by glslc; replaced with
builtin-call macros. Initial captures speckled due undefined SampleMask on other
material branches; main now initializes it on every path and captures are clean.
Scoped C++ writes/builds require escalation in this workspace; no permission
change requested. Base media1488D4E4 versus update5C087C2C and post-loader
signature warning remain unresolved. No hardware-verified Xbox parity.

## 6. Next actions, in order

1. Recover actual character VS fetch declarations/tangent frame/secondary UVs
   and instance CAC/SH/fade producer. Trace original shader inputs rather than
   visually tuning constants. Replace explicit bridges only with evidence.
2. Recover shadow inputs/pass and target format/gamma; world shader families
   can reuse the same private translation adapter after their bindings are known.
3. Physics return: research/PHYSICS_RETURN.md. Physical COM, skinned rendering,
   stock ride/crouch/ollie/landing and VBR verification already exist. Native
   interpolation82D1DE08, SkeletonRootFrames82BE0318, graph/crossfades/IK next.
   HOST carrier/sequencer and native bind-pose5.74mm anchor issue remain.
   Preserve existing smooth camera/pose interpolation and physical COM pop feed.

## 7. Handoff update protocol

Keep seven v1 headings. Read AGENTS.md,PROJECT_MEMORY.md,HANDOFF.md and actual
Git/files first. Replace stale state; detailed proof lives in research/rendering
docs. Never commit generated game code/data. No commit/push without user request.
