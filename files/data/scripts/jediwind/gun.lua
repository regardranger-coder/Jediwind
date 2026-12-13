-- Jediwind: guns fired Jedi Academy's way (player script). The engine fires a
-- drawn gun at once when attack is pressed and again while it is held, and draws
-- its crosshair: white, red over someone hostile, green over anyone else
-- (components/jediwind/weapons/gun.hpp, CharacterController::updateJediwindGun,
-- MWMechanics::jediwindGunCrosshair). This script gives it what only a script can:
--   the second trigger: the block key (Jediwind settings, Duel Mode page: the
--     fifth mouse button or Y unless rebound) is a drawn gun's other way of firing;
--   loading: a drawn gun with nothing loaded takes power cells from the pack,
--     as Jedi Academy's guns draw on what is carried;
--   the view: a drawn gun is seen in first person, as in Jedi Academy, and the
--     view goes back to what it was when the gun is put away;
--   the scope: while a gun's scope is held (the disruptor's second trigger) the
--     view narrows to it;
--   the count: the power cells loaded, beside the crosshair, and how far a held
--     shot has charged, under it.

local camera = require('openmw.camera')
local input = require('openmw.input')
local self = require('openmw.self')
local storage = require('openmw.storage')
local types = require('openmw.types')
local ui = require('openmw.ui')
local util = require('openmw.util')
local I = require('openmw.interfaces')

local starwindCells = require('scripts.jediwind.starwindguns').cells

local Actor = types.Actor
local Weapon = types.Weapon
local v2 = util.vector2

local sGroup = 'SettingsJediwindGuns'
I.Settings.registerGroup {
    key = sGroup,
    page = 'Jediwind',
    l10n = 'Jediwind',
    name = 'gunsGroup',
    description = 'gunsGroup_description',
    permanentStorage = true,
    settings = {
        { key = 'firstPerson', renderer = 'checkbox', name = 'guns_firstPerson',
            description = 'guns_firstPerson_description', default = true },
        { key = 'cellCount', renderer = 'checkbox', name = 'guns_cellCount',
            description = 'guns_cellCount_description', default = true },
    },
}
local section = storage.playerSection(sGroup)
local function setting(key)
    local value = section:get(key)
    if value == nil then return true end
    return value
end

local sAltFire = 'JediwindBlock' -- registered by scripts/jediwind/duelmode.lua
local altFire = false
local loadTimer = 0

local function altHeld()
    if I.UI.getMode() ~= nil then return false end
    local ok, held = pcall(input.getBooleanActionValue, sAltFire)
    return ok and held or false
end

-- The power cells in the pack: bolts whose model is Jediwind's own, or Starwind's cells.
local function findCells()
    for _, item in ipairs(Actor.inventory(self):getAll(Weapon)) do
        local record = Weapon.record(item)
        if record.type == Weapon.TYPE.Bolt and item.count > 0
                and (record.model:lower():sub(-7) == '.jwprop' or starwindCells[item.recordId:lower()]) then
            return item
        end
    end
    return nil
end

local function load(gun)
    if not gun or gun.cells > 0 then return end
    local cells = findCells()
    if not cells then return end
    local equipment = Actor.getEquipment(self)
    equipment[Actor.EQUIPMENT_SLOT.Ammunition] = cells
    Actor.setEquipment(self, equipment)
end

-- ---- the view ---------------------------------------------------------------

local MODE = camera.MODE
local hadGun = false
local modeBefore = nil -- the view the gun was drawn in, if this script changed it

-- Drawing a gun: into first person. Putting it away: back, unless the player changed
-- the view meanwhile. Only at those two moments, so the view key still works.
local function updateView(gun)
    local has = gun ~= nil
    if has == hadGun then return end
    hadGun = has
    if not setting('firstPerson') then
        modeBefore = nil
        return
    end
    local mode = camera.getMode()
    if has then
        if mode == MODE.ThirdPerson or mode == MODE.Preview then
            modeBefore = MODE.ThirdPerson
            camera.setMode(MODE.FirstPerson)
        end
    elseif modeBefore then
        if mode == MODE.FirstPerson then camera.setMode(modeBefore) end
        modeBefore = nil
    end
end

-- ---- the scope --------------------------------------------------------------

local scoped = false

local function updateScope(gun, dt)
    local want = gun and gun.scope and gun.scope > 0 and camera.getMode() == MODE.FirstPerson
        and math.rad(gun.scope) or nil
    if not want and not scoped then return end
    local base = camera.getBaseFieldOfView()
    local target = want or base
    local now = camera.getFieldOfView()
    local step = math.min(1, dt * 14)
    local fov = now + (target - now) * step
    if math.abs(fov - target) < 0.004 then fov = target end
    camera.setFieldOfView(fov)
    scoped = want ~= nil or fov ~= base
end

-- ---- the count --------------------------------------------------------------

local white = ui.texture { path = 'white' }
local readout = nil
local shown = {}

local function hideReadout()
    if readout then
        readout:destroy()
        readout = nil
        shown = {}
    end
end

local function updateReadout(gun)
    local visible = gun ~= nil and setting('cellCount') and I.UI.getMode() == nil
        and camera.getMode() == MODE.FirstPerson and not (gun.scope and gun.scope > 0)
    if not visible then
        hideReadout()
        return
    end
    local need = math.max(1, altFire and gun.altCells or gun.primaryCells)
    local short = gun.cells < need
    local charge = math.floor((gun.charge or 0) * 20 + 0.5)
    if readout and shown.cells == gun.cells and shown.short == short and shown.charge == charge then return end
    shown = { cells = gun.cells, short = short, charge = charge }
    local content = {
        {
            type = ui.TYPE.Text,
            props = {
                text = tostring(gun.cells),
                textSize = 16,
                textColor = short and util.color.rgb(1, 0.25, 0.2) or util.color.rgb(1, 1, 1),
                textShadow = true,
                relativePosition = v2(0.5, 0.5),
                position = v2(26, 14),
                anchor = v2(0, 0),
            },
        },
    }
    if charge > 0 then
        content[#content + 1] = {
            type = ui.TYPE.Image,
            props = {
                resource = white,
                color = util.color.rgb(1, 0.85, 0.35),
                relativePosition = v2(0.5, 0.5),
                position = v2(-20, 26),
                size = v2(40 * charge / 20, 3),
            },
        }
    end
    local layout = {
        layer = 'HUD',
        type = ui.TYPE.Widget,
        props = { relativeSize = v2(1, 1) },
        content = ui.content(content),
    }
    if readout then
        readout.layout = layout
        readout:update()
    else
        readout = ui.create(layout)
    end
end

return {
    engineHandlers = {
        onFrame = function(dt)
            local held = altHeld()
            if held ~= altFire then
                altFire = held
                Actor.setJediwindAltFire(self, held)
            end
            local gun = Actor.getJediwindGun(self)
            loadTimer = loadTimer - dt
            if loadTimer <= 0 then
                loadTimer = 0.25
                load(gun)
            end
            updateView(gun)
            updateScope(gun, dt)
            updateReadout(gun)
        end,
    },
}
