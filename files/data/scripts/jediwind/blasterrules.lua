-- Jediwind: blasters, the rules. Pure Lua with no game API, so that
-- components-tests can run it (apps/components_tests/jediwind/testblasters.cpp).
-- scripts/jediwind/blasters.lua (global) makes the items and hands them out.
--
-- A blaster is a weapon record whose model names a gun of the user's Jedi
-- Academy install (components/jediwind/saber/blastermodel.hpp). Both guns are
-- crossbows to Morrowind (held in the right hand, no drawing of a string) and
-- fire power cells, which are bolts. The engine holds them with Jedi
-- Academy's blaster poses, sends each shot off as a bolt of light, and lets a
-- lightsaber turn that bolt back.
--
-- People in the world who carry a bow or a crossbow get a blaster in its
-- place, of the same worth: the blaster takes the bow's damage, weight, value
-- and condition. Never a bow that a quest may send the player after: see
-- M.replaceable and M.plan.

local M = {}

--- Weapon types, as openmw.types.Weapon.TYPE numbers them.
M.TYPE = { bow = 9, crossbow = 10, arrow = 12, bolt = 13 }

M.pistolModel = 'meshes/jediwind/blasters/pistol.jwblaster'
M.rifleModel = 'meshes/jediwind/blasters/rifle.jwblaster'
M.cellModel = 'meshes/jediwind/props/cell.ff401a.jwprop'

local function gunModel(name)
    return 'meshes/jediwind/blasters/' .. name .. '.jwblaster'
end
local pistolIcon = 'icons/jediwind/items/blaster_pistol.png'
local rifleIcon = 'icons/jediwind/items/blaster_rifle.png'

--- The guns as items of their own (I.JediwindBlasters.giveBlaster): Jedi Academy's, each named as the
--- engine names it (components/jediwind/weapons/gun.hpp). `damage` is one bolt's; how a gun fires (how
--- fast, how many bolts, what its second trigger does) is the engine's business. `cells` is how many
--- power cells come with one.
M.kinds = {
    pistol = {
        name = 'Blaster Pistol', model = M.pistolModel, icon = 'icons/jediwind/items/blaster_pistol.png',
        damage = 12, speed = 1.6, weight = 3, value = 120, health = 600, enchantCapacity = 3,
    },
    rifle = {
        name = 'Blaster Rifle', model = M.rifleModel, icon = 'icons/jediwind/items/blaster_rifle.png',
        damage = 18, speed = 1.3, weight = 8, value = 220, health = 800, enchantCapacity = 5,
    },
    dl44 = {
        name = 'DL-44 Heavy Blaster Pistol', model = gunModel('dl44'), icon = pistolIcon,
        damage = 14, speed = 1.6, weight = 3, value = 180, health = 600, enchantCapacity = 3,
    },
    disruptor = {
        name = 'Disruptor Rifle', model = gunModel('disruptor'), icon = rifleIcon,
        damage = 30, speed = 1, weight = 9, value = 600, health = 700, enchantCapacity = 5, cells = 60,
    },
    bowcaster = {
        name = 'Wookiee Bowcaster', model = gunModel('bowcaster'), icon = rifleIcon,
        damage = 24, speed = 1, weight = 10, value = 450, health = 900, enchantCapacity = 5, cells = 60,
    },
    repeater = {
        name = 'Imperial Heavy Repeater', model = gunModel('repeater'), icon = rifleIcon,
        damage = 7, speed = 2, weight = 14, value = 700, health = 1200, enchantCapacity = 5, cells = 200,
    },
    demp2 = {
        name = 'DEMP 2 Gun', model = gunModel('demp2'), icon = rifleIcon,
        damage = 16, speed = 1, weight = 9, value = 500, health = 800, enchantCapacity = 5, cells = 60,
    },
    flechette = {
        name = 'Golan Arms Flechette', model = gunModel('flechette'), icon = rifleIcon,
        damage = 9, speed = 1, weight = 12, value = 650, health = 1000, enchantCapacity = 5, cells = 80,
    },
    rocket = {
        name = 'Merr-Sonn Missile Launcher', model = gunModel('rocket'), icon = rifleIcon,
        damage = 60, speed = 1, weight = 18, value = 1500, health = 600, enchantCapacity = 5, cells = 50,
    },
    concussion = {
        name = 'Stouker Concussion Rifle', model = gunModel('concussion'), icon = rifleIcon,
        damage = 70, speed = 1, weight = 16, value = 2500, health = 800, enchantCapacity = 5, cells = 80,
    },
    tusken = {
        name = 'Tusken Rifle', model = gunModel('tusken'), icon = rifleIcon,
        damage = 26, speed = 1, weight = 9, value = 250, health = 500, enchantCapacity = 3,
    },
}

--- A power cell as an item of its own: one shot.
M.cell = {
    name = 'Power Cell', model = M.cellModel, icon = 'icons/jediwind/items/power_cell.png',
    damage = { 2, 4 }, weight = 0.1, value = 2,
}

--- An archer left with fewer shots than this after the exchange is given cells up to it.
M.minimumCells = 20

--- Bows and crossbows of Morrowind, Tribunal and Bloodmoon that a script or a
--- line of dialogue looks for (found by reading every script, every dialogue
--- result and every dialogue condition of the three games for each ranged
--- weapon; the engine makes the same search at run time for whatever else is
--- loaded, core.jediwindScriptsUseItem). Nobody who carries one is touched.
---   ebony_bow_auriel, ebony_bow_auriel_x   Auriel's Bow: Ralyn Othravel's, wanted by Therana and the Mournhold museum
---   longbow_shadows_unique, ..._x          the Bow of Shadows: Dreveni Hlaren's, wanted by the museum
---   bonebiter_bow_unique                   Sul-Senipul's Bonebiter Bow, the Urshilaku harrowing
---   steel longbow_carnius                  the bow of the Raven Rock assassin plot (HasItemEquipped)
---   daedric long bow                       taken from and given to Golena Sadri by her duel's script
M.protected = {
    ['ebony_bow_auriel'] = true, ['ebony_bow_auriel_x'] = true,
    ['longbow_shadows_unique'] = true, ['longbow_shadows_unique_x'] = true,
    ['bonebiter_bow_unique'] = true,
    ['steel longbow_carnius'] = true,
    ['daedric long bow'] = true,
    -- ammunition the same search found: a quest's own arrows
    ['ebony arrow_sadri'] = true, ['bm_arrow_riekling_uni'] = true, ['steel arrow_carnius'] = true,
    ['silver arrow_thirsk_0'] = true, ['silver arrow_thirsk_1'] = true, ['silver arrow_thirsk_2'] = true,
    ['silver arrow_thirsk_3'] = true, ['silver arrow_thirsk_4'] = true, ['silver arrow_thirsk_5'] = true,
    ['silver arrow_thirsk_6'] = true, ['silver arrow_thirsk_7'] = true, ['silver arrow_thirsk_8'] = true,
    ['silver arrow_thirsk_9'] = true,
}

local function endsWith(text, suffix)
    return #text >= #suffix and text:sub(-#suffix) == suffix
end

--- Whether a record's model is one of Jediwind's own (a blaster or a power cell).
function M.isOurs(model)
    local lower = (model or ''):lower()
    return endsWith(lower, '.jwblaster') or endsWith(lower, '.jwprop')
end

function M.isLauncher(record)
    return record.type == M.TYPE.bow or record.type == M.TYPE.crossbow
end

function M.isAmmunition(record)
    return record.type == M.TYPE.arrow or record.type == M.TYPE.bolt
end

--- Whether a bow, crossbow, arrow or bolt may be exchanged. `record` is
--- { id, type, model, enchant, mwscript }; `scriptsUse` says whether a script
--- or dialogue looks for it. Not one of Jediwind's own, not enchanted, not
--- scripted, not on the list above, not looked for.
function M.replaceable(record, scriptsUse)
    if not (M.isLauncher(record) or M.isAmmunition(record)) then return false end
    if M.isOurs(record.model) then return false end
    if record.enchant and record.enchant ~= '' then return false end
    if record.mwscript and record.mwscript ~= '' then return false end
    if M.protected[(record.id or ''):lower()] then return false end
    if scriptsUse then return false end
    return true
end

--- The gun that stands for a bow or crossbow: a pistol for a short bow, a
--- rifle for every other bow and for a crossbow.
function M.kindFor(record)
    if record.type == M.TYPE.bow and (record.name or ''):lower():find('short', 1, true) then
        return 'pistol'
    end
    return 'rifle'
end

local bowWords = { 'short bow', 'shortbow', 'long bow', 'longbow', 'crossbow', 'bow', 'arrow', 'bolt' }

--- What a weapon is made of, from its name: "Chitin Short Bow" gives
--- "Chitin", "Steel Longbow" "Steel", "Long Bow" "".
function M.material(name)
    local text = name or ''
    local lower = text:lower()
    for _, word in ipairs(bowWords) do
        local from, to = lower:find(word, 1, true)
        if from then
            text = text:sub(1, from - 1) .. text:sub(to + 1)
            break
        end
    end
    text = text:gsub('%s+', ' '):gsub('^%s+', ''):gsub('%s+$', '')
    return text
end

local function named(material, name)
    if material == '' then return name end
    return material .. ' ' .. name
end

--- The blaster that takes a bow's or crossbow's place: its fields, with the
--- source's weight, value, condition and enchanting capacity. A crossbow keeps
--- its damage; a bow's, which depends on the draw, becomes that of a good
--- draw (seven tenths of the way from least to most).
function M.blasterFor(record)
    local kind = M.kindFor(record)
    local least, most = record.chopMinDamage or 0, record.chopMaxDamage or 0
    local damage = most
    if record.type == M.TYPE.bow then
        damage = math.floor(least + 0.7 * (most - least) + 0.5)
    end
    return {
        kind = kind,
        name = named(M.material(record.name), M.kinds[kind].name),
        model = M.kinds[kind].model, icon = M.kinds[kind].icon,
        type = M.TYPE.crossbow,
        chopMinDamage = damage, chopMaxDamage = damage,
        speed = M.kinds[kind].speed,
        weight = record.weight, value = record.value, health = record.health,
        enchantCapacity = record.enchantCapacity,
    }
end

--- The power cell that takes an arrow's or bolt's place, with its damage, weight and value.
function M.cellFor(record)
    return {
        name = named(M.material(record.name), M.cell.name),
        model = M.cell.model, icon = M.cell.icon,
        type = M.TYPE.bolt,
        chopMinDamage = record.chopMinDamage or 0, chopMaxDamage = record.chopMaxDamage or 0,
        weight = record.weight, value = record.value,
    }
end

--- What to do with someone's ranged weapons. `items` lists the weapons they
--- carry: { id, type, model, enchant, mwscript, count, scriptsUse }. `who` is
--- { player, dead, sellsWeapons }. Returns nil to leave them as they are:
---   the player, the dead, and those who sell weapons (their stock stays);
---   those with no bow or crossbow;
---   those with any bow or crossbow that may not be exchanged (M.replaceable):
---     it may be the one a quest wants, so nothing of theirs is touched.
--- Otherwise { launchers = { id, ... }, ammunition = { id, ... }, cells = n }:
--- the stacks to exchange (all of each) and how many plain cells to add so
--- that they have M.minimumCells shots.
function M.plan(items, who)
    if who.player or who.dead or who.sellsWeapons then return nil end
    local launchers, ammunition, shots = {}, {}, 0
    for _, item in ipairs(items) do
        if M.isLauncher(item) then
            if M.isOurs(item.model) then
                -- already a blaster
            elseif not M.replaceable(item, item.scriptsUse) then
                return nil
            else
                launchers[#launchers + 1] = item.id
            end
        end
    end
    if #launchers == 0 then return nil end
    for _, item in ipairs(items) do
        if M.isAmmunition(item) then
            if M.isOurs(item.model) then
                shots = shots + (item.count or 0)
            elseif M.replaceable(item, item.scriptsUse) then
                ammunition[#ammunition + 1] = item.id
                shots = shots + (item.count or 0)
            end
        end
    end
    return { launchers = launchers, ammunition = ammunition, cells = math.max(0, M.minimumCells - shots) }
end

return M
