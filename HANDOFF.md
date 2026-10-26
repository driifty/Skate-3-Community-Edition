# Shared Codex / Claude handoff

Format version: 1
Updated: 2026-10-26
Updated by: Codex
Checkpoint: Drifty menu/MSAA integrated and validated with local renderer fixes

## 1. Active task and user instructions

Current task: integrate origin/playtest/pause-menu-plus-main (07756a5), which
already contains feature/pause-menu-challenge-map (b5c41a0), test the combined
renderer/menu, push main and remove verified merged branches. Preserve all local
hair/UV/color/camera changes and private artifacts.

User corrected hair mapping: it has two UV sets and supplied a reference image.
Native hair alpha now uses the second stream; diffuse/normal retain the first.
Then user requested L cycle low/standard/free (confirmed) and supplied matching
renderer comparison shots. Cycle implemented. Recipe color/tint-order issue
corrected; full lighting mismatch remains (see CHARACTER_INPUTS.md).
Latest user close-up showed hard hair cutout. Native hair now uses two opposite-
cull alpha-blended color passes, no fixed0.5 cutoff/depth writes. See HAIR_COVERAGE.md.
The previous shader work was pushed at the user's request as7a9186d. This hair
fix, camera/color and coverage work are captured in this integration checkpoint.
User now authorizes merging Drifty menu/MSAA, publishing main and deleting
branches only after ancestry verification.
Stay on main, preserve teammate work.
No RPCS3 access: only the user-supplied reference image was inspected.
Rust references stay read-only. Native data/listings are private; generated game
shader code is ignored in src/generated. No claim of Xbox hardware parity.

## 2. Repository and working tree

Repo M:/Skate 3 Modding and saves/Native build/skate 3 cpp, main HEAD7a9186d.
Claude steps14–18 and the native shader integration are committed/pushed.
Hair edits: tools/glb_to_skater.py, tools/test_glb_to_skater.py, map.vert/frag,
rendering tests, rendering docs, memory and this handoff. Private active character
bundle regenerated; old bundle retained as skater-skinned-before-uv2.s3skater.
Additional current edits: viewer/src/debug_viewer.cpp, tools/deck_viewer/main.cpp,
export_character_inputs.py, generate_character_shader.py, new
test_character_recipe_colours.py and CHARACTER_INPUTS.md. Active private native
profile now has53entries and uses original diffuse + matched recipe RGB.
Latest uncommitted hair-pass edits add SkaterMaterial.hair_passes, private bank
word11, VisualMapData.hair_indices/range and two Vulkan PSOs. Tests and docs
updated. All existing uncommitted camera/color/UV work is preserved.
Prior detailed physics checkpoint archived as
private/handoff-before-shader-math-20261026.md; resume research/PHYSICS_RETURN.md.

The preceding committed changeset includes the offline shader reader and live character adapter:
renderer shaders/CMake/Vulkan descriptors, asset input sidecars, visual map
rebasing, viewer/deck hookup, tools/shader_math.py, export_character_inputs.py,
generate_character_shader.py and tests, rendering docs, memory and this handoff.
No physics implementation edits. Git confirms native GLSL/data ignored.

## 3. Implemented state and evidence

Menu/MSAA integration: preserved local work in5d137ff; merged Drifty playtest
07756a5, which contains feature b5c41a0. Vulkan conflict resolved by retaining
scene/MSAA selection plus hair culling/blending options. Scene defaults4x in
Deck/Skater; UI/blur remain1x. Start/Tab opens the retail menu. --no-aa opts out.
Added tools/prepare_pause_menu.py; prepared1212 original FE files (70MiB) under
ignored work/retail-ui. No game data or generated shaders staged.

Latest: HAIR_COVERAGE.md. Existing S3 recomp explicitly uses two opposite-cull
hair color passes; independent S2 reference agrees but also has a depth-only
pass, which was not transferred without S3 evidence. Hair no longer uses the
GLB MASK cutoff or opaque depth-writing pipeline. Shader alpha blends across
back-facing then front-facing surfaces in preserved mesh order. Both static
and dynamic actor paths handle the isolated hair index range/base correctly.
This is REFERENCE state evidence, not a newly recovered S3 CPU constructor.
No guessed dither pattern or MSAA state added; original shader ALU is unchanged.

Current milestone: CHARACTER_INPUTS.md. L cycles low→standard follow→free→low;
F/follow(nullopt) correctly detach Low. Existing tuning/smoothing retained.
S3 customization-v6 recipe has13color records, three selected pairs match
Arm/Hair/Rostral. Base/highlight floats now feed separate instance colors and
original decoded diffuse overrides the old baked GLB texture on the native path.
This avoids squaring/quantizing dye and losing highlights. Shader ALU unchanged.
S3 recipe bytes/IDs recovered; same-name uniform mapping follows Skate 2's
material admission and is INFERRED until S3's CPU upload writer is checked.

Hair correction: docs/rendering/HAIR_UVS.md. Native PS instruction10 samples
tf5/i_alpha with r0.zw; diffuse/normal use r0.xy. Legacy installed GLB omitted
TEXCOORD_1. Converter now retains it or recovers it from the exact owned RX2 via
the existing read-only parser, requiring primary UV/topology correspondence.
Hair missing UV1 is refused. Character lightmap_uv storage holds signed UV1;
separate varying avoids the map's abs convention. Shader bridge packs both
distinct pairs, leaving native equation bodies unchanged. All794hair pairs exact;
all bundle bytes outside secondary-UV slots unchanged. Hash proof stays private.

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
private/character-native.s3matx (53entries), character-native.json (proof/hashes),
character-native-inputs.json. Default entry remains VIEW_SKATER.cmd.
--approximate-character selects previous shading. First generation requires
CMake reconfigure; a binary without native include reports approximation.

## 4. Validation and reproduction

Integrated build: full MSVC Release build-vulkan-debug passes; CTest43/43 pass.
Asset executable1472checks, including owned crossbar/Challenge Map flows.
Deck menu-open captures with4x and --no-aa1x both run120frames with validation
enabled and zero messages. Scripted demo A at frame100 opens Challenge Map,
renders its authored map/glyphs and exits clean at220frames (demo validation
layer not enabled). Menu still has documented host/progression/blur limitations.
User authorized push to main and deletion of both source branches only after
ancestry verification; inspect actual Git/remote state on continuation.

Latest: full Release build of build-vulkan-debug passes; CTest43/43 pass.
Rendering tests951checks; Python adapter2/2 includes hair tagging; six native
equation roundtrips exact. Hair blend capture at University tick180, five frames,
standard camera: zero validation messages;360changed pixels confined to hair.
private/hair-alpha-blend.png; prior baseline character-recipe-colors.png.
Current private profile53entries; previous profile retained as
character-native-before-hair-passes.s3matx. See HAIR_COVERAGE.md for hashes.

Current camera/color build: fresh MSVC Release deck viewer succeeds. CTest43/43
passes; two recipe/bank tests, two adapter tests, three UV tests pass. Six real
equation roundtrips remain exact. Five-frame paused standard-camera capture
character-recipe-colors.png: zero validation messages, 7930changed character
pixels versus hair-after.png. Live UI observed low, follow7 and free; user input
intervened, so viewer was left under user control. Return-to-low branch reviewed,
not independently UI-exercised. No physics source changes.

Hair fix: fresh MSVC Release deck viewer/rendering test build, CTest43/43 pass.
Three synthetic Python UV tests pass. Paused standard-camera University tick180,
five frames: hair-before.png / hair-after.png each zero validation messages.
491pixels change only within hair bbox(633,152)–(674,196). Reproduction and
RX2 parser/model-root arguments in HAIR_UVS.md. Physics untouched.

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

Hair state: actual S3 CPU effect constructor/stencil/depth-only pass, sampler and
MSAA still require verification. ReXGlue alpha-to-mask support alone does not
prove this hair enables it. Current two-pass blend follows existing S3 reference;
renderer remains1sample, so no original dither/sample-pattern parity claim.

Native equations are recovered; full input pipeline is not. Explicit bridge:
original diffuse plus recipe colors (S3 CPU mapping pending), transparent decals, opacity1,
authored-default SH (native per-instance producer/row mapping unverified),
white shadow maps/zero shadow matrices (disabled), HOST UV-derived tangents,
authored secondary UVs now retained, existing repeat/aniso sampler and unsigned
RGBA/zero exponent fetch state. Native VS/skin layout, recipe uploads, shadows,
AO and final target gamma remain. Native diffuse alpha now comes from original.
The jeans remain lighter in the supplied comparison: actual frame exposure and
world SH probe ownership, authored tangent basis and shadows need recovery.
Do not tune a constant to hide it; default exposure is not a live frame capture.
All131translated VS programs still have placeholder vertex fetch formats.
World/glass stand-ins remain unchanged. No guessed physics tuning added.

Resolved failures: initial GLSL sampler wrapper rejected by glslc; replaced with
builtin-call macros. Initial captures speckled due undefined SampleMask on other
material branches; main now initializes it on every path and captures are clean.
Scoped C++ writes/builds require escalation in this workspace; no permission
change requested. Base media1488D4E4 versus update5C087C2C and post-loader
signature warning remain unresolved. No hardware-verified Xbox parity.

## 6. Next actions, in order

1. Recover actual character VS fetch declarations/tangent frame
   and S3 instance CAC/SH/fade/frame-exposure producer. Trace original shader inputs rather than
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
