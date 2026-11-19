-- HUD Colours: recolour the HUD and menus. Adds three rows to its screen, Game Settings > Mods > HUD Colours.
--
-- The game draws its HUD and menus in one family of blues; game.hud.set_colours swaps that blue for any colour while keeping each
-- shade's lightness (selected items stay lighter than unselected ones). nil means "keep the game's own colour".
-- See docs/MODDING.md for the API.

-- Each swatch: the name shown in the menu and its colour (nil = the game's own colours).
local swatches = {
  {"Retail", nil},       {"White", 0xFFFFFF},  {"Silver", 0xB8C0CC}, {"Red", 0xFF2D2D},   {"Crimson", 0xC8102E},
  {"Orange", 0xFF8A1F},  {"Gold", 0xFFC425},   {"Yellow", 0xFFF03A}, {"Lime", 0xA8FF2E},  {"Green", 0x2EE85A},
  {"Mint", 0x4DFFC3},    {"Teal", 0x16C2B0},   {"Cyan", 0x2EF2FF},   {"Sky Blue", 0x4AB2FF}, {"Blue", 0x2E5BFF},
  {"Indigo", 0x5B3DF5},  {"Purple", 0x9B3DFF}, {"Violet", 0xD24DFF}, {"Magenta", 0xFF2EE6}, {"Pink", 0xFF7AC2},
  {"Black", 0x000000},
}
local names = {}
for i, swatch in ipairs(swatches) do names[i] = swatch[1] end

-- The player's choice, kept in this mod's storage (1-based swatch numbers; strength 0..10, 10 = the game's own glow).
local text = game.storage.get("text", 1)
local glow = game.storage.get("glow", 1)
local strength = game.storage.get("glow_strength", 10)
if not swatches[text] then text = 1 end
if not swatches[glow] then glow = 1 end

local function apply()
  game.hud.set_colours{text = swatches[text][2], glow = swatches[glow][2], glow_strength = strength}
end
apply()

game.settings.add_screen{
  id = "hud",
  title = "HUD Settings",
  rows = {
    {title = "HUD Text Colour", type = "selector", values = names,
     get = function() return text end,
     set = function(i) text = i; game.storage.set("text", i); apply() end},
    {title = "HUD Glow Colour", type = "selector", values = names,
     get = function() return glow end,
     set = function(i) glow = i; game.storage.set("glow", i); apply() end},
    {title = "HUD Glow Strength", type = "slider", min = 0, max = 10, step = 1,
     get = function() return strength end,
     set = function(n) strength = n; game.storage.set("glow_strength", n); apply() end},
  },
}
