# The Christmas pack's sources

What the build packs into `Christmas.sce` (target `skate3_christmas_pack`; docs/MODDING.md "Christmas pack",
research/modding/CHRISTMAS.md). This README is not packed.

| File | Made by |
| --- | --- |
| `info.json` | by hand |
| `thumb.png` | `python -I tools/christmas/make_thumb.py assets/mods/christmas/thumb.png` |
| `mod/textures/bulb_card.png` | `python -I tools/christmas/make_bulb_card.py assets/mods/christmas/mod/textures/bulb_card.png` |
| `mod/models/christmas_tree.glb` | `python -I tools/christmas/convert_tree_glb.py "<download>/source/Christmas tree.glb" assets/mods/christmas/mod/models/christmas_tree.glb` |
| `mod/placements.txt` | the Decoration Editor (`local/mod-data/christmas/placements.txt`, copied here to ship it) |

**The tree's source.** A model the user downloaded (`christmas-tree.zip`, 2026-12-05): a Blender glTF export with no licence file; its
meshes are named `mark2580\ue4\trees\ChristmasTree.mdl...`, a port by "mark2580" of a tree from another game. Check its licence before
the pack (or this repository) is published.
