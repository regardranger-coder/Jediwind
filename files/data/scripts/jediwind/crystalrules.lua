-- Jediwind: saber crystals and focusing lenses, the rules. Pure Lua with no
-- game API, so that components-tests can run it
-- (apps/components_tests/jediwind/testcrystals.cpp).
--
-- A lightsaber is a hilt, a crystal and a focusing lens:
--   the crystal gives the blade its colour and the wielder its gift (a
--   constant enchantment on the saber);
--   the lens gives the blade its form: standard, unstable (crackling), a long
--   thin needle, a thick great blade or a short shoto, with its own damage,
--   speed and reach.
-- All of it is told by the saber's model path, which the engine reads
-- (components/jediwind/saber/saberloader):
--     meshes/jediwind/sabers/<hilt>.<colour>[.<form>][.unstable[-<rrggbb>]].jwsaber
-- so a saber needs no other record of what is in it.
--
-- Kyber crystals are found colourless. Attuned, one bonds with its wielder and
-- takes a colour from who they are: blue for the fighter, green for the
-- adept, yellow for the quick and watchful, purple for one who has walked far
-- down both sides. One who walks the dark side cannot bond with a crystal:
-- it bleeds, red. Anyone leaning to the dark can bleed a crystal; one leaning
-- to the light can heal a bled crystal, and it comes back white.
--
-- scripts/jediwind/sabers.lua (global) makes the records and swaps the items;
-- scripts/jediwind/saberbench.lua (player) is the inventory's Saber tab.

local M = {}

M.saberDirectory = 'meshes/jediwind/sabers/'
M.propDirectory = 'meshes/jediwind/props/'
M.iconDirectory = 'icons/jediwind/items/'

-- Effects are Morrowind magic effects, constant while the saber is held:
-- { id, magnitude, attribute or skill }.
local function attribute(id, name, magnitude)
    return { id = id, attribute = name, magnitude = magnitude }
end

--- The crystals. `blade` is the colour in the saber's model path, `hex` the
--- colour of the crystal itself (its item, the Saber tab), `damage` a factor on
--- the saber's damage, `kyber` whether it can be bled and healed.
M.crystals = {
    clear = {
        name = 'Kyber Crystal', blade = 'aab6c4', hex = 'aab6c4', kyber = true, damage = 0.85, value = 400,
        effects = {},
    },
    blue = {
        name = 'Kyber Crystal (Blue)', blade = 'blue', hex = '2666ff', kyber = true, damage = 1, value = 900,
        effects = { { id = 'FortifyAttack', magnitude = 10 }, attribute('FortifyAttribute', 'Endurance', 10) },
    },
    green = {
        name = 'Kyber Crystal (Green)', blade = 'green', hex = '33ff33', kyber = true, damage = 1, value = 900,
        effects = { attribute('FortifyAttribute', 'Willpower', 10), { id = 'FortifySkill', skill = 'Mysticism', magnitude = 10 } },
    },
    yellow = {
        name = 'Kyber Crystal (Yellow)', blade = 'yellow', hex = 'fff226', kyber = true, damage = 1, value = 1100,
        effects = { attribute('FortifyAttribute', 'Agility', 10), attribute('FortifyAttribute', 'Speed', 10) },
    },
    purple = {
        name = 'Kyber Crystal (Purple)', blade = 'purple', hex = 'b233ff', kyber = true, damage = 1.05, value = 1800,
        effects = { attribute('FortifyAttribute', 'Strength', 10), attribute('FortifyAttribute', 'Willpower', 10) },
    },
    orange = {
        name = 'Kyber Crystal (Orange)', blade = 'orange', hex = 'ff800d', kyber = true, damage = 1, value = 1100,
        effects = { { id = 'FortifyFatigue', magnitude = 30 }, { id = 'ResistFire', magnitude = 25 } },
    },
    red = {
        name = 'Bled Kyber Crystal', blade = 'red', hex = 'ff261a', kyber = true, damage = 1.2, value = 1200,
        effects = { attribute('FortifyAttribute', 'Strength', 15), attribute('DrainAttribute', 'Personality', 10) },
    },
    white = {
        name = 'Purified Kyber Crystal', blade = 'ffffff', hex = 'ffffff', kyber = true, damage = 1, value = 2500,
        effects = { attribute('FortifyAttribute', 'Willpower', 10), attribute('FortifyAttribute', 'Personality', 10),
            { id = 'ResistMagicka', magnitude = 15 } },
    },
    void = {
        name = 'Void Crystal', blade = 'void', hex = '30283c', kyber = false, damage = 1.1, value = 3000,
        effects = { { id = 'Chameleon', magnitude = 15 } },
    },
}
M.crystalOrder = { 'clear', 'blue', 'green', 'yellow', 'purple', 'orange', 'red', 'white', 'void' }

--- The lenses. `form` and `unstable` go into the model path; `damage`, `speed`
--- and `reach` are factors on the saber's; `prefix` goes before the saber's name.
M.lenses = {
    none = { name = 'Standard Emitter', hex = 'c0d8f2', damage = 1, speed = 1, reach = 1, value = 0, effects = {} },
    cracked = {
        name = 'Cracked Focusing Lens', hex = 'ff5a2a', unstable = true, prefix = 'Unstable',
        damage = 1.35, speed = 1, reach = 1, value = 1500, effects = {},
    },
    needle = {
        name = 'Needle Lens', hex = '9fe8ff', form = 'rapier', prefix = 'Needle',
        damage = 0.85, speed = 1.12, reach = 1.2, value = 1200, effects = {},
    },
    wide = {
        name = 'Wide-Aperture Lens', hex = 'ffd060', form = 'broad', prefix = 'Great',
        damage = 1.3, speed = 0.85, reach = 1.05, value = 1200, effects = {},
    },
    shoto = {
        name = 'Shoto Lens', hex = '8cffb0', form = 'shoto', prefix = 'Shoto',
        damage = 0.8, speed = 1.25, reach = 0.7, value = 1000,
        effects = { { id = 'Sanctuary', magnitude = 10 } },
    },
}
M.lensOrder = { 'none', 'cracked', 'needle', 'wide', 'shoto' }

--- The two kinds of hilt: a single saber (a one-handed long blade) and a
--- `dual_*` staff (a spear). The numbers the items had before crystals.
M.hilts = {
    single = {
        name = 'Lightsaber', chop = { 12, 34 }, slash = { 12, 34 }, thrust = { 10, 28 },
        speed = 1.5, reach = 1.1, weight = 3, health = 4000, value = 6000,
    },
    staff = {
        name = 'Saberstaff', chop = { 14, 38 }, slash = { 14, 38 }, thrust = { 12, 32 },
        speed = 1.4, reach = 1.6, weight = 5, health = 4000, value = 9000,
    },
}

--- Sabers of Jediwind's own whose crystals cannot be reached (those on a Morrowind sword's handle).
local sSealedHilts = {
    hatesaber = true, hateblade = true, moonsaber = true, phaseblade = true,
    hlaalusaber = true, redoransaber = true, telvannisaber = true, indorilsaber = true, dressaber = true,
}

function M.hiltKind(hilt)
    if string.sub(hilt, 1, 5) == 'dual_' then
        return 'staff'
    end
    return 'single'
end

--- Whether a hilt is another mod's mesh (Starwind's: "lg/weapon/l_bl_cl", in
--- meshes/ and without its .nif), not a Jedi Academy saber definition.
function M.isMeshHilt(hilt)
    return type(hilt) == 'string' and hilt:find('/', 1, true) ~= nil
end

local function isHilt(hilt)
    if type(hilt) ~= 'string' then
        return false
    end
    if M.isMeshHilt(hilt) then
        return hilt:match('^[%w_%- /]+$') ~= nil and not hilt:find('//', 1, true)
            and hilt:sub(1, 1) ~= '/' and hilt:sub(-1) ~= '/'
    end
    return hilt:match('^[%w_]+$') ~= nil
end

local function isHex(text)
    return type(text) == 'string' and #text == 6 and text:match('^%x+$') ~= nil
end

local crystalOfBlade = {}
for id, crystal in pairs(M.crystals) do
    crystalOfBlade[crystal.blade] = id
end

--- The lens with that form and unstable or not, or nil.
local function lensOf(form, unstable)
    for id, lens in pairs(M.lenses) do
        if (lens.form or '') == (form or '') and (lens.unstable or false) == (unstable or false) then
            return id
        end
    end
    return nil
end

--- The colour of a cracked lens's lightning on that crystal's blade: nil for
--- the engine's own red and orange (a bled crystal's), else the crystal's own.
local function arcColour(crystalId)
    if crystalId == 'red' then
        return nil
    end
    if crystalId == 'void' then
        return 'ffffff'
    end
    return M.crystals[crystalId].hex
end

--- The model path of the saber of that hilt, crystal and lens, or nil.
function M.model(config)
    local crystal = M.crystals[config.crystal]
    local lens = M.lenses[config.lens or 'none']
    if not (crystal and lens and isHilt(config.hilt)) then
        return nil
    end
    local path = M.saberDirectory .. string.lower(config.hilt) .. '.' .. crystal.blade
    if lens.form then
        path = path .. '.' .. lens.form
    end
    if lens.unstable then
        local arc = arcColour(config.crystal)
        path = path .. '.unstable' .. (arc and ('-' .. arc) or '')
    end
    return path .. '.jwsaber'
end

--- What a saber's model path tells: { hilt, crystal, lens }, or nil and why
--- not: 'notSaber' (no saber model), 'sealed' (a saber of Jediwind's own on a
--- sword's handle) or 'prism' (a Prismsaber, or any blade of a colour no
--- crystal gives).
function M.parseModel(path)
    if type(path) ~= 'string' then
        return nil, 'notSaber'
    end
    local name = string.lower(path):gsub('\\', '/'):match('jediwind/sabers/(.+)%.jwsaber$')
    if not name then
        return nil, 'notSaber'
    end
    local parts = {}
    for part in name:gmatch('[^.]+') do
        parts[#parts + 1] = part
    end
    local hilt = parts[1]
    if not hilt then
        return nil, 'notSaber'
    end
    if sSealedHilts[hilt] then
        return nil, 'sealed'
    end
    local last = #parts
    local unstable = false
    if last > 1 and (parts[last] == 'unstable' or (parts[last]:sub(1, 9) == 'unstable-' and isHex(parts[last]:sub(10)))) then
        unstable = true
        last = last - 1
    end
    -- An everyday saber (heavy, light or mixed: scripts/jediwind/vanillasabers.lua) is a weapon of
    -- Morrowind's under another name, with that weapon's enchantment and script: nothing to rebuild.
    if last > 1 and (parts[last] == 'heavy' or parts[last] == 'light' or parts[last] == 'mixed') then
        return nil, 'sealed'
    end
    local form = nil
    if last > 1 and (parts[last] == 'rapier' or parts[last] == 'broad' or parts[last] == 'shoto') then
        form = parts[last]
        last = last - 1
    end
    if last > 2 then
        return nil, 'notSaber'
    end
    -- A saber with no colour named has its definition's: the engine's blue for most.
    local crystal = last == 2 and crystalOfBlade[parts[2]] or (last == 1 and 'blue' or nil)
    if not crystal then
        return nil, 'prism'
    end
    local lens = lensOf(form, unstable)
    if not lens then
        return nil, 'prism' -- a form and lightning at once: no lens gives both
    end
    return { hilt = hilt, crystal = crystal, lens = lens }
end

--- A key for a saber's parts ("single_1/blue/none"). Several of another mod's
--- sabers may share a hilt mesh: `config.source`, the record a saber was made
--- from, stands for the hilt then.
function M.key(config)
    return string.lower(config.source or config.hilt) .. '/' .. config.crystal .. '/' .. (config.lens or 'none')
end

local function round(x)
    return math.floor(x + 0.5)
end

--- The effects of a crystal and a lens together (the saber's enchantment).
function M.effects(config)
    local result = {}
    for _, source in ipairs { M.crystals[config.crystal], M.lenses[config.lens or 'none'] } do
        for _, effect in ipairs(source.effects) do
            result[#result + 1] = effect
        end
    end
    return result
end

--- A key naming a list of effects (one enchantment record per key); '' for none.
function M.effectsKey(effects)
    local parts = {}
    for _, e in ipairs(effects) do
        parts[#parts + 1] = e.id .. ':' .. (e.attribute or e.skill or '') .. ':' .. e.magnitude
    end
    return table.concat(parts, ',')
end

local sColourNames = {
    blue = 'Blue', green = 'Green', yellow = 'Yellow', purple = 'Purple', orange = 'Orange',
    red = 'Red', white = 'White', void = 'Void', clear = 'Unattuned',
}

--- The name of the crystal's colour ("Blue", "Unattuned").
function M.colourName(crystalId)
    return sColourNames[crystalId]
end

--- A hilt of another mod's as M.hilts has Jediwind's own: what its saber
--- record (a weapon record on a hilt mesh, as it came, with no lens) would be
--- without what its crystal does. `crystal` is the one it came with. Nil for
--- any other record.
function M.hiltOfRecord(record)
    local config = M.parseModel(record.model)
    if not (config and M.isMeshHilt(config.hilt)) then
        return nil
    end
    local factor = M.crystals[config.crystal].damage
    local function range(least, most)
        return { round(least / factor), round(most / factor) }
    end
    return {
        kind = (record.type == 5 or record.type == 6) and 'staff' or 'single', -- wide two-handed blunt, spear
        name = record.name, crystal = config.crystal,
        chop = range(record.chopMinDamage, record.chopMaxDamage),
        slash = range(record.slashMinDamage, record.slashMaxDamage),
        thrust = range(record.thrustMinDamage, record.thrustMaxDamage),
        speed = record.speed, reach = record.reach, weight = record.weight, health = record.health,
        value = record.value,
    }
end

local sColourWords = { 'Blue', 'Green', 'Yellow', 'Purple', 'Orange', 'Red', 'Silver', 'White', 'Black', 'Dark' }

--- The name of another mod's saber with that crystal and lens: its own, with
--- the new colour in place of the old ("Guardian's Blue Lightsaber" becomes
--- "Guardian's Needle Green Lightsaber").
local function meshHiltName(hilt, crystalId, lens)
    local name = hilt.name
    if crystalId ~= hilt.crystal then
        local colour, swapped = sColourNames[crystalId], 0
        for _, word in ipairs(sColourWords) do
            if swapped == 0 then
                name, swapped = name:gsub('%f[%a]' .. word .. '%f[%A]', colour, 1)
            end
        end
        if swapped == 0 then
            name = name .. ' (' .. colour .. ')'
        end
    end
    if lens.prefix then
        local owner, rest = name:match("^(%a+'s)%s*(.+)$")
        name = owner and (owner .. ' ' .. lens.prefix .. ' ' .. rest) or (lens.prefix .. ' ' .. name)
    end
    return name
end

--- The saber item of that hilt, crystal and lens: its name, model, icon,
--- weapon numbers and effects, or nil. For a hilt mesh of another mod's,
--- `meshHilt` is that hilt (M.hiltOfRecord).
function M.saber(config, meshHilt)
    local model = M.model(config)
    if not model or (M.isMeshHilt(config.hilt) and not meshHilt) then
        return nil
    end
    local kind = meshHilt and meshHilt.kind or M.hiltKind(config.hilt)
    local hilt = meshHilt or M.hilts[kind]
    local crystal = M.crystals[config.crystal]
    local lens = M.lenses[config.lens or 'none']
    local damage = crystal.damage * lens.damage
    local function range(r)
        local least = math.max(1, round(r[1] * damage))
        return { least, math.max(least + 1, round(r[2] * damage)) }
    end
    local name = hilt.name
    if lens.prefix then
        name = lens.prefix .. ' ' .. name
    end
    return {
        kind = kind,
        name = meshHilt and meshHiltName(meshHilt, config.crystal, lens)
            or name .. ' (' .. sColourNames[config.crystal] .. ')',
        model = model,
        icon = 'icons/jediwind/sabers/' .. kind .. '_' .. config.crystal .. '.png',
        chop = range(hilt.chop), slash = range(hilt.slash), thrust = range(hilt.thrust),
        speed = round(hilt.speed * lens.speed * 100) / 100,
        reach = round(hilt.reach * lens.reach * 100) / 100,
        weight = hilt.weight,
        health = hilt.health,
        -- Another mod's saber was priced with its crystal in it.
        value = math.max(50, hilt.value + crystal.value + lens.value - (meshHilt and M.crystals[meshHilt.crystal].value or 0)),
        effects = M.effects(config),
    }
end

-------------------------------------------------------------------------------
-- The parts as items: miscellaneous items whose models the engine makes
-- (components/jediwind/props), told apart by those models.

--- The item of a part: kind 'crystal' or 'lens'. Nil for no such part, and
--- for the standard emitter, which is no item.
function M.part(kind, id)
    if kind == 'crystal' and M.crystals[id] then
        local crystal = M.crystals[id]
        return {
            name = crystal.name,
            model = M.propDirectory .. 'crystal.' .. crystal.hex .. '.jwprop',
            icon = M.iconDirectory .. 'crystal_' .. id .. '.png',
            weight = 0.2,
            value = crystal.value,
        }
    elseif kind == 'lens' and id ~= 'none' and M.lenses[id] then
        local lens = M.lenses[id]
        return {
            name = lens.name,
            model = M.propDirectory .. 'lens.' .. lens.hex .. '.jwprop',
            icon = M.iconDirectory .. 'lens_' .. id .. '.png',
            weight = 0.5,
            value = lens.value,
        }
    end
    return nil
end

--- Starwind Enhanced's crystals (meshes/swe/crystal<colour>.nif) fit sabers as Jediwind's do.
local sStarwindCrystals = {
    blue = 'blue', cyan = 'blue', green = 'green', yellow = 'yellow', orange = 'orange', purple = 'purple',
    violet = 'purple', red = 'red', silver = 'white', black = 'void',
}

--- The part an item's model is: 'crystal' or 'lens' and its id, or nil.
function M.partOfModel(path)
    if type(path) ~= 'string' then
        return nil
    end
    local starwind = string.lower(path):gsub('\\', '/'):match('swe/crystal(%a+)%.nif$')
    if starwind then
        local id = sStarwindCrystals[starwind]
        return id and 'crystal' or nil, id
    end
    local kind, hex = string.lower(path):gsub('\\', '/'):match('jediwind/props/(%a+)%.(%x+)%.jwprop$')
    if kind == 'crystal' then
        for id, crystal in pairs(M.crystals) do
            if crystal.hex == hex then
                return 'crystal', id
            end
        end
    elseif kind == 'lens' then
        for id, lens in pairs(M.lenses) do
            if id ~= 'none' and lens.hex == hex then
                return 'lens', id
            end
        end
    end
    return nil
end

-------------------------------------------------------------------------------
-- Bonding, bleeding, healing.

--- Force an attunement takes (all of it is spent).
M.attuneForce = 40
--- A crystal can be bled at this alignment rating or below, and a bled one
--- healed at `purifyRating` or above; each gives that many points of its side.
M.bleedRating = -25
M.purifyRating = 25
M.bleedPoints = 5
M.purifyPoints = 5
--- One who walks the dark side (this rating or below) cannot bond: the crystal bleeds.
M.darkRating = -75
--- Purple: this many points of each side at least.
M.bothSides = 40

--- What a wielder is, from their numbers: `guardian` (the fighter), `consular`
--- (the adept) and `sentinel` (the quick and watchful). `attributes` and
--- `skills` are tables of numbers by lower-case name; missing ones count as 0.
function M.callings(attributes, skills)
    local function a(name) return attributes[name] or 0 end
    local function best(...)
        local most = 0
        for _, name in ipairs { ... } do
            most = math.max(most, skills[name] or 0)
        end
        return most
    end
    return {
        guardian = a('strength') + a('endurance') + best('longblade', 'spear', 'bluntweapon', 'axe', 'block'),
        consular = a('willpower') + a('intelligence') + best('mysticism', 'restoration', 'alteration', 'illusion'),
        sentinel = a('agility') + a('speed') + best('sneak', 'acrobatics', 'security', 'shortblade', 'marksman'),
    }
end

--- The crystal a colourless kyber crystal becomes for its wielder: `who` holds
--- rating, light and dark (alignment), guardian, consular and sentinel
--- (callings). Ties go to blue, then green.
function M.bond(who)
    if (who.rating or 0) <= M.darkRating then
        return 'red'
    end
    if (who.light or 0) >= M.bothSides and (who.dark or 0) >= M.bothSides then
        return 'purple'
    end
    local guardian, consular, sentinel = who.guardian or 0, who.consular or 0, who.sentinel or 0
    if guardian >= consular and guardian >= sentinel then
        return 'blue'
    elseif consular >= sentinel then
        return 'green'
    end
    return 'yellow'
end

--- What can be done to the crystal in a saber: a list of { action = 'attune',
--- 'bleed' or 'purify', enabled, why } where `why` (when not enabled) is
--- 'force' (too little Force), 'light' (not far enough to the dark) or 'dark'
--- (not far enough to the light). `rating` is the alignment rating, `force`
--- the Force the wielder has.
function M.rites(crystalId, rating, force)
    local crystal = M.crystals[crystalId]
    local result = {}
    if not (crystal and crystal.kyber) then
        return result
    end
    rating = rating or 0
    if crystalId == 'clear' then
        local enough = (force or 0) >= M.attuneForce
        result[#result + 1] = { action = 'attune', enabled = enough, why = not enough and 'force' or nil }
    end
    if crystalId == 'red' then
        local can = rating >= M.purifyRating
        result[#result + 1] = { action = 'purify', enabled = can, why = not can and 'dark' or nil }
    else
        local can = rating <= M.bleedRating
        result[#result + 1] = { action = 'bleed', enabled = can, why = not can and 'light' or nil }
    end
    return result
end

-------------------------------------------------------------------------------
-- Words for the Saber tab.

local sEffectNames = {
    FortifyAttack = 'Fortify Attack', FortifyAttribute = 'Fortify', FortifySkill = 'Fortify',
    DrainAttribute = 'Drain', FortifyFatigue = 'Fortify Fatigue', ResistFire = 'Resist Fire',
    ResistMagicka = 'Resist Magicka', Chameleon = 'Chameleon', Sanctuary = 'Sanctuary',
}

--- "Fortify Willpower 10, Resist Magicka 15"; '' for no effects. `nameOf`
--- (optional) gives the game's own name of an attribute, skill or effect, nil
--- for one it does not know: Starwind calls Willpower Will and Mysticism
--- something else again.
function M.effectText(effects, nameOf)
    local parts = {}
    for _, e in ipairs(effects) do
        local what = e.attribute or e.skill
        local name = not what and nameOf and nameOf(e.id) or sEffectNames[e.id] or e.id
        what = what and nameOf and nameOf(what) or what
        parts[#parts + 1] = name .. (what and (' ' .. what) or '') .. ' ' .. e.magnitude
    end
    return table.concat(parts, ', ')
end

local function percent(label, factor, parts)
    local change = round((factor - 1) * 100)
    if change ~= 0 then
        parts[#parts + 1] = label .. ' ' .. (change > 0 and '+' or '') .. change .. '%'
    end
end

--- "Damage +35%, Speed -15%" for a crystal's or lens's factors; '' for none.
function M.factorText(part)
    local parts = {}
    percent('Damage', part.damage or 1, parts)
    percent('Speed', part.speed or 1, parts)
    percent('Reach', part.reach or 1, parts)
    return table.concat(parts, ', ')
end

--- Everything a part does, in a line: its factors and its effects.
function M.partText(part, nameOf)
    local factors, effects = M.factorText(part), M.effectText(part.effects or {}, nameOf)
    if factors ~= '' and effects ~= '' then
        return factors .. ', ' .. effects
    end
    return factors ~= '' and factors or effects
end

return M
