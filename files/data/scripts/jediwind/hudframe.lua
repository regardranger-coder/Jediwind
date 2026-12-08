-- Jediwind: shared pieces of the HUD (hud.lua, hotbar.lua): the light or dark
-- side's palette and textures, and nine-slice frames. The textures are drawn
-- by the engine (components/jediwind/ui/theme.cpp, textures/jediwind/).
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
M.bar = M.texture('textures/jediwind/hud_bar.dds')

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
        accent = util.color.rgb(0.95, 0.80, 0.48), -- gold
        text = util.color.rgb(0.94, 0.88, 0.72),
        dim = util.color.rgb(0.55, 0.50, 0.40),
        glyph = util.color.rgb(0.78, 0.88, 1.0), -- pale blue light
        emblem = util.color.rgb(0.95, 0.82, 0.52),
        slot = util.color.rgb(0.03, 0.04, 0.07),
        slotEdge = util.color.rgb(0.45, 0.33, 0.16),
        xp = util.color.rgb(0.30, 0.50, 0.95),
    },
    dark = {
        accent = util.color.rgb(1.0, 0.25, 0.18), -- ember
        text = util.color.rgb(0.95, 0.86, 0.84),
        dim = util.color.rgb(0.55, 0.42, 0.40),
        glyph = util.color.rgb(1.0, 0.32, 0.25),
        emblem = util.color.rgb(1.0, 0.18, 0.12),
        slot = util.color.rgb(0.05, 0.025, 0.025),
        slotEdge = util.color.rgb(0.35, 0.10, 0.08),
        xp = util.color.rgb(0.90, 0.12, 0.10),
    },
}
M.health = util.color.rgb(0.85, 0.12, 0.10)
M.magicka = util.color.rgb(0.20, 0.42, 0.95)
M.fatigue = util.color.rgb(0.20, 0.72, 0.22)
M.force = util.color.rgb(0.55, 0.22, 0.90)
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
    return content
end

--- A text widget with a shadow.
function M.text(text, props)
    props.text = text
    props.textShadow = true
    props.textShadowColor = M.shadow
    return { type = ui.TYPE.Text, props = props }
end

--- A bar: a dark trough and a glossy fill of `fraction`, tinted `colour`.
function M.meter(content, position, size, fraction, colour)
    content[#content + 1] = {
        type = ui.TYPE.Image,
        props = { resource = M.white, color = util.color.rgb(0.01, 0.01, 0.015), alpha = 0.9, position = position, size = size },
    }
    content[#content + 1] = {
        type = ui.TYPE.Image,
        props = { resource = M.white, color = util.color.rgb(0.25, 0.22, 0.18), alpha = 0.6, position = position, size = util.vector2(size.x, 1) },
    }
    local fill = math.max(0, math.min(1, fraction))
    if fill > 0 then
        content[#content + 1] = {
            type = ui.TYPE.Image,
            props = {
                resource = M.bar,
                color = colour,
                position = position + util.vector2(1, 1),
                size = util.vector2(math.floor((size.x - 2) * fill + 0.5), size.y - 2),
            },
        }
    end
    return content
end

return M
