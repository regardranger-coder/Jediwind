-- Jediwind: the Force trainer's own script (scripts/jediwind/forcetrainer.lua
-- adds it): puts on the clothes in their inventory, which only the actor's
-- own script can do.

local self = require('openmw.self')
local types = require('openmw.types')

local clothes = {
    { id = 'common_robe_02', slot = 'Robe' },
    { id = 'common_shoes_02', slot = 'Boots' },
}

local function wear()
    local equipment = types.Actor.getEquipment(self)
    local changed = false
    for _, c in ipairs(clothes) do
        local item = types.Actor.inventory(self):find(c.id)
        local slot = types.Actor.EQUIPMENT_SLOT[c.slot]
        if item and equipment[slot] == nil then
            equipment[slot] = item
            changed = true
        end
    end
    if changed then
        types.Actor.setEquipment(self, equipment)
    end
end

return {
    engineHandlers = {
        onActive = wear,
    },
    eventHandlers = {
        JediwindForceTrainerDress = wear,
    },
}
