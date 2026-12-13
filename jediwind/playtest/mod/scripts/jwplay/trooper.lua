-- Jediwind playtest: an opponent with a gun from the test menu. Puts on the
-- armour, takes the gun in hand and goes for the player.
--
-- Init data: player, weapon, cells.
local self = require('openmw.self')
local types = require('openmw.types')
local I = require('openmw.interfaces')

local Actor = types.Actor
local data = nil
local applied = false
local sinceThink = 1

local function apply()
    Actor.stats.level(self).current = 10
    for name, value in pairs({ marksman = 50, acrobatics = 40, mysticism = 0 }) do
        types.NPC.stats.skills[name](self).base = value
    end
    for _, name in ipairs({ 'strength', 'agility', 'speed', 'endurance' }) do
        Actor.stats.attributes[name](self).base = 50
    end
    for name, value in pairs({ health = 120, fatigue = 200 }) do
        local stat = Actor.stats.dynamic[name](self)
        stat.base = value
        stat.current = value
    end
    Actor.stats.ai.fight(self).base = 100
    Actor.stats.ai.flee(self).base = 0
    local slots = Actor.EQUIPMENT_SLOT
    local equipment = {}
    for i, item in ipairs(Actor.inventory(self):getAll(types.Armor)) do
        -- Slots beyond Ammunition ask the engine for the item's natural slot.
        equipment[slots.Ammunition + i] = item
    end
    equipment[slots.CarriedRight] = data.weapon
    equipment[slots.Ammunition] = data.cells
    Actor.setEquipment(self, equipment)
end

local function think()
    local player = data.player
    if Actor.isDead(self) or not player:isValid() or Actor.isDead(player) then
        return
    end
    local package = I.AI.getActivePackage()
    if not (package and package.type == 'Combat') then
        I.AI.startPackage({ type = 'Combat', target = player })
    end
end

return {
    engineHandlers = {
        onInit = function(initData) data = initData end,
        onUpdate = function(dt)
            if not data then return end
            if not applied then
                applied = true
                apply()
            end
            sinceThink = sinceThink + dt
            if sinceThink >= 1 then
                sinceThink = 0
                think()
            end
        end,
        onSave = function() return { data = data, applied = applied } end,
        onLoad = function(saved)
            if saved then
                data, applied = saved.data, saved.applied
            end
        end,
    },
}
