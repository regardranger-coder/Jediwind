-- Jediwind: Jedi Academy's saber and acrobatics controls that Morrowind has
-- no action for. Every one is a rebindable trigger in the Controls settings.
--   Alternate attack (right button or Alt; Jedi Academy's +altattack): the
--     saber throw.
--   Kata (V): the style's kata, standing or on the move.
--   Saber style (L or the middle button; saberAttackCycle): a single blade
--     cycles fast, medium, strong; with a second single-bladed lightsaber in
--     the pack the cycle goes on to two sabers (the second lit in the off
--     hand, which must be empty: a shield or light there is taken off).
--   Holding jump: a Force jump (Jedi Academy's held +moveup), for those who
--     know it.
--   Dodge (mouse button 4 or H): a roll the way you are moving (back if
--     standing); tapping a direction twice is a quick hop that way.
--   Direction combos while attacking (scripts/jediwind/comborules.lua):
--     forward-forward a lunge, back-back a backstab; attacking during a roll is a roll stab.
-- With Jedi Academy's controls on ([Jediwind] jedi academy controls) the
-- player also runs by default and walks with Shift, as Jedi Academy does.
local async = require('openmw.async')
local core = require('openmw.core')
local input = require('openmw.input')
local self = require('openmw.self')
local storage = require('openmw.storage')
local types = require('openmw.types')
local ui = require('openmw.ui')
local I = require('openmw.interfaces')

local rules = require('scripts.jediwind.comborules')

local l10n = core.l10n('Jediwind')
local jediAcademy = core.jediAcademyControls

-- Combat options on the Jediwind settings page.
local sCombatGroup = 'SettingsJediwindCombat'
local d = rules.defaults
I.Settings.registerGroup {
    key = sCombatGroup,
    page = 'Jediwind',
    l10n = 'Jediwind',
    name = 'combatGroup',
    permanentStorage = true,
    settings = {
        { key = 'combos', renderer = 'checkbox', name = 'combosEnabled', description = 'combosEnabled_description', default = d.combos },
        {
            key = 'comboWindow',
            renderer = 'number',
            name = 'comboWindow',
            description = 'comboWindow_description',
            default = d.comboWindow,
            argument = { min = 0.4, max = 2 },
        },
        { key = 'comboMessages', renderer = 'checkbox', name = 'comboMessages', description = 'comboMessages_description', default = d.comboMessages },
        { key = 'doubleTapDodge', renderer = 'checkbox', name = 'doubleTapDodge', description = 'doubleTapDodge_description', default = d.doubleTapDodge },
        {
            key = 'doubleTapWindow',
            renderer = 'number',
            name = 'doubleTapWindow',
            description = 'doubleTapWindow_description',
            default = d.doubleTapWindow,
            argument = { min = 0.15, max = 0.6 },
        },
        { key = 'easyAcrobatics', renderer = 'checkbox', name = 'easyAcrobatics', description = 'easyAcrobatics_description', default = d.easyAcrobatics },
        {
            key = 'forceJumpHold',
            renderer = 'number',
            name = 'forceJumpHold',
            description = 'forceJumpHold_description',
            default = 0.2,
            argument = { min = 0.05, max = 1 },
        },
        { key = 'gore', renderer = 'checkbox', name = 'goreEnabled', description = 'goreEnabled_description', default = d.gore },
        {
            key = 'dismemberChance',
            renderer = 'number',
            name = 'dismemberChance',
            description = 'dismemberChance_description',
            default = d.dismemberChance,
            argument = { min = 0, max = 1 },
        },
        {
            key = 'goreChunks',
            renderer = 'number',
            name = 'goreChunks',
            description = 'goreChunks_description',
            default = d.goreChunks,
            argument = { min = 0, max = 3 },
        },
    },
}
local combat = storage.playerSection(sCombatGroup)
local function option(key, default)
    local value = combat:get(key)
    if value == nil then return default end
    return value
end

local function sabreReady()
    return types.Actor.getStance(self) == types.Actor.STANCE.Weapon
        and types.Actor.getJediwindSaberStyle(self) ~= 'none'
end

local function altAttack()
    if not sabreReady() then return end
    types.Actor.useJediwindForcePower(self, 'saberthrow')
end

-- The style's kata. It waits a moment for a swing in flight to end.
local function kata()
    if not sabreReady() or I.UI.getMode() ~= nil then return end
    types.Actor.requestJediwindSpecial(self, 'kata')
end

-- The way the player is pushing the movement keys (or stick), nil for none.
local function moveDirection()
    local forward = input.getRangeActionValue('MoveForward') - input.getRangeActionValue('MoveBackward')
    local right = input.getRangeActionValue('MoveRight') - input.getRangeActionValue('MoveLeft')
    return rules.direction(right, forward)
end

-- A dodge roll the way the player is moving, or back when standing still.
local function dodge()
    if not sabreReady() or I.UI.getMode() ~= nil then return end
    types.Actor.requestJediwindDodge(self, moveDirection() or 'back')
end

local chosenStyle = '' -- '' = the weapon's own
local offhandSaber = '' -- record id of the saber lit in the off hand, '' = none

local oneHanded = {
    [types.Weapon.TYPE.ShortBladeOneHand] = true, [types.Weapon.TYPE.LongBladeOneHand] = true,
    [types.Weapon.TYPE.BluntOneHand] = true, [types.Weapon.TYPE.AxeOneHand] = true,
}
local function isSingleSaber(item)
    if not item or not types.Weapon.objectIsInstance(item) then return false end
    local record = types.Weapon.record(item)
    return oneHanded[record.type] == true and record.model:lower():sub(-8) == '.jwsaber'
end

-- A second single-bladed lightsaber in the pack for the off hand: the one
-- used last if it is still there, else the first found. Nil for none.
local function secondSaber()
    local held = types.Actor.getEquipment(self, types.Actor.EQUIPMENT_SLOT.CarriedRight)
    if not isSingleSaber(held) then return nil end
    local found
    for _, item in ipairs(types.Actor.inventory(self):getAll(types.Weapon)) do
        if isSingleSaber(item) and (item ~= held or item.count > 1) then
            if item.recordId == offhandSaber then return item.recordId end
            found = found or item.recordId
        end
    end
    return found
end

local function setOffhand(recordId)
    offhandSaber = recordId or ''
    types.Actor.setJediwindOffhandSaber(self, offhandSaber)
    if offhandSaber ~= '' then
        -- The off hand must be free.
        local equipment = types.Actor.getEquipment(self)
        if equipment[types.Actor.EQUIPMENT_SLOT.CarriedLeft] then
            equipment[types.Actor.EQUIPMENT_SLOT.CarriedLeft] = nil
            types.Actor.setEquipment(self, equipment)
        end
    end
end

local function cycleStyle()
    if not sabreReady() then return end
    local current = types.Actor.getJediwindSaberStyle(self)
    local nextStyle = ({ fast = 'medium', medium = 'strong', strong = 'fast', dual = 'fast' })[current]
    if not nextStyle then
        ui.showMessage(l10n('saberStyleFixed'))
        return
    end
    if current == 'strong' then
        -- After the three single styles: two sabers, if there is a second one to light.
        local second = secondSaber()
        if second then
            setOffhand(second)
            ui.showMessage(l10n('saberStyle_dual'))
            return
        end
    elseif current == 'dual' then
        setOffhand(nil)
    end
    chosenStyle = nextStyle
    types.Actor.setJediwindSaberStyle(self, nextStyle)
    ui.showMessage(l10n('saberStyle_' .. nextStyle))
end

-- Triggers, each with a Jedi Academy default: { device, button }.
local triggers = {
    { key = 'JediwindAltAttack', handler = altAttack, default = { 'mouse', 3 } },
    { key = 'JediwindAltAttackKey', handler = altAttack, default = { 'keyboard', input.KEY.LeftAlt } },
    { key = 'JediwindKata', handler = kata, default = { 'keyboard', input.KEY.V } },
    { key = 'JediwindSaberStyle', handler = cycleStyle, default = { 'keyboard', input.KEY.L } },
    { key = 'JediwindSaberStyleMouse', handler = cycleStyle, default = { 'mouse', 2 } },
    { key = 'JediwindDodge', handler = dodge, default = { 'keyboard', input.KEY.H } },
    { key = 'JediwindDodgeMouse', handler = dodge, default = { 'mouse', 4 } },
    -- scripts/jediwind/prism.lua: the Prismsaber's tuning window
    { key = 'JediwindPrism', handler = function()
        if I.JediwindPrism then I.JediwindPrism.open() end
    end, default = { 'keyboard', input.KEY.K } },
    -- scripts/jediwind/truebalance.lua
    { key = 'JediwindTrueBalance', handler = function()
        if I.JediwindTrueBalance then I.JediwindTrueBalance.use() end
    end, default = { 'keyboard', input.KEY.G } },
}
local settings = {}
for _, t in ipairs(triggers) do
    input.registerTrigger {
        key = t.key,
        l10n = 'Jediwind',
        name = t.key .. '_name',
        description = t.key .. '_description',
    }
    input.registerTriggerHandler(t.key, async:callback(function()
        -- Not while talking (the world is not paused then).
        if I.JediwindDialogue and I.JediwindDialogue.getActor() then return end
        t.handler()
    end))
    settings[#settings + 1] = {
        key = t.key,
        renderer = 'inputBinding',
        name = t.key .. '_name',
        description = t.key .. '_description',
        default = t.key,
        argument = { key = t.key, type = 'trigger' },
    }
end
I.Settings.registerGroup {
    key = 'SettingsJediwindControls',
    page = 'OMWControls',
    l10n = 'Jediwind',
    name = 'saberControls',
    permanentStorage = true,
    settings = settings,
}

-- Defaults once; a binding the player clears later stays cleared. With
-- Morrowind's controls (the default, version 2) the right button stays
-- Morrowind's menus, so the alternate attack is Alt only; a right-button
-- binding left from Jedi Academy's controls is let go.
local bindings = storage.playerSection('OMWInputBindings')
local state = storage.playerSection('JediwindControls')
local function rightButton(binding)
    return binding and binding.device == 'mouse' and binding.button == 3
end
local function setDefaults()
    -- Keys added after the first defaults: bound once, in either controls.
    for _, key in ipairs({ 'JediwindPrism', 'JediwindDodge', 'JediwindDodgeMouse', 'JediwindKata', 'JediwindTrueBalance' }) do
        if not state:get('bound.' .. key) then
            for _, t in ipairs(triggers) do
                if t.key == key and bindings:get(key) == nil then
                    bindings:set(key, { device = t.default[1], button = t.default[2], type = 'trigger', key = key })
                end
            end
            state:set('bound.' .. key, true)
        end
    end
    local version = state:get('defaultsVersion') or 0
    if jediAcademy then
        if version >= 1 then return end
        for _, t in ipairs(triggers) do
            if bindings:get(t.key) == nil then
                bindings:set(t.key, { device = t.default[1], button = t.default[2], type = 'trigger', key = t.key })
            end
        end
        storage.playerSection('SettingsOMWControls'):set('alwaysRun', true)
        state:set('defaultsVersion', 1)
        return
    end
    if version >= 2 then return end
    for _, t in ipairs(triggers) do
        local current = bindings:get(t.key)
        if rightButton(current) then
            bindings:set(t.key, nil)
        elseif current == nil and version < 1 and not (t.default[1] == 'mouse' and t.default[2] == 3) then
            bindings:set(t.key, { device = t.default[1], button = t.default[2], type = 'trigger', key = t.key })
        end
    end
    state:set('defaultsVersion', 2)
end

-- Held jump: a Force jump once jump has been held this long (the combat
-- option), with either set of controls (whatever key jump is bound to).
local jumpHeld = 0
local forceJumped = false

-- Direction combos and double-tap dodges.
local tracker = rules.newTracker()
local clock = 0
local lastAttackPress = -math.huge
local attackBefore = false
local easySent = nil

local function updateCombos(dt)
    clock = clock + dt
    local direction = I.UI.getMode() == nil and moveDirection() or nil
    local window = math.max(option('comboWindow', d.comboWindow), option('doubleTapWindow', d.doubleTapWindow))
    local tapped = rules.feed(tracker, direction, clock, window)
    local attackHeld = input.isActionPressed(input.ACTION.Use) and I.UI.getMode() == nil
    local attackPressed = attackHeld and not attackBefore
    attackBefore = attackHeld
    if attackPressed then lastAttackPress = clock end
    if not sabreReady() then
        return
    end
    local attacking = attackHeld or clock - lastAttackPress <= d.attackGrace
    if attacking and option('combos', d.combos) and (tapped or attackPressed) then
        local move = rules.match(tracker, clock, option('comboWindow', d.comboWindow),
            types.Actor.getJediwindSaberStyle(self))
        if move then
            rules.clear(tracker)
            types.Actor.requestJediwindSpecial(self, move)
            if option('comboMessages', d.comboMessages) then
                ui.showMessage(l10n('combo_' .. move))
            end
            return
        end
    end
    if tapped and not attacking and option('doubleTapDodge', d.doubleTapDodge) then
        local twice = rules.doubleTap(tracker, option('doubleTapWindow', d.doubleTapWindow))
        if twice then
            rules.clear(tracker)
            -- A double tap is the quick hop; the dodge key is the roll.
            types.Actor.requestJediwindDodge(self, twice, 'hop')
        end
    end
end

local function sendEasyAcrobatics()
    local easy = option('easyAcrobatics', d.easyAcrobatics) and true or false
    if easy ~= easySent then
        easySent = easy
        types.Actor.setJediwindEasyAcrobatics(self, easy)
    end
end

-- Saber gore is the same for everyone in the world; the player's settings set it.
local goreSent = nil
local function sendGore()
    local enabled = option('gore', d.gore) and true or false
    local chance = math.max(0, math.min(1, option('dismemberChance', d.dismemberChance)))
    local chunks = math.max(0, math.min(3, option('goreChunks', d.goreChunks)))
    local sent = tostring(enabled) .. ' ' .. chance .. ' ' .. chunks
    if sent ~= goreSent then
        goreSent = sent
        types.Actor.setJediwindGore(self, enabled, chance, chunks)
    end
end

local initialized = false
return {
    engineHandlers = {
        onFrame = function(dt)
            if not initialized then
                initialized = true
                setDefaults()
            end
            sendEasyAcrobatics()
            sendGore()
            updateCombos(dt)
            if input.isActionPressed(input.ACTION.Jump) and I.UI.getMode() == nil then
                jumpHeld = jumpHeld + dt
                if not forceJumped and jumpHeld >= option('forceJumpHold', 0.2) then
                    forceJumped = true
                    if types.Actor.getJediwindForcePowerLevel(self, 'jump') > 0 then
                        types.Actor.useJediwindForcePower(self, 'jump')
                    end
                end
            else
                jumpHeld = 0
                forceJumped = false
            end
        end,
        onSave = function()
            return { style = chosenStyle, offhand = offhandSaber }
        end,
        onLoad = function(data)
            chosenStyle = data and data.style or ''
            if chosenStyle ~= '' then
                types.Actor.setJediwindSaberStyle(self, chosenStyle)
            end
            offhandSaber = data and data.offhand or ''
            if offhandSaber ~= '' then
                types.Actor.setJediwindOffhandSaber(self, offhandSaber)
            end
        end,
    },
}
