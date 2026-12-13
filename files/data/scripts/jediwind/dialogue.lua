-- Jediwind: conversations in a living world. While the player talks with
-- someone the world goes on (the Dialogue mode no longer pauses the game),
-- the one spoken to stands and faces the player
-- (scripts/jediwind/dialogueactor.lua), the HUD is put away and the camera
-- leaves the player for a shot over their shoulder at the speaker, between
-- the dialogue screen's two bars (MWGui::DialogueWindow).
-- The player is locked in place for as long as the talk lasts.
--
-- Settings: Jediwind page, Conversations: whether the world goes on, and
-- whether the camera frames the speaker. Bartering, training and the other
-- service windows pause the game as before.

local camera = require('openmw.camera')
local core = require('openmw.core')
local nearby = require('openmw.nearby')
local self = require('openmw.self')
local storage = require('openmw.storage')
local types = require('openmw.types')
local util = require('openmw.util')
local I = require('openmw.interfaces')
local killcam = require('scripts.jediwind.killcamrules')

local sGroup = 'SettingsJediwindDialogue'

I.Settings.registerGroup {
    key = sGroup,
    page = 'Jediwind',
    l10n = 'Jediwind',
    name = 'dialogueGroup',
    permanentStorage = true,
    settings = {
        { key = 'live', renderer = 'checkbox', name = 'dialogueLive', description = 'dialogueLive_description', default = true },
        { key = 'camera', renderer = 'checkbox', name = 'dialogueCamera', description = 'dialogueCamera_description', default = true },
    },
}
local settings = storage.playerSection(sGroup)

local function setting(key)
    local value = settings:get(key)
    if value == nil then
        return true
    end
    return value
end

local function applyPause()
    I.UI.setPauseOnMode('Dialogue', not setting('live'))
end
applyPause()
settings:subscribe(require('openmw.async'):callback(applyPause))

-- How long the camera takes to reach its place, in real seconds.
local sMoveTime = 0.7
-- How often the one spoken to is told to stay, in real seconds (they let go
-- 1.5 simulated seconds after the last telling).
local sHoldEvery = 0.4

local talk = nil -- { actor, started, lastHold, from, mode, yaw, pitch, hud, shot }

local function height(object, fallback)
    local ok, box = pcall(function() return object:getBoundingBox() end)
    if ok and box and box.halfSize.z > 10 then
        return box.halfSize.z * 2
    end
    return fallback
end

--- Where the camera stands and what it looks at: behind the player's
--- shoulder, on the side away from walls, looking at the speaker's face.
local function frame(actor)
    local p = self.position
    local a = actor.position
    local flat = util.vector3(a.x - p.x, a.y - p.y, 0)
    local distance = flat:length()
    if distance < 1 then
        flat = util.vector3(0, 1, 0)
    else
        flat = flat / distance
    end
    local right = util.vector3(flat.y, -flat.x, 0)
    local eye = p + util.vector3(0, 0, height(self, 130) * 0.92)
    local face = a + util.vector3(0, 0, height(actor, 130) * 0.88)
    local best, bestClear = nil, -1
    for _, side in ipairs({ 1, -1 }) do
        local want = eye - flat * 90 + right * (46 * side) + util.vector3(0, 0, 12)
        local hit = nearby.castRay(eye, want, { ignore = self, collisionType = nearby.COLLISION_TYPE.World })
        local at, clear = want, 1
        if hit.hit and hit.hitPos then
            clear = (hit.hitPos - eye):length() / (want - eye):length()
            at = eye + (hit.hitPos - eye) * 0.85
        end
        if clear > bestClear + 0.05 then
            best, bestClear = at, clear
        end
    end
    return best, face
end

local function hold(actor, on)
    if actor and actor:isValid() then
        actor:sendEvent('JediwindDialogueHold', { hold = on, player = self.object })
    end
end

local function finish()
    if not talk then
        return
    end
    local was = talk
    talk = nil
    hold(was.actor, false)
    I.UI.setHudVisibility(was.hud)
    types.Player.setControlSwitch(self, types.Player.CONTROL_SWITCH.Controls, was.controls)
    if was.shot then
        camera.setMode(was.mode, true)
        camera.setYaw(was.yaw)
        camera.setPitch(was.pitch)
    end
end

local function start(actor)
    talk = {
        actor = actor,
        started = core.getRealTime(),
        lastHold = -1,
        from = camera.getPosition(),
        mode = camera.getMode(),
        yaw = camera.getYaw(),
        pitch = camera.getPitch(),
        hud = I.UI.isHudVisible(),
        controls = types.Player.getControlSwitch(self, types.Player.CONTROL_SWITCH.Controls),
        shot = setting('camera'),
    }
    I.UI.setHudVisibility(false)
    -- The player stands where they are until the talk is over.
    types.Player.setControlSwitch(self, types.Player.CONTROL_SWITCH.Controls, false)
    if talk.shot then
        camera.setMode(camera.MODE.Static, true)
    end
end

local function ease(k)
    k = math.max(0, math.min(1, k))
    return k * k * (3 - 2 * k)
end

local function place()
    local at, face = frame(talk.actor)
    local k = ease((core.getRealTime() - talk.started) / sMoveTime)
    local position = talk.from + (at - talk.from) * k
    local look = face - position
    local yaw, pitch = killcam.lookAngles(look.x, look.y, look.z)
    -- Something else may have taken the camera since (a killing blow's shot ending as a guard
    -- stops the player): the talk takes it back.
    if camera.getMode() ~= camera.MODE.Static then
        camera.setMode(camera.MODE.Static, true)
    end
    camera.setStaticPosition(position)
    camera.setYaw(yaw)
    camera.setPitch(pitch)
end

local function inDialogue()
    for _, mode in ipairs(I.UI.modes) do
        if mode == 'Dialogue' then
            return true
        end
    end
    return false
end

return {
    interfaceName = 'JediwindDialogue',
    interface = {
        version = 1,
        --- The one the player is talking with, or nil.
        getActor = function()
            return talk and talk.actor or nil
        end,
    },
    engineHandlers = {
        onFrame = function()
            if not talk then
                return
            end
            if not inDialogue() or not talk.actor:isValid() or types.Actor.isDead(self) then
                finish()
                return
            end
            local now = core.getRealTime()
            if now - talk.lastHold >= sHoldEvery then
                talk.lastHold = now
                hold(talk.actor, true)
            end
            if talk.shot then
                place()
            end
        end,
        onUpdate = function()
            -- The world goes on, but the player does not walk off mid-talk: whatever else
            -- moves them (a key held when the talk began, another script) is put down.
            if talk then
                self.controls.movement = 0
                self.controls.sideMovement = 0
                self.controls.yawChange = 0
                self.controls.run = false
                self.controls.jump = false
                self.controls.use = 0
            end
        end,
        onSave = function()
            -- A save mid-talk keeps the camera and the HUD as they were.
            finish()
        end,
    },
    eventHandlers = {
        UiModeChanged = function(e)
            if not inDialogue() then
                finish()
                return
            end
            local actor = e.newMode == 'Dialogue' and e.arg or nil
            if actor and types.Actor.objectIsInstance(actor) and (not talk or talk.actor ~= actor) then
                finish()
                start(actor)
                hold(actor, true)
                talk.lastHold = core.getRealTime()
                if talk.shot then
                    place()
                end
            end
        end,
    },
}
