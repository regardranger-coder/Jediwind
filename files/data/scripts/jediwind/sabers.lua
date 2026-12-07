-- Jediwind lightsaber items.
--
-- A lightsaber is a weapon record whose model names a Jedi Academy saber
-- definition ("jediwind/sabers/<saber>[.<colour>].jwsaber"); the engine
-- builds the hilt from the user's own Jedi Academy install and adds the
-- blades (components/jediwind/saber). Records are created on first use and
-- remembered in the save.
--
-- From the Lua console (`luag`):
--     I.Jediwind.giveSaber(world.players[1], 'single_1', 'green')
--     I.Jediwind.giveSaber(world.players[1], 'dual_1', 'red')    -- double-bladed staff

local types = require('openmw.types')
local world = require('openmw.world')

local Weapon = types.Weapon

-- Placeholder balance: a saber cuts like the best Morrowind blades, weighs
-- little and does not wear out quickly.
local kinds = {
    single = {
        template = 'iron longsword',
        type = Weapon.TYPE.LongBladeOneHand,
        name = 'Lightsaber',
        chop = { 12, 34 }, slash = { 12, 34 }, thrust = { 10, 28 },
        speed = 1.5, reach = 1.1, weight = 3, health = 4000, value = 6000,
    },
    staff = {
        template = 'iron spear',
        type = Weapon.TYPE.SpearTwoWide,
        name = 'Saberstaff',
        chop = { 14, 38 }, slash = { 14, 38 }, thrust = { 12, 32 },
        speed = 1.4, reach = 1.6, weight = 5, health = 4000, value = 9000,
    },
}

local function kindOf(saber)
    if saber:sub(1, 5) == 'dual_' then
        return 'staff'
    end
    return 'single'
end

local recordIds = {} -- "<saber>.<colour>" -> record id

local function saberRecord(saber, colour)
    saber = string.lower(saber)
    colour = colour and string.lower(colour) or ''
    local key = saber .. '.' .. colour
    if recordIds[key] then
        return recordIds[key]
    end
    local kind = kinds[kindOf(saber)]
    local model = 'meshes/jediwind/sabers/' .. saber .. (colour ~= '' and ('.' .. colour) or '') .. '.jwsaber'
    local name = kind.name
    if colour ~= '' then
        name = name .. ' (' .. colour:sub(1, 1):upper() .. colour:sub(2) .. ')'
    end
    local record = world.createRecord(Weapon.createRecordDraft({
        template = Weapon.record(kind.template),
        name = name,
        model = model,
        type = kind.type,
        chopMinDamage = kind.chop[1], chopMaxDamage = kind.chop[2],
        slashMinDamage = kind.slash[1], slashMaxDamage = kind.slash[2],
        thrustMinDamage = kind.thrust[1], thrustMaxDamage = kind.thrust[2],
        speed = kind.speed, reach = kind.reach, weight = kind.weight,
        health = kind.health, value = kind.value,
    }))
    recordIds[key] = record.id
    return record.id
end

local function giveSaber(actor, saber, colour)
    local item = world.createObject(saberRecord(saber, colour), 1)
    item:moveInto(types.Actor.inventory(actor))
    return item
end

return {
    interfaceName = 'Jediwind',
    interface = {
        version = 1,
        --- Record id of the lightsaber item for a Jedi Academy saber
        -- definition (e.g. 'single_1', 'dual_2') and optional blade colour.
        saberRecord = saberRecord,
        --- Creates that lightsaber in the actor's inventory.
        giveSaber = giveSaber,
    },
    eventHandlers = {
        JediwindGiveSaber = function(e)
            giveSaber(e.actor, e.saber, e.colour)
        end,
    },
    engineHandlers = {
        onSave = function()
            return { recordIds = recordIds }
        end,
        onLoad = function(data)
            recordIds = (data and data.recordIds) or {}
        end,
    },
}
