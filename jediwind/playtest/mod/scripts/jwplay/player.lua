-- Jediwind playtest: the test menu (Shift+F10), a window of buttons that
-- brings in opponents, sets the player's side and skills and goes places.
-- Keys from earlier playtests still work (hold Shift):
--   F1 Sith ambush, F2 Wind patrol, F3 battle, F4 lone Sith, F5 Sith lair,
--   F6 Wind lair, F7 back outdoors, F8 full dark side, F9 +5 levels, F12 help
local async = require('openmw.async')
local core = require('openmw.core')
local input = require('openmw.input')
local nearby = require('openmw.nearby')
local self = require('openmw.self')
local types = require('openmw.types')
local ui = require('openmw.ui')
local util = require('openmw.util')
local I = require('openmw.interfaces')
local hf = require('scripts.jediwind.hudframe')

local Actor = types.Actor
local help = 'Jediwind playtest: Shift+F10 opens the test menu (opponents, dark side, skills, places).'
local sArena = 'vivec, arena pit'

-- What the buttons and keys do ----------------------------------------------

local function encounter(kind)
    if not (self.cell and self.cell.isExterior) then
        ui.showMessage('Road encounters happen outdoors: go outside first.')
        return
    end
    -- Ahead if there is room, else to the sides, else behind.
    local yaw = self.rotation:getYaw()
    for _, turn in ipairs({ { 0, 'ahead' }, { 90, 'to your right' }, { -90, 'to your left' }, { 180, 'behind you' } }) do
        local angle = yaw + math.rad(turn[1])
        if I.JediwindEncounters.start(kind, util.vector3(math.sin(angle), math.cos(angle), 0)) then
            ui.showMessage('A ' .. kind .. ' waits ' .. turn[2] .. '.')
            return
        end
    end
    ui.showMessage('No room for a ' .. kind .. ' here. Go to open ground, or try again in a few seconds if you just arrived.')
end

local function travel(cell)
    core.sendGlobalEvent('jwplayTravel', { player = self.object, cell = cell })
end

--- Gives each member a place in front of the player, on ground they can walk from.
local function findPlaces(members, distance)
    local yaw = self.rotation:getYaw()
    local ahead = self.position + util.vector3(math.sin(yaw), math.cos(yaw), 0) * distance
    local options = { agentBounds = Actor.getPathfindingAgentBounds(self) }
    for _, member in ipairs(members) do
        local place = nil
        for _, centre in ipairs({ ahead, self.position }) do
            local point = nearby.findRandomPointAroundCircle(centre, 250, options)
            if point and (point - self.position):length() > 120
                and nearby.findPath(self.position, point, options) == nearby.FIND_PATH_STATUS.Success then
                place = point
                break
            end
        end
        member.position = place or (self.position + util.vector3(math.sin(yaw), math.cos(yaw), 0) * 200)
    end
end

--- Opponents with sabers.
local function fight(members)
    findPlaces(members, 450)
    core.sendGlobalEvent('JediwindSpawnEncounter', {
        player = self.object,
        kind = 'duelist', -- they come for the player at once
        members = members,
        playerLevel = Actor.stats.level(self).current,
        lightHostile = true,
    })
end

--- Opponents with Jedi Academy's guns (keys of blasterrules.kinds).
local function shootout(guns)
    local members = {}
    for i, gun in ipairs(guns) do
        members[i] = { gun = gun }
    end
    findPlaces(members, 700)
    core.sendGlobalEvent('jwplayTroopers', { player = self.object, members = members })
end

local refillIn = nil -- seconds until a refill: new skills raise the most a moment later

local function refill()
    for _, name in ipairs({ 'health', 'magicka', 'fatigue' }) do
        local stat = Actor.stats.dynamic[name](self)
        stat.current = stat.base + stat.modifier
    end
    local _, most = Actor.getJediwindForce(self)
    Actor.setJediwindForce(self, most)
end

local sSkills = { 'longblade', 'shortblade', 'bluntweapon', 'axe', 'spear', 'handtohand', 'marksman', 'block',
    'acrobatics', 'athletics', 'mysticism' }
local sAttributes = { 'strength', 'agility', 'speed', 'endurance', 'willpower', 'luck' }

local function train(value, health)
    for _, name in ipairs(sSkills) do
        types.NPC.stats.skills[name](self).base = value
    end
    for _, name in ipairs(sAttributes) do
        Actor.stats.attributes[name](self).base = value
    end
    Actor.stats.dynamic.health(self).base = health
    refillIn = 0.3
end

--- Points only ever grow, so a side is reached by adding enough to it. 150 is
--- where the dark side's look and Force costs are at their fullest.
local function walk(side)
    local _, _, rating = I.JediwindAlignment.get()
    local goal = side == 'light' and 160 or side == 'dark' and -160 or 0
    if goal > rating then
        I.JediwindAlignment.add('light', goal - rating)
    elseif goal < rating then
        I.JediwindAlignment.add('dark', rating - goal)
    end
    if side ~= 'neutral' then
        -- Level 3 of a side's powers also needs Mysticism 75.
        local mysticism = types.NPC.stats.skills.mysticism(self)
        mysticism.base = math.max(mysticism.base, 80)
    end
    print('jwplay: ' .. side .. ' side, rating was ' .. rating)
end

local function levels(n)
    local level = Actor.stats.level(self)
    level.current = level.current + n
    ui.showMessage('Level ' .. level.current .. ': opponents grow with you.')
end

--- Character creation keeps weapons, magic and more locked until it is over. This lifts
--- the locks at once and leaves character creation itself to go on as it would.
local function unlock()
    local switches = types.Player.CONTROL_SWITCH
    for _, name in ipairs({ 'Controls', 'Fighting', 'Jumping', 'Looking', 'Magic', 'ViewMode', 'VanityMode' }) do
        if switches[name] then
            types.Player.setControlSwitch(self, switches[name], true)
        end
    end
    ui.showMessage('Weapons, powers and the view are unlocked.')
    print('jwplay: controls unlocked')
end

local function hour(h)
    core.sendGlobalEvent('jwplayHour', { player = self.object, hour = h })
end

local staff = { saber = 'dual_1', colour = 'red' }
local columns = {
    {
        title = 'FIGHT',
        { 'Sith Acolyte (easy)', function() fight({ { side = 'dark', rank = 1 } }) end },
        { 'Sith, single saber', function() fight({ { side = 'dark', rank = 2, saber = 'single_1', colour = 'red' } }) end },
        { 'Sith, staff', function() fight({ { side = 'dark', rank = 2, saber = staff.saber, colour = staff.colour } }) end },
        { 'Sith Lord (hard)', function() fight({ { side = 'dark', rank = 3 } }) end },
        { 'Two Sith at once', function() fight({ { side = 'dark', rank = 2 }, { side = 'dark', rank = 2 } }) end },
        { 'Three Sith at once', function()
            fight({ { side = 'dark', rank = 1 }, { side = 'dark', rank = 2 }, { side = 'dark', rank = 1 } })
        end },
        { 'A light side master', function() fight({ { side = 'light', rank = 3 } }) end },
        { 'Trooper, blaster rifle', function() shootout({ 'rifle' }) end },
        { 'Three troopers, mixed guns', function() shootout({ 'rifle', 'bowcaster', 'repeater' }) end },
        { 'Remove them all', function() core.sendGlobalEvent('jwplayClear') end },
    },
    {
        title = 'YOU',
        { 'Full dark side', function() walk('dark') end },
        { 'Full light side', function() walk('light') end },
        { 'Neutral', function() walk('neutral') end },
        { 'Skills 30 (novice)', function() train(30, 80) end },
        { 'Skills 80 (expert)', function() train(80, 200) end },
        { 'Skills 100 (master)', function() train(100, 300) end },
        { 'Refill health and Force', refill },
        { 'Five levels up', function() levels(5) end },
        { 'RPG Mode / Duel Mode', function()
            I.JediwindDuelMode.setDuel(not I.JediwindDuelMode.isDuel())
        end },
        { 'Unlock fighting now', unlock },
    },
    {
        title = 'PLACES',
        { 'Vivec arena (indoors)', function() travel('Vivec, Arena Pit') end },
        { 'Sith lair', function() travel('Andalen Ancestral Tomb') end },
        { 'Light side lair', function() travel('Aleft') end },
        { 'Back outdoors', function() travel('home') end },
        { 'Noon', function() hour(12) end },
        { 'Midnight', function() hour(0) end },
        { 'Road: Sith ambush', function() encounter('ambush') end },
        { 'Road: battle', function() encounter('battle') end },
    },
}

-- The window -----------------------------------------------------------------

local sPad, sGap, sButton, sRow = 20, 14, util.vector2(210, 30), 36
local sTop = 78
local sSize = util.vector2(2 * sPad + #columns * sButton.x + (#columns - 1) * sGap, sTop + 10 * sRow + 48)
local window, modeSeen = nil, false

local function image(position, size, tint, alpha)
    return {
        type = ui.TYPE.Image,
        props = { resource = hf.white, color = tint, alpha = alpha or 1, position = position, size = size },
    }
end

local function close()
    modeSeen = false
    if window then
        window:destroy()
        window = nil
    end
    if I.UI.getMode() == 'Interface' then
        I.UI.setMode()
    end
end

--- What clicking a button does: back to the game, then its action.
local function press(entry)
    close()
    entry[2]()
end

local function button(entry, position, palette)
    return {
        type = ui.TYPE.Widget,
        props = { position = position, size = sButton },
        content = ui.content {
            image(util.vector2(0, 0), sButton, palette.slotEdge),
            image(util.vector2(1, 1), sButton - util.vector2(2, 2), palette.slot),
            hf.text(entry[1], {
                relativePosition = util.vector2(0.5, 0.5),
                anchor = util.vector2(0.5, 0.5),
                textSize = 15,
                textColor = palette.accent,
            }),
        },
        events = { mousePress = async:callback(function() press(entry) end) },
    }
end

local function open()
    if window then
        close()
        return
    end
    local palette = hf.palette()
    local content = { image(util.vector2(0, 0), sSize, util.color.rgb(0.01, 0.01, 0.015), 0.92) }
    hf.frame(content, util.vector2(0, 0), sSize, nil, true)
    content[#content + 1] = hf.text('PLAYTEST', { position = util.vector2(sPad, 16), textSize = 19, textColor = palette.accent })
    for c, column in ipairs(columns) do
        local x = sPad + (c - 1) * (sButton.x + sGap)
        content[#content + 1] = hf.text(column.title, {
            position = util.vector2(x, sTop - 24), textSize = 14, textColor = palette.dim })
        for r, entry in ipairs(column) do
            content[#content + 1] = button(entry, util.vector2(x, sTop + (r - 1) * sRow), palette)
        end
    end
    local _, _, rating, side = I.JediwindAlignment.get()
    content[#content + 1] = hf.text(string.format(
        'You: %s side (rating %d), level %d.   Shift+F10 or Esc closes.   Console ~  tgm: cannot die.',
        side, rating, Actor.stats.level(self).current), {
        position = util.vector2(sPad, sSize.y - 36), textSize = 14, textColor = palette.text })
    modeSeen = I.UI.getMode() == 'Interface'
    if I.UI.getMode() == nil then
        I.UI.setMode('Interface', { windows = {} })
    end
    window = ui.create({
        layer = 'Windows',
        type = ui.TYPE.Widget,
        props = { relativePosition = util.vector2(0.5, 0.5), anchor = util.vector2(0.5, 0.5), size = sSize },
        content = ui.content(content),
    })
end

-- Keys and the start of a game ----------------------------------------------

local keys = {
    [input.KEY.F1] = function() encounter('ambush') end,
    [input.KEY.F2] = function() encounter('patrol') end,
    [input.KEY.F3] = function() encounter('battle') end,
    [input.KEY.F4] = function() encounter('duelist') end,
    [input.KEY.F5] = function() travel('Andalen Ancestral Tomb') end,
    [input.KEY.F6] = function() travel('Aleft') end,
    [input.KEY.F7] = function() travel('home') end,
    [input.KEY.F8] = function() walk('dark') end,
    [input.KEY.F9] = function() levels(5) end,
    [input.KEY.F12] = function() ui.showMessage(help) end,
}

--- A saber in hand and drawn, for the quick starts.
local function arm()
    for _, item in ipairs(Actor.inventory(self):getAll(types.Weapon)) do
        local record = types.Weapon.record(item)
        if record.model:lower():find('single_1%.green') then
            local equipment = Actor.getEquipment(self)
            equipment[Actor.EQUIPMENT_SLOT.CarriedRight] = item
            Actor.setEquipment(self, equipment)
            return true
        end
    end
    return false
end

local elapsed = 0
local fresh = false -- a new game, not a loaded one
local ready = false
local openIn = nil -- seconds until the menu opens by itself (the game pauses then)
return {
    interfaceName = 'JediwindPlaytest',
    interface = { version = 1, open = open, press = press, columns = columns },
    engineHandlers = {
        onInit = function() fresh = true end,
        onLoad = function() fresh = false end,
        onKeyPress = function(key)
            if not key.withShift then return end
            if key.code == input.KEY.F10 then
                if window or I.UI.getMode() == nil then open() end
                return
            end
            local action = I.UI.getMode() == nil and keys[key.code]
            if action then action() end
        end,
        onFrame = function()
            if window then
                if I.UI.getMode() == 'Interface' then
                    modeSeen = true
                elseif modeSeen then
                    close() -- the player left the menu (Escape)
                end
            end
        end,
        onUpdate = function(dt)
            if refillIn then
                refillIn = refillIn - dt
                if refillIn <= 0 then
                    refillIn = nil
                    refill()
                end
            end
            if openIn then
                openIn = openIn - dt
                if openIn <= 0 then
                    openIn = nil
                    if not window and I.UI.getMode() == nil then open() end
                end
            end
            if ready then return end
            elapsed = elapsed + dt
            if elapsed < 1.5 or I.UI.getMode() ~= nil then return end
            ready = true
            -- The launcher's arena starts: trained, a saber in hand and the menu open.
            if fresh and self.cell and string.lower(self.cell.name or '') == sArena then
                train(80, 200)
                print('jwplay: arena start, armed ' .. tostring(arm()))
                openIn = 0.6 -- after the refill
            else
                ui.showMessage(help)
            end
        end,
    },
}
