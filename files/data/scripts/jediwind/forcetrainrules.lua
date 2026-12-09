-- Jediwind: Force training, without any game API (components-tests runs it:
-- JediwindForceTraining.*). The basic powers are known from the start; the
-- others come with Mysticism 25, or sooner from a Force trainer for gold
-- (scripts/jediwind/forcetraining.lua, forcetrainer.lua). A taught power is
-- known at level 1; Mysticism still raises it to 2 and 3, and the light and
-- dark sides still keep mastery of their own powers.

local M = {}

--- The powers a trainer teaches, in the menu's order, and their side.
M.powers = {
    { power = 'mindtrick', side = 'light' },
    { power = 'protect', side = 'light' },
    { power = 'absorb', side = 'light' },
    { power = 'grip', side = 'dark' },
    { power = 'lightning', side = 'dark' },
    { power = 'drain', side = 'dark' },
    { power = 'rage', side = 'dark' },
}

--- Gold for one power: a base and a little more for every level of the player's.
M.basePrice = 250
M.pricePerLevel = 25

--- Where the trainer stands: the cell (lower case), the one they stand by, and how far off.
M.trainerCell = 'balmora, guild of mages'
M.anchor = 'ranis athrys'
M.anchorDistance = 90

function M.isTaught(taught, power)
    return taught ~= nil and taught[power] == true
end

--- Gold a power costs a player of `level`.
function M.price(level)
    return M.basePrice + M.pricePerLevel * math.max(1, math.floor(tonumber(level) or 1))
end

--- What a power's row says: 'taught' (taught already), 'known' (known from
--- Mysticism, nothing to teach), 'gold' (too little gold) or 'learn'.
function M.state(power, taught, levelNow, gold, price)
    if M.isTaught(taught, power) then
        return 'taught'
    end
    if (levelNow or 0) > 0 then
        return 'known'
    end
    if (gold or 0) < price then
        return 'gold'
    end
    return 'learn'
end

--- The power named, or nil if a trainer does not teach it.
function M.find(power)
    for _, entry in ipairs(M.powers) do
        if entry.power == power then
            return entry
        end
    end
    return nil
end

--- The taught set kept in a save, cleaned: only the powers a trainer teaches.
function M.clean(saved)
    local taught = {}
    if type(saved) == 'table' then
        for power, value in pairs(saved) do
            if value == true and M.find(power) then
                taught[power] = true
            end
        end
    end
    return taught
end

return M
