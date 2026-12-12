-- Jediwind: tuning the Prismsaber. The Prismsaber key (K by default, in the
-- Controls settings) opens a window for the Prismsaber in hand, or else the
-- first one carried: a spectrum to click a colour from and red, green and
-- blue bars to click or drag, a swatch of the colour, and Tune and Cancel.
-- Tune asks scripts/jediwind/sabers.lua (global) to swap the saber for one
-- of the new colour, which this script then puts back in hand. The colour
-- rules are scripts/jediwind/prismrules.lua.
-- Other scripts open it with I.JediwindPrism.open().
--
-- Void makes the blade a black core in a white glow (any colour picked
-- after makes it a coloured blade again). For an Unstable Prismsaber, Blade
-- and Lightning switch what the spectrum and the bars choose: the blade's
-- colour or its lightning's.
--
-- The colour is also a setting (Jediwind page, Prismsaber): a colour box
-- (its hex) and red, green and blue sliders, kept in step. A change there
-- retunes the Prismsaber in hand or carried, a moment after the last change
-- (sliders change at every step); tuning in the window sets it too.

local async = require('openmw.async')
local core = require('openmw.core')
local self = require('openmw.self')
local storage = require('openmw.storage')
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
local colour = { 1, 1, 1 } -- r, g, b of the blade being chosen
local voidBlade = false -- the blade chosen is a void one
local arc = nil -- r, g, b of the lightning being chosen (an Unstable Prismsaber), else nil
local target = 'blade' -- what the spectrum and bars choose: 'blade' or 'arc'
local modeSeen = false -- the window's Interface mode has begun (setMode lands a frame later)
local dragging = nil -- the bar being dragged (1, 2, 3)
local pendingEquip = nil -- { item, timeLeft }: the tuned saber, to put in hand

local sGroup = 'SettingsJediwindPrism'
local sSettleTime = 0.6 -- seconds (real time) after the last change of the setting
local sDefault = { prism.parse(prism.defaultColour) }

local function byte(x)
    return math.floor(x * 255 + 0.5)
end

I.Settings.registerGroup {
    key = sGroup,
    page = 'Jediwind',
    l10n = 'Jediwind',
    name = 'prismGroup',
    permanentStorage = true,
    settings = {
        {
            key = 'colour',
            renderer = 'color',
            name = 'prismColour',
            description = 'prismColour_description',
            default = util.color.rgb(sDefault[1], sDefault[2], sDefault[3]),
        },
        {
            key = 'red',
            renderer = 'number',
            name = 'prismRed',
            default = byte(sDefault[1]),
            argument = { integer = true, min = 0, max = 255 },
        },
        {
            key = 'green',
            renderer = 'number',
            name = 'prismGreen',
            default = byte(sDefault[2]),
            argument = { integer = true, min = 0, max = 255 },
        },
        {
            key = 'blue',
            renderer = 'number',
            name = 'prismBlue',
            default = byte(sDefault[3]),
            argument = { integer = true, min = 0, max = 255 },
        },
    },
}
local settings = storage.playerSection(sGroup)
local retuneAt = nil -- real time to retune to the setting's colour

local function clampByte(x)
    return math.max(0, math.min(255, math.floor((tonumber(x) or 0) + 0.5)))
end

local pendingSync = nil -- the setting changed last, to bring the others in step with (next frame)

--- Notes a change: a handler may not change the section it watches, so the
--- colour box and sliders are put in step on the next frame (syncSettings).
settings:subscribe(async:callback(function(_, key)
    pendingSync = key or 'colour'
    retuneAt = core.getRealTime() + sSettleTime
end))

--- Keeps the colour box and the sliders in step.
local function syncSettings()
    local key = pendingSync
    pendingSync = nil
    local c = settings:get('colour')
    if key == 'colour' and c then
        for channel, k in ipairs({ 'red', 'green', 'blue' }) do
            local wanted = byte(({ c.r, c.g, c.b })[channel])
            if settings:get(k) ~= wanted then
                settings:set(k, wanted)
            end
        end
    elseif key == 'red' or key == 'green' or key == 'blue' then
        local r, g, b = clampByte(settings:get('red')), clampByte(settings:get('green')), clampByte(settings:get('blue'))
        if not c or byte(c.r) ~= r or byte(c.g) ~= g or byte(c.b) ~= b then
            settings:set('colour', util.color.rgb(r / 255, g / 255, b / 255))
        end
    end
end

--- Puts the setting's colour on the window's colour.
local function setSetting(r, g, b)
    local c = settings:get('colour')
    if not c or byte(c.r) ~= byte(r) or byte(c.g) ~= byte(g) or byte(c.b) ~= byte(b) then
        settings:set('colour', util.color.rgb(r, g, b))
    end
end

--- The blade ("rrggbb" or "void") and lightning ("rrggbb" or nil) of a Prismsaber, or nil.
local function prismColour(object)
    if not object or not types.Weapon.objectIsInstance(object) then
        return nil
    end
    -- Told by its name too: a saber of a white or void crystal on the same hilt is no Prismsaber.
    local record = types.Weapon.record(object)
    if record.name ~= prism.name and record.name ~= prism.unstableName then
        return nil
    end
    return prism.parseModel(record.model)
end

--- The colour the spectrum and bars now choose.
local function active()
    if target == 'arc' and arc then
        return arc
    end
    return colour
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

--- The blade's colour as a model names it: "rrggbb" or "void".
local function bladeName()
    return voidBlade and prism.void or hex()
end

local function arcHex()
    return arc and prism.hex(arc[1], arc[2], arc[3]) or nil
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
            local c = active()
            c[1], c[2], c[3] = prism.paletteColour(column, row)
            if c == colour then
                voidBlade = false
            end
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
    local colour = active()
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
        if colour == active() and target == 'blade' then
            voidBlade = false
        end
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

local function button(label, x, action, palette, y, lit)
    return {
        type = ui.TYPE.Widget,
        props = { position = util.vector2(x, y or sButtonsTop), size = util.vector2(96, 24) },
        content = ui.content {
            image(util.vector2(0, 0), util.vector2(96, 24), lit and palette.accent or palette.slotEdge),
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
        local wanted, wantedArc = bladeName(), arcHex()
        if not voidBlade then
            setSetting(colour[1], colour[2], colour[3])
        end
        retuneAt = nil -- the window tunes it itself
        local blade, arcNow = prismColour(item)
        if wanted ~= blade or wantedArc ~= arcNow then
            core.sendGlobalEvent('JediwindRetunePrism', {
                actor = self.object,
                item = item,
                colour = wanted,
                arc = wantedArc,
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
    content[#content + 1] = hf.text(l10n(arc and 'prismUnstableTitle' or 'prismTitle'), {
        position = util.vector2(sPad, 12),
        textSize = 18,
        textColor = palette.accent,
    })
    if arc then
        -- Blade or Lightning: what the spectrum and bars choose.
        content[#content + 1] = button(l10n('prismBlade'), sWidth - sPad - 204, function()
            target = 'blade'
            render()
        end, palette, 8, target == 'blade')
        content[#content + 1] = button(l10n('prismLightning'), sWidth - sPad - 96, function()
            target = 'arc'
            render()
        end, palette, 8, target == 'arc')
    end
    content[#content + 1] = paletteWidget()
    for channel = 1, 3 do
        content[#content + 1] = barWidget(channel, palette)
    end
    -- The swatch: the colour the blade will have (brightened if too dark).
    -- A void blade: a black core in a white rim.
    local swatchX = sPad + 56 + sBarWidth + 52
    local editing = active()
    local voidShown = target == 'blade' and voidBlade
    local shown = { prism.visible(editing[1], editing[2], editing[3]) }
    local swatchW, swatchH = sWidth - sPad - swatchX, 3 * (sBarHeight + 10) - 10
    content[#content + 1] = image(util.vector2(swatchX - 1, sBarsTop - 1), util.vector2(swatchW + 2, swatchH + 2),
        voidShown and util.color.rgb(1, 1, 1) or palette.slotEdge)
    if voidShown then
        content[#content + 1] = image(util.vector2(swatchX, sBarsTop), util.vector2(swatchW, swatchH), util.color.rgb(0.85, 0.87, 0.92))
        content[#content + 1] = image(util.vector2(swatchX + 6, sBarsTop + 6), util.vector2(swatchW - 12, swatchH - 12), util.color.rgb(0, 0, 0))
    else
        content[#content + 1] = image(util.vector2(swatchX, sBarsTop), util.vector2(swatchW, swatchH),
            util.color.rgb(shown[1], shown[2], shown[3]))
    end
    content[#content + 1] = hf.text(voidShown and l10n('prismVoid') or ('#' .. string.upper(prism.hex(editing[1], editing[2], editing[3]))), {
        position = util.vector2(swatchX, sButtonsTop + 4),
        textSize = 14,
        textColor = palette.text,
    })
    content[#content + 1] = button(l10n('prismTune'), sPad, tune, palette)
    content[#content + 1] = button(l10n('prismCancel'), sPad + 108, function() close() end, palette)
    content[#content + 1] = button(l10n('prismVoid'), sPad + 216, function()
        voidBlade = not voidBlade
        target = 'blade'
        render()
    end, palette, nil, voidBlade)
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
    modeSeen = false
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
    local blade, arcColour = prismColour(found)
    voidBlade = blade == prism.void
    colour = voidBlade and { prism.parse(prism.defaultColour) } or { prism.parse(blade) }
    arc = arcColour and { prism.parse(arcColour) } or nil
    target = 'blade'
    modeSeen = I.UI.getMode() == 'Interface'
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
            if window then
                if I.UI.getMode() == 'Interface' then
                    modeSeen = true
                elseif modeSeen then
                    close() -- the player left the menu (Escape)
                end
            end
            if pendingSync then
                syncSettings()
            end
            if retuneAt and core.getRealTime() >= retuneAt and not pendingEquip then
                retuneAt = nil
                local c = settings:get('colour')
                local found, inHand = findPrism()
                if c and found and not window then
                    local wanted = prism.hex(c.r, c.g, c.b)
                    if wanted ~= (prismColour(found)) then
                        core.sendGlobalEvent('JediwindRetunePrism', {
                            actor = self.object,
                            item = found,
                            colour = wanted,
                            equip = inHand,
                        })
                    end
                end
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
