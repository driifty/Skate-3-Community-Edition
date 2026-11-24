# The mods of Skate 3 Community Edition

The Community Edition mods are part of the game: they are C++ code in the exe, not files beside it. There is no `mods/`
folder, no script loader and nothing to install. Each mod can be switched on or off, from the launcher or in the game.

Until 2026-11-23 the same three mods were Lua scripts loaded from a `mods/` folder (a sandboxed `game` API, zip
installs). That loader is gone. The mods kept their names, menus, saved settings and log lines, so a player's settings
carry over.

## Built-in mods

| Mod | Id | config.ini key | What it does |
| --- | --- | --- | --- |
| Clean Replays | `clean-replays` | `clean_replays` | Hides the Show LS prompt and the optional FPS counter while the replay controls are hidden. Click the left stick again to show the controls. |
| Custom Logos | `custom-logos` | `custom_logos` | Your own PNG, JPEG and MP4 graphics in Edit Skater (Merchandise > Add Team Logo > Custom Logos): drop them on the game window while Edit Skater is open. Adds Control Settings > Mouse Lock. |
| Graphics Overhaul | `graphics-overhaul` | `graphics_overhaul` | Dynamic lighting and shadows, live reflections, skin that scatters light, challenge arrows as glowing neon tubes, custom HDRI skies (drop an `.hdr` or `.exr` on the window), street lamps that light up at night with a lamp and spotlight editor, fog and light bloom. Adds Control Settings > Debug Camera. |
| Skater Trail | `skater-trail` | `skater_trail` | A glowing neon trail behind your board, like the trail behind a leader you follow. Starts off. Its colour (your HUD colour by default, or one of 16), length (2 to 20 m), thickness and whether it lights the ground are its rows. |
| HUD Colours | `hud-colours` | `hud_colours` | Recolours the HUD and every menu: text colour, glow colour, glow strength. The blue challenge arrows and race markers in the world take the glow colour (or the text colour when only that is picked). |

With a mod off, the part of the game it touches is as the original.

## Switching a mod on or off

**From the launcher.** The launchers (`.bat`) start the game with `--config <config.ini>`. That file has a `[mods]` block:

```ini
[mods]
graphics_overhaul = on
hud_colours = on
custom_logos = on
clean_replays = on
skater_trail = off
```

`off` stops that mod for the next start. A key that is not in the file leaves the choice that is saved in the game. The
same from the command line, for a launcher that wants to force it: `--mod graphics-overhaul=off` (the id or the config
key; several `--mod` are fine) and `--mods off` / `--mods on` for all of them. The command line wins over the file.

**In the game.** Game Settings > Mods lists the mods. Select one, then `Enabled`: On / Off. It takes effect at once
(switching off puts the retail look back; switching on brings the mod's saved settings back). The choice is saved in
`local/mods.txt` and written back to the launcher's `config.ini`, so the two always agree.

Every mod is on unless it was switched off.

## Where a mod keeps its things

All under `local/` (the player's own folder, next to the profile and the caches; git ignores it):

| Path | What |
| --- | --- |
| `local/mods.txt` | the mods switched off in the game (`off <id>` lines) |
| `local/mod-data/<id>/storage.txt` | the mod's saved settings, one `key<TAB>value` per line (`n:5` a number, `b:1` a switch, `s:text`) |
| `local/mod-data/graphics-overhaul/skies/` | the skies you dropped on the game |
| `local/mod-data/graphics-overhaul/lamps/<District>.txt` | your own street lamp list for a district (the Lamp Editor writes it) |

## Graphics Overhaul's menus

Game Settings > Mods > Graphics Overhaul:

- Dynamic Lighting, Dynamic Shadows, Live Reflections
- Subsurface Skin (On by default): the skater's skin scatters light, as real skin does. The shadow edge on an arm or a
  face turns soft and a little red instead of a hard grey line, and thin edges lit from behind (an ear, fingers) glow.
  A cheap stand-in, not real subsurface scattering: it costs next to nothing. Off = the game's own skin shading only.
- Neon Indicators (On by default): the glowing markers in the world (the arrows over challenges, race chevrons and gates,
  the trail behind a leader you follow, the arrow at the end of a follow, the glowing grind lines, Party Play and online
  markers) become round neon tubes along the game's own shapes, white-hot in the middle, inside the
  game's own glow, with a small bloom round them (Night Lights > Light Bloom sets how much; 0 = none). They are real lights
  too: the ground, walls, your skater and people near an arrow take its colour (strongest at night, faint by day). Their
  colour is the game's (blue; a race finish stays red), or your HUD colour when HUD Colours has one. Off = the game's flat
  glowing strips.
- Sky & Fog: Sky (Retail, then each sky you dropped), Sky Lighting, Sky Rotation, Sky Brightness, Fog (Off / Light / Medium / Heavy)
  - Sky files: `.hdr`, or `.exr` saved as scanline with no compression, RLE, ZIP, ZIPS or PIZ (what most HDRI sites
    offer). Any size: a panorama over 8192 x 4096 is shrunk while it loads. A file the game cannot read shows the retail
    sky and the log says why (`HOST_SKY ... could not be read`).
- Night Lights: Street Lamps (Auto: lit when a custom sky is dark; On; Off), Lamp Brightness, Light Bloom (the halo round
  lit lamps and the neon markers' bloom)
- Lamp Editor: Lamp Editor (On / Off), Lamp Size

**Street lamp lists.** The game finds street lamps by their shape when a map loads. A list replaces them for one
district. The lists that come with the game are in `modding/data/lamps/<District>.txt` and are compiled into the exe;
your own list in `local/mod-data/graphics-overhaul/lamps/` wins over them. One light per line:

```
# a comment
x y z                 a lamp (world metres: the light just under the lamp's head, shining all round)
x y z size            the same with a size: 0.5 Small, 1 Medium, 2 Large
x y z dx dy dz        a spotlight shining along (dx, dy, dz): a 35 degree cone, about 70 m
x y z dx dy dz size
auto                  alone in the file: use the detected lamps
```

**Lamp Editor.** Turn it on, leave the pause menu, then click both sticks or press F2 to fly the debug camera.
A glowing cursor marks the surface you aim at. If the ray misses, the cursor stays six metres in front of the camera so you can place a light in the air.

| Button | Does |
| --- | --- |
| A | adds a lamp at the cursor |
| X | removes the light nearest the cursor (within 3 m), or cancels a spotlight being placed |
| Y | a spotlight in two steps: aim at the light and press Y, then aim where its beam should land and press Y again |
| LB | cycles Lamp Size for the lights you add |
| Back + X | throws this district's list away (back to the detected lamps) |

Every change is saved at once.

## For developers

- The code lives in `modding/src/builtin_mods.cpp` and `modding/include/skate3/modding/mod_manager.hpp`.
  The engine side they drive is where it always was: `assets/host_graphics`, `render/host_sky.hpp`, `assets/local_cas_graphics`,
  `assets/apt_renderer` (the HUD palette), `assets/host_settings.hpp` (the Game Settings rows).
- A mod is a class derived from `Mod`: `start()` reads its saved settings, applies them and builds its menu rows;
  `stop()` puts back what it changed; `frame()` and `file_drop()` are optional. Rows are made with `toggle_row`,
  `selector_row`, `slider_row` and `submenu_row` (the game's own widgets).
- To add a mod: write the class, add it to `entries()` with its id, config key, name, version and description, add the
  key to `playtest_config::mod_keys` and to the default `config.ini` text (`tools/deck_viewer/playtest_config.hpp`).
- To change a lamp list that ships with the game: edit `modding/data/lamps/<District>.txt` (or copy the one the Lamp
  Editor wrote) and build; `modding/cmake/embed_lamps.cmake` turns the lists into a source file in the build folder.
- The check: `skate3_mods_check` (ctest `mods_builtin`): the mods against the real front end with no window. It covers
  the defaults, every menu, the saved settings, the sky drop, the lamp lists, Enabled on / off and the launcher's word.
  `skate3_playtest_config_tests` covers the `[mods]` keys and their write-back.
- `third_party/lua-5.1.5` stays in the repository: the career story runs the retail challenge scripts with it. The mods
  no longer use it.
