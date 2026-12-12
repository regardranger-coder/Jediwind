-- Jediwind: dual wielding for NPCs. An NPC that holds a single-bladed
-- lightsaber and carries a second one lights the second in its off hand and
-- fights in the two-saber style, as the player does with the saber style key
-- (scripts/jediwind/controls.lua). To make an NPC dual wield, give it two
-- single-bladed lightsabers; its shield hand must be empty.

local self = require('openmw.self')
local types = require('openmw.types')

if types.Player.objectIsInstance(self) then
    return {}
end

local oneHanded = {
    [types.Weapon.TYPE.ShortBladeOneHand] = true, [types.Weapon.TYPE.LongBladeOneHand] = true,
    [types.Weapon.TYPE.BluntOneHand] = true, [types.Weapon.TYPE.AxeOneHand] = true,
}

local function isSingleSaber(item)
    if not item or not types.Weapon.objectIsInstance(item) then return false end
    local record = types.Weapon.record(item)
    return oneHanded[record.type] == true and record.model:lower():sub(-8) == '.jwsaber'
end

local chosen = ''
local wait = 0

local function check()
    local second = ''
    local held = types.Actor.getEquipment(self, types.Actor.EQUIPMENT_SLOT.CarriedRight)
    if isSingleSaber(held) and not types.Actor.isDead(self) then
        for _, item in ipairs(types.Actor.inventory(self):getAll(types.Weapon)) do
            if isSingleSaber(item) and (item ~= held or item.count > 1) then
                second = item.recordId
                if second == chosen then break end
            end
        end
    end
    if second ~= chosen then
        chosen = second
        types.Actor.setJediwindOffhandSaber(self, chosen)
    end
end

return {
    engineHandlers = {
        onUpdate = function(dt)
            wait = wait - dt
            if wait > 0 then return end
            wait = 1.5
            check()
        end,
        onActive = function()
            -- The engine does not keep the choice in the save.
            chosen = ''
            wait = 0
        end,
    },
}
