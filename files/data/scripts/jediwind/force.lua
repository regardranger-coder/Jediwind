-- Jediwind: the player's Force powers (milestone 13) and Force pool
-- (milestone 11). Each power is an input trigger, bound by default to Z
-- (push), X (pull), C (jump) and V (heal) and rebindable in the Controls
-- settings. A bar above the health, magicka and fatigue bars shows the pool.
-- The engine does the rest (CharacterController::updateJediwindForce); this
-- script also keeps the pool in the save.
local async = require('openmw.async')
local input = require('openmw.input')
local self = require('openmw.self')
local storage = require('openmw.storage')
local types = require('openmw.types')
local ui = require('openmw.ui')
local util = require('openmw.util')
local I = require('openmw.interfaces')

local powers = {
    { power = 'push', trigger = 'JediwindForcePush', key = input.KEY.Z },
    { power = 'pull', trigger = 'JediwindForcePull', key = input.KEY.X },
    { power = 'jump', trigger = 'JediwindForceJump', key = input.KEY.C },
    { power = 'heal', trigger = 'JediwindForceHeal', key = input.KEY.V },
}

local settings = {}
for _, p in ipairs(powers) do
    input.registerTrigger {
        key = p.trigger,
        l10n = 'Jediwind',
        name = p.trigger .. '_name',
        description = p.trigger .. '_description',
    }
    input.registerTriggerHandler(p.trigger, async:callback(function()
        types.Actor.useJediwindForcePower(self, p.power)
    end))
    settings[#settings + 1] = {
        key = p.trigger,
        renderer = 'inputBinding',
        name = p.trigger .. '_name',
        description = p.trigger .. '_description',
        default = p.trigger,
        argument = { key = p.trigger, type = 'trigger' },
    }
end

I.Settings.registerGroup {
    key = 'SettingsJediwindForce',
    page = 'OMWControls',
    l10n = 'Jediwind',
    name = 'forcePowers',
    permanentStorage = true,
    settings = settings,
}

-- Default keys, once: a binding the player later clears stays cleared.
local bindings = storage.playerSection('OMWInputBindings')
local state = storage.playerSection('JediwindForce')
local function setDefaultBindings()
    if state:get('defaultBindingsSet') then return end
    for _, p in ipairs(powers) do
        if bindings:get(p.trigger) == nil then
            bindings:set(p.trigger, { device = 'keyboard', button = p.key, type = 'trigger', key = p.trigger })
        end
    end
    state:set('defaultBindingsSet', true)
end

-- The Force bar, just above Morrowind's three bars at the bottom left.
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
        end,
        onSave = function()
            local current = types.Actor.getJediwindForce(self)
            return { force = current }
        end,
        onLoad = function(data)
            if data and data.force then
                types.Actor.setJediwindForce(self, data.force)
            end
        end,
    },
}
