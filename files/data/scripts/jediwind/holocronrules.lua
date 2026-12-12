-- Jediwind: holocrons, and where they and saber parts are found. Pure Lua
-- with no game API, so that components-tests can run it
-- (apps/components_tests/jediwind/testholocrons.cpp).
--
-- A holocron holds a teaching. Studying one (using it from the inventory)
-- spends it and gives one of three things, the student's choice:
--   points of its side (a Jedi holocron: the light side; a Sith holocron: the
--   dark side);
--   Force: the most Force the student can hold grows, for good;
--   an attribute, raised for good.
-- A Sith holocron gives more Force and a greater rise of the attribute, and a
-- few dark side points with either: its teachers ask a price.
--
-- Holocrons, saber crystals and focusing lenses (scripts/jediwind/crystalrules.lua)
-- lie in the containers of dungeons. scripts/jediwind/loot.lua (global) rolls
-- each dungeon cell's containers once, the first time the player is there.
-- Every function that rolls takes `random`, a function returning a uniform
-- number in [0, 1).

local M = {}

M.holocrons = {
    jedi = {
        name = 'Jedi Holocron', side = 'light',
        model = 'meshes/jediwind/props/holocron_cube.5ab4ff.jwprop',
        icon = 'icons/jediwind/items/holocron_jedi.png',
        weight = 1, value = 4000,
        sidePoints = 15, force = 10, attribute = 2, taint = 0,
    },
    sith = {
        name = 'Sith Holocron', side = 'dark',
        model = 'meshes/jediwind/props/holocron_pyramid.ff2418.jwprop',
        icon = 'icons/jediwind/items/holocron_sith.png',
        weight = 1, value = 4000,
        sidePoints = 15, force = 15, attribute = 3, taint = 3,
    },
}

--- The attributes a holocron can raise, and the most a base attribute may become.
M.attributes = { 'strength', 'intelligence', 'willpower', 'agility', 'speed', 'endurance', 'personality', 'luck' }
M.attributeCap = 100

--- The holocron an item's model is ('jedi' or 'sith'), or nil.
function M.kindOfModel(path)
    if type(path) ~= 'string' then
        return nil
    end
    local shape = string.lower(path):gsub('\\', '/'):match('jediwind/props/holocron_(%a+)[%.%x]*%.jwprop$')
    if shape == 'cube' then
        return 'jedi'
    elseif shape == 'pyramid' then
        return 'sith'
    end
    return nil
end

--- What studying a holocron of `kind` gives for `choice` ('side', 'force' or
--- an attribute's name), or nil if it cannot be chosen. `attributes`: the
--- student's base attributes by name. The result holds any of: light, dark
--- (points), force (added to the most Force), attribute and amount.
function M.teaching(kind, choice, attributes)
    local holocron = M.holocrons[kind]
    if not holocron then
        return nil
    end
    local result = { light = 0, dark = 0 }
    if choice == 'side' then
        result[holocron.side] = holocron.sidePoints
        return result
    end
    result.dark = holocron.taint
    if choice == 'force' then
        result.force = holocron.force
        return result
    end
    for _, name in ipairs(M.attributes) do
        if name == choice then
            local base = attributes and attributes[name] or 0
            local amount = math.min(holocron.attribute, M.attributeCap - base)
            if amount <= 0 then
                return nil -- already as high as it goes
            end
            result.attribute = name
            result.amount = amount
            return result
        end
    end
    return nil
end

-------------------------------------------------------------------------------
-- Loot.

--- The chance that a container of a dungeon holds a find, by what it is
--- called: chests are where such things are kept.
M.containerChances = {
    { words = { 'chest', 'coffer', 'strongbox', 'lockbox' }, chance = 0.10 },
    { words = { 'urn', 'sarcophag', 'skeleton', 'corpse', 'body', 'remains' }, chance = 0.04 },
    { words = { 'desk', 'cabinet', 'closet', 'drawers', 'dresser', 'wardrobe', 'locker', 'trunk' }, chance = 0.04 },
    { words = { 'crate', 'barrel', 'sack', 'basket', 'cask', 'keg' }, chance = 0.015 },
}
M.otherContainerChance = 0.02
--- A lair of the Sith or the Wind (scripts/jediwind/encounterrules.lua) holds more.
M.lairFactor = 2
--- What a find is: weights.
M.findWeights = { holocron = 30, crystal = 40, lens = 30 }
--- A lair's holocrons are its side's this often; elsewhere, one side as often as the other.
M.lairSideChance = 0.85
--- The chance that a lair's leader carries a holocron of their side.
M.leaderHolocronChance = 0.35

--- Crystals as they are found: mostly colourless kyber. `dark` places (the
--- Sith's lairs) hold more bled ones, and no purified ones.
M.crystalWeights = {
    { 'clear', 52 }, { 'blue', 9 }, { 'green', 9 }, { 'yellow', 7 }, { 'orange', 6 },
    { 'purple', 4 }, { 'red', 6 }, { 'white', 2 }, { 'void', 5 },
}
M.darkCrystalWeights = {
    { 'clear', 40 }, { 'red', 34 }, { 'orange', 6 }, { 'purple', 5 }, { 'void', 9 },
    { 'blue', 2 }, { 'green', 2 }, { 'yellow', 2 },
}
M.lensWeights = { { 'cracked', 30 }, { 'needle', 24 }, { 'wide', 23 }, { 'shoto', 23 } }

local function pickWeighted(weights, random)
    local total = 0
    for _, w in ipairs(weights) do
        total = total + w[2]
    end
    local roll = random() * total
    for _, w in ipairs(weights) do
        if roll < w[2] then
            return w[1]
        end
        roll = roll - w[2]
    end
    return weights[#weights][1]
end

--- Whether a cell is a dungeon whose containers may hold finds. `cell` holds:
--- interior (not an exterior or a courtyard under the sky), noSleep (resting
--- there is illegal: someone's house, a shop, a guild), name.
function M.isDungeon(cell)
    if not cell or not cell.interior or cell.noSleep then
        return false
    end
    return type(cell.name) == 'string' and cell.name ~= ''
end

--- Whether a container may hold a find. `container` holds: owned (it is
--- someone's or a faction's), organic (a plant), name, capacity.
function M.eligible(container)
    if not container or container.owned or container.organic then
        return false
    end
    return (container.capacity or 0) > 0
end

--- The chance that the container called `name` holds a find; `lairSide` is
--- 'light', 'dark' or nil.
function M.chance(name, lairSide)
    local chance = M.otherContainerChance
    local lower = string.lower(name or '')
    for _, entry in ipairs(M.containerChances) do
        local found = false
        for _, word in ipairs(entry.words) do
            if lower:find(word, 1, true) then
                found = true
                break
            end
        end
        if found then
            chance = entry.chance
            break
        end
    end
    if lairSide then
        chance = chance * M.lairFactor
    end
    return math.min(chance, 1)
end

--- A find of one kind: { kind = 'holocron', id = 'jedi' | 'sith' },
--- { kind = 'crystal', id } or { kind = 'lens', id }.
function M.find(lairSide, random)
    local kind = pickWeighted({ { 'holocron', M.findWeights.holocron }, { 'crystal', M.findWeights.crystal },
        { 'lens', M.findWeights.lens } }, random)
    if kind == 'holocron' then
        local own = lairSide and (lairSide == 'dark' and 'sith' or 'jedi') or nil
        local other = own == 'sith' and 'jedi' or 'sith'
        if own then
            return { kind = kind, id = random() < M.lairSideChance and own or other }
        end
        return { kind = kind, id = random() < 0.5 and 'jedi' or 'sith' }
    elseif kind == 'crystal' then
        return { kind = kind, id = pickWeighted(lairSide == 'dark' and M.darkCrystalWeights or M.crystalWeights, random) }
    end
    return { kind = kind, id = pickWeighted(M.lensWeights, random) }
end

--- What the container called `name` holds: a find, or nil for nothing.
function M.roll(name, lairSide, random)
    if random() >= M.chance(name, lairSide) then
        return nil
    end
    return M.find(lairSide, random)
end

--- The holocron a lair's leader of `side` carries ('jedi' or 'sith'), or nil.
function M.leaderHolocron(side, random)
    if random() >= M.leaderHolocronChance then
        return nil
    end
    return side == 'dark' and 'sith' or 'jedi'
end

return M
