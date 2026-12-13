-- Jediwind: kill cams. When the player's blow kills the last one fighting
-- them, the camera leaves the player, moves in on the two and sweeps round
-- them while the world runs slow, then comes back as it was. The engine says
-- when the player's blow kills (event JediwindKillingBlow, with whether anyone
-- is still fighting them); the shot's maths are scripts/jediwind/killcamrules.lua.
--
-- Settings: Jediwind page, Kill cam: on or off, only the last enemy or every
-- kill, how often, how slow, how long, the time moving in, the distance,
-- height and sweep round, and which way. While it plays the controls and the
-- HUD are off; opening a menu, or the player dying, ends it.

local async = require('openmw.async')
local camera = require('openmw.camera')
local core = require('openmw.core')
local nearby = require('openmw.nearby')
local self = require('openmw.self')
local storage = require('openmw.storage')
local types = require('openmw.types')
local util = require('openmw.util')
local I = require('openmw.interfaces')
local rules = require('scripts.jediwind.killcamrules')

local Player = types.Player
local sGroup = 'SettingsJediwindKillCam'
local d = rules.defaults

I.Settings.registerGroup {
    key = sGroup,
    page = 'Jediwind',
    l10n = 'Jediwind',
    name = 'killCamGroup',
    permanentStorage = true,
    settings = {
        { key = 'enabled', renderer = 'checkbox', name = 'killCamEnabled', description = 'killCamEnabled_description', default = d.enabled },
        { key = 'onlyLast', renderer = 'checkbox', name = 'killCamOnlyLast', description = 'killCamOnlyLast_description', default = d.onlyLast },
        {
            key = 'chance',
            renderer = 'number',
            name = 'killCamChance',
            description = 'killCamChance_description',
            default = d.chance,
            argument = { integer = true, min = 0, max = 100 },
        },
        {
            key = 'slowMotion',
            renderer = 'number',
            name = 'killCamSlowMotion',
            description = 'killCamSlowMotion_description',
            default = d.slowMotion,
            argument = { integer = true, min = 5, max = 100 },
        },
        {
            key = 'duration',
            renderer = 'number',
            name = 'killCamDuration',
            description = 'killCamDuration_description',
            default = d.duration,
            argument = { min = 1, max = 8 },
        },
        {
            key = 'pan',
            renderer = 'number',
            name = 'killCamPan',
            description = 'killCamPan_description',
            default = d.pan,
            argument = { min = 0, max = 2 },
        },
        {
            key = 'distance',
            renderer = 'number',
            name = 'killCamDistance',
            description = 'killCamDistance_description',
            default = d.distance,
            argument = { integer = true, min = 60, max = 400 },
        },
        {
            key = 'height',
            renderer = 'number',
            name = 'killCamHeight',
            description = 'killCamHeight_description',
            default = d.height,
            argument = { integer = true, min = -40, max = 150 },
        },
        {
            key = 'sweep',
            renderer = 'number',
            name = 'killCamSweep',
            description = 'killCamSweep_description',
            default = d.sweep,
            argument = { integer = true, min = 0, max = 360 },
        },
        {
            key = 'direction',
            renderer = 'select',
            name = 'killCamDirection',
            description = 'killCamDirection_description',
            default = d.direction,
            argument = { l10n = 'Jediwind', items = { 'random', 'left', 'right' } },
        },
    },
}
local settings = storage.playerSection(sGroup)

local function current()
    local s = {}
    for key, default in pairs(d) do
        local value = settings:get(key)
        if value == nil then
            value = default
        end
        s[key] = value
    end
    return s
end

local function point(v)
    return { x = v.x, y = v.y, z = v.z }
end

local shot = nil -- the kill cam playing: { plan, t, last, settings, mode, yaw, pitch, controls, hud }

local function setTimeScale(scale)
    core.sendGlobalEvent('SetSimulationTimeScale', scale)
end

local function finish()
    if not shot then
        return
    end
    local was = shot
    shot = nil
    setTimeScale(1)
    camera.setMode(was.mode, true)
    camera.setYaw(was.yaw)
    camera.setPitch(was.pitch)
    Player.setControlSwitch(self, Player.CONTROL_SWITCH.Controls, was.controls)
    I.UI.setHudVisibility(was.hud)
end

-- What the camera must not go into or behind: the scenery, not those fighting in it.
local sSolid = nearby.COLLISION_TYPE.World + nearby.COLLISION_TYPE.HeightMap + nearby.COLLISION_TYPE.Door
    + nearby.COLLISION_TYPE.Camera
local sRoom = 14 -- kept between the camera and what is in its way

--- How far the camera can go from `from` toward `to`.
local function clear(from, to)
    local a = util.vector3(from.x, from.y, from.z)
    local b = util.vector3(to.x, to.y, to.z)
    local way, far = (b - a):normalize()
    if far < 1 then
        return far
    end
    local function cast(radius)
        local hit = nearby.castRay(a, b + way * sRoom, { collisionType = sSolid, radius = radius })
        return hit.hit and math.min(far, (hit.hitPos - a):dot(way) - sRoom) or far
    end
    local free = cast(sRoom)
    -- Something right beside the point watched stops a wide ray at once: then a thin one.
    return math.max(free >= 40 and free or cast(0), 10)
end

local function start(victim)
    local s = current()
    local focus = rules.focus(point(self.position), point(victim.position))
    -- The point watched may be inside a slope or a step between the two: it stays on the player's side.
    local chest = self.position + util.vector3(0, 0, rules.focusHeight)
    local middle = util.vector3(focus.x, focus.y, focus.z)
    local way, far = (middle - chest):normalize()
    if far > 1 then
        local hit = nearby.castRay(chest, middle + way * sRoom, { collisionType = sSolid })
        if hit.hit then
            focus = point(chest + way * math.max(0, (hit.hitPos - chest):length() - sRoom))
        end
    end
    shot = {
        plan = rules.fit(point(camera.getPosition()), focus, s, math.random(), clear),
        t = 0,
        last = core.getRealTime(),
        settings = s,
        mode = camera.getMode(),
        yaw = camera.getYaw(),
        pitch = camera.getPitch(),
        controls = Player.getControlSwitch(self, Player.CONTROL_SWITCH.Controls),
        hud = I.UI.isHudVisible(),
    }
    Player.setControlSwitch(self, Player.CONTROL_SWITCH.Controls, false)
    I.UI.setHudVisibility(false)
    camera.setMode(camera.MODE.Static, true)
    setTimeScale(rules.timeScale(0, shot.plan.duration, s.slowMotion))
end

local function place()
    local position, yaw, pitch = rules.shot(shot.plan, shot.t)
    camera.setStaticPosition(util.vector3(position.x, position.y, position.z))
    camera.setYaw(yaw)
    camera.setPitch(pitch)
end

return {
    interfaceName = 'JediwindKillCam',
    interface = {
        version = 1,
        --- Whether a kill cam is playing.
        isPlaying = function()
            return shot ~= nil
        end,
        --- Ends the kill cam now, if one is playing.
        stop = finish,
    },
    engineHandlers = {
        onFrame = function()
            if not shot then
                return
            end
            if I.UI.getMode() ~= nil or types.Actor.isDead(self) then
                finish()
                return
            end
            -- Real time: the frame duration the engine gives runs slow with the world.
            local now = core.getRealTime()
            shot.t = shot.t + math.max(0, math.min(now - shot.last, 0.25))
            shot.last = now
            if shot.t >= shot.plan.duration then
                finish()
                return
            end
            place()
            setTimeScale(rules.timeScale(shot.t, shot.plan.duration, shot.settings.slowMotion))
        end,
        onSave = function()
            -- A save mid-shot keeps the world at normal speed and the camera as it was.
            finish()
        end,
    },
    eventHandlers = {
        JediwindKillingBlow = function(e)
            -- True Balance is the player's to fight in: the camera stays with them.
            if types.Actor.getJediwindTrueBalance() > 0 then return end
            local victim = e.victim
            if shot or not victim or not victim:isValid() or types.Actor.isDead(self) then
                return
            end
            if not rules.shouldPlay({ last = e.last }, current(), math.random()) then
                return
            end
            start(victim)
            place()
        end,
    },
}
