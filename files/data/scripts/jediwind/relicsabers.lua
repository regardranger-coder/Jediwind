-- Jediwind: the Great Houses' lightsabers and two blades of older peoples in
-- Morrowind (Jediwind's own design; the items are in scripts/jediwind/sabers.lua).
--
-- A quarter of each Great House's guards (Hlaalu, Redoran and Telvanni, the
-- three that hold Vvardenfell) carry their House's lightsaber in place of
-- their steel, and a quarter of the Ordinators carry Indoril's. It is decided
-- once, the first time a guard comes into play.
--
-- Nobody carries the others; there is one of each, where it was left:
--   the Ayleid Moonsaber in a reliquary at the feet of Azura's statue in the
--     Shrine of Azura, an offering from the far west to the Queen of Dusk;
--   the Dwarven Phaseblade in a coffer in the upper study of Nchardahrk,
--     where its makers set it down;
--   the Dres Lightsaber (House Dres has no people on Vvardenfell) in a
--     strongbox in the bedroom over the Suran Slave Market, left by a factor
--     of the House who came to buy.
-- Each is placed once per game (saves from before them included) and only
-- where Morrowind's own cells and records are there.

local types = require('openmw.types')
local util = require('openmw.util')
local world = require('openmw.world')
local I = require('openmw.interfaces')

local sKept = require('scripts.jediwind.vanillasabers').kept

--- NPC record id -> the saber its House's guards may carry.
local sGuards = {
    ['hlaalu guard'] = 'hlaalusaber',
    ['hlaalu guard_outside'] = 'hlaalusaber',
    ['redoran guard male'] = 'redoransaber',
    ['redoran guard female'] = 'redoransaber',
    ['telvanni guard'] = 'telvannisaber',
    ['telvanni guard_stand'] = 'telvannisaber',
    ['ordinator wander'] = 'indorilsaber',
    ['ordinator stationary'] = 'indorilsaber',
    ['ordinator_high fane'] = 'indorilsaber',
    ['ordinator wander_hp'] = 'indorilsaber',
    ['ordinator_wander_hvault'] = 'indorilsaber',
    ['ordinator_wander_tvault'] = 'indorilsaber',
}
local sGuardChance = 0.25

--- The blades nobody carries: the cell, a container of Morrowind's for its
--- mesh, where the new one stands and what is in it beside the blade.
local sRelics = {
    {
        saber = 'moonsaber',
        cell = 'Shrine of Azura',
        name = 'Ayleid Reliquary',
        like = 'chest_small_02',
        -- On the dais (its floor is at 86.8), before the statue; the chest's origin is its middle.
        position = util.vector3(-500, 5148, 93.2),
        turn = math.rad(90),
        lock = 60,
        with = { { 'ingred_pearl_01', 2 }, { 'misc_soulgem_grand', 1 } },
    },
    {
        saber = 'phaseblade',
        cell = 'Nchardahrk',
        name = 'Dwemer Phase Coffer',
        like = 'dwrv_chest00_common',
        -- By the bookshelf of the upper study (floor 113; the chest's origin is 24.8 above its foot).
        position = util.vector3(1100, 5700, 137.8),
        turn = 0,
        lock = 75,
        trap = 'trap_shock00',
        with = { { 'misc_dwrv_coin00', 25 }, { 'ingred_scrap_metal_01', 3 } },
    },
    {
        saber = 'dressaber',
        cell = 'Suran, Suran Slave Market',
        name = "Dres Factor's Strongbox",
        like = 'chest_small_01',
        -- In the bedroom upstairs (floor 262; the chest's origin is its middle), by the drawers.
        position = util.vector3(-20, -220, 268.3),
        turn = 0,
        lock = 50,
        with = { { 'gold_001', 150 }, { 'ingred_saltrice_01', 5 } },
    },
}

local decided = {} -- actor id -> true: this guard has had its roll
local placed = {} -- saber name -> true: its container is in the world
local recordIds = {} -- saber name -> its container's record

local sRanged = {
    [types.Weapon.TYPE.MarksmanBow] = true,
    [types.Weapon.TYPE.MarksmanCrossbow] = true,
    [types.Weapon.TYPE.MarksmanThrown] = true,
    [types.Weapon.TYPE.Arrow] = true,
    [types.Weapon.TYPE.Bolt] = true,
}

--- The House's lightsaber for the melee weapons the guard came with (a bow is kept).
--- A quest weapon or artifact (the Daedric Crescent of Lord Dregas Volar) stays in the pack.
local function arm(actor, saber)
    if not I.Jediwind.swordSaberRecord(saber) then
        return false -- its sword is not in this game
    end
    for _, item in ipairs(types.Actor.inventory(actor):getAll(types.Weapon)) do
        if not sRanged[types.Weapon.record(item).type] and not sKept[item.recordId] then
            item:remove()
        end
    end
    I.Jediwind.giveSwordSaber(actor, saber)
    return true
end

local function meet(actor)
    if not types.NPC.objectIsInstance(actor) then
        return
    end
    local saber = sGuards[actor.recordId]
    if not saber or decided[actor.id] then
        return
    end
    decided[actor.id] = true
    if types.Actor.isDead(actor) or math.random() >= sGuardChance then
        return
    end
    if arm(actor, saber) then
        print('Jediwind: ' .. actor.recordId .. ' carries a ' .. saber)
    end
end

local function containerRecord(relic)
    local id = recordIds[relic.saber]
    if id and types.Container.record(id) then
        return id
    end
    recordIds[relic.saber] = world.createRecord(types.Container.createRecordDraft({
        name = relic.name,
        model = types.Container.record(relic.like).model,
        weight = 100,
    })).id
    return recordIds[relic.saber]
end

--- Each relic's container with the blade in it, once, where Morrowind's cell exists.
local function place()
    for _, relic in ipairs(sRelics) do
        if not placed[relic.saber] and types.Container.records[relic.like]
                and pcall(world.getCellByName, relic.cell) then
            local saber = I.Jediwind.swordSaberRecord(relic.saber)
            if saber then
                local chest = world.createObject(containerRecord(relic), 1)
                local inside = types.Container.inventory(chest)
                world.createObject(saber, 1):moveInto(inside)
                for _, extra in ipairs(relic.with) do
                    if types.Ingredient.records[extra[1]] or types.Miscellaneous.records[extra[1]] then
                        world.createObject(extra[1], extra[2]):moveInto(inside)
                    end
                end
                types.Lockable.lock(chest, relic.lock)
                if relic.trap then
                    types.Lockable.setTrapSpell(chest, relic.trap)
                end
                chest:teleport(relic.cell, relic.position, { rotation = util.transform.rotateZ(relic.turn) })
                placed[relic.saber] = true
                print('Jediwind: the ' .. relic.name .. ' stands in ' .. relic.cell)
            end
        end
    end
end

return {
    engineHandlers = {
        onActorActive = meet,
        onPlayerAdded = place,
        onSave = function()
            return { decided = decided, placed = placed, recordIds = recordIds }
        end,
        onLoad = function(data)
            decided = (data and data.decided) or {}
            placed = (data and data.placed) or {}
            recordIds = (data and data.recordIds) or {}
        end,
    },
}
