# The mods (Community Edition): design and status

The players' and developers' guide is `docs/MODDING.md`; this file is the design, its history and its status.

Status (2026-11-23): the mods are built into the game. `modding/` holds the three mods and their manager as C++
(`modding/src/builtin_mods.cpp`), with no script loader and no `mods/` folder. Checks: `skate3_mods_check` (ctest
`mods_builtin`), `skate3_playtest_config_tests`, and the older `skate3_host_graphics_check` / `skate3_hud_colour_check`.

## History

- 2026-11-19 (the fork, bd99b53): a Lua mod system. A mod was a folder under `mods/` with a `mod.json` manifest and Lua 5.1
  scripts; `ModManager` ran each one in its own sandboxed Lua state with a `game` API (settings rows, storage, files,
  events, input, hud, renderer, camera, world, window, cas), installed mod `.zip` files dropped on the window and added
  Game Settings > Mods. Three mods shipped that way: `hud-colours`, `graphics-overhaul`, `custom-logos`. The engine work
  (the recolour, the sky decode and renderer, the lamps, the Edit Skater picker) was C++ from the start; the scripts
  decided what was on and what the menus showed.
- 2026-11-23: the user: "get rid of driftys lua system rework the mods directly into the codebase and have the[m] still
  togglable in the launc[h]er". The three scripts were transcribed to C++ one to one, the loader and `mods/` removed.
  Found on the way: after the merge of upstream main the Lua loader no longer compiled, because upstream builds Lua 5.1
  with float numbers for the retail challenge chunks; a mod's numbers would have been 24-bit floats (colours still exact,
  nothing else relied on more).

## What was kept, exactly

So that a player's settings and habits carry over:

- the ids (`custom-logos`, `graphics-overhaul`, `hud-colours`), names, versions (1.0.0, 1.9.2, 1.0.0; Graphics Overhaul is
  1.10.0 since Subsurface Skin, research/modding/SUBSURFACE_SKIN.md, 1.11.0 since Neon Indicators,
  research/modding/NEON_INDICATORS.md, 1.11.1 since the debug-camera toggle moved to D-pad Left + right stick click,
  research/modding/STREET_LAMPS.md, 1.12.0 since Water Shader (research/WATER.md 7c) and Debug Camera left the mod, 1.13.0 since Weather, research/modding/WEATHER.md), author
  line and descriptions;
- Game Settings > Mods and each mod's page (Enabled, its rows, Version, "By ..."), the sub-pages (Sky & Fog, Night Lights,
  Lamp Editor) and the two Control Settings rows (Mouse Lock, Debug Camera), with the same titles, values and order. Since
  2026-12-03 Debug Camera is the game's own row (main.cpp, ModManager::set_control_rows: listed first, with every mod off too;
  config.ini `debug_camera`), not the Graphics Overhaul's; an On the mod had saved (its `debug_camera` key) is handed over once
  (assets::carry_debug_camera_setting) and the key removed;
- the saved files and their format: `local/mods.txt` (`off <id>`), `local/mod-data/<id>/storage.txt` with the same keys
  (`text`, `glow`, `glow_strength`; `mouse_lock`; `dynamic_lighting`, `dynamic_shadows`, `sky`, `sky_lighting`,
  `sky_rotation`, `sky_brightness`, `debug_camera`, `street_lamps`, `lamp_brightness`, `live_reflections`, `lamp_size`,
  `fog`, `bloom_level`; added since: `subsurface_skin`), `skies/` and `lamps/` under `local/mod-data/graphics-overhaul/`;
- the defaults (HUD retail; Graphics Overhaul: lighting off, shadows on, reflections on, lamps Auto, fog Light, bloom 5;
  added since: Subsurface Skin on);
- the log lines (`MOD <id> <version> loaded`, `MOD <id>: ...`, `MOD <id> switched on / off`);
- the Lamp Editor's buttons and the lamp list format, and the three lists that shipped (now `modding/data/lamps/`,
  compiled into the exe by `modding/cmake/embed_lamps.cmake`).

## What changed

- No `mods/` folder, no `mod.json`, no zip install, no sandbox, no API version: there are no third-party mods any more.
  (2026-12-08: code mods are back in one form, plugin mods: a DLL in a signed `.sce`, listed on the Mods page only while its pack is
  installed, through a small C ABI; research/modding/PLUGINS.md. The first one is First Person Bhop.)
- A mod's on / off choice can also come from the launcher: `config.ini` `[mods]` `graphics_overhaul` / `hud_colours` /
  `custom_logos`, or `--mod <id>=on|off` / `--mods on|off`. Order of say: a switch made in the game this launch, then the
  command line, then `config.ini`, then `local/mods.txt`. The in-game switch writes its key back to the launcher's
  `config.ini` (`playtest_config::save_mod`).
- A mod that is off at start resets what it owns in the engine (so nothing is left from a scene where it was on).
- Fixed in passing: stopping a mod used its id after the mod (and the id string) was destroyed.
- Differences in edge cases, on purpose: a saved value of the wrong type falls back to the default (the script would
  have used it as it was); an unknown `fog` / `street_lamps` word keeps the current mode instead of stopping the mod; a
  spotlight line with no direction is skipped instead of stopping the mod.

## Layout

```
modding/
  include/skate3/modding/mod_manager.hpp   ModInfo, ModHost, ModPad, ModManager, builtin_mods(), mod_id()
  src/builtin_mods.cpp                     Storage, Mod, HudColours, CustomLogos, GraphicsOverhaul, ModManager::Impl
  src/lamp_lists.hpp                       the compiled-in lamp lists' table
  cmake/embed_lamps.cmake                  data/lamps/*.txt -> <build>/modding/generated/lamp_lists.cpp
  data/lamps/<District>.txt                DownTown, Industrial, University
```

`ModManager` is made once per scene by `tools/deck_viewer/main.cpp` (as before): `set_host`, the launcher's choices,
`on_choice`, `load_all`; then `frame()` each frame and `file_drop()` for dropped files. The Game Settings registry
(`assets/host_settings.hpp`) is rebuilt only between frames, never from inside a row's callback.

Mods added since as built-in C++: Party Play+, Regular Board Catch, Skater Trail (research/modding/NEON_INDICATORS.md) and
Media Controls (2026-11-26, research/modding/MEDIA_CONTROLS.md: the game's music controls drive Windows' media session;
`src/windows_media.cpp` is its WinRT worker).

## Ideas that were on the Lua roadmap

Physics / trick tuning values, missions and challenges, living world density, audio mixes, camera profiles, new Edit
Skater items, HUD widgets. As built-in mods these are ordinary features with a switch.
