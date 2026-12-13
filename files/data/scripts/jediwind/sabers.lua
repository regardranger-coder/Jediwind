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
--     I.Jediwind.giveHatesaber(world.players[1])                -- Daedric Hatesaber
--     I.Jediwind.giveHatesaber(world.players[1], true)          -- Bathax's Hateblade
--     I.Jediwind.giveSwordSaber(world.players[1], 'moonsaber')  -- Ayleid Moonsaber; also 'phaseblade',
--                                                               -- 'hlaalusaber', 'redoransaber', 'telvannisaber',
--                                                               -- 'indorilsaber', 'dressaber'
--
-- Every game's player is given one Unstable Prismsaber (once, new games and
-- saves made before it alike); K tunes its blade and its lightning.
--
-- A Prismsaber's colour is six hex digits (scripts/jediwind/prismrules.lua);
-- scripts/jediwind/prism.lua (player) retunes it through the event
-- JediwindRetunePrism, which swaps the item for one of the new colour.

local core = require('openmw.core')
local types = require('openmw.types')
local vfs = require('openmw.vfs')
local world = require('openmw.world')
local prism = require('scripts.jediwind.prismrules')
local crystals = require('scripts.jediwind.crystalrules')
local starwind = require('scripts.jediwind.starwindsabers')
local holocrons = require('scripts.jediwind.holocronrules')

local Weapon = types.Weapon
local Misc = types.Miscellaneous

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
    -- The Daedric Hatesaber (Jediwind's own): a blood-red gladius blade on a
    -- Daedric longsword's handle, crackling with crimson lightning. The
    -- engine builds it from the user's own Morrowind mesh (saberloader:
    -- findSwordHiltSaber). Heavier than a saber: it is mostly a sword's hilt.
    hatesaber = {
        template = 'daedric longsword',
        type = Weapon.TYPE.LongBladeOneHand,
        name = 'Daedric Hatesaber',
        model = 'meshes/jediwind/sabers/hatesaber.c00808.unstable-dc143c.jwsaber',
        chop = { 20, 50 }, slash = { 20, 50 }, thrust = { 16, 42 },
        speed = 1.4, reach = 1.1, weight = 12, health = 4000, value = 18000,
    },
    -- Bathax's Hateblade: the one the others were copied from. Longer,
    -- broader, and it hates harder.
    hateblade = {
        template = 'daedric longsword',
        type = Weapon.TYPE.LongBladeOneHand,
        name = "Bathax's Hateblade",
        model = 'meshes/jediwind/sabers/hateblade.a00012.unstable-ff2038.jwsaber',
        chop = { 28, 62 }, slash = { 28, 62 }, thrust = { 22, 52 },
        speed = 1.45, reach = 1.2, weight = 12, health = 6000, value = 60000,
    },
    -- The Ayleid Moonsaber (Jediwind's own): a curved blade of moonlight on a
    -- silver longsword's handle. One only, in the Shrine of Azura
    -- (scripts/jediwind/relicsabers.lua).
    moonsaber = {
        template = 'silver longsword',
        type = Weapon.TYPE.LongBladeOneHand,
        name = 'Ayleid Moonsaber',
        model = 'meshes/jediwind/sabers/moonsaber.bcd8ff.jwsaber',
        chop = { 22, 52 }, slash = { 26, 58 }, thrust = { 18, 44 },
        speed = 1.6, reach = 1.2, weight = 8, health = 5000, value = 45000,
        effects = {
            { id = 'Light', magnitudeMin = 15, magnitudeMax = 15 },
            { id = 'FortifyAttribute', affectedAttribute = 'Agility', magnitudeMin = 20, magnitudeMax = 20 },
            { id = 'FortifyAttribute', affectedAttribute = 'Willpower', magnitudeMin = 10, magnitudeMax = 10 },
        },
    },
    -- The Dwarven Phaseblade: a bar of amber light that is only half there,
    -- on a Dwemer shortsword's handle. One only, in Nchardahrk.
    phaseblade = {
        template = 'dwarven shortsword',
        type = Weapon.TYPE.LongBladeOneHand,
        name = 'Dwarven Phaseblade',
        model = 'meshes/jediwind/sabers/phaseblade.ffb030.unstable-66e0ff.jwsaber',
        chop = { 24, 54 }, slash = { 24, 54 }, thrust = { 20, 48 },
        speed = 1.5, reach = 1.1, weight = 10, health = 6000, value = 40000,
        effects = {
            { id = 'Sanctuary', magnitudeMin = 20, magnitudeMax = 20 },
            { id = 'ResistShock', magnitudeMin = 30, magnitudeMax = 30 },
        },
    },
    -- The Great Houses' lightsabers, on the swords their people carry; some of
    -- each House's guards bear them. Hlaalu's is a duellist's needle: quick,
    -- long, light of touch.
    hlaalusaber = {
        template = 'steel saber',
        type = Weapon.TYPE.LongBladeOneHand,
        name = 'Hlaalu Lightsaber',
        model = 'meshes/jediwind/sabers/hlaalusaber.ffc61a.jwsaber',
        chop = { 10, 30 }, slash = { 12, 32 }, thrust = { 12, 34 },
        speed = 1.75, reach = 1.25, weight = 4, health = 4000, value = 7000,
    },
    -- Redoran's is a warrior's: short, thick and heavy-handed.
    redoransaber = {
        template = 'chitin shortsword',
        type = Weapon.TYPE.LongBladeOneHand,
        name = 'Redoran Lightsaber',
        model = 'meshes/jediwind/sabers/redoransaber.ff4a12.jwsaber',
        chop = { 16, 42 }, slash = { 16, 42 }, thrust = { 12, 32 },
        speed = 1.3, reach = 1.05, weight = 6, health = 5000, value = 7000,
    },
    -- Telvanni's is wizard-made and not quite safe: violet, with lightning.
    telvannisaber = {
        template = 'ebony shortsword',
        type = Weapon.TYPE.LongBladeOneHand,
        name = 'Telvanni Lightsaber',
        model = 'meshes/jediwind/sabers/telvannisaber.8a3cff.unstable-d9b3ff.jwsaber',
        chop = { 14, 38 }, slash = { 14, 38 }, thrust = { 12, 32 },
        speed = 1.5, reach = 1.1, weight = 5, health = 4000, value = 9000,
    },
    -- Indoril's is the Temple's: an orthodox blue blade on an ebony longsword's
    -- handle; some Ordinators bear it.
    indorilsaber = {
        template = 'ebony longsword',
        type = Weapon.TYPE.LongBladeOneHand,
        name = 'Indoril Lightsaber',
        model = 'meshes/jediwind/sabers/indorilsaber.3c8cff.jwsaber',
        chop = { 15, 40 }, slash = { 15, 40 }, thrust = { 12, 34 },
        speed = 1.45, reach = 1.15, weight = 6, health = 5000, value = 9500,
    },
    -- Dres's is a slaver's: short, green and very quick. House Dres has no
    -- people on Vvardenfell; one lies in the Suran Slave Market.
    dressaber = {
        template = 'iron saber',
        type = Weapon.TYPE.LongBladeOneHand,
        name = 'Dres Lightsaber',
        model = 'meshes/jediwind/sabers/dressaber.37d67a.jwsaber',
        chop = { 10, 28 }, slash = { 12, 30 }, thrust = { 8, 24 },
        speed = 1.9, reach = 0.9, weight = 3, health = 4000, value = 6500,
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

local iconDirectory = 'icons/jediwind/sabers/'
local bladeColours = { blue = true, green = true, red = true, orange = true, yellow = true, purple = true }

-- Starwind has a skill for lightsabers: Blunt Weapon under another name
-- ("Lightsabers"). There Jediwind's own sabers are weapons of that skill, as
-- Starwind's are.
local lightsaberSkill = string.lower(tostring(core.getGMST('sSkillBluntweapon'))):find('saber', 1, true) ~= nil
local saberSkill = lightsaberSkill and 'BluntWeapon' or 'LongBlade'
local skillTypes = lightsaberSkill and {
    [Weapon.TYPE.LongBladeOneHand] = Weapon.TYPE.BluntOneHand,
    [Weapon.TYPE.SpearTwoWide] = Weapon.TYPE.BluntTwoWide,
} or {}

local function makeRecord(kind, name, model, icon, enchant)
    local record = world.createRecord(Weapon.createRecordDraft({
        template = Weapon.record(kind.template),
        name = name,
        model = model,
        icon = icon,
        enchant = enchant,
        isMagical = enchant and true or nil,
        type = not kind.ownType and skillTypes[kind.type] or kind.type,
        chopMinDamage = kind.chop[1], chopMaxDamage = kind.chop[2],
        slashMinDamage = kind.slash[1], slashMaxDamage = kind.slash[2],
        thrustMinDamage = kind.thrust[1], thrustMaxDamage = kind.thrust[2],
        speed = kind.speed, reach = kind.reach, weight = kind.weight,
        health = kind.health, value = kind.value,
    }))
    return record.id
end

--- Whether the record of `id` in `store` still has that model (its file name
--- says what it is; a record from an older version is made again).
local function hasModel(record, model)
    if not record then
        return false
    end
    local file = model:match('[^/]+$'):lower()
    return record.model:lower():sub(-#file) == file
end

--- The constant enchantment of a list of crystalrules effects (one record per
--- list), or nil for none.
local function effectsEnchant(effects)
    if #effects == 0 then
        return nil
    end
    local key = 'enchant.' .. crystals.effectsKey(effects)
    if recordIds[key] and core.magic.enchantments.records[recordIds[key]] then
        return recordIds[key]
    end
    local list = {}
    for _, e in ipairs(effects) do
        list[#list + 1] = {
            id = e.id, affectedAttribute = e.attribute, affectedSkill = e.skill,
            magnitudeMin = e.magnitude, magnitudeMax = e.magnitude,
        }
    end
    recordIds[key] = world.createRecord(core.magic.enchantments.createRecordDraft({
        type = core.magic.ENCHANTMENT_TYPE.ConstantEffect,
        effects = list,
    })).id
    return recordIds[key]
end

local starwindIcons = nil

--- The icon Starwind has for a saber of its own with another crystal, or nil.
local function starwindIcon(hilt, crystal)
    if not starwindIcons then
        starwindIcons = {}
        for _, record in ipairs(Weapon.records) do
            local now = not recordIds['source.' .. record.id] and crystals.parseModel(record.model)
            -- Not those Starwind left without a name (or an icon that exists), nor its spears (icons of other colours).
            if now and crystals.isMeshHilt(now.hilt) and record.name ~= '' and vfs.fileExists(record.icon)
                and record.type ~= Weapon.TYPE.SpearTwoWide then
                for _, key in ipairs(starwind.iconKeys(now.hilt, now.crystal)) do
                    starwindIcons[key] = starwindIcons[key] or record.icon
                end
            end
        end
    end
    for _, key in ipairs(starwind.iconKeys(hilt, crystal)) do
        if starwindIcons[key] then
            return starwindIcons[key]
        end
    end
    return nil
end

--- The saber record a saber of another mod's hilt was made from: its own, unless it was modified.
local function sourceOf(recordId, hilt)
    return crystals.isMeshHilt(hilt) and (recordIds['source.' .. recordId] or recordId) or nil
end

--- customRecord for a hilt mesh of another mod's (Starwind's); config.source
--- is the saber record it came as. With its own crystal and no lens it is that
--- record again.
local function meshHiltRecord(config)
    local source = config.source and Weapon.records[config.source]
    local hilt = source and crystals.hiltOfRecord(source)
    local saber = hilt and crystals.saber(config, hilt)
    if not saber then
        return nil
    end
    if config.crystal == hilt.crystal and (config.lens or 'none') == 'none' then
        return source.id
    end
    local icon = config.crystal == hilt.crystal and source.icon or starwindIcon(config.hilt, config.crystal) or saber.icon
    local key = 'custom.' .. crystals.key(config)
    local cached = recordIds[key] and Weapon.record(recordIds[key])
    if cached and hasModel(cached, saber.model) and cached.icon == icon and cached.name == saber.name then
        return cached.id
    end
    recordIds[key] = makeRecord({
        template = source.id, type = source.type, ownType = true, -- of the skill it came with
        chop = saber.chop, slash = saber.slash, thrust = saber.thrust,
        speed = saber.speed, reach = saber.reach, weight = saber.weight,
        health = saber.health, value = saber.value,
    }, saber.name, saber.model, icon, effectsEnchant(saber.effects) or '')
    recordIds['source.' .. recordIds[key]] = source.id
    return recordIds[key]
end

--- Record id of the saber of a hilt (a Jedi Academy saber definition), a
--- crystal and a lens (scripts/jediwind/crystalrules.lua): { hilt, crystal,
--- lens }. One record per combination, made on first use; nil if there is no
--- such crystal or lens.
local function customRecord(config)
    if crystals.isMeshHilt(config.hilt) then
        return meshHiltRecord(config)
    end
    local saber = crystals.saber(config)
    if not saber then
        return nil
    end
    local key = 'custom.' .. crystals.key(config)
    local cached = recordIds[key] and Weapon.record(recordIds[key])
    if cached and hasModel(cached, saber.model) and cached.icon == saber.icon then
        return cached.id
    end
    local kind = kinds[saber.kind]
    recordIds[key] = makeRecord({
        template = kind.template, type = kind.type,
        chop = saber.chop, slash = saber.slash, thrust = saber.thrust,
        speed = saber.speed, reach = saber.reach, weight = saber.weight,
        health = saber.health, value = saber.value,
    }, saber.name, saber.model, saber.icon, effectsEnchant(saber.effects))
    return recordIds[key]
end

local function giveCustom(actor, config)
    local id = customRecord(config)
    if not id then
        error('Jediwind: no saber of ' .. tostring(config.hilt) .. ', ' .. tostring(config.crystal) .. ', ' .. tostring(config.lens))
    end
    local item = world.createObject(id, 1)
    item:moveInto(types.Actor.inventory(actor))
    return item
end

--- Record id of a saber part as an item: kind 'crystal' or 'lens' and its id
--- (crystalrules), or nil. One miscellaneous item record each.
local function partRecord(kind, id)
    local part = crystals.part(kind, id)
    if not part then
        return nil
    end
    local key = 'part.' .. kind .. '.' .. id
    local cached = recordIds[key] and Misc.record(recordIds[key])
    if cached and hasModel(cached, part.model) and cached.icon == part.icon then
        return cached.id
    end
    recordIds[key] = world.createRecord(Misc.createRecordDraft({
        name = part.name, model = part.model, icon = part.icon, weight = part.weight, value = part.value,
    })).id
    return recordIds[key]
end

--- A saber part in an inventory: Jediwind's own item, or another mod's that serves as one; or nil.
local function findPart(inventory, kind, id)
    local own = inventory:find(partRecord(kind, id))
    if own then
        return own
    end
    for _, item in ipairs(inventory:getAll(Misc)) do
        local itemKind, itemId = crystals.partOfModel(Misc.record(item).model)
        if itemKind == kind and itemId == id then
            return item
        end
    end
    return nil
end

local function givePart(actor, kind, id, count)
    local record = partRecord(kind, id)
    if not record then
        error('Jediwind: no ' .. tostring(kind) .. ' named ' .. tostring(id))
    end
    local item = world.createObject(record, count or 1)
    item:moveInto(types.Actor.inventory(actor))
    return item
end

--- Record id of a holocron: 'jedi' or 'sith' (scripts/jediwind/holocronrules.lua), or nil.
local function holocronRecord(kind)
    local holocron = holocrons.holocrons[kind]
    if not holocron then
        return nil
    end
    local key = 'holocron.' .. kind
    local cached = recordIds[key] and Misc.record(recordIds[key])
    if cached and hasModel(cached, holocron.model) and cached.icon == holocron.icon then
        return cached.id
    end
    recordIds[key] = world.createRecord(Misc.createRecordDraft({
        name = holocron.name, model = holocron.model, icon = holocron.icon,
        weight = holocron.weight, value = holocron.value,
    })).id
    return recordIds[key]
end

local function giveHolocron(actor, kind, count)
    local record = holocronRecord(kind)
    if not record then
        error('Jediwind: no holocron named ' .. tostring(kind))
    end
    local item = world.createObject(record, count or 1)
    item:moveInto(types.Actor.inventory(actor))
    return item
end

--- The item a find of holocronrules is, made in `inventory` (a container's or an actor's).
local function putFind(inventory, find)
    local record = find.kind == 'holocron' and holocronRecord(find.id) or partRecord(find.kind, find.id)
    if not record then
        return nil
    end
    local item = world.createObject(record, 1)
    item:moveInto(inventory)
    return item
end

--- Changes the crystal or the lens of a saber an actor carries (the Saber
--- tab: scripts/jediwind/saberbench.lua). e: actor, item (the saber), crystal
--- and lens (the ones wanted; nil: as it is), rite (the crystal itself
--- changes: attuned, bled or healed; no crystal is taken or given), equip.
--- A part put in is taken from the actor's inventory and the one it replaces
--- is given back. The saber is swapped for the new combination's and the
--- actor told (JediwindSaberModified; on failure with `failed`).
local function modifySaber(e)
    local actor, item = e.actor, e.item
    if not (actor and actor:isValid() and item and item:isValid() and item.count > 0
            and Weapon.objectIsInstance(item)) then
        return
    end
    local function fail(why)
        actor:sendEvent('JediwindSaberModified', { failed = why })
    end
    local inventory = types.Actor.inventory(actor)
    if item.parentContainer ~= actor then
        return fail('gone')
    end
    local now = crystals.parseModel(Weapon.record(item).model)
    if not now then
        return fail('sealed')
    end
    local wanted = { hilt = now.hilt, crystal = now.crystal, lens = now.lens, source = sourceOf(item.recordId, now.hilt) }
    local taken, given = {}, {}
    if e.crystal and e.crystal ~= now.crystal and crystals.crystals[e.crystal] then
        if not e.rite then
            local part = findPart(inventory, 'crystal', e.crystal)
            if not part then
                return fail('missing')
            end
            taken[#taken + 1] = part
            given[#given + 1] = { 'crystal', now.crystal }
        end
        wanted.crystal = e.crystal
    end
    if e.lens and e.lens ~= now.lens and crystals.lenses[e.lens] then
        if e.lens ~= 'none' then
            local part = findPart(inventory, 'lens', e.lens)
            if not part then
                return fail('missing')
            end
            taken[#taken + 1] = part
        end
        if now.lens ~= 'none' then
            given[#given + 1] = { 'lens', now.lens }
        end
        wanted.lens = e.lens
    end
    if wanted.crystal == now.crystal and wanted.lens == now.lens then
        return fail('same')
    end
    if not customRecord(wanted) then
        return fail('unknown')
    end
    local saber = giveCustom(actor, wanted)
    -- The blade is new; the hilt is as worn as it was.
    local worn = types.Item.itemData(item).condition
    if worn then
        types.Item.itemData(saber).condition = math.min(worn, Weapon.record(saber).health)
    end
    item:remove(1)
    for _, part in ipairs(taken) do
        part:remove(1)
    end
    for _, part in ipairs(given) do
        givePart(actor, part[1], part[2])
    end
    actor:sendEvent('JediwindSaberModified', {
        item = saber, equip = e.equip, crystal = wanted.crystal, lens = wanted.lens,
        was = now, rite = e.rite,
    })
end

local function saberRecord(saber, colour)
    saber = string.lower(saber)
    colour = colour and string.lower(colour) or ''
    -- A colour a crystal gives: the saber of that crystal, with its gift.
    if crystals.crystals[colour] and colour ~= 'clear' and saber:match('^[%w_]+$') then
        local custom = customRecord({ hilt = saber, crystal = colour, lens = 'none' })
        if custom then
            return custom
        end
    end
    local shape = kindOf(saber)
    local icon = iconDirectory .. shape .. '_' .. (bladeColours[colour] and colour or 'blue') .. '.png'
    local key = saber .. '.' .. colour
    local cached = recordIds[key] and Weapon.record(recordIds[key])
    if cached and cached.icon == icon then
        return cached.id
    end
    local kind = kinds[shape]
    local model = 'meshes/jediwind/sabers/' .. saber .. (colour ~= '' and ('.' .. colour) or '') .. '.jwsaber'
    local name = kind.name
    if colour ~= '' then
        name = name .. ' (' .. colour:sub(1, 1):upper() .. colour:sub(2) .. ')'
    end
    recordIds[key] = makeRecord(kind, name, model, icon)
    return recordIds[key]
end

--- The unstable sabers' enchantment: Fortify Long Blade 20 (the saber skill's), constant (one record).
local function unstableEnchant()
    if recordIds.unstableEnchant and core.magic.enchantments.records[recordIds.unstableEnchant] then
        return recordIds.unstableEnchant
    end
    local enchant = world.createRecord(core.magic.enchantments.createRecordDraft({
        type = core.magic.ENCHANTMENT_TYPE.ConstantEffect,
        effects = {
            { id = 'FortifySkill', affectedSkill = saberSkill,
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
    local icon = iconDirectory .. 'prism.png'
    local key = 'prism.' .. hex .. (arc and ('.' .. arc) or '')
    local cached = recordIds[key] and Weapon.record(recordIds[key])
    if cached and cached.icon == icon then
        return cached.id
    end
    if arc then
        local kind = kinds.unstable
        recordIds[key] = makeRecord(kind, prism.unstableName, prism.model(hex, arc), icon, unstableEnchant())
    else
        recordIds[key] = makeRecord(kinds.single, prism.name, prism.model(hex), icon)
    end
    return recordIds[key]
end

local function unstableSaberRecord()
    local cached = recordIds.unstable and Weapon.record(recordIds.unstable)
    if cached then
        return cached.id
    end
    local kind = kinds.unstable
    recordIds.unstable = makeRecord(kind, kind.name, 'meshes/jediwind/sabers/single_1.red.unstable.jwsaber',
        iconDirectory .. 'single_red.png', unstableEnchant())
    return recordIds.unstable
end

--- Bathax's Hateblade's enchantment, constant: its hate strengthens the arm
--- and sours the bearer (one record).
local function hatebladeEnchant()
    if recordIds.hatebladeEnchant and core.magic.enchantments.records[recordIds.hatebladeEnchant] then
        return recordIds.hatebladeEnchant
    end
    local enchant = world.createRecord(core.magic.enchantments.createRecordDraft({
        type = core.magic.ENCHANTMENT_TYPE.ConstantEffect,
        effects = {
            { id = 'FortifySkill', affectedSkill = saberSkill, magnitudeMin = 25, magnitudeMax = 25 },
            { id = 'FortifyAttribute', affectedAttribute = 'Strength', magnitudeMin = 20, magnitudeMax = 20 },
            { id = 'DrainAttribute', affectedAttribute = 'Personality', magnitudeMin = 30, magnitudeMax = 30 },
        },
    }))
    recordIds.hatebladeEnchant = enchant.id
    return enchant.id
end

--- Record id of the Daedric Hatesaber, or with `unique` of Bathax's
--- Hateblade (one record each, made on first use; the icon is the Daedric
--- longsword's, from the user's own data).
local function hatesaberRecord(unique)
    local key = unique and 'hateblade' or 'hatesaber'
    local kind = kinds[key]
    local cached = recordIds[key] and Weapon.record(recordIds[key])
    -- Made again if the model has changed since the save (the file name says how it looks).
    local file = kind.model:match('[^/]+$')
    if cached and cached.model:lower():sub(-#file) == file then
        return cached.id
    end
    recordIds[key] = makeRecord(kind, kind.name, kind.model, nil, unique and hatebladeEnchant() or nil)
    return recordIds[key]
end

local function giveHatesaber(actor, unique)
    local item = world.createObject(hatesaberRecord(unique), 1)
    item:moveInto(types.Actor.inventory(actor))
    return item
end

--- Record id of one of Jediwind's own sabers on a Morrowind sword's handle:
--- 'moonsaber', 'phaseblade', 'hlaalusaber', 'redoransaber', 'telvannisaber',
--- 'indorilsaber' or 'dressaber' (also 'hatesaber', 'hateblade'); nil for any other name
--- or where the sword it is made on is not in the game (not Morrowind). One
--- record each, made on first use and again when its model has changed; the
--- icon is the sword's, from the user's own data.
local function swordSaberRecord(name)
    if name == 'hatesaber' or name == 'hateblade' then
        return hatesaberRecord(name == 'hateblade')
    end
    local kind = kinds[name]
    if not (kind and kind.model and Weapon.records[kind.template]) then
        return nil
    end
    local cached = recordIds[name] and Weapon.record(recordIds[name])
    if hasModel(cached, kind.model) then
        return cached.id
    end
    local enchant = nil
    if kind.effects then
        enchant = world.createRecord(core.magic.enchantments.createRecordDraft({
            type = core.magic.ENCHANTMENT_TYPE.ConstantEffect,
            effects = kind.effects,
        })).id
    end
    recordIds[name] = makeRecord(kind, kind.name, kind.model, nil, enchant)
    return recordIds[name]
end

local function giveSwordSaber(actor, name)
    local id = swordSaberRecord(name)
    if not id then
        error('Jediwind: no sword hilt saber named ' .. tostring(name))
    end
    local item = world.createObject(id, 1)
    item:moveInto(types.Actor.inventory(actor))
    return item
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
        --- Record id of the Daedric Hatesaber; of Bathax's Hateblade with `unique`.
        hatesaberRecord = hatesaberRecord,
        --- Creates a Daedric Hatesaber (or Bathax's Hateblade) in the actor's inventory.
        giveHatesaber = giveHatesaber,
        --- Record id of a saber on a Morrowind sword's handle: 'moonsaber', 'phaseblade',
        -- 'hlaalusaber', 'redoransaber', 'telvannisaber', 'indorilsaber', 'dressaber'.
        swordSaberRecord = swordSaberRecord,
        --- Creates one in the actor's inventory: I.Jediwind.giveSwordSaber(world.players[1], 'moonsaber')
        giveSwordSaber = giveSwordSaber,
        --- Record id of the saber of { hilt, crystal, lens } (scripts/jediwind/crystalrules.lua).
        customRecord = customRecord,
        --- Creates that saber in the actor's inventory:
        -- I.Jediwind.giveCustom(world.players[1], { hilt = 'single_2', crystal = 'white', lens = 'needle' })
        giveCustom = giveCustom,
        --- Record id of a saber part's item: kind 'crystal' or 'lens', and its id.
        partRecord = partRecord,
        --- Creates saber parts in the actor's inventory:
        -- I.Jediwind.givePart(world.players[1], 'crystal', 'clear')
        -- I.Jediwind.givePart(world.players[1], 'lens', 'wide')
        givePart = givePart,
        --- Record id of a holocron: 'jedi' or 'sith'.
        holocronRecord = holocronRecord,
        --- Creates holocrons in the actor's inventory: I.Jediwind.giveHolocron(world.players[1], 'jedi')
        giveHolocron = giveHolocron,
        --- Makes the item of a find ({ kind = 'holocron' | 'crystal' | 'lens', id }) in an inventory.
        putFind = putFind,
    },
    eventHandlers = {
        JediwindModifySaber = modifySaber,
        JediwindGiveFind = function(e)
            if e.actor and e.actor:isValid() and e.find then
                putFind(types.Actor.inventory(e.actor), e.find)
            end
        end,
        JediwindHolocronSpent = function(e)
            -- The player's script studied it (scripts/jediwind/holocron.lua).
            local item = e.item
            if item and item:isValid() and item.count > 0 and holocrons.kindOfModel(Misc.record(item).model) then
                item:remove(1)
            end
        end,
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
            return { recordIds = recordIds, saberSkill = saberSkill }
        end,
        onLoad = function(data)
            recordIds = (data and data.recordIds) or {}
            starwindIcons = nil
            if (data and data.saberSkill or 'LongBlade') ~= saberSkill then
                -- Sabers made before are of another skill: those there are stay so, new ones are made afresh.
                local kept = {}
                for key, id in pairs(recordIds) do
                    if key == 'gaveUnstablePrism' or key:sub(1, 7) == 'source.' then
                        kept[key] = id
                    end
                end
                recordIds = kept
            end
        end,
    },
}
