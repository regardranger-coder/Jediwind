-- Jediwind: road encounters, the rules. Pure Lua with no game API, so that
-- components-tests can run it (apps/components_tests/jediwind/testencounters.cpp).
-- scripts/jediwind/encounters.lua (player) decides when and where;
-- scripts/jediwind/encounterworld.lua (global) creates the people;
-- scripts/jediwind/encounteractor.lua (on each of them) makes them fight.
--
-- Jediwind's own design. The two orders: the dark side's Sith
-- (Acolyte, Reaver, Lord) and the light side's own Wind (Initiate, Warden,
-- Master). Every function that rolls takes `random`, a function returning a
-- uniform number in [0, 1).

local M = {}

M.sides = {
    dark = {
        ranks = { 'Sith Acolyte', 'Sith Reaver', 'Sith Lord' },
        colours = { 'red' },
        classes = { 'Nightblade', 'Battlemage', 'Spellsword' },
        robes = { 'common_robe_05', 'expensive_robe_02' },
    },
    light = {
        ranks = { 'Wind Initiate', 'Wind Warden', 'Wind Master' },
        colours = { 'blue', 'green', 'yellow', 'purple' },
        classes = { 'Knight', 'Crusader', 'Monk' },
        robes = { 'common_robe_02', 'expensive_robe_01' },
    },
}

-- A warrior joins one in five eligible parties. In lairs it takes a
-- follower's place so the leader and dungeon population cap are preserved.
function M.addMandalorian(members, kind, random)
    if kind == 'duelist' or random() >= 0.20 then
        return
    end
    local index = kind == 'lair' and #members or #members + 1
    members[index] = { side = 'mandalorian', rank = members[1].rank }
end

--- Chance of an encounter at each check, by the frequency setting.
M.frequencies = { off = 0, rare = 0.08, normal = 0.15, dangerous = 0.25 }
M.defaultFrequency = 'dangerous'
--- Seconds of play between checks.
M.checkInterval = 30
--- No new encounter this many seconds after the last one began.
M.cooldown = 90
--- The player must have travelled this far since the last check: encounters
--- meet travellers, not someone standing still.
M.minTravel = 400
--- Where an encounter is placed: this far along the player's way, within
--- `spawnSpread` of that point, out of the player's sight if it can be.
M.spawnAhead = 2200
M.spawnSpread = 600
--- Members of a group stand within this of its centre; in a battle the two
--- groups' centres are `battleGap` apart.
M.groupSpread = 180
M.battleGap = 350
--- Encounter people further than this from the player are removed (the dead
--- too: their loot goes with them).
M.despawnDistance = 9000
--- The light side fights the player at this rating or below (the dark side
--- threshold of scripts/jediwind/alignment.lua).
M.darkThreshold = -75
--- Light side points for slaying one of the dark side's people.
M.lightPointsForDarkKill = 3

--- Whether a check starts an encounter. `check` holds: frequency (a key of
--- `frequencies`), wilderness (an exterior cell outside any settlement),
--- travelled (units since the last check), sinceLast (seconds since the last
--- encounter began, nil for none yet), roll (uniform 0..1).
function M.shouldStart(check)
    local chance = M.frequencies[check.frequency] or 0
    if chance <= 0 or not check.wilderness then
        return false
    end
    if (check.travelled or 0) < M.minTravel then
        return false
    end
    if check.sinceLast ~= nil and check.sinceLast < M.cooldown then
        return false
    end
    return check.roll < chance
end

--- The kind of encounter for a player of `level`: 'ambush' (the dark side
--- attacks), 'patrol' (the light side, hostile only to the dark side),
--- 'battle' (both, already fighting each other) or 'duelist' (one of the
--- dark side alone, from level 6). Weights 45, 25, 20 and 10.
function M.chooseKind(level, random)
    local weights = {
        { 'ambush', 45 },
        { 'patrol', 25 },
        { 'battle', 20 },
        { 'duelist', level >= 6 and 10 or 0 },
    }
    local total = 0
    for _, w in ipairs(weights) do
        total = total + w[2]
    end
    local pick = random() * total
    for _, w in ipairs(weights) do
        if pick < w[2] then
            return w[1]
        end
        pick = pick - w[2]
    end
    return 'ambush'
end

--- How many people a group of a player of `level` has: 1-2 below level 5,
--- 2-3 below 12, 2-4 from 12.
function M.groupSize(level, random)
    local least, most
    if level < 5 then
        least, most = 1, 2
    elseif level < 12 then
        least, most = 2, 3
    else
        least, most = 2, 4
    end
    return least + math.min(most - least, math.floor(random() * (most - least + 1)))
end

--- The leader's rank (1 to 3) for a player of `level`.
function M.leaderRank(level)
    if level < 5 then
        return 1
    elseif level < 12 then
        return 2
    end
    return 3
end

local function group(side, size, level, random)
    local members = { { side = side, rank = M.leaderRank(level) } }
    for _ = 2, size do
        local rank = 1
        if level >= 12 and random() < 0.5 then
            rank = 2
        end
        members[#members + 1] = { side = side, rank = rank }
    end
    return members
end

--- The people of an encounter: a list of { side = 'dark' | 'light', rank = 1..3 },
--- the leader of each side first.
function M.members(kind, level, random)
    if kind == 'duelist' then
        return { { side = 'dark', rank = level >= 12 and 3 or 2 } }
    end
    if kind == 'patrol' then
        return group('light', M.groupSize(level, random), level, random)
    end
    if kind == 'battle' then
        local size = math.max(1, M.groupSize(level, random) - 1)
        local members = group('dark', size, level, random)
        for _, m in ipairs(group('light', size, level, random)) do
            members[#members + 1] = m
        end
        return members
    end
    return group('dark', M.groupSize(level, random), level, random)
end

--- Skills and attributes by rank: weapon skill, acrobatics, mysticism (which
--- sets the Force powers' levels: 25 for the side's own powers, 75 for level
--- 3), willpower (the Force pool), and the level offset from the player's.
local sRanks = {
    { skill = 35, acrobatics = 30, mysticism = 20, willpower = 40, levelOffset = -2 },
    { skill = 55, acrobatics = 55, mysticism = 45, willpower = 55, levelOffset = 0 },
    { skill = 75, acrobatics = 75, mysticism = 80, willpower = 70, levelOffset = 3 },
}

--- A member's numbers for a player of `level`: half a point per player level
--- (up to 30 levels) on each skill and attribute, never past 100.
function M.memberStats(rank, level)
    local r = sRanks[rank] or sRanks[1]
    local bonus = math.min(level, 30) * 0.5
    local function cap(v)
        return math.min(100, math.floor(v + bonus))
    end
    local npcLevel = math.max(1, level + r.levelOffset)
    return {
        level = npcLevel,
        weaponSkill = cap(r.skill),
        acrobatics = cap(r.acrobatics),
        mysticism = cap(r.mysticism),
        willpower = cap(r.willpower),
        strength = cap(40 + 5 * rank),
        agility = cap(40 + 5 * rank),
        speed = cap(45 + 5 * rank),
        endurance = cap(40 + 5 * rank),
        health = 40 + 10 * npcLevel + 15 * rank,
    }
end

--- The saber a member carries: a Jedi Academy saber definition and blade
--- colour. A dark leader of rank 3 takes a staff half the time.
function M.saber(side, rank, random)
    local colours = M.sides[side].colours
    local colour = colours[1 + math.min(#colours - 1, math.floor(random() * #colours))]
    if side == 'dark' and rank == 3 and random() < 0.5 then
        return 'dual_' .. (1 + math.min(4, math.floor(random() * 5))), colour
    end
    return 'single_' .. (1 + math.min(8, math.floor(random() * 9))), colour
end

--- The second saber of a member that fights with two (scripts/jediwind/dualwielder.lua
--- lights it in the off hand): a hilt and blade colour, or nil. Only for one
--- who carries a single-bladed saber: one in seven of rank 2, one in three of rank 3.
M.dualChance = { 0, 0.15, 0.33 }
function M.offhandSaber(side, rank, saber, random)
    if type(saber) ~= 'string' or saber:sub(1, 7) ~= 'single_' or random() >= (M.dualChance[rank] or 0) then
        return nil
    end
    local colours = M.sides[side].colours
    local colour = colours[1 + math.min(#colours - 1, math.floor(random() * #colours))]
    return 'single_' .. (1 + math.min(8, math.floor(random() * 9))), colour
end

--- One of a list, by roll.
function M.pick(list, random)
    return list[1 + math.min(#list - 1, math.floor(random() * #list))]
end

--- The display name of a member.
function M.name(side, rank)
    return M.sides[side].ranks[rank]
end

--- The side an encounter person's name belongs to, nil for anyone else. People
--- in saves from before the Sith had that name are still called the Ash.
function M.sideOfName(name)
    if type(name) ~= 'string' then
        return nil
    end
    name = name:gsub('^Ash ', 'Sith ')
    for side, s in pairs(M.sides) do
        for _, rankName in ipairs(s.ranks) do
            if name == rankName then
                return side
            end
        end
    end
    return nil
end

--- Whether a side fights the player of that alignment rating.
function M.hostileToPlayer(side, rating)
    if side == 'dark' then
        return true
    end
    return (rating or 0) <= M.darkThreshold
end

-------------------------------------------------------------------------------
-- Lairs: dungeons where 5 to 10 of the Sith or the Wind have settled. A
-- hand-picked list of Morrowind's side dungeons that no quest, book or
-- dialogue names and that hold no quest scripts (ancestral tombs, caves,
-- Dwemer ruins). The Sith took bandit caves and the tombs they desecrate; the
-- Wind keep to quiet, empty places. Filled the first time the player goes in.

M.lairs = {
    -- the Sith
    ['andalen ancestral tomb'] = 'dark',
    ['andavel ancestral tomb'] = 'dark',
    ['aran ancestral tomb'] = 'dark',
    ['drinith ancestral tomb'] = 'dark',
    ['falas ancestral tomb'] = 'dark',
    ['marvani ancestral tomb'] = 'dark',
    ['omaren ancestral tomb'] = 'dark',
    ['randas ancestral tomb'] = 'dark',
    ['senim ancestral tomb'] = 'dark',
    ['thalas ancestral tomb'] = 'dark',
    ['adanumuran'] = 'dark',
    ['beshara'] = 'dark',
    ['kumarahaz'] = 'dark',
    ['kunirai'] = 'dark',
    ['pinsun'] = 'dark',
    ['punsabanit'] = 'dark',
    ['sanabi'] = 'dark',
    ['surirulk'] = 'dark',
    -- the Wind
    ['aleft'] = 'light',
    ['bthanchend'] = 'light',
    ['massama cave'] = 'light',
    ['dreloth ancestral tomb'] = 'light',
    ['fadathram ancestral tomb'] = 'light',
    ['hlervi ancestral tomb'] = 'light',
    ['llando ancestral tomb'] = 'light',
    ['salothran ancestral tomb'] = 'light',
}
--- How far from the way in the people of a lair stand at least, and how
--- widely each group spreads.
M.lairMinDistance = 800
M.lairSpread = 250
--- The chance that a lair's leader carries a Prismsaber.
M.prismChance = 0.25
--- A dark lair's leader without a Prismsaber may carry an unstable saber
--- instead: the same roll, from prismChance to prismChance + this.
M.unstableChance = 0.15

--- The side of the lair in a cell (any of its parts, "Name, Part") and the
--- lair's key, or nil.
function M.lairFor(cellName)
    if not cellName or cellName == '' then
        return nil
    end
    local root = string.lower(cellName):match('^([^,]+)') or ''
    root = root:gsub('^%s+', ''):gsub('%s+$', '')
    if M.lairs[root] then
        return M.lairs[root], root
    end
    return nil
end

--- 5 to 8 people below level 10, 6 to 9 below 20, 7 to 10 from 20.
function M.lairSize(level, random)
    local least = 5 + math.floor(math.min(level, 20) / 10)
    return least + math.min(3, math.floor(random() * 4))
end

--- The people of a lair: its leader (a Reaver or Warden below level 8, a
--- Lord or Master from 8) first, then the others, rank 2 more often as the
--- player grows (up to half of them), else rank 1. The leader may carry a
--- Prismsaber, or on the dark side an unstable saber.
function M.lairMembers(side, level, random)
    local size = M.lairSize(level, random)
    local leader = { side = side, rank = level < 8 and 2 or 3, leader = true }
    local roll = random()
    leader.prism = roll < M.prismChance
    leader.unstable = side == 'dark' and not leader.prism and roll < M.prismChance + M.unstableChance
    local result = { leader }
    local seasoned = math.min(0.5, level / 30)
    for _ = 2, size do
        result[#result + 1] = { side = side, rank = random() < seasoned and 2 or 1 }
    end
    return result
end

return M
