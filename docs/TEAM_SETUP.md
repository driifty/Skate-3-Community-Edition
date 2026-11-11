# Teammate setup

Use current main plus the private build-input bundle. The bundle contains the
existing generated CPU/GPU code and runtime assets; no IDA or Rust is needed
for this route. It is deliberately separate from Git.

## Fast path (same tested viewer)

Requirements: Windows x64, Visual Studio2022 C++ tools with CMake, Vulkan SDK
(including glslc), and Python3.10+. Clone/pull main, then from the C++ root:

```powershell
python -B tools/private_build_bundle.py import --zip "D:/Downloads/skate3-build-inputs.zip"
.\BUILD_VIEWER.cmd
.\VIEW_SKATER.cmd
```

Import verifies every SHA256 before writing. Different existing inputs are
refused; use `--replace` only to deliberately replace an older bundle. It writes
only ignored private/, src/generated/ and work/retail-ui/ inputs. The importer
never extracts over repository source. Match the bundle's source checkpoint to
the current handoff when updating physics; a bundle is not automatically valid
for future physics revisions.

Bundle schema 2 (11 November; the importer refuses older packs, so import a new
one with `--replace`). The game reads the retail `.big` files directly now, so the
pack carries those unchanged instead of converted copies (rule: AGENTS.md, list of
what is still converted: research/RETAIL_DIRECT.md). It is about 4.5 GB, almost
all retail game files. What it holds (tools/private_build_bundle.py):

- src/generated: the generated physics transcriptions and the three native shader
  includes (world_native.glsl regenerated on 10 November) with their program tables.
- private/game-data: the retail files from the game's data folder, unchanged:
  big/{db, miscboot, miscload, scene, shaders_final, fedynamic}.big,
  content/worldDIST_*.big, the proxy*_100_Proxy.big, createacharacter.big,
  livingworld.big, marquee.big, missions.big, parkassets.big, worlddmo.big,
  content/global_locators and content/world, anim/cac_edit_{male,female}.abin,
  and the DLC packs as dlc/<hash>/<name>.big. The viewer finds them from the
  repository root: every world, world objects, Edit Skater (set, parts, poses,
  thumbnails, the skater photo), menus, missions and parks.
- private/stock/data/{anim,state,joystick,camera} and private/joystick: the
  graph skater's stock banks, stategraphs, PATs and camera shakes from the recomp
  installation.
- private: the skater / board / camera profiles and materials, the TU3
  menu-table image (menu/tu3-mapped.bin), menu tables and team logos, missions and
  mission data, HUD trick names, the pros, and the living world's packed paths,
  census, navmesh, rain, roads and its peds / vehicles / AI skaters (with the
  pedestrians' low-detail models).
- work/retail-ui: the retail front-end assets.
- private/third-party/lua-5.1.5: the Lua source the missions runtime builds from.
  BUILD_VIEWER.cmd then configures with SKATE3_BUILD_MISSIONS=ON (the deck viewer
  needs it) and points the stock / scoring tests at the imported data.

Converted inputs the game no longer reads are no longer exported: University.skate
and the other maps, retail-sky, *.s3frames, the CAS clips / set map / thumbnails,
parks, startup audio, the old deck / ollie profiles. VIEW_SKATER.cmd runs
University from the retail world .big without a University.skate and passes
`--game-data private/game-data/big` as the playtest does (without it the park
dropper, park templates, world objects and the Replay Editor's shakes look in
../data, and a DLC world like Zen can crash while loading). Saves, the
source machine's own skater and team, park layouts, previews, caches and the
converters' json / png sidecars are never included. No M: drive, sibling Rust
install or TEMP shader cache is needed to play.

On the source machine, `MAKE_PACK.cmd` (repository root) makes the bundle for the current
commit as private/sharing/skate3-build-inputs-<commit>.zip. It runs:

```powershell
python -B tools/private_build_bundle.py export --zip private/sharing/skate3-build-inputs.zip --game-data "OWNED/game/data" --joystick "INSTALLED/assets/private/stock/data/joystick" --exe-image "TU3/tu3-mapped.bin" --dlc "XENIA/Skate_3_DLC/454108E6/00000002"
```

Existing archive outputs are refused. This is a private local package; it is not
uploaded by the script and does not contain compiler binaries or build outputs.
Original game data/generated game code stay ignored, rather than forcing them
into every Git checkout. Source, generators, tooling and documentation are on main.

## Regenerate native GPU shaders from owned inputs

For renderer changes, install Python/Pillow and the Vulkan SDK's spirv-cross,
spirv-dis and spirv-val tools. Provide the read-only Rust tooling checkout and
its prepared installed assets/private export:

```powershell
.\SETUP_NATIVE_SHADERS.cmd -GameData "OWNED/game/data" -RustRoot "C:/dev/skate3-rust" -InstalledPrivate "INSTALLED/assets/private" -Python "C:/Python/python.exe" -Build
```

This bootstraps the existing ReXGlue/Xenia translator, translates/validates owned
shaders_final.big, exports fresh local character inputs, generates all native
includes and the paired character sidecar, then optionally builds/tests. It
backs up previous generated outputs under private/shader-setup/ before installing
new ones. Rust source and original game files are not modified. Full translation
is cached outside Git under system TEMP; its location is printed.

`-ShaderBundle PATH` reuses a previously validated shader-math directory and skips
translation. `-Translator PATH` uses an already-built translator. Regenerating GPU
shaders does not recover the CPU transcriptions or board/animation assets; import
the bundle first, or regenerate those separately with tools/listing_transcriber
and the existing physics/asset export workflows. See its README and HANDOFF.md.

Sky regeneration (already included in the private bundle):

```powershell
python -B tools/prepare_retail_sky.py "INSTALLED/assets/private/native-skies/University.json" private/retail-sky/University.s3skater
```

It refuses an existing output. Use a new private filename when comparing.

## Validation

Five synthetic bundle tests cover byte preservation, repeat import, unsafe paths,
corruption and conflicting existing files before writes:
`python -B tools/test_private_build_bundle.py`.
Shader setup was exercised against current owned exports; regenerated runtime
includes/character bank were byte-identical to the shared inputs. Game-derived
files remain excluded from Git. Render/physics parity limitations remain in the
shared handoff; this workflow reproduces the current candidate, not verified Xbox parity.

Source-only build verification: a separate checkout plus the bundle built
successfully and ran the physical skater/menu/native renderer using private
joystick/BIG paths with zero Vulkan validation messages. All43 available suites
passed (41 initial, plus2 stock tests after portable test-path setup).

## World-frame and water inputs (27 October update)

The current native world shader uses64words/material; regenerate it together
with the current C++ source. Do not mix an older shader ZIP with newer source.
The bundle tool includes private/University.s3frames and private/retail-water.s3water
when present. They are game-derived private inputs. Regeneration from owned data:

```powershell
# BUILD_VIEWER.cmd also builds the world-frame extractor.
build-vulkan-debug/viewer/assets/Release/skate3_world_frames.exe "OWNED/game/data" "MAP/University.skate" private/University.s3frames
python -B tools/prepare_retail_water.py "OWNED-TU3-mapped.bin" private/retail-water.s3water
```

Both tools refuse an existing output. The water extractor rejects a different
image/table hash; the frame sidecar is tied to its converted geometry. See
[world rendering notes](rendering/WORLD_FIXES_WATER.md) for evidence and limits.
