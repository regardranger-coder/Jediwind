-- Jediwind: shared pieces of the HUD (hud.lua, hotbar.lua): the light or dark
-- side's palette and textures, and nine-slice frames. The HUD is a terminal's
-- display: thin lines on a dark screen, blue for the light side and red for
-- the dark, under scan lines. The textures are drawn by the engine
-- (components/jediwind/ui/theme.cpp, textures/jediwind/), which also moves
-- them: the scan lines' band of light rolls and the frames' corners pulse.
local storage = require('openmw.storage')
local ui = require('openmw.ui')
local util = require('openmw.util')
local I = require('openmw.interfaces')

local M = {}

local settings = storage.playerSection('SettingsJediwindHud')

-- 'light' or 'dark'. With the side setting on 'alignment' (the default),
-- the dark side's look once the player walks the Dark Side
-- (alignment.lua), else the light side's.
function M.side()
    local chosen = settings:get('side')
    if chosen == 'light' or chosen == 'dark' then
        return chosen
    end
    local alignment = I.JediwindAlignment
    if alignment then
        local _, _, _, side = alignment.get()
        if side == 'dark' then return 'dark' end
    end
    return 'light'
end

local textures = {}
function M.texture(path, offset, size)
    local key = path .. (offset and (offset.x .. ',' .. offset.y .. ',' .. size.x .. ',' .. size.y) or '')
    if not textures[key] then
        textures[key] = ui.texture { path = path, offset = offset, size = size }
    end
    return textures[key]
end

M.white = M.texture('white')
M.bar = M.texture('textures/jediwind/hud_bar.dds') -- one meter segment and a gap: tiled along a meter
M.scanlines = M.texture('textures/jediwind/scanlines_hud.dds')

function M.emblem(side)
    return M.texture('textures/jediwind/emblem_' .. (side or M.side()) .. '.dds')
end

function M.glyph(power)
    return M.texture('textures/jediwind/glyph_' .. power .. '.dds')
end

--- Morrowind's large spell effect icon for a small one ("b_" before the file name).
function M.bigSpellIcon(path)
    if not path then return nil end
    return (path:gsub('([^/\\]+)$', 'b_%1'))
end

local palettes = {
    light = {
        accent = util.color.rgb(0.45, 0.76, 1.0), -- the display's blue line
        text = util.color.rgb(0.86, 0.93, 1.0),
        dim = util.color.rgb(0.30, 0.46, 0.72),
        glyph = util.color.rgb(0.78, 0.90, 1.0),
        emblem = util.color.rgb(0.62, 0.84, 1.0),
        slot = util.color.rgb(0.01, 0.03, 0.07),
        slotEdge = util.color.rgb(0.16, 0.40, 0.85),
        xp = util.color.rgb(0.30, 0.62, 1.0),
        lamp = util.color.rgb(1.0, 1.0, 1.0),
        alert = util.color.rgb(1.0, 0.25, 0.20),
    },
    dark = {
        accent = util.color.rgb(1.0, 0.24, 0.16), -- the display's red line
        text = util.color.rgb(1.0, 0.86, 0.82),
        dim = util.color.rgb(0.62, 0.20, 0.16),
        glyph = util.color.rgb(1.0, 0.36, 0.28),
        emblem = util.color.rgb(1.0, 0.22, 0.15),
        slot = util.color.rgb(0.06, 0.01, 0.01),
        slotEdge = util.color.rgb(0.60, 0.08, 0.06),
        xp = util.color.rgb(1.0, 0.20, 0.14),
        lamp = util.color.rgb(1.0, 0.80, 0.74),
        alert = util.color.rgb(1.0, 0.72, 0.20),
    },
}
M.health = util.color.rgb(1.0, 0.26, 0.22)
M.magicka = util.color.rgb(0.26, 0.56, 1.0)
M.fatigue = util.color.rgb(0.30, 0.90, 0.62)
M.force = util.color.rgb(0.70, 0.46, 1.0)
M.shadow = util.color.rgb(0, 0, 0)

function M.palette(side)
    return palettes[side or M.side()]
end

local sCorner = 16
--- The nine (eight when hollow) images of a frame of `size` at `position`,
--- appended to the list `content`. A hollow frame leaves its middle to a
--- widget below it (the engine's minimap).
function M.frame(content, position, size, side, hollow)
    local path = 'textures/jediwind/hud_frame_' .. (side or M.side()) .. '.dds'
    local xs = { 0, sCorner, size.x - sCorner }
    local ws = { sCorner, size.x - 2 * sCorner, sCorner }
    local ys = { 0, sCorner, size.y - sCorner }
    local hs = { sCorner, size.y - 2 * sCorner, sCorner }
    for iy = 1, 3 do
        for ix = 1, 3 do
            if not (hollow and ix == 2 and iy == 2) and ws[ix] > 0 and hs[iy] > 0 then
                content[#content + 1] = {
                    type = ui.TYPE.Image,
                    props = {
                        resource = M.texture(path, util.vector2((ix - 1) * sCorner, (iy - 1) * sCorner), util.vector2(sCorner, sCorner)),
                        position = position + util.vector2(xs[ix], ys[iy]),
                        size = util.vector2(ws[ix], hs[iy]),
                    },
                }
            end
        end
    end
    if not hollow then
        M.scan(content, position + util.vector2(3, 3), size - util.vector2(6, 6))
    end
    return content
end

--- Scan lines over a panel's screen, with the engine's rolling band of light.
function M.scan(content, position, size)
    content[#content + 1] = {
        type = ui.TYPE.Image,
        props = { resource = M.scanlines, tileH = true, tileV = true, position = position, size = size },
    }
    return content
end

--- A row of `count` small lamps from `position`, the one at `lit` (1-based;
--- nil for none) bright: a walking light when the caller steps `lit`.
function M.lamps(content, position, count, lit, palette)
    for i = 1, count do
        content[#content + 1] = {
            type = ui.TYPE.Image,
            props = {
                resource = M.white,
                color = i == lit and palette.lamp or palette.dim,
                alpha = i == lit and 1 or 0.7,
                position = position + util.vector2((i - 1) * 6, 0),
                size = util.vector2(4, 4),
            },
        }
    end
    return content
end

--- A text widget with a shadow.
function M.text(text, props)
    props.text = text
    props.textShadow = true
    props.textShadowColor = M.shadow
    return { type = ui.TYPE.Text, props = props }
end

--- A meter: a dark trough between two hairlines of `colour` and a fill of
--- `fraction` in segments (the bar texture, tiled), tinted `colour`.
function M.meter(content, position, size, fraction, colour)
    content[#content + 1] = {
        type = ui.TYPE.Image,
        props = { resource = M.white, color = util.color.rgb(0.0, 0.01, 0.03), alpha = 0.9, position = position, size = size },
    }
    for _, y in ipairs { 0, size.y - 1 } do
        content[#content + 1] = {
            type = ui.TYPE.Image,
            props = { resource = M.white, color = colour, alpha = 0.45, position = position + util.vector2(0, y), size = util.vector2(size.x, 1) },
        }
    end
    local fill = math.max(0, math.min(1, fraction))
    if fill > 0 then
        content[#content + 1] = {
            type = ui.TYPE.Image,
            props = {
                resource = M.bar,
                tileH = true,
                color = colour,
                position = position + util.vector2(2, 2),
                size = util.vector2(math.floor((size.x - 4) * fill + 0.5), size.y - 4),
            },
        }
    end
    return content
end

return M
