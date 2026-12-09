-- Jediwind: the Prismsaber's colours, without any game API (components-tests
-- runs it: JediwindPrism.*). A Prismsaber's blade can be any colour: its
-- record's model names the colour as six hex digits,
-- "jediwind/sabers/<saber>.<rrggbb>.jwsaber" (the engine reads them,
-- components/jediwind/saber/sabermodel.cpp).

local M = {}

--- The hilt every Prismsaber has.
M.saber = 'single_4'
M.name = 'Prismsaber'
--- The colour a new one starts with (the starter kit's).
M.defaultColour = '40e0d0'
--- A blade adds light: below this brightness (its brightest channel, 0..1)
--- it would hardly show, so darker colours are brightened to it.
M.minBrightness = 0.25
--- The tuning window's spectrum: hues across, from pale through full to deep down.
M.paletteColumns = 36
M.paletteRows = 7

local function clamp01(x)
    if x ~= x then
        return 0
    end
    return math.max(0, math.min(1, x))
end

--- r, g, b (0..1) of hue h (0..1, wrapping), saturation s and value v (0..1).
function M.hsv(h, s, v)
    h = (h % 1) * 6
    s, v = clamp01(s), clamp01(v)
    local i = math.floor(h)
    local f = h - i
    local p, q, t = v * (1 - s), v * (1 - s * f), v * (1 - s * (1 - f))
    if i == 0 then
        return v, t, p
    elseif i == 1 then
        return q, v, p
    elseif i == 2 then
        return p, v, t
    elseif i == 3 then
        return p, q, v
    elseif i == 4 then
        return t, p, v
    end
    return v, p, q
end

--- r, g, b brightened, if need be, to the least brightness a blade shows
--- (black becomes a dim grey).
function M.visible(r, g, b)
    r, g, b = clamp01(r), clamp01(g), clamp01(b)
    local most = math.max(r, g, b)
    if most >= M.minBrightness then
        return r, g, b
    end
    if most <= 0 then
        return M.minBrightness, M.minBrightness, M.minBrightness
    end
    local k = M.minBrightness / most
    return r * k, g * k, b * k
end

--- "rrggbb" of r, g, b (0..1), made visible.
function M.hex(r, g, b)
    r, g, b = M.visible(r, g, b)
    return string.format('%02x%02x%02x', math.floor(r * 255 + 0.5), math.floor(g * 255 + 0.5),
        math.floor(b * 255 + 0.5))
end

--- r, g, b (0..1) of "rrggbb" (any case), or nil.
function M.parse(hex)
    if type(hex) ~= 'string' or not hex:match('^%x%x%x%x%x%x$') then
        return nil
    end
    return tonumber(hex:sub(1, 2), 16) / 255, tonumber(hex:sub(3, 4), 16) / 255, tonumber(hex:sub(5, 6), 16) / 255
end

--- The colour of a Prismsaber's model path, or nil if it names none.
function M.colourOfModel(model)
    if type(model) ~= 'string' then
        return nil
    end
    return string.lower(model):match('%.(%x%x%x%x%x%x)%.jwsaber$')
end

--- The model path of a Prismsaber of that colour.
function M.model(hex)
    return 'meshes/jediwind/sabers/' .. M.saber .. '.' .. string.lower(hex) .. '.jwsaber'
end

--- r, g, b of the spectrum's cell in `column` and `row` (both from 1): the
--- hue goes round across the columns; the top row is pale, the middle row
--- full, the bottom row deep.
function M.paletteColour(column, row)
    local hue = (column - 1) / M.paletteColumns
    local t = M.paletteRows > 1 and (row - 1) / (M.paletteRows - 1) or 0.5
    if t <= 0.5 then
        return M.hsv(hue, 0.25 + 1.5 * t, 1)
    end
    return M.hsv(hue, 1, 1 - (t - 0.5))
end

--- A random full colour (a lair leader's Prismsaber).
function M.randomColour(random)
    return M.hex(M.hsv(random(), 1, 1))
end

return M
