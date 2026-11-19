-- Graphics Overhaul: dynamic lighting, dynamic shadows, custom HDRI skies and a debug camera.
--
--  * Game Settings > Mods > Graphics Overhaul: Dynamic Lighting, Dynamic Shadows, Live Reflections, and three submenus:
--      Sky & Fog     Sky, Sky Lighting, Sky Rotation, Sky Brightness, Fog
--      Night Lights  Street Lamps (Auto: lit when a custom sky is dark; On; Off), Lamp Brightness, Light Bloom
--      Lamp Editor   Lamp Editor, Lamp Size
--  * Street lamp lists per district (lamps/<District>.txt here, data:lamps/<District>.txt for the player's edits): see below.
--  * Control Settings > Debug Camera: when On, clicking both sticks together (or F2) flies the free camera (TU3's Manual Cam).
--  * Drop an .hdr or .exr panorama on the game window: it is copied into this mod's data folder and shown at once.
-- See docs/MODDING.md for the API.

local S = game.storage

-- The player's choices (this mod's storage). Defaults are the game's own look.
local cfg = {
  lighting     = S.get("dynamic_lighting", false),
  shadows      = S.get("dynamic_shadows", true),
  sky          = S.get("sky", ""),            -- a file in data:skies, "" = the game's sky
  sky_lighting = S.get("sky_lighting", true),
  rotation     = S.get("sky_rotation", 0),    -- degrees
  brightness   = S.get("sky_brightness", 0),  -- -8..2 stops, 0 = automatic
  debug_camera = S.get("debug_camera", false),
  lamps        = S.get("street_lamps", "auto"), -- "auto", "on" or "off"
  reflections  = S.get("live_reflections", true), -- glass and water reflect the real surroundings
  lamp_level   = S.get("lamp_brightness", 5),   -- 0..10, 5 = the default light (0 = dark lamps that still glow)
  lamp_editor  = false,                         -- not saved: off at every start
  lamp_size    = S.get("lamp_size", 2),         -- the Lamp Editor's size for new lights: 1 Small, 2 Medium, 3 Large
  fog          = S.get("fog", "light"),         -- "off", "light", "medium" or "heavy"
  bloom        = S.get("bloom_level", 5),       -- the halo around lit lamps at night: 0 (off) .. 10, 5 = the default
}
local lamp_sizes, lamp_size_names = {0.5, 1, 2}, {"Small", "Medium", "Large"}

local function save()
  S.set("dynamic_lighting", cfg.lighting); S.set("dynamic_shadows", cfg.shadows); S.set("sky", cfg.sky)
  S.set("sky_lighting", cfg.sky_lighting); S.set("sky_rotation", cfg.rotation); S.set("sky_brightness", cfg.brightness)
  S.set("debug_camera", cfg.debug_camera)
  S.set("street_lamps", cfg.lamps); S.set("lamp_brightness", cfg.lamp_level); S.set("live_reflections", cfg.reflections)
  S.set("lamp_size", cfg.lamp_size)
  S.set("fog", cfg.fog); S.set("bloom_level", cfg.bloom)
end

-- The installed skies: files in this mod's data folder (data:skies).
local function sky_files()
  return game.files.list("data:skies", {".hdr", ".exr"})
end
-- What the Sky row shows for a file: its name without the extension, underscores as spaces, shortened.
local function label(file)
  local name = file:gsub("%.[^.]+$", ""):gsub("_", " ")
  if #name > 18 then name = name:sub(1, 16) .. "..." end
  return name
end

local function apply()
  game.renderer.set_lighting{dynamic_lighting = cfg.lighting, dynamic_shadows = cfg.shadows, sky_lighting = cfg.sky_lighting,
                             street_lamps = cfg.lamp_editor and "on" or cfg.lamps, lamp_brightness = cfg.lamp_level / 5,
                             live_reflections = cfg.reflections, fog = cfg.fog, light_bloom = cfg.bloom / 5}
  if cfg.sky ~= "" then
    game.renderer.set_sky{file = "data:skies/" .. cfg.sky, rotation = cfg.rotation, brightness = cfg.brightness}
  else
    game.renderer.clear_sky()
    game.renderer.set_sky{rotation = cfg.rotation, brightness = cfg.brightness}
  end
  game.camera.set_debug_enabled(cfg.debug_camera)
end
apply()

-- Sky row: "Retail" then each installed sky.
local function sky_values()
  local values = {"Retail"}
  for _, file in ipairs(sky_files()) do values[#values + 1] = label(file) end
  return values
end
local function sky_index()
  for i, file in ipairs(sky_files()) do if file == cfg.sky then return i + 1 end end
  return 1
end
local lamp_modes, lamp_names = {"auto", "on", "off"}, {"Auto", "On", "Off"}
local fog_modes, fog_names = {"off", "light", "medium", "heavy"}, {"Off", "Light", "Medium", "Heavy"}
local rotations = {}
for i = 0, 23 do rotations[i + 1] = (i * 15) .. "\194\176" end -- "0°", "15°", ... (the degree sign as UTF-8 bytes: Lua 5.1)

local function toggle(key, title)
  return {title = title, type = "toggle",
          get = function() return cfg[key] end,
          set = function(on) cfg[key] = on; save(); apply() end}
end

-- A selector over a list of mode names stored as strings (cfg[key] is one of `modes`).
local function mode_row(title, key, modes, names)
  return {title = title, type = "selector", values = names,
          get = function() for i, m in ipairs(modes) do if m == cfg[key] then return i end end return 1 end,
          set = function(i) cfg[key] = modes[i]; save(); apply() end}
end

-- The mod's page: the main switches, then a submenu per group (each submenu is a screen of its own, opened by its row).
game.settings.add_screen{
  id = "renderer",
  title = "Renderer Settings",
  rows = {
    toggle("lighting", "Dynamic Lighting"),
    toggle("shadows", "Dynamic Shadows"),
    toggle("reflections", "Live Reflections"),
    {title = "Sky & Fog", type = "submenu", screen = "sky"},
    {title = "Night Lights", type = "submenu", screen = "night"},
    {title = "Lamp Editor", type = "submenu", screen = "editor"},
  },
}
game.settings.add_screen{
  id = "sky",
  title = "Sky & Fog",
  rows = {
    {title = "Sky", type = "selector", values = sky_values,
     get = sky_index,
     set = function(i)
       local files = sky_files()
       cfg.sky = files[i - 1] or ""
       save(); apply()
     end},
    toggle("sky_lighting", "Sky Lighting"),
    {title = "Sky Rotation", type = "selector", values = rotations,
     get = function() return math.floor(cfg.rotation / 15) % 24 + 1 end,
     set = function(i) cfg.rotation = (i - 1) * 15; save(); apply() end},
    {title = "Sky Brightness", type = "slider", min = -8, max = 2, step = 1, -- 0 (automatic) at 80 %: above it was blinding
     get = function() return cfg.brightness end,
     set = function(n) cfg.brightness = n; save(); apply() end},
    mode_row("Fog", "fog", fog_modes, fog_names),
  },
}
game.settings.add_screen{
  id = "night",
  title = "Night Lights",
  rows = {
    mode_row("Street Lamps", "lamps", lamp_modes, lamp_names),
    {title = "Lamp Brightness", type = "slider", min = 0, max = 10, step = 1,
     get = function() return cfg.lamp_level end,
     set = function(n) cfg.lamp_level = n; save(); apply() end},
    {title = "Light Bloom", type = "slider", min = 0, max = 10, step = 1,
     get = function() return cfg.bloom end,
     set = function(n) cfg.bloom = n; save(); apply() end},
  },
}
game.settings.add_screen{
  id = "editor",
  title = "Lamp Editor",
  rows = {
    toggle("lamp_editor", "Lamp Editor"),
    {title = "Lamp Size", type = "selector", values = lamp_size_names,
     get = function() return cfg.lamp_size end,
     set = function(i) cfg.lamp_size = i; save() end},
  },
}

game.settings.add_rows("controls", {toggle("debug_camera", "Debug Camera")})

-- Drop an .hdr / .exr on the game window: keep a copy in data:skies and show it.
game.events.on("file_drop", function(path)
  local ext = path:lower():match("%.(%w+)$")
  if ext ~= "hdr" and ext ~= "exr" then return false end
  local name, err = game.files.import(path, "data:skies")
  if not name then game.log("could not add the sky: " .. tostring(err)); return true end
  cfg.sky = name
  save(); apply()
  game.log("sky " .. name .. " added and shown")
  return true
end)

-- Both stick clicks (pressed together) toggle the debug camera while it is enabled (the D-pad is the Manual Cam's height / zoom).
game.events.on("frame", function()
  if not cfg.debug_camera then return end
  local combo = game.input.pad_down("ls") and game.input.pad_down("rs")
  local fresh = game.input.pad_pressed("ls") or game.input.pad_pressed("rs")
  if combo and fresh then game.camera.toggle_debug() end
end)

-- ---- Street lamp lists and the Lamp Editor -------------------------------------------------------------------------------
-- The game finds street lamps by shape when a map loads (game.renderer.lamps("detected")); a list per district replaces them:
--   data:lamps/<District>.txt  the player's own (written by the editor), else
--   lamps/<District>.txt       one shipped with this mod.
-- A list is one light per line: "x y z" a lamp (world metres, the light just under the lamp's head, shining all round), or
-- "x y z dx dy dz" a spotlight shining along (dx, dy, dz) (a 35 degree cone, about 70 m; floodlights, stage lights); either may end
-- with a size (0.5 Small, 1 Medium (the default), 2 Large: the reach x size, the strength x size^2); "#" starts a comment; a file whose only content is "auto" means "use the detected lamps" (so a player can go back from a shipped list).
-- Lamp Editor (Renderer Settings): lamps are lit and, while the debug camera flies (both stick clicks), a small glowing cursor
-- shows where the camera looks. The editor's buttons work only then, on the buttons the Manual Cam leaves free (it uses the
-- sticks, the D-pad for height / zoom, RT for speed and B to drop the skater):
--   A                   adds a lamp at the cursor
--   X                   removes the light nearest the cursor (within 3 m), or cancels a spotlight being placed
--   Y                   a spotlight in two steps: aim at the light and press Y (it is fixed there), then aim where its beam
--                       should land (the beam follows the cursor) and press Y again
--   LB                  cycles Lamp Size (Small / Medium / Large) for the lights you add (also a row in Renderer Settings)
--   Back + X            throws this district's list away (back to the detected lamps)
-- Every change is saved at once to data:lamps/<District>.txt.
local district = nil  -- the map the lamps below belong to
local lamps = nil     -- this district's list ({x, y, z} each), nil = the detected lamps
local cursor = nil    -- where the camera looks (the editor's cursor), nil = nothing hit
local spot_from = nil -- a spotlight being placed: its position (the first Y), its direction follows the cursor until the second Y

local function parse_lamps(text)
  local list, auto = {}, false
  for line in (text .. "\n"):gmatch("([^\n]*)\n") do
    line = line:gsub("#.*$", ""):gsub("^%s+", ""):gsub("%s+$", "")
    if line == "auto" then auto = true
    elseif line ~= "" then
      local n = {}
      for v in line:gmatch("%S+") do n[#n + 1] = tonumber(v) end
      if #n == 3 or #n == 4 or #n == 6 or #n == 7 then list[#list + 1] = n end
    end
  end
  if auto then return nil end
  return list
end
local function load_lamps(d)
  local text = game.files.read("data:lamps/" .. d .. ".txt") or game.files.read("lamps/" .. d .. ".txt")
  lamps = text and parse_lamps(text) or nil
  game.renderer.set_lamps(lamps)
  if lamps then game.log("street lamps for " .. d .. ": " .. #lamps .. " from the lamp list") end
end
local function save_lamps()
  if lamps then
    local out = {"# Street lamp lights for " .. district .. " (Graphics Overhaul Lamp Editor): x y z per line"}
    for _, p in ipairs(lamps) do
      local line
      if #p >= 6 then line = string.format("%.2f %.2f %.2f %.3f %.3f %.3f", p[1], p[2], p[3], p[4], p[5], p[6])
      else line = string.format("%.2f %.2f %.2f", p[1], p[2], p[3]) end
      local size = (#p == 4 and p[4]) or (#p == 7 and p[7]) or 1
      if size ~= 1 then line = line .. " " .. size end
      out[#out + 1] = line
    end
    game.files.write("data:lamps/" .. district .. ".txt", table.concat(out, "\n") .. "\n")
  else
    game.files.write("data:lamps/" .. district .. ".txt", "auto\n")
  end
  game.renderer.set_lamps(lamps)
end

local function nearest(list, p, within)
  local best, best_d = nil, within * within
  for i, q in ipairs(list) do
    local dx, dy, dz = q[1] - p[1], q[2] - p[2], q[3] - p[3]
    local d2 = dx * dx + dy * dy + dz * dz
    if d2 < best_d then best, best_d = i, d2 end
  end
  return best
end
local function spot_entry(from, to, size)
  local dx, dy, dz = to[1] - from[1], to[2] - from[2], to[3] - from[3]
  if dx * dx + dy * dy + dz * dz < 0.01 then return nil end
  local e = {from[1], from[2], from[3], dx, dy, dz}
  if size ~= 1 then e[7] = size end
  return e
end

local function editor_frame()
  if not game.camera.debug_active() then -- the editor works in the debug camera only (its buttons are skate moves otherwise)
    if cursor or spot_from then cursor, spot_from = nil, nil; game.renderer.set_lamp_cursor(); game.renderer.set_lamps(lamps) end
    return
  end
  local x, y, z, fx, fy, fz = game.camera.view()
  cursor = nil
  if x then
    local hx, hy, hz = game.world.raycast(x, y, z, fx, fy, fz, 150)
    if hx then cursor = {hx - fx * 0.25, hy - fy * 0.25, hz - fz * 0.25} end -- just in front of the surface hit
  end
  local size = lamp_sizes[cfg.lamp_size] or 1
  if cursor then game.renderer.set_lamp_cursor(cursor[1], cursor[2], cursor[3], size) else game.renderer.set_lamp_cursor() end
  local I = game.input
  local function start() if not lamps then lamps = game.renderer.lamps("active") end end -- the first edit starts from what is lit
  if spot_from and cursor then -- the spotlight being placed: shown aimed at the cursor
    local preview = {}
    for i, p in ipairs(lamps or game.renderer.lamps("active")) do preview[i] = p end
    preview[#preview + 1] = spot_entry(spot_from, cursor, size)
    game.renderer.set_lamps(preview)
  end
  if I.pad_down("back") and I.pad_pressed("x") then
    lamps, spot_from = nil, nil
    save_lamps()
    game.log("lamp list for " .. district .. " cleared: the detected lamps are back")
  elseif I.pad_pressed("y") and cursor then
    if not spot_from then
      spot_from = cursor
      game.log("spotlight fixed here: aim where its beam should land and press Y again")
    else
      local e = spot_entry(spot_from, cursor, size)
      if e then
        start()
        lamps[#lamps + 1] = e
        spot_from = nil
        save_lamps()
        game.log(string.format("spotlight added (%d lights in %s)", #lamps, district))
      end
    end
  elseif I.pad_pressed("x") then
    if spot_from then
      spot_from = nil
      game.renderer.set_lamps(lamps)
      game.log("spotlight cancelled")
    elseif cursor then
      start()
      local i = nearest(lamps, cursor, 3)
      if i then table.remove(lamps, i); save_lamps(); game.log("light removed (" .. #lamps .. " left in " .. district .. ")") end
    end
  elseif I.pad_pressed("a") and cursor then
    start()
    local lamp = {cursor[1], cursor[2], cursor[3]}
    if size ~= 1 then lamp[4] = size end
    lamps[#lamps + 1] = lamp
    save_lamps()
    game.log(string.format("lamp added at %.1f %.1f %.1f (%d in %s)", cursor[1], cursor[2], cursor[3], #lamps, district))
  elseif I.pad_pressed("lb") then
    cfg.lamp_size = cfg.lamp_size % 3 + 1
    save()
    game.log("lamp size: " .. lamp_size_names[cfg.lamp_size])
  end
end

local editor_was_on = false
local check_clock = 0
game.events.on("frame", function(dt)
  local d = game.world.district()
  if d ~= district then
    district = d
    if d ~= "" then load_lamps(d) else lamps = nil end
  end
  -- About once a second: the list really is the one in use (a map reload must never bring the detected lamps back over it).
  check_clock = check_clock + (dt or 0)
  if check_clock > 1 and lamps and not spot_from then
    check_clock = 0
    if #game.renderer.lamps("active") ~= #lamps then game.renderer.set_lamps(lamps) end
  end
  if cfg.lamp_editor and district ~= "" then
    editor_frame()
    editor_was_on = true
  elseif editor_was_on then
    game.renderer.set_lamp_cursor()
    if spot_from then spot_from = nil; game.renderer.set_lamps(lamps) end
    editor_was_on = false
  end
end)
