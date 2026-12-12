-- Jediwind: dangerous roads. The player's part of the road encounters: every
-- 30 seconds of travel in the wilderness (an exterior cell outside any
-- settlement) it may meet the dark side's Sith lying in wait, a patrol of the
-- light side's Wind, the two orders already fighting, or a lone Sith duellist
-- (scripts/jediwind/encounterrules.lua has the rules and the numbers). It
-- finds a place ahead on the player's way that the player can walk to and,
-- if it can, cannot see, and asks scripts/jediwind/encounterworld.lua to
-- put the people there.
--
-- It also fills the lairs: the first time the player goes into one of the
-- dungeons on encounterrules' list, 5 to 10 of the Sith or the Wind are put
-- deep inside (by the people and containers furthest from the way in that
-- the player can walk to). The lairs are filled whatever the frequency.
--
-- Settings: Jediwind page, Encounters (off, rare, normal, dangerous).
-- Slaying one of the Sith gives light side points (I.JediwindAlignment).
-- Other scripts and the console start one with
-- I.JediwindEncounters.start(kind) ('ambush', 'patrol', 'battle',
-- 'duelist', or nil for a rolled kind); I.JediwindEncounters.fillLair(side)
-- fills the cell the player is in as a lair of that side ('dark', 'light').
-- No setting turns the lairs off.

local core = require('openmw.core')
local nearby = require('openmw.nearby')
local self = require('openmw.self')
local storage = require('openmw.storage')
local types = require('openmw.types')
local util = require('openmw.util')
local I = require('openmw.interfaces')
local rules = require('scripts.jediwind.encounterrules')

I.Settings.registerGroup {
    key = 'SettingsJediwindEncounters',
    page = 'Jediwind',
    l10n = 'Jediwind',
    name = 'encountersGroup',
    permanentStorage = true,
    settings = {
        {
            key = 'frequency',
            renderer = 'select',
            name = 'encounterFrequency',
            description = 'encounterFrequency_description',
            default = rules.defaultFrequency,
            argument = { l10n = 'Jediwind', items = { 'off', 'rare', 'normal', 'dangerous' } },
        },
    },
}
local settings = storage.playerSection('SettingsJediwindEncounters')

--- Travel further than this between two checks is a teleport, not a walk.
local sTeleport = 6000

local sinceCheck = 0
local lastPosition = nil
local lastCellExterior = false
local sinceLast = nil
local lairsDone = {} -- lair key -> true once filled
local lairWait = nil -- seconds until the lair the player just entered is filled
local lairTries = 0
local lastCellName = nil
--- Wait after going in (the navigation mesh is built in the background),
--- and how often to try again before leaving it for the next visit.
local sLairDelay = 2
local sLairTries = 5

local function random()
    return math.random()
end

local function rating()
    if I.JediwindAlignment then
        local _, _, value = I.JediwindAlignment.get()
        return value or 0
    end
    return 0
end

local function wilderness()
    local cell = self.cell
    return cell ~= nil and cell.isExterior and (cell.name == nil or cell.name == '')
end

local function facing()
    local yaw = self.rotation:getYaw()
    return util.vector3(math.sin(yaw), math.cos(yaw), 0)
end

local function turned(direction, angle)
    local c, s = math.cos(angle), math.sin(angle)
    return util.vector3(direction.x * c + direction.y * s, -direction.x * s + direction.y * c, 0)
end

local function navOptions()
    return { agentBounds = types.Actor.getPathfindingAgentBounds(self) }
end

--- Whether something stands between the player's eyes and a place.
local function hidden(point)
    local eye = self.position + util.vector3(0, 0, 110)
    local hit = nearby.castRay(eye, point + util.vector3(0, 0, 100), {
        collisionType = nearby.COLLISION_TYPE.World + nearby.COLLISION_TYPE.HeightMap,
        ignore = self,
    })
    return hit.hit
end

--- A place ahead on the way (straight on, then to either side), on the
--- navigation mesh, that the player can walk to; one out of sight first.
local function findPlace(direction)
    local options = navOptions()
    local seen = nil
    for _, angle in ipairs({ 0, 0.5, -0.5, 0.9, -0.9 }) do
        local ahead = self.position + turned(direction, angle) * rules.spawnAhead
        local point = nearby.findRandomPointAroundCircle(ahead, rules.spawnSpread, options)
        if point then
            local status = nearby.findPath(self.position, point, options)
            if status == nearby.FIND_PATH_STATUS.Success then
                if hidden(point) then
                    return point
                end
                seen = seen or point
            end
        end
    end
    return seen
end

local function around(centre, options)
    return nearby.findRandomPointAroundCircle(centre, rules.groupSpread, options) or centre
end

--- Up to three places deep in the cell for a lair's people: the people and
--- containers furthest from the player (at least lairMinDistance away) that
--- the player can walk to; else random places around them.
local function lairPlaces()
    local options = navOptions()
    local candidates = {}
    local function consider(object)
        if object ~= self.object then
            local d = (object.position - self.position):length()
            if d >= rules.lairMinDistance then
                candidates[#candidates + 1] = { position = object.position, distance = d }
            end
        end
    end
    for _, actor in ipairs(nearby.actors) do
        consider(actor)
    end
    for _, container in ipairs(nearby.containers) do
        consider(container)
    end
    table.sort(candidates, function(a, b) return a.distance > b.distance end)
    local places = {}
    local function reachable(point)
        point = nearby.findNearestNavMeshPosition(point, options)
        if point and nearby.findPath(self.position, point, options) == nearby.FIND_PATH_STATUS.Success then
            return point
        end
        return nil
    end
    for _, c in ipairs(candidates) do
        if #places >= 3 then
            break
        end
        places[#places + 1] = reachable(c.position)
    end
    for _ = 1, 12 do
        if #places >= 3 then
            break
        end
        local point = nearby.findRandomPointAroundCircle(self.position, 4000, options)
        if point and (point - self.position):length() >= rules.lairMinDistance then
            places[#places + 1] = reachable(point)
        end
    end
    return places
end

--- Fills the cell the player is in as a lair of `side`; false when there
--- is no place for them.
local function fillLair(side)
    local places = lairPlaces()
    if #places == 0 then
        print('Jediwind: no place for a lair in ' .. tostring(self.cell and self.cell.name))
        return false
    end
    local options = navOptions()
    local level = types.Actor.stats.level(self).current
    local members = rules.lairMembers(side, level, random)
    if types.NPC.records['jw_mandalorian_warrior'] then
        rules.addMandalorian(members, 'lair', random)
    end
    for i, member in ipairs(members) do
        local place = places[(i - 1) % #places + 1] -- the leader at the furthest
        member.position = nearby.findRandomPointAroundCircle(place, rules.lairSpread, options) or place
    end
    core.sendGlobalEvent('JediwindSpawnEncounter', {
        kind = 'lair',
        lair = true,
        members = members,
        player = self.object,
        playerLevel = level,
        lightHostile = rules.hostileToPlayer('light', rating()),
    })
    return true
end

local function updateLair(dt)
    local cell = self.cell
    local name = cell and not cell.isExterior and cell.name or nil
    if name ~= lastCellName then
        lastCellName = name
        local side, key = rules.lairFor(name)
        if side and not lairsDone[key] then
            lairWait, lairTries = sLairDelay, 0
        else
            lairWait = nil
        end
    end
    if not lairWait then
        return
    end
    lairWait = lairWait - dt
    if lairWait > 0 then
        return
    end
    local side, key = rules.lairFor(name)
    if fillLair(side) then
        lairsDone[key] = true
        lairWait = nil
    else
        lairTries = lairTries + 1
        lairWait = lairTries < sLairTries and sLairDelay or nil
    end
end

--- Starts an encounter now. `kind` nil rolls one; `direction` nil is where the player faces.
local function start(kind, direction)
    direction = direction or facing()
    direction = util.vector3(direction.x, direction.y, 0)
    if direction:length() < 1e-3 then
        direction = facing()
    end
    direction = direction:normalize()
    local level = types.Actor.stats.level(self).current
    kind = kind or rules.chooseKind(level, random)
    local place = findPlace(direction)
    if not place then
        print('Jediwind: no place for a ' .. kind .. ' encounter ahead')
        return false
    end
    local options = navOptions()
    local members = rules.members(kind, level, random)
    if types.NPC.records['jw_mandalorian_warrior'] then
        rules.addMandalorian(members, kind, random)
    end
    -- In a battle the light side stands a little off to one side.
    local side = turned(direction, math.pi / 2)
    local lightCentre = nearby.findNearestNavMeshPosition(place + side * rules.battleGap, options) or place
    for _, member in ipairs(members) do
        local centre = (kind == 'battle' and member.side == 'light') and lightCentre or place
        member.position = around(centre, options)
    end
    sinceLast = 0
    core.sendGlobalEvent('JediwindSpawnEncounter', {
        kind = kind,
        members = members,
        player = self.object,
        playerLevel = level,
        lightHostile = rules.hostileToPlayer('light', rating()),
    })
    return true
end

local function update(dt)
    updateLair(dt)
    if sinceLast then
        sinceLast = sinceLast + dt
    end
    sinceCheck = sinceCheck + dt
    if sinceCheck < rules.checkInterval then
        return
    end
    sinceCheck = 0
    local position = self.position
    local exterior = self.cell ~= nil and self.cell.isExterior
    local travelled, direction = 0, nil
    if lastPosition and exterior and lastCellExterior then
        direction = position - lastPosition
        travelled = direction:length()
        if travelled > sTeleport then
            travelled = 0
        end
    end
    lastPosition, lastCellExterior = position, exterior
    if rules.shouldStart({
            frequency = settings:get('frequency') or rules.defaultFrequency,
            wilderness = wilderness(),
            travelled = travelled,
            sinceLast = sinceLast,
            roll = random(),
        }) then
        start(nil, direction)
    end
end

return {
    interfaceName = 'JediwindEncounters',
    interface = {
        version = 1,
        --- Starts an encounter ahead now: 'ambush', 'patrol', 'battle', 'duelist' or nil (rolled).
        -- `direction` (a vector, optional) is the way to look for a place, else the way the player faces.
        start = function(kind, direction) return start(kind, direction) end,
        --- Fills the cell the player is in as a lair of 'dark' or 'light' now.
        fillLair = function(side) return fillLair(side or 'dark') end,
    },
    engineHandlers = {
        onUpdate = update,
        onSave = function()
            return { sinceLast = sinceLast, lairsDone = lairsDone }
        end,
        onLoad = function(data)
            sinceLast = data and data.sinceLast or nil
            lairsDone = data and data.lairsDone or {}
        end,
    },
    eventHandlers = {
        JediwindKill = function(data)
            local victim = data.victim
            if victim and types.NPC.objectIsInstance(victim)
                and rules.sideOfName(types.NPC.record(victim).name) == 'dark' and I.JediwindAlignment then
                I.JediwindAlignment.add('light', rules.lightPointsForDarkKill, 'alignmentReasonSlainDark')
            end
        end,
    },
}
