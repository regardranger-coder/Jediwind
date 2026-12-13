-- Jediwind: True Balance. One key (controls.lua, G at first) spends the whole
-- Force pool, which must be full, and for a while everyone and everything but
-- the player all but stops. The engine does the rest (the two clocks in
-- MWWorld::DateTimeManager, MWMechanics::startJediwindBalance); this script has
-- the settings, the sounds, the light over the view and the bar of time left.
local ambient = require('openmw.ambient')
local async = require('openmw.async')
local core = require('openmw.core')
local self = require('openmw.self')
local storage = require('openmw.storage')
local types = require('openmw.types')
local ui = require('openmw.ui')
local util = require('openmw.util')
local vfs = require('openmw.vfs')
local I = require('openmw.interfaces')

local l10n = core.l10n('Jediwind')
local sGroup = 'SettingsJediwindTrueBalance'
local defaults = { duration = 10, worldSpeed = 5 }

I.Settings.registerGroup {
    key = sGroup,
    page = 'Jediwind',
    l10n = 'Jediwind',
    name = 'trueBalanceGroup',
    description = 'trueBalanceGroup_description',
    permanentStorage = true,
    settings = {
        {
            key = 'duration',
            renderer = 'number',
            name = 'trueBalanceDuration',
            description = 'trueBalanceDuration_description',
            default = defaults.duration,
            argument = { min = 1, max = 60 },
        },
        {
            key = 'worldSpeed',
            renderer = 'number',
            name = 'trueBalanceWorldSpeed',
            description = 'trueBalanceWorldSpeed_description',
            default = defaults.worldSpeed,
            argument = { min = 1, max = 100 },
        },
    },
}
local settings = storage.playerSection(sGroup)
local function option(key)
    local value = settings:get(key)
    if value == nil then return defaults[key] end
    return value
end

-- Jedi Academy's own Force sounds, from the player's installation, if they are there.
local function play(name, pitch)
    for _, extension in ipairs({ '.mp3', '.wav' }) do
        local path = 'sound/weapons/force/' .. name .. extension
        if vfs.fileExists(path) then
            ambient.playSoundFile(path, { volume = 1, pitch = pitch, scale = false })
            return
        end
    end
end

local white = ui.texture { path = 'white' }
local sTint = util.color.rgb(0.62, 0.78, 1)
local sBarWidth = 260
local shown = nil -- { view, bar }
local flash = 0
local wasResuming = false

local function image(name, color, alpha, size, relative)
    return {
        name = name,
        type = ui.TYPE.Image,
        props = { resource = white, color = color, alpha = alpha, size = size, relativeSize = relative },
    }
end

local function show()
    shown = {
        view = ui.create {
            layer = 'HUD',
            type = ui.TYPE.Image,
            props = { resource = white, color = sTint, alpha = 0, relativeSize = util.vector2(1, 1) },
        },
        bar = ui.create {
            layer = 'HUD',
            type = ui.TYPE.Widget,
            props = {
                relativePosition = util.vector2(0.5, 0),
                anchor = util.vector2(0.5, 0),
                position = util.vector2(0, 130), -- under the hotbar and the enemy's health
                size = util.vector2(sBarWidth, 28),
            },
            content = ui.content {
                {
                    type = ui.TYPE.Text,
                    props = {
                        relativePosition = util.vector2(0.5, 0),
                        anchor = util.vector2(0.5, 0),
                        text = l10n('trueBalance_title'),
                        textSize = 16,
                        textColor = util.color.rgb(0.85, 0.93, 1),
                        textShadow = true,
                        textShadowColor = util.color.rgb(0, 0, 0),
                    },
                },
                {
                    type = ui.TYPE.Widget,
                    name = 'track',
                    props = { position = util.vector2(0, 22), size = util.vector2(sBarWidth, 4) },
                    content = ui.content {
                        image('back', util.color.rgb(0.05, 0.07, 0.12), 0.7, nil, util.vector2(1, 1)),
                        image('left', sTint, 1, nil, util.vector2(1, 1)),
                    },
                },
            },
        },
    }
end

local function hide()
    if not shown then return end
    shown.view:destroy()
    shown.bar:destroy()
    shown = nil
end

local function use()
    if I.UI.getMode() ~= nil or types.Actor.isDead(self) then return end
    local _, length = types.Actor.getJediwindTrueBalance()
    if length > 0 then return end
    local force, most = types.Actor.getJediwindForce(self)
    if most <= 0 or force < most * 0.99 then -- Jediwind::Combat::sBalanceFullForce
        ui.showMessage(l10n('trueBalance_needsForce'))
        play('noforce', 1)
        return
    end
    types.Actor.startJediwindTrueBalance(self, option('duration'), option('worldSpeed') / 100)
end

return {
    interfaceName = 'JediwindTrueBalance',
    interface = {
        version = 1,
        --- Starts it, if the Force pool is full (else says so).
        use = use,
        --- Whether the world is slowed, or still coming back to speed.
        isActive = function()
            local _, length = types.Actor.getJediwindTrueBalance()
            return length > 0
        end,
    },
    engineHandlers = {
        -- (dt is the player's time, which goes on as ever.)
        onFrame = function(dt)
            local left, length, resuming = types.Actor.getJediwindTrueBalance()
            if length <= 0 then
                hide()
                wasResuming = false
                return
            end
            if not shown then
                show()
                flash = 0.65
                play('speed', 0.55)
            end
            if resuming and not wasResuming then
                flash = 0.3
                play('see', 0.8)
            end
            wasResuming = resuming
            flash = math.max(0, flash - dt * 1.4)
            shown.view.layout.props.alpha = math.min(1, flash + (resuming and 0 or 0.07))
            shown.view:update()
            shown.bar.layout.content.track.content.left.props.relativeSize = util.vector2(left / length, 1)
            shown.bar:update()
        end,
        onLoad = hide,
    },
}
