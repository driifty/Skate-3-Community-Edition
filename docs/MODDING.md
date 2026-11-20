# Making mods for Skate 3 Community Edition

Mods are small folders of Lua scripts and files that players download and drop into the game. A mod can add its own screens to
Game Settings, recolour the HUD, change the lighting and sky, react to the controller, take files the player drops on the
window, and more. This guide covers everything you need to write one.

- **Mod API version:** 1
- **Language:** Lua 5.1 (the same Lua the game uses for missions)
- **Examples:** the three mods that ship with the game, in `mods/`: `hud-colours` (the simplest), `graphics-overhaul` and
  `custom-logos`. Read them alongside this guide.

## Contents

1. [Quick start](#1-quick-start)
2. [How mods are installed and run](#2-how-mods-are-installed-and-run)
3. [mod.json](#3-modjson)
4. [The Lua environment](#4-the-lua-environment)
5. [API reference](#5-api-reference)
6. [Settings rows in depth](#6-settings-rows-in-depth)
7. [Saving settings](#7-saving-settings)
8. [Files and dropped files](#8-files-and-dropped-files)
9. [Packaging and sharing](#9-packaging-and-sharing)
10. [Debugging](#10-debugging)
11. [Rules, limits and good manners](#11-rules-limits-and-good-manners)
12. [For engine developers: adding to the API](#12-for-engine-developers-adding-to-the-api)

---

## 1. Quick start

Make a folder `mods/hello-world/` next to the game (the game's working folder) with two files.

`mods/hello-world/mod.json`:

```json
{
  "id": "hello-world",
  "name": "Hello World",
  "version": "1.0.0",
  "author": "you",
  "description": "My first mod: a settings screen with one switch.",
  "api": 1,
  "main": "main.lua"
}
```

`mods/hello-world/main.lua`:

```lua
local on = game.storage.get("purple_hud", false)

local function apply()
  if on then
    game.hud.set_colours{text = 0x9B3DFF, glow = 0x9B3DFF}
  else
    game.hud.set_colours{} -- the game's own colours
  end
end
apply()

game.settings.add_screen{
  id = "hello",
  title = "Hello World",
  rows = {
    {title = "Purple HUD", type = "toggle",
     get = function() return on end,
     set = function(value) on = value; game.storage.set("purple_hud", value); apply() end},
  },
}

game.log("hello from my first mod")
```

Start the game, open the pause menu, and go to **Game Settings > Mods > Hello World**. Your mod's screen shows **Enabled**, your
**Purple HUD** row, **Version**, and "By you" at the bottom. Flip it and the HUD changes at once. The choice is remembered next time. That's a complete mod.

Note: two mods that both set the HUD colours will fight over it. Turn off **HUD Colours** in Game Settings > Mods while you try
this one.

## 2. How mods are installed and run

| Where | What |
| --- | --- |
| `mods/<id>/` | An installed mod: `mod.json`, Lua files, any assets. |
| `local/mods.txt` | Which mods the player switched off (`off <id>` lines). Every other installed mod is on. |
| `local/mod-data/<id>/` | Each mod's own writable folder: `storage.txt` (saved settings) and files the mod imports. |
| `local/mods-backup/` | The previous copy of a mod, kept when a newer zip replaces it. |

Paths are relative to the game's working folder.

**Installing.** A player either unzips a mod into `mods/` or drags the mod's `.zip` onto the game window. A dropped zip is
checked (it needs a valid `mod.json`, every path must stay inside the mod, and it can unpack to at most 512 MiB), unpacked into
`mods/<id>/` and started at once. Installing a newer zip of the same id replaces the old copy, which is moved to
`local/mods-backup/`.

**Game Settings > Mods** lists every installed mod by name; a mod that isn't running shows its state after the name, e.g.
"My Mod (Off)":

| State | Meaning |
| --- | --- |
| On | Running (no suffix). |
| Off | Switched off by the player. |
| Error | It stopped with a script error. The log says why, and the mod's screen shows a short **Problem** row. |
| Needs update | Its `mod.json` asks for a newer API than this game has. |

Selecting a mod (A) opens its own screen:

| Row | |
| --- | --- |
| **Enabled** | On / Off: switches the mod on or off immediately. |
| **Problem** | Only for a mod that isn't running because of an error. |
| *your rows* | Every row from your `game.settings.add_screen` calls, in order. Shown only while the mod runs. |
| **Version** | From `mod.json` (left out when empty). |
| By *author* | From `mod.json`: plain greyed-out text at the bottom, not a setting (left out when empty). |

Switching a mod off undoes what it changed in the game: HUD colours, lighting and sky, the debug camera, the mouse lock and Custom
Logos all go back to the game's own behaviour. Its rows disappear too, including any in Control Settings.

**When your code runs.**

1. `main.lua` runs once when the mod starts (game start, a scene change such as leaving Edit Skater, or the player switching it on).
2. After that, the game calls your functions: settings rows' `get` / `set`, and the events you subscribed to (`frame`,
   `file_drop`, `unload`).
3. Mods are started in order of their id. Each mod has its own Lua state, and mods cannot see each other's variables.

Your mod restarts from scratch on every scene change. Keep anything that must survive in `game.storage`.

## 3. mod.json

| Field | Required | Meaning |
| --- | --- | --- |
| `id` | yes | 1–64 characters: lower-case letters, digits, `-`, `_`. Must equal the folder name. Never change it after release: saved settings are keyed by it. |
| `name` | no | Shown in Game Settings > Mods (defaults to the id). |
| `version` | no | Your version string, e.g. `"1.2.0"`; shown in the log. |
| `author` | no | You. |
| `description` | no | One or two sentences. |
| `api` | no | The API version you wrote the mod for (default 1). A game with an older API lists the mod as "Needs update" and does not run it. |
| `main` | no | The script that starts the mod (default `main.lua`). |

`mod.json` is plain JSON: double quotes, no trailing commas, no comments.

## 4. The Lua environment

Mods run in a sandbox. Available:

- **Lua basics:** `pairs`, `ipairs`, `type`, `tostring`, `tonumber`, `pcall`, `error`, `assert`, `select`, `unpack`,
  `setmetatable`, `getmetatable`, `rawget`, `rawset`, `next`, `loadstring`, `coroutine.*`.
- **Libraries:** `string.*`, `table.*`, `math.*`, and `os.time()` / `os.clock()`.
- **`require "name"`:** loads `name.lua` from your mod folder (`require "ui.colours"` loads `ui/colours.lua`). Each file loads
  once.
- **`print(...)`:** the same as `game.log(...)`.
- **`game`:** the API (section 5).

Not available: `io`, `os.execute` / `os.remove` and the rest of `os`, `dofile`, `loadfile`, `package`, `module`, `setfenv` /
`getfenv`. A mod cannot read or write files outside its own folders, run programs or load native code. Players can install
mods without worrying about what they might do to their PC.

**Instruction budget.** Each call into your mod (`main.lua`, a `get` / `set`, an event) may run about 20 million Lua
instructions. That's far more than any sensible frame needs. Past that, the call is stopped as a runaway (for example an
endless loop), and the mod is switched to Error.

Lua 5.1 notes: there is no `\u{...}` string escape (write UTF-8 bytes, e.g. `"\194\176"` for °), no integer division `//`, and
no `goto`.

## 5. API reference

Every mod gets a global table `game`. Colours are `0xRRGGBB` numbers.

### game.mod, game.api_version, game.log

| | |
| --- | --- |
| `game.mod.id`, `.name`, `.version` | From your `mod.json`. |
| `game.mod.path` | Your mod's folder. |
| `game.mod.data_path` | Your writable data folder (`local/mod-data/<id>`). |
| `game.api_version` | The API version of this game (2). |
| `game.log(...)` | Writes a line to the game's log: `MOD <id>: ...`. Takes any values. |

### game.storage: saved settings

| | |
| --- | --- |
| `game.storage.get(key [, default])` | The saved value, or `default` (nil if not given). |
| `game.storage.set(key, value)` | Saves at once. Values: string, number, boolean; `nil` deletes. Keys and strings cannot contain line breaks. |

Stored in `local/mod-data/<id>/storage.txt`. See [section 7](#7-saving-settings).

### game.settings: menus

| | |
| --- | --- |
| `game.settings.add_screen{id, title, rows}` | Adds your rows to your mod's screen (Game Settings > Mods > your mod), between Enabled and Version. Several calls add their rows in order; calling again with the same `id` replaces those rows. `title` names the group in your code (the screen itself is titled with your mod's name). At most 90 rows per call. The menu shows the new rows from the next frame. |
| `game.settings.add_rows("controls", rows)` | Appends rows to Control Settings. |

Rows are described in [section 6](#6-settings-rows-in-depth).

### game.events: callbacks

`game.events.on(name, fn)` subscribes `fn` to an event. You can subscribe more than once.

| Event | Arguments | When |
| --- | --- | --- |
| `"frame"` | `dt` (seconds) | Every frame, after the controller is read. |
| `"file_drop"` | `path` (string) | The player dropped a file on the window (not a `.zip`: those install mods). Return `true` if your mod took the file; the next mod gets it otherwise. |
| `"unload"` | – | Your mod is about to stop (switched off, scene change, game exit). |

### game.input: the controller

| | |
| --- | --- |
| `game.input.pad_down(button)` | true while held. |
| `game.input.pad_pressed(button)` | true on the frame it went down. |
| `game.input.trigger("lt" or "rt")` | Analog 0..1. |

Buttons: `a b x y lb rb lt rt back start ls rs dpad_up dpad_down dpad_left dpad_right` (`ls` / `rs` = clicking the sticks).
Read input in a `"frame"` handler. The game still sees every button press too, so prefer combos the game doesn't use on its own.

### game.skater

| Call | What it does |
|---|---|
| `game.skater.require_regular_board_catch_aim(required)` | API 2. Pass `true` to require a projected deck intercept for automatic board catches in the skater's natural regular stance. Pass `false` to withdraw this mod's request. The request ends when the mod unloads, and the stock catch applies when no enabled mod requests the policy. Goofy stance, held-board mounts and hippy jumps use their stock catch paths. |

The optional Regular Board Catch mod uses this call. Its source is in `modding/drop-ins/regular-board-catch`. To distribute it, zip the folder with its `mod.json` and `main.lua`, then drop the ZIP onto an API 2 game window. Toggle it in **Game Settings > Mods > Regular Board Catch**.

### game.hud: the HUD and menu colours

`game.hud.set_colours{text = colour or nil, glow = colour or nil, glow_strength = 0..10}`

The game draws its HUD and menus in one family of blues. This swaps that blue for your colours, keeping each shade's lightness:
selected items stay lighter than unselected ones, and dark help text, greyed-out items, panels and pictures keep their colours.

| Field | Meaning |
| --- | --- |
| `text` | Item text, values, the LINE score and slider notches; bright white and cream text (trick names, titles) takes the colour outright. nil = the game's own. |
| `glow` | Glows behind highlighted items and the score, the multiplier ring, the menus' blue trim. nil = the game's own. |
| `glow_strength` | 0 (no glow) to 10 (the game's own strength; default). |

`game.hud.set_colours{}` restores the game's look. Loading screens always keep the game's colours.

### game.renderer: lighting and sky

| | |
| --- | --- |
| `game.renderer.set_lighting{dynamic_lighting, dynamic_shadows, sky_lighting, live_reflections, light_bloom, street_lamps, lamp_brightness, fog}` | Each field optional. The true / false ones are the first four; `light_bloom` is a strength 0..2 (true = 1, false = 0); `fog` is `"off"` (the default), `"light"`, `"medium"` or `"heavy"`; `street_lamps` is `"off"` (the default), `"auto"` or `"on"`; `lamp_brightness` is 0..4 (1 = the default light). |
| `game.renderer.set_sky{file, rotation, brightness}` | `file`: an `.hdr` or `.exr` panorama inside your mod (`"skies/dusk.hdr"`) or its data folder (`"data:skies/dusk.hdr"`). `rotation`: degrees about the vertical. `brightness`: −10..4 stops, 0 = automatic (Graphics Overhaul's slider runs −8..2: brighter than automatic soon blinds). Fields are optional: `set_sky{rotation = 90}` only turns the sky. |
| `game.renderer.clear_sky()` | Back to the game's own sky. |
| `game.renderer.sky_status()` | `"retail"`, `"loading"`, `"ready"`, or `"error: <why>"`. |

What the switches do:

| Switch | Off | On |
| --- | --- | --- |
| `dynamic_lighting` | The game's baked lighting. | The world is lit live by the sun and the sky. The baked lightmap only marks where buildings block the sun and how enclosed a spot is. |
| `dynamic_shadows` | No real-time shadows (skater, peds, props, board), which also saves GPU time. | The game's real-time shadows. |
| `sky_lighting` | The custom sky is only a backdrop. | It colours the scene's light, a night sky darkens the scene, and with dynamic lighting its sun sets the light and shadow direction. |
| `fog` | No fog. | A haze with distance (from 60 m), in the colour of the horizon in each direction (the custom sky just above the horizon; with the game's sky, a pale day haze), also over the sky dome near the horizon: the world's edge and the horizon line fade into the sky. Light / Medium / Heavy set how thick. |
| `light_bloom` | 0: lit lamps glow on their heads only. | Above 0 (1 = the default, up to 2): at night, a soft halo in the air around every lit lamp head and spotlight, larger with distance so far lamps keep a visible glow. |
| `live_reflections` | Glass, water and shiny surfaces reflect the game's baked daytime cube maps. | They reflect a small cube rendered around the camera (one face a frame, the world's opaque geometry), so they show the real surroundings, the current sky and lit lamps. The skater, peds and props don't appear in it. Costs a little frame time. |

With Dynamic Lighting and Dynamic Shadows enabled, a skater or prop shadow on a lightmapped surface reduces the sun's share of the light. Up to three nearby street lamps or spotlights cast soft shadows from the animated skater and board while Dynamic Shadows is on. Each shadow reduces the light from its source.

**Street lamps.** The game's world has no lights of its own (retail Skate 3 is always day), so the engine finds the street lamps when a map loads, by their shape: small downward-facing lamp heads, 3.5 to 14 m above the ground, standing free (on a pole or arm, not against a wall), with no ceiling just above (lamps under a tall canopy count), whose shape repeats at least four times in the district. Each lamp (its heads together: a four-headed lamp is one light, four heads strong) becomes a warm point light with a wide pool (about 30 m reach), and its heads glow. The 64 lamps nearest the camera are lit (and the 64 nearest heads glow); each fades in gradually over the outer 60 % of the distance to the farthest one lit, so lamps fade in as you approach instead of switching on. `street_lamps = "auto"` lights them while a custom sky is dark: fully below a quarter of daylight, fading out by half of daylight. The game's own sky counts as day. `"on"` lights them always. With `dynamic_lighting` their light adds to the live light; without it, it brightens the baked lighting. The game log prints `STREET_LAMPS <n> lamp heads, <m> lamps found` when a map loads. Detection is by shape, so a few lamps may be missed (simpler lamp models whose head is a single triangle) and a few other repeated fixtures (such as sign or traffic-light heads) may light up too. A head must stand 1.5 m clear of walls on most sides (wall lamps don't count), a single flat strip (such as a banner light bar) is not a head, and neither is the underside of a roof or canopy slab.

`skate3_surfaces_tests --survey-lamps <game-data> <District> [x0 x1 z0 z1]` lists the lamps found in a district, for checking the detector (`include/skate3/host_lamps.hpp`).

A mod can replace the detected lamps with an exact list (Graphics Overhaul's Lamp Editor does):

| | |
| --- | --- |
| `game.renderer.lamps([which])` | The lamp lights as a list of `{x, y, z}` (then spotlights as `{x, y, z, dx, dy, dz}`; either with a last `size` when it is not 1): `"active"` (default: what is lit now) or `"detected"` (what the game found). |
| `game.renderer.set_lamps(list)` | This district's lamps become `list` (`{ {x, y, z}, ... }`, world metres, each a light just under a lamp's head); lights within 2.2 m of each other at one height count as one lamp, as for detected heads. An entry with six numbers `{x, y, z, dx, dy, dz}` is a **spotlight** shining along `(dx, dy, dz)` (normalized for you): a soft-edged 35 degree cone reaching about 70 m whose light carries (it fades as 1 / (1 + (d / 25 m)^2), not as a lamp's inverse square), for floodlights and stage lights. Either kind may end with a **size** (`{x, y, z, size}`, `{x, y, z, dx, dy, dz, size}`, 0.1 .. 4, default 1): its reach x size, its strength x size squared (Graphics Overhaul's Lamp Size: Small 0.5, Medium 1, Large 2). `nil` goes back to the detected lamps. The list stays across reloads of the same district; it is dropped when another district loads, and when your mod is switched off. |
| `game.renderer.set_lamp_cursor(x, y, z [, size])` | Shows a small extra light there (an editor's cursor), at that size; no arguments hide it. |

Graphics Overhaul keeps lists in `lamps/<District>.txt` (shipped with the mod) and `data:lamps/<District>.txt` (the player's edits, used first): one `x y z` per line (or `x y z dx dy dz` for a spotlight), optionally followed by a size, `#` comments, or just `auto` for the detected lamps. Its **Lamp Editor** row (Renderer Settings, off at every start) lights every lamp; while the debug camera flies (both stick clicks, or F2), a cursor shows where the camera looks and, on the buttons the Manual Cam leaves free: A adds a lamp at the cursor; Y places a spotlight in two steps (aim at the light and press Y, then aim where the beam should land, which it follows live, and press Y again); X removes the nearest light (within 3 m) or cancels a spotlight being placed; LB cycles the size of new lights (Small / Medium / Large, also the Lamp Size row); Back + X goes back to the detected lamps. Each change is saved at once. To ship a district's list with the mod, copy the player's `local/mod-data/graphics-overhaul/lamps/<District>.txt` into the mod's `lamps/` folder.

Skies are decoded in the background, so `set_sky` returns at once. Supported files:
- `.hdr` (Radiance RGBE), any size: one over 8192 × 4096 (a 16k or 32k panorama) is averaged down while it loads;
- `.exr` scanline images, uncompressed / RLE / ZIP / ZIPS, half or float, up to 8192 × 4096. Re-save PIZ, DWA or tiled EXRs as ZIP.

A custom sky replaces the game's sky dome only: the dome keeps its retail shape and the district's sea is drawn as in retail. Where the dome dips below the horizon, it shows the colour just above the horizon.

### game.camera

| | |
| --- | --- |
| `game.camera.set_debug_enabled(bool)` | Makes the free debug camera available. F2 toggles it; the game is frozen while it flies. Sticks move and look; LT faster, RT slower; RB / LB up and down; B drops the skater there. |
| `game.camera.toggle_debug()` | Toggles it as F2 does: bind it to your own controller combo. |
| `game.camera.debug_active()` | true while the debug camera flies. |
| `game.camera.view()` | The rendered camera (the debug camera while it flies): `x, y, z, fx, fy, fz`, its position and forward direction in world metres. `nil` before a map is loaded. |

### game.world

| | |
| --- | --- |
| `game.world.district()` | The loaded map's name, e.g. `"University"`, `"DownTown"`; `""` when none is loaded. |
| `game.world.raycast(x, y, z, dx, dy, dz [, max])` | The first collision surface along a ray (direction normalized for you, `max` metres, default 100, at most 1000): `hx, hy, hz, nx, ny, nz` (the hit point and the surface normal), or `nil`. It hits what the skater collides with, not every drawn detail (a lamp head may have no collision of its own). |

### game.window

`game.window.set_mouse_lock(bool)`: while on, a click in the game confines the cursor to the window (Alt+Tab releases it).

### game.cas: Edit Skater

| | |
| --- | --- |
| `game.cas.set_custom_logos{enabled, unlimited_scaling}` | Shows the Custom Logos picker in Edit Skater's graphics (takes effect the next time Edit Skater opens). `unlimited_scaling` lifts the size limits, the same as Y in the picker. |
| `game.cas.is_open()` | true while Edit Skater is open. |
| `game.cas.import_logo(path)` | Adds a PNG, JPEG or MP4 the player dropped to Custom Logos (Edit Skater must be open). Returns true on success. |

### game.files

| | |
| --- | --- |
| `game.files.list(folder [, extensions])` | File names (sorted) in a folder of your mod (`"textures"`, `""` = the mod folder) or its data folder (`"data:skies"`). `extensions`: e.g. `{".hdr", ".exr"}`. |
| `game.files.import(path, "data:folder")` | Copies a file the player dropped into your data folder. Returns the new file name, or `nil, error`. Dropping the same file twice reuses the copy. Only paths you received in `file_drop` can be imported. |
| `game.files.read(path)` | A text file of your mod (`"lamps/University.txt"`) or its data folder (`"data:lamps/University.txt"`) as a string, or `nil, error`. Up to 4 MiB. |
| `game.files.write("data:path", text)` | Writes (replaces) a file in your data folder, creating folders as needed; true, or `nil, error`. Only the data folder can be written (the mod folder is what you shipped). Up to 4 MiB. |

## 6. Settings rows in depth

A row is a table:

| Field | For | Meaning |
| --- | --- | --- |
| `title` | all | The row's label. |
| `type` | all | `"selector"` (left / right through values; the default), `"toggle"` (On / Off), `"slider"` (a bar). |
| `get` | all | `function()` returning the current value: the selector's 1-based index, the toggle's boolean, the slider's number. |
| `set` | all | `function(value)` called with the new value when the player presses left / right. Apply it and save it here. |
| `values` | selector | A list of strings, or a function returning one (re-read every time the row is drawn or changed: good for lists of files). |
| `min`, `max`, `step` | slider | The range (default 0..10) and the left / right step (default a tenth of the range). The game draws sliders as 0–100 %. |

The rows use the game's own widgets, so they look and move like the game's settings. Selectors wrap around at both ends.

```lua
local names = {"Low", "Medium", "High"}
local quality = game.storage.get("quality", 2)

game.settings.add_screen{
  id = "example", title = "My Mod",
  rows = {
    {title = "Quality", type = "selector", values = names,
     get = function() return quality end,
     set = function(i) quality = i; game.storage.set("quality", i) end},
    {title = "Enabled", type = "toggle",
     get = function() return game.storage.get("enabled", true) end,
     set = function(on) game.storage.set("enabled", on) end},
    {title = "Volume", type = "slider", min = 0, max = 1, step = 0.1,
     get = function() return game.storage.get("volume", 0.5) end,
     set = function(v) game.storage.set("volume", v) end},
  },
}
```


### Submenus

A row `{title = "Night Lights", type = "submenu", screen = "night"}` opens another of your screens (the one added with
`game.settings.add_screen{id = "night", ...}`) as a page of its own; the menu's Back returns. Screens that a submenu row opens
are not shown on your mod's page; every other screen's rows are. Use submenus to keep a mod's page short (Graphics Overhaul's
page is three switches and three submenus).

## 7. Saving settings

`game.storage` is a small saved dictionary per mod:

```lua
local level = game.storage.get("level", 3)  -- 3 the first time
game.storage.set("level", level + 1)        -- written to disk now
game.storage.set("old_key", nil)            -- deleted
```

- Read your settings at the top of `main.lua`, apply them, and save in each row's `set`.
- Values keep their type (string / number / boolean).
- Keep keys stable between versions of your mod; if you rename one, read the old key once and copy it over.

## 8. Files and dropped files

Your mod can ship any files in its folder (skies, images) and refer to them by relative path, e.g.
`game.renderer.set_sky{file = "skies/sunrise.hdr"}`.

To let players add their own files, subscribe to `file_drop`, check the extension, and import:

```lua
game.events.on("file_drop", function(path)
  if not path:lower():match("%.hdr$") then return false end -- not ours: let other mods see it
  local name, err = game.files.import(path, "data:skies")
  if not name then game.log("could not add it: " .. tostring(err)); return true end
  game.renderer.set_sky{file = "data:skies/" .. name}
  return true
end)
```

Return `true` once your mod has dealt with the file, even if it failed, so it doesn't fall through to another mod. Return `false`
for files you don't handle.

## 9. Packaging and sharing

Zip your mod folder:

```
hello-world.zip
└── hello-world/
    ├── mod.json
    ├── main.lua
    └── ...
```

`mod.json` may also be at the top of the zip without the folder. Use normal Zip (Deflate or Store); 7-Zip's other methods and
password-protected zips are refused. Players install it by dragging the zip onto the game window, or by unzipping into `mods/`.

Before sharing:

- Bump `version` in `mod.json`.
- Test switching the mod off and on in Game Settings > Mods.
- Test a fresh install: delete `local/mod-data/<id>/` and start the game.
- Don't include game files (textures, models, audio from the game). Ship only your own work.

## 10. Debugging

- Every mod line in the log starts with `MOD <id>`: loading, your `game.log` / `print` output, errors with the file and line.
  Start the game from a console to see it.
- A script error stops your mod (Game Settings > Mods shows **Error**). Fix the file, then switch the mod off and on in Mods to
  restart it; no need to restart the game.
- Wrap risky code in `pcall` to handle errors yourself.
- `game.renderer.sky_status()` explains a sky that doesn't show up.

## 11. Rules, limits and good manners

| Limit | Value |
| --- | --- |
| Mod zip / unpacked size | 512 MiB |
| Files in a zip | 5000 |
| Imported file | 1 GiB |
| Rows per `add_screen` call | 90 |
| Instructions per call | ~20 million |
| Sky panorama | `.exr` 8192 × 4096; `.hdr` any size (averaged down to 8192 × 4096 while loading) |

- One mod per job. Several mods may set the same thing (two HUD colour mods): the last one wins, and switching one off returns
  that system to the game's own look.
- Keep `frame` handlers cheap: they run every frame.
- Don't spam the log every frame.
- Use clear row titles that fit the game's style ("Sky Brightness", not "sky_bright").

## 12. For engine developers: adding to the API

The mod system lives in `modding/` (`ModManager`, `modding/src/mod_manager.cpp`). Each `game.*` function is a Lua C function
there that calls an engine service. The services:

| Service | Code |
| --- | --- |
| Game Settings screens / rows | `assets/include/skate3/assets/host_settings.hpp`, shown by `OptionsScreen` (`assets/src/pause_submenus.cpp`) |
| HUD colours | `set_apt_hud_palette` (`assets/src/apt_renderer.cpp`, `renderer/shaders/ui.frag`) |
| Lighting / sky / debug camera / mouse lock | `assets/include/skate3/assets/host_graphics.hpp`, `renderer/include/skate3/render/host_sky.hpp`, `renderer/shaders/map.frag` |
| Custom Logos | `set_local_cas_graphics_enabled` (`assets/src/local_cas_graphics.cpp`, `assets/src/create_skater.cpp`) |
| The game loop (drops, frame, pad, host callbacks) | `tools/deck_viewer/main.cpp` (`mod_manager`) |

To add a function:

1. Add an engine service with a retail default, so the game is unchanged when no mod uses it.
2. Bind it in `mod_manager.cpp` (`set_functions(L, "<namespace>", {...})` in `Impl::load`).
3. Record what the mod touched (`LoadedMod::touched_*`) and put it back in `Impl::unload`, so switching the mod off restores
   the game.
4. Document it in this file.
5. Bump `modding::api_version` when you add or change functions. Never remove or change the meaning of an existing function within
   the same major version.
6. Add it to `tests/rendering/mods_check.cpp`.

The design notes and roadmap are in `research/modding/MOD_SYSTEM.md`.
