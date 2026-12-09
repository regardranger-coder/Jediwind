-- Jediwind: tuning the Prismsaber. The Prismsaber key (K by default, in the
-- Controls settings) opens a window for the Prismsaber in hand, or else the
-- first one carried: a spectrum to click a colour from and red, green and
-- blue bars to click or drag, a swatch of the colour, and Tune and Cancel.
-- Tune asks scripts/jediwind/sabers.lua (global) to swap the saber for one
-- of the new colour, which this script then puts back in hand. The colour
-- rules are scripts/jediwind/prismrules.lua.
-- Other scripts open it with I.JediwindPrism.open().

local async = require('openmw.async')
local core = require('openmw.core')
local self = require('openmw.self')
local types = require('openmw.types')
local ui = require('openmw.ui')
local util = require('openmw.util')
local I = require('openmw.interfaces')
local hf = require('scripts.jediwind.hudframe')
local prism = require('scripts.jediwind.prismrules')

local l10n = core.l10n('Jediwind')
local Actor = types.Actor
local sRight = Actor.EQUIPMENT_SLOT.CarriedRight

local sCell = 12 -- one square of the spectrum
local sPad = 16
local sBarWidth = 256
local sBarHeight = 14
local sBarSegments = 32
local sWidth = 2 * sPad + prism.paletteColumns * sCell
local sPaletteTop = 40
local sBarsTop = sPaletteTop + prism.paletteRows * sCell + 14
local sButtonsTop = sBarsTop + 3 * (sBarHeight + 10) + 8
local sHeight = sButtonsTop + 24 + sPad

local window = nil
local item = nil -- the Prismsaber being tuned
local wasInHand = false
local colour = { 1, 1, 1 } -- r, g, b being chosen
local dragging = nil -- the bar being dragged (1, 2, 3)
local pendingEquip = nil -- { item, timeLeft }: the tuned saber, to put in hand

local function prismColour(object)
    if not object or not types.Weapon.objectIsInstance(object) then
        return nil
    end
    return prism.colourOfModel(types.Weapon.record(object).model)
end

--- The Prismsaber in hand, else the first one carried; and whether in hand.
local function findPrism()
    local inHand = Actor.getEquipment(self, sRight)
    if prismColour(inHand) then
        return inHand, true
    end
    for _, weapon in ipairs(Actor.inventory(self):getAll(types.Weapon)) do
        if prismColour(weapon) then
            return weapon, false
        end
    end
    return nil, false
end

local function rgb()
    return util.color.rgb(colour[1], colour[2], colour[3])
end

local function hex()
    return prism.hex(colour[1], colour[2], colour[3])
end

local close, render

local function image(position, size, tint, alpha)
    return {
        type = ui.TYPE.Image,
        props = { resource = hf.white, color = tint, alpha = alpha or 1, position = position, size = size },
    }
end

local function paletteWidget()
    local content = {}
    for row = 1, prism.paletteRows do
        for column = 1, prism.paletteColumns do
            content[#content + 1] = image(util.vector2((column - 1) * sCell, (row - 1) * sCell),
                util.vector2(sCell, sCell), util.color.rgb(prism.paletteColour(column, row)))
        end
    end
    local function pick(e)
        local column = math.floor(e.offset.x / sCell) + 1
        local row = math.floor(e.offset.y / sCell) + 1
        if column >= 1 and column <= prism.paletteColumns and row >= 1 and row <= prism.paletteRows then
            colour = { prism.paletteColour(column, row) }
            render()
        end
    end
    return {
        type = ui.TYPE.Widget,
        props = {
            position = util.vector2(sPad, sPaletteTop),
            size = util.vector2(prism.paletteColumns * sCell, prism.paletteRows * sCell),
        },
        content = ui.content(content),
        events = { mousePress = async:callback(pick) },
    }
end

local sChannelKeys = { 'prismRed', 'prismGreen', 'prismBlue' }

local function barWidget(channel, palette)
    local top = sBarsTop + (channel - 1) * (sBarHeight + 10)
    local content = {}
    local step = sBarWidth / sBarSegments
    for i = 1, sBarSegments do
        local c = { colour[1], colour[2], colour[3] }
        c[channel] = (i - 0.5) / sBarSegments
        content[#content + 1] = image(util.vector2((i - 1) * step, 0), util.vector2(step + 1, sBarHeight),
            util.color.rgb(c[1], c[2], c[3]))
    end
    local x = math.floor(colour[channel] * (sBarWidth - 2))
    content[#content + 1] = image(util.vector2(x - 1, -2), util.vector2(4, sBarHeight + 4), hf.shadow)
    content[#content + 1] = image(util.vector2(x, -2), util.vector2(2, sBarHeight + 4), util.color.rgb(1, 1, 1))
    local function set(e)
        colour[channel] = math.max(0, math.min(1, e.offset.x / sBarWidth))
        render()
    end
    return {
        type = ui.TYPE.Widget,
        props = { position = util.vector2(0, top - 2), size = util.vector2(sPad + 56 + sBarWidth + 48, sBarHeight + 4) },
        content = ui.content {
            hf.text(l10n(sChannelKeys[channel]), {
                position = util.vector2(sPad, 0),
                textSize = 14,
                textColor = palette.text,
            }),
            {
                type = ui.TYPE.Widget,
                props = { position = util.vector2(sPad + 56, 2), size = util.vector2(sBarWidth, sBarHeight) },
                content = ui.content(content),
                events = {
                    mousePress = async:callback(function(e)
                        dragging = channel
                        set(e)
                    end),
                    mouseMove = async:callback(function(e)
                        if dragging == channel then
                            set(e)
                        end
                    end),
                    mouseRelease = async:callback(function()
                        dragging = nil
                    end),
                },
            },
            hf.text(tostring(math.floor(colour[channel] * 255 + 0.5)), {
                position = util.vector2(sPad + 56 + sBarWidth + 10, 0),
                textSize = 14,
                textColor = palette.dim,
            }),
        },
    }
end

local function button(label, x, action, palette)
    return {
        type = ui.TYPE.Widget,
        props = { position = util.vector2(x, sButtonsTop), size = util.vector2(96, 24) },
        content = ui.content {
            image(util.vector2(0, 0), util.vector2(96, 24), palette.slotEdge),
            image(util.vector2(1, 1), util.vector2(94, 22), palette.slot),
            hf.text(label, {
                relativePosition = util.vector2(0.5, 0.5),
                anchor = util.vector2(0.5, 0.5),
                textSize = 15,
                textColor = palette.accent,
            }),
        },
        events = { mousePress = async:callback(action) },
    }
end

local function tune()
    if item and item:isValid() and item.count > 0 then
        local wanted = hex()
        if wanted ~= prismColour(item) then
            core.sendGlobalEvent('JediwindRetunePrism', {
                actor = self.object,
                item = item,
                colour = wanted,
                equip = wasInHand,
            })
        end
    end
    close()
end

local function layout()
    local palette = hf.palette()
    local content = {}
    content[#content + 1] = image(util.vector2(0, 0), util.vector2(sWidth, sHeight), util.color.rgb(0.01, 0.01, 0.015), 0.92)
    hf.frame(content, util.vector2(0, 0), util.vector2(sWidth, sHeight), nil, true)
    content[#content + 1] = hf.text(l10n('prismTitle'), {
        position = util.vector2(sPad, 12),
        textSize = 18,
        textColor = palette.accent,
    })
    content[#content + 1] = paletteWidget()
    for channel = 1, 3 do
        content[#content + 1] = barWidget(channel, palette)
    end
    -- The swatch: the colour the blade will have (brightened if too dark).
    local swatchX = sPad + 56 + sBarWidth + 52
    local shown = { prism.visible(colour[1], colour[2], colour[3]) }
    content[#content + 1] = image(util.vector2(swatchX - 1, sBarsTop - 1), util.vector2(sWidth - sPad - swatchX + 2, 3 * (sBarHeight + 10) - 8), palette.slotEdge)
    content[#content + 1] = image(util.vector2(swatchX, sBarsTop), util.vector2(sWidth - sPad - swatchX, 3 * (sBarHeight + 10) - 10),
        util.color.rgb(shown[1], shown[2], shown[3]))
    content[#content + 1] = hf.text('#' .. string.upper(hex()), {
        position = util.vector2(swatchX, sButtonsTop + 4),
        textSize = 14,
        textColor = palette.text,
    })
    content[#content + 1] = button(l10n('prismTune'), sPad, tune, palette)
    content[#content + 1] = button(l10n('prismCancel'), sPad + 108, function() close() end, palette)
    return {
        layer = 'Windows',
        type = ui.TYPE.Widget,
        props = {
            relativePosition = util.vector2(0.5, 0.5),
            anchor = util.vector2(0.5, 0.5),
            size = util.vector2(sWidth, sHeight),
        },
        content = ui.content(content),
    }
end

render = function()
    if window then
        window.layout = layout()
        window:update()
    else
        window = ui.create(layout())
    end
end

close = function()
    if window then
        window:destroy()
        window = nil
    end
    dragging = nil
    item = nil
    if I.UI.getMode() == 'Interface' then
        I.UI.setMode()
    end
end

local function open()
    if window then
        close()
        return
    end
    local found, inHand = findPrism()
    if not found then
        ui.showMessage(l10n('prismNone'))
        return
    end
    item, wasInHand = found, inHand
    colour = { prism.parse(prismColour(found)) }
    if I.UI.getMode() == nil then
        I.UI.setMode('Interface', { windows = {} })
    end
    render()
end

return {
    interfaceName = 'JediwindPrism',
    interface = {
        version = 1,
        --- Opens (or closes) the tuning window for the Prismsaber in hand or carried.
        open = open,
    },
    engineHandlers = {
        onFrame = function(dt)
            if window and I.UI.getMode() ~= 'Interface' then
                close()
            end
            if pendingEquip then
                local tuned = pendingEquip.item
                pendingEquip.timeLeft = pendingEquip.timeLeft - dt
                if tuned:isValid() and tuned.parentContainer == self.object then
                    local equipment = Actor.getEquipment(self)
                    equipment[sRight] = tuned
                    Actor.setEquipment(self, equipment)
                    pendingEquip = nil
                elseif pendingEquip.timeLeft <= 0 then
                    pendingEquip = nil
                end
            end
        end,
    },
    eventHandlers = {
        JediwindPrismTuned = function(e)
            ui.showMessage(l10n('prismTuned'))
            if e.equip and e.item then
                pendingEquip = { item = e.item, timeLeft = 2 }
            end
        end,
    },
}
