-- Jediwind playtest: a new game gets the starter kit, and what the player
-- script's test menu and keys ask for that only a global script can do.
local core = require('openmw.core')
local types = require('openmw.types')
local util = require('openmw.util')
local world = require('openmw.world')
local I = require('openmw.interfaces')

local given = false
local home = nil -- { cell = '', position }: the last place outdoors

local starters = {
    { 'single_1', 'green' },
    { 'single_1', 'blue' },
    { 'single_1', 'red' },
    { 'dual_1', 'red' }, -- double-bladed staff
}

--- A place inside an interior: by one of its doors, a step towards the middle.
local function insideOf(cell)
    local doors = cell:getAll(types.Door)
    if #doors == 0 then return nil end
    local door = doors[1].position
    local sum, n = util.vector3(0, 0, 0), 0
    for _, kind in ipairs({ types.Creature, types.NPC, types.Container }) do
        for _, o in ipairs(cell:getAll(kind)) do
            sum, n = sum + o.position, n + 1
        end
    end
    if n == 0 then return door end
    local towards = sum / n - door
    towards = util.vector3(towards.x, towards.y, 0)
    if towards:length() < 1 then return door end
    return door + towards:normalize() * 120
end

local sTrooper = 'scripts/jwplay/trooper.lua'
local trooperRecord = nil

--- Someone in bonemold with a gun and nothing else, so that they fight as a gunner.
local function trooper(player, member)
    if not (trooperRecord and types.NPC.record(trooperRecord)) then
        trooperRecord = world.createRecord(types.NPC.createRecordDraft({
            name = 'Blaster Trooper',
            race = 'dark elf',
            class = 'archer',
            isMale = true,
            head = 'b_n_dark elf_m_head_01',
            hair = 'b_n_dark elf_m_hair_01',
            isAutocalc = true,
        })).id
    end
    local actor = world.createObject(trooperRecord, 1)
    actor:teleport(player.cell, member.position)
    for _, id in ipairs({ 'bonemold_cuirass', 'bonemold_greaves', 'bonemold_boots', 'bonemold_pauldron_l',
        'bonemold_pauldron_r', 'bonemold_helm' }) do
        if types.Armor.records[id] then
            world.createObject(id, 1):moveInto(types.Actor.inventory(actor))
        end
    end
    local weapon, cells = I.JediwindBlasters.giveBlaster(actor, member.gun, 200)
    actor:addScript(sTrooper, { player = player, weapon = weapon, cells = cells })
    print('jwplay: a trooper with ' .. member.gun)
end

return {
    eventHandlers = {
        jwplayTroopers = function(e)
            for _, member in ipairs(e.members) do
                trooper(e.player, member)
            end
        end,
        jwplayTravel = function(e)
            local player = e.player
            if e.cell == 'home' then
                if home then
                    player:teleport(home.cell, home.position)
                    return
                end
                e.cell = 'Balmora' -- never been outdoors: the arena starts inside
            end
            local ok, cell = pcall(world.getCellByName, e.cell)
            local place = ok and cell and insideOf(cell)
            if not place then
                print('jwplay: cannot go to ' .. e.cell)
                return
            end
            player:teleport(cell, place, { onGround = true })
            print('jwplay: went to ' .. e.cell)
        end,
        --- Takes away everyone the encounters, lairs and this menu have made.
        jwplayClear = function()
            local n = 0
            for _, actor in ipairs(world.activeActors) do
                if actor:hasScript('scripts/jediwind/encounteractor.lua') or actor:hasScript(sTrooper) then
                    actor:remove()
                    n = n + 1
                end
            end
            print('jwplay: removed ' .. n)
        end,
        jwplayHour = function(e)
            world.mwscript.getGlobalVariables(e.player).gamehour = e.hour
        end,
    },
    engineHandlers = {
        onPlayerAdded = function(player)
            if given then return end
            given = true
            -- A release's own starter kit gives the same sabers.
            if not core.contentFiles.has('jediwind-starter.omwscripts') then
                for _, s in ipairs(starters) do
                    I.Jediwind.giveSaber(player, s[1], s[2])
                end
                I.Jediwind.givePrism(player, '40e0d0')
            end
            -- The House sabers, the Moonsaber and the Phaseblade (none where their Morrowind swords are missing).
            for _, saber in ipairs({ 'hlaalusaber', 'redoransaber', 'telvannisaber', 'indorilsaber', 'dressaber',
                'moonsaber', 'phaseblade' }) do
                if I.Jediwind.swordSaberRecord(saber) then
                    I.Jediwind.giveSwordSaber(player, saber)
                end
            end
            -- Holocrons, every saber crystal (colourless kyber to attune, bleed and heal) and every lens.
            I.Jediwind.giveHolocron(player, 'jedi', 2)
            I.Jediwind.giveHolocron(player, 'sith', 2)
            I.Jediwind.givePart(player, 'crystal', 'clear', 3)
            for _, id in ipairs({ 'blue', 'green', 'yellow', 'purple', 'orange', 'red', 'white', 'void' }) do
                I.Jediwind.givePart(player, 'crystal', id)
            end
            for _, id in ipairs({ 'cracked', 'needle', 'wide', 'shoto' }) do
                I.Jediwind.givePart(player, 'lens', id)
            end
            -- A blaster rifle and pistol with power cells, to shoot at saber fighters.
            if I.JediwindBlasters then
                I.JediwindBlasters.giveBlaster(player, 'rifle', 300)
                -- The rest of Jedi Academy's guns, which all draw on the same cells.
                for _, gun in ipairs({ 'pistol', 'dl44', 'disruptor', 'bowcaster', 'repeater', 'demp2', 'flechette',
                    'rocket', 'concussion', 'tusken' }) do
                    I.JediwindBlasters.giveBlaster(player, gun, 0)
                end
            end
            print('jwplay: starter kit given')
        end,
        onUpdate = function()
            -- Remember the last place outdoors ("Back outdoors" goes there).
            local player = world.players[1]
            if player and player.cell and player.cell.isExterior then
                home = { cell = '', position = player.position }
            end
        end,
        onSave = function() return { given = given, home = home, trooperRecord = trooperRecord } end,
        onLoad = function(data)
            given = data and data.given or false
            home = data and data.home or nil
            trooperRecord = data and data.trooperRecord or nil
        end,
    },
}
