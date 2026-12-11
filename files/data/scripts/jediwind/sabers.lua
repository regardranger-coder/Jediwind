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
--     I.Jediwind.givePrism(world.players[1], 'ff8000')          -- a Prismsaber, any colour
--     I.Jediwind.giveUnstableSaber(world.players[1])
--
-- A Prismsaber's colour is six hex digits (scripts/jediwind/prismrules.lua);
-- scripts/jediwind/prism.lua (player) retunes it through the event
-- JediwindRetunePrism, which swaps the item for one of the new colour.

local core = require('openmw.core')
local types = require('openmw.types')
local world = require('openmw.world')
local prism = require('scripts.jediwind.prismrules')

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
    unstable = {
        template = 'iron longsword',
        type = Weapon.TYPE.LongBladeOneHand,
        name = 'Unstable Lightsaber',
        chop = { 18, 46 }, slash = { 18, 46 }, thrust = { 14, 38 },
        speed = 1.5, reach = 1.1, weight = 3, health = 4000, value = 12000,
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

local recordIds = {} -- "<saber>.<colour>" (and "prism.<rrggbb>") -> record id

local function makeRecord(kind, name, model, enchant)
    local record = world.createRecord(Weapon.createRecordDraft({
        template = Weapon.record(kind.template),
        name = name,
        model = model,
        enchant = enchant,
        isMagical = enchant and true or nil,
        type = kind.type,
        chopMinDamage = kind.chop[1], chopMaxDamage = kind.chop[2],
        slashMinDamage = kind.slash[1], slashMaxDamage = kind.slash[2],
        thrustMinDamage = kind.thrust[1], thrustMaxDamage = kind.thrust[2],
        speed = kind.speed, reach = kind.reach, weight = kind.weight,
        health = kind.health, value = kind.value,
    }))
    return record.id
end

local function saberRecord(saber, colour)
    saber = string.lower(saber)
    colour = colour and string.lower(colour) or ''
    local key = saber .. '.' .. colour
    if recordIds[key] and Weapon.record(recordIds[key]) then
        return recordIds[key]
    end
    local kind = kinds[kindOf(saber)]
    local model = 'meshes/jediwind/sabers/' .. saber .. (colour ~= '' and ('.' .. colour) or '') .. '.jwsaber'
    local name = kind.name
    if colour ~= '' then
        name = name .. ' (' .. colour:sub(1, 1):upper() .. colour:sub(2) .. ')'
    end
    recordIds[key] = makeRecord(kind, name, model)
    return recordIds[key]
end

--- Record id of the Prismsaber of colour "rrggbb" (made visible: see prismrules).
local function prismRecord(hex)
    local r, g, b = prism.parse(hex)
    if not r then
        r, g, b = prism.parse(prism.defaultColour)
    end
    hex = prism.hex(r, g, b)
    local key = 'prism.' .. hex
    if recordIds[key] and Weapon.record(recordIds[key]) then
        return recordIds[key]
    end
    recordIds[key] = makeRecord(kinds.single, prism.name, prism.model(hex))
    return recordIds[key]
end

local function unstableSaberRecord()
    local cached = recordIds.unstable and Weapon.record(recordIds.unstable)
    if cached then
        return cached.id
    end
    local enchant = world.createRecord(core.magic.enchantments.createRecordDraft({
        type = core.magic.ENCHANTMENT_TYPE.ConstantEffect,
        effects = {
            { id = 'FortifySkill', affectedSkill = 'LongBlade',
                magnitudeMin = 20, magnitudeMax = 20 },
        },
    }))
    local kind = kinds.unstable
    recordIds.unstable = makeRecord(kind, kind.name, 'meshes/jediwind/sabers/single_1.red.unstable.jwsaber', enchant.id)
    return recordIds.unstable
end

local function giveUnstableSaber(actor)
    local item = world.createObject(unstableSaberRecord(), 1)
    item:moveInto(types.Actor.inventory(actor))
    return item
end

local function givePrism(actor, hex)
    local item = world.createObject(prismRecord(hex), 1)
    item:moveInto(types.Actor.inventory(actor))
    return item
end

--- Swaps a Prismsaber in the actor's inventory for one of the new colour
--- and tells the actor (the player's prism.lua equips it again).
local function retunePrism(e)
    local actor, item = e.actor, e.item
    if not (actor and actor:isValid() and item and item:isValid() and item.count > 0) then
        return
    end
    if not prism.colourOfModel(Weapon.record(item).model) then
        return
    end
    local tuned = givePrism(actor, e.colour)
    item:remove(1)
    actor:sendEvent('JediwindPrismTuned', { item = tuned, equip = e.equip })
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
        --- Record id of the Prismsaber of a colour ("rrggbb").
        prismRecord = prismRecord,
        --- Creates a Prismsaber of that colour in the actor's inventory.
        givePrism = givePrism,
        --- Record id of the unstable saber (one record, made on first use).
        unstableSaberRecord = unstableSaberRecord,
        --- Creates an unstable, enchanted single-bladed saber in the actor's inventory.
        giveUnstableSaber = giveUnstableSaber,
    },
    eventHandlers = {
        JediwindGiveSaber = function(e)
            giveSaber(e.actor, e.saber, e.colour)
        end,
        JediwindRetunePrism = retunePrism,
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
