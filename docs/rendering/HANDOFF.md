# Rendering workstream: handoff

Paste the prompt below into a new Claude Code session (or give it to a new
developer). It is self-contained; the linked docs hold the detail.

---

## Prompt

You are continuing the **rendering / visual asset** workstream of a fresh C++20
Skate 3 implementation targeting **Xbox 360 Skate 3 TU3, Easy difficulty**.
The goal is a **1:1 parity renderer, built in C++ and Vulkan**, that matches the
original game's renderer. Gameplay accuracy comes first, and another developer
owns physics.

**Repository and checkouts**
- GitHub `l-S4M-l/skate3-cpp`. Physics developer's checkout:
  `G:\Skate 3 recomp\skate3-cpp` (on `main`). **Never work there.**
- Rendering worktree: `G:\Skate 3 recomp\skate3-cpp-renderer`. Current branch:
  `feature/materials-shaders`, based on `main` @ `efb6484`. Commit with
  `git -c user.name=frdri -c user.email=frdriifty@gmail.com commit ...`
  (no global identity is configured). Never force-push or rewrite history.
  Merge to `main` only when the user asks, by fast-forwarding `origin/main`.
- You own `viewer/`, `renderer/`, `assets/`, `tests/rendering/` and
  `docs/rendering/`. Do not change physics/collision sources, headers or tests,
  or their expected results. Ask before touching shared files. The root
  `CMakeLists.txt` already has the opt-in `SKATE3_BUILD_VIEWER` option.

**Toolchain (this machine)**
- Visual Studio 2026: generator `"Visual Studio 18 2026"`. CMake is bundled at
  `C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin`.
- Vulkan SDK 1.4.363 at `C:\VulkanSDK\1.4.363.0`. Export `VULKAN_SDK` in each
  shell. GPU: RTX 3070.
- Build: `cmake -S viewer -B build-viewer -G "Visual Studio 18 2026" -A x64 -DSKATE3_GAME_DATA_DIR=G:/Skate_3/data`,
  then `cmake --build build-viewer --config Release` and
  `ctest --test-dir build-viewer -C Release`. Expect 4/4 suites passing.

**Local data (never commit, never redistribute)**
- Original disc data: `G:\Skate_3\data` (`big/shaders_final.big`, `big/db.big`,
  `content/worldDIST_*.big`).
- Converted Rust-engine maps:
  `G:\skate3rust-windows-x64\skate-3-rust-engine-experimental\skate-3-rust-engine-experimental\data\installations\e0da52f972fb4090b1d3b81b43e274c7\maps\*.skate`.
  A copy is at `private\University.skate` (git-ignored), and
  `private\University.s3collision` is there too.
- References: Rust engine `G:\Skate 3 recomp\skate 3 recomp` (GPL-3.0; may be
  ported with attribution). ReXGlue SDK
  `G:\Projects\skate3recomp\third_party\rexglue-sdk` @ `7eb0faf` (BSD-3, Xenia
  portions). Skate3Recomp `G:\skate3recomp-2.0.2` has **no licence: read only,
  never copy**. The Skate 1 source is unlicensed EA code: **do not use**.
- The project licence is **GPL-3.0** (chosen by the user). A root `LICENSE`
  file is still pending the repo owner's agreement.

**Decisions already made by the user**
- Vulkan API. Use Opus for hard work and Sonnet subagents for routine,
  well-specified tasks.
- Parity is judged at native **1280x720**. Higher resolutions must render
  **every pass natively** at that size, never as an upscaled 720p image
  (`RenderResolution`: `parity_720p` / `match_output` / `fixed`).
- The parity reference is the user's **ReXGlue-based recomp**, plus their own
  knowledge of the game. Reuse ReXGlue's BSD-3 translator with attribution.
- Rebuild the shaders by running the **original** Skate 3 shaders, translated
  to SPIR-V locally from the user's disc. Hand-written shaders are labelled
  approximations only.

**State of the work: read these first**
- `docs/rendering/README.md` (status index), `VIEWER.md` (build, run,
  controls), `COORDINATES.md`.
- `VISUAL_ASSETS.md`, `ATTRIBULATOR_MATERIALS.md`, `SHADER_RECOVERY.md`
  (research, with file:line evidence).
- `SHADER_REBUILD_PLAN.md`: the plan and the **status table**. Start here.
- `TRANSLATOR.md`: vendored translator status (if present).

**Done so far**
- Vulkan 1.3 viewer: collision view, textured University from `.skate`
  (basic albedo × lightmap stand-in shading), decals, picking, screenshots,
  resize/validation tests, parity/native resolution.
- Readers in `assets/`:
  - `.skate` package, including decoded retail material blocks;
  - zlib;
  - EB BIG v3 / RefPack / chunkref;
  - Attribulator VLT, plus material → effect / pass / `m_params` / samplers
    (byte-identical to `vlt.py`);
  - Xbox 360 shader objects (CTAB, literals, descriptor, control-flow walk,
    fetch slots); all 392 programs parse.
- Tools: `skate3_skate_inspect`, and
  `skate3_shader_inspect <data> [--shader N | --materials map.skate]`, which
  shows, for every University material, the program and the source of each
  constant.

**Also done since the first handoff**
- Vendored translator (`renderer/third_party/rexglue_shader`,
  `skate3_xenos_translate`): all 261 PS / 131 VS translate and pass `spirv-val`
  with scalar block layout (TRANSLATOR.md).
- Native RX2 world reader (`assets/rx2_world.*`, `skate3_rx2_inspect`):
  University matches the `.skate` exactly (8,546 meshes, 1,645,617 tris).
  Vertex declarations (7 in University) are mapped to VS fetch slots, and float
  params (`embeddedDecal`, `exposure`) decode correctly (RX2_WORLD.md).
- Decals blend like the original `decalenvironment_defaultPS`:
  `lerp(diffuse², decal², decal.a)`.
- Physics testing: the embeddable `skate3_debug_viewer` library, debug draw,
  body snapshots, follow camera and the `skate3_physics_debug_demo` template
  (PHYSICS_TESTING.md).

**Next steps, in order**
1. Vertex-fetch patcher: write format, offset and stride from the RX2
   declarations into each VS `vfetch` (the bit layout is in TRANSLATOR.md and
   RX2_WORLD.md). Validate against patched microcode dumped by the recomp
   (`dump_shaders`), then confirm the translated VS contains vertex loads.
2. Use native RX2 data instead of `.skate` for the visual map; decode texel
   data (BC formats, Xenos untiling, original mips).
3. Add a skater/board to the physics viewer when the physics owner is ready to
   publish those bodies; agree the snapshot conventions with them.
4. Runtime path: guest-memory SSBO for vertices; float/bool/fetch constant
   UBOs filled **by CTAB name** (`i_<role>` textures, `i_<param>` floats,
   `m_params` from the Attribulator, `g_*` frame globals, literals); texture
   fetch constants from RX2 texture info; draw `environment.default` with the
   original shaders on one University district.
5. Recover the frame globals (camera, fog, light, CSM, `g_envattributes`) and
   per-pass render state (blend, alpha ref, cull, z, bias): TU3 reverse
   engineering from the string anchors in `ATTRIBULATOR_MATERIALS.md` §4, or
   capture from the recomp.
6. Validate against the recomp in emulated mode
   (`skate3_native_render=false`): per-draw, then 1280x720 frame diffs. No
   parity claims before this passes.

**Rules**
- Never commit or upload game bytes or derivatives: shader objects,
  microcode, SPIR-V translated from them, disassembly, captures, decoded
  textures, `.skate` files. Keep them in git-ignored `private/` or `build-*/`,
  or in temp folders.
- Clearly distinguish RECOVERED behaviour from INFERRED/approximated
  behaviour in code and docs.
- Keep commits small; no broad formatting; physics floating-point settings
  stay untouched.
