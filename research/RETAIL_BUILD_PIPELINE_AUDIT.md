# Retail build pipeline audit (2026-11-02)

Goal (user): when the port is finished, the user selects their Skate 3 ISO or
`default.xex` and the C++ rewrite builds and prepares everything it needs from
those retail files. This audits how far the current tree is from that, with a
focus on the audio work done on 2026-11-02. No code was changed by this audit.

## What exists today

| Piece | Source of truth today | Status |
| --- | --- | --- |
| Disc extraction, edition check | Sibling `skate 3 recomp/tools/asset_pipeline/install.py` (ISO via pinned `extract-xiso`, or `default.xex`; SHA fingerprint; versioned groups core/hud/character/environment/audio/maps; staged atomic install with receipts) | Works in the Rust repo. **No C++ equivalent.** |
| TU3 image `tu3-mapped.bin` | `tools/xex_dump.cpp` (ReXGlue SDK applies the sidecar XEXP to `default.xex`) | Needs the **TU3 title-update file**, which is not on the disc, plus a ReXGlue SDK build. Manual. |
| Generated game code `src/generated/*.inc` | `tools/listing_transcriber/transcribe.py` from ReXGlue listings of the TU3 image under `research/private/tu3` | No IDA needed, but listing generation is manual and not wired to an installer. |
| Maps (`University.skate/.s3frames/.s3collision`), deck/board, skeleton/rig/clips, materials | Converted intermediates, largely from the Rust pipeline or one-off tools (`retail_board_export.py`, `glb_to_skater.py`, `board_native_frames.py`, ...) | Several runtime files have **no generator in this repo** (`.s3deck`, `.s3rig`, `.s3skel`, `.s3clips`, `ollie.s3pose`). The loader itself labels `.skate` "CONVERTED INTERMEDIATE - not the parity asset path". |
| Menus, missions, HUD, living world, sky, water, shaders | `prepare_pause_menu.py`, `mission_data/export.py`, `hud_data/export.py`, `livingworld/*`, `prepare_retail_sky.py`, `prepare_retail_water.py`, `generate_*_shader.py` | Individual scripts, run by hand. |
| Moving built inputs between machines | `tools/private_build_bundle.py` (export/import of ignored inputs) | A transport, not a builder: it copies what already exists. |

## Audio specifically

**Already compatible (read straight from retail files at runtime):**
`data/audio/audiofiles.big` (every Splice `.bnk` and AEMS `.abk` patch tree),
`data/big/db.big` (all tuning: collision materials, grind rows, foot-catch soft
sets, dark-landing IDs, board-slide tuning, AudioSurfaceMap incl. the new
grind-material word 4, sense-of-speed values), `data/audio/MixMapSK8.mxb`. The
runtime finds these from `--game-data <...>/data/big`. Everything traced in
IDA this session was turned into either code or a runtime `db.big` read; IDA
is research-only and is not needed to build.

**Not yet compatible:**

1. **Decoded sample folders** `private/game-audio/<bank>/<slot>.wav` (grains,
   collision-banks, sk8_foley, flip-tricks, cloth-tricks, grinds, foot-drag,
   squeaks, wheel-skid, footsteps, ambience, regions, board-rolling,
   board-scrapes [new]). Each comes from a separate `prepare_*.py` run by hand,
   and each needs:
   - `vgmstream-cli` (third party; currently a local copy in `private/tools/vgmstream`), and
   - `skate3_big_extract.exe` at the hard-coded developer path
     `build-vulkan-debug/viewer/assets/Release/` (7 scripts).
   There is no single "audio" step and no list of required banks; a missing
   folder only shows as `... unavailable` at startup.
2. **EA audio decoding is external.** To build from game files alone, either the
   installer downloads a pinned `vgmstream` (as the Rust installer does for
   `extract-xiso`) or the C++ runtime decodes the retail SNR/XAS streams
   itself, so no WAV staging is needed at all.
3. **Hard-coded tuning that could be read from data:** the eEQChain bus-1
   ranges in `viewer/src/aems_eq_bus.hpp` (vault record `DA24A51DDC51EDF3`) and
   the Contacts tap ID tables are compiled in. `db.big` holds them; reading
   them at runtime keeps one source of truth.
4. **Provisional constant:** `kRollingCalibration` (-9 dB) in
   `viewer/src/grain_audio_output.hpp` is a clip-derived level, not retail
   data. It is clearly labelled, but it is not "built from the game".
5. Opt-in diagnostics (`SKATE3_AUDIO_CAPTURE`, `skate3_attrib_field_probe`)
   are developer tools and do not affect a retail build.

## Gaps to close for "select ISO/XEX -> build"

1. **One C++ installer entry point** (a menu or launcher step) that takes an ISO
   or `default.xex`, extracts with a pinned tool, checks required files and
   edition, and runs every preparation group in order into a staged folder,
   swapping it in only on success. Reusing the Rust installer's design
   (versioned groups, receipts, edition hash, atomic swap) is the shortest path.
2. **TU3 handling:** the target is TU3, so the user must also select the title
   update file, or the base disc build must be supported. Make this an explicit
   installer input with its own hash check; the base-XEX/TU3 identity warning
   stays open.
3. **Generators for every runtime file:** add producers for `.s3deck`, `.s3rig`,
   `.s3skel`, `.s3clips`, `ollie.s3pose` and the map package, or replace them
   with direct retail-format loaders.
4. **Code generation from the image:** automate TU3 image dump -> ReXGlue
   listing -> `transcribe.py` -> `src/generated/` as an installer group (or keep
   it developer-only and ship hand-ported code instead).
5. **Audio group:** one `prepare_audio` entry that extracts and decodes every
   bank the runtime uses (including `board_scrapes.abk`), with a manifest the
   runtime checks; resolve tool paths from the build, not `build-vulkan-debug`.
   Longer term, decode SNR in C++ and drop the WAV staging.
6. **Redistribution rule stays:** all extracted/converted data lands in the
   user's own install folder (`private/`-style), never in the repository or a
   shared bundle.

## Recommended order

1. Write a C++-side installer manifest: every runtime input, its producer
   script, inputs and tools (this file's tables are the start).
2. Add the TU3 input and the audio group first; they are self-contained and
   already almost scripted.
3. Then the asset groups that currently lack generators.
4. Finally fold the steps behind one "Select ISO / default.xex" button.

## Progress (2026-11-02, later)

- `tools/retail_paths.py`: finds `skate3_big_extract.exe` (`SKATE3_BIG_EXTRACT`, else the newest
  one under `build*/` or `work/*/`) and accepts `default.xex`, the game folder or `data/`. The seven
  audio prepare scripts now use it instead of the hard-coded `build-vulkan-debug` path.
- `tools/prepare_audio.py`: one entry point for the whole audio group (14 steps, including the new
  `board_scrapes.abk`). It checks every folder the runtime loads and writes
  `<private>/game-audio/prepare-audio.json` (archive and `default.xex` SHA-256, tool paths, per-step
  results, folder counts).
- Verified from scratch: `python -B tools/prepare_audio.py "G:/Skate 3 recomp/default.xex" --private
  work/prepare-test/private` ran all 14 steps with exit 0 in about 57 s. File counts match the live
  `private/game-audio` exactly, and the sampled WAVs are byte-identical. The only missing folder is
  `regions` (external input, as expected). The test output was deleted; its manifest is kept at
  `work/prepare-audio-test-manifest.json`.
- `tools/installer_manifest.json`: every runtime input with its producer, needs and status
  (retail-direct / scripted / scripted-external / manual / missing), as the installer's checklist.

## Progress: ISO and TU3 step (2026-11-02)

- `tools/prepare_game.py` is the installer entry point: `--iso` (extracted to `<private>/game` with
  extract-xiso, the sibling installer's pinned release `build-202505152050`, SHA-256 `fec88d03...`, downloaded once
  into `<private>/tools`) or `--game default.xex|folder` (used unmodified), plus `--title-update`. It checks
  the required retail files and runs the `tu3` then `audio` groups, writing `<private>/prepare-game.json`.
- `tools/prepare_tu3.py`: checks base `default.xex` (`c4872d72...`) and the TU package (`a3fcff1e...`)
  against `research/PARITY_STATUS.md`; extracts `default.xexp` with an independent STFS reader (Free60 format;
  read-only package single hash tables; contiguous files only) and checks it (`eb9ef910...`); stages
  `<private>/tu3/game/{default.xex,default.xexp}`; runs `skate3_xex_dump` if built, otherwise verifies the
  existing `tu3-mapped.bin` (`740f1780...`). A mismatch stops unless `--allow-unverified`. The base media ID
  vs public TU3 identity warning is recorded in `prepare-tu3.json`.
- Verified on the user's files (`--game G:/Skate 3 recomp/default.xex`, TU `TU_12K2276_...O3`): all four
  identities match, the package lists `default.xexp` and `data/webkit/EAWebkit.xexp`, and all 14 audio steps
  pass (exit 0). A wrong TU file stops with a clear message. Test output deleted.
- Not yet verified: the `--iso` path (no ISO on this machine; it also downloads extract-xiso, which was not run),
  and creating `tu3-mapped.bin` (no ReXGlue SDK / `skate3_xex_dump` built here).

## Progress: TU3 image creation (2026-11-02)

- Downloaded the official ReXGlue SDK `rexglue-sdk-0.10.0-win-amd64.zip` (v0.10.0, 44.8 MB, SHA-256
  `ad4485da853fbe932e9f5dbb643f9b5fe85dc73775ebbad4df6879fe6df0c11b`, verified) into
  `private/tools/rexglue-sdk/` (user-approved; never in the repo). Its CMake package provides
  `rex::system`/`rex::kernel` as aliases of `rex::runtime`, and `tools/xex_dump.cpp` builds unchanged:
  `cmake -S . -B work/rex-dump-build -DSKATE3_BUILD_REX_DUMP=ON -Drexglue_DIR=<repo>/private/tools/rexglue-sdk/win-amd64/lib/cmake/rexglue`
  then `cmake --build work/rex-dump-build --config Release --target skate3_xex_dump`. A new POST_BUILD step in
  `CMakeLists.txt` copies the SDK runtime DLLs (`rexruntime.dll`) beside the exe.
- `tools/prepare_tu3.py` now creates `tu3-mapped.bin` (dump `base=82000000 size=11b0000`, about 1.5 s). The full
  hash differs from the recorded `740f1780...` only in 34 bytes at 0x820005E4..0x820007EF (loader-resolved import thunk
  entries at the start of .rdata, inside the first page; the recorded image came from the earlier `rexglue-skate3` fork build). From 0x82001000 on it is
  byte-identical (body SHA-256 `2a7153dd...`), so the TU3 patch is applied and all code/data match. The check
  now accepts a full match or a body match and records both. An existing image is kept as `.bin.previous` when
  a new dump differs. The live `private/menu/tu3-mapped.bin` was not replaced.

## Progress: generated-code step (2026-11-02)

- `tools/ppc_listing/` (standalone CMake project): `skate3_ppc_listing mapped.bin base start end`, my own
  front end over ReXGlue's binutils-derived PPC/VMX128 decoder (GPL, not vendored), built from the
  `rexglue-skate3` fork's `thirdparty/disasm` (commit 7eb0faf). Its output is identical to the original
  `vmx_audit`. The SDK ships `disasm.lib` but not `dis-asm.h`, hence the source build.
- `tools/prepare_generated_code.py`: writes `research/private/tu3/{tu3-mapped.bin,tu3-image.json}`, takes
  function extents from `.pdata` (Xbox 360 entries: length in instructions, bits 8..29), and for leaf helpers
  without `.pdata` ends at the next `.pdata` start or direct `bl` target. It regenerates all 12 listings named by
  the 9 transcriber configs, transcribes into a staging folder, and only copies into `--out` (default
  `src/generated`) if all succeed.
- Verified: all 9 `.inc` files are byte-identical to the existing `src/generated`, both from the current image
  and from a fresh `skate3_xex_dump` image made from `default.xex` + the TU package.
- `prepare_game.py` now runs `tu3 code audio`. The `src/generated/*.glsl` shaders are a separate manual
  generator, not covered by this step.
- Previous note correction: the 34 differing bytes between ReXGlue builds are import-thunk entries at the start
  of `.rdata` (0x820005E4..0x820007EF), not PE header fields.

## Progress: asset generators (2026-11-02)

Correction to the first audit: most "missing" inputs do have producers.

- **Built from retail now, byte-identical to the live files** (`tools/prepare_physics_profiles.py`, installer
  step `physics`):
  - `phys_tpose.txt`: read straight from retail `data/big/miscload.big` -> `data/anim/OnBoard.abin` (SHA-256
    `30aa324d...`; PHYS_TPOSE kind-5 record at 11296, bone count in header word 12, 24 x 28-word bones). This
    replaces the old route through the Rust tooling's `physics-skeletons.json`.
  - `skater-drives.s3skel` (S3SKEL04): `skate3_skater_profile DB.big phys_tpose.txt`.
  - `board-v4.s3deck` (S3DECK04): `skate3_board_profile DB.big deck.s3deck`.
  - Tools: `cmake -S . -B work/physics-tools-build -DSKATE3_BUILD_PHYSICS_ATTRIB_TOOLS=ON`.
- **Truly missing:** the generator of the legacy `deck.s3deck` (S3DECK01: deck aggregate and inertia). Only
  readers exist in every local tree, so the installer uses the existing file as a seed.
- **Depend on the sibling installer + cargo** (Rust harnesses over its read-only data crates, reading its
  `ASSET_ROOT`): `skater-rig.s3rig` / `skater-parents.s3parents` (`tools/skater_rig_export`), `ollie.s3pose` /
  `ollie.s3clips` (`tools/ollie_pose_export`, `tools/ollie_clip_export`), and the map package
  (`University.skate/.s3frames/.s3collision`). That `ASSET_ROOT` is not on this machine, so they were not rerun.

## Progress: animation exporters ported (2026-11-02)

- C++ ports of the three Rust harnesses, in `tools/anim_export/` (root CMake option
  `SKATE3_BUILD_ASSET_EXPORTS`, with `SKATE3_BUILD_ANIMATION=ON`; build dir `work/anim-export-build`), using this
  repository's `animation/data` + `animation/playback` modules and `skate3_assets`:
  `skate3_skater_rig_export` (S3RIG01 + S3PAREN01), `skate3_ollie_clip_export` (S3CLIPS1),
  `skate3_ollie_pose_export` (S3POSE03; the small Rust helpers quaternion_basis / physics_bone_frame /
  transform_point / map_animation_parts / mass normalisation are copied with the same fused-op order; PART shapes
  read from `db.big` physics_skeleton_bones/default word 3).
- `tools/prepare_animation_assets.py` (installer step `animation`, after `physics`): extracts retail
  `miscload.big` -> `data/anim/OnBoard.abin` (`30aa324d...`) and `OffBoard.abin` (`4c7e33fd...`) and runs the
  three exporters with the live files' lists (clip roots B_OLLIE_G, B_OLLIE_A, R_ANTIC_OLLIE_N_0_INTO,
  R_ANTIC_OLLIE_N_0_CYC; 8 pose clips).
- Verified: `skater-rig.s3rig`, `skater-parents.s3parents`, `ollie.s3clips` and `ollie.s3pose` (1.36 MB) are all
  byte-identical to the live files. No Rust or cargo needed.
- Map package assessment: `.s3collision` (tools/export_collision) only wraps the retail RWCM collision archive and
  spawn, so it is a small port to read straight from the retail world archive. `.s3frames` comes from source RX2
  frames (producer to locate). The `.skate` render package is built by the sibling `build_map.py` inside Blender
  (`bpy`) with third-party importer add-ons. That is the largest remaining port and needs a native retail world
  loader.

## Mission pipeline provenance correction (2026-11-05)

The mission exporter is **not** an in-repo retail-only producer yet. `tools/mission_data/export.py` requires `--reference-root`; its README specifies sibling Rust-reference modules `tools/owned_game/big.py`, `tools/asset_pipeline/vlt.py`, and arena/volume readers. It does read the user's `db.big`, `missions.big`, and related retail archives, but that external parser dependency violates the project's ISO/default.xex + TU3-only build-input gate. `tools/prepare_game.py` has no mission export/packing step: its choices remain `tu3`, `code`, `physics`, `animation`, `audio`. `prepare_district.py` consumes the export and writes runtime `private/missions/<District>.s3mission`.

Corrected `tools/installer_manifest.json`: `private/mission-data/*`, the mission locator/spline exports, and district mission bundles now say `scripted-external`, with the dependency and missing installer wiring recorded. This is an audit-status correction, not a pipeline fix. Installer readiness remains open until the readers are made in-repo, mission export/packing is wired into `prepare_game.py`, and the full chain regenerates from clean retail inputs.

## Mission archive input closure check (2026-11-05)

- **RECOVERED from current source:** tools/prepare_game.py requires only default.xex, data/big/db.big, data/audio/audiofiles.big, and data/audio/MixMapSK8.mxb. Its supported --steps are tu3, code, physics, animation, and audio; it neither requires data/content/missions.big nor runs mission export/packing. An invocation can therefore pass the installer input preflight without the mission archive, and a successful installer run does not establish mission-content readiness.
- **RECOVERED exporter input closure:** tools/mission_data/export.py requires --reference-root, dynamically imports tools.owned_game.big and tools.asset_pipeline.vlt, and for spatial records imports arenas from the sibling tools/world-stream-inspect plus tools.asset_pipeline.map_volumes. The exporter opens big/db.big, scans every *.big beneath the supplied data root for schema/script/language records, then specifically reads content/missions.big, content/world*.big, and content/global_locators/**/*.rx2 for arenas, mission locators/splines and trigger volumes. These inputs and readers are outside the current prepare_game.py dependency graph.
- **RECOVERED in-repo final pack step:** tools/mission_data/prepare_district.py consumes the generated private catalog and writes private/missions/<District>.s3mission (currently S3MIS017); the packer does not replace or eliminate the external reader dependency upstream. The manifest marks mission exports and bundles scripted-external and records the missing wiring.
- **PROVISIONAL / required verification:** source inspection establishes the gap, but there is no fresh clean run of the entire mission chain from only a user ISO or default.xex plus TU3. The in-repo retail-based BIG/VLT/arena/volume producer and prepare_game.py integration remain required before mission pipeline buildability can be marked recovered. No runtime code/build/tests were changed or run in this audit pass.

## Mission runtime input load-site cross-check (2026-11-07)

- **RECOVERED from current host and bundle source:** `MissionHost` reads the district bundle (`private/missions/<District>.s3mission`) and also attempts to read `private/mission-data/world-mapinfo.tsv`; `tools/private_build_bundle.py` lists the TSV as an optional feature file and prints a missing-input warning when absent. The TSV has no producer in `tools/mission_data/export.py` or `tools/prepare_game.py`, and a repository search found only its consumer and bundle-list entry. It is absent in the current `private/mission-data/` data. `read_map_info` leaves the map table empty when absent, and `map_offset` then returns no location transform. Added an explicit **PROVISIONAL** manifest row rather than letting the external-export wildcard imply it can be generated.
- **RECOVERED from current host/tool source:** non-University district selection can load `private/missions/city-maps/maps/<District>.skate` when the corresponding `private/missions/city-maps/<District>.json` metadata exists. `tools/mission_data/prepare_city_maps.py` consumes retail `data/content/worldDIST_<District>.big` archives but imports `convert_map` from the sibling Rust/reference tree; it skips an existing output and is not called by `tools/prepare_game.py`. The current checkout contains the DownTown JSON and `.skate` package, so presence is verified but regeneration from only the user's ISO/default.xex + TU3 is not. Added these district packages as **scripted-external** manifest inputs.
- **RECOVERED objective-HUD row-type path (S3MIS017):** `tools/mission_data/prepare_district.py` now serializes the per-objective checkbox/fraction choice from `Hash_2B245EC6D20A64AA`; absent or values `<=1` preserve the TU3 constructor's checkbox default, while values `>1` select fraction/value. `missions/src/catalog.cpp` reads the new field and `MissionHost::objective_hud_model()` publishes it per row, removing the FTL-distance and `photo_univ_08` ID heuristics. The field's complete semantic name and fraction target/value producer remain unresolved, so this closes the row-layout input gap only. It does not fix the mission export's sibling-reader dependency or missing `prepare_game.py` wiring; the ISO/default.xex + TU3 installer gate remains open.
- **Open / PROVISIONAL:** `world-mapinfo.tsv` needs an in-repository exporter from retail world attrib collections (including inherited `tMapInfo` values), plus installer wiring and a clean-retail regeneration check. City map conversion needs an in-repository retail world parser and installer wiring. The current mission preparation pipeline therefore still has multiple runtime inputs not buildable from the user's supplied game files alone; the manifest now names the uncovered consumers and their status. No game/build/test was run.

## Mission HUD archive source-input cross-check (2026-11-07)

- **RECOVERED from current tool source:** `tools/prepare_pause_menu.py` usage requires `RUST_ROOT GAME_DATA NEW_OUTPUT`, adds the supplied root to `sys.path`, and imports `tools.owned_game.big.BigArchive`. It reads `fedata.big`, `fedynamic.big`, and `miscboot.big`, copying `data/fe/source/*` APT/CONST/GEO/RX2 records into `work/retail-ui/*`. Therefore the mission HUD/result movie output is **scripted-external**, not an in-repository retail-only producer, despite the source bytes being retail-direct.
- **RECOVERED from current host/tool source:** mission entry needs `hud2/actionoverlay2` and `challenge/challenge_signup`; `PauseMenuHost` passes both into `MissionEntryScreen`, whose constructor throws if either movie context is missing. It also loads `trickdisplay2`, `hudcentral`, `hudobjective2`, `huddistance`, `hudtimer`, `endchallenge_small`, and `challengefailed_small`; those screens are conditional and log/skip when missing. The generator's required-output list validates English tables, a font, `challengemap.apt`, and `map1024.rx2`, but none of these nine mission UI movies. So generation can succeed without the mandatory mission-entry movies and the game host can fail to initialize mission entry, while optional HUD/result components can silently be unavailable.
- **Open / PROVISIONAL:** port or replace the sibling BIG reader in-repository, wire the generator into the user ISO/default.xex + TU3 installation path, and add explicit mission movie presence checks. The manifest now records the external dependency and the missing output checks. No clean retail-only regeneration or runtime verification was performed.
## Mission world directory side-output manifest correction (2026-11-10)

`tools/mission_data/prepare_district.py` emits `worlds.tsv` beside the `.s3mission` bundle. `WorldDirectory::load` consumes `private/missions/worlds.tsv`; the build-input bundler packages the containing missions tree, but the installer manifest previously had only the district `.s3mission` row and did not explicitly identify this distinct runtime table. Added `private/missions/worlds.tsv` as **scripted-external**. Its producer still consumes sibling-exported base/DLC collection and locator data, and `prepare_game.py` still does not run that upstream chain. This records the missing input precisely; it does not close the ISO/default.xex + TU3 buildability gap. No clean regeneration or runtime test was run.
