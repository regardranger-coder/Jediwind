-- Jediwind: the HUD ([Jediwind] jediwind hud, on by default). The engine hides
-- its own bars and weapon and spell boxes and moves the minimap to the top
-- right (MWGui::HUD::layoutJediwind); this script draws, in the light or dark
-- side's look (Jediwind settings page):
--   top left      a compass strip
--   top right     a frame around the engine's minimap
--   bottom left   health, magicka, fatigue and Force, and the selected power
--                 (with Starwind no magicka: there it is the same pool as the Force)
--   bottom centre level and experience (experience.lua)
--   bottom right  saber style, weapon and spell
-- The hotbar with the emblem is hotbar.lua's, at the top centre.
-- The side also picks the look of the windows (the interface theme); the
-- engine redraws them when it changes, with or without this HUD.
local async = require('openmw.async')
local camera = require('openmw.camera')
local core = require('openmw.core')
local self = require('openmw.self')
local storage = require('openmw.storage')
local types = require('openmw.types')
local ui = require('openmw.ui')
local util = require('openmw.util')
local I = require('openmw.interfaces')
local hf = require('scripts.jediwind.hudframe')

local l10n = core.l10n('Jediwind')

I.Settings.registerGroup {
    key = 'SettingsJediwindHud',
    page = 'Jediwind',
    l10n = 'Jediwind',
    name = 'hudGroup',
    permanentStorage = true,
    settings = {
        {
            key = 'side',
            renderer = 'select',
            name = 'hudSide',
            description = 'hudSide_description',
            default = 'alignment',
            argument = { l10n = 'Jediwind', items = { 'alignment', 'light', 'dark' } },
        },
    },
}

-- The windows follow the side chosen here (alignment.lua keeps them in step
-- with the alignment when that is chosen).
local function syncSide()
    if ui.getJediwindSide() ~= hf.side() then
        ui.setJediwindSide(hf.side())
    end
end
syncSide()
storage.playerSection('SettingsJediwindHud'):subscribe(async:callback(syncSide))

if not core.jediwindHud then
    return {}
end

local v2 = util.vector2

-- Starwind's HUD: its own names (l10n/Jediwind/starwind.yaml), which are longer,
-- and a bar less, so the meters' panel is wider and lower.
local starwind = core.jediwindStarwind
local statsSize = starwind and v2(352, 124) or v2(330, 150)
local statsShift = starwind and 22 or 0 -- how far right the meters stand

---------------------------------------------------------------------------
-- Elements: each is created once and rebuilt when what it shows changes.

local function element(layout)
    layout.layer = 'HUD'
    return ui.create(layout)
end

local compass = element { type = ui.TYPE.Widget, props = { position = v2(12, 12), size = v2(240, 56) } }
local mapFrame = element {
    type = ui.TYPE.Widget,
    props = { relativePosition = v2(1, 0), anchor = v2(1, 0), position = v2(-10, 10), size = v2(97, 97) },
}
local stats = element {
    type = ui.TYPE.Widget,
    props = { relativePosition = v2(0, 1), anchor = v2(0, 1), position = v2(12, -12), size = statsSize },
}
local level = element {
    type = ui.TYPE.Widget,
    props = { relativePosition = v2(0.5, 1), anchor = v2(0.5, 1), position = v2(0, -12), size = v2(540, 50) },
}
local boxes = element {
    type = ui.TYPE.Widget,
    props = { relativePosition = v2(1, 1), anchor = v2(1, 1), position = v2(-12, -12), size = v2(3 * 88 + 2 * 6, 108) },
}
local all = { compass, mapFrame, stats, level, boxes }

local shown = {}
local function refresh(el, key, signature, build)
    if shown[key] == signature then return end
    shown[key] = signature
    el.layout.content = ui.content(build())
    el:update()
end

---------------------------------------------------------------------------
-- Compass: a strip of the headings 90 degrees either side of the camera's.

local sHeadings = { [0] = 'N', [45] = 'NE', [90] = 'E', [135] = 'SE', [180] = 'S', [225] = 'SW', [270] = 'W', [315] = 'NW' }

local function buildCompass(side, heading)
    local p = hf.palette(side)
    local content = {}
    hf.frame(content, v2(0, 0), v2(240, 56), side)
    local left, width = 14, 212
    local centre = left + width / 2
    local scale = width / 180
    for mark = 0, 345, 15 do
        local d = (mark - heading + 540) % 360 - 180
        if math.abs(d) <= 86 then
            local x = centre + d * scale
            if sHeadings[mark] then
                content[#content + 1] = hf.text(sHeadings[mark], {
                    textSize = 16,
                    textColor = mark == 0 and p.accent or p.text,
                    position = v2(x, 22),
                    anchor = v2(0.5, 0.5),
                })
            end
            content[#content + 1] = {
                type = ui.TYPE.Image,
                props = {
                    resource = hf.white,
                    color = p.dim,
                    position = v2(math.floor(x), sHeadings[mark] and 36 or 38),
                    size = v2(1, sHeadings[mark] and 8 or 5),
                },
            }
        end
    end
    content[#content + 1] = { type = ui.TYPE.Image, props = { resource = hf.white, color = p.dim, alpha = 0.6, position = v2(left, 44), size = v2(width, 1) } }
    content[#content + 1] = { type = ui.TYPE.Image, props = { resource = hf.white, color = p.accent, position = v2(centre - 1, 34), size = v2(3, 12) } }
    return content
end

---------------------------------------------------------------------------
-- Health, magicka, fatigue and Force.

local function dynamic(stat)
    local s = stat(self)
    local most = s.base + s.modifier
    return s.current, most
end

local function romanLevel(n)
    return ({ 'I', 'II', 'III' })[n] or ''
end

local function selectedPower()
    local force = I.JediwindForce
    return force and force.selected() or nil
end

local function buildStats(side, values, blink)
    local p = hf.palette(side)
    local content = {}
    local dx, bottom = statsShift, statsSize.y
    hf.frame(content, v2(0, 0), statsSize, side)
    -- A lamp that blinks while the display is live, and a ruler down the meters' left.
    content[#content + 1] = { type = ui.TYPE.Image, props = { resource = hf.white, color = blink and p.lamp or p.dim, position = v2(311 + dx, bottom - 22), size = v2(5, 5) } }
    content[#content + 1] = { type = ui.TYPE.Image, props = { resource = hf.white, color = p.dim, alpha = 0.8, position = v2(119 + dx, 14), size = v2(1, bottom - 50) } }
    local rows = {
        { 'hudHealth', hf.glyph('heal'), hf.health, values.health },
        { 'hudFatigue', hf.glyph('speed'), hf.fatigue, values.fatigue },
        { 'hudForce', hf.emblem(side), hf.force, values.force },
    }
    if starwind then
        rows[2], rows[3] = rows[3], rows[2]
    else
        table.insert(rows, 2, { 'hudMagicka', hf.glyph('mindtrick'), hf.magicka, values.magicka })
    end
    for i, row in ipairs(rows) do
        local y = 14 + (i - 1) * 26
        local current, most = row[4][1], row[4][2]
        -- Health under a quarter: its row flashes in the warning colour.
        local low = i == 1 and most > 0 and current / most < 0.25
        content[#content + 1] = { type = ui.TYPE.Image, props = { resource = row[2], color = row[3], position = v2(16, y), size = v2(20, 20) } }
        content[#content + 1] = hf.text(l10n(row[1]), { textSize = 14, textColor = (low and blink) and p.alert or p.text, position = v2(42, y + 10), anchor = v2(0, 0.5) })
        content[#content + 1] = { type = ui.TYPE.Image, props = { resource = hf.white, color = p.dim, position = v2(115 + dx, y + 10), size = v2(5, 1) } }
        hf.meter(content, v2(124 + dx, y + 3), v2(118, 14), most > 0 and current / most or 0, row[3])
        -- The reading beside the meter, not over it: the segments would cut through the digits.
        content[#content + 1] = hf.text(string.format('%d/%d', math.max(0, math.floor(current)), math.floor(most)), {
            textSize = 12,
            textColor = (low and blink) and p.alert or p.text,
            position = v2(316 + dx, y + 10),
            anchor = v2(1, 0.5),
        })
    end
    if values.power then
        content[#content + 1] = hf.text(l10n('hudSelectedPower', { power = l10n('power_' .. values.power), level = romanLevel(values.powerLevel) }), {
            textSize = 13,
            textColor = values.powerLevel > 0 and p.accent or p.dim,
            position = v2(42, bottom - 26),
        })
    end
    return content
end

---------------------------------------------------------------------------
-- Level and experience.

local function buildLevel(side, lv, xpText, fraction, ready, step)
    local p = hf.palette(side)
    local content = {}
    hf.frame(content, v2(0, 0), v2(540, 50), side)
    content[#content + 1] = hf.text(l10n('hudLevel', { level = lv }), { textSize = 16, textColor = p.text, position = v2(20, 25), anchor = v2(0, 0.5) })
    hf.meter(content, v2(96, 18), v2(270, 14), fraction, (ready and step % 2 == 0) and p.lamp or p.xp)
    -- A ruler under the meter, a tick every tenth, and a light walking along its lamps.
    for i = 0, 10 do
        content[#content + 1] = { type = ui.TYPE.Image, props = { resource = hf.white, color = p.dim, position = v2(96 + i * 27 - (i == 10 and 1 or 0), 34), size = v2(1, i % 5 == 0 and 5 or 3) } }
    end
    hf.lamps(content, v2(98, 10), 6, step % 6 + 1, p)
    content[#content + 1] = hf.text(xpText, { textSize = 14, textColor = ready and p.accent or p.text, position = v2(522, 25), anchor = v2(1, 0.5) })
    return content
end

---------------------------------------------------------------------------
-- Saber style, weapon and spell.

local bigIcon = hf.bigSpellIcon

local function weaponInfo()
    local weapon = types.Actor.getEquipment(self, types.Actor.EQUIPMENT_SLOT.CarriedRight)
    if not weapon or not types.Weapon.objectIsInstance(weapon) then
        return nil
    end
    local record = types.Weapon.record(weapon)
    local data = types.Item.itemData(weapon)
    local condition = (record.health and record.health > 0 and data and data.condition) and data.condition / record.health or nil
    return { icon = record.icon, name = record.name, condition = condition }
end

local function spellInfo()
    local item = types.Actor.getSelectedEnchantedItem(self)
    if item then
        local record = item.type.record(item)
        return { icon = record.icon, name = record.name }
    end
    local spell = types.Actor.getSelectedSpell(self)
    if spell then
        local first = spell.effects[1]
        return { icon = first and first.effect and bigIcon(first.effect.icon), name = spell.name }
    end
    return nil
end

local function box(content, x, side, title, active)
    local p = hf.palette(side)
    hf.frame(content, v2(x, 0), v2(88, 108), side)
    content[#content + 1] = hf.text(title, { textSize = 11, textColor = active and p.accent or p.dim, position = v2(x + 44, 16), anchor = v2(0.5, 0.5) })
    -- A rule under the title; the box in use carries a lit lamp.
    content[#content + 1] = { type = ui.TYPE.Image, props = { resource = hf.white, color = active and p.accent or p.dim, alpha = 0.8, position = v2(x + 10, 25), size = v2(68, 1) } }
    content[#content + 1] = { type = ui.TYPE.Image, props = { resource = hf.white, color = active and p.lamp or p.dim, position = v2(x + 74, 96), size = v2(4, 4) } }
end

local function buildBoxes(side, style, weapon, spell, stance)
    local p = hf.palette(side)
    local content = {}
    local Stance = types.Actor.STANCE
    -- Saber style
    box(content, 0, side, l10n('hudStyle'), style ~= 'none')
    content[#content + 1] = hf.text(l10n('hudStyle_' .. style), { textSize = 14, textColor = style ~= 'none' and p.text or p.dim, position = v2(44, 62), anchor = v2(0.5, 0.5) })
    -- Weapon
    local x = 94
    box(content, x, side, l10n('hudWeapon'), stance == Stance.Weapon)
    if weapon then
        content[#content + 1] = { type = ui.TYPE.Image, props = { resource = hf.texture(weapon.icon), position = v2(x + 22, 34), size = v2(44, 44) } }
        if weapon.condition then
            hf.meter(content, v2(x + 16, 86), v2(56, 6), weapon.condition, util.color.rgb(0.8, 0.7, 0.3))
        end
    else
        content[#content + 1] = hf.text(l10n('hudNoWeapon'), { textSize = 13, textColor = p.dim, position = v2(x + 44, 62), anchor = v2(0.5, 0.5) })
    end
    -- Spell
    x = 188
    box(content, x, side, l10n('hudSpell'), stance == Stance.Spell)
    if spell and spell.icon then
        content[#content + 1] = { type = ui.TYPE.Image, props = { resource = hf.texture(spell.icon), position = v2(x + 22, 34), size = v2(44, 44) } }
    else
        content[#content + 1] = hf.text(l10n('hudNoSpell'), { textSize = 13, textColor = p.dim, position = v2(x + 44, 62), anchor = v2(0.5, 0.5) })
    end
    return content
end

---------------------------------------------------------------------------

local function percent(current, most)
    return most > 0 and math.floor(200 * current / most + 0.5) or 0 -- half-percent steps
end

return {
    engineHandlers = {
        onFrame = function()
            local visible = I.UI.isHudVisible()
            for _, el in ipairs(all) do
                if el.layout.props.visible ~= visible then
                    el.layout.props.visible = visible
                    el:update()
                end
            end
            if not visible then return end
            local side = hf.side()
            -- The display's own clock (it runs while the game is paused): lamps blink twice a second.
            local step = math.floor(core.getRealTime() * 2)
            local blink = step % 2 == 0

            local heading = math.deg(camera.getYaw()) % 360
            refresh(compass, 'compass', side .. math.floor(heading * 2), function() return buildCompass(side, heading) end)
            refresh(mapFrame, 'map', side, function() return hf.frame({}, v2(0, 0), v2(97, 97), side, true) end)

            local dyn = types.Actor.stats.dynamic
            local h, hm = dynamic(dyn.health)
            local m, mm = dynamic(dyn.magicka)
            local f, fm = dynamic(dyn.fatigue)
            local fc, fcm = types.Actor.getJediwindForce(self)
            local power = selectedPower()
            local powerLevel = power and types.Actor.getJediwindForcePowerLevel(self, power) or 0
            local sig = table.concat({ side, math.floor(h), math.floor(hm), math.floor(m), math.floor(mm), math.floor(f), math.floor(fm),
                percent(fc, fcm), math.floor(fcm), tostring(power), powerLevel, tostring(blink) }, ',')
            refresh(stats, 'stats', sig, function()
                return buildStats(side, { health = { h, hm }, magicka = { m, mm }, fatigue = { f, fm }, force = { fc, fcm }, power = power, powerLevel = powerLevel }, blink)
            end)

            local lv = types.Actor.stats.level(self).current
            local exp = I.JediwindExperience
            local xpText, fraction, ready
            if exp and exp.enabled() then
                local xp, start, nextAt = exp.get()
                fraction = (xp - start) / math.max(1, nextAt - start)
                ready = xp >= nextAt
                xpText = l10n('hudXp', { xp = math.floor(xp - start), need = nextAt - start })
            else
                local total = core.getGMST('iLevelupTotal') or 10
                local progress = types.Actor.stats.level(self).progress
                fraction = progress / total
                ready = progress >= total
                xpText = l10n('hudProgress', { progress = progress, total = total })
            end
            refresh(level, 'level', table.concat({ side, lv, xpText, tostring(ready), step }, ','), function()
                return buildLevel(side, lv, xpText, fraction, ready, step)
            end)

            local style = types.Actor.getJediwindSaberStyle(self) or 'none'
            local weapon = weaponInfo()
            local spell = spellInfo()
            local stance = types.Actor.getStance(self)
            local bsig = table.concat({ side, style, weapon and (weapon.icon .. math.floor(100 * (weapon.condition or 1))) or '-',
                spell and tostring(spell.icon) or '-', stance }, ',')
            refresh(boxes, 'boxes', bsig, function() return buildBoxes(side, style, weapon, spell, stance) end)
        end,
    },
}
