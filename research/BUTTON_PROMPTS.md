# Button prompts: Xbox or PlayStation pictures, by the pad in use (HOST)

User, 2026-11-23: "controller input detector to change the on screen button types ps/xb / pull the ps3 controller buttons
from my skate 3 files, you can read the psgs from the game files psgs are literally just dds wrapped with a weird header".

Not a TU3 behaviour: the Xbox 360 game only ever shows its own pad. This is HOST code on top of the retail UI.

## What it does

The on-screen button pictures follow the controller the player used last. A PlayStation pad (DualShock 3, DualShock 4,
DualSense: the pads the pad manager reads over HID) shows the PS3 game's own pictures (Cross, Circle, Square, Triangle,
L1, R1, L2, R2, L3, R3, Start, Select, the sticks, the d-pad); anything else shows the Xbox ones, as before. Two players
on different pads each see their own buttons after their own input (Party Play turns).

It switches every picture the game draws from its glyph table: the movies' button items (legends, the trick guide, HUD
prompts, the sign-up marker) and the buttons inside texts (`<B:name>` tags).

## The pieces

| Part | Where |
| --- | --- |
| Which style to show | `include/skate3/input/button_style.hpp`: `ButtonStyleDetector` (pure; the pad that last gave an input), `style_of(Handler)`, `button_style_setting` |
| The handler behind a game slot | `input::pad::Manager::slot_handler` (`src/input/pad_manager.cpp`: filled on every poll, automatic and config mode) |
| The PS3 game's glyphs | `assets/include/skate3/assets/ps3_buttons.hpp`, `assets/src/ps3_buttons.cpp`: `decode_rps3_textures`, `built_in_ps3_buttons`, `load_ps3_buttons` |
| The built-in file | `assets/art/ps3_buttons/buttons.rps3`, packed into the exe by `assets/CMakeLists.txt` (`cmake/embed_files.cmake`) |
| The two glyph sets and the switch | `viewer/examples/pause_menu_host.hpp`: `add_playstation_buttons`, `set_playstation_buttons` (rewrites the `button_*.Texture` bindings of `fe_images` in place, so every screen's lookup and the `<B:name>` text glyphs follow) |
| Wiring | `tools/deck_viewer/main.cpp` (`==== button prompts ====`): the glyphs are read once, added to each scene's UI table, and the style is set after every pad read |
| Settings | `config.ini` `[controls]` `button_prompts = auto / xbox / playstation`, `ps3_files = <folder>`; flags `--button-prompts`, `--ps3-files`; environment `SKATE3_PS3_FILES` |

## The detector's rule

One update per pad read, from the four slots' pad words and handlers:

- An input is a button going down, a trigger pulled past a third, or a stick pushed past half way, that was not held on
  the read before. The pad with the newest input is followed. Held inputs and releases change nothing, so two pads held
  at once do not flip the pictures back and forth.
- Before any input: the first pad present. The followed pad unplugged: the first pad that is left. No pad at all: the
  style shown last (Xbox at the start).
- DS3 / DS4 / DualSense handlers are PlayStation; XInput, the keyboard and joysticks are Xbox.
- `button_prompts = xbox` or `playstation` overrides it.

A PlayStation pad that reaches the game as an XInput pad (Steam Input, DS4Windows) looks like an Xbox pad to it: use
`button_prompts = playstation`.

## Where the PlayStation pictures come from

They are the PS3 release's own art, built into the game (user, 2026-11-28: "just pack them in the game exe so a person
doesnt need like a whole differents games rips for some buttons"). The user chose to commit the stock file to the repo
over the alternatives (built in at build time from a local PS3 file, or drawing our own). This is an exception to the
retail-direct rule (`research/RETAIL_DIRECT.md`), made on the user's word. Until then they were read from the player's
own PS3 copy, and players without one saw the Xbox pictures.

- The file: `assets/art/ps3_buttons/buttons.rps3`, the stock `buttons.rps3` taken unchanged out of the BLUS30464
  `fedynamic.big` (279,992 bytes; SHA-256 in that folder's README). It is decoded at run time like the file in the
  `.big`. The log line is `BUTTON_PROMPTS PlayStation buttons: 66 pictures from built in`.
- A player's own PS3 copy still wins when one is named (`ps3_files` / `--ps3-files`, then `SKATE3_PS3_FILES`), for
  modded button art. A named place that does not hold them is logged (`BUTTON_PROMPTS   tried ...`), and the built-in
  set is used. The old default places (`gamedata\ps3`, `ps3`) are no longer looked in.

The PS3 file and its names:

- File: `data/fe/source/images/buttons/ps3/buttons.rps3` inside the PS3 game's `fedynamic.big` (the Xbox one is
  `data/fe/source/images/buttons/xbox360/buttons.rx2` in the Xbox `fedynamic.big`). The PS3 `.big` is the same EB v3
  container; `assets::BigArchive` reads it unchanged.
- Both files hold the same 66 textures of 64 x 64 under the same names, so no mapping table is needed: `button_A` is
  Cross on PS3, `button_B` Circle, `button_X` Square, `button_Y` Triangle, `button_L_Bumper` L1, `button_L_Trigger` L2,
  `button_Back` Select. Each has a `_hud` twin.
- A named place may be the PS3 game's folder (searched for `fedynamic.big`: the folder, `USRDIR\data\big`,
  `PS3_GAME\USRDIR\data\big`, then up to five levels down), a `.big`, or a loose `buttons.rps3` / `buttons.psg`.

### The `.rps3` / `.psg` layout (RW4 arena, PS3)

The same big-endian RW4 arena as an `.rx2` with the PS3's own pieces. Verified on the stock `buttons.rps3` (all 66
textures) and on a standalone `.psg` from the community's PSG tool (same magic and types).

| Offset | Field |
| --- | --- |
| 0x00 | magic `89 'RW4ps3' 00 0D 0A 1A 0A` (Xbox: `RW4xb2`) |
| 0x20 | dictionary count; 0x30 dictionary offset; 0x44 buffer base (the pixel area); 0x58 arena type 1 (Xbox 0x1000) |
| dictionary | 24-byte entries {ptr, reloc, size, alignment, type index, type id}; a pixel resource's ptr is relative to the buffer base |
| type 0x00EB000B | the reference table, as on Xbox: count, offset of the first record, 24-byte records {name offset, hash, guid, type, handle = the texture's dictionary index}, names as C strings relative to the table |
| type 0x000200E8 | the texture descriptor, a CellGcmTexture: u8 format, u8 mips, u8 dimension, u8 cube, u32 remap (0xAAE4), u16 width at +8, u16 height at +10, u16 depth, u32 pitch at +16, u32 offset at +20, u32 dictionary index of the pixel resource at +24 |
| type 0x00010034 | pixel data (Xbox 0x00010031) |

Formats: 0x86 DXT1, 0x87 DXT3, 0x88 DXT5, 0x85 A8R8G8B8; | 0x20 = linear, | 0x40 = unnormalised. The pixels are plain
DDS-order blocks (little-endian inside a block), row-major, top mip first: no Xbox tiling, no byte swap, no row padding.
Read: DXT1 / DXT3 / DXT5 and linear A8R8G8B8. Not read (the file is refused with the reason): swizzled uncompressed
formats. Only DXT5 was seen in game files; DXT1, DXT3 and A8R8G8B8 are tested on made-up arenas. Descriptor words +0x1C
(2) and +0x24 (0x55720088) are not understood and not needed.

## On this PC

- Stock PS3 art: `M:\Skate 3 Modding and saves\ps3 modding\skate 3\custom other textures\new start\BACKUP\fedynamic.big`
  (BLUS30464): the source of the built-in file (`skate3_big_extract <it> data/fe/source/images/buttons/ps3/buttons.rps3
  <out>`).
- The RPCS3 installs (`M:\rpcs3\games\Skate_3_BLUS\...`, the ONLINE copies) hold a MODDED `buttons.rps3` (371,864 bytes
  unpacked, Xbox-style art under the PS3 names): pointing `ps3_files` at them gives Xbox-looking pictures.

## Limits

- The movies' platform globals stay Xbox (`PlatformCurrent`, `GetPlatform`): the save icon and anything else a movie
  picks by platform is unchanged. Only the glyph table is switched.
- Text that spells a button as words (a localised "Press the A Button", if any) is not rewritten.
- Keyboard players see the Xbox pictures.
