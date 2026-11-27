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
