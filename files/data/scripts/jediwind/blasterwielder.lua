-- Jediwind: someone whose bow was exchanged for a blaster
-- (scripts/jediwind/blasters.lua) takes the blaster in hand if the bow was,
-- and loads it: only the actor's own script can change what it holds.

local self = require('openmw.self')
local types = require('openmw.types')

local function wield(e)
    if types.Actor.isDead(self) then return end
    local equipment = types.Actor.getEquipment(self)
    local changed = false
    if e.weapon and e.weapon:isValid() and e.weapon.count > 0 then
        equipment[types.Actor.EQUIPMENT_SLOT.CarriedRight] = e.weapon
        changed = true
    end
    if e.ammunition and e.ammunition:isValid() and e.ammunition.count > 0 then
        equipment[types.Actor.EQUIPMENT_SLOT.Ammunition] = e.ammunition
        changed = true
    end
    if changed then
        types.Actor.setEquipment(self, equipment)
    end
end

return {
    eventHandlers = {
        JediwindWieldBlaster = wield,
    },
}
