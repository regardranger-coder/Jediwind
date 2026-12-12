-- Jediwind: studying a holocron. Using a Jedi or Sith holocron from the
-- inventory (scripts/jediwind/loot.lua sends JediwindUseHolocron) opens a
-- window with its three teachings: points of its side, Force (the most Force
-- the student can hold, for good) or an attribute (a second page lists them).
-- Choosing one spends the holocron. The rules and the numbers are
-- scripts/jediwind/holocronrules.lua.
--
-- The Force gained from holocrons is kept in the save and given to the engine
-- again on load (types.Actor.setJediwindForceBonus).
-- Other scripts read and add it through I.JediwindHolocron.

local ambient = require('openmw.ambient')
local async = require('openmw.async')
local core = require('openmw.core')
local self = require('openmw.self')
local types = require('openmw.types')
local ui = require('openmw.ui')
local util = require('openmw.util')
local I = require('openmw.interfaces')
local hf = require('scripts.jediwind.hudframe')
local rules = require('scripts.jediwind.holocronrules')

local l10n = core.l10n('Jediwind')
local Actor = types.Actor

local forceBonus = 0 -- Force added to the most the player can hold
local studied = { jedi = 0, sith = 0 } -- holocrons spent

local window = nil
local item = nil -- the holocron being studied
local kind = nil -- 'jedi' or 'sith'
local page = 'teachings' -- or 'attributes'
local modeSeen = false -- the window's Interface mode has begun (setMode lands a frame later)
local ownMode = false -- this script opened the menu mode for the window (it was not used from the inventory)

local sWidth = 560
local sPad = 18
local sRow = 68

local function baseAttributes()
    local result = {}
    for _, name in ipairs(rules.attributes) do
        result[name] = Actor.stats.attributes[name](self).base
    end
    return result
end

local function attributeName(name)
    local record = core.stats.Attribute.records[name]
    return record and record.name or name
end

local close, render

local function image(position, size, tint, alpha)
    return {
        type = ui.TYPE.Image,
        props = { resource = hf.white, color = tint, alpha = alpha or 1, position = position, size = size },
    }
end

local function button(label, position, width, action, palette, enabled)
    return {
        type = ui.TYPE.Widget,
        props = { position = position, size = util.vector2(width, 24) },
        content = ui.content {
            image(util.vector2(0, 0), util.vector2(width, 24), enabled and palette.slotEdge or palette.dim, enabled and 1 or 0.5),
            image(util.vector2(1, 1), util.vector2(width - 2, 22), palette.slot),
            hf.text(label, {
                relativePosition = util.vector2(0.5, 0.5),
                anchor = util.vector2(0.5, 0.5),
                textSize = 15,
                textColor = enabled and palette.accent or palette.dim,
            }),
        },
        events = enabled and { mousePress = async:callback(action) } or nil,
    }
end

--- Takes the teaching: `choice` is 'side', 'force' or an attribute's name.
local function study(choice)
    if not (item and item:isValid() and item.count > 0) then
        close()
        return
    end
    local teaching = rules.teaching(kind, choice, baseAttributes())
    if not teaching then
        return
    end
    local alignment = I.JediwindAlignment
    if alignment then
        if teaching.light > 0 then
            alignment.add('light', teaching.light, 'alignmentReasonHolocron')
        end
        if teaching.dark > 0 then
            alignment.add('dark', teaching.dark, 'alignmentReasonHolocron', 'power')
        end
    end
    if teaching.force then
        forceBonus = forceBonus + teaching.force
        Actor.setJediwindForceBonus(self, forceBonus)
        ui.showMessage(l10n('holocronGainedForce', { amount = teaching.force }))
    end
    if teaching.attribute then
        local stat = Actor.stats.attributes[teaching.attribute](self)
        stat.base = stat.base + teaching.amount
        ui.showMessage(l10n('holocronGainedAttribute', {
            amount = teaching.amount, attribute = attributeName(teaching.attribute),
        }))
    end
    studied[kind] = (studied[kind] or 0) + 1
    core.sendGlobalEvent('JediwindHolocronSpent', { item = item })
    pcall(ambient.playSound, 'mysticism hit')
    print(string.format('Jediwind: studied a %s holocron (%s)', kind, choice))
    close()
end

--- One teaching: its name, what it gives, and a button.
local function teachingRow(index, title, detail, label, action, palette, enabled)
    local top = 76 + (index - 1) * sRow
    return {
        type = ui.TYPE.Widget,
        props = { position = util.vector2(sPad, top), size = util.vector2(sWidth - 2 * sPad, sRow) },
        content = ui.content {
            image(util.vector2(0, sRow - 5), util.vector2(sWidth - 2 * sPad, 1), palette.slotEdge, 0.6),
            hf.text(title, { position = util.vector2(0, 2), textSize = 17, textColor = palette.text }),
            hf.text(detail, {
                position = util.vector2(0, 24), size = util.vector2(sWidth - 2 * sPad - 136, sRow - 30), textSize = 13,
                textColor = palette.dim, autoSize = false, multiline = true, wordWrap = true,
            }),
            button(label, util.vector2(sWidth - 2 * sPad - 120, 8), 120, action, palette, enabled),
        },
    }
end

local function layout()
    local holocron = rules.holocrons[kind]
    local dark = holocron.side == 'dark'
    local palette = hf.palette(dark and 'dark' or 'light')
    local content = {}
    local height
    local attributes = baseAttributes()
    if page == 'attributes' then
        height = 76 + math.ceil(#rules.attributes / 2) * 36 + 56
    else
        height = 76 + 3 * sRow + 56
    end
    content[#content + 1] = image(util.vector2(0, 0), util.vector2(sWidth, height), util.color.rgb(0.01, 0.01, 0.015), 0.94)
    hf.frame(content, util.vector2(0, 0), util.vector2(sWidth, height), dark and 'dark' or 'light', true)
    content[#content + 1] = {
        type = ui.TYPE.Image,
        props = {
            resource = hf.emblem(dark and 'dark' or 'light'), color = palette.emblem,
            position = util.vector2(sPad, 12), size = util.vector2(40, 40),
        },
    }
    content[#content + 1] = hf.text(l10n('holocronTitle_' .. kind), {
        position = util.vector2(sPad + 50, 12), textSize = 19, textColor = palette.accent,
    })
    content[#content + 1] = hf.text(l10n(page == 'attributes' and 'holocronChooseAttribute' or ('holocronNote_' .. kind)), {
        position = util.vector2(sPad + 50, 38), size = util.vector2(sWidth - 2 * sPad - 50, 34), textSize = 13,
        textColor = palette.dim, autoSize = false, multiline = true, wordWrap = true,
    })
    if page == 'attributes' then
        for index, name in ipairs(rules.attributes) do
            local teaching = rules.teaching(kind, name, attributes)
            local column, row = (index - 1) % 2, math.floor((index - 1) / 2)
            local half = (sWidth - 2 * sPad) / 2
            local x, y = sPad + column * half, 76 + row * 36
            local base = attributes[name]
            content[#content + 1] = hf.text(attributeName(name), {
                position = util.vector2(x, y + 4), textSize = 15, textColor = palette.text,
            })
            content[#content + 1] = hf.text(teaching and (base .. ' > ' .. (base + teaching.amount)) or tostring(base), {
                position = util.vector2(x + 112, y + 4), textSize = 14, textColor = palette.dim,
            })
            content[#content + 1] = button(l10n('holocronRaise'), util.vector2(x + half - 92, y), 80, function()
                study(name)
            end, palette, teaching ~= nil)
        end
        content[#content + 1] = button(l10n('holocronBack'), util.vector2(sPad, height - 40), 110, function()
            page = 'teachings'
            render()
        end, palette, true)
    else
        local taint = holocron.taint > 0 and (' ' .. l10n('holocronTaint', { points = holocron.taint })) or ''
        content[#content + 1] = teachingRow(1, l10n('holocronSide_' .. holocron.side),
            l10n('holocronSideDesc_' .. holocron.side, { points = holocron.sidePoints }),
            l10n('holocronStudy'), function() study('side') end, palette, true)
        content[#content + 1] = teachingRow(2, l10n('holocronForce'),
            l10n('holocronForceDesc', { amount = holocron.force }) .. taint,
            l10n('holocronStudy'), function() study('force') end, palette, true)
        content[#content + 1] = teachingRow(3, l10n('holocronAttribute'),
            l10n('holocronAttributeDesc', { amount = holocron.attribute }) .. taint,
            l10n('holocronChoose'), function()
                page = 'attributes'
                render()
            end, palette, true)
    end
    content[#content + 1] = button(l10n('holocronCancel'), util.vector2(sWidth - sPad - 110, height - 40), 110,
        function() close() end, palette, true)
    return {
        layer = 'Windows',
        type = ui.TYPE.Widget,
        props = {
            relativePosition = util.vector2(0.5, 0.5),
            anchor = util.vector2(0.5, 0.5),
            size = util.vector2(sWidth, height),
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
    item = nil
    if ownMode then
        ownMode = false
        if I.UI.getMode() == 'Interface' then
            I.UI.setMode()
        end
    end
end

--- Opens the window for a holocron item of `holocronKind` ('jedi' or 'sith').
local function open(holocron, holocronKind)
    if not rules.holocrons[holocronKind] then
        return
    end
    if window then
        close()
    end
    item, kind, page = holocron, holocronKind, 'teachings'
    modeSeen = I.UI.getMode() ~= nil
    if I.UI.getMode() == nil then
        ownMode = true
        I.UI.setMode('Interface', { windows = {} })
    end
    render()
end

return {
    interfaceName = 'JediwindHolocron',
    interface = {
        version = 1,
        --- Opens the study window for a holocron item: open(item, 'jedi' | 'sith').
        open = open,
        --- Takes a teaching of the holocron in the window: 'side', 'force' or an attribute's name.
        study = study,
        --- Whether the window is open.
        isOpen = function() return window ~= nil end,
        --- Force added to the most the player can hold, and the holocrons studied { jedi, sith }.
        forceBonus = function() return forceBonus, { jedi = studied.jedi, sith = studied.sith } end,
        --- Adds to (or with a negative number takes from) that Force.
        addForceBonus = function(amount)
            forceBonus = math.max(0, forceBonus + amount)
            Actor.setJediwindForceBonus(self, forceBonus)
        end,
    },
    engineHandlers = {
        onFrame = function()
            if window then
                if I.UI.getMode() ~= nil then
                    modeSeen = true
                elseif modeSeen then
                    close() -- the player left the menu
                end
            end
        end,
        onSave = function()
            return { forceBonus = forceBonus, studied = studied }
        end,
        onLoad = function(data)
            forceBonus = (data and data.forceBonus) or 0
            local saved = (data and data.studied) or {}
            studied = { jedi = saved.jedi or 0, sith = saved.sith or 0 }
            Actor.setJediwindForceBonus(self, forceBonus)
        end,
    },
    eventHandlers = {
        JediwindUseHolocron = function(e)
            if e.item and e.kind then
                open(e.item, e.kind)
            end
        end,
    },
}
