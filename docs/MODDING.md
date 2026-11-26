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
| HUD Colours | `hud-colours` | `hud_colours` | Customizes HUD and menu text colour, glow colour, and glow strength. Pause-menu icons and trick metric strips use the glow swatch. The blue challenge arrows and race markers in the world take the glow colour (or the text colour when only that is picked). |
| Party Play+ | `party-play-plus` | `party_play_plus` | Drifty's party mod (the recomp's "1 player party play" patch) in the game: Party Play for 1 to 4 players (1 to start with), The Legend (your own skater, with your gestures, stance and style) as every player's first skater, Easy physics, and no ready screen between turns when you play alone. |
| Regular Board Catch | `regular-board-catch` | `regular_board_catch` | Off by default. In your natural regular stance, the automatic board catch out of an off-board jump only takes a jump already headed for the deck, so a board that is merely near does not pull you off your jump. Goofy, held-board mounts and hippy jumps keep the stock catch. From Drifty's `mount-assist` branch (a Lua drop-in there). |
| Skater Trail | `skater-trail` | `skater_trail` | A glowing neon trail behind your board, like the trail behind a leader you follow. Starts off. Its colour (your HUD colour by default, or one of 16), length (2 to 20 m), thickness and whether it lights the ground are its rows. |

With a mod off, the part of the game it touches is as the original.

## Switching a mod on or off

**From the launcher.** The launchers (`.bat`) start the game with `--config <config.ini>`. That file has a `[mods]` block:

```ini
[mods]
graphics_overhaul = on
hud_colours = on
custom_logos = on
clean_replays = on
party_play_plus = on
regular_board_catch = off
skater_trail = off
```

`off` stops that mod for the next start. A key that is not in the file leaves the choice that is saved in the game. The
same from the command line, for a launcher that wants to force it: `--mod graphics-overhaul=off` (the id or the config
key; several `--mod` are fine) and `--mods off` / `--mods on` for all of them. The command line wins over the file.

**In the game.** Options > Mods lists the mods. Select one, then `Enabled`: On / Off. It takes effect at once
(switching off puts the retail look back; switching on brings the mod's saved settings back). The choice is saved in
`local/mods.txt` and written back to the launcher's `config.ini`, so the two always agree.

Every mod is on unless it was switched off, except Regular Board Catch and the Skater Trail, which are off until they are
switched on.

## Where a mod keeps its things

All under `local/` (the player's own folder, next to the profile and the caches; git ignores it):

| Path | What |
| --- | --- |
| `local/mods.txt` | the mods switched off in the game (`off <id>` lines) |
| `local/mod-data/<id>/storage.txt` | the mod's saved settings, one `key<TAB>value` per line (`n:5` a number, `b:1` a switch, `s:text`) |
| `local/mod-data/graphics-overhaul/skies/` | the skies you dropped on the game |
| `local/mod-data/graphics-overhaul/lamps/<District>.txt` | your own street lamp list for a district (the Lamp Editor writes it) |

## Graphics Overhaul's menus

Open **Options > Mods > Graphics Overhaul**. Enabled controls the whole mod. Its settings are grouped by purpose.

- **Lighting & Shadows** holds Dynamic Lighting, Dynamic Shadows, Sun Temperature, Street Lamps, Lamp Brightness, Lamp Temperature and Light Bloom.
  - Dynamic Lighting lights the scene from the active sun and sky. Turn it on to see Sun Temperature on terrain with baked lightmaps.
  - Street Lamps can be Auto, On or Off. Auto turns them on under a dark custom sky. Lamp Brightness sets their output and Lamp Temperature sets their colour, including the glow. Light Bloom controls the halos around lamps and neon markers.
  - Both temperatures go from 2000 K to 12000 K in 500 K steps and offer the original colour as Default. [Colour temperature approximation](https://tannerhelland.com/2012/09/18/convert-temperature-rgb-algorithm-code.html)
- **Sky & Fog** holds Sky, Sky Lighting, Sky Rotation, Sky Brightness and Fog.
  - Sky lists Retail and the panoramas you imported. It accepts `.hdr` and scanline `.exr` with no compression or RLE, ZIP, ZIPS or PIZ. The game shrinks panoramas over 8192 x 4096 while loading. A file it cannot read falls back to the retail sky and logs `HOST_SKY ... could not be read`.
- **Enhancements**
  - **Scene Refinements** reduce shimmer on distant foliage and help scenery keep its detail as you move across streaming boundaries. They also soften cloth shine, tame distant truck highlights, vary window reflections with viewing angle, and add subtle haze, night sky fill and ripples along translucent water. They use the existing render passes.
  - **Live Reflections** reflect nearby scenery in water and other reflective surfaces. Ripples follow spillways and waterfalls. The two closest visible water levels can show mirrored scenery, while steep and distant water use the live environment cube. Water remains visible when surrounding scenery switches to low detail.
  - **Foliage Season** recolours retail foliage with Original, Spring, Summer, Autumn or Winter palettes. Winter gives foliage a muted colour. The same trees and leaf animation carry through each season.
  - **Subsurface Skin** softens the transitions from light to shadow on skin. Thin edges such as ears and fingers pick up a reddish tint from backlighting.
  - **Neon Indicators** give challenge arrows, race markers and other location guides a tube glow. Nearby surfaces and characters catch their colour. The indicators follow the HUD glow colour where applicable. Light Bloom sets the halo strength.
- **Editing Tools** holds Lamp Editor and Glow Painter. Lamp Editor works with placed lights. Glow Painter adds emission to textures.
- **Presets** starts with **Save New Preset**. Give the current look a name to add it to the saved list. Choose a saved name and press A on **Load Preset** to restore it. Presets store the sky, lighting, shadows, fog, bloom, foliage and enhancement settings. Saved fixtures and painted glow stay in the district. Presets that use an imported sky need that sky to stay in the profile.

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

**Lamp Editor.** Turn it on in Options > Mods > Graphics Overhaul > Editing Tools to enter freecam. The editor lights the scene during the session and restores Street Lamps when you leave.

| Controller | Keyboard or mouse | Action |
| --- | --- | --- |
| Sticks | WASD and IJKL | Fly and aim the camera |
| D-pad up/down, RT | Space/Ctrl, Shift | Raise/lower and boost the camera |
| A | Enter or click Place light | Place the active fixture at the crosshair |
| RB | Tab or click Fixtures | Open the fixture library |
| Hold LB, then tap A to paste | Hold F and tap Enter, or click Hold to copy and then Paste | Paste copies of a light at the crosshair |
| X | G or drag the light in the scene | Move the selected light |
| Y | Y or click Edit light | Inspect the light at the crosshair |
| Y, then Aim | Click Aim in the inspector | Aim a spotlight, flood, softbox, or tube |
| Click the right stick | Delete or click Delete nearest | Delete the light closest to the free camera |
| B | Esc or click Back/Cancel | Cancel the edit, close the panel, or leave the editor |

Fly and aim with the regular freecam controls while placing, moving, duplicating, or aiming a light. Press A or Enter to accept the crosshair target. A surface placement sits just above the surface. With clear space ahead, the light sits six metres in front of the camera. A new beam faces out from the surface. To redirect an existing beam, use Aim, point at the subject, and press A or Enter. Hold LB while looking at a light, or with a light already selected. Each tap of A places another copy at the crosshair while you fly around. Releasing LB ends the paste session. With the mouse, click Hold to copy to start, then click Paste or drag and release for each copy. Use B, Esc, or Done to finish. Placed copies keep the source's colour, intensity, size, reach and direction.

The library offers five fixtures. Point lights spread evenly. Spotlights give a circular beam. Floodlights wash a wider horizontal area. Softboxes illuminate from the front with broad, soft falloff. Tubes light from along a line, and Size changes its length. Softbox and Tube are fill lights. Their renderer approximation skips hard character shadows. Spot and Flood have an adjustable Spread. Each fixture has separate Reach, Size and Intensity controls.

Click or drag on the colour wheel, use a swatch, or adjust the Hue, Saturation and Brightness sliders. On controller, use up/down to select a slider and left/right for small changes, or hold the right stick horizontally for continuous adjustment. Apply to keep the preview, Cancel to restore the previous colour, or Use Kelvin to use the global Lamp Temperature again.

Each placement and paste saves immediately to the playtest profile's district file. Deletions and accepted edits save immediately too. If the main file is locked, the editor writes a recovery copy beside it and retries the main save. A saved light can have a trailing style suffix: `| hue saturation value intensity cone [form range]`. The original numeric coordinates and directions still load. Hue, saturation and value are fractions from 0 to 1 (`-1` hue inherits Lamp Temperature), cone is a half-angle in degrees, and range is the reach in metres. Form values are 0 for radial or circular spot, 1 for flood, 2 for softbox, and 3 for tube. Zero range preserves the original size-based reach.

### Glow Painter

In the district, open Options > Mods > Graphics Overhaul > Editing Tools and turn on Glow Painter. The game opens freecam. Click a world texture to select it, then hold the left mouse button and paint directly on the surface. Brush radius starts at four mask texels and goes down to one for thin strokes. Glow sets the strength. Use Pick texture to switch targets, Erase to remove paint, and Undo to reverse the last stroke. Done or Esc closes the painter.

Click **Colour** to choose a swatch or drag Hue, Saturation and Brightness for a custom colour. The preview shows the colour of your next stroke. You can paint different colours on one texture. The brush paints a bright core and a halo that spreads around the visible stroke, including when the game's regular bloom is off. The upper end of the Glow slider gives a stronger halo.

Materials that share the same texture within the district share the paint. Finishing a stroke saves it locally to `local/mod-data/graphics-overhaul/glow-paint/<District>.s3glow`. The paint persists after closing the editor or travelling away and back. Original intensity-only saves open as light blue and keep their saved brush shapes. Use the Lamp Editor for separate light cast onto nearby walls or the skater.

All Mart uses sharpened, upscaled copies of its storefront atlases, shop neon and mall banners. Their colored lettering and graphics glow automatically when the district loads. Large filled panels emit less bloom so their graphics stay readable. The sign faces also cast short-range colored light onto nearby surfaces and skaters. Hand-painted strokes can still override the automatic glow where they overlap.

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
