-- Jediwind: blasters (global script). Makes the blaster and power cell items
-- (records made on first use, their models built from the user's Jedi Academy
-- install or in code), and gives everyone in the world who carries a bow or a
-- crossbow a blaster in its place. The rules, and who is left alone, are in
-- scripts/jediwind/blasterrules.lua.
--
-- The exchange is off where ranged weapons are blasters already
-- ([Jediwind] ranged weapons as blasters, as in Starwind) and with
-- [Jediwind] blasters for archers = false.
--
-- From the console:
--   luag  I.JediwindBlasters.giveBlaster(world.players[1], 'rifle', 60)
-- The guns: pistol, rifle, dl44, disruptor, bowcaster, repeater, demp2, flechette, rocket,
-- concussion, tusken (scripts/jediwind/blasterrules.lua, M.kinds).

local core = require('openmw.core')
local types = require('openmw.types')
local world = require('openmw.world')

local rules = require('scripts.jediwind.blasterrules')

local Weapon = types.Weapon
local Actor = types.Actor

local recordIds = {} -- 'blaster.<kind>', 'blaster.from.<bow id>', 'cell', 'cell.from.<arrow id>' -> record id
local wielderScript = 'scripts/jediwind/blasterwielder.lua'

local function sameModel(record, model)
    local file = model:match('[^/]+$'):lower()
    return record ~= nil and record.model:lower():sub(-#file) == file
end

local function cached(key, model)
    local id = recordIds[key]
    local record = id and Weapon.records[id]
    if record and sameModel(record, model) then
        return id
    end
    return nil
end

--- Record id of a blaster as an item of its own: 'pistol', 'rifle', or another of rules.kinds.
local function blasterRecord(kind)
    local k = rules.kinds[kind]
    if not k then
        error('no such blaster: ' .. tostring(kind))
    end
    local key = 'blaster.' .. kind
    local id = cached(key, k.model)
    if not id then
        id = world.createRecord(Weapon.createRecordDraft({
            name = k.name, model = k.model, icon = k.icon, type = rules.TYPE.crossbow,
            chopMinDamage = k.damage, chopMaxDamage = k.damage,
            speed = k.speed, reach = 1, weight = k.weight, value = k.value, health = k.health,
            enchantCapacity = k.enchantCapacity,
        })).id
        recordIds[key] = id
    end
    return id
end

--- Record id of the plain power cell.
local function cellRecord()
    local id = cached('cell', rules.cell.model)
    if not id then
        local c = rules.cell
        id = world.createRecord(Weapon.createRecordDraft({
            name = c.name, model = c.model, icon = c.icon, type = rules.TYPE.bolt,
            chopMinDamage = c.damage[1], chopMaxDamage = c.damage[2],
            speed = 1, reach = 1, weight = c.weight, value = c.value, health = 1,
        })).id
        recordIds.cell = id
    end
    return id
end

--- Record id of the blaster that takes the place of a bow or crossbow record.
local function blasterInPlaceOf(source)
    local b = rules.blasterFor(source)
    local key = 'blaster.from.' .. source.id:lower()
    local id = cached(key, b.model)
    if not id then
        id = world.createRecord(Weapon.createRecordDraft({
            template = source,
            name = b.name, model = b.model, icon = b.icon, type = b.type,
            chopMinDamage = b.chopMinDamage, chopMaxDamage = b.chopMaxDamage,
            slashMinDamage = 0, slashMaxDamage = 0, thrustMinDamage = 0, thrustMaxDamage = 0,
            speed = b.speed,
        })).id
        recordIds[key] = id
    end
    return id
end

--- Record id of the power cell that takes the place of an arrow or bolt record.
local function cellInPlaceOf(source)
    local c = rules.cellFor(source)
    local key = 'cell.from.' .. source.id:lower()
    local id = cached(key, c.model)
    if not id then
        id = world.createRecord(Weapon.createRecordDraft({
            template = source,
            name = c.name, model = c.model, icon = c.icon, type = c.type,
        })).id
        recordIds[key] = id
    end
    return id
end

--- Creates a blaster (a key of rules.kinds: 'pistol', 'rifle', 'bowcaster', ...) and `cells` power cells
--- (default: what the kind comes with, else 40) in the actor's inventory.
local function giveBlaster(actor, kind, cells)
    local inventory = Actor.inventory(actor)
    local weapon = world.createObject(blasterRecord(kind), 1)
    weapon:moveInto(inventory)
    cells = cells or rules.kinds[kind].cells or 40
    local ammunition
    if cells > 0 then
        ammunition = world.createObject(cellRecord(), cells)
        ammunition:moveInto(inventory)
    end
    return weapon, ammunition
end

local function enabled()
    return core.jediwindBlastersForArchers and not core.jediwindRangedAsBlasters
end

-- Whether a script or dialogue looks for an item: asked of the engine once for each record.
local scriptsUse = {}
local function usedByScripts(id)
    local known = scriptsUse[id]
    if known == nil then
        known = core.jediwindScriptsUseItem(id) and true or false
        scriptsUse[id] = known
    end
    return known
end

local function describe(item)
    local record = Weapon.record(item)
    return {
        id = item.recordId, type = record.type, model = record.model, name = record.name,
        enchant = record.enchant, mwscript = record.mwscript, count = item.count,
        scriptsUse = usedByScripts(record.id),
    }
end

--- Exchanges the actor's bows and crossbows for blasters, if the rules allow. Returns whether anything changed.
local function arm(actor)
    if not (actor and actor:isValid() and actor.count > 0 and types.NPC.objectIsInstance(actor)) then
        return false
    end
    if types.Player.objectIsInstance(actor) then
        return false
    end
    local inventory = Actor.inventory(actor)
    if not inventory:isResolved() then
        inventory:resolve()
    end
    local weapons = inventory:getAll(Weapon)
    local items, any = {}, false
    for _, item in ipairs(weapons) do
        local d = describe(item)
        items[#items + 1] = d
        any = any or rules.isLauncher(d)
    end
    if not any then
        return false
    end
    local services = types.NPC.record(actor).servicesOffered
    local plan = rules.plan(items, {
        dead = Actor.isDead(actor),
        sellsWeapons = services ~= nil and services.Weapon == true,
    })
    if not plan then
        return false
    end

    local held = Actor.getEquipment(actor, Actor.EQUIPMENT_SLOT.CarriedRight)
    local loaded = Actor.getEquipment(actor, Actor.EQUIPMENT_SLOT.Ammunition)
    local exchange = {} -- record id -> 'launcher' | 'ammunition'
    for _, id in ipairs(plan.launchers) do exchange[id] = 'launcher' end
    for _, id in ipairs(plan.ammunition) do exchange[id] = 'ammunition' end
    local wield, load
    -- Every stack of each record (stacks differ by condition).
    for _, old in ipairs(weapons) do
        local what = exchange[old.recordId]
        if what == 'launcher' then
            local wasHeld = held ~= nil and held == old
            local new = world.createObject(blasterInPlaceOf(Weapon.record(old)), old.count)
            old:remove()
            new:moveInto(inventory)
            if wasHeld then wield = new end
        elseif what == 'ammunition' then
            local wasLoaded = loaded ~= nil and loaded == old
            local new = world.createObject(cellInPlaceOf(Weapon.record(old)), old.count)
            old:remove()
            new:moveInto(inventory)
            if wasLoaded or not load then load = new end
        end
    end
    if plan.cells > 0 then
        local new = world.createObject(cellRecord(), plan.cells)
        new:moveInto(inventory)
        load = load or new
    end
    if wield then
        if not actor:hasScript(wielderScript) then
            actor:addScript(wielderScript)
        end
        actor:sendEvent('JediwindWieldBlaster', { weapon = wield, ammunition = load })
    end
    print('Jediwind: ' .. actor.recordId .. ' carries a blaster now (' .. #plan.launchers .. ' exchanged)')
    return true
end

-- People who came into the world, a few looked at each frame.
local waiting = {}

return {
    interfaceName = 'JediwindBlasters',
    interface = {
        version = 1,
        blasterRecord = blasterRecord,
        cellRecord = cellRecord,
        giveBlaster = giveBlaster,
        --- Exchanges an NPC's bows and crossbows for blasters now, if the rules allow (scripts/jediwind/blasterrules.lua).
        arm = arm,
    },
    engineHandlers = {
        onActorActive = function(actor)
            if enabled() and types.NPC.objectIsInstance(actor) then
                waiting[#waiting + 1] = actor
            end
        end,
        onUpdate = function()
            for _ = 1, 3 do
                local actor = table.remove(waiting)
                if not actor then return end
                local ok, err = pcall(arm, actor)
                if not ok then
                    print('Jediwind: blasters: ' .. tostring(err))
                end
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
