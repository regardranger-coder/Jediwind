-- Jediwind: the Force trainer, a Dunmer who teaches Force powers for gold in
-- the Balmora Guild of Mages. The player's scripts/jediwind/forcetraining.lua
-- says where to put them the first time the player is in the guild (beside
-- its steward); this script makes the record and the trainer once, takes the
-- gold for a lesson, and opens the training window when the player talks to
-- them (in place of Morrowind's dialogue). The record, the trainer and that
-- they were placed are kept in the save.

local types = require('openmw.types')
local util = require('openmw.util')
local world = require('openmw.world')
local I = require('openmw.interfaces')
local rules = require('scripts.jediwind.forcetrainrules')

local recordId = nil -- the trainer's NPC record
local placed = false
local toDress = {} -- trainers to dress next frame, once their clothes are in their inventory

local function makeRecord()
    if recordId and types.NPC.record(recordId) then
        return recordId
    end
    local draft = {
        name = 'Ilvas Tharen',
        race = 'dark elf',
        isMale = true,
        head = 'b_n_dark elf_m_head_06',
        hair = 'b_n_dark elf_m_hair_09',
        isAutocalc = true,
    }
    if types.NPC.classes.record('mage') then
        draft.class = 'mage'
    end
    recordId = world.createRecord(types.NPC.createRecordDraft(draft)).id
    return recordId
end

local clothes = { 'common_robe_02', 'common_shoes_02' }

--- Clothes into the trainer's inventory; their own script puts them on.
local function dress(actor)
    for _, id in ipairs(clothes) do
        if types.Clothing.record(id) then
            world.createObject(id, 1):moveInto(types.Actor.inventory(actor))
        end
    end
    actor:addScript('scripts/jediwind/forcetrainerdress.lua')
    toDress[#toDress + 1] = actor
end

--- A frame later, once the clothes are in, tell them to dress.
local function wear()
    for _, actor in ipairs(toDress) do
        if actor:isValid() then
            actor:sendEvent('JediwindForceTrainerDress', {})
        end
    end
    toDress = {}
end

local function place(e)
    if not e.player or not e.player:isValid() then
        return
    end
    if placed then
        e.player:sendEvent('JediwindForceTrainerPlaced', {})
        return
    end
    local id = makeRecord()
    local actor = world.createObject(id, 1)
    local d = e.facing - e.position
    actor:teleport(e.player.cell, e.position, { rotation = util.transform.rotateZ(math.atan2(d.x, d.y)) })
    dress(actor)
    placed = true
    e.player:sendEvent('JediwindForceTrainerPlaced', {})
    print('Jediwind: Force trainer placed in ' .. tostring(e.player.cell.name))
end

local function pay(e)
    local player, price = e.player, math.floor(tonumber(e.price) or 0)
    local paid = false
    if player and player:isValid() and rules.find(e.power) and price > 0 then
        local inventory = types.Actor.inventory(player)
        if inventory:countOf('gold_001') >= price then
            local left = price
            for _, coins in ipairs(inventory:findAll('gold_001')) do
                local take = math.min(left, coins.count)
                if take > 0 then
                    coins:remove(take)
                    left = left - take
                end
            end
            paid = left == 0
        end
    end
    if player and player:isValid() then
        player:sendEvent('JediwindForceTrainingPaid', { power = e.power, paid = paid })
    end
end

I.Activation.addHandlerForType(types.NPC, function(object, actor)
    if recordId == nil or object.recordId ~= recordId or not types.Player.objectIsInstance(actor) then
        return
    end
    if types.Actor.isDead(object) then
        return
    end
    actor:sendEvent('JediwindForceTrainingOpen', { trainer = object })
    return false -- the window in place of dialogue
end)

return {
    engineHandlers = {
        onUpdate = function()
            if #toDress > 0 then
                wear()
            end
        end,
        onSave = function()
            return { recordId = recordId, placed = placed }
        end,
        onLoad = function(data)
            recordId = data and data.recordId or nil
            placed = data and data.placed or false
        end,
    },
    eventHandlers = {
        JediwindPlaceForceTrainer = place,
        JediwindForceTrainingPay = pay,
    },
}
