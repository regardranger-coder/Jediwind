-- Jediwind: a hotbar in the manner of an MMO, in place of Morrowind's
-- quick-keys menu. Twelve slots in one row at the bottom centre of the screen,
-- on the keys 1 through 9, 0, - and = with Jedi Academy's controls on (one key
-- a button of a 12-button mouse); every slot is a rebindable trigger in the
-- Controls settings. A slot holds a Force power, a spell (or power) the player
-- knows, or an item. A new character starts with the twelve Force powers.
-- With the inventory open (Tab), left-click a slot to pick what it holds from
-- a list, right-click to empty it. The slots are kept in the save.
-- Morrowind's own quick keys still work when bound; with Jedi Academy's
-- controls they start unbound and their menu is not opened.
-- Other player scripts reach the bar through I.JediwindHotbar: getSlot(i),
-- setSlot(i, kind, id) (kind nil empties it), use(i) and openPicker(i).
local async = require('openmw.async')
local core = require('openmw.core')
local input = require('openmw.input')
local self = require('openmw.self')
local storage = require('openmw.storage')
local types = require('openmw.types')
local ui = require('openmw.ui')
local util = require('openmw.util')
local I = require('openmw.interfaces')
local hf = require('scripts.jediwind.hudframe')

local l10n = core.l10n('Jediwind')
local jediAcademy = core.jediAcademyControls

local sSlots = 12
local sNumberRow = {
    input.KEY._1, input.KEY._2, input.KEY._3, input.KEY._4, input.KEY._5, input.KEY._6,
    input.KEY._7, input.KEY._8, input.KEY._9, input.KEY._0, input.KEY.Minus, input.KEY.Equals,
}
local sDefaultPowers = {
    'push', 'pull', 'speed', 'sense', 'mindtrick', 'heal',
    'protect', 'absorb', 'grip', 'lightning', 'drain', 'rage',
}
-- Every power the picker offers, in force.lua's menu order.
local sAllPowers = {
    'push', 'pull', 'jump', 'heal', 'speed', 'sense', 'mindtrick',
    'protect', 'absorb', 'grip', 'lightning', 'drain', 'rage', 'saberthrow',
}

-- slots[i] = { kind = 'power' | 'spell' | 'item', id = power name, spell id or item record id }, or nil
local slots = {}
for i, power in ipairs(sDefaultPowers) do
    slots[i] = { kind = 'power', id = power }
end

local function trigger(i)
    return 'JediwindHotbar' .. i
end

---------------------------------------------------------------------------
-- What a slot is and whether it can be used now.

local function findItem(id)
    return types.Actor.inventory(self):find(id)
end

local function spellRecord(id)
    return core.magic.spells.records[id]
end

local function knowsSpell(id)
    return types.Actor.spells(self)[id] ~= nil
end

local function itemRecord(item)
    return item.type.record(item)
end

local function enchantmentType(record)
    local id = record.enchant
    if not id or id == '' then return nil end
    local enchantment = core.magic.enchantments.records[id]
    return enchantment and enchantment.type
end

-- Text, icon path, count and whether it can be used, for the bar.
local function describe(slot)
    if not slot then return nil end
    if slot.kind == 'power' then
        local level = types.Actor.getJediwindForcePowerLevel(self, slot.id)
        return { text = l10n('power_' .. slot.id), glyph = slot.id, usable = level > 0 }
    elseif slot.kind == 'spell' then
        local spell = spellRecord(slot.id)
        if not spell then return { text = slot.id, usable = false } end
        local first = spell.effects[1]
        return {
            text = spell.name,
            icon = first and first.effect and hf.bigSpellIcon(first.effect.icon),
            usable = knowsSpell(slot.id),
        }
    else
        local count = types.Actor.inventory(self):countOf(slot.id)
        local item = findItem(slot.id)
        if not item then return { text = slot.id, usable = false, count = 0 } end
        local record = itemRecord(item)
        return { text = record.name, icon = record.icon, usable = count > 0, count = count }
    end
end

---------------------------------------------------------------------------
-- Using a slot.

local function readyMagic()
    types.Actor.setStance(self, types.Actor.STANCE.Spell)
end

local function useItem(item)
    local record = itemRecord(item)
    local kind = enchantmentType(record)
    local magic = core.magic.ENCHANTMENT_TYPE
    if kind == magic.CastOnUse or kind == magic.CastOnce then
        types.Actor.setSelectedEnchantedItem(self, item)
        readyMagic()
    else
        core.sendGlobalEvent('UseItem', { object = item, actor = self })
    end
end

local function useSlot(i)
    local slot = slots[i]
    if not slot then return end
    if slot.kind == 'power' then
        types.Actor.useJediwindForcePower(self, slot.id)
    elseif slot.kind == 'spell' then
        if knowsSpell(slot.id) then
            types.Actor.setSelectedSpell(self, slot.id)
            readyMagic()
        end
    else
        local item = findItem(slot.id)
        if item then
            useItem(item)
        else
            ui.showMessage(l10n('hotbarNoItem'))
        end
    end
end

---------------------------------------------------------------------------
-- Triggers and default keys.

local settings = {}
for i = 1, sSlots do
    local key = trigger(i)
    input.registerTrigger {
        key = key,
        l10n = 'Jediwind',
        name = key .. '_name',
        description = 'JediwindHotbar_description',
    }
    input.registerTriggerHandler(key, async:callback(function()
        -- Not while talking: the number keys pick replies there (the world is not paused).
        if I.JediwindDialogue and I.JediwindDialogue.getActor() then return end
        useSlot(i)
    end))
    settings[#settings + 1] = {
        key = key,
        renderer = 'inputBinding',
        name = key .. '_name',
        description = 'JediwindHotbar_description',
        default = key,
        argument = { key = key, type = 'trigger' },
    }
end
I.Settings.registerGroup {
    key = 'SettingsJediwindHotbar',
    page = 'OMWControls',
    l10n = 'Jediwind',
    name = 'hotbar',
    permanentStorage = true,
    settings = settings,
}

-- The number row, once, with either set of controls: a slot the player later
-- clears or rebinds stays as they left it.
local bindings = storage.playerSection('OMWInputBindings')
local state = storage.playerSection('JediwindHotbar')
local sDefaultsVersion = 1
local function setDefaultBindings()
    if (state:get('defaultsVersion') or 0) >= sDefaultsVersion then return end
    for i = 1, sSlots do
        if bindings:get(trigger(i)) == nil then
            bindings:set(trigger(i), { device = 'keyboard', button = sNumberRow[i], type = 'trigger', key = trigger(i) })
        end
    end
    state:set('defaultsVersion', sDefaultsVersion)
end

local function keyLabel(i)
    local binding = bindings:get(trigger(i))
    if not binding then return '' end
    if binding.device == 'keyboard' then
        return input.getKeyName(binding.button)
    elseif binding.device == 'mouse' then
        return 'M' .. tostring(binding.button)
    end
    return '?'
end

---------------------------------------------------------------------------
-- The bar.

-- With Jediwind's HUD on (core.jediwindHud) the bar stands at the top centre,
-- else at the bottom centre: the side's emblem in a frame, then the slots in a
-- frame, in the light or dark side's look (hudframe.lua).
local white = hf.white
local sSlotSize = 52
local sGap = 4
local sPad = 12
local sBadge = 76
local sBarWidth = sSlots * sSlotSize + (sSlots - 1) * sGap
local sFrameWidth = sBarWidth + 2 * sPad
local sBarHeight = sSlotSize + 2 * sPad
local sRowWidth = sBadge + 4 + sFrameWidth
local sAtTop = core.jediwindHud
local cFrame, cBack, cKey, cText, cGlyph
local cShadow = util.color.rgb(0, 0, 0)
local function setColours(side)
    local p = hf.palette(side)
    cFrame, cBack, cKey, cText, cGlyph = p.slotEdge, p.slot, p.accent, p.text, p.glyph
end
setColours()

local function texture(path)
    return hf.texture(path)
end

local openPicker -- forward
local function clearSlot(i)
    slots[i] = nil
end

local function slotLayout(i, info, label)
    local content = {
        { type = ui.TYPE.Image, props = { resource = white, color = cFrame, alpha = 0.8, relativeSize = util.vector2(1, 1) } },
        { type = ui.TYPE.Image, props = { resource = white, color = cBack, alpha = 0.85, position = util.vector2(1, 1), size = util.vector2(sSlotSize - 2, sSlotSize - 2) } },
    }
    if info then
        if info.glyph then
            content[#content + 1] = {
                type = ui.TYPE.Image,
                props = { resource = hf.glyph(info.glyph), color = cGlyph, position = util.vector2(5, 6), size = util.vector2(sSlotSize - 10, sSlotSize - 10) },
            }
        elseif info.icon then
            content[#content + 1] = {
                type = ui.TYPE.Image,
                props = { resource = texture(info.icon), position = util.vector2(3, 3), size = util.vector2(sSlotSize - 6, sSlotSize - 6) },
            }
        else
            content[#content + 1] = {
                type = ui.TYPE.Text,
                props = {
                    text = info.text,
                    textSize = 11,
                    textColor = cText,
                    textShadow = true,
                    textShadowColor = cShadow,
                    autoSize = false,
                    multiline = true,
                    wordWrap = true,
                    textAlignH = ui.ALIGNMENT.Center,
                    textAlignV = ui.ALIGNMENT.Center,
                    position = util.vector2(1, 10),
                    size = util.vector2(sSlotSize - 2, sSlotSize - 14),
                },
            }
        end
        if info.count and info.count > 1 then
            content[#content + 1] = {
                type = ui.TYPE.Text,
                props = {
                    text = tostring(info.count),
                    textSize = 11,
                    textColor = cText,
                    textShadow = true,
                    textShadowColor = cShadow,
                    relativePosition = util.vector2(1, 1),
                    anchor = util.vector2(1, 1),
                    position = util.vector2(-3, -1),
                },
            }
        end
        if not info.usable then
            content[#content + 1] = {
                type = ui.TYPE.Image,
                props = { resource = white, color = cShadow, alpha = 0.6, position = util.vector2(1, 1), size = util.vector2(sSlotSize - 2, sSlotSize - 2) },
            }
        end
    end
    content[#content + 1] = {
        type = ui.TYPE.Text,
        props = {
            text = label,
            textSize = 11,
            textColor = cKey,
            textShadow = true,
            textShadowColor = cShadow,
            position = util.vector2(3, 1),
        },
    }
    return {
        type = ui.TYPE.Widget,
        props = {
            position = util.vector2(sBadge + 4 + sPad + (i - 1) * (sSlotSize + sGap), sPad),
            size = util.vector2(sSlotSize, sSlotSize),
        },
        content = ui.content(content),
        events = {
            mousePress = async:callback(function(e)
                if I.UI.getMode() ~= 'Interface' then return end
                if e.button == 3 then
                    clearSlot(i)
                elseif e.button == 1 then
                    openPicker(i)
                end
            end),
        },
    }
end

local bar = ui.create {
    layer = 'HUD',
    type = ui.TYPE.Widget,
    props = {
        relativePosition = util.vector2(0.5, sAtTop and 0 or 1),
        anchor = util.vector2(0.5, sAtTop and 0 or 1),
        position = util.vector2(0, sAtTop and 10 or -10),
        size = util.vector2(sRowWidth, sBarHeight),
    },
    content = ui.content {},
}
local shownSignature = nil

local function refreshBar()
    local infos, labels, parts = {}, {}, {}
    for i = 1, sSlots do
        local info = describe(slots[i])
        infos[i], labels[i] = info, keyLabel(i)
        parts[#parts + 1] = labels[i] .. '|' .. (info and (info.text .. tostring(info.icon) .. tostring(info.count) .. tostring(info.usable)) or '-')
    end
    local side = hf.side()
    local visible = I.UI.isHudVisible()
    local signature = side .. tostring(visible) .. table.concat(parts, ';')
    if signature == shownSignature then return end
    shownSignature = signature
    setColours(side)
    local content = {}
    hf.frame(content, util.vector2(0, 0), util.vector2(sBadge, sBarHeight), side)
    content[#content + 1] = {
        type = ui.TYPE.Image,
        props = { resource = hf.emblem(side), color = hf.palette(side).emblem, position = util.vector2(10, 10), size = util.vector2(sBadge - 20, sBarHeight - 20) },
    }
    hf.frame(content, util.vector2(sBadge + 4, 0), util.vector2(sFrameWidth, sBarHeight), side)
    for i = 1, sSlots do
        content[#content + 1] = slotLayout(i, infos[i], labels[i])
    end
    bar.layout.props.visible = visible
    bar.layout.content = ui.content(content)
    bar:update()
end

---------------------------------------------------------------------------
-- The picker: a paged list above the bar, with three tabs.

local sRows = 10
local sRowHeight = 24
local sPickerWidth = 300
local picker = nil
local pickerState = { slot = 1, tab = 'power', page = 1 }

local function entries(tab)
    local list = {}
    if tab == 'power' then
        for _, power in ipairs(sAllPowers) do
            if types.Actor.getJediwindForcePowerLevel(self, power) > 0 then
                list[#list + 1] = { kind = 'power', id = power, text = l10n('power_' .. power) }
            end
        end
    elseif tab == 'spell' then
        local spellTypes = core.magic.SPELL_TYPE
        for _, spell in ipairs(types.Actor.spells(self)) do
            if spell.type == spellTypes.Spell or spell.type == spellTypes.Power then
                local first = spell.effects[1]
                list[#list + 1] = { kind = 'spell', id = spell.id, text = spell.name, icon = first and first.effect and hf.bigSpellIcon(first.effect.icon) }
            end
        end
    else
        local seen = {}
        for _, item in ipairs(types.Actor.inventory(self):getAll()) do
            local id = item.recordId
            if not seen[id] and not id:find('^gold_') then
                seen[id] = true
                local record = itemRecord(item)
                list[#list + 1] = { kind = 'item', id = id, text = record.name, icon = record.icon }
            end
        end
    end
    if tab ~= 'power' then
        table.sort(list, function(a, b) return a.text < b.text end)
    end
    return list
end

local function closePicker()
    if picker then
        picker:destroy()
        picker = nil
    end
end

local function textButton(text, position, size, color, handler)
    return {
        type = ui.TYPE.Widget,
        props = { position = position, size = size },
        content = ui.content {
            { type = ui.TYPE.Image, props = { resource = white, color = cBack, alpha = 0.6, relativeSize = util.vector2(1, 1) } },
            {
                type = ui.TYPE.Text,
                props = {
                    text = text,
                    textSize = 14,
                    textColor = color,
                    textShadow = true,
                    textShadowColor = cShadow,
                    relativePosition = util.vector2(0, 0.5),
                    anchor = util.vector2(0, 0.5),
                    position = util.vector2(6, 0),
                },
            },
        },
        events = {
            mousePress = async:callback(function(e)
                if e.button == 1 then handler() end
            end),
        },
    }
end

local renderPicker -- forward
local function pickerLayout()
    local list = entries(pickerState.tab)
    local pages = math.max(1, math.ceil(#list / sRows))
    pickerState.page = math.min(pickerState.page, pages)
    local height = 2 * sRowHeight + sRows * sRowHeight + 44
    local content = hf.frame({}, util.vector2(0, 0), util.vector2(sPickerWidth, height))
    content[#content + 1] = {
        type = ui.TYPE.Text,
        props = {
            text = l10n('hotbarPickTitle', { slot = keyLabel(pickerState.slot) ~= '' and keyLabel(pickerState.slot) or tostring(pickerState.slot) }),
            textSize = 15,
            textColor = cKey,
            position = util.vector2(12, 8),
        },
    }
    local tabWidth = (sPickerWidth - 24) / 3
    for t, tab in ipairs({ 'power', 'spell', 'item' }) do
        local color = tab == pickerState.tab and cKey or util.color.rgb(0.5, 0.55, 0.6)
        content[#content + 1] = textButton(l10n('hotbarTab_' .. tab), util.vector2(12 + (t - 1) * tabWidth, 30), util.vector2(tabWidth - 4, 22), color, function()
            pickerState.tab, pickerState.page = tab, 1
            renderPicker()
        end)
    end
    local first = (pickerState.page - 1) * sRows
    local top = 30 + sRowHeight + 6
    if #list == 0 then
        content[#content + 1] = {
            type = ui.TYPE.Text,
            props = { text = l10n('hotbarEmptyList'), textSize = 14, textColor = cText, position = util.vector2(10, top + 4) },
        }
    end
    for r = 1, sRows do
        local entry = list[first + r]
        if not entry then break end
        local y = top + (r - 1) * sRowHeight
        local row = textButton(entry.text, util.vector2(12, y), util.vector2(sPickerWidth - 24, sRowHeight - 2), cText, function()
            slots[pickerState.slot] = { kind = entry.kind, id = entry.id }
            closePicker()
        end)
        if entry.icon then
            row.content:add({ type = ui.TYPE.Image, props = { resource = texture(entry.icon), relativePosition = util.vector2(1, 0.5), anchor = util.vector2(1, 0.5), position = util.vector2(-4, 0), size = util.vector2(18, 18) } })
        end
        content[#content + 1] = row
    end
    local bottom = height - 34
    if pages > 1 then
        content[#content + 1] = textButton('<', util.vector2(12, bottom), util.vector2(30, 22), cKey, function()
            pickerState.page = (pickerState.page - 2) % pages + 1
            renderPicker()
        end)
        content[#content + 1] = {
            type = ui.TYPE.Text,
            props = { text = pickerState.page .. ' / ' .. pages, textSize = 14, textColor = cText, position = util.vector2(50, bottom + 3) },
        }
        content[#content + 1] = textButton('>', util.vector2(104, bottom), util.vector2(30, 22), cKey, function()
            pickerState.page = pickerState.page % pages + 1
            renderPicker()
        end)
    end
    content[#content + 1] = textButton(l10n('hotbarClose'), util.vector2(sPickerWidth - 94, bottom), util.vector2(82, 22), cKey, closePicker)
    return {
        layer = 'Windows',
        type = ui.TYPE.Widget,
        props = {
            relativePosition = util.vector2(0.5, sAtTop and 0 or 1),
            anchor = util.vector2(0.5, sAtTop and 0 or 1),
            position = util.vector2(0, sAtTop and (10 + sBarHeight + 6) or -(10 + sBarHeight + 6)),
            size = util.vector2(sPickerWidth, height),
        },
        content = ui.content(content),
    }
end

renderPicker = function()
    closePicker()
    picker = ui.create(pickerLayout())
end

openPicker = function(i)
    pickerState.slot, pickerState.page = i, 1
    local slot = slots[i]
    pickerState.tab = slot and slot.kind or 'power'
    renderPicker()
end

---------------------------------------------------------------------------

local initialized = false
return {
    interfaceName = 'JediwindHotbar',
    interface = {
        version = 1,
        slots = sSlots,
        getSlot = function(i)
            local slot = slots[i]
            return slot and { kind = slot.kind, id = slot.id }
        end,
        setSlot = function(i, kind, id)
            assert(i >= 1 and i <= sSlots, 'no such slot')
            assert(kind == nil or kind == 'power' or kind == 'spell' or kind == 'item', 'unknown kind')
            slots[i] = kind and { kind = kind, id = id } or nil
        end,
        use = function(i) useSlot(i) end,
        openPicker = function(i) openPicker(i) end,
    },
    engineHandlers = {
        onFrame = function()
            if not initialized then
                initialized = true
                setDefaultBindings()
            end
            if picker and I.UI.getMode() ~= 'Interface' then
                closePicker()
            end
            refreshBar()
        end,
        onSave = function()
            local saved = {}
            for i = 1, sSlots do
                saved[i] = slots[i] and { kind = slots[i].kind, id = slots[i].id } or false
            end
            return { version = 1, slots = saved }
        end,
        onLoad = function(data)
            if not data or not data.slots then return end
            for i = 1, sSlots do
                local slot = data.slots[i]
                slots[i] = slot and { kind = slot.kind, id = slot.id } or nil
            end
        end,
    },
}
