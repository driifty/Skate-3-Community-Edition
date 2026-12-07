# Christmas decorations (the `christmas` mod and the Christmas pack)

User request, 2026-12-05 (relayed by the CE main session): a Christmas mod with two placement modes like Drifty's Lamp Editor, Christmas
trees (first a downloaded model; since pack 1.3.0 built from Skate 3's own pine texture, "The tree model" below) placed where you click, and hanging lights (pins, a wire with lights between consecutive pins, a natural
catenary dip frozen when placed, low-poly bulbs, splines for the wires). Everything placed saves to a file the user can send back; that
file is packed into a distributable mod that only draws the decorations. Player docs: docs/MODDING.md "Christmas" and "Christmas pack".

**2026-12-07 (pack 1.4.0, mod 1.1.0): the placer's decorations are the pack's, the editor is gone.** The user sent the placer's
file ("pack ts into the mod remove the editor and this just be a toggle for on and off"): `assets/mods/christmas/mod/placements.txt`
is that file unchanged (196 trees, 374 strings, 2349 pins: University 118 / 231 / 992, DownTown 14 / 72 / 783, Industrial 45 / 53 /
421, SkateSchool 19 / 18 / 153). The mod has no page of its own now (Game Settings > Mods > Christmas > Enabled only) and reads
only the pack's placements; the Decoration Editor (`modding/src/christmas_editor.hpp`), its own placements file
(`local/mod-data/christmas/placements.txt`), its guide lines (`ModGlowLine`, `ModHost::glow_lines`) and its developer-mode /
pack-path hooks were removed. They are in the branch's history (commit b6e7be24 and before) if an editor is wanted again;
`christmas::write` stays (the format's writer, tested).

## Pieces

| Piece | Where |
| --- | --- |
| Placements file (format 1) and the hanging wire (catenary, bulb spacing, palettes) | `modding/include/skate3/modding/christmas.hpp` (header-only) |
| The built-in mod `christmas` (default on, on / off only): reads the pack's placements, publishes the district's | `modding/src/builtin_mods.cpp` class `Christmas` |
| The pack (finding it, its static glTF reader, the materials shell, the pine-card fir, the geometry) | `tools/deck_viewer/christmas_pack.hpp` |
| The retail pine texture (read at run time) and its material | `assets::read_high_texture` (assets/src/world_texture_stream.cpp); `DebugViewerOptions::decoration_tree_texture`, `DebugViewer::decoration_tree_material` |
| The mod's host callbacks (pack_placements, show_decorations) | `ModHost` in `modding/include/skate3/modding/mod_manager.hpp`; filled in `tools/deck_viewer/main.cpp` |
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
  is 1 / 4: the program brightens about 4x).
- **Bulbs are cards** (pack 1.1.0, user 2026-12-06: "could we not render png cards for the bulbs instead of actual meshes and just
  billboard em", "make the light glow stronger"): one camera-facing quad per bulb (`mod/textures/bulb_card.png`, else
  `christmas_pack::default_card`), built each frame in main.cpp for the bulbs in front of the camera within 250 m (at most 8000, the
  nearest), drawn with the ribbon pass's additive pipeline (ONE / ONE, depth test, no write) through
  `DebugViewer::set_decoration_cards` (after the ribbons). The scene target is RGBA8, so the glow is the card's halo plus the game's
  bloom on the clipped core; colours are scaled by `card_colour` (x1.6, lowered for bright colours so a white bulb does not glow twice
  a red one). The Decoration Editor's pins are cards too. 1.0.0's bulb mesh (bulb.glb) and its neon-tube glow are gone.
- **The 2026-12-06 frame-rate report** ("it goes from 144 with it off to 70 ish"): the neon-tube glows were rebuilt on the CPU every
  frame (8 rings x 10 sides, ~420 vertices a bulb, drawn twice): RENDER_STATS cpu_record_ms 0.43 -> 2.38 for 113 bulbs (up to ~7 ms at
  the 400-glow cap). With cards: 0.47 -> 0.53 ms for 1609 bulbs. The trees now cast with a lighter copy (`Decor::tree_shadow_indices`:
  no glowing triangles, every other pair of needle triangles: 15 227 of 32 669 triangles), decorations' primitives 574k -> 364k for 5
  trees + 1609 bulbs; GPU (2560x1440, RTX 4070 Ti SUPER, the PC busy: noisy) +0.8 ms on a quiet pair.
- **Own buffer, not the dynamic props.** The object dropper's `rebuild()` re-uploads the whole prop buffer when open-world DMOs change
  their fade state (several times a minute while skating). The tree is 58.5k vertices; twenty trees in that buffer would be a ~65 MB copy
  and upload on each of those: hitches. `upload_decorations` is called only when the decorations change (a world loads, an edit).
- **Culling.** Every tree (58.5k vertices) and every wire is a part with its own bounds: the scene pass draws only the
  parts in the view (HOST 0.5 m guard), each near shadow tile only the trees in its x / y planes (as the living-world instances). Checked
  2026-12-05: with three trees behind the spawn camera, 549 135 of 843 156 indices drawn (exactly the three trees left out), the nearest
  tile two trees, the picture the same as without them (0.05 % pixel noise).
- **Wires** are lit dark-green tubes (5 sides, 6 mm), sampled about every 20 cm along the catenary; not shadow casters. **Bulbs** hang
  straight down from the wire every 30 cm, each turned a little (the facets vary). Trees cast shadows.
- **The catenary**: through both pins in their vertical plane, of length `slack` x the straight line (default 1.02, about 9 % of a level
  span's sag); solved once (Newton on sinh(x) / x), never simulated. A wire too short to hang, or hanging straight down, is straight.
- **No editor in the game** (since 2026-12-07; it was offered only with Developer mode, its file winning over the pack's).
- Worlds are keyed by `render::host_detected_lamps()->district` (the map's stem, as the Lamp Editor's lists).

## The tree model

**Since pack 1.3.0 (2026-12-06; user: "use skate 3s existing ways of building trees in the map and its textures with the alphas n shi
as they look and render fine")** the tree is built the way the retail world builds its pines, from their own texture:

- **What retail does (RECOVERED, data).** University's hill pines (the only conifers in the three districts; the skate.Park Foliage
  pieces are bushes, palms, hedges and a fall tree) are material `sur_Foliage_LongTree_01_D`, effect `environmentsimple.alphatest`: a
  bark trunk and alpha-tested branch cards over one texture, key `0x00007dc803e3870a`. The bark is the strip u 0 .. 0.255; one pine
  sprig fills u 0.285 .. 0.995, hanging from its stem at (0.617, 0) down to v 0.975. Resident (Pres) copy 64 x 64; the Tex stream's
  copy is 512 x 512.
- **Reading it (HOST, no conversion).** `assets::read_high_texture` (world_texture_stream.hpp) reads the one Tex cell whose square
  holds a given point (`kPineTexture`: University, (-606, -910), a pine's spot) and returns that texture's 512 x 512 copy, rows flipped
  as the stream's. `DebugViewer` reads it once a process when the decorations' shell joins a world (`DebugViewerOptions::
  decoration_tree_texture`; ~6 ms, cached, so DownTown and Industrial use University's texture too) and adds a material for it: the
  object dropper's sun + ambient (`host_dynamic_lit`), alpha mode 1, cutoff 0.5 (`DebugViewer::decoration_tree_material`).
- **The shape (HOST).** `christmas_pack::make_card_tree`: a 7-sided tapered trunk wrapped in the bark strip; 15 whorls from 0.28 to
  0.9 of the height, 8 branches at the bottom to 4 at the top, each whorl turned the golden angle, each branch a crossed pair of sprig
  cards (across the branch and up through it) drooping 0.62 .. 0.32 rad, reach 1.05 m shrinking to 0.2 m; three sprigs round the tip;
  a glowing gold star (both faces); 40 fairy lights in a spiral. Foliage normals point out from the trunk and up (round lighting rather
  than flat cards). About 800 vertices / 400 triangles, a fixed seed, 2.9 m at scale 1. It casts shadows whole (alpha-tested like the
  world's).
- **Fallback.** Without a readable University (a world archive missing), `geometry()` uses the pack's `mod/models/christmas_tree.glb`
  (pack 1.2.0's low-poly tree, below) as before.
- **Cost.** The cards are few triangles but alpha-tested overdraw. The scene draws the decorations in view nearest first (the
  renderer's decoration cull sorts them by distance to their bounds), so a tree hidden behind a nearer one is dropped by the depth test.
  In-process A/B (2026-12-06, 2560x1440, the PC busy): 64 trees in an 8 x 8 grid 3.5 m apart filling the view at the University
  spawn: decoration drawing 3.1 ms in file order, 1.3 ms nearest first, the frame +1.3 ms over no decorations. The heavy pack (5 trees,
  1609 bulbs): +0.25 ms GPU, the same as pack 1.2.0's low-poly tree.

Pack 1.2.0's tree (still in the pack as the fallback): **(2026-12-06; user: "trees are too high poly find a low poly one or make it yourself idrc")** the tree is made by
`tools/christmas/make_tree_glb.py`: five stacked cones with jagged drooping rims (22 rim points, flat shaded, two greens), a trunk, a glowing
star and 18 baubles: 398 triangles (378 cast shadows), 2.97 m, 50 KB, no textures (base colour factors). Its fairy lights are 34 empty
nodes named `light.NNN` in a spiral just outside the needles: `read_glb` collects them (`GlbModel::lights`) and every tree gets a bulb card
at each (kTreeCardHalf 8.5 cm x the tree's scale, the multicolour palette, each tree starting at another colour). Heavy pack (5 trees,
1609 string bulbs, 170 tree lights), 2560x1440: decoration primitives +25k (32 669-triangle tree: +574k, then +364k with the light shadow
copy), GPU +0.3 ms, geometry built in 0.8 ms (was 14). It is all generated here, so there is no third-party licence to check.

Pack 1.0 / 1.1 used a downloaded model: `C:\Users\manni\Downloads\christmas-tree.zip` (2026-12-05), `source/Christmas tree.glb` (Blender
glTF I/O 3.6, 58.5k vertices, 32.7k triangles, 8 embedded PNGs, no licence file; meshes named `mark2580\ue4\trees\ChristmasTree.mdl_...`, a
port from another game). `tools/christmas/convert_tree_glb.py` (kept for anyone's own glTF tree) trimmed it to what the game reads.

## The placer's decorations: cost (2026-12-07)

University holds the most: 118 trees, 761 wires, 37 062 bulbs (368 441 vertices, built in 28 ms at load). In-process A/B (a
temporary switch, removed: every 300 frames all / no cards / no trees and wires / none, uncapped, 2560x1440, RTX 4070 Ti SUPER, the PC
busy): at the spawn all 3.0 - 3.4 ms a frame against 2.8 - 3.1 ms with none (+0.3 ms); at the densest spot (camera 148,70,-150
looking at 174,66,-178) all 4.0 - 4.3 ms against 3.66 ms (+0.5 ms: the bulb cards ~0.3, the trees and wires ~0.25). The first
thousands of frames of a run were 8 - 15 ms in EVERY mode (none too): loading / the PC, not the decorations. Separate on / off runs
are useless for this (their GPU time differed 4x from noise alone).

DownTown has the most bulbs (711 wires, 53 452 bulbs: the strings run high between the towers), and the frame's card building (main
thread) was ~1.0 ms there: every one of the 54k cards tested, then 8047 in view built (6 vertices each) into a new 2 MB buffer. Now
(timed in the game at DownTown's densest view, camera -48,31,312 looking at -15,26,346): runs of 64 cards with a bounding sphere are
culled against the frustum (a 2.4:1-wide one) and the reach first (-> 0.7 ms); past 100 m every other bulb is drawn at sqrt(2) the
size, past 175 m every fourth at twice (the same light; they are a few pixels there), and the vertex buffers are swapped with the
viewer's instead of allocated (`DebugViewer::set_decoration_cards` swaps) -> 4274 cards, 0.27 ms. The picture is the same to the eye.
In the renderer only the trees draw nearest first; the wires keep their order and join into one draw where they are neighbours
(University's draw calls with the pack 870 -> 544; 464 without).

## Checks

- ctest -E world_query_candidate: 244 / 244 (2026-12-05, with the culling). `mods_builtin` (tests/rendering/mods_check.cpp): eleven built-in mods; placements parse / write round trip; a 10 m wire at 2 %
  slack is 10.2 m long and 0.87 m deep; bulbs every 30 cm.
- launcher `tests/test_christmas.py` (with test_weather: 15 passed).
- Hidden runs: see the session notes `ce-christmas.md` (CE main's notes folder) for the commands and screenshots.
