-- Jediwind: the player's Force powers (milestone 13) and Force pool
-- (milestone 11). Every power has an input trigger, rebindable in the
-- Controls settings; by default Z (push), X (pull), C (jump) and V (heal) use
-- a power directly, N and B select the next and previous power known, and G
-- uses the selected one. A bar above the health, magicka and fatigue bars
-- shows the pool, and the selected power and its level stand next to it.
-- The engine does the rest (CharacterController::updateJediwindForce); this
-- script also keeps the pool and the selection in the save.
local async = require('openmw.async')
local core = require('openmw.core')
local input = require('openmw.input')
local self = require('openmw.self')
local storage = require('openmw.storage')
local types = require('openmw.types')
local ui = require('openmw.ui')
local util = require('openmw.util')
local I = require('openmw.interfaces')

local l10n = core.l10n('Jediwind')

-- Menu order; `key` is the default binding, if any.
local powers = {
    { power = 'push', trigger = 'JediwindForcePush', key = input.KEY.Z },
    { power = 'pull', trigger = 'JediwindForcePull', key = input.KEY.X },
    { power = 'jump', trigger = 'JediwindForceJump', key = input.KEY.C },
    { power = 'heal', trigger = 'JediwindForceHeal', key = input.KEY.V },
    { power = 'speed', trigger = 'JediwindForceSpeed' },
    { power = 'sense', trigger = 'JediwindForceSense' },
    { power = 'mindtrick', trigger = 'JediwindForceMindtrick' },
    { power = 'protect', trigger = 'JediwindForceProtect' },
    { power = 'absorb', trigger = 'JediwindForceAbsorb' },
    { power = 'grip', trigger = 'JediwindForceGrip' },
    { power = 'lightning', trigger = 'JediwindForceLightning' },
    { power = 'drain', trigger = 'JediwindForceDrain' },
    { power = 'rage', trigger = 'JediwindForceRage' },
    { power = 'saberthrow', trigger = 'JediwindForceSaberthrow' },
}
local controls = {
    { trigger = 'JediwindForceUse', key = input.KEY.G },
    { trigger = 'JediwindForceNext', key = input.KEY.N },
    { trigger = 'JediwindForcePrevious', key = input.KEY.B },
}

local selected = 1 -- index into `powers`
local shownSelection = nil

local function use(power)
    types.Actor.useJediwindForcePower(self, power)
end

local function known(index)
    return types.Actor.getJediwindForcePowerLevel(self, powers[index].power) > 0
end

local function selectPower(step)
    for _ = 1, #powers do
        selected = (selected - 1 + step) % #powers + 1
        if known(selected) then
            return
        end
    end
end

local settings = {}
local function addTrigger(trigger, handler)
    input.registerTrigger {
        key = trigger,
        l10n = 'Jediwind',
        name = trigger .. '_name',
        description = trigger .. '_description',
    }
    input.registerTriggerHandler(trigger, async:callback(handler))
    settings[#settings + 1] = {
        key = trigger,
        renderer = 'inputBinding',
        name = trigger .. '_name',
        description = trigger .. '_description',
        default = trigger,
        argument = { key = trigger, type = 'trigger' },
    }
end

addTrigger('JediwindForceUse', function() use(powers[selected].power) end)
addTrigger('JediwindForceNext', function() selectPower(1) end)
addTrigger('JediwindForcePrevious', function() selectPower(-1) end)
for _, p in ipairs(powers) do
    addTrigger(p.trigger, function() use(p.power) end)
end

I.Settings.registerGroup {
    key = 'SettingsJediwindForce',
    page = 'OMWControls',
    l10n = 'Jediwind',
    name = 'forcePowers',
    permanentStorage = true,
    settings = settings,
}

-- Default keys, once per set of defaults: a binding the player later clears
-- stays cleared. Version 1 bound Z/X/C/V; version 2 adds G/N/B.
local bindings = storage.playerSection('OMWInputBindings')
local state = storage.playerSection('JediwindForce')
local sDefaultsVersion = 2
local function setDefaultBindings()
    local version = state:get('defaultBindingsVersion') or (state:get('defaultBindingsSet') and 1 or 0)
    if version >= sDefaultsVersion then return end
    local function bind(entry, since)
        if entry.key and version < since and bindings:get(entry.trigger) == nil then
            bindings:set(entry.trigger,
                { device = 'keyboard', button = entry.key, type = 'trigger', key = entry.trigger })
        end
    end
    for _, p in ipairs(powers) do bind(p, 1) end
    for _, c in ipairs(controls) do bind(c, 2) end
    state:set('defaultBindingsVersion', sDefaultsVersion)
end

-- The Force bar, just above Morrowind's three bars at the bottom left, and
-- the selected power to its right.
local white = ui.texture { path = 'white' }
local bar = ui.create {
    layer = 'HUD',
    type = ui.TYPE.Widget,
    props = {
        relativePosition = util.vector2(0, 1),
        anchor = util.vector2(0, 1),
        position = util.vector2(13, -58),
        size = util.vector2(65, 6),
    },
    content = ui.content {
        {
            type = ui.TYPE.Image,
            props = { resource = white, color = util.color.rgb(0.08, 0.08, 0.12), relativeSize = util.vector2(1, 1) },
        },
        {
            name = 'fill',
            type = ui.TYPE.Image,
            props = { resource = white, color = util.color.rgb(0.35, 0.6, 1), relativeSize = util.vector2(1, 1) },
        },
    },
}
local label = ui.create {
    layer = 'HUD',
    type = ui.TYPE.Text,
    props = {
        relativePosition = util.vector2(0, 1),
        anchor = util.vector2(0, 0.5),
        position = util.vector2(84, -61),
        text = '',
        textSize = 13,
        textColor = util.color.rgb(0.6, 0.75, 1),
        textShadow = true,
        textShadowColor = util.color.rgb(0, 0, 0),
    },
}
local shown = -1

local initialized = false
return {
    engineHandlers = {
        onFrame = function()
            if not initialized then
                initialized = true
                setDefaultBindings()
            end
            local current, most = types.Actor.getJediwindForce(self)
            local fraction = most > 0 and math.min(1, current / most) or 0
            if math.abs(fraction - shown) > 0.002 then
                shown = fraction
                bar.layout.content.fill.props.relativeSize = util.vector2(fraction, 1)
                bar:update()
            end
            local power = powers[selected].power
            local level = types.Actor.getJediwindForcePowerLevel(self, power)
            local text = l10n('power_' .. power) .. ' ' .. l10n('level_' .. level)
            if text ~= shownSelection then
                shownSelection = text
                label.layout.props.text = text
                label:update()
            end
        end,
        onSave = function()
            local current = types.Actor.getJediwindForce(self)
            return { force = current, selected = powers[selected].power }
        end,
        onLoad = function(data)
            if not data then return end
            if data.force then
                types.Actor.setJediwindForce(self, data.force)
            end
            for i, p in ipairs(powers) do
                if p.power == data.selected then selected = i end
            end
        end,
    },
}
