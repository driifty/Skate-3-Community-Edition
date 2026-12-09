# The cosmetic kit: make Custom Cosmetics in Blender

**Skate 3 Cosmetic Tools** is a Blender add-on (Blender 4.2 or later) for making your own clothes, props, piercings and accessories for
Skate 3 Community Edition. It comes with the game's default female and male skaters to model on, and its Export button makes the
finished cosmetics pack (`.sce`) that the launcher imports.

## Install

Blender: **Edit > Preferences > Add-ons**, the arrow at the top right, **Install from Disk...**, pick `skate3_cosmetic_tools.zip`, and
tick **Skate 3 Cosmetic Tools**. Its panel is in the 3D Viewport's sidebar (press **N**): the **S3 Cosmetics** tab.

## Make an item

1. **Skaters.** Press **Spawn Female** or **Spawn Male**. The skater stands on the origin facing you in the front view (numpad 1), at
   the game's bind pose, with the game's skeleton. Its body can't be clicked, so you can model right on it. Both share the same
   skeleton, so you can bring in both and hide one in the Outliner. Keep them where they spawn: items are placed where you model them.
2. **Model** your item around the skater, in metres, as you'd wear it. Anything Blender makes works: modifiers, curves (a wire's
   bevel), Geometry Nodes instances (a chain's links). They are all applied when you export. Give it UVs and a material (below).
   Pieces of one item can be one object, or several objects parented to one.
3. **Make Item.** Select it and press **Make Item**, then set it up in **2. Item**:
   - **Category**: where it goes in Edit Skater. Each kind stands in for one of the game's items (in brackets), which gives it its
     list, the body parts shown with it and the body-shape sliders it follows.

     | Category | In Edit Skater | Stands in for |
     | --- | --- | --- |
     | T-shirt, Long-sleeve top, Tank / crop top, Hoodie / sweater, Jacket | the tops lists | the game's tee, long-sleeve, tank top, hoodie, jacket |
     | Trousers, Shorts / skirt | the bottoms lists | jeans, shorts |
     | Hat / cap, Beanie | Hats | the fitted cap, the beanie |
     | Glasses | Glasses | glasses |
     | Prop on the head, Prop on the body | Accessories > Props | the head, the tee |
     | Piercing (pick its **Place**) | Body Modification > Piercings | the head |
     | Necklace, Belt / wallet chain, Wrist item / gloves, Ring | their own lists | necklace, jeans (Belts), watch, ring |
     | Shoes, Socks | Shoes, Socks | the skate shoes, socks |

   - **For**: Female, Male or **Both**. With Both, the other skater's version is made for you: each point stays as far off that
     skater's body as it was off the one you modelled on (a man's hands, hips and head are bigger). **Fit spread** is how far each body
     difference spreads over the item (0 moves every loose piece whole: studs, links).
   - **Modelled on**: the skater you modelled it around.
   - **Weights**: how it moves with the skater.
     - **Automatic** (most items): from the skater's body under it. **Movement** picks how:
       - *Bends with the body*: clothes;
       - *Each piece as one*: studs, links, a pair of earrings;
       - *All as one*: a hat, headphones.
     - **My own**: the weights you painted to the skater's skeleton.
   - **Physics**: *Cloth* sways like the game's cloth (a hem, a skirt); *Chain / wire* swings each point as a chain or a wire. **Sway** is
     how far it may swing at its lowest point.
   - **Over the clothes** (props, belts, necklaces): moved out over whatever top and trousers are worn, so a wire or a chain never
     disappears inside a hoodie.
4. **Export.** In **3. Export**, name the pack, give your name and press **Export Pack**. You get one `.sce`: the item's meshes (each
   gender's), its textures and its Edit Skater pictures. Import it in the launcher (**Mods > Import SCE**), tick it, and play. The
   launcher's **Cosmetic Builder** can redo the pictures with the game's own camera (**Make Edit Skater Picture**).

## Extra bones

Need a part to hang from its own bone (a tassel, a bag, an ear flap)? Add bones to the skater's skeleton (Edit Mode on the skeleton),
**parented under one of the game's bones**, and paint the item to them with **Weights: My own**. The game has only its own skeleton, so
an added bone moves with the game bone it hangs from. Its weights go to the nearest game bone above it when you export, and that part
moves as one with that bone. For swing, give the item **Physics**. A bone that doesn't hang under the game's skeleton stops the export
and names that bone.

## The look

The item's material, a **Principled BSDF**:

| Input | In the game |
| --- | --- |
| Base Color | an image linked to it, else the colour |
| Alpha | its value: under half cuts the item out |
| Normal | a normal map (an image through a Normal Map node) |
| Roughness | an image linked to it, else the value |
| Metallic | an image linked to it, else the value |

Every item is drawn with the game's PBR shading, under the scene's sun and sky.

## Limits

- **Mesh size:** at most 65,535 points per item, as the game counts them (the panel warns). Items with their own mesh can't be
  recoloured in Edit Skater: their colours are their texture's.
- **Picture size:** images are taken as they are, and the game scales them to at most 2048 pixels a side.

## Full characters

A full character replaces the whole skater with a model from one `.glb` in a pack: a new body, new proportions (tall, short, long
arms), your own extra bones (a tail, ears, a cape). It is chosen in Edit Skater like the default skater.

1. Open the **Full Character** panel and press **New Female** or **New Male**. It copies that skater's skeleton and body into a new
   collection, "S3 Character" (the skater you spawned for items stays as it is, hidden).
2. Reshape or replace the body. Delete the default meshes and model your own, or edit them. Each mesh needs UVs, and either an
   Armature modifier on the skeleton with weights (Ctrl+P > With Automatic Weights) or a parent that is one of its bones (it then rides
   that bone, rigidly).
3. Change the proportions: the game's bones keep their names (the game animates them by name), so do not rename them, but you may
   move them in Edit Mode (a longer thigh, a shorter arm). The game uses each bone's rest head position. A game bone must stay under
   game bones.
4. Add bones of your own, under a game bone (directly or under another bone of yours). They follow their parent rigidly: they are
   not animated, so they suit a tail or a cape's anchor, not a limb of their own.
5. Press **Check Character**. It lists what the game would refuse, and says how many game bones you moved and how many you added.
   **Fix Bone Names** renames bones of yours with bad names; **Apply Transforms** bakes a moved or scaled skeleton or mesh.
6. Name it and press **Export Character**: a `.sce` with `info.json`, `mod/<id>.glb` and a picture. Import it in the launcher
   (Mods > Import SCE).

The rules the game checks (Check Character tells you before you export):
- One skeleton, at most 255 bones. Bone names are 1 to 48 letters, digits or `_`, and different ignoring capitals (Blender's
  `Bone.001` is refused).
- Every point has a bone weight (up to 4 are used, the heaviest), unless its mesh is parented to a bone.
- Every mesh has UVs. At most 16 materials: the Principled BSDF's base colour, normal map, metallic, roughness, occlusion and
  emission. The pictures go inside the `.glb`.
- At most 250,000 points in all. A point counts again wherever its UV or sharp edge splits it, so it is more than Blender's vertex
  count: Check counts it as the `.glb` will.
- The skeleton and meshes must sit where the skater stands (the origin, facing -Y) with no location, rotation or scale of their own.

Online: a character is sent to the other players only up to **50,000 points**. Above that, or if a player turned off Custom Meshes
(Game Settings > Mods > Other), they see the default skater instead. You always see your own.

## Making the kit (maintainers)

`tools/blender/build_cosmetic_kit.ps1` makes `build/skate3_cosmetic_tools.zip` from `tools/blender/skate3_cosmetic_tools`:
1. The game writes each default skater's profile (`--default-skater-profile female|male`, TU3's `SavedRecipeFallbackFemale.bin` and
   `SavedRecipeFallbackMale.bin`) and builds it (`--build-skater`).
2. `skate3_cosmetics_tool skater` exports each one.
3. Blender (`build_skaters.py`) makes `data/skaters.blend`.
4. The add-on folder is zipped.

The skaters come from your own game files when the kit is packaged. `data/` is never committed.

To check it: `blender -b --factory-startup --python tools/blender/skate3_cosmetic_tools/tests_headless.py -- OUT_DIR
build/game/viewer/assets/Release/skate3_cosmetics_tool.exe`. It spawns both skaters, makes a wristband, a cap, a septum ring and a tassel
on a bone of its own, exports them, checks the pack, and has the game's tool read it. It then makes a full character (a leg bone moved, a
bone added, a bad bone name reported), exports it and reads the `.glb` back.
