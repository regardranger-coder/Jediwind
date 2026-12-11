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
--     I.Jediwind.givePrism(world.players[1], 'void', 'ffffff')  -- Unstable Prismsaber: void blade, white lightning
--
-- Every game's player is given one Unstable Prismsaber (once, new games and
-- saves made before it alike); K tunes its blade and its lightning.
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

--- The unstable sabers' enchantment: Fortify Long Blade 20, constant (one record).
local function unstableEnchant()
    if recordIds.unstableEnchant and core.magic.enchantments.records[recordIds.unstableEnchant] then
        return recordIds.unstableEnchant
    end
    local enchant = world.createRecord(core.magic.enchantments.createRecordDraft({
        type = core.magic.ENCHANTMENT_TYPE.ConstantEffect,
        effects = {
            { id = 'FortifySkill', affectedSkill = 'LongBlade',
                magnitudeMin = 20, magnitudeMax = 20 },
        },
    }))
    recordIds.unstableEnchant = enchant.id
    return enchant.id
end

--- A colour as "rrggbb" (made visible: see prismrules), or `fallback`.
local function visibleHex(hex, fallback)
    local r, g, b = prism.parse(hex)
    if not r then
        r, g, b = prism.parse(fallback)
    end
    return prism.hex(r, g, b)
end

--- Record id of the Prismsaber of blade colour "rrggbb" or "void"; with
--- `arc` ("rrggbb"), of the Unstable Prismsaber whose lightning is that colour.
local function prismRecord(hex, arc)
    hex = (type(hex) == 'string' and string.lower(hex) == prism.void) and prism.void
        or visibleHex(hex, prism.defaultColour)
    if arc then
        arc = visibleHex(arc, prism.defaultArc)
    end
    local key = 'prism.' .. hex .. (arc and ('.' .. arc) or '')
    if recordIds[key] and Weapon.record(recordIds[key]) then
        return recordIds[key]
    end
    if arc then
        local kind = kinds.unstable
        recordIds[key] = makeRecord(kind, prism.unstableName, prism.model(hex, arc), unstableEnchant())
    else
        recordIds[key] = makeRecord(kinds.single, prism.name, prism.model(hex))
    end
    return recordIds[key]
end

local function unstableSaberRecord()
    local cached = recordIds.unstable and Weapon.record(recordIds.unstable)
    if cached then
        return cached.id
    end
    local kind = kinds.unstable
    recordIds.unstable = makeRecord(kind, kind.name, 'meshes/jediwind/sabers/single_1.red.unstable.jwsaber', unstableEnchant())
    return recordIds.unstable
end

local function giveUnstableSaber(actor)
    local item = world.createObject(unstableSaberRecord(), 1)
    item:moveInto(types.Actor.inventory(actor))
    return item
end

local function givePrism(actor, hex, arc)
    local item = world.createObject(prismRecord(hex, arc), 1)
    item:moveInto(types.Actor.inventory(actor))
    return item
end

--- Swaps a Prismsaber in the actor's inventory for one of the new colour
--- (and, for an Unstable Prismsaber, lightning: e.arc, else as it was) and
--- tells the actor (the player's prism.lua equips it again).
local function retunePrism(e)
    local actor, item = e.actor, e.item
    if not (actor and actor:isValid() and item and item:isValid() and item.count > 0) then
        return
    end
    local blade, arc = prism.parseModel(Weapon.record(item).model)
    if not blade then
        return
    end
    local tuned = givePrism(actor, e.colour or blade, arc and (e.arc or arc) or nil)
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
        --- Record id of the Prismsaber of a blade colour ("rrggbb" or "void"),
        -- or with a lightning colour ("rrggbb") of the Unstable Prismsaber.
        prismRecord = prismRecord,
        --- Creates that Prismsaber in the actor's inventory.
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
        onPlayerAdded = function(player)
            -- Once per game, saves from before it included.
            if not recordIds.gaveUnstablePrism then
                recordIds.gaveUnstablePrism = true
                local item = givePrism(player, prism.defaultColour, prism.defaultArc)
                print('Jediwind: gave an Unstable Prismsaber (' .. item.recordId .. ')')
            end
        end,
        onSave = function()
            return { recordIds = recordIds }
        end,
        onLoad = function(data)
            recordIds = (data and data.recordIds) or {}
        end,
    },
}
