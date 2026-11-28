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
