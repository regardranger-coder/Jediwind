-- Jediwind: the third-person camera's offset. Moves the third-person camera
-- to the left or right of the player (and up or down), so the enemy in
-- front is not hidden behind the player's own back, with a weapon drawn or
-- not. Morrowind's camera centres a player with a weapon drawn; OpenMW's
-- "view over the shoulder" (Camera page) works only with none drawn.
--
-- Settings: Jediwind page, Camera: the side (centre, left, right), how far
-- to that side, and the height. A key in the Controls settings (unbound at
-- first) swaps left and right in play. At centre and height 0 the camera is
-- left to OpenMW's own settings.

local async = require('openmw.async')
local camera = require('openmw.camera')
local input = require('openmw.input')
local storage = require('openmw.storage')
local util = require('openmw.util')
local I = require('openmw.interfaces')

local sGroup = 'SettingsJediwindCamera'
local sTag = 'jediwind'

I.Settings.registerGroup {
    key = sGroup,
    page = 'Jediwind',
    l10n = 'Jediwind',
    name = 'cameraGroup',
    permanentStorage = true,
    settings = {
        {
            key = 'side',
            renderer = 'select',
            name = 'cameraSide',
            description = 'cameraSide_description',
            default = 'centre',
            argument = { l10n = 'Jediwind', items = { 'centre', 'left', 'right' } },
        },
        {
            key = 'sideDistance',
            renderer = 'number',
            name = 'cameraSideDistance',
            description = 'cameraSideDistance_description',
            default = 45,
            argument = { integer = true, min = 0, max = 150 },
        },
        {
            key = 'height',
            renderer = 'number',
            name = 'cameraHeight',
            description = 'cameraHeight_description',
            default = 0,
            argument = { integer = true, min = -60, max = 60 },
        },
    },
}
local settings = storage.playerSection(sGroup)

input.registerTrigger {
    key = 'JediwindCameraSide',
    l10n = 'Jediwind',
    name = 'JediwindCameraSide_name',
    description = 'JediwindCameraSide_description',
}
I.Settings.registerGroup {
    key = 'SettingsJediwindCameraControls',
    page = 'OMWControls',
    l10n = 'Jediwind',
    name = 'cameraControls',
    permanentStorage = true,
    settings = {
        {
            key = 'JediwindCameraSide',
            renderer = 'inputBinding',
            name = 'JediwindCameraSide_name',
            description = 'JediwindCameraSide_description',
            default = 'JediwindCameraSide',
            argument = { key = 'JediwindCameraSide', type = 'trigger' },
        },
    },
}
-- Swaps left and right; from centre, goes right.
input.registerTriggerHandler('JediwindCameraSide', async:callback(function()
    settings:set('side', settings:get('side') == 'right' and 'left' or 'right')
end))

--- The offset wanted (x to the right, y up), or nil to leave the camera to OpenMW.
local function wanted()
    local side = settings:get('side') or 'centre'
    local x = 0
    if side == 'left' then
        x = -(settings:get('sideDistance') or 0)
    elseif side == 'right' then
        x = settings:get('sideDistance') or 0
    end
    local y = settings:get('height') or 0
    if x == 0 and y == 0 then
        return nil
    end
    return util.vector2(x, y)
end

local active = false
local wasThirdPerson = false

local function release()
    if active then
        active = false
        I.Camera.enableThirdPersonOffsetControl(sTag)
        camera.setFocalTransitionSpeed(5.0)
        camera.setFocalPreferredOffset(util.vector2(0, 0))
    end
end

return {
    engineHandlers = {
        onFrame = function()
            local mode = camera.getMode()
            local thirdPerson = mode == camera.MODE.ThirdPerson or mode == camera.MODE.Preview
            local offset = wanted()
            if not offset then
                release()
                wasThirdPerson = thirdPerson
                return
            end
            if not active then
                active = true
                I.Camera.disableThirdPersonOffsetControl(sTag)
            end
            -- Set every frame: OpenMW's camera centres it again on its own
            -- events (switching to third person); the transition smooths changes.
            if thirdPerson then
                camera.setFocalTransitionSpeed(5.0)
                camera.setFocalPreferredOffset(offset)
                if not wasThirdPerson then
                    camera.instantTransition() -- just switched to third person: no slide
                end
            end
            wasThirdPerson = thirdPerson
        end,
    },
}
