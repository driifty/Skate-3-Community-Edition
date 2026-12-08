# Full characters (Community Edition, HOST)

User 2026-12-08: "can you add support for full character swaps, where theres a new complete section in body mods, where you can
pick full characters that load from a glb file including allowing the person to change the skeleton, add the skeleton into the
blender cosmentic plugin". Settled with the user: bones may be moved or resized and extra bones hang off the game's (not a foreign
rig); the glb is the whole look (the board stays the record's); streamed online, "limit it to a set amount of verts if its too many
just load default skater, and allow a toggle in other that turns off custom mesh rendering".

Nothing here is retail behaviour: TU3 has no such feature. The design is this port's own.

## Pack entry and build

- `"character": true` in a cosmetics pack's `cosmetic_data` (custom_cosmetics.cpp parse_custom_cosmetic_pack): `mesh_file` (.glb),
  `gender` (female / male: the default skater it stands on), `thumbnail`, `id`, `name`. Registered by apply_custom_cosmetics
  (full_character.hpp set_full_characters), id `0xCE61 << 48 | FNV-1a(pack id "\n" entry id) & 0xFFFFFFFFFFFF`.
- read_full_character_glb (custom_cosmetics.cpp, the packs' glb reader): one skin; every mesh skinned to it or parented to a bone
  (rigid on it); bone names `[A-Za-z0-9_]{1,48}`, unique case aside; joints parent first; rest = inverse(inverseBindMatrix)
  translation (node world transform when the file has none); four heaviest weights of JOINTS_0/1; images decoded with WIC at powers
  of two up to 2048; at most 255 bones, 16 materials, 250,000 points; anything else refuses the character with a reason.
- build_full_character (full_character.cpp) on the reference skater (CasLiveSkater::character_reference: the default skater of the
  gender, composed from main.cpp default_recipe_text): a bone named as a reference joint is DRIVEN and carries the reference's
  inverse bind; any other is an EXTRA (must hang under a driven one) and carries its parent's. The glb's rest positions go in
  `SkaterModel::Skin::rest` / `driven` (bundles: an `S3RST01` chunk after the S3SKTR06 skin). One material per glb material,
  `Retail_FullCharacter<n>`, host PBR maps (kinds 11 / 12 / 13 / 14 / 15; glTF normal maps are OpenGL: strip flag 2), native frames
  from normals and UVs, front faces turned as the reference's.

## The retarget (why it works with the game's animation unchanged)

The host poses the skin exactly as it poses the game's skater (S = posed global * inverse bind, the inverse binds being the game's for
driven joints). With R(j) the 3 x 3 of S(j) (the bone's turn from the game's rest) and r(j) the character's rest position:

    p'(root) = S(root) r(root);   p'(j) = p'(parent) + R(parent) (r(j) - r(parent));   S'(j) = [R(j) | p'(j) - R(j) r(j)]

R of an extra joint is its parent's (so its S' is its parent's: it rides rigidly). This depends only on the character's joint
POSITIONS, not its bone orientations (Blender may roll bones freely). Only turns cross over: animated joint translations (a stretch,
the jaw's slide) do not, and the hips follow the game's with the rest difference turned with them, so longer legs stand taller and the
feet stay on the board in the stance poses.

Applied in DebugViewer::set_character_joint_poses / _named (the player, replays, Edit Skater's set) and set_extra_actor_poses (other
players), i.e. at the one place each joint palette reaches the renderer. replace_character renumbers a new skin onto the live joint
table by name: the rest set, the driven flags and the character's own hierarchy go with it; the retarget orders joints itself (a
renumbered table keeps no parent-first order).

Checked (assets/tests/full_character_tests.cpp): a rigid move of the game skeleton moves the character the same way; a spine bent 90
degrees turns the character's head about its own (moved) spine joint; the bundle keeps the rest set. In the game (2026-12-08, hidden
run, `--physical-skater --character`): a male skater 1.2x in every bone with a three-bone tail rides University on the board, feet on
the deck, the tail following the hips.

## Edit Skater

Body Mods' first row **Characters** (option 131, shown while a pack brings a character or one is worn) opens menu 40
`CharacterThumbnails` (the Custom Logos grid's layout 6): None (the remove picture) then each character (`fe\cas\cosmetic-<id>`:
load_custom_cosmetic_thumbnail resolves character ids). A picks (Record::character, the readable record's and the setups' host text
`character` line, the profile text's `character` line) and goes back to Body Mods. While one is worn, Merchandise's rows but
Skateboards, Accessories and Body Mods' rows show a popup and the description "hidden under your character" (the movie has no greyed
row). CasLiveSkater::build builds the character instead of the parts (cached by id and file time; the board's maps from the record's
board parts, else the set's deck lost its colour); the saved skater's build stamp carries the glb's size and time.

## Online

A character goes as S3CI version 1 items the server's check_item already takes (no new container, no server change):

- skeleton: slot `CharacterSkeleton`, model = the character id, material = the part count, location female / male, a 4 x 4 BC1
  picture, one mesh whose points are the joints (positions = rest, joint_index[0] = parent, the root its own index; one degenerate
  triangle);
- parts: slot `CharacterPart`, model = the character id, material = the part key (`0xCE62 << 48 | FNV-1a(hex id ":" index)`),
  base_under_material = the index, location opaque / mask / blend, cloth = the alpha cutoff; pictures image (base colour, factor
  baked), normal, roughness (occlusion / roughness / metallic packed), emissive; one skinned mesh on every joint, at most 65,536
  triangles a part.

Limits: 50,000 points (online_items.hpp character_stream_vertices) and 20 parts; past them the sender sends nothing for the character
and receivers draw the default skater. A receiver keeps the items by hash, assembles the character only when every announced item is
here (assemble_character: parts of that character on that skeleton, the joint graph a tree, the limits again), then builds it on its own
reference skater. Until then, past the limits, or with **Custom Meshes** off (Mods > Other, config.ini `online_custom_meshes`): the
default skater, and the items are not asked for. Custom Meshes off also draws received pack items with a mesh of their own as the
game's version (online_without_meshes).

Not verified live: two games trading a character through a 0.3.7 server (the local test server of 2026-12-05 is 0.3.6). The round trip
make -> encode -> decode_item -> assemble -> build is checked offline with `--character-online-test ID`.
