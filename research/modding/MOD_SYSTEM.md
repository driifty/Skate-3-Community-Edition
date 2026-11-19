# Mod system (Community Edition, local design)

The modders' guide (API reference, examples, packaging) is `docs/MODDING.md`; this file is the design and its status.

Status (2026-11-19): implemented. `modding/` (ModManager), `assets/include/skate3/assets/host_settings.hpp` (Game Settings registry),
the three bundled mods in `mods/`, checks `skate3_mods_check` / `skate3_host_graphics_check` / `skate3_hud_colour_check`.

Goal: players download a mod and install it by dropping it in. A mod is a folder (or a `.zip` of one) with a manifest, Lua 5.1
scripts and assets. The game exposes its systems to mods through a versioned Lua API. Mods never run native code.

## Layout

```
mods/
  hud-colours/
    mod.json        manifest
    main.lua        entry script (manifest "main")
    ...             any other .lua files (loaded with require) and assets
private/mods.txt    which installed mods are switched off (one id per line); everything else is on
private/mod-data/<id>/   each mod's own writable folder (storage.txt, imported files)
```

`mods/` and `private/` are relative to the game's working directory (the drop-in sandbox for the local build).

### mod.json

```json
{
  "id": "hud-colours",
  "name": "HUD Colours",
  "version": "1.0.0",
  "author": "...",
  "description": "Recolour the HUD and menus.",
  "api": 1,
  "main": "main.lua"
}
```

`id`: lower case, digits, `-` and `_`; it must match the folder name. `api`: the API version the mod was written for; a mod asking for
a newer API than the game has is listed but not loaded.

## Installing

- Unzip into `mods/`, or
- drag the mod's `.zip` onto the game window: it is checked (manifest, safe paths, size limits), extracted into `mods/<id>/` and
  loaded at once. A zip whose id is already installed replaces it (the old copy is kept in `private/mods-backup/`).
- Game Settings > Mods lists every installed mod; selecting one opens its screen (Enabled On / Off, the
  mod's own rows, Version, and "By <author>" as a greyed-out label row). Switching one off unloads it at once (its menus, hooks and effects are removed); switching it on loads it.
  The registry (`host_settings.hpp`) is rebuilt only between frames (ModManager::Impl::register_mods_screen), never from inside a
  row callback.

## Sandbox

Each mod has its own Lua state with `base` (without `dofile`, `loadfile`, `module`, `setfenv`, `getfenv`), `string`, `table`,
`math`, `coroutine` and `os.time` / `os.clock`. There is no `io`, no `os.execute`, no `package.loadlib`. `require "x"` loads `mods/<id>/x.lua` only.
Every call into a mod runs under an instruction budget (a runaway script is stopped and the mod switched off with an error in
the log). File access goes through `game.files`, limited to the mod's folder (read) and its `private/mod-data/<id>` (read / write).

## Lua API, version 1

Every mod gets a global `game`.

| Call | What it does |
| --- | --- |
| `game.mod` | `{id, name, version, path, data_path}` |
| `game.log(...)` | Prints to the game log, prefixed with the mod id |
| `game.storage.get(key[, default])`, `game.storage.set(key, value)` | Per-mod saved values (string / number / boolean) in `private/mod-data/<id>/storage.txt` |
| `game.files.list(folder[, {extensions}])` | Files in the mod's folder or its data folder (`"data:skies"`) |
| `game.files.import(path, "data:folder")` | Copies a dropped file into the mod's data folder; returns the new name or nil, error |
| `game.events.on(name, fn)` | `"frame"` (dt seconds), `"file_drop"` (path; return true when the mod took it), `"unload"` |
| `game.input.pad_down(button)`, `game.input.pad_pressed(button)`, `game.input.trigger("lt"/"rt")` | Controller state this frame: `a b x y lb rb lt rt back start ls rs dpad_up dpad_down dpad_left dpad_right`; triggers 0..1 |
| `game.settings.add_screen{...}` | Rows on the mod's own screen under Game Settings > Mods > <mod> (after Enabled / Version / Author), see docs/MODDING.md |
| `game.settings.add_rows("controls", {...})` | Rows appended to Control Settings |
| `game.hud.set_colours{text = 0xRRGGBB or nil, glow = 0xRRGGBB or nil, glow_strength = 0..10}` | The HUD / menu recolour (nil = retail colours) |
| `game.renderer.set_lighting{dynamic_lighting, dynamic_shadows, sky_lighting}` | Lighting switches |
| `game.renderer.set_sky{file = path or nil, rotation = degrees, brightness = -5..5}` | A custom HDRI sky (`.hdr` / `.exr`), decoded on a worker |
| `game.renderer.clear_sky()` | Back to the game's sky |
| `game.renderer.sky_status()` | `"retail"`, `"loading"`, `"ready"` or `"error: ..."` |
| `game.camera.set_debug_enabled(bool)`, `game.camera.toggle_debug()` | The free debug camera |
| `game.cas.set_custom_logos{enabled, folder, unlimited_scaling}` | The Custom Logos picker in Edit Skater |
| `game.cas.is_open()`, `game.cas.import_logo(path)` | Edit Skater state; import a PNG / JPEG / MP4 into the Custom Logos folder |
| `game.window.set_mouse_lock(bool)` | Click-to-lock mouse |

### Settings rows

```lua
game.settings.add_screen{
  id = "hud", title = "HUD Settings",
  rows = {
    {title = "HUD Text Colour", type = "selector", values = {"Retail", "White", "Red"},
     get = function() return index end, set = function(i) ... end},          -- 1-based index into values
    {title = "HUD Glow Strength", type = "slider", min = 0, max = 10,
     get = function() return n end, set = function(n) ... end},
    {title = "Dynamic Shadows", type = "toggle", get = function() return on end, set = function(on) ... end},
    {title = "Sky", type = "selector", values = function() return list end, get = ..., set = ...},  -- values may be a function
  }}
```

Rows use the game's own widgets (`selector`, `slider`), so they look and move like the retail rows.

## The first three mods

| Mod | Uses |
| --- | --- |
| `hud-colours` | settings screen, storage, `hud.set_colours` |
| `graphics-overhaul` | settings screen + Control row, storage, `renderer.*`, `files.*` (skies), `events` (file_drop, frame), `input`, `camera` |
| `custom-logos` | `cas.*`, `events.file_drop`, `window.set_mouse_lock` |

The engine keeps the native work (the recolour shader, the sky decode and renderer, the Edit Skater picker); the mods decide what
is on and what the player sees in the menus. With no mods installed the game is retail.

## Roadmap (later API versions)

Physics / trick tuning values, missions and challenges, living world density, audio mixes, camera profiles, new Edit Skater
items, HUD widgets. Each is added as a new namespace with the API version bumped; old mods keep working.
