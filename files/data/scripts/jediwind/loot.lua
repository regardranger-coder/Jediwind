-- Jediwind: holocrons, saber crystals and focusing lenses in the world.
--
-- Finds. The first time the player is in a dungeon cell (an interior where
-- resting is legal), each of its containers that is nobody's gets one roll
-- (scripts/jediwind/holocronrules.lua): chests hold a find one time in ten,
-- urns and furniture less often, crates and sacks rarely; twice as often in a
-- lair of the Sith or the Wind, whose holocrons are mostly their own side's.
-- A cell is rolled once; the save keeps which.
--
-- Use. Using a holocron from the inventory (dragging it onto the character)
-- opens the player's holocron window (scripts/jediwind/holocron.lua) in place
-- of anything Morrowind would do with it.
--
-- From the Lua console (`luag`):
--     I.JediwindLoot.fill(world.players[1].cell, true)  -- roll this cell again, every container a find
--     I.Jediwind.giveHolocron(world.players[1], 'sith')

local types = require('openmw.types')
local world = require('openmw.world')
local I = require('openmw.interfaces')
local rules = require('scripts.jediwind.holocronrules')
local encounters = require('scripts.jediwind.encounterrules')

local Container = types.Container
local Misc = types.Miscellaneous

local rolled = {} -- cell id -> true: its containers have had their rolls

local function cellInfo(cell)
    return {
        interior = not cell.isExterior and not cell:hasTag('QuasiExterior'),
        noSleep = cell:hasTag('NoSleep'),
        name = cell.name,
    }
end

local function containerInfo(object)
    local record = Container.record(object)
    local owner = object.owner
    return {
        owned = owner ~= nil and (owner.recordId ~= nil or owner.factionId ~= nil),
        organic = record.isOrganic,
        capacity = record.weight,
        name = record.name,
    }
end

--- Rolls a cell's containers. `always`: every eligible container gets a find (testing).
local function fill(cell, always)
    local lairSide = encounters.lairFor(cell.name)
    local found = 0
    for _, object in ipairs(cell:getAll(Container)) do
        local info = containerInfo(object)
        if rules.eligible(info) then
            local find
            if always then
                find = rules.find(lairSide, math.random)
            else
                find = rules.roll(info.name, lairSide, math.random)
            end
            if find and I.Jediwind.putFind(Container.inventory(object), find) then
                found = found + 1
                print(string.format('Jediwind: a %s (%s) lies in %s (%s) in %s', find.kind, find.id,
                    info.name, object.recordId, cell.name))
            end
        end
    end
    return found
end

local function visit(cell)
    if not cell or rolled[cell.id] then
        return
    end
    if not rules.isDungeon(cellInfo(cell)) then
        return
    end
    rolled[cell.id] = true
    fill(cell, false)
end

I.ItemUsage.addHandlerForType(Misc, function(item, actor)
    local kind = rules.kindOfModel(Misc.record(item).model)
    if not kind then
        return
    end
    if types.Player.objectIsInstance(actor) then
        actor:sendEvent('JediwindUseHolocron', { item = item, kind = kind })
    end
    return false -- nothing else is done with it
end)

return {
    interfaceName = 'JediwindLoot',
    interface = {
        version = 1,
        --- Rolls a cell's containers now, whatever the cell and whether or not it was
        --- rolled before; with `always`, every container that may hold a find gets one.
        --- Returns how many finds were placed.
        fill = function(cell, always)
            rolled[cell.id] = true
            return fill(cell, always)
        end,
        --- Whether a cell's containers have had their rolls.
        isRolled = function(cell)
            return rolled[cell.id] == true
        end,
    },
    engineHandlers = {
        onObjectActive = function(object)
            -- The first container of a cell to come into play rolls the whole cell.
            if Container.objectIsInstance(object) and object.cell then
                visit(object.cell)
            end
        end,
        onSave = function()
            return { rolled = rolled }
        end,
        onLoad = function(data)
            rolled = (data and data.rolled) or {}
        end,
    },
}
