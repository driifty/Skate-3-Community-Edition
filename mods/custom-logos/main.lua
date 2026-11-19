-- Custom Logos: your own graphics in Edit Skater.
--
--  * Turns on the Custom Logos picker (Edit Skater > Merchandise > Add Team Logo > Custom Logos). X deletes a graphic, Y toggles
--    Unlimited scaling, as before.
--  * Drop PNG, JPEG or MP4 files on the game window while Edit Skater is open: they are added to Custom Logos.
--  * Control Settings > Mouse Lock: click in the game to keep the cursor inside it (Alt+Tab releases it).
-- See docs/MODDING.md for the API.

game.cas.set_custom_logos{enabled = true}

local mouse_lock = game.storage.get("mouse_lock", true)
game.window.set_mouse_lock(mouse_lock)

game.settings.add_rows("controls", {
  {title = "Mouse Lock", type = "toggle",
   get = function() return mouse_lock end,
   set = function(on) mouse_lock = on; game.storage.set("mouse_lock", on); game.window.set_mouse_lock(on) end},
})

local graphics = {png = true, jpg = true, jpeg = true, mp4 = true}

game.events.on("file_drop", function(path)
  local ext = path:lower():match("%.(%w+)$")
  if not graphics[ext] then return false end
  if not game.cas.is_open() then
    game.log("open Edit Skater to add " .. path .. " to Custom Logos")
    return true
  end
  if not game.cas.import_logo(path) then
    game.log("could not add " .. path .. " (a PNG / JPEG up to 4096 x 4096 and 32 MiB, an MP4 up to 128 MiB, at most 128 graphics)")
  end
  return true
end)
