# Christmas decorations (the `christmas` mod and the Christmas pack)

User request, 2026-12-05 (relayed by the CE main session): a Christmas mod with two placement modes like Drifty's Lamp Editor, Christmas
trees (a downloaded model) placed where you click, and hanging lights (pins, a wire with lights between consecutive pins, a natural
catenary dip frozen when placed, low-poly bulbs, splines for the wires). Everything placed saves to a file the user can send back; that
file is packed into a distributable mod that only draws the decorations. Player docs: docs/MODDING.md "Christmas" and "Christmas pack".

## Pieces

| Piece | Where |
| --- | --- |
| Placements file (format 1) and the hanging wire (catenary, bulb spacing, palettes) | `modding/include/skate3/modding/christmas.hpp` (header-only) |
| The built-in mod `christmas` (default on): which placements, publishes the district's, saves, the menu rows | `modding/src/builtin_mods.cpp` class `Christmas` |
| The Decoration Editor (free camera, crosshair, toolbar, undo, remove) | `modding/src/christmas_editor.hpp` |
| The pack (finding it, its static glTF reader, the materials shell, the geometry) | `tools/deck_viewer/christmas_pack.hpp` |
| The mod's host callbacks (developer mode, pack placements, show_decorations, glow_lines) | `ModHost` in `modding/include/skate3/modding/mod_manager.hpp`; filled in `tools/deck_viewer/main.cpp` |
| Materials joined to every world at load | `DebugViewerOptions::decoration_shell`, `DebugViewer::decoration_material_base` (viewer/src/debug_viewer.cpp, before the native world step) |
| The decorations' own buffer | `VulkanRenderer::upload_decorations` (renderer/src/vk_renderer.cpp): drawn after the dynamic props in the opaque pass (faces unculled); each part (`render::DecorationPart`: a tree, or a wire with its bulbs: its index range and world bounds) is frustum-culled every frame, and a tree casts only into the near shadow tiles its bounds touch (next to the living-world instances' cull; `SKATE3_DECOR_TRACE=1` logs what is drawn) |
| The pack's files | `assets/mods/christmas` (info.json, thumb.png, mod/models/*.glb, mod/placements.txt); CMake target `skate3_christmas_pack` -> `<build>/Christmas.sce` + `christmas\christmas` beside the exe |
| Launcher type `christmas` | `launcher/backend/christmas.py` (check, sync to `gamedata\christmas`), `mod_validator.py`, `runtime.py`, `launcher.py`, `gui/main_window.py`; `launcher/tests/test_christmas.py` |
| Playtest layout | `--christmas-dir gamedata\christmas` (tools/deck_viewer/playtest_layout.hpp); config.ini `[mods] christmas = on` |

## Decisions (HOST)

- **Format of the models: .glb.** The game's own meshes come from the retail archives (never converted); mod meshes are glTF binaries
  (custom cosmetics' `mesh_file`). The cosmetics reader (`read_custom_cosmetic_mesh`) takes one skinned node and no materials, so the pack
  has its own static reader: every mesh node of the scene with its transform, triangles, normals, UV 0, base colour factor / texture
  (embedded PNG / JPEG through WIC, `assets::decode_image_memory`), alpha mode (BLEND drawn as MASK) and emission.
- **Lit materials** are the object dropper's (`SkateMaterial::host_dynamic_lit`: the sun + ambient path, no lightmap); **glowing ones**
  are the custom maps' emission (`incandescent.default` with a white lightmap, `host_emissive`, the colour scaled so its brightest channel
  is 1 / 4: the program brightens about 4x). Every bulb colour of every palette has its own glowing material.
- **Own buffer, not the dynamic props.** The object dropper's `rebuild()` re-uploads the whole prop buffer when open-world DMOs change
  their fade state (several times a minute while skating). The tree is 58.5k vertices; twenty trees in that buffer would be a ~65 MB copy
  and upload on each of those: hitches. `upload_decorations` is called only when the decorations change (a world loads, an edit).
- **Culling.** Every tree (58.5k vertices) and every wire with its bulbs is a part with its own bounds: the scene pass draws only the
  parts in the view (HOST 0.5 m guard), each near shadow tile only the trees in its x / y planes (as the living-world instances). Checked
  2026-12-05: with three trees behind the spawn camera, 549 135 of 843 156 indices drawn (exactly the three trees left out), the nearest
  tile two trees, the picture the same as without them (0.05 % pixel noise).
- **Wires** are lit dark-green tubes (5 sides, 6 mm), sampled about every 20 cm along the catenary; not shadow casters. **Bulbs** hang
  straight down from the wire every 30 cm, each turned a little (the facets vary). Trees cast shadows.
- **The catenary**: through both pins in their vertical plane, of length `slack` x the straight line (default 1.02, about 9 % of a level
  span's sag); solved once (Newton on sinh(x) / x), never simulated. A wire too short to hang, or hanging straight down, is straight.
- **The editor only with Developer mode** (`--developer-mode`, the launcher's Settings > Developer): the pack is distributed "with just
  the decorations"; players never see the editor. The own file (`local/mod-data/christmas/placements.txt`) wins over the pack's; the first
  edit copies the pack's into it.
- Worlds are keyed by `render::host_detected_lamps()->district` (the map's stem, as the Lamp Editor's lists).

## The tree model

`C:\Users\manni\Downloads\christmas-tree.zip` (user's download, 2026-12-05): `source/Christmas tree.glb` (Blender glTF I/O 3.6, 2.88 m,
6 meshes / 8 primitives, 58.5k vertices, 32.7k triangles, 8 embedded PNGs) plus loose copies of the textures. **No licence file.** The
meshes are named `mark2580\ue4\trees\ChristmasTree.mdl_...`: a port by "mark2580" of a tree from another game. Check its licence before
the pack is published. `tools/christmas/convert_tree_glb.py` keeps what the game reads (drops the normal / metallic-roughness images and the
KHR material extensions, BLEND needles -> MASK 0.45): 5.8 MB.

## Checks

- ctest -E world_query_candidate: 244 / 244 (2026-12-05, with the culling). `mods_builtin` (tests/rendering/mods_check.cpp): eleven built-in mods; placements parse / write round trip; a 10 m wire at 2 %
  slack is 10.2 m long and 0.87 m deep; bulbs every 30 cm.
- launcher `tests/test_christmas.py` (with test_weather: 14 passed).
- Hidden runs: see the session notes `ce-christmas.md` (CE main's notes folder) for the commands and screenshots.
