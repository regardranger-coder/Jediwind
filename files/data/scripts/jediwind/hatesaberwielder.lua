-- Jediwind: a daedra that carries a Daedric Hatesaber (added by
-- scripts/jediwind/hatesaber.lua): takes it in hand, which only the actor's
-- own script can do.

local self = require('openmw.self')
local types = require('openmw.types')

local function wield(e)
    local item = e and e.item
    if not (item and item:isValid() and item.count > 0) or types.Actor.isDead(self) then
        return
    end
    local equipment = types.Actor.getEquipment(self)
    if equipment[types.Actor.EQUIPMENT_SLOT.CarriedRight] ~= item then
        equipment[types.Actor.EQUIPMENT_SLOT.CarriedRight] = item
        types.Actor.setEquipment(self, equipment)
    end
end

return {
    eventHandlers = {
        JediwindWieldHatesaber = wield,
    },
}
