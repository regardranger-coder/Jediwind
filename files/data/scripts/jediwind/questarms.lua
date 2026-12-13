-- Jediwind: people who carry a quest weapon or an artifact of Morrowind's keep
-- it in their pack and fight with a lightsaber of their own.
--
-- Which weapons, and which saber for each, is in
-- scripts/jediwind/vanillasabers.lua (M.standIns); scripts/jediwind/saberforge.lua
-- made the records. The first time such a person comes into play the saber is
-- added beside the quest weapon and taken in hand, once: whoever takes it off
-- them has it. The engine keeps the quest weapon in the pack while the saber
-- can be used (apps/openmw/mwmechanics/weaponpriority.cpp). Creatures (Almalexia
-- with Hopesfire, Lord Dregas Volar with the Crescent) fight as they always did.

local types = require('openmw.types')
local world = require('openmw.world')

local rules = require('scripts.jediwind.vanillasabers')

local sWielder = 'scripts/jediwind/hatesaberwielder.lua'

local given = {} -- actor id -> true: has had its saber
local waiting = {} -- people who came into the world, a few looked at each frame
local toWield = {} -- { actor, item }: to take in hand next frame, once it is in the pack

local function arm(actor)
    if not (actor:isValid() and actor.count > 0) or given[actor.id] or types.Actor.isDead(actor) then
        return
    end
    local inventory = types.Actor.inventory(actor)
    if not inventory:isResolved() then
        inventory:resolve()
    end
    local held = types.Actor.getEquipment(actor, types.Actor.EQUIPMENT_SLOT.CarriedRight)
    local saber, inHand
    for _, item in ipairs(inventory:getAll(types.Weapon)) do
        local id = rules.standInPrefix .. item.recordId
        if rules.standIns[item.recordId] and types.Weapon.records[id] then
            saber = world.createObject(id, 1)
            saber:moveInto(inventory)
            inHand = inHand or not held or held == item
            print('Jediwind: ' .. actor.recordId .. ' has a ' .. types.Weapon.record(id).name .. ' beside the '
                .. types.Weapon.record(item).name)
            break
        end
    end
    if not saber then
        return
    end
    given[actor.id] = true
    if inHand then
        if not actor:hasScript(sWielder) then
            actor:addScript(sWielder)
        end
        toWield[#toWield + 1] = { actor = actor, item = saber }
    end
end

return {
    engineHandlers = {
        onActorActive = function(actor)
            if types.NPC.objectIsInstance(actor) and not types.Player.objectIsInstance(actor)
                    and not given[actor.id] then
                waiting[#waiting + 1] = actor
            end
        end,
        onUpdate = function()
            for _, w in ipairs(toWield) do
                if w.actor:isValid() and w.item:isValid() then
                    w.actor:sendEvent('JediwindWieldHatesaber', { item = w.item })
                end
            end
            toWield = {}
            for _ = 1, 4 do
                local actor = table.remove(waiting)
                if not actor then
                    return
                end
                local ok, err = pcall(arm, actor)
                if not ok then
                    print('Jediwind: quest arms: ' .. tostring(err))
                end
            end
        end,
        onSave = function()
            return { given = given }
        end,
        onLoad = function(data)
            given = (data and data.given) or {}
        end,
    },
}
