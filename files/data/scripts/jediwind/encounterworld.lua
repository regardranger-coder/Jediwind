-- Jediwind: road encounters, the global part. Creates the people of an
-- encounter that scripts/jediwind/encounters.lua (player) asked for, at the
-- places it found, and removes them when the player has left them far behind.
-- The rules are scripts/jediwind/encounterrules.lua. It also fills the lairs
-- (kind 'lair'): their people stay where they are, whoever leaves.
--
-- A record is made the first time a side, rank, race and sex is needed, with
-- the head and hair of one of that race's own people, and kept in the save.
-- Each person carries scripts/jediwind/encounteractor.lua, which sets their
-- numbers, arms them and makes them fight.

local types = require('openmw.types')
local world = require('openmw.world')
local I = require('openmw.interfaces')
local rules = require('scripts.jediwind.encounterrules')
local prism = require('scripts.jediwind.prismrules')
local holocrons = require('scripts.jediwind.holocronrules')

local recordIds = {} -- "<side>.<rank>.<race>.<m|f>" -> record id
local spawned = {} -- the encounter people still in the world
local looks = nil -- race -> { male = { {head, hair}, ... }, female = { ... } }
local sCheckInterval = 5
local sinceCheck = 0

local function random()
    return math.random()
end

--- The heads and hairs of each playable race's own people (vampires aside).
local function buildLooks()
    looks = {}
    for _, rec in ipairs(types.NPC.records) do
        local head, hair, race = rec.head, rec.hair, rec.race
        if head and hair and race and head ~= '' and hair ~= '' and not head:find('vampire')
            and head:sub(1, 4) == 'b_n_' then
            local raceRecord = types.NPC.races.record(race)
            if raceRecord and raceRecord.isPlayable then
                looks[race] = looks[race] or { male = {}, female = {} }
                local list = rec.isMale and looks[race].male or looks[race].female
                list[#list + 1] = { head = head, hair = hair }
            end
        end
    end
end

local function chooseLook()
    if not looks then
        buildLooks()
    end
    local races = {}
    for race, byRace in pairs(looks) do
        if #byRace.male > 0 or #byRace.female > 0 then
            races[#races + 1] = race
        end
    end
    if #races == 0 then
        return nil
    end
    table.sort(races) -- the same roll gives the same race in every game
    local race = rules.pick(races, random)
    local male = #looks[race].female == 0 or (#looks[race].male > 0 and random() < 0.6)
    local list = male and looks[race].male or looks[race].female
    return race, male, rules.pick(list, random)
end

local function classFor(side)
    local wanted = rules.pick(rules.sides[side].classes, random)
    if types.NPC.classes.record(wanted) then
        return wanted
    end
    return nil
end

local function recordFor(side, rank)
    local race, male, look = chooseLook()
    if not race then
        return nil
    end
    local key = side .. '.' .. rank .. '.' .. race .. '.' .. (male and 'm' or 'f')
    -- Made again if the side's ranks have been renamed since the save.
    local cached = recordIds[key] and types.NPC.record(recordIds[key])
    if cached and cached.name == rules.name(side, rank) then
        return cached.id
    end
    local draft = {
        name = rules.name(side, rank),
        race = race,
        isMale = male,
        head = look.head,
        hair = look.hair,
        isAutocalc = true,
    }
    draft.class = classFor(side)
    local record = world.createRecord(types.NPC.createRecordDraft(draft))
    recordIds[key] = record.id
    return record.id
end

local function give(actor, id)
    for _, t in ipairs({ types.Clothing, types.Armor }) do
        if t.record(id) then
            world.createObject(id, 1):moveInto(types.Actor.inventory(actor))
            return
        end
    end
end

local jediRobes = { 'jw_jedirobe', 'jw_jedirobe2', 'jw_jedirobe3', 'jw_jedirobe4' }

local function dress(actor, member)
    if not types.Clothing.records['jw_sithrobe'] then
        give(actor, rules.pick(rules.sides[member.side].robes, random))
        give(actor, 'common_shoes_01')
    elseif member.side == 'dark' then
        give(actor, 'jw_sithrobe')
        give(actor, 'jw_sithboots')
        if member.rank >= 2 then
            give(actor, 'jw_sithglovel')
            give(actor, 'jw_sithglover')
        end
    else
        give(actor, member.rank == 3 and 'jw_jedirobearmor' or rules.pick(jediRobes, random))
        give(actor, 'common_shoes_01')
    end
end

local function spawn(e)
    local player = e.player
    local made = {}
    for i, member in ipairs(e.members) do
        local warrior = member.side == 'mandalorian'
        local recordId = warrior and 'jw_mandalorian_warrior' or recordFor(member.side, member.rank)
        if recordId then
            local actor = world.createObject(recordId, 1)
            actor:teleport(player.cell, member.position)
            if not warrior then
                if member.prism then
                    I.Jediwind.givePrism(actor, prism.randomColour(random))
                elseif member.unstable then
                    I.Jediwind.giveUnstableSaber(actor)
                elseif member.saber then -- a chosen one (other scripts may ask)
                    I.Jediwind.giveSaber(actor, member.saber, member.colour)
                else
                    local saber, colour = rules.saber(member.side, member.rank, random)
                    I.Jediwind.giveSaber(actor, saber, colour)
                    -- Some of the higher ranks fight with two sabers.
                    local second, secondColour = rules.offhandSaber(member.side, member.rank, saber, random)
                    if second then
                        I.Jediwind.giveSaber(actor, second, secondColour)
                    end
                end
                dress(actor, member)
                -- A lair's leader may carry a holocron of their side (scripts/jediwind/holocronrules.lua).
                if member.leader then
                    local holocron = holocrons.leaderHolocron(member.side, random)
                    if holocron then
                        I.Jediwind.giveHolocron(actor, holocron)
                    end
                end
            end
            made[i] = { actor = actor, side = member.side, rank = member.rank }
            if not e.lair then
                spawned[#spawned + 1] = actor
            end
        end
    end
    -- Each knows its friends and foes: the other side's people, and the
    -- player when its side fights them.
    for _, m in ipairs(made) do
        local foes = {}
        for _, other in ipairs(made) do
            if other.side ~= m.side then
                foes[#foes + 1] = other.actor
            end
        end
        local hostile = m.side ~= 'light' or e.lightHostile
        m.actor:addScript('scripts/jediwind/encounteractor.lua', {
            side = m.side,
            rank = m.rank,
            stats = rules.memberStats(m.rank, e.playerLevel),
            foes = foes,
            player = player,
            hostile = hostile,
            -- an ambush and a lone duelist come for the player at once
            charge = hostile and (e.kind == 'ambush' or e.kind == 'duelist'),
            -- a lair's people keep near their posts
            wander = e.lair and rules.lairSpread or nil,
        })
    end
    print(string.format('Jediwind: %s encounter of %d at (%.0f, %.0f, %.0f)', e.kind, #e.members,
        e.members[1].position.x, e.members[1].position.y, e.members[1].position.z))
end

local function cleanUp()
    local player = world.players[1]
    if not player then
        return
    end
    local kept = {}
    for _, actor in ipairs(spawned) do
        if actor:isValid() and actor.count > 0 then
            local far = not actor.cell or not player.cell or actor.cell.worldSpaceId ~= player.cell.worldSpaceId
                or (actor.position - player.position):length() > rules.despawnDistance
            if far then
                actor:remove()
            else
                kept[#kept + 1] = actor
            end
        end
    end
    spawned = kept
end

return {
    eventHandlers = {
        JediwindSpawnEncounter = spawn,
    },
    engineHandlers = {
        onUpdate = function(dt)
            sinceCheck = sinceCheck + dt
            if sinceCheck >= sCheckInterval then
                sinceCheck = 0
                cleanUp()
            end
        end,
        onSave = function()
            return { recordIds = recordIds, spawned = spawned }
        end,
        onLoad = function(data)
            recordIds = (data and data.recordIds) or {}
            spawned = (data and data.spawned) or {}
        end,
    },
}
