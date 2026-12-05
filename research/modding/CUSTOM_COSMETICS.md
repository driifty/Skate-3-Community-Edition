# Custom cosmetics (Community Edition, HOST)

User, 2026-11-26: "make custom cosmetics work where you can pick either a model name like 0x****** or a alias like skateboard
that just means the normal skateboard, add like alias longsleeve_male, shortsleeve_male, add some pants ones and hats ... Make
the mods show up in the mods section in the launcher and allow them to be installed through the launcher too". The pack layout
is the user's own (`launcher/examples/example_texture_asset_mod`, committed with the launcher in 6784d020). Player guide:
`docs/MODDING.md` "Custom cosmetics". Code: `assets/include/skate3/assets/custom_cosmetics.hpp`, `assets/src/custom_cosmetics.cpp`,
`launcher/backend/cosmetics.py`. Labels: **R** RECOVERED (read in TU3 code or data), **I** INFERRED, **P** PROVISIONAL / HOST.

## 1. What an item is (P: a host feature, not TU3)

An item is a retail model with the pack's image as its `diffuse` texture, added to Edit Skater as a part of its own.

- **Model.** `model` is an alias (table below), a cas_db model name (`<mod n=...>` of the createacharacter `cas_db_*.xml`,
  e.g. `windbreaker_closed_male`) or its 64-bit id (`0x9ca4448c26d404ce`, or 16 hex digits). Aliases name retail model NAMES,
  resolved against the game's own cas_db at run time (nothing typed from a dump: the build stays retail-driven, AGENTS.md).
- **Base variant.** One of the model's own LOD 0 material variants (`<matinst>` 0) gives every other map (normal, specular,
  alpha, decal), the shader and the fit: `material` in info.json, else the first with a diffuse map that is not
  `pedestrian_low` (the two variants TU3 has no part for, research/CAS_PART_TABLE.md), preferring IsColourizable 0, then
  IsUsedInGame 0 (a shop variant: the one Edit Skater lists). `skate3_cosmetics_tool template` writes that variant's diffuse.
- **Material.** `apply_custom_cosmetics` (called by `open_cas_sources` after `parse_cas_db`) copies the base `CasDbMaterial`,
  points every `diffuse` channel at the item's own texture id, sets IsUsedInGame 1 / IsColourizable 0 and drops
  AlternateMaterialName (so the save recipe's `rendered_material` keeps it), and appends it to the model's LOD 0 `<matinst>` 0
  (the save recipe's decal "offers" check).
- **Part.** `add_custom_cosmetic_parts` (called by `CasSession::ensure_loaded` after `PartDb::load_recipe`) copies the base
  variant's part (else another listed part of the model): same slot, gender, TopType (so the same Merchandise grid), arm / leg
  requirements. Changed: material = the item's id; cost 0; IsColourizable 0 (no colour rows, no tint); IsDefault 0;
  IsDefaultWearStyle 1; IsUsedInGame 0 (listed; `game_twin` finds itself through AlternateMaterialName = its own variant name);
  StyleSubcategory = MaterialVariantName = AlternateMaterialName = `ce_cosmetic_<id>` (its own wear-style group, so
  `PruneWearStyles` keeps it as its own grid entry); Unlock / SponsorUnlock missing (never locked); DescriptionID missing;
  thumbnail `cosmetic-<id>`. DlcID stays the base's (an item on a DLC model is listed only with that pack).
- **Wear styles** (user, 2026-11-28: "if say someone picks like shortsleeve tshirt it default gives it the alternate modes cause
  all of the different "modes" use the same uvs so having the same texture is fine"). R: a wear-style group is the parts of a
  slot and gender with the same StyleSubcategory (a hat without one: its MaterialVariantName), not IsUsedInGame
  (PartDb::wear_style_group 0x82DDD020, wear_alternates 0x82538D38); PruneWearStyles keeps one grid entry per group for tops,
  pants, hats and decks and Edit Clothing's wear style row cycles the group. The styles are other MODELS (tee
  `shortsleeve_tshirt_medium_hem_male` and `_lowHem`; caps `fitted_cap_male` and `_1_pulldown` .. `_5_headphone`). HOST:
  apply_custom_cosmetics finds the base variant's group on every other model of the slot (the same rule on the cas_db
  attributes: the model's ud under the material's) and adds that model's member variant with its diffuse swapped for the
  item's texture (the same 0xCE5D id) as material `0xCE5C | FNV(pack \n key \n model hex \n style \n style model hex)`,
  listed in the style model's LOD 0 like the item's own (CustomCosmetic::styles, by_material -> the same item: PBR maps,
  gloss and the build stamp follow it). add_custom_cosmetic_parts adds each as a part in the item's group, not the default
  (the item is), with the item's thumbnail. Only tops, pants and hats. Checked against the base + DLC data: tee (low hem),
  long sleeve (sleeves pushed up), button shirt and track jacket (open), hoodie (hood up), zip hoodie (open, hood up), caps,
  snapbacks and trucker caps (5 each), the female tee (medium); straight-leg, skinny and baggy jeans, shorts, the tank top,
  polo, sweater and beanie have none (no other model in their group: the rolled-cuff jeans are their own item).
- **Recolouring and hex colours** (user, 2026-11-28: "make so every type of cosmetic can have recolorable Shi and have proper
  hex selector instead of just preset colours"; chosen: the whole item tints; sliders and a typed code; every colour row).
  R: retail colours are cac_colour presets per zone (COLOURIZED_SLOT 0..12; research/CREATE_A_SKATER.md "Colours"), a part
  is recoloured only when IsColourizable, through i_modulateColor1 / 2 = the preset's base / highlight; eyes (6) and decks
  (11) swap parts by the preset's value string instead; the profile save keeps per slot the palette id and the rendered
  base / highlight (CacCustomizations::Colour). HOST:
  - A record colour may be `#RRGGBB` (cac::hex_colour). It renders as base = the colour, highlight = the colour times the
    nearest preset's highlight / base (colour_tones); wherever the game reads a colour's value string (hair / skin part
    correction, eye and deck part swaps) or saves the palette id it stands for its nearest preset (colour_preset). Saved: the
    nearest preset's id and the hex's tones; read back: a rendered base that is not its palette entry's is a hex colour
    (eyebrow / facial hair skipped: they hold the hair's while following it). Eyes and retail decks therefore take the
    nearest preset's part (their colour is another part, not a tint).
  - Custom items are IsColourizable parts (every slot): the colour multiplies the item's whole image; a pack item takes only a
    colour picked for it (no zone default: its own colours until then; wearing or previewing another item of the slot clears
    the slot's colour, its own wear styles keep it). New colour slot 13 for shoes (no zone, no presets; kept in the readable
    record.txt, read back after the profile save).
  - Every item (user, 2026-11-28: "make retail shi recolorable too so like EVERY item be recolorable"). HOST: an item "tinted
    whole" (whole_tint_part: a pack item, or a retail part of a colour slot that is not IsColourizable, not a bare torso) gets
    the colour rows in Edit Clothing (the zone's presets when it has any, the sliders, the code) and opens Edit Clothing when
    picked. Retail IsColourizable parts keep the game's two-tone tint (i_modulateColor1 / 2) exactly as before. New colour
    slots 14..20 (glasses, wrist item, trucks, wheels, necklace, ring, piercing; no zone, no presets, record.txt only, as 13).
    colour_target: hat / top / socks / pants / shoes any worn part (not a bare torso); deck 11 a deck that is not a colour deck
    (not IsColourizable: a graphic deck, or a pack deck); a colour deck keeps the retail swap for presets, and a hex colour on
    one swaps to the lightest colour deck (highest swatch) which the colour then tints, so the code is exact. An item tinted
    whole (and any deck) takes only a HEX colour (record_profile_text): the UI stores every pick for one as hex (a preset as
    its preset_rgb), while a preset NAME in its zone is the colour of the zone's masked items (a new skater's zone default, or a
    save from the original game where the zone colour stayed after a graphic tee was worn), so old saves do not suddenly tint
    graphic tees and decks. The save keeps a hex as its nearest preset (a hex within 1.5 / 255 of a preset reads back as the
    preset), so the load takes the readable record's hex for 0..12 too where the save holds that hex's nearest preset.
  - GPU tint (user, 2026-11-28: "why is i lagging so much when applying the color too to the custom shi just multiply it like
    the customizable clothes"). Cause: every colour change rebuilt the whole skater on the worker thread and then re-uploaded
    the whole scene (DebugViewer::replace_character -> rebuild_live_upload, about 0.6 s on the main thread), every 12 ticks while
    a slider was held; a pack item also multiplied its full image on the CPU into a new texture each time (a 2048 x 2048 image
    is 16 MB per colour, and each was kept in the material cache). HOST now: the tint is a few words of the part's material
    map. The whole-item tint is bank word 14 (native_bank_tint_word, RGBA8, A 255 = on) or a PBR item's strip word 5
    (pbr_strip_tint_word); map.frag multiplies the diffuse fetch by it (tools/generate_character_shader.py rewrites the
    diffuse map's s3_texture_grad / _lod into s3_diffuse_grad / _lod, a resource bridge outside the ALU like the projected
    lightmap's; the equation round trip stays exact) or the PBR base colour. A masked tint is i_modulateColor1 / 2 as before
    (cas_part_tint_words gives both). CasLiveSkater caches each part's material untinted and patches the tint into each build's
    copy (apply_tint); a recolour of the skater on show (Request::shape_key equal: same parts, stamps, gender, morphs) gives only
    the changed words (CasLiveSkater::retinted), which DebugViewer::patch_character_maps writes into its copy of the uploaded
    bank / strip and streams as a one-row B8G8R8A8 texture (VulkanRenderer::stream_map_texture, inside the next frames); no
    rebuild, no re-upload ("CAS recoloured revision N in place"). Anything else (or a build under way) rebuilds as before. The
    sliders put their colour into the record every 2 ticks (kColourCommitTicks; was 12).
  - The preset row's highlight (user, 2026-11-28: "select off the default colors when im not on it cause im scrolling left on
    the hue and its still tryna pick a default color"). R: createskater's colour row is mItem<n> (character 25) holding item0
    .. item9 (character 24, one per swatch, mSwatch inside): the movie puts the swatch GetIntegerValue names on frame 8 (with
    the highlight, character 20) and the others on frame 27. HOST: CreateSkaterScreen::shown_colour_index gives the row the
    record's preset, the preset a hex colour is exactly (a preset picked for an item tinted whole is kept as its hex), and -1
    (no swatch) for any other hex colour or for an item tinted whole still in its own colours; checked in the game, the movie
    then highlights none. Left / right still step from the nearest preset (colour_index); the eyes keep the nearest (their
    colour is that preset's eye part). ctest cas_material_tests checks every
    named character variant of db.big: the patched untinted bank equals the tinted build, for the mask and the whole tint.
  - Edit Skater: rows 116 Hue, 117 Saturation, 118 Brightness ("morph" sliders, 0..122, moved per tick like the morph rows)
    and 119 Colour Code ("selector": "#RRGGBB"; A opens a TextEntryPopup on popup/sk8popup for RRGGBB / RGB, a typed entry
    of PauseMenuHost::typing) under the colour row of Skin, Hair, Eyes and Edit Clothing (Edit Clothing without the preset
    row when the zone has none: the shoes). The sliders' colour goes into the record when the stick is let go and every 12
    ticks while held (a colour rebuilds the part), on A / B and on leaving the row.
  - The slider rows (user, 2026-11-28: "can they have colour/brightness they represent and also make it controllable with a
    mouse along with the controller"). R: a morph row is createskater's mSelection.mMorphmenu.mItem<n> (n from the menu's
    first shown row, rec.window) holding the line mMorphLine (one textured shape, local 2..238 x 0..9) and the knob mKnob
    drawn after it; mSelection also holds the description box (mBlurb's LABELTEXT over the unnamed clip of character 75,
    shape 74), which CAC_GetInfoPanelType does not hide; the morph layout shows every row (no scrolling). HOST
    (CreateSkaterScreen::colour_bar through shape_override): on rows 116..118 the line is drawn as a bar of what the slider
    does (Hue: the six hues at full saturation / brightness, RGB linear between them; Saturation: grey to the full colour at
    the current brightness; Brightness: black to the colour at full brightness) and the knob, at the slider's value, is
    filled with the current colour (outlined blue on the highlighted row); the movie's knob is not drawn. Each bar's clip
    rect is kept per frame for the mouse (CreateSkaterScreen::pointer, once per frame from main.cpp: the window's cursor as
    clip space, the primary button; --menu-input "mouse=x/y/down" in hidden runs): a press on a bar highlights its row
    (set_screen_state) and the value follows the pointer while held (mouse_sliders, per tick before the stick: into the
    record every 12 ticks and when let go, then every row redrawn). A menu with these rows hides the description box
    (hide_blurb, every frame; visibility given back after): Hair has 7 rows, Eyes 9.
  - Presets that tint nothing (base black: the eyes', the decks'; they swap parts) are seen by their swatch (preset_rgb): the
    sliders and code row show it, a hex colour's nearest preset and the preset row's pick match against it, and a preset
    picked for a pack deck is stored as its swatch (by the base every hex eye colour was the first preset, a pack deck's
    preset black).
- **Meshes** (user, 2026-11-29: "were gonna add new clothing today like skirts and a different style of shirt at least", "also
  want a off shoulder thing", then "set me up with a blender file for each ill make em and then you reweight and make em work in
  the game", "allow me to edit the torso too"). R (the game data, `skate3_cosmetics_tool list` now prints them): the female
  models are near the male count (OuterTorso 44 / 53, Pants 11 / 11) but no skirt or bare-midriff shape; a garment's
  ArmModelRequired / LegModelRequired name the arm / leg model worn with it (tanktop_short_female and jean_vest_closed_female
  require arms_female_shorttanktop, "shoulder with tummy": the arms with a V of chest and the tummy; retro_shorts_female,
  beach / short cargo shorts require female_leg_thighdown, legs from 0.867 m); the female bare torso
  (arms_female_wholetorso_female, six skin-tone variants) has a bra painted on its diffuse (v 0.21..0.41 of 512). HOST:
  - Pack item "mesh_file": a .glb (Blender's glTF export) skinned to the game's joint names; `model` is the base it stands in
    for (slot, gender, menu, arms / legs). build_custom_cosmetic_geometry reads it (positions in the game's space: glTF y up is
    the game's; v down as the game's), takes the game's inverse binds by joint name (the base model's, else any part read
    so far), a vertex without weights its nearest base vertex's, the base's morph targets (body shape) from the nearest base
    vertex, native frames from its normals and UVs (T from the UVs, B = N x T), winding flipped to the base's when it differs.
    CasLiveSkater::geometry caches it by the item's material id. Always the PBR shading (the retail normal / gloss maps fit only
    the retail model's UVs); no wear styles.
  - The skin a top leaves bare: CasSession's profile text names the bare torso of the skater's gender in the arms' skin tone
    (`skin OuterTorso <model> <material>`, CasSession::bare_torso's choice) for an OuterTorso item with a mesh;
    build_custom_cosmetic_skin keeps the bare torso's triangles the garment does not hug (no ray out along the skin's normal
    meets it within 1.5 cm, at every corner and the centre) and no other part lies on (6 mm; hair, glasses, eyes left out),
    as the part "OuterTorsoSkin", drawn with the bare torso's own material in the arms' skin tint (also recoloured in place);
    clean_custom_cosmetic_skin takes what is painted on it off in memory (texels under 70 % of the median brightness, grown 4
    texels, filled down each column from the skin above and below; the normal / specular maps the same places). A top's
    "skin_mesh_file" (its own torso skin, UV-mapped on the game's torso texture) stands in for the bare torso's shape.
  - Tattoos on that skin (HOST, user 2026-12-03: "the skin exposed on the crop tops don't allow custom tattoos on the stomach/back
    area"). R: a stamp (tattoo, logo) is placed with the part's SECOND UV (TEXCOORD_1, map.frag native_uv2 x the zone's
    i_customGraphic), the chart the game's skin parts share; the upper tattoo goes on the arms while a top is on and on the bare
    torso only topless (record_profile_text kKeySlot). P: the profile text gives "OuterTorsoSkin" the upper tattoo too whenever it
    is built (a "skin" line went out, not topless); and build_custom_cosmetic_geometry gives a pack mesh its base's second UV (the
    base vertex at the same UV, else interpolated on the nearest base triangle) where it used to copy its first UV there, so the
    tattoo lands on the crop's stomach (and a logo on a pack top lands where the base's would). custom_cosmetics_build_version 4
    rebuilds saved skaters with pack items. Checked: custom_cosmetics_tests "crop tattoo", hidden Edit Skater runs with ce_women
    (Crop and Cropped Off-Shoulder show the stomach tattoo below the hem).
  - Blender: tools/blender/cosmetic_garments.py. `skate3_cosmetics_tool rig RIG.json MODEL...` writes the models composed on one
    skeleton (bones with bind matrices, weights, UVs, normals); `import` makes the armature + skinned meshes; `setup` writes
    one .blend per garment for modelling by hand (the body locked, the retail piece it replaces as a wireframe, a starting
    mesh with its texture, the legs' height for a skirt, an editable "torso_skin" for a top, a README); `finish` weights the
    garment (a skirt: hips at the waist blending into each thigh toward the hem by side; a top: the body's nearest weights,
    smoothed) and exports <name>.glb, its texture, a thumbnail and previews, and <name>_torso_skin.glb for a top. `make`
    builds my procedural versions (pleated / A-line skirt rings, tops from the body thickened, voxel remeshed and cut along
    planes). The user's files: Native build\Custom textures\garments\ (the body there is from the game: local only).
  - Checked in the game (Cosmetic Builder preview runs): the pleated and denim minis on retro_shorts_female, the crop top on
    tanktop_short_female, the off-shoulder top on tanktop_long_female with the bare chest and tummy filled in (bra gone), a
    crop top with its own torso skin from `finish`. Known: the Cosmetic Builder preview's first item, when it switches the
    gender, is captured on the record read back from disk (the set reload), not the dressed skater.
- **Mesh wear styles** (user, 2026-11-29: "crop top is done have it has a option on the normal shirt as, it uses the same uv
  as"; then "i changed the torso too can you put that quickly in every blender file as i removed the raised thing for where the
  bra was"). R: the user's crop (crop_top.blend "mesh0", 587 vertices, its own import with a "DiffuseUV" layer; the .blend is
  Blender 5.2's format, which 4.2 cannot read) has the UVs of shortsleeve_tshirt_female exactly (every loop within 0.002 of a
  tee vertex's UV, v flipped as Blender's; the same layout as stampable_shortsleeve_tshirt_medhem_female; the medium tee 72 %).
  The female tee's parts (`skate3_cosmetics_tool parts MODEL`, new): IsUsedInGame missing, IsDefaultWearStyle 1, StyleSubcategory
  = the print's diffuse path, and the wear style is the SAME material on shortsleeve_tshirt_medium_female (a wear-style group
  is one print on several models). HOST:
  - Pack entry `"wear_style": true` + "mesh_file" (+ "skin_mesh_file"), no image: apply_custom_cosmetics (after the items) adds
    a model `0xCE5E << 48 | FNV(pack \n key \n base model hex)`, a copy of the base model named `<base>__<key>` (slot,
    attributes, every LOD's variants: the pack items on it too), appended to model_order. add_custom_cosmetic_parts copies
    every shop part of the base model (retail prints, pack items and their styles there; not a pack item with its own mesh)
    onto it: same material, flags and fit, IsDefault / IsDefaultWearStyle 0, in the part's own group (a top without a
    StyleSubcategory gets `ce_style_<material>` with the retail part as its default). PruneWearStyles keeps one grid entry;
    Edit Clothing's wear style row (wear_alternates) offers the crop after the game's styles. Only tops, pants, hats.
  - Drawn: CasLiveSkater::geometry builds a style model from its mesh over the base model's geometry, cached by the model id;
    the material is the print's own (retail program, retail maps; build_custom_cosmetic_geometry keeps the base's shader
    variant, no longer the "_ropa"-less one). base_frames: each vertex takes the native frame T of the base vertex at its UV
    (within 0.004 in UV, nearest within 3 cm), re-orthogonalised to its own normal, so the retail normal map reads as on the
    tee. Vertices without weights take the nearest base vertex's (`finish --style-of MODEL` exports unweighted: the crop moves
    with the tee's own weights and body shape). A part with a pack mesh is never cloth (ropa flag 0: it has no particle data).
    custom_cosmetic_shape(model, material) answers for both kinds of mesh: the bare-skin `skin` line (record_profile_text) and
    the torso skin (skin_mesh_file) follow it.
  - Saves: the part is (style model, print material). Without the pack the record load takes the same print in the game's
    shape (its group's default), else the slot's default. Build stamp version 3: the meshes' files (items' mesh / skin_mesh,
    style models by model id) make cached builds out of date.
  - Known: another player without the pack sees no top on the online puppet (the model is not in their cas_db).
  - Blender (user: "for the off should can you just put the normal shirt in off shoulder the game uses and were gonna do a
    cropped off shoulder to so make a file for that too that starts with the normal crop"): cosmetic_garments.py `style RIG.json
    OUT.blend NAME MODEL [--start FILE.blend:OBJECT] [--torso FILE.blend]` writes a file whose garment is MODEL itself (seams
    joined, UVs kept, unweighted) or START fitted onto MODEL by its UVs (fit_onto: the same scale + shift rule as the game's),
    MODEL as the "Replaces" wireframe, the body, the torso skin (from --torso), textures/<MODEL>.png (a retail print, cosmetics
    tool `template`) on it, a README; the garment carries cosmetic_style_of so `finish` exports it as a style without the flag.
    The user's files: off_shoulder.blend (the tee, replacing my procedural start) and cropped_off_shoulder.blend (their crop,
    fitted 4.83 -> 0.13 mm).
- **A downloaded garment** (user, 2026-11-29, Downloads\skirt_9.glb: "make this lower poly but this perfect for our skirts"). R:
  a Sketchfab export of a Marvelous Designer skirt (empties Sketchfab_model / RootNode, eight Pattern2D_* meshes: four waistband
  pieces, four pleated panels; 18,140 triangles, one-sided, millimetres, white material, no texture; UVs = the pattern layout).
  HOST: cosmetic_garments.py `adopt SRC.glb TEMPLATE.blend OUT.blend [--tris N] [--top Z] [--clearance M]` (skirts): pieces
  joined, units by size, welded at 0.5 mm (more merges pleat layers: non-manifold edges from 1 mm), each piece turned out,
  collapse-decimated (clean on the welded mesh), the waistband's top 3 cm scaled to the body's extents at `top` - 1.5 cm plus
  6 mm ease (x / y apart, z their mean), then a RADIAL push (a point inside the torso / thighs' farthest surface along its
  direction from her axis, plus 9 mm, goes out horizontally; pushing along the body's nearest face normal spiked: their faces
  lean either way), a Solidify inside layer (1.5 mm, inward, NOT even thickness: even offset shoots points out at pleat folds),
  the pattern UVs scaled uniformly into 0..1 and a grey tartan at a 7 cm repeat drawn for them (the game's light washes out a
  faint one). Result 2,399 triangles (+ inside: 5,208 in the game), hem 0.721 m. Checked in the game (Cosmetic Builder
  preview, 4 angles): no clipping, pleats and plaid read; a 1-pixel speck of skin where the waistband's lower edge meets the
  pleat tops. The model is from Sketchfab: its licence (often CC BY: credit) matters if a pack with it is shared.
- **Shorts under a skirt** (user, 2026-11-29: "could you add the short shorts that skate 3 already has otherwise lowcam is just
  getting flashed"). R: retro_shorts_female has three variants (retroshorts_white 0x000023ad03e38817, retroshort_royalblue
  ..23ae.., retroshorts_grey ..23af..; cac_cloth, not colourizable) and LegModelRequired "thigh down": the legs start at
  0.867 m and the female bare torso ends at 0.937 m, so a skirt alone shows that gap from below. HOST: pack item
  "base_under": true (needs a mesh_file; "base_under_material" names the variant, else the item's base variant) ->
  CustomCosmetic::under_material. CasLiveSkater::build draws the base model as the extra part "<slot>Under" (under_geometry:
  the model read with that slot, so its own material "Retail_PantsUnder"), trimmed by trim_custom_cosmetic_under to the
  triangles none of whose corners / centre come within 2 cm of the item's mesh (170 of the shorts' 742 stay: the seat and leg
  openings; untrimmed, the shorts' red side trim came out through the skirt at the hips in the game's standing pose), with
  the retail material in the item's colour (whole tint, bank words; recoloured in place by retinted too). `adopt` pushes the
  skirt off the "Replaces" model too, and only off faces within 24 cm of her centre (the first version took the farthest hit
  along each ray and threw the waistband out to her hands). Checked in the game: no poke-through from four sides; the posed
  scene exported (--cosmetic-thumbnail-export) and rendered from knee height shows the shorts under the skirt.
- **Skirt motion** (user, 2026-11-29: "the skirt is cool but when crouched the legs clip into the skirt it also needs the wiggle
  physics the shirts have", then "its still clipping here", the thigh at the hip crease). R: in a crouch (thighs 80 degrees forward,
  knees 100) the old skirt_weights (hips, then 72 % thighs at the hem split by side) left the front and sides on the hips: the
  thighs came out through them (Blender, the posed rig). HOST: cosmetic_garments.py skirt_weights_v2 (finish's skirt weights):
  0.95 x smoothstep(0.15, 0.9) of the drop below the band to the thighs, the back centre half, split between the thighs by
  1 / distance^2 to each thigh bone; within 2 cm of the model it stands in for ("Replaces": the game's short shorts) the shorts'
  own weights (they bend at the hip crease without cutting her), blending out by 6 cm. Checked in Blender in the crouch.
  Cloth: pack item / wear style "cloth" (true = 4 cm, or metres) -> attach_custom_cosmetic_cloth: the mesh's points welded within
  2 mm (both layers) into ROPA particles, the mesh edges as distance constraints at rest length (packed so an octet's lanes never
  share a particle), each particle's driver tether hi = sway x smoothstep of its drop below the top 3.5 cm (fixed there: prev.w -1),
  the effect put into ropa::Store::process() under 0xCE5F << 48 | the item's / style model's low 48 bits; the geometry's model_key,
  coord_index and authored_normal (N = T x B) make compose_cas_skater give it a cloth part when CasLiveSkater counts it as ropa
  (a pack shape: only with "cloth"). The cloth sidecar is "S3ROPA03" when a part's key is a host key: the effects ride along and
  load_cloth_sidecar puts them back into the store (a cached skater in a later run). Checked in the game: the pleated mini as
  1,254 particles / 3,652 links, "ROPA character cloth: 3 effect(s)", the skirt whole in the preview.
- **Bare-skin fixes** (the off-shoulders): the bra's white outline, bow and straps are grey where the skin is warm (the average
  variant: (r - b) / r median 50 / 255, never under 41 outside the bra rows, 0 on the bra), so clean_custom_cosmetic_skin also
  masks texels under half the skin's warmth; a garment's inside faces (their frame normal against the skin's) no longer cover
  skin; the old "within 6 mm of another part" rule is gone (it cut a strip past the head's lower edge).
- **Chest specks and the neck line** (the off-shoulders, 2026-11-29). Specks of skin through the shirt on the upper chest: the
  skin builder now tucks kept points the garment covers 5 mm in (+ the distance they stand out through it), drops skin up to 6 cm
  under the garment away from its open edges (4 cm), and the Arm part loses what a pack top covers (trim_custom_cosmetic_covered);
  what fixed the speck was the export: finish gives a style garment's points moved off the base item her body's weights
  ("style weights", blended over 0.5-2 cm). The thin line over the bare shoulder was a GAP: the head's lower edge and the torso
  skin share their points at rest (median 0 mm), but in Edit Skater's pose they were 3.7-5.3 mm apart (each part on its own
  weights and body / face targets; measured on a --cosmetic-thumbnail-export scene, scripts seam_posed.py). The user's suggestion
  ("have the shoulder edge actually be tied to the neck"; their edit joined the top-of-shoulder faces to the head mesh, kept as
  garments\cropped_off_shoulder_your_head_edit.blend) became tie_custom_cosmetic_skin, run by build_custom_cosmetic_skin against
  the worn Rostral part: each skin point on its own open edge within 2 mm of the head's open edge takes the head's place,
  weights (joints added by name), shape targets (head-only targets added, skin-only ones zeroed there) and normal (its own tangent
  kept), blended along the head's edge. Done at run time against whichever head is worn, so it fits every face and head model (a
  replacement head mesh per top could not). Checked in the game: 7 skin points tied on each off-shoulder, the line gone in the
  preview, the head's edge points on the bare shoulder and the skin together in the pose (6 within 0.1 mm, were 3.7-5.3 mm).
  Still open: a skin speck ~9 cm from the neck, below the neckline on the bare side (scene point (-0.033, 1.384, -2.399)): one
  skin triangle whose corners are all behind the shirt in the pose but whose middle is up to 2.8 mm in front of it (the shirt
  dents in between); the same on both off-shoulders (the same upper mesh), seen only on the cropped one at the preview camera
  (scripts speck_rays.py / speck_depth.py).
- **Mesh packs in the launcher** (2026-11-29). check_cosmetics (launcher/backend/cosmetics.py) mirrors parse_custom_cosmetic_pack for
  shapes: a wear_style entry needs a mesh_file .glb and no image (shading "pbr" refused), any mesh_file / skin_mesh_file must be a
  .glb in the package starting "glTF", base_under (or a 0x base_under_material) and cloth (true = 4 cm, or 0..0.3 m) need a
  mesh_file, an item with a mesh is PBR ("game" refused). The women's clothing ships as the mod ce_women (.sce, outside the
  repo: game-derived meshes) installed like any other.
- **Ids.** low 48 bits = FNV-1a 64 of `pack id \n key \n model hex` (key: the item's `id`, else its `image_file` lower case);
  material `0xCE5C << 48 | low`, texture `0xCE5D << 48 | low`. Stable across runs, so a saved skater (`SKATER.P` CAC slot 0,
  `record.txt`) finds the item again. I: no retail id has these top bits (none seen in the base + DLC cas_db listing).
- **Name, thumbnail, texture.** `CreateSkaterScreen::description` gives `#<name>`; the grid thumbnail `fe\cas\cosmetic-<id>`
  goes through `PauseMenuHost::cas_pool_texture` to `load_custom_cosmetic_thumbnail` (the item's thumbnail file, else the pack's `thumb.png` when the
  pack has one item, else the image; fitted on a transparent square); `CasLiveSkater::texture` loads the image (WIC, PNG or JPEG) for a `0xCE5D` id, scaled to
  powers of two of at most 2048 a side (the retail deck and shirt diffuse maps are 512 x 512, caps 256 x 256).
- **Gloss (the game's shading).** The retail character programs read the diffuse map's alpha as gloss. R: every retail
  diffuse sampled keeps it low (`skate3_cosmetics_tool template` dumps, 2026-11-26: the stock deck mean 20 top / 26 bottom of
  255, t-shirt 32, long sleeve 16, hoodie 17, jeans 30, fitted cap 17-21) and it holds the surface only (grip grain, bolt
  holes, wear on the graphic side, fabric folds), never the graphic. A pack image without alpha reads 255 everywhere: a
  fully glossy item (the user's play test: "the board is shiny"). So `CasLiveSkater::texture` gives the item's image the alpha
  of its base variant's diffuse, resampled bilinear to the image's size (`copy_custom_cosmetic_gloss`); the image's own alpha
  is never used there. PBR items are not affected (their gloss is the roughness map).
- **Cached builds.** A built skater (`custom.s3skater`, the default / demo / teammate / setup caches) is reused while its
  profile text matches, which a changed pack image does not change. `CasLiveSkater::save` writes `<stem>.cosmetics.txt` (per
  custom item: base variant, shading, each file's size and time, and the rules' version `custom_cosmetics_build_version`);
  `cas_banks_current` (every cache) rebuilds when it no longer matches, or, without one, when `<stem>.profile.txt` names a
  `0xCE5C` item (a build from before the stamps). The launcher copies a pack only when it changed and keeps file times
  (`shutil.copy2` / `copytree`), so a launch does not rebuild.
- **A pack that is gone.** `record_from_save` leaves out a part the table does not have; `ensure_loaded`'s port-policy loop
  gives a slot whose saved material is a `0xCE5C` id its default part (`GetDefaultPartID`), as for the two `.xml`-only parts,
  so the skater keeps a top / pants / deck. Finish writes the default into the save.
- **Folder.** The library reads no folder until the game sets one (`set_custom_cosmetics_dir`), so the tools and tests see the
  retail data. `deck_viewer_main`: `local/cosmetics`; `--cosmetics-dir DIR`; `--no-cosmetics`. The playtest layout passes
  `--cosmetics-dir <exe folder>\cosmetics`.
- **Launcher.** `cosmetics_texture` is a known mod type. Import (`.sce`, `.zip` or a mod folder, button / drag and drop / CLI
  `mods install`) runs `check_cosmetics`: every image present and a PNG / JPEG, every model an alias, a model name or an id,
  every category known. At launch of the Community Edition game `sync_cosmetics` makes `<game folder>\cosmetics` hold exactly the
  active profile's enabled cosmetics mods (copies only new / changed ones; a pack folder without `.sce-launcher.json` is the
  player's and is never touched; an enabled mod whose folder name a player's pack already uses is reported, not copied). The
  recomp build gets none (logged).

## 1b. PBR items (P: HOST shading, user 2026-11-26: "make possible to put direct x style file types eg _normal _roughness etc and
## the game read it properly ... I think adding a new shader is a cleaner idea")

- **Maps.** `normal_file` / `roughness_file` / `metallic_file` / `ao_file` / `emissive_file` in info.json, else found beside the
  image by name (`find_custom_cosmetic_maps`: `<base>_normal`, `_roughness`, `_metallic`, `_ao`, `_emissive` and their common
  spellings; `<base>` = the image name without `_basecolor` / `_albedo` / `_diffuse` / `_color` ...). Normal maps are DirectX
  style (green down) unless `normal_format` is `opengl` or the name says `_gl`. Any map, or `"shading": "pbr"`, makes the item PBR.
- **Material.** `CasLiveSkater::material` builds a PBR item with `build_custom_cosmetic_pbr_material`, not the TU3 program bank:
  map kinds 11 PBR strip (8 words: magic `S3PB`, flags 1 normal / 2 OpenGL green / 4 packed map / 8 emissive, 2 the emissive map's
  id and 3 the strip's own id (patched by `attach_material_maps`), 4 emissive strength), 12 base colour, 13 normal, 14 occlusion /
  roughness / metallic in R / G / B at the base colour's size (defaults 1 / 0.8 / 0), 15 emissive. `attach_material_maps` sets
  `SkaterMaterial::host_pbr` with albedo = 12, normal = 13, specular = 14, params = the strip; `visual_map` gives it
  `visual_material_flags::host_pbr` (bit 30). The `.s3matx` reader / writer take kinds up to 15, so the finished skater and its
  board keep it outside the Edit Skater set.
- **Shader.** `renderer/shaders/map.frag`, the `pbr_material` branch (before the legacy strip path; the native bank word `m3.w`
  is 0, so it is never a translated program): the tangent frame from screen-space derivatives (T = dP/du, B = dP/dv, taken in the
  uniform block with the other derivatives; B is +v = down the image, so a DirectX map's green maps on it as it is), GGX /
  Smith-Schlick / Schlick Fresnel under the scene sun (`s3_frame.host_sun`, 0.55 x its temperature colour) and its cascade shadow
  (`s3_environment_csm`, normal offset 0.03), a sky / ground hemisphere ambient (0.22 / 0.10) with Karis' analytic split-sum for
  the ambient specular, times occlusion; `tone_out(light x exposure x host exposure)` as the native programs. The emissive map is
  added after the sky tint and lamps (its own light), before the fog. Street Lamps' highlight uses the item's normal and
  1 - roughness as its gloss. The light levels are display choices, not retail data.
- **Checks.** ctest `custom_cosmetics`: the maps found by name, `shading` / `normal_format`, the five maps and the strip's words,
  the packed map's channels, `attach_material_maps` (ids, strip patch, the other part untouched), a `.s3matx` save / load of
  kinds 11..15. The shader compiles in every map variant (`-Werror`). Not checked: how it looks in a game (a user test).

## 2. The aliases (R: names and ids read from the base game's cas_db with `skate3_cosmetics_tool list`, 2026-11-26)

`custom_cosmetic_aliases()` (C++) and `MODEL_ALIASES` (launcher) list the same names (launcher test `test_the_aliases_are_the_games`).
Every alias resolving to a part with a loadable texture is checked by ctest `custom_cosmetics`.

| Alias | Slot | What | Retail model | Model id |
| --- | --- | --- | --- | --- |
| `skateboard` | SkateBoard | the stock deck (grip on top, graphic underneath) | `skateboard` | `0xf2c517ee8b8359da` |
| `deck` | SkateBoard | the same as skateboard | `skateboard` | `0xf2c517ee8b8359da` |
| `wheels` | SkateWheel | the stock wheels | `skatewheel` | `0x87d0fa0ea0366b23` |
| `trucks` | SkateTruck | the stock trucks | `skatetruck` | `0xc6f01c93097b7fb5` |
| `shortsleeve_male` | OuterTorso | short-sleeve T-shirt (male) | `shortsleeve_tshirt_medium_hem_male` | `0x9ca4458c26d40530` |
| `shortsleeve_female` | OuterTorso | short-sleeve T-shirt (female) | `shortsleeve_tshirt_female` | `0xc533893dc2e8db16` |
| `longsleeve_male` | OuterTorso | long-sleeve T-shirt (male) | `longsleeve_tshirt_low_hem_male` | `0x9ca4448c26d4049a` |
| `longsleeve_female` | OuterTorso | long-sleeve T-shirt (female) | `longsleeve_shirt_female` | `0xe7006815b1b50b87` |
| `tanktop_male` | OuterTorso | tank top (male) | `tanktop` | `0xa3a732c5dd7e7e2c` |
| `tanktop_female` | OuterTorso | tank top (female) | `tanktop_long_female` | `0xf16fdd89719004b4` |
| `polo_male` | OuterTorso | polo shirt (male) | `shortsleeve_polo_shirt_male` | `0x9ca4448c26d4049b` |
| `polo_female` | OuterTorso | polo shirt (female) | `shortsleeve_polo_female` | `0x9e193369b33ef6d5` |
| `buttonshirt_male` | OuterTorso | short-sleeve button shirt (male) | `shortsleeve_buttonup_shirt_closed_male` | `0xb803b68ce3267a72` |
| `buttonshirt_female` | OuterTorso | short-sleeve button shirt (female) | `shortsleeve_buttonup_shirt_closed_female` | `0x9e243339e5053486` |
| `longsleeve_buttonshirt_male` | OuterTorso | long-sleeve button shirt (male) | `shirt_ls_buttonup_male` | `0x9ca4458c26d40533` |
| `longsleeve_buttonshirt_female` | OuterTorso | long-sleeve button shirt (female) | `shirt_ls_buttonup_female` | `0xc5338f3dc2e8c55f` |
| `hoodie_male` | OuterTorso | pullover hoodie (male) | `hoodie_baggy_pullover_male` | `0x9ca58c8c26aba3a6` |
| `hoodie_female` | OuterTorso | pullover hoodie (female) | `hoodie_hooddown_pullover` | `0xca1abfbf7c38c22d` |
| `zip_hoodie_male` | OuterTorso | zip-up hoodie (male) | `hoodie_zipup_male` | `0x9ca4468c26d40737` |
| `zip_hoodie_female` | OuterTorso | zip-up hoodie (female) | `hoodie_zipup_female` | `0xc5338f3dc2e8c55e` |
| `sweater_male` | OuterTorso | pullover sweater (male) | `sweater_pullover_male` | `0x9ca4448c26d404cd` |
| `sweater_female` | OuterTorso | pullover sweater (female) | `sweater_pullover_female` | `0x9e243339e50534d1` |
| `jacket_male` | OuterTorso | track jacket, closed (male) | `track_jacket_closed_male` | `0x9fc5fb2d1c48a2bb` |
| `jacket_female` | OuterTorso | track jacket, closed (female) | `track_jacket_closed` | `0xc784db8a8b4a2feb` |
| `windbreaker_male` | OuterTorso | windbreaker, closed (male) | `windbreaker_closed_male` | `0x9ca4448c26d404ce` |
| `jeans_male` | Pants | straight-leg jeans (male) | `denim_straight_leg_pants_male` | `0xd92b14a037b78985` |
| `jeans_female` | Pants | straight-leg jeans (female) | `straight_leg_denim_pants_female` | `0xb6cd59496b0a17ed` |
| `skinny_jeans_male` | Pants | tight jeans (male) | `denim_tight_pants_male` | `0xd92b14a037b78982` |
| `skinny_jeans_female` | Pants | tight jeans (female) | `denim_tight_famle` | `0xdfeecb9b0455daed` |
| `baggy_jeans_male` | Pants | baggy low jeans (male) | `jeans_straight_leg_baggy_low_waistline_male1` | `0xabc8157be32a69f4` |
| `cargo_pants_male` | Pants | cargo pants (male) | `cargo_pants_male` | `0xdf3bbacfdeb4b6f2` |
| `sweatpants_female` | Pants | wide sweatpants (female) | `wide_sweat_pants_female` | `0xcb0147d1a90c70d8` |
| `shorts_male` | Pants | long shorts (male) | `long_shorts_male` | `0x9af3a3feb898bae2` |
| `shorts_female` | Pants | frayed denim shorts (female) | `shorts_denimfrayed_female` | `0xe640c52571e5684b` |
| `cargo_shorts_male` | Pants | cargo shorts (male) | `cargo_shorts1_male` | `0x9e39d7492d1d3f65` |
| `cargo_shorts_female` | Pants | cargo shorts (female) | `cargo_shorts_female` | `0xbdaab1edf427f1f7` |
| `cap_male` | Hat | fitted cap, forwards (male) | `fitted_cap_male` | `0x87f753160a72348f` |
| `cap_female` | Hat | fitted cap, forwards (female) | `fitted_cap_female` | `0xed9d10f3c2e8816f` |
| `cap_backwards_male` | Hat | fitted cap, backwards (male) | `fitted_cap_male_4_backward` | `0xfcba08860c7d2eaf` |
| `cap_backwards_female` | Hat | fitted cap, backwards (female) | `fitted_cap_female_4_backward` | `0xd2ee47b36eba8cb6` |
| `snapback_male` | Hat | New Era cap (male) | `new_era_hat_male` | `0x983fd27e12e4457c` |
| `snapback_female` | Hat | New Era cap (female) | `new_era_female` | `0x94029e63a6694926` |
| `trucker_hat_male` | Hat | trucker cap (male) | `trucker_cap_male` | `0x983fd27e12e4452b` |
| `trucker_hat_female` | Hat | trucker cap (female) | `trucker_cap_female` | `0xa9a97a898ebe2ffc` |
| `beanie_male` | Hat | beanie (male) | `beanie_hat_male` | `0x983f077e12fbb6db` |
| `beanie_female` | Hat | beanie (female) | `beanie_hat_female` | `0x83df9eb3bd8c6660` |
| `bucket_hat_male` | Hat | bucket hat (male) | `bucket_hat_male` | `0xd711a95c9e3f3ff2` |
| `bucket_hat_female` | Hat | bucket hat (female) | `bucket_hat_female` | `0x870ecf33a3331c25` |
| `helmet_male` | Hat | skate helmet (male) | `helmet_generic_male` | `0xc2ce7955e7ba5142` |
| `helmet_female` | Hat | skate helmet (female) | `helmet_generic_female` | `0xed034a24374c8d35` |
| `shoes` | Feet | skate shoes (both) | `skate_shoes` | `0x85b73da337acc9ce` |
| `hightops` | Feet | high-top shoes (both) | `sk8_hi` | `0xea5f1f906cf3fa3f` |
| `socks_male` | Sock | regular socks (male) | `regular_socks` | `0xe7b1c2d4fd76cc6b` |
| `socks_female` | Sock | regular socks (female) | `regular_socks_female` | `0xb627ee1994c797bd` |
| `knee_socks_male` | Sock | knee-high socks (male) | `kneehigh_socks` | `0x8970f0fe6b3de278` |
| `knee_socks_female` | Sock | knee-high socks (female) | `kneehigh_socks_female` | `0xd63c75b4f8bc8c46` |
| `cigarette` | Equipment | Dan Drehobl's cigarette, at the lips (marquee prop) | `dan_drehobl__cigarette_prop` | marker 0x534D (marquee.big) |
| `backpack` | Equipment | Mike's backpack (marquee prop) | `mike_prop__bag_mike` | marker 0x534D (marquee.big) |
| `wristband` | WristItem | leather wristband (male) | `wristband_leather` | `0xc63864daf384f549` |
| `watch_male` | WristItem | Nixon watch (male) | `watch_nixon_0` | `0xec68daa7fa0b9457` |
| `watch_female` | WristItem | plexi watch (female) | `watch_plexi` | `0x8aae0ed5d0e4cc92` |
| `bracelet_female` | WristItem | bead bracelets (female) | `bracelets_bead_flag` | `0xd45622cc20a4d7d8` |
| `ring_male` | Accessory | plain ring (male) | `ring_regular_77ee18` | `0xfb7831ff8d3c359b` |
| `ring_female` | Accessory | ring (female) | `ring_08rr18_female` | `0x8ecb3a4fd3b7ed8f` |
| `necklace_male` | Jewellery | leather necklace (male) | `necklace_leather_male` | `0x97777ef21fb840b8` |
| `necklace_female` | Jewellery | leather necklace (female) | `necklace_leather_female` | `0xeb4f1b88c519e390` |
| `chain_male` | Jewellery | long silver chain (male) | `necklaces_long_silver_chain_male` | `0xf104685e7fe58276` |
| `chain_female` | Jewellery | long silver chain (female) | `necklace_long_silver_chain_female` | `0x80afd9ac6842540a` |
| `pendant_male` | Jewellery | dog tag pendant (male) | `pendant_dogtag_male` | `0xb367944ae036eafa` |
| `pendant_female` | Jewellery | dog tag pendant (female) | `pendant_dogtag_female` | `0x89a7f1790e0140ed` |
| `glasses_male` | Glasses | full-frame glasses (male) | `glasses_0_fullframe_male` | `0xc299827937b843cf` |
| `glasses_female` | Glasses | full-frame glasses (female) | `glasses_0_fullframe_female` | `0xb83c6dc7084a5377` |
| `sunglasses_male` | Glasses | aviator sunglasses (male) | `aviator_sunglasses_male` | `0x951c81a16716fbff` |
| `sunglasses_female` | Glasses | aviator sunglasses (female) | `aviator_sunglasses_female` | `0xe30984fc8ff1eef4` |
| `undershirt_male` | InnerTorso | the tee under an open top (male) | `shortsleeve_tshirt_medium_hem_inner_male` | `0xae9ed937cdae2b01` |
| `undershirt_female` | InnerTorso | the tee under an open top (female) | `shortsleeve_tshirt_medium_inner_female` | `0x99682ac8c94c94ac` |
| `head_female` | Rostral | the female head: a prop worn on the head stands on it (needs `slot` and a mesh) | `female_thin_head` | `0xf2fdb9aa8ec6271c` |
| `head_male` | Rostral | the male head: a prop worn on the head stands on it (needs `slot` and a mesh) | `head_mesh` | `0x9461df2eb3d482dc` |

**Marquee props and item codes (HOST, user 2026-12-02: "expose the cigerette and blackpack by name in the custom cosmetics then allow
any of the skate 1-2 or marquee available with the right code").** open_cas_sources merges the Skate 2 / Skate 1 cas_dbs and
marquee.big into the cas_db before apply_custom_cosmetics, and CasSession::ensure_loaded adds their parts before
add_custom_cosmetic_parts, so an item can name any of their models: by name (the two aliases above), by marked id, or by the code
Edit Skater copies in developer mode (launcher Settings > Developer passes `--developer-mode`; Ctrl+C over an item list, the
highlighted entry, CreateSkaterScreen::item_code): `0x<model>:0x<variant>` (a pack item: its model and base variant). The pack
reader splits it into `model` and `material` (an explicit `material` wins); the launcher's check and the Cosmetic Builder's Model
box do the same. Such an item's part copies the model's part (fit, slot, gender) and is listed as Custom Cosmetics (PartDb::add:
every pack material / model, whatever its base's source); the geometry still goes through that source's fitting (the asset id keeps
its marker: marquee rebind, foreign garment fit, the backpack fit). Category `props` / `prop` / `equipment` = the Equipment slot.
PartDb::add_foreign_parts (and the .xml fallback PartDb::load) skip a pack material listed in the model's LOD 0: taken as one of the
model's own rows (an in-game variant, IsUsedInGame 1) it hid the item, and add_custom_cosmetic_parts found the row there and added
none (custom_cosmetics_tests: every alias item an Edit Skater part, the two marquee props included).

Base variants seen with `template`: `skateboard` 0x0000477803e38817 (diffuse 512 x 512: grip on the top half with the bolt holes,
the graphic on the bottom half, the ply edge in a strip at the right: the same layout as the launcher example's 4096 x 4096
image), `shortsleeve_male` 0x2c7f381700171971 (512 x 512), `jeans_male` 0x2c7f3817000209a9 (512 x 512), `cap_male`
0x00004fcb03e38817 (256 x 256).

## 2b. Cosmetic Builder previews (P: HOST, user 2026-11-26: "a dev toggle to the launcher ... cosmetic builder ... a place to put
## your images a place to fill out all the metadata feilds and a thing that renders the previews with the actual game 3d models")

- Launcher: developer mode (settings.json `ui.developer_mode`) shows the Cosmetic Builder page (gui/cosmetic_builder_page.py,
  backend/cosmetic_builder.py): the form and image slots write a pack folder (files named after the item, maps named in info.json,
  `id` kept from an opened pack so the material ids do not change), checked with `check_cosmetics` + `validate_metadata`.
- Preview: the selected item alone is staged as a pack in a scratch `cosmetics` folder, with an empty scratch profile, and the
  launcher runs `skate 3.exe --hidden --mute-audio --no-controller --window-size 1280,720 --cosmetics-dir <scratch>
  --profile-dir <scratch> --cosmetic-preview <out> --cosmetic-preview-angles 8`.
- Game (tools/deck_viewer/main.cpp `cosmetic_preview_frame`): deck_viewer_main rewrites the arguments as the crossbar's Edit
  Skater arrival does (map private/cas/CreateSkater.skate, `--scene-picker --cas`, spawn -0.05,0,-2.5); launch_player_skater
  gives the set its skater (the default one: the profile is empty). Each frame in the set, once Edit Skater's session is loaded and
  active: `CasSession::dress_new_player(part)` (InitializePlayer's new skater of the part's gender, `new_player`, shared with the
  gender switch, plus the part in its slot), `camera_key` = the cac_camera of the slot's grid (create_skater.cpp kOptions: Hats
  0x256799DCA03F926D, tops 0x1CDBC33D837B77BF, Legs 0xDB2F5ED81CBD0EEB, Shoes / Socks 0xBFA91A11EC028D11, Boards
  0xA9A4A1C434A3E055), `rotation` = the LT / RT turn. After the live rebuild (`shown_revision`) and 45 frames (8 between turns),
  `request_capture(.., without_ui)` -> `item<i>_<k>.png`; after the last item `request_close`. About 11 s for 8 views.
- Edit Skater pictures (user 2026-11-27: "a button that makes the thumbnail so renders it like as the object with a transparent bg
  like the game does"). R: the retail ones are fedynamic.big data/fe/cas/<gender>/<slot>/<model>_<material>.rx2, 128 x 128 RGBA:
  the item worn by the skater (arms, hands, neck show), no set, alpha = the skater, close on the item (a tee neck to waist, jeans
  waist to ankles, shoes with the turn-ups); a deck alone, turned diagonal (top left to bottom right), close on its graphic.
  `--cosmetic-thumbnail OUT`: the same set run, the standing camera (a board part: Boards), then the skater photo's draw
  (DebugViewer::PhotoFrame: no set, shadows, UI or post) with `matte` (drawn on black and on white in one frame: alpha =
  1 - max(white - black), colour = black / alpha) and the board's / the skater's ranges left out (FrameParams board_ranges /
  actor_ranges: in the set the skater rides the board stream, board_stream_includes_actor). main.cpp cosmetic_thumbnail_image
  crops the slot's share of the skater's height (cosmetic_thumbnail_band, P: read off the retail pictures) and writes
  item<i>_thumb.png at 256 x 256 (4 x 4 samples a pixel, premultiplied). About 6 s.
- Picture pose (user 2026-11-27: "the framing seems a little off see how retail is closer and head tilted down and the arm is
  still holding the board in the shirt photo"). The set's waiting loop CAS_STAND holds the board up in one hand; the retail
  pictures have the arms hanging. R: cac_edit_male / _female.abin hold CAS_STAND, CAS_STAND_BUFF / _SLOUCH / _STIFF and
  CAS_SINGLE_POSE_1..8 (`skate3_clip_bank_list`). P: CAS_SINGLE_POSE_1 (arms hanging by the sides, chosen against the retail tee
  from all eight; 3 tucks them behind) is held for clothing pictures (cas_photo_pose, the photo's reader: the clip's end over CAC_MALE / CAC_FEMALE), a board
  part keeps the loop. A hat bows the head 40 degrees (NECK a third, HEAD two thirds, about the shoulders' axis;
  cosmetic_bow_head), turns the skater -25 degrees (the retail caps: the brim to the lower left) and is framed on the whole cap
  from just above its crown, the face below. Shoes and socks turn the skater 50 degrees (the retail pair is seen from the
  front left) and fill the picture's width, the turn-ups above. All P, by eye against the retail pictures. Diagnostics:
  `--cosmetic-thumbnail-pose CLIP`, `--cosmetic-thumbnail-head-pitch DEG`, `--cosmetic-thumbnail-turn DEG`, and
  `--cosmetic-thumbnail-retail NAME,...` (retail parts by their picture name `<model>_<material>` in place of the custom items:
  the same item's picture made here beside its retail one; user: "use existing textures and rerender ... to compare"). Compared
  that way (2026-11-27): the tee, a trucker and a fitted cap, straight-leg jeans, Cardiel shoes, the japan deck.
- Picture cameras placed by hand (user: "give me a blender file with the models setup with the textures linked and cameras for
  each one ill position it for you and then you can do it"). `--cosmetic-thumbnail-export` writes each item's posed scene
  (DebugViewer::export_posed_obj: posed_board's board or skater slice, world space, y up, as OBJ + MTL + PNG; the colour map is
  the material's albedo, else the native input profile's first picture; map_d only where the game draws coverage, alpha_mode
  != 0, since an opaque part's texture alpha is its gloss) and camera.json (the set camera and the picture's crop).
  tools/blender/cosmetic_picture_cameras.py `build` makes a .blend of them (per item an origin empty 3 m apart, the model, a
  square camera aimed as the crop was, the retail picture as its half transparent background), `render` draws each camera,
  `read` gives each camera back in game space (eye, look-at, up, vertical fov) as JSON and as the lines
  `--cosmetic-thumbnail-cameras FILE` reads (`none`: no cameras). Round trip checked: the game's picture through a camera read
  back from the .blend has the same cut-out box as Blender's render of it (jeans, cap, deck: identical to the pixel).
  The user's cameras (picture_cameras.blend, 2026-11-27) are the defaults (CosmeticPreview::cameras): OuterTorso (and
  InnerTorso), Hat (the trucker cap's), Pants, Feet (and Sock), SkateBoard. With one the skater stands as exported (no turn,
  no tip; the hat bow stays) and the picture is the camera's square (the capture's centre 1080 x 1080). Other slots (trucks,
  wheels, accessories) keep the band crops. P: one camera for a slot is set on the male skater; a female item is framed by
  the same camera.
- The tile icon (user: "yk how theres a dlc icon make a use the s3ce icon for custom cosmetics"). R: createskater.apt's tile
  (mThumbnails.mThumb<n>) has `mIcon`, put on the frame labelled with CAC_GetInfoPanelType's answer (`owned` tick, `locked`,
  `dlc`, `new`); its glyphs are small pieces of createskater.rx2 (light blue). HOST: part_status answers `dlc` for a custom
  item that is not worn (worn: the tick, as a DLC item), and CreateSkaterScreen::shape_override (AptHost's hook, as the Media
  Controls cover) draws the S3CE badge (ce_mods_icon::make_badge_texture: the Mods menu emblem alone in the tile glyphs'
  light blue with their soft glow, no tile; user: "just the blue thing ... no border") over the box of mIcon's first shape and drops the others, only on tiles whose picture (the ImageRenderComponent's
  index -> RetailScreen::image_assets_) is a `cosmetic-` thumbnail. The DLC filter is unchanged (it reads DlcID).
- Checked 2026-11-26: the user's 4096 PBR shirt (8 views, torso camera), the example deck (Boards camera: graphic, then grip),
  showcase jeans (legs) and cap (head); the launcher page drives the same run through QProcess (offscreen capture).

## 2c. Props: other lists, gender copies, wear styles of a pack item, ropes (P: HOST, user 2026-12-04: "right got alot of props
## added, make these work, all of them are gender nuetral but some might need slightly changing to work with men and women, for the
## chain and the headphone wires add stiff physics shi thats on the hair but like stiffer as its a chain and the wire")

The user modelled headphones (on the head, round the neck), AirPods (both, left, right), wired earbuds (both in, one out: its pod
hangs on its wire), a wallet chain (1-3 strands: link cards instanced along curves by geometry nodes), gloves (full, fingerless)
and piercings (septum ring, nose stud, ear studs, brow bar, lip ring) around their own skater in a workspace .blend
(`cosmetic_garments.py workspace`). Asked (AskUserQuestion): headphones and earbuds in Props, the chains in Belts, the variants as
"One item, wear styles".

- R (cosmetics tool `list`, 2026-12-04): Skate 3's cas_db has no Belt and no Piercings model at all (the Belts list holds Skate 1's
  belts, which only a machine with Skate 1's data has); Equipment holds only the marquee characters' props. Skate 3's part table
  has the Piercings slot and Edit Skater's menu table has the Piercings menu (rows per place, cameras), but no menu of the game
  opens it (no option lists 33) and no part carries a place for the Lip row.
- R (rig JSON of the two genders' bodies): every joint of the female and the male skeleton binds at the same place (Hips 0.921,
  Head 1.585, LeftHandIndex3 ...): only the surfaces differ. The user's own skater's body sliders moved her head under 2 mm and
  her hips under 6 mm off the neutral body, so her workspace is used as the neutral female.
- P: `"slot"` puts an item with its own mesh in another list (custom_cosmetic_target_slot: Equipment, Belt, Piercings, WristItem,
  Accessory, Jewellery, Glasses: never a garment's slot); its part is a copy of the model's part moved to that slot (not skinned),
  `"location"` its piercing place. The model lends skeleton binds, body-shape targets (nearest base vertex) and gender: the head
  of the gender for what the head wears (piercings follow the face sliders), the jeans for the chain, a watch for the gloves.
  One pack entry per gender, each with its own mesh (the gender's base model shows it only to that gender).
- P: `"style_of"`: the entry's part joins the named entry's wear-style group, not its default; PruneWearStyles folds a pack
  item's groups in every list (the game's own parts there keep every entry); in the multi-select lists (now with the piercings)
  the toggle, the worn tick and Edit Clothing's style row act on the item worn in any of its styles, and a list of one piercing
  place removes only its own.
- P: Back Alley Pete's lists row 33 (Piercings) after the tattoos; f_lip takes `location == "lip"`.
- P: `"rope"`: attach_custom_cosmetic_cloth without the 2 mm weld (a 1 mm wire's round would be one point: every vertex takes its
  particle's place) and with each loose piece held to every piece it touches (their nearest points within 4 mm); 2.5 cm sway
  unless `"cloth"` says (the pack: earbuds 2 cm, chain 3 cm); the top 3.5 cm fixed as for cloth (the pods in the ears, the chain's
  two ends at the belt).
- P: `"over_clothes"` (drape_custom_cosmetic_over, at the skater's build, cached per item, clothes and gender): a ray from the
  body's axis (x 0, z -0.02) out through each point; a point the worn top / trousers cover (any face within 10 cm beyond it) goes
  past the farthest face + 4 mm; the moves are averaged along the item (30 passes, never under a point's own need), only up to 6 cm
  above the highest covered point, pieces under 3 cm whole; the rope / cloth effect is then built on the draped shape (its own key
  per outfit). Measured: a female tee sits 2.5 cm (median) off the chest, a hoodie 5 cm, so no fixed lift suits both bare skin and
  clothes (the user's skater wears an off-shoulder top). Test build: the left-out earbud wire 1112 of 1628 points moved over a tee.
- P: the wallet chain was link cards (one quad per link, a black ring cut out of chainlink.png by its alpha; the user's material is
  silver, metallic, the image only its alpha): in the game it did not show at all, with the cloth on or off. The cut-out keeps alpha
  over a half; the texture's smaller levels average a thin ring under that, so every link was cut. cosmetic_props.py `links` makes
  each card a real oval tube in its plane (32 points, 8 x 4 faces; the alternating flat / on-edge links are the user's own
  instancing), silver, metallic 1, roughness 0.22: 80 links a strand, 5,120 triangles.
- P: Edit Skater pictures of props, belts and piercings: the band of the skater the item's mesh spans (custom_cosmetic_mesh_heights,
  the skater about 1.76 m, 3 cm or more around it, at least 10 % of the height); previews: piercings and glasses on the head
  camera, belts on the legs', wrist items on the wrist list's.
- P: a custom-mesh wrist item trims the arm under it (trim_custom_cosmetic_covered, 1.5 cm): a hand would come through a glove
  as it bends, and a man's hand is a little bigger than the one the glove was made on.
- P: `tools/blender/cosmetic_props.py` + a spec beside the .blend (`Custom textures\items\props_spec.json`): each style's objects
  realised (instances, curves, modifiers), weighted (rigid / pieces / skin from the gender's body), the other gender's copy fitted
  (each point's signed distance to the first body kept to the second, the change smoothed over the item, small pieces whole;
  measured: the chain sank 1.2 cm into the man's jeans, the ear studs floated 4 mm off his ears), flat PBR swatches from the
  objects' Principled values, info.json. 42 entries (13 items, their styles, both genders).

## 3. Checks

- ctest `custom_cosmetics` (`assets/tests/custom_cosmetics_tests.cpp`): info.json parsing and refusals; with the game data,
  every alias names a model of its slot; a pack with every alias plus a test pack (deck, long sleeve, jeans, cap, a missing
  model): 60 of 60 items load, each a material with only the diffuse swapped, a listed part alone in its wear-style group, not
  tinted, not locked, its texture (64 x 128) and thumbnail (fitted on a transparent 128 x 128) load; the same ids on a reload;
  `copy_custom_cosmetic_gloss` (bilinear retail alpha, colour kept); `thumb.png` as a one-item pack's thumbnail (an item's
  own wins, several items keep their images unless one names it); the build stamp (written, out of date after an image
  changes, removed without custom items, a stamp-less build with a custom item in its profile text is out of date).
- Launcher `tests/test_cosmetics.py` (19): package checks, `.zip` and folder installs, the example pack, the alias lists equal,
  the game folder sync (copy, no re-copy, version change, disable, uninstall, a player's own pack left alone).
- Not checked by a test: the item drawn on the skater in Edit Skater and in Free Play with the native shading banks (a user
  test), how an item looks on a model whose retail variants are all colourizable.

## 4. Open

- Online: another player's game has no such material; their build of your skater leaves the part's material out
  (`CasLiveSkater` puppet: approximate shading) and rides the shared board. Sending the base variant instead is not done.
- A pack changed while the game runs is read at the next start (the CAS data is opened once).
