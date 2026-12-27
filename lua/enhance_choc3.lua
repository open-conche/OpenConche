-- enhance_choc3.lua
--
-- The enhancement overlay for Chocolatier 3 (and the Reforged variant, which has the same module id) (docs/design/enhancements.md section 5).
-- Assigns Enhance.onWheel / Enhance.beforeCommand and locals only; never a game global.

-- Item pictures: the texture cache may draw the sharper "<name>_big" file of a picture in this folder when the window is
-- scaled up (docs/design/hires-items.md). Read by the engine after this file ran cleanly.
Enhance.hiresFolder = "items"

-- The buttons the bound keys press (docs/design/keybinds.md).
Enhance.keyButtons = {
	inventory = { "inventory" },
	recipes = { "recipes" },
	quest_log = { "quest_log" },
	map_port = { "port_map", "map_port" },
	-- The two buttons of a yes/no or accept/reject popup.
	yes = { "yes", "accept" },
	no = { "no", "reject" },
}

-- Escape presses the recipe book's OK. Opened to select a recipe it has none, and its own Cancel answers Escape.
Enhance.escapeCloses = { window = "recipebook", button = "ok" }

-- The key that opened a popup closes it again, by its OK.
Enhance.keyCloses = {
	inventory = { window = "inventory", button = "ok" },
	recipes = Enhance.escapeCloses,
	quest_log = { window = "questlog", button = "ok" },
}

local kMaxCount = 9999999

-- The register popup's quantity: the wheel adds the notches to `count` (never below 0) the way typing changes it, so
-- the game's own Update clamps to what can be bought or sold and refreshes the subtotal.
local function registerWheel(notches)
	if type(GetLabel) ~= "function" or type(EnhanceSetText) ~= "function" then
		return nil
	end
	if not (EnhanceWindowExists and EnhanceWindowExists("count")) then
		return nil
	end
	local count = Enhance.clamp(Enhance.number(GetLabel("count")) + notches, 0, kMaxCount)
	return EnhanceSetText("count", string.format("%d", count))
end

function Enhance.onWheel(notches, names)
	if Enhance.has(names, "ui_register") then
		return registerWheel(notches)
	end
	if Enhance.has(names, "questlog") then
		if notches > 0 then
			return "scrollUp"
		end
		return "scrollDown"
	end
	return nil
end
