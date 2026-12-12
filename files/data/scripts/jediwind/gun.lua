-- Jediwind: guns fired Jedi Academy's way (player script). The engine fires a
-- drawn gun at once when attack is pressed and again while it is held
-- (components/jediwind/weapons/gun.hpp, CharacterController::updateJediwindGun).
-- This script gives it what only a script can:
--   the second trigger: the block key (Jediwind settings, Duel Mode page: the
--     fifth mouse button or Y unless rebound) is a drawn gun's other way of firing;
--   loading: a drawn gun with nothing loaded takes power cells from the pack,
--     as Jedi Academy's guns draw on what is carried.

local input = require('openmw.input')
local self = require('openmw.self')
local types = require('openmw.types')
local I = require('openmw.interfaces')

local Actor = types.Actor
local Weapon = types.Weapon

local sAltFire = 'JediwindBlock' -- registered by scripts/jediwind/duelmode.lua
local altFire = false
local loadTimer = 0

local function altHeld()
    if I.UI.getMode() ~= nil then return false end
    local ok, held = pcall(input.getBooleanActionValue, sAltFire)
    return ok and held or false
end

-- The power cells in the pack: bolts whose model is Jediwind's own.
local function findCells()
    for _, item in ipairs(Actor.inventory(self):getAll(Weapon)) do
        local record = Weapon.record(item)
        if record.type == Weapon.TYPE.Bolt and record.model:lower():sub(-7) == '.jwprop' and item.count > 0 then
            return item
        end
    end
    return nil
end

local function load()
    local gun = Actor.getJediwindGun(self)
    if not gun or gun.cells > 0 then return end
    local cells = findCells()
    if not cells then return end
    local equipment = Actor.getEquipment(self)
    equipment[Actor.EQUIPMENT_SLOT.Ammunition] = cells
    Actor.setEquipment(self, equipment)
end

return {
    engineHandlers = {
        onFrame = function(dt)
            local held = altHeld()
            if held ~= altFire then
                altFire = held
                Actor.setJediwindAltFire(self, held)
            end
            loadTimer = loadTimer - dt
            if loadTimer <= 0 then
                loadTimer = 0.25
                load()
            end
        end,
    },
}
