-- Jediwind: Jedi Academy's saber and acrobatics controls that Morrowind has
-- no action for. Every one is a rebindable trigger in the Controls settings.
--   Alternate attack (right button or Alt; Jedi Academy's +altattack): the
--     saber throw; with attack held, the style's kata.
--   Saber style (L or the middle button; saberAttackCycle): a single blade
--     cycles fast, medium, strong.
--   Holding jump: a Force jump (Jedi Academy's held +moveup), for those who
--     know it.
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

local l10n = core.l10n('Jediwind')
local jediAcademy = core.jediAcademyControls

local function sabreReady()
    return types.Actor.getStance(self) == types.Actor.STANCE.Weapon
        and types.Actor.getJediwindSaberStyle(self) ~= 'none'
end

local function altAttack()
    if not sabreReady() then return end
    if input.isActionPressed(input.ACTION.Use) then
        types.Actor.requestJediwindKata(self)
    else
        types.Actor.useJediwindForcePower(self, 'saberthrow')
    end
end

local chosenStyle = '' -- '' = the weapon's own
local function cycleStyle()
    if not sabreReady() then return end
    local current = types.Actor.getJediwindSaberStyle(self)
    local nextStyle = ({ fast = 'medium', medium = 'strong', strong = 'fast' })[current]
    if not nextStyle then
        ui.showMessage(l10n('saberStyleFixed'))
        return
    end
    chosenStyle = nextStyle
    types.Actor.setJediwindSaberStyle(self, nextStyle)
    ui.showMessage(l10n('saberStyle_' .. nextStyle))
end

-- Triggers, each with a Jedi Academy default: { device, button }.
local triggers = {
    { key = 'JediwindAltAttack', handler = altAttack, default = { 'mouse', 3 } },
    { key = 'JediwindAltAttackKey', handler = altAttack, default = { 'keyboard', input.KEY.LeftAlt } },
    { key = 'JediwindSaberStyle', handler = cycleStyle, default = { 'keyboard', input.KEY.L } },
    { key = 'JediwindSaberStyleMouse', handler = cycleStyle, default = { 'mouse', 2 } },
    -- scripts/jediwind/prism.lua: the Prismsaber's tuning window
    { key = 'JediwindPrism', handler = function()
        if I.JediwindPrism then I.JediwindPrism.open() end
    end, default = { 'keyboard', input.KEY.K } },
}
local settings = {}
for _, t in ipairs(triggers) do
    input.registerTrigger {
        key = t.key,
        l10n = 'Jediwind',
        name = t.key .. '_name',
        description = t.key .. '_description',
    }
    input.registerTriggerHandler(t.key, async:callback(t.handler))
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
    for _, key in ipairs({ 'JediwindPrism' }) do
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

-- Held jump: a Force jump once jump has been held this long, with either
-- set of controls (whatever key jump is bound to).
local sForceJumpHold = 0.2
local jumpHeld = 0
local forceJumped = false

local initialized = false
return {
    engineHandlers = {
        onFrame = function(dt)
            if not initialized then
                initialized = true
                setDefaults()
            end
            if input.isActionPressed(input.ACTION.Jump) and I.UI.getMode() == nil then
                jumpHeld = jumpHeld + dt
                if not forceJumped and jumpHeld >= sForceJumpHold then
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
            return { style = chosenStyle }
        end,
        onLoad = function(data)
            chosenStyle = data and data.style or ''
            if chosenStyle ~= '' then
                types.Actor.setJediwindSaberStyle(self, chosenStyle)
            end
        end,
    },
}
